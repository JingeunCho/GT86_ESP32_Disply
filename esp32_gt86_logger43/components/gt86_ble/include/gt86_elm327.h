/**
 * @file gt86_elm327.h
 * @brief Transport-Agnostic ELM327 v1.5 Emulator Engine (BLE GATT 0xFFF0 & USB-Serial)
 *
 * Serves cached GT86/GR86 CAN telemetry as standard OBD-II Mode 01 PIDs and
 * Toyota/GT86 Mode 21 custom PIDs with zero additional CAN bus traffic.
 */

#ifndef GT86_ELM327_H
#define GT86_ELM327_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Cached telemetry snapshot fed from the main 50Hz dispatch loop
 */
typedef struct {
    uint16_t rpm;
    float    speed_kmh;
    float    water_temp_c;
    float    oil_temp_c;
    float    oil_press_bar;     /* < 0.0f when no sensor installed */
    float    intake_temp_c;
    float    ambient_temp_c;
    float    maf_gps;
    float    throttle_pct;
    float    brake_bar;
    float    steering_deg;
    float    wheel_fl_kmh;
    float    wheel_fr_kmh;
    float    wheel_rl_kmh;
    float    wheel_rr_kmh;
    float    fuel_level_pct;
    float    battery_volt;
    float    c_afr;
    float    r_afr;
    uint8_t  gear;              /* 0=N, 1..6=1st..6th, 7=R */
    uint8_t  trc_mode;          /* 0=NORMAL, 1=TRC_OFF, 2=TRACK, 3=FULL_OFF, 4=PEDAL_DANCE */
    uint8_t  chassis_flags;     /* bit0=ABS_ACTIVE, bit1=TRC_ACTIVE, bit2=VDC_ACTIVE */
} gt86_elm327_snapshot_t;

/**
 * @brief Per-transport ELM327 session state (independent for BLE vs USB)
 */
typedef struct {
    bool     echo;              /* ATE1 default */
    bool     linefeed;          /* ATL0 default */
    bool     spaces;            /* ATS1 default */
    bool     headers;           /* ATH0 default */
    uint16_t header_id;         /* Active ATSH header (default 0x7E0, cluster 0x7C0) */
    char     last_cmd[32];      /* Repeated when client sends empty CR */
} gt86_elm327_ctx_t;

/**
 * @brief Reset an ELM327 session context to power-on defaults
 */
void gt86_elm327_ctx_init(gt86_elm327_ctx_t *ctx);

/**
 * @brief Update the shared thread-safe telemetry snapshot (call from 50Hz task)
 */
void gt86_elm327_update_snapshot(const gt86_elm327_snapshot_t *snap);

/**
 * @brief Process one null-terminated ELM327 command line (without CR/LF)
 *
 * @param ctx      Per-transport session context
 * @param cmd_line Raw ASCII command (e.g. "ATZ", "010C", "21 29", "21F0")
 * @param out_buf  Output buffer receiving full ELM327 response terminated with '>'
 * @param out_size Size of out_buf in bytes (recommend >= 128)
 * @return Number of bytes written to out_buf (0 if nothing to send)
 */
size_t gt86_elm327_process_cmd(gt86_elm327_ctx_t *ctx,
                               const char *cmd_line,
                               char *out_buf,
                               size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* GT86_ELM327_H */
