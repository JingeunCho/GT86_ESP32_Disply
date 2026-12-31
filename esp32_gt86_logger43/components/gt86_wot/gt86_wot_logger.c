/**
 * @file gt86_wot_logger.c
 * @brief High-Speed (20-25 Hz) PSRAM-Buffered WOT / Virtual Dyno CSV Logger
 *
 * Outputs OFTv2 / datazap.me / Virtual Dyno compatible CSV files to MicroSD (/sdcard/wot)
 * or SPIFFS (/spiffs) fallback without blocking CAN RX or LVGL UI during active pulls.
 */

#include "gt86_wot.h"
#include "gt86_display.h"
#include "gt86_settings.h"
#include "gt86_can.h"
#include "gt86_trip_fuel.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "nvs.h"

static const char *TAG = "GT86_WOT";

/* Trigger & buffer tuning */
#define WOT_PRE_RING_CAP        50U     /* ~2.0s pre-trigger at 25 Hz */
#define WOT_REC_BUF_CAP         3000U   /* ~120s at 25 Hz (~264 KB in 8 MB PSRAM) */
#define WOT_MIN_SAMPLE_US       40000LL /* 40 ms -> 25 Hz max capture rate */
#define WOT_TRIGGER_TPS_PCT     85.0f   /* E-throttle WOT reads 90..97% */
#define WOT_TRIGGER_RPM         3000U
#define WOT_TRIGGER_SPEED_KMH   30.0f   /* Prevent stationary neutral rev-blips from triggering */
#define WOT_RELEASE_TPS_PCT     50.0f
#define WOT_POST_TAIL_US        3000000LL /* +3.0s after last WOT point */
#define WOT_SAVED_BANNER_US     5000000LL /* 5.0s SAVED confirmation banner */

#define WOT_NVS_NS              "gt86_wot"
#define WOT_NVS_KEY_SEQ         "wot_seq"

typedef struct {
    int64_t  ts_us;
    uint16_t rpm;
    uint8_t  gear;
    uint8_t  pad;
    float    throttle_pct;
    float    accel_pedal_pct;
    float    maf_voltage;
    float    engine_load;
    float    knock_corr_deg;
    float    intake_temp_c;
    float    ign_adv_deg;
    float    r_afr;
    float    stft_pct;
    float    ltft_pct;
    float    iam;
    float    flkc_deg;
    float    c_afr;
    float    maf_gps;
    float    fbkc_deg;
    float    oil_temp_c;
    float    water_temp_c;
    float    speed_kmh;
    float    vvt_int_r_deg;
    float    vvt_int_l_deg;
    float    vvt_exh_r_deg;
    float    vvt_exh_l_deg;
} wot_sample_t;

static SemaphoreHandle_t s_wot_mutex      = NULL;
static TaskHandle_t      s_saver_task     = NULL;

static wot_sample_t     *s_pre_ring       = NULL;
static uint32_t          s_pre_head       = 0;
static uint32_t          s_pre_count      = 0;

static wot_sample_t     *s_rec_buf        = NULL;
static uint32_t          s_rec_count      = 0;

/* Snapshot swapped O(1) for background SD flush */
#define WOT_CSV_IOBUF_SIZE      8192U
static wot_sample_t     *s_save_buf       = NULL;
static char             *s_csv_iobuf      = NULL;
static uint32_t          s_save_count     = 0;
static uint8_t           s_save_gear      = 0;
static uint16_t          s_save_peak_rpm  = 0;
static bool              s_save_busy      = false;
static char              s_del_name[48]   = {0};

/* Bitmask notifications for Core 0 WOT worker task (non-blocking for LVGL Core 1 & Telem prio-6) */
#define WOT_NOTIFY_SAVE         (1UL << 0)
#define WOT_NOTIFY_REMOUNT_SD   (1UL << 1)
#define WOT_NOTIFY_WIFI_TOGGLE  (1UL << 2)
#define WOT_NOTIFY_WIFI_STOP    (1UL << 3)
#define WOT_NOTIFY_LIST_REFRESH (1UL << 4)
#define WOT_NOTIFY_DELETE       (1UL << 5)
#define WOT_NOTIFY_USB_MSC_TOG  (1UL << 6)
#define WOT_NOTIFY_USB_MSC_STOP (1UL << 7)
#define WOT_NOTIFY_REBOOT       (1UL << 8)

