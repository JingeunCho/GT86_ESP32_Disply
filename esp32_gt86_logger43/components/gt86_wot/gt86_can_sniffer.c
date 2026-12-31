/**
 * @file gt86_can_sniffer.c
 * @brief Dedicated Passive CAN Sniffer (TWAI_MODE_LISTEN_ONLY)
 *
 * Architecture:
 *  - Lock-free SPSC ring buffer in PSRAM: 16384 frames x 24 bytes = 384 KB
 *    (allocated dynamically on Enter, freed on Exit).
 *  - Producer: gt86_can_rx_task (Core 0, prio 9) via gt86_can_register_raw_rx_cb().
 *  - Consumer & lifecycle worker: gt86_sniffer task (Core 0, prio 4, stack 6144).
 *  - Outputs SavvyCAN CSV (.csv) or Linux candump (.log) to /sdcard/canlog/.
 *  - Never writes to SPIFFS; never blocks Core 1 LVGL callbacks.
 */

#include "gt86_can_sniffer.h"
#include "gt86_wot.h"
#include "gt86_can.h"
#include "gt86_ble.h"
#include "gt86_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "GT86_SNIFFER";

#define SNIFFER_DIR             "/sdcard/canlog"
#define SNIFFER_RING_CAP        16384U
#define SNIFFER_RING_MASK       (SNIFFER_RING_CAP - 1U)
#define SNIFFER_IO_BUF_SIZE     16384U
#define SNIFFER_IO_FLUSH_THRESH 12288U

/* Worker notification bits */
#define SNIFFER_NOTIFY_ENTER      (1U << 0)
#define SNIFFER_NOTIFY_EXIT       (1U << 1)
#define SNIFFER_NOTIFY_START_LOG  (1U << 2)
#define SNIFFER_NOTIFY_STOP_LOG   (1U << 3)
#define SNIFFER_NOTIFY_TOGGLE_LOG (1U << 4)

typedef struct {
    int64_t  ts_us;      /* 8 bytes: esp_timer_get_time() */
    uint32_t id;         /* 4 bytes: CAN ID */
    uint8_t  dlc;        /* 1 byte: 0..8 */
    uint8_t  flags;      /* 1 byte: bit0=extd, bit1=rtr */
    uint8_t  pad[2];     /* 2 bytes */
    uint8_t  data[8];    /* 8 bytes */
} sniffer_frame_t;

_Static_assert(sizeof(sniffer_frame_t) == 24, "sniffer_frame_t must be 24 bytes");

#define SNIFFER_FLAG_EXTD  (1U << 0)
#define SNIFFER_FLAG_RTR   (1U << 1)

/* Lock-free SPSC ring state */
static sniffer_frame_t *s_ring          = NULL;
static uint32_t         s_ring_head     = 0;
static uint32_t         s_ring_tail     = 0;

/* Atomic hot-path flags & counters (read/written by Core 0 prio 9 RX task) */
static volatile bool     s_active         = false;
static volatile bool     s_recording      = false;
static volatile bool     s_busy           = false;
static volatile bool     s_write_error    = false;
static volatile uint32_t s_rx_cb_inflight = 0;
static volatile uint32_t s_status_rev     = 0;
static volatile uint8_t  s_filter_mode    = GT86_SNIFFER_FILTER_ALL;
static volatile uint8_t  s_format_mode    = GT86_SNIFFER_FMT_CSV;
static volatile uint32_t s_rx_frames      = 0;
static volatile uint32_t s_fps_counter    = 0;
static volatile uint32_t s_dropped_frames = 0;

/* Worker-owned state (protected by s_status_mutex when read from other tasks) */
static SemaphoreHandle_t s_status_mutex   = NULL;
static SemaphoreHandle_t s_worker_mutex   = NULL;
static TaskHandle_t      s_worker_task    = NULL;
static char             *s_io_buf         = NULL;
static size_t            s_io_len         = 0;
static FILE             *s_log_fp         = NULL;
static int64_t           s_rec_start_us   = 0;
static int64_t           s_last_flush_us  = 0;
static volatile uint32_t s_bus_fps        = 0;
static volatile uint32_t s_saved_frames   = 0;
static volatile uint32_t s_file_bytes     = 0;
static volatile uint32_t s_elapsed_s      = 0;
static volatile bool     s_sd_ready       = false;
static bool              s_sim_was_running = false;
static char              s_filename[48]   = {0};
static char              s_status_msg[64] = "IDLE";

static inline void bump_status_rev(void)
{
    __atomic_fetch_add(&s_status_rev, 1U, __ATOMIC_RELEASE);
}

