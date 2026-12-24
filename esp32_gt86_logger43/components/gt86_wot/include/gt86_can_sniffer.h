/**
 * @file gt86_can_sniffer.h
 * @brief Dedicated Passive CAN Sniffer (TWAI_MODE_LISTEN_ONLY) with PSRAM SPSC Ring & MicroSD Logger
 */

#ifndef GT86_CAN_SNIFFER_H
#define GT86_CAN_SNIFFER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

typedef enum {
    GT86_SNIFFER_FILTER_ALL  = 0,  /* Capture all CAN IDs */
    GT86_SNIFFER_FILTER_DIAG = 1,  /* Capture diagnostic IDs 0x700..0x7FF only */
} gt86_sniffer_filter_t;

typedef enum {
    GT86_SNIFFER_FMT_CSV     = 0,  /* SavvyCAN-compatible CSV (.csv) */
    GT86_SNIFFER_FMT_CANDUMP = 1,  /* Linux candump format (.log) */
} gt86_sniffer_fmt_t;

typedef struct {
    uint32_t rev;                  /* Monotonic revision bumped on every state/error/mode change */
    bool     active;               /* True while Sniffer Listen-Only mode is active */
    bool     recording;            /* True while actively logging frames to MicroSD */
    bool     sd_ready;             /* True if MicroSD is mounted and writable */
    bool     busy;                 /* True while Core 0 worker is transitioning */
    uint8_t  filter_mode;          /* gt86_sniffer_filter_t */
    uint8_t  format_mode;          /* gt86_sniffer_fmt_t */
    uint32_t bus_fps;              /* Live CAN bus frame rate (frames/sec) */
    uint32_t rx_frames;            /* Total frames observed on bus */
    uint32_t saved_frames;         /* Total frames written to file in current/last session */
    uint32_t dropped_frames;       /* Frames dropped due to PSRAM ring saturation */
    uint32_t file_bytes;           /* Current log file size in bytes */
    uint32_t elapsed_s;            /* Elapsed recording seconds */
    char     filename[48];         /* Active or last saved log basename */
    char     status_msg[64];       /* Short ASCII status banner */
} gt86_can_sniffer_status_t;

/**
 * @brief Initialize CAN sniffer background worker on Core 0 (does not allocate PSRAM until Enter)
 */
esp_err_t gt86_can_sniffer_init(void);

/**
 * @brief Non-blocking requests safe to invoke from Core 1 LVGL callbacks
 */
void gt86_can_sniffer_request_enter(void);
void gt86_can_sniffer_request_exit(void);
void gt86_can_sniffer_request_start_log(void);
void gt86_can_sniffer_request_stop_log(void);
void gt86_can_sniffer_request_toggle_log(void);

/**
 * @brief Set filter / format mode (takes effect for next recording; ignored while recording)
 */
void gt86_can_sniffer_set_filter(uint8_t filter_mode);
void gt86_can_sniffer_set_format(uint8_t format_mode);

/**
 * @brief Check whether Sniffer mode is currently active (or transitioning into active)
 */
bool gt86_can_sniffer_is_active(void);

/**
 * @brief Return monotonic status revision counter (fast lock-free check for UI updates)
 */
uint32_t gt86_can_sniffer_get_rev(void);

/**
 * @brief Thread-safe snapshot of current Sniffer status & live counters
 */
void gt86_can_sniffer_get_status(gt86_can_sniffer_status_t *out);

#ifdef __cplusplus
}
#endif

#endif /* GT86_CAN_SNIFFER_H */