static gt86_wot_state_t  s_state          = GT86_WOT_STATE_IDLE;
static bool              s_armed_req      = false;
static bool              s_auto_trigger_en = true;
static int64_t           s_last_sample_us = 0;
static int64_t           s_rec_start_us   = 0;
static int64_t           s_last_wot_us    = 0;
static int64_t           s_saved_at_us    = 0;
static uint16_t          s_peak_rpm       = 0;
static float             s_peak_maf       = 0.0f;
static uint8_t           s_pull_gear      = 0;
static float             s_actual_hz      = 0.0f;
static uint32_t          s_log_count      = 0;
static uint32_t          s_wot_seq        = 0;
static bool              s_manual_rec     = false;
static char              s_cur_filename[48] = "--";
static char              s_status_msg[48]   = "";

static volatile bool     s_time_synced    = false;
static volatile int      s_tz_offset_min  = 540; /* Default KST UTC+9 */

static uint32_t load_and_inc_seq(void)
{
    nvs_handle_t h;
    uint32_t seq = s_wot_seq;
    if (nvs_open(WOT_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        (void)nvs_get_u32(h, WOT_NVS_KEY_SEQ, &seq);
        seq++;
        (void)nvs_set_u32(h, WOT_NVS_KEY_SEQ, seq);
        (void)nvs_commit(h);
        nvs_close(h);
    } else {
        seq++;
    }
    s_wot_seq = seq;
    return seq;
}

static void build_filename(char *name_out, size_t name_sz, uint32_t seq, uint8_t gear, uint16_t peak_rpm)
{
    char gbuf[8];
    if (gear >= 1U && gear <= 6U) {
        snprintf(gbuf, sizeof(gbuf), "%uG", (unsigned)gear);
    } else {
        snprintf(gbuf, sizeof(gbuf), "NG");
    }

    if (s_time_synced) {
        time_t now_utc = time(NULL);
        time_t local_t = now_utc + (time_t)s_tz_offset_min * 60;
        struct tm tm_loc;
        gmtime_r(&local_t, &tm_loc);
        unsigned yr = (unsigned)((tm_loc.tm_year + 1900) % 100); /* YY (25 chars total -> fits 32B SPIFFS!) */
        unsigned mo = (unsigned)((tm_loc.tm_mon + 1) % 100);
        unsigned dy = (unsigned)(tm_loc.tm_mday % 100);
        unsigned hr = (unsigned)(tm_loc.tm_hour % 100);
        unsigned mn = (unsigned)(tm_loc.tm_min % 100);
        unsigned sc = (unsigned)(tm_loc.tm_sec % 100);
        snprintf(name_out, name_sz, "%02u%02u%02u_%02u%02u%02u_W%03u_%.2s.csv",
                 yr, mo, dy, hr, mn, sc,
                 (unsigned)(seq % 1000U), gbuf);
    } else {
        snprintf(name_out, name_sz, "WOT_%03u_%.2s_%urpm.csv",
                 (unsigned)(seq % 1000U), gbuf, (unsigned)peak_rpm);
    }
}

static void wot_push_log_list_to_ui(void)
{
    if (!gt86_storage_is_sd()) {
        (void)gt86_storage_remount_sd();
    }
    static gt86_wot_file_entry_t entries[GT86_UI_WOT_MAX_FILES];
    static gt86_ui_wot_log_list_t ui_list;
    uint32_t cnt = gt86_storage_list_logs(entries, GT86_UI_WOT_MAX_FILES);

    memset(&ui_list, 0, sizeof(ui_list));
    ui_list.count       = (uint8_t)cnt;
    ui_list.sd_mounted  = gt86_storage_is_sd();
    ui_list.free_mb     = gt86_storage_free_mb();
    ui_list.wifi_active = gt86_wifi_web_is_running();
    gt86_wifi_web_get_ip(ui_list.wifi_info, sizeof(ui_list.wifi_info));
    for (uint32_t i = 0; i < cnt; i++) {
        memcpy(ui_list.files[i].name, entries[i].name, sizeof(ui_list.files[i].name));
        ui_list.files[i].name[sizeof(ui_list.files[i].name) - 1] = '\0';
        ui_list.files[i].size_bytes = entries[i].size_bytes;
    }

    if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
        s_log_count = cnt;
        xSemaphoreGive(s_wot_mutex);
    }
    gt86_display_set_wot_log_list(&ui_list);
}