static void set_status_msg(const char *msg)
{
    if (!msg) return;
    if (s_status_mutex && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        snprintf(s_status_msg, sizeof(s_status_msg), "%.63s", msg);
        xSemaphoreGive(s_status_mutex);
    }
    bump_status_rev();
}

/* ============================================================================
 * Hot-Path Producer Callback (called from gt86_can_rx_task on Core 0, prio 9)
 * ============================================================================ */
static void sniffer_raw_rx_cb(int64_t ts_us, const twai_message_t *msg)
{
    if (!msg) return;

    __atomic_fetch_add(&s_rx_cb_inflight, 1U, __ATOMIC_ACQ_REL);
    __atomic_fetch_add(&s_rx_frames, 1U, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_fps_counter, 1U, __ATOMIC_RELAXED);

    sniffer_frame_t *ring = __atomic_load_n(&s_ring, __ATOMIC_ACQUIRE);
    if (!ring || !__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE)) {
        __atomic_fetch_sub(&s_rx_cb_inflight, 1U, __ATOMIC_RELEASE);
        return;
    }

    /* Apply optional diagnostic ID filter (0x700..0x7FF, standard 11-bit) */
    uint8_t filt = __atomic_load_n(&s_filter_mode, __ATOMIC_RELAXED);
    if (filt == GT86_SNIFFER_FILTER_DIAG) {
        if (msg->extd || msg->identifier < 0x700U || msg->identifier > 0x7FFU) {
            __atomic_fetch_sub(&s_rx_cb_inflight, 1U, __ATOMIC_RELEASE);
            return;
        }
    }

    uint32_t head = __atomic_load_n(&s_ring_head, __ATOMIC_RELAXED);
    uint32_t tail = __atomic_load_n(&s_ring_tail, __ATOMIC_ACQUIRE);
    if ((head - tail) >= SNIFFER_RING_CAP) {
        __atomic_fetch_add(&s_dropped_frames, 1U, __ATOMIC_RELAXED);
        __atomic_fetch_sub(&s_rx_cb_inflight, 1U, __ATOMIC_RELEASE);
        return;
    }

    sniffer_frame_t *slot = &ring[head & SNIFFER_RING_MASK];
    slot->ts_us = ts_us;
    slot->id    = msg->identifier;
    slot->dlc   = (msg->data_length_code <= 8U) ? msg->data_length_code : 8U;
    slot->flags = (uint8_t)((msg->extd ? SNIFFER_FLAG_EXTD : 0U) |
                            (msg->rtr  ? SNIFFER_FLAG_RTR  : 0U));
    slot->pad[0] = 0;
    slot->pad[1] = 0;
    memcpy(slot->data, msg->data, 8);

    __atomic_store_n(&s_ring_head, head + 1U, __ATOMIC_RELEASE);
    __atomic_fetch_sub(&s_rx_cb_inflight, 1U, __ATOMIC_RELEASE);
}

/* ============================================================================
 * MicroSD Buffered Formatting & I/O Helpers (Core 0 worker only)
 * ============================================================================ */
static bool flush_io_buf(void)
{
    if (!s_log_fp || !s_io_buf || s_io_len == 0U) {
        return true;
    }
    size_t written = fwrite(s_io_buf, 1, s_io_len, s_log_fp);
    __atomic_fetch_add(&s_file_bytes, (uint32_t)written, __ATOMIC_RELAXED);
    s_last_flush_us = esp_timer_get_time();
    bool ok = (written == s_io_len);
    s_io_len = 0U;
    if (!ok) {
        __atomic_store_n(&s_write_error, true, __ATOMIC_RELEASE);
        __atomic_store_n(&s_sd_ready, false, __ATOMIC_RELEASE);
        ESP_LOGE(TAG, "MicroSD write error during CAN sniffer flush");
        set_status_msg("SD WRITE ERROR");
    }
    return ok;
}

