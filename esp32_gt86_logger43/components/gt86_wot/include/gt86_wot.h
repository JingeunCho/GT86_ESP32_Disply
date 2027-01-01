/**
 * @file gt86_wot.h
 * @brief WOT (Virtual Dyno) High-Speed CSV Logger, MicroSD/SPIFFS Storage & On-Demand Wi-Fi Web UI
 */

#ifndef GT86_WOT_H
#define GT86_WOT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "sd_protocol_types.h"
#include "gt86_can_defs.h"

/* ============================================================================
 * 1. Storage Driver (MicroSD on SPI2 + CH422G EXIO4, with SPIFFS fallback)
 * ============================================================================ */

typedef struct {
    char     name[48];
    uint32_t size_bytes;
} gt86_wot_file_entry_t;

esp_err_t   gt86_storage_init(void);
esp_err_t   gt86_storage_remount_sd(void);
esp_err_t   gt86_storage_remount_sd_force(void);
bool        gt86_storage_is_ready(void);
bool        gt86_storage_is_sd(void);
const char *gt86_storage_dir(void);          /* "/sdcard/wot" or "/storage" */
uint32_t    gt86_storage_count_logs(void);
uint32_t    gt86_storage_free_mb(void);
uint32_t    gt86_storage_list_logs(gt86_wot_file_entry_t *out, uint32_t max_entries);
bool        gt86_storage_delete_log(const char *filename);
esp_err_t   gt86_storage_acquire_sd_for_msc(sdmmc_card_t **out_card);
void        gt86_storage_release_sd_from_msc(void);

/**
 * @brief Shared mode-arbitration mutex serializing mutually exclusive SD/USB/CAN modes
 *        (USB Mass Storage Disk Mode vs Passive CAN Sniffer entry).
 */
bool        gt86_wot_mode_lock(uint32_t timeout_ms);
void        gt86_wot_mode_unlock(void);

/* ============================================================================
 * 2. WOT (Virtual Dyno) High-Speed CSV Logger (PSRAM Buffered, 20-25 Hz)
 * ============================================================================ */

typedef enum {
    GT86_WOT_STATE_IDLE = 0,     /* Not on Tile (1,1) */
    GT86_WOT_STATE_ARMED,        /* On Tile (1,1), waiting for TPS>=85% & RPM>=3000 (2s pre-buffer active) */
    GT86_WOT_STATE_REC,          /* Recording active WOT pull */
    GT86_WOT_STATE_POST,         /* TPS < 50%, recording +3.0s post-trigger tail */
    GT86_WOT_STATE_SAVING,       /* Flushing PSRAM buffer to CSV on MicroSD/SPIFFS */
    GT86_WOT_STATE_SAVED         /* Save complete banner (auto-returns to ARMED after 5s) */
} gt86_wot_state_t;

typedef struct {
    gt86_wot_state_t state;
    float            elapsed_s;          /* Active recording time (s) */
    float            post_remain_s;      /* Remaining post-trigger countdown (3.0 -> 0.0s) */
    uint16_t         peak_rpm;           /* Peak RPM in current/last pull */
    float            peak_maf_gps;       /* Peak MAF (g/s) in current/last pull */
    uint32_t         sample_count;       /* Samples captured in current/last pull */
    float            actual_hz;          /* Measured sample rate (Hz) */
    uint32_t         log_count;          /* Total saved CSV files in storage */
    bool             sd_mounted;         /* true = MicroSD, false = SPIFFS fallback */
    bool             wifi_active;        /* true = On-demand Wi-Fi SoftAP + Web UI active */
    bool             auto_trigger_en;    /* true = Auto WOT trigger armed, false = Monitor-only */
    bool             time_synced;        /* true = System clock synced via Web UI */
    char             filename[48];       /* Active or last saved CSV basename */
    char             status_msg[48];     /* Short status banner */
} gt86_wot_status_t;

esp_err_t gt86_wot_init(void);

/**
 * @brief Arm/Disarm WOT logger (called when entering/leaving Tile (1,1))
 */
void gt86_wot_set_armed(bool armed);

/**
 * @brief Manual Start / Stop button handler on Tile (1,1)
 */
void gt86_wot_manual_toggle(void);

/**
 * @brief Toggle automatic WOT trigger ON/OFF (Monitor-only mode when OFF)
 */
void gt86_wot_auto_toggle(void);

/**
 * @brief Non-blocking requests offloaded to Core 0 WOT worker task (safe from LVGL Core 1 & Telem prio-6)
 */
void gt86_wot_request_wifi_toggle(void);
void gt86_wot_request_wifi_stop(void);
void gt86_wot_refresh_log_count(void);
void gt86_wot_request_list_refresh(void);
void gt86_wot_request_log_delete(const char *filename);
void gt86_wot_request_usb_msc_toggle(void);
void gt86_wot_request_usb_msc_stop(void);
void gt86_wot_request_reboot(void);

/**
 * @brief Feed live telemetry snapshot into WOT logger (called at 20-25 Hz when armed)
 */
void gt86_wot_feed_sample(const gt86_telemetry_t *t);

/**
 * @brief Thread-safe snapshot of current WOT logger state for UI rendering
 */
void gt86_wot_get_status(gt86_wot_status_t *out);

/**
 * @brief Check if system clock has been synced by browser Web UI
 */
bool gt86_wot_is_time_synced(void);
void gt86_wot_set_time_synced(int64_t unix_epoch_sec, int tz_offset_min);
int  gt86_wot_get_tz_offset_min(void);

/* ============================================================================
 * 3. On-Demand Wi-Fi SoftAP + HTTP Web UI (SSID: GT86_LOGGER, 192.168.4.1)
 * ============================================================================ */

void      gt86_wifi_web_init(void);
esp_err_t gt86_wifi_web_start(void);
void      gt86_wifi_web_stop(void);
bool      gt86_wifi_web_is_running(void);
bool      gt86_wifi_web_toggle(void);
void      gt86_wifi_web_get_ip(char *out, size_t out_sz);
void      gt86_wifi_web_set_auto_off_mode(uint8_t mode); /* 0=OFF, 1=1min, 2=5min */
void      gt86_wifi_web_tick(void);                      /* Call periodically (~1 Hz) on Core 0 */

/* ============================================================================
 * 4. On-Demand USB Mass Storage (MicroSD USB Disk Mode via TinyUSB MSC)
 * ============================================================================ */

typedef void (*gt86_usb_msc_prepare_cb_t)(bool entering_msc);

void      gt86_usb_msc_register_prepare_cb(gt86_usb_msc_prepare_cb_t cb);
esp_err_t gt86_usb_msc_start(void);
void      gt86_usb_msc_stop(void);
bool      gt86_usb_msc_is_active(void);

#include "gt86_can_sniffer.h"

#ifdef __cplusplus
}
#endif

#endif /* GT86_WOT_H */