static void execute_wot_save(void)
{
    uint32_t count = 0;
    uint8_t  gear = 0;
    uint16_t peak_rpm = 0;
    wot_sample_t *save_ptr = NULL;

    if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
        count    = s_save_count;
        gear     = s_save_gear;
        peak_rpm = s_save_peak_rpm;
        save_ptr = s_save_buf;
        xSemaphoreGive(s_wot_mutex);
    }

    char path[96] = {0};
    char name[48] = {0};
    bool ok = false;

    if (count > 0 && save_ptr != NULL && gt86_storage_is_ready()) {
        /* Run NVS sequence increment & filename generation off telemetry mutex */
        uint32_t seq = load_and_inc_seq();
        build_filename(name, sizeof(name), seq, gear, peak_rpm);
        snprintf(path, sizeof(path), "%s/%s", gt86_storage_dir(), name);

        FILE *fp = fopen(path, "w");
        if (fp != NULL) {
            if (s_csv_iobuf != NULL) {
                setvbuf(fp, s_csv_iobuf, _IOFBF, WOT_CSV_IOBUF_SIZE);
            }
            /* OFTv2 / datazap.me / Virtual Dyno compatible 3-line header (27 data channels: C + F temps) */
            fprintf(fp, "Procede Data Log\r\n");
            fprintf(fp, "OpenFlash Data File 1\r\n");
            fprintf(fp, "27\r\n");
            fprintf(fp,
                    "Time[s],Engine Speed,Throttle,MAF Voltage,Engine Load,Knock Corr.,"
                    "Intake Air T,Ignition adv,AFR,ST Fuel Trim,LT Fuel Trim,Adv Multiplier,"
                    "FLKC,Command AFR,MAF,FBKC,Oil Temp,Coolant Temp,Vehicle Speed,Gear,"
                    "Accel Pedal,VVT Int R,VVT Int L,VVT Exh R,VVT Exh L,"
                    "Intake Air T (F),Oil Temp (F),Coolant Temp (F)\r\n");

            int64_t t0 = save_ptr[0].ts_us;
            for (uint32_t i = 0; i < count; i++) {
                const wot_sample_t *s = &save_ptr[i];
                float t_s = (float)(s->ts_us - t0) * 1e-6f;
                float iat_f   = s->intake_temp_c * 1.8f + 32.0f;
                float oil_f   = s->oil_temp_c    * 1.8f + 32.0f;
                float water_f = s->water_temp_c  * 1.8f + 32.0f;
                if (fprintf(fp,
                        "%.2f,%u,%.1f,%.2f,%.2f,%.2f,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,"
                        "%.2f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%u,%.1f,%.1f,%.1f,%.1f,%.1f,"
                        "%.1f,%.1f,%.1f\r\n",
                        t_s,
                        (unsigned)s->rpm,
                        s->throttle_pct,
                        s->maf_voltage,
                        s->engine_load,
                        s->knock_corr_deg,
                        s->intake_temp_c,
                        s->ign_adv_deg,
                        s->r_afr,
                        s->stft_pct,
                        s->ltft_pct,
                        s->iam,
                        s->flkc_deg,
                        s->c_afr,
                        s->maf_gps,
                        s->fbkc_deg,
                        s->oil_temp_c,
                        s->water_temp_c,
                        s->speed_kmh,
                        (unsigned)s->gear,
                        s->accel_pedal_pct,
                        s->vvt_int_r_deg,
                        s->vvt_int_l_deg,
                        s->vvt_exh_r_deg,
                        s->vvt_exh_l_deg,
                        iat_f,
                        oil_f,
                        water_f) < 0) {
                    break;
                }
                if ((i & 63U) == 63U) {
                    vTaskDelay(1);
                }
            }
            bool write_err = (ferror(fp) != 0);
            int close_rc = fclose(fp);
            if (!write_err && close_rc == 0) {
                ok = true;
                ESP_LOGI(TAG, "Saved WOT CSV: %s (%lu samples)", path, (unsigned long)count);
            } else {
                ESP_LOGE(TAG, "Write/close error on CSV: %s (ENOSPC?)", path);
            }
        } else {
            ESP_LOGE(TAG, "Failed to open CSV for writing: %s", path);
        }
    }

    uint32_t new_cnt = gt86_storage_count_logs();
    if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
        s_log_count   = new_cnt;
        s_saved_at_us = esp_timer_get_time();
        if (ok) {
            memcpy(s_cur_filename, name, sizeof(s_cur_filename));
            s_cur_filename[sizeof(s_cur_filename) - 1] = '\0';
            snprintf(s_status_msg, sizeof(s_status_msg), "SAVED (%lu rows)", (unsigned long)count);
            s_state = s_armed_req ? GT86_WOT_STATE_SAVED : GT86_WOT_STATE_IDLE;
        } else {
            snprintf(s_status_msg, sizeof(s_status_msg), "SAVE ERROR (STORAGE FULL?)");
            s_state = s_armed_req ? GT86_WOT_STATE_ARMED : GT86_WOT_STATE_IDLE;
        }
        s_save_count = 0;
        s_save_busy  = false;
        xSemaphoreGive(s_wot_mutex);
    }
}