static bool append_formatted_frame(const sniffer_frame_t *f, uint8_t fmt)
{
    if (!s_io_buf || !s_log_fp) return false;

    int64_t rel_us = f->ts_us - s_rec_start_us;
    if (rel_us < 0) rel_us = 0;

    bool extd = (f->flags & SNIFFER_FLAG_EXTD) != 0U;
    bool rtr  = (f->flags & SNIFFER_FLAG_RTR)  != 0U;
    uint8_t dlc = (f->dlc <= 8U) ? f->dlc : 8U;

    char line[128];
    int n = 0;

    if (fmt == GT86_SNIFFER_FMT_CANDUMP) {
        int64_t sec  = rel_us / 1000000LL;
        int64_t usec = rel_us % 1000000LL;
        if (extd) {
            n = snprintf(line, sizeof(line), "(%lld.%06lld) can0 %08lX#",
                         (long long)sec, (long long)usec, (unsigned long)f->id);
        } else {
            n = snprintf(line, sizeof(line), "(%lld.%06lld) can0 %03lX#",
                         (long long)sec, (long long)usec, (unsigned long)f->id);
        }
        if (n > 0 && (size_t)n < sizeof(line) - 20U) {
            if (rtr) {
                if (dlc > 0U) {
                    int rn = snprintf(line + n, sizeof(line) - (size_t)n - 2U, "R%u", (unsigned)dlc);
                    if (rn > 0) n += rn;
                } else {
                    line[n++] = 'R';
                }
            } else {
                static const char hex[] = "0123456789ABCDEF";
                for (uint8_t i = 0; i < dlc; i++) {
                    line[n++] = hex[(f->data[i] >> 4) & 0x0FU];
                    line[n++] = hex[f->data[i] & 0x0FU];
                }
            }
            line[n++] = '\n';
        }
    } else {
        /* SavvyCAN-compatible CSV: Time Stamp,ID,Extended,Dir,Bus,LEN,D1..D8 */
        if (extd) {
            n = snprintf(line, sizeof(line),
                         "%lld,%08lX,true,Rx,0,%u,%02X,%02X,%02X,%02X,%02X,%02X,%02X,%02X\n",
                         (long long)rel_us, (unsigned long)f->id, (unsigned)dlc,
                         (dlc > 0) ? f->data[0] : 0U, (dlc > 1) ? f->data[1] : 0U,
                         (dlc > 2) ? f->data[2] : 0U, (dlc > 3) ? f->data[3] : 0U,
                         (dlc > 4) ? f->data[4] : 0U, (dlc > 5) ? f->data[5] : 0U,
                         (dlc > 6) ? f->data[6] : 0U, (dlc > 7) ? f->data[7] : 0U);
        } else {
            n = snprintf(line, sizeof(line),
                         "%lld,%03lX,false,Rx,0,%u,%02X,%02X,%02X,%02X,%02X,%02X,%02X,%02X\n",
                         (long long)rel_us, (unsigned long)f->id, (unsigned)dlc,
                         (dlc > 0) ? f->data[0] : 0U, (dlc > 1) ? f->data[1] : 0U,
                         (dlc > 2) ? f->data[2] : 0U, (dlc > 3) ? f->data[3] : 0U,
                         (dlc > 4) ? f->data[4] : 0U, (dlc > 5) ? f->data[5] : 0U,
                         (dlc > 6) ? f->data[6] : 0U, (dlc > 7) ? f->data[7] : 0U);
        }
    }

    if (n <= 0) return true;

    if ((s_io_len + (size_t)n) > SNIFFER_IO_BUF_SIZE) {
        if (!flush_io_buf()) {
            return false;
        }
    }
    memcpy(s_io_buf + s_io_len, line, (size_t)n);
    s_io_len += (size_t)n;
    __atomic_fetch_add(&s_saved_frames, 1U, __ATOMIC_RELAXED);

    if (s_io_len >= SNIFFER_IO_FLUSH_THRESH) {
        return flush_io_buf();
    }
    return true;
}

static bool drain_ring_buffer(uint32_t max_frames)
{
    sniffer_frame_t *ring = __atomic_load_n(&s_ring, __ATOMIC_ACQUIRE);
    if (!ring || !s_log_fp) return true;

    uint8_t fmt = __atomic_load_n(&s_format_mode, __ATOMIC_RELAXED);
    uint32_t tail = __atomic_load_n(&s_ring_tail, __ATOMIC_RELAXED);
    uint32_t head = __atomic_load_n(&s_ring_head, __ATOMIC_ACQUIRE);
    uint32_t avail = head - tail;
    if (avail == 0U) {
        return true;
    }
    if (max_frames > 0U && avail > max_frames) {
        avail = max_frames;
    }

    bool ok = true;
    uint32_t consumed = 0U;
    for (uint32_t i = 0; i < avail; i++) {
        if (!append_formatted_frame(&ring[(tail + i) & SNIFFER_RING_MASK], fmt)) {
            ok = false;
            consumed = i + 1U;
            break;
        }
        consumed = i + 1U;
    }
    __atomic_store_n(&s_ring_tail, tail + consumed, __ATOMIC_RELEASE);
    return ok;
}

static bool ensure_sd_canlog_dir(void)
{
    if (!gt86_storage_is_sd()) {
        (void)gt86_storage_remount_sd_force();
    }
    if (!gt86_storage_is_sd()) {
        __atomic_store_n(&s_sd_ready, false, __ATOMIC_RELEASE);
        return false;
    }
    struct stat st = {0};
    if (stat(SNIFFER_DIR, &st) != 0) {
        if (mkdir(SNIFFER_DIR, 0775) != 0) {
            ESP_LOGW(TAG, "Failed to create %s", SNIFFER_DIR);
            __atomic_store_n(&s_sd_ready, false, __ATOMIC_RELEASE);
            return false;
        }
    }
    __atomic_store_n(&s_sd_ready, true, __ATOMIC_RELEASE);
    return true;
}

static void build_next_filename(uint8_t fmt, char *out_base, size_t out_sz)
{
    const char *ext = (fmt == GT86_SNIFFER_FMT_CANDUMP) ? "log" : "csv";
    if (gt86_wot_is_time_synced()) {
        time_t now = time(NULL);
        time_t local_now = now + (time_t)gt86_wot_get_tz_offset_min() * 60;
        struct tm tm_now;
        gmtime_r(&local_now, &tm_now);
        snprintf(out_base, out_sz, "can_%04d%02d%02d_%02d%02d%02d.%s",
                 tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
                 tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec, ext);
        return;
    }

    /* Sequence-numbered fallback when RTC/clock is not synced */
    static uint32_t s_seq_hint = 1U;
    char full[96];
    struct stat st = {0};
    for (uint32_t seq = s_seq_hint; seq < 9999U; seq++) {
        snprintf(out_base, out_sz, "can_%04lu.%s", (unsigned long)seq, ext);
        snprintf(full, sizeof(full), "%s/%s", SNIFFER_DIR, out_base);
        if (stat(full, &st) != 0) {
            s_seq_hint = seq + 1U;
            return;
        }
    }
    snprintf(out_base, out_sz, "can_9999.%s", ext);
}

/* ============================================================================
 * Lifecycle Actions (executed strictly on Core 0 sniffer worker task)
 * ============================================================================ */
static void do_stop_log(void)
{
    if (!__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE) && s_log_fp == NULL) {
        return;
    }

    __atomic_store_n(&s_recording, false, __ATOMIC_RELEASE);
    /* Short yield so producer callback finishes any in-flight slot write */
    vTaskDelay(pdMS_TO_TICKS(5));

    if (s_log_fp != NULL) {
        if (!__atomic_load_n(&s_write_error, __ATOMIC_ACQUIRE)) {
            (void)drain_ring_buffer(0U); /* Drain all remaining frames */
            (void)flush_io_buf();
            fflush(s_log_fp);
            fsync(fileno(s_log_fp));
        }
        fclose(s_log_fp);
        s_log_fp = NULL;
        ESP_LOGI(TAG, "Sniffer log closed: %s (%lu frames, %lu bytes, %lu dropped, wr_err=%d)",
                 s_filename, (unsigned long)__atomic_load_n(&s_saved_frames, __ATOMIC_RELAXED),
                 (unsigned long)__atomic_load_n(&s_file_bytes, __ATOMIC_RELAXED),
                 (unsigned long)__atomic_load_n(&s_dropped_frames, __ATOMIC_RELAXED),
                 __atomic_load_n(&s_write_error, __ATOMIC_ACQUIRE) ? 1 : 0);
    }

    if (__atomic_load_n(&s_sd_ready, __ATOMIC_ACQUIRE) &&
        !__atomic_load_n(&s_write_error, __ATOMIC_ACQUIRE)) {
        set_status_msg("STOPPED - FILE SAVED");
    } else {
        bump_status_rev();
    }
}