static bool is_wot_save_pending(void)
{
    bool busy = false;
    if (s_wot_mutex && xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        busy = s_save_busy;
        xSemaphoreGive(s_wot_mutex);
    }
    return busy;
}

static void wot_saver_task(void *arg)
{
    (void)arg;
    while (1) {
        uint32_t bits = 0;
        (void)xTaskNotifyWait(0, 0xFFFFFFFFUL, &bits, pdMS_TO_TICKS(250));

        /* Flush deferred Core 1 NVS commits and Core 0 prio-9 CAN SPIFFS logs on prio-3 worker */
        gt86_settings_flush_pending_nvs();
        gt86_trip_fuel_flush_pending_nvs();
        gt86_can_flush_pending_logs();

        if (bits == 0U) {
            continue;
        }

        if (bits & WOT_NOTIFY_REBOOT) {
            gt86_settings_flush_pending_nvs_now();
            gt86_trip_fuel_flush_pending_nvs();
            vTaskDelay(pdMS_TO_TICKS(20));
            ESP_LOGW(TAG, "Pre-reboot NVS flush complete; restarting ESP32...");
            esp_restart();
        }

        if (bits & WOT_NOTIFY_USB_MSC_STOP) {
            gt86_usb_msc_stop();
            if (is_wot_save_pending()) {
                execute_wot_save();
            }
            uint32_t cnt = gt86_storage_count_logs();
            if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
                s_log_count = cnt;
                xSemaphoreGive(s_wot_mutex);
            }
        } else if (bits & WOT_NOTIFY_USB_MSC_TOG) {
            if (gt86_usb_msc_is_active()) {
                gt86_usb_msc_stop();
                if (is_wot_save_pending()) {
                    execute_wot_save();
                }
                uint32_t cnt = gt86_storage_count_logs();
                if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
                    s_log_count = cnt;
                    xSemaphoreGive(s_wot_mutex);
                }
            } else {
                gt86_wot_set_armed(false);
                /* Flush any pending WOT save BEFORE unmounting MicroSD for USB MSC */
                if ((bits & WOT_NOTIFY_SAVE) || is_wot_save_pending()) {
                    execute_wot_save();
                    bits &= ~WOT_NOTIFY_SAVE;
                    (void)ulTaskNotifyValueClear(NULL, WOT_NOTIFY_SAVE);
                }
                (void)gt86_usb_msc_start();
            }
        }

        if (bits & WOT_NOTIFY_WIFI_STOP) {
            gt86_wifi_web_stop();
        } else if (bits & WOT_NOTIFY_WIFI_TOGGLE) {
            if (!gt86_usb_msc_is_active() && !gt86_can_sniffer_is_active()) {
                (void)gt86_wifi_web_toggle();
            }
        }

        if (bits & WOT_NOTIFY_DELETE) {
            char del_name[48] = {0};
            if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
                memcpy(del_name, s_del_name, sizeof(del_name));
                del_name[sizeof(del_name) - 1] = '\0';
                s_del_name[0] = '\0';
                xSemaphoreGive(s_wot_mutex);
            }
            if (del_name[0] != '\0') {
                (void)gt86_storage_delete_log(del_name);
            }
            wot_push_log_list_to_ui();
        } else if (bits & WOT_NOTIFY_LIST_REFRESH) {
            wot_push_log_list_to_ui();
        }

        if (bits & WOT_NOTIFY_REMOUNT_SD) {
            if (!gt86_storage_is_sd()) {
                (void)gt86_storage_remount_sd();
            }
            uint32_t cnt = gt86_storage_count_logs();
            if (xSemaphoreTake(s_wot_mutex, portMAX_DELAY) == pdTRUE) {
                s_log_count = cnt;
                xSemaphoreGive(s_wot_mutex);
            }
        }

        if (!(bits & WOT_NOTIFY_SAVE)) {
            continue;
        }

        /* Defer WOT CSV flush if USB MSC currently owns MicroSD */
        if (gt86_usb_msc_is_active()) {
            ESP_LOGW(TAG, "USB MSC active; deferring WOT CSV save until USB Disk Mode exits");
            continue;
        }

        execute_wot_save();
    }
}

static void start_recording_locked(int64_t now_us, bool manual)
{
    s_rec_count    = 0;
    s_peak_rpm     = 0;
    s_peak_maf     = 0.0f;
    s_pull_gear    = 0;
    s_manual_rec   = manual;
    s_last_wot_us  = now_us;

    /* Prepend up to 2.0s of pre-trigger ring buffer samples */
    if (s_pre_ring && s_rec_buf && s_pre_count > 0) {
        uint32_t start_idx = (s_pre_count == WOT_PRE_RING_CAP) ? s_pre_head : 0;
        for (uint32_t i = 0; i < s_pre_count && s_rec_count < WOT_REC_BUF_CAP; i++) {
            uint32_t idx = (start_idx + i) % WOT_PRE_RING_CAP;
            s_rec_buf[s_rec_count++] = s_pre_ring[idx];
        }
    }
    s_pre_head  = 0;
    s_pre_count = 0;

    s_rec_start_us = (s_rec_count > 0) ? s_rec_buf[0].ts_us : now_us;
    s_state        = GT86_WOT_STATE_REC;
    snprintf(s_status_msg, sizeof(s_status_msg), manual ? "MANUAL RECORDING" : "WOT PULL RECORDING");
    snprintf(s_cur_filename, sizeof(s_cur_filename), "RECORDING...");
}

static void finish_recording_locked(void)
{
    if (s_rec_count < 5U || !s_save_buf || !s_rec_buf || !gt86_storage_is_ready() || s_save_busy) {
        if (s_save_busy) {
            ESP_LOGW(TAG, "Previous WOT CSV flush still busy; dropping overlap pull");
        }
        s_rec_count = 0;
        s_state     = s_armed_req ? GT86_WOT_STATE_ARMED : GT86_WOT_STATE_IDLE;
        s_status_msg[0] = '\0';
        return;
    }

    /* O(1) double-buffer pointer swap: avoids 312 KB PSRAM memcpy & NVS flash stall under mutex */
    wot_sample_t *tmp = s_save_buf;
    s_save_buf        = s_rec_buf;
    s_rec_buf         = tmp;

    s_save_count    = s_rec_count;
    s_save_gear     = s_pull_gear;
    s_save_peak_rpm = s_peak_rpm;
    s_save_busy     = true;
    s_rec_count     = 0;
    s_state         = GT86_WOT_STATE_SAVING;
    snprintf(s_status_msg, sizeof(s_status_msg), "SAVING TO %s...", gt86_storage_is_sd() ? "SD" : "FLASH");

    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_SAVE, eSetBits);
    }
}