static void do_start_log(void)
{
    if (!__atomic_load_n(&s_active, __ATOMIC_ACQUIRE)) {
        return;
    }
    if (__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE)) {
        return;
    }

    if (!ensure_sd_canlog_dir()) {
        set_status_msg("NO SD CARD");
        ESP_LOGW(TAG, "Cannot start CAN sniffer log: MicroSD not mounted");
        return;
    }

    uint8_t fmt = __atomic_load_n(&s_format_mode, __ATOMIC_RELAXED);
    char base[48] = {0};
    build_next_filename(fmt, base, sizeof(base));

    char full_path[96];
    snprintf(full_path, sizeof(full_path), "%s/%s", SNIFFER_DIR, base);

    FILE *fp = fopen(full_path, "wb");
    if (!fp) {
        ESP_LOGE(TAG, "Failed to open %s for writing", full_path);
        set_status_msg("SD OPEN FAILED");
        return;
    }

    /* Reset ring & session counters before enabling producer */
    __atomic_store_n(&s_ring_head, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_ring_tail, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_dropped_frames, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_write_error, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_saved_frames, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&s_file_bytes, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&s_elapsed_s, 0U, __ATOMIC_RELAXED);
    s_io_len        = 0U;
    s_rec_start_us  = esp_timer_get_time();
    s_last_flush_us = s_rec_start_us;
    s_log_fp        = fp;

    if (s_status_mutex && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        snprintf(s_filename, sizeof(s_filename), "%.47s", base);
        xSemaphoreGive(s_status_mutex);
    }

    /* Write SavvyCAN CSV header if CSV format */
    if (fmt == GT86_SNIFFER_FMT_CSV) {
        static const char csv_hdr[] = "Time Stamp,ID,Extended,Dir,Bus,LEN,D1,D2,D3,D4,D5,D6,D7,D8\n";
        size_t hlen = sizeof(csv_hdr) - 1U;
        if (s_io_buf && hlen <= SNIFFER_IO_BUF_SIZE) {
            memcpy(s_io_buf, csv_hdr, hlen);
            s_io_len = hlen;
        }
    }

    __atomic_store_n(&s_recording, true, __ATOMIC_RELEASE);
    set_status_msg("RECORDING (ZERO-TX)");
    ESP_LOGI(TAG, "Sniffer logging started: %s (filter=%u, fmt=%u)",
             full_path, (unsigned)__atomic_load_n(&s_filter_mode, __ATOMIC_RELAXED), (unsigned)fmt);
}

static void restore_normal_subsystems(void)
{
    gt86_ble_set_enabled(gt86_settings_get_ble_enabled() != 0);
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    bool sim_en = (gt86_settings_get_sim_enabled() != 0);
    gt86_can_set_obd_poll_enabled(!sim_en);
    if (sim_en && s_sim_was_running) {
        gt86_can_sim_start(NULL);
        gt86_can_sim_set_auto_cycle(true, 15000);
    }
#else
    gt86_can_set_obd_poll_enabled(true);
#endif
    s_sim_was_running = false;
}