esp_err_t gt86_wot_init(void)
{
    if (s_wot_mutex != NULL) {
        return ESP_OK;
    }

    s_wot_mutex = xSemaphoreCreateMutex();
    if (!s_wot_mutex) {
        return ESP_ERR_NO_MEM;
    }

    (void)gt86_storage_init();
    gt86_wifi_web_init();
    s_log_count = gt86_storage_count_logs();

    /* Allocate recording, pre-trigger & 8 KB CSV stdio buffers in 8 MB Octal PSRAM */
    s_pre_ring  = (wot_sample_t *)heap_caps_calloc(WOT_PRE_RING_CAP, sizeof(wot_sample_t),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_rec_buf   = (wot_sample_t *)heap_caps_calloc(WOT_REC_BUF_CAP, sizeof(wot_sample_t),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_save_buf  = (wot_sample_t *)heap_caps_calloc(WOT_REC_BUF_CAP, sizeof(wot_sample_t),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_csv_iobuf = (char *)heap_caps_malloc(WOT_CSV_IOBUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!s_pre_ring || !s_rec_buf || !s_save_buf) {
        ESP_LOGE(TAG, "PSRAM allocation failed for WOT buffers!");
        return ESP_ERR_NO_MEM;
    }

    /* Read last sequence number from NVS */
    nvs_handle_t h;
    if (nvs_open(WOT_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        (void)nvs_get_u32(h, WOT_NVS_KEY_SEQ, &s_wot_seq);
        nvs_close(h);
    }

    xTaskCreatePinnedToCore(wot_saver_task, "wot_saver", 6144, NULL, 3, &s_saver_task, 0);
    ESP_LOGI(TAG, "WOT Logger ready (%s, %lu existing CSVs, PSRAM cap=%u rows)",
             gt86_storage_is_sd() ? "MicroSD" : "SPIFFS",
             (unsigned long)s_log_count, (unsigned)WOT_REC_BUF_CAP);
    return ESP_OK;
}

void gt86_wot_set_armed(bool armed)
{
    if (!s_wot_mutex) return;

    if (xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_armed_req = armed;
        if (armed) {
            if (s_state == GT86_WOT_STATE_IDLE) {
                s_state     = GT86_WOT_STATE_ARMED;
                s_pre_head  = 0;
                s_pre_count = 0;
                s_status_msg[0] = '\0';
            }
        } else {
            if (s_state == GT86_WOT_STATE_REC || s_state == GT86_WOT_STATE_POST) {
                finish_recording_locked();
            } else if (s_state == GT86_WOT_STATE_ARMED || s_state == GT86_WOT_STATE_SAVED) {
                s_state     = GT86_WOT_STATE_IDLE;
                s_pre_head  = 0;
                s_pre_count = 0;
            }
        }
        xSemaphoreGive(s_wot_mutex);
    }

    /* Offload SD remount & directory scan to Core 0 worker task (never block Core 1 LVGL!) */
    if (armed && s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_REMOUNT_SD, eSetBits);
    }
}

void gt86_wot_request_wifi_toggle(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_WIFI_TOGGLE, eSetBits);
    }
}

void gt86_wot_request_wifi_stop(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_WIFI_STOP, eSetBits);
    }
}

void gt86_wot_refresh_log_count(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_REMOUNT_SD, eSetBits);
    }
}

void gt86_wot_request_list_refresh(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_LIST_REFRESH, eSetBits);
    }
}

void gt86_wot_request_log_delete(const char *filename)
{
    if (!filename || filename[0] == '\0' || !s_wot_mutex || !s_saver_task) return;
    if (xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        snprintf(s_del_name, sizeof(s_del_name), "%.47s", filename);
        xSemaphoreGive(s_wot_mutex);
        xTaskNotify(s_saver_task, WOT_NOTIFY_DELETE, eSetBits);
    }
}

void gt86_wot_request_usb_msc_toggle(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_USB_MSC_TOG, eSetBits);
    }
}

void gt86_wot_request_usb_msc_stop(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_USB_MSC_STOP, eSetBits);
    }
}

void gt86_wot_request_reboot(void)
{
    if (s_saver_task) {
        xTaskNotify(s_saver_task, WOT_NOTIFY_REBOOT, eSetBits);
    } else {
        esp_restart();
    }
}

void gt86_wot_manual_toggle(void)
{
    if (!s_wot_mutex) return;
    int64_t now_us = esp_timer_get_time();

    if (xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (s_state == GT86_WOT_STATE_ARMED || s_state == GT86_WOT_STATE_SAVED) {
            start_recording_locked(now_us, true);
        } else if (s_state == GT86_WOT_STATE_REC || s_state == GT86_WOT_STATE_POST) {
            finish_recording_locked();
        }
        xSemaphoreGive(s_wot_mutex);
    }
}

void gt86_wot_auto_toggle(void)
{
    if (!s_wot_mutex) return;

    if (xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_auto_trigger_en = !s_auto_trigger_en;
        ESP_LOGI(TAG, "WOT auto-trigger %s", s_auto_trigger_en ? "ENABLED" : "DISABLED (Monitor-only)");
        xSemaphoreGive(s_wot_mutex);
    }
}

void gt86_wot_feed_sample(const gt86_telemetry_t *t)
{
    if (!t || !s_wot_mutex) return;
    int64_t now_us = esp_timer_get_time();

    /* Cap capture rate at 25 Hz (40 ms) */
    if ((now_us - s_last_sample_us) < WOT_MIN_SAMPLE_US) {
        return;
    }

    if (xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(5)) != pdTRUE) {
        return;
    }

    if (s_state == GT86_WOT_STATE_IDLE || s_state == GT86_WOT_STATE_SAVING) {
        xSemaphoreGive(s_wot_mutex);
        return;
    }

    if (s_state == GT86_WOT_STATE_SAVED) {
        if ((now_us - s_saved_at_us) >= WOT_SAVED_BANNER_US) {
            s_state = s_armed_req ? GT86_WOT_STATE_ARMED : GT86_WOT_STATE_IDLE;
            s_status_msg[0] = '\0';
            if (s_state == GT86_WOT_STATE_IDLE) {
                xSemaphoreGive(s_wot_mutex);
                return;
            }
        } else {
            xSemaphoreGive(s_wot_mutex);
            return;
        }
    }

    int64_t dt_us = now_us - s_last_sample_us;
    s_last_sample_us = now_us;
    if (dt_us > 10000LL && dt_us < 1000000LL) {
        float inst_hz = 1000000.0f / (float)dt_us;
        s_actual_hz = (s_actual_hz < 1.0f) ? inst_hz : (s_actual_hz * 0.85f + inst_hz * 0.15f);
    }

    wot_sample_t smp = {
        .ts_us           = now_us,
        .rpm             = t->rpm,
        .gear            = t->gear,
        .throttle_pct    = t->throttle_pct,
        .accel_pedal_pct = t->throttle_pct,
        .maf_voltage     = t->maf_voltage,
        .engine_load     = (t->engine_load > 0.0f)
                           ? t->engine_load
                           : ((t->rpm > 100U) ? (t->maf_gps * 60.0f / (float)t->rpm) : 0.0f),
        .knock_corr_deg  = t->knock_corr_deg,
        .intake_temp_c   = t->intake_temp_c,
        .ign_adv_deg     = t->ign_adv_deg,
        .r_afr           = t->r_afr,
        .stft_pct        = t->stft_pct,
        .ltft_pct        = t->ltft_pct,
        .iam             = t->iam_valid ? t->iam : 0.0f,
        .flkc_deg        = t->flkc_deg,
        .c_afr           = t->c_afr,
        .maf_gps         = t->maf_gps,
        .fbkc_deg        = t->fbkc_deg,
        .oil_temp_c      = t->oil_temp_c,
        .water_temp_c    = t->water_temp_c,
        .speed_kmh       = t->speed_kmh,
        .vvt_int_r_deg   = t->vvt_int_r_deg,
        .vvt_int_l_deg   = t->vvt_int_l_deg,
        .vvt_exh_r_deg   = t->vvt_exh_r_deg,
        .vvt_exh_l_deg   = t->vvt_exh_l_deg,
    };

    if (s_state == GT86_WOT_STATE_ARMED) {
        /* Check auto-trigger BEFORE appending to pre-ring so trigger sample is not duplicated */
        if (s_auto_trigger_en &&
            t->throttle_pct >= WOT_TRIGGER_TPS_PCT &&
            t->rpm >= WOT_TRIGGER_RPM &&
            t->speed_kmh >= WOT_TRIGGER_SPEED_KMH) {
            start_recording_locked(now_us, false);
        } else if (s_pre_ring) {
            /* Maintain 2.0s pre-trigger ring buffer */
            s_pre_ring[s_pre_head] = smp;
            s_pre_head = (s_pre_head + 1U) % WOT_PRE_RING_CAP;
            if (s_pre_count < WOT_PRE_RING_CAP) {
                s_pre_count++;
            }
        }
    }

    if (s_state == GT86_WOT_STATE_REC || s_state == GT86_WOT_STATE_POST) {
        if (s_rec_buf && s_rec_count < WOT_REC_BUF_CAP) {
            s_rec_buf[s_rec_count++] = smp;
        }
        if (t->rpm > s_peak_rpm) {
            s_peak_rpm = t->rpm;
            if (t->gear >= 1U && t->gear <= 6U) {
                s_pull_gear = t->gear;
            }
        }
        if (t->maf_gps > s_peak_maf) {
            s_peak_maf = t->maf_gps;
        }

        if (!s_manual_rec) {
            if (t->throttle_pct >= WOT_TRIGGER_TPS_PCT) {
                /* Still at WOT -> keep updating reference timestamp */
                s_last_wot_us = now_us;
                if (s_state == GT86_WOT_STATE_POST) {
                    s_state = GT86_WOT_STATE_REC;
                    snprintf(s_status_msg, sizeof(s_status_msg), "WOT PULL RECORDING");
                }
            } else if (t->throttle_pct < WOT_RELEASE_TPS_PCT) {
                if (s_state == GT86_WOT_STATE_REC) {
                    s_state = GT86_WOT_STATE_POST;
                    snprintf(s_status_msg, sizeof(s_status_msg), "POST-WOT TAIL (+3.0s)");
                }
                if ((now_us - s_last_wot_us) >= WOT_POST_TAIL_US) {
                    finish_recording_locked();
                }
            }
        }

        if (s_rec_count >= WOT_REC_BUF_CAP) {
            finish_recording_locked();
        }
    }

    xSemaphoreGive(s_wot_mutex);
}