static void do_enter_sniffer(void)
{
    if (!gt86_wot_mode_lock(2000)) {
        ESP_LOGW(TAG, "Cannot enter CAN Sniffer: mode arbitration lock timeout");
        set_status_msg("MODE BUSY - TRY AGAIN");
        return;
    }

    if (__atomic_load_n(&s_active, __ATOMIC_ACQUIRE)) {
        gt86_wot_mode_unlock();
        return;
    }

    __atomic_store_n(&s_busy, true, __ATOMIC_RELEASE);
    bump_status_rev();

    /* Guard: refuse if USB Disk Mode (MSC) owns MicroSD */
    if (gt86_usb_msc_is_active()) {
        ESP_LOGW(TAG, "Cannot enter CAN Sniffer while USB Disk Mode is active");
        __atomic_store_n(&s_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        set_status_msg("USB DISK ACTIVE - EXIT USB FIRST");
        return;
    }

    ESP_LOGI(TAG, "Entering Passive CAN Sniffer mode (TWAI_MODE_LISTEN_ONLY)...");

    /* 1. Disarm WOT logger & stop Wi-Fi Web UI if running to avoid SD contention & RF heat */
    gt86_wot_set_armed(false);
    if (gt86_wifi_web_is_running()) {
        gt86_wifi_web_stop();
    }

    /* 2. Disable BLE, stop simulator if running, disable WOT & OBD polling */
    gt86_ble_set_enabled(false);
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    s_sim_was_running = gt86_can_sim_is_running();
    if (s_sim_was_running) {
        gt86_can_sim_stop();
    }
#else
    s_sim_was_running = false;
#endif
    gt86_can_set_wot_mode(false);
    gt86_can_set_obd_poll_enabled(false);

    /* 3. Allocate 384 KB PSRAM SPSC ring buffer & 16 KB I/O staging buffer */
    sniffer_frame_t *ring_alloc = (sniffer_frame_t *)heap_caps_malloc(
        SNIFFER_RING_CAP * sizeof(sniffer_frame_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_io_buf = (char *)heap_caps_malloc(SNIFFER_IO_BUF_SIZE,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ring_alloc || !s_io_buf) {
        ESP_LOGE(TAG, "Failed to allocate PSRAM buffers for CAN Sniffer");
        if (ring_alloc) { heap_caps_free(ring_alloc); }
        if (s_io_buf)   { heap_caps_free(s_io_buf); s_io_buf = NULL; }
        restore_normal_subsystems();
        __atomic_store_n(&s_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        set_status_msg("PSRAM ALLOC FAILED");
        return;
    }
    __atomic_store_n(&s_ring, ring_alloc, __ATOMIC_RELEASE);

    __atomic_store_n(&s_ring_head, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_ring_tail, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_rx_frames, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_fps_counter, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_dropped_frames, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_write_error, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_bus_fps, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&s_saved_frames, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&s_file_bytes, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&s_elapsed_s, 0U, __ATOMIC_RELAXED);
    if (s_status_mutex && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_filename[0] = '\0';
        xSemaphoreGive(s_status_mutex);
    }

    /* 4. Register raw RX callback and switch TWAI hardware to LISTEN_ONLY */
    gt86_can_register_raw_rx_cb(sniffer_raw_rx_cb);
    esp_err_t err = gt86_can_set_listen_only(true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gt86_can_set_listen_only(true) failed: %s", esp_err_to_name(err));
        gt86_can_register_raw_rx_cb(NULL);
        sniffer_frame_t *ring_free = __atomic_exchange_n(&s_ring, NULL, __ATOMIC_ACQ_REL);
        while (__atomic_load_n(&s_rx_cb_inflight, __ATOMIC_ACQUIRE) != 0U) {
            vTaskDelay(1);
        }
        if (ring_free) { heap_caps_free(ring_free); }
        if (s_io_buf)  { heap_caps_free(s_io_buf); s_io_buf = NULL; }
        restore_normal_subsystems();
        __atomic_store_n(&s_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        set_status_msg("TWAI LISTEN-ONLY FAILED");
        return;
    }

    __atomic_store_n(&s_active, true, __ATOMIC_RELEASE);
    gt86_wot_mode_unlock();

    /* 5. Probe/remount MicroSD & ensure /sdcard/canlog exists */
    bool sd_ok = ensure_sd_canlog_dir();
    __atomic_store_n(&s_busy, false, __ATOMIC_RELEASE);
    set_status_msg(sd_ok ? "READY (ZERO-TX)" : "NO SD CARD");
    ESP_LOGI(TAG, "Passive CAN Sniffer READY (sd=%d, ring=384KB PSRAM)", sd_ok ? 1 : 0);
}

static void do_exit_sniffer(void)
{
    if (!__atomic_load_n(&s_active, __ATOMIC_ACQUIRE)) {
        return;
    }

    __atomic_store_n(&s_busy, true, __ATOMIC_RELEASE);
    bump_status_rev();
    ESP_LOGI(TAG, "Exiting Passive CAN Sniffer mode...");

    /* 1. Stop recording, flush & close file cleanly */
    do_stop_log();

    /* 2. Unregister raw RX callback, detach s_ring atomically, wait for in-flight callbacks to drain */
    gt86_can_register_raw_rx_cb(NULL);
    sniffer_frame_t *ring_free = __atomic_exchange_n(&s_ring, NULL, __ATOMIC_ACQ_REL);
    while (__atomic_load_n(&s_rx_cb_inflight, __ATOMIC_ACQUIRE) != 0U) {
        vTaskDelay(1);
    }

    /* 3. Restore TWAI to NORMAL mode */
    esp_err_t err = gt86_can_set_listen_only(false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gt86_can_set_listen_only(false) failed: %s", esp_err_to_name(err));
    }

    /* 4. Free PSRAM buffers safely after producer drain */
    if (ring_free) { heap_caps_free(ring_free); }
    if (s_io_buf)  { heap_caps_free(s_io_buf); s_io_buf = NULL; }

    /* 5. Restore BLE, simulator & OBD polling from NVS */
    restore_normal_subsystems();

    __atomic_store_n(&s_active, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_bus_fps, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&s_busy, false, __ATOMIC_RELEASE);
    set_status_msg("IDLE");
    ESP_LOGI(TAG, "Passive CAN Sniffer exited; normal CAN/BLE/OBD restored");
}

/* ============================================================================
 * Core 0 On-Demand Background Worker Task (prio 4, stack 6144)
 * Created on Enter, self-deletes on Exit/failed Enter to reclaim 6 KB internal DRAM.
 * ============================================================================ */
static bool try_self_delete_if_idle(void)
{
    if (__atomic_load_n(&s_active, __ATOMIC_ACQUIRE) ||
        __atomic_load_n(&s_busy, __ATOMIC_ACQUIRE)) {
        return false;
    }
    if (s_worker_mutex && xSemaphoreTake(s_worker_mutex, portMAX_DELAY) == pdTRUE) {
        /* Check if a new Enter request arrived while we were exiting */
        uint32_t pending = ulTaskNotifyValueClear(NULL, 0);
        if (pending & SNIFFER_NOTIFY_ENTER) {
            xSemaphoreGive(s_worker_mutex);
            return false;
        }
        s_worker_task = NULL;
        xSemaphoreGive(s_worker_mutex);
        ESP_LOGI(TAG, "Sniffer worker task exited (6 KB internal DRAM reclaimed)");
        vTaskDelete(NULL);
        return true; /* unreachable */
    }
    return false;
}

static void sniffer_worker_task(void *arg)
{
    (void)arg;
    int64_t last_fps_us = esp_timer_get_time();

    for (;;) {
        bool rec = __atomic_load_n(&s_recording, __ATOMIC_ACQUIRE);
        bool act = __atomic_load_n(&s_active, __ATOMIC_ACQUIRE);
        TickType_t wait_ticks = rec ? pdMS_TO_TICKS(10) : (act ? pdMS_TO_TICKS(100) : portMAX_DELAY);

        uint32_t bits = 0;
        (void)xTaskNotifyWait(0, UINT32_MAX, &bits, wait_ticks);

        if (bits & SNIFFER_NOTIFY_EXIT) {
            do_exit_sniffer();
            if (!(bits & SNIFFER_NOTIFY_ENTER)) {
                (void)try_self_delete_if_idle();
                continue;
            }
        }
        if (bits & SNIFFER_NOTIFY_ENTER) {
            do_enter_sniffer();
            if (!__atomic_load_n(&s_active, __ATOMIC_ACQUIRE)) {
                (void)try_self_delete_if_idle();
                continue;
            }
        }
        if (bits & SNIFFER_NOTIFY_STOP_LOG) {
            do_stop_log();
        }
        if (bits & SNIFFER_NOTIFY_START_LOG) {
            do_start_log();
        }
        if (bits & SNIFFER_NOTIFY_TOGGLE_LOG) {
            if (__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE)) {
                do_stop_log();
            } else {
                do_start_log();
            }
        }

        int64_t now_us = esp_timer_get_time();

        /* Drain PSRAM ring buffer to MicroSD */
        if (__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE) && s_log_fp != NULL) {
            bool ok = drain_ring_buffer(512U);
            if (ok && s_io_len > 0U && (now_us - s_last_flush_us) >= 500000LL) {
                ok = flush_io_buf();
            }
            if (!ok) {
                do_stop_log();
            } else {
                __atomic_store_n(&s_elapsed_s,
                                 (uint32_t)((now_us - s_rec_start_us) / 1000000LL),
                                 __ATOMIC_RELAXED);
            }
        }

        /* Update 1 Hz bus frame rate counter while active */
        if (__atomic_load_n(&s_active, __ATOMIC_ACQUIRE)) {
            int64_t dt_us = now_us - last_fps_us;
            if (dt_us >= 1000000LL) {
                uint32_t cnt = __atomic_exchange_n(&s_fps_counter, 0U, __ATOMIC_ACQ_REL);
                uint32_t fps = (uint32_t)(((uint64_t)cnt * 1000000ULL) / (uint64_t)dt_us);
                __atomic_store_n(&s_bus_fps, fps, __ATOMIC_RELAXED);
                last_fps_us = now_us;
            }
        } else {
            last_fps_us = now_us;
            (void)try_self_delete_if_idle();
        }
    }
}

/* ============================================================================
 * Public API
 * ============================================================================ */
esp_err_t gt86_can_sniffer_init(void)
{
    if (s_status_mutex == NULL) {
        s_status_mutex = xSemaphoreCreateMutex();
        if (!s_status_mutex) {
            return ESP_ERR_NO_MEM;
        }
    }
    if (s_worker_mutex == NULL) {
        s_worker_mutex = xSemaphoreCreateMutex();
        if (!s_worker_mutex) {
            return ESP_ERR_NO_MEM;
        }
    }
    /* On-demand worker task: allocated on Enter, freed on Exit (0 B DRAM at idle) */
    return ESP_OK;
}

void gt86_can_sniffer_request_enter(void)
{
    if (!s_worker_mutex) {
        if (gt86_can_sniffer_init() != ESP_OK) {
            return;
        }
    }
    if (xSemaphoreTake(s_worker_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (s_worker_task == NULL) {
            BaseType_t ok = xTaskCreatePinnedToCore(
                sniffer_worker_task,
                "gt86_sniffer",
                6144,
                NULL,
                4,
                &s_worker_task,
                0 /* Core 0 */
            );
            if (ok != pdPASS) {
                s_worker_task = NULL;
                xSemaphoreGive(s_worker_mutex);
                ESP_LOGE(TAG, "Failed to create on-demand gt86_sniffer task");
                set_status_msg("TASK ALLOC FAILED");
                return;
            }
        }
        xTaskNotify(s_worker_task, SNIFFER_NOTIFY_ENTER, eSetBits);
        xSemaphoreGive(s_worker_mutex);
    }
}

static void sniffer_notify_if_running(uint32_t bit)
{
    if (!s_worker_mutex) return;
    if (xSemaphoreTake(s_worker_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (s_worker_task != NULL) {
            xTaskNotify(s_worker_task, bit, eSetBits);
        }
        xSemaphoreGive(s_worker_mutex);
    }
}

void gt86_can_sniffer_request_exit(void)
{
    sniffer_notify_if_running(SNIFFER_NOTIFY_EXIT);
}

void gt86_can_sniffer_request_start_log(void)
{
    sniffer_notify_if_running(SNIFFER_NOTIFY_START_LOG);
}

void gt86_can_sniffer_request_stop_log(void)
{
    sniffer_notify_if_running(SNIFFER_NOTIFY_STOP_LOG);
}

void gt86_can_sniffer_request_toggle_log(void)
{
    sniffer_notify_if_running(SNIFFER_NOTIFY_TOGGLE_LOG);
}

void gt86_can_sniffer_set_filter(uint8_t filter_mode)
{
    if (__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE)) {
        return;
    }
    uint8_t m = (filter_mode == GT86_SNIFFER_FILTER_DIAG)
                ? GT86_SNIFFER_FILTER_DIAG
                : GT86_SNIFFER_FILTER_ALL;
    __atomic_store_n(&s_filter_mode, m, __ATOMIC_RELEASE);
    bump_status_rev();
}

void gt86_can_sniffer_set_format(uint8_t format_mode)
{
    if (__atomic_load_n(&s_recording, __ATOMIC_ACQUIRE)) {
        return;
    }
    uint8_t m = (format_mode == GT86_SNIFFER_FMT_CANDUMP)
                ? GT86_SNIFFER_FMT_CANDUMP
                : GT86_SNIFFER_FMT_CSV;
    __atomic_store_n(&s_format_mode, m, __ATOMIC_RELEASE);
    bump_status_rev();
}

bool gt86_can_sniffer_is_active(void)
{
    return __atomic_load_n(&s_active, __ATOMIC_ACQUIRE) ||
           __atomic_load_n(&s_busy, __ATOMIC_ACQUIRE);
}

uint32_t gt86_can_sniffer_get_rev(void)
{
    return __atomic_load_n(&s_status_rev, __ATOMIC_ACQUIRE);
}

void gt86_can_sniffer_get_status(gt86_can_sniffer_status_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->rev            = __atomic_load_n(&s_status_rev, __ATOMIC_ACQUIRE);
    out->active         = __atomic_load_n(&s_active, __ATOMIC_ACQUIRE);
    out->recording      = __atomic_load_n(&s_recording, __ATOMIC_ACQUIRE);
    out->sd_ready       = __atomic_load_n(&s_sd_ready, __ATOMIC_RELAXED);
    out->busy           = __atomic_load_n(&s_busy, __ATOMIC_ACQUIRE);
    out->filter_mode    = __atomic_load_n(&s_filter_mode, __ATOMIC_RELAXED);
    out->format_mode    = __atomic_load_n(&s_format_mode, __ATOMIC_RELAXED);
    out->bus_fps        = __atomic_load_n(&s_bus_fps, __ATOMIC_RELAXED);
    out->rx_frames      = __atomic_load_n(&s_rx_frames, __ATOMIC_RELAXED);
    out->saved_frames   = __atomic_load_n(&s_saved_frames, __ATOMIC_RELAXED);
    out->dropped_frames = __atomic_load_n(&s_dropped_frames, __ATOMIC_RELAXED);
    out->file_bytes     = __atomic_load_n(&s_file_bytes, __ATOMIC_RELAXED);
    out->elapsed_s      = __atomic_load_n(&s_elapsed_s, __ATOMIC_RELAXED);

    if (s_status_mutex && xSemaphoreTake(s_status_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        snprintf(out->filename, sizeof(out->filename), "%.47s", s_filename);
        snprintf(out->status_msg, sizeof(out->status_msg), "%.63s", s_status_msg);
        xSemaphoreGive(s_status_mutex);
    }
}