void gt86_wot_get_status(gt86_wot_status_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!s_wot_mutex) return;

    int64_t now_us = esp_timer_get_time();
    if (xSemaphoreTake(s_wot_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        out->state        = s_state;
        out->peak_rpm     = s_peak_rpm;
        out->peak_maf_gps = s_peak_maf;
        out->sample_count = s_rec_count;
        out->actual_hz    = s_actual_hz;
        out->log_count    = s_log_count;
        out->sd_mounted      = gt86_storage_is_sd();
        out->wifi_active     = gt86_wifi_web_is_running();
        out->auto_trigger_en = s_auto_trigger_en;
        out->time_synced     = s_time_synced;
        memcpy(out->filename, s_cur_filename, sizeof(out->filename));
        out->filename[sizeof(out->filename) - 1] = '\0';
        char winfo[48] = {0};
        gt86_wifi_web_get_ip(winfo, sizeof(winfo));
        if (out->wifi_active || winfo[0] != '\0') {
            memcpy(out->status_msg, winfo, sizeof(out->status_msg));
            out->status_msg[sizeof(out->status_msg) - 1] = '\0';
        } else {
            memcpy(out->status_msg, s_status_msg, sizeof(out->status_msg));
            out->status_msg[sizeof(out->status_msg) - 1] = '\0';
        }

        if (s_state == GT86_WOT_STATE_REC || s_state == GT86_WOT_STATE_POST) {
            out->elapsed_s = (float)(now_us - s_rec_start_us) * 1e-6f;
        }
        if (s_state == GT86_WOT_STATE_POST) {
            int64_t rem_us = WOT_POST_TAIL_US - (now_us - s_last_wot_us);
            out->post_remain_s = (rem_us > 0) ? ((float)rem_us * 1e-6f) : 0.0f;
        }
        xSemaphoreGive(s_wot_mutex);
    }
}

bool gt86_wot_is_time_synced(void)
{
    return s_time_synced;
}

void gt86_wot_set_time_synced(int64_t unix_epoch_sec, int tz_offset_min)
{
    if (unix_epoch_sec < 1700000000LL) return;
    struct timeval tv = {
        .tv_sec  = (time_t)unix_epoch_sec,
        .tv_usec = 0,
    };
    settimeofday(&tv, NULL);
    s_tz_offset_min = tz_offset_min;
    s_time_synced   = true;
    ESP_LOGI(TAG, "System clock synced via Web UI: epoch=%lld (tz=%+d min)",
             (long long)unix_epoch_sec, tz_offset_min);
}

int gt86_wot_get_tz_offset_min(void)
{
    return s_tz_offset_min;
}
