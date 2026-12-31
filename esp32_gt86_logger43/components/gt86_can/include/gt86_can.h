/**
 * @file gt86_can.h
 * @brief ESP-IDF TWAI (CAN) Driver & Real-Time Driving Simulator Component for Toyota 86
 *
 * Provides thread-safe CAN frame acquisition, 500kbps TWAI bus controller configuration,
 * bus-off error monitoring & auto-recovery, FreeRTOS telemetry processing queue,
 * and high-fidelity real-time 4-scenario GT86 vehicle telemetry simulation.
 * Compatible with ESP32-S3 and ESP32-P4 under ESP-IDF 5.x.
 */

#ifndef GT86_CAN_H
#define GT86_CAN_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/twai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "gt86_can_defs.h"

/* ============================================================================
 * Default GPIO Pin Definitions for ESP32-S3 / ESP32-P4 TWAI Transceiver
 * ============================================================================ */
#ifndef CONFIG_GT86_CAN_TX_GPIO
#define CONFIG_GT86_CAN_TX_GPIO         GPIO_NUM_15     /*!< Default TWAI TX GPIO (Waveshare 4.3B onboard CAN) */
#endif

#ifndef CONFIG_GT86_CAN_RX_GPIO
#define CONFIG_GT86_CAN_RX_GPIO         GPIO_NUM_16     /*!< Default TWAI RX GPIO (Waveshare 4.3B onboard CAN) */
#endif

/* ============================================================================
 * TWAI Driver Configuration Structure
 * ============================================================================ */
typedef struct {
    union {
        gpio_num_t  tx_io_num;          /*!< TWAI Controller TX GPIO */
        gpio_num_t  tx_gpio_num;        /*!< Alias for tx_io_num */
    };
    union {
        gpio_num_t  rx_io_num;          /*!< TWAI Controller RX GPIO */
        gpio_num_t  rx_gpio_num;        /*!< Alias for rx_io_num */
    };
    union {
        twai_mode_t op_mode;            /*!< TWAI_MODE_NORMAL, TWAI_MODE_NO_ACK, TWAI_MODE_SELF_TEST, TWAI_MODE_LISTEN_ONLY */
        twai_mode_t mode;               /*!< Alias for op_mode */
    };
    uint32_t    bitrate_kbps;       /*!< CAN bitrate in kbps (GT86 standard: 500) */
    uint16_t    rx_queue_len;       /*!< TWAI driver RX buffer queue depth (default: 32) */
    uint16_t    tx_queue_len;       /*!< TWAI driver TX buffer queue depth (default: 16) */
    bool        filter_gt86_only;   /*!< Software filter: ignore non-GT86 IDs */
    bool        auto_recovery;      /*!< Automatically initiate bus-off recovery */
    UBaseType_t rx_task_priority;   /*!< FreeRTOS RX processing task priority (default: 9) */
    BaseType_t  rx_task_core;       /*!< Core affinity for RX task (0 or 1, default: 0) */
    uint32_t    rx_task_stack_size; /*!< Stack size in bytes (default: 4096) */
    gt86_warn_thresholds_t thresholds; /*!< Warning system threshold configuration */
} gt86_can_config_t;

#define GT86_CAN_CONFIG_DEFAULT() {                             \
    .tx_io_num          = CONFIG_GT86_CAN_TX_GPIO,              \
    .rx_io_num          = CONFIG_GT86_CAN_RX_GPIO,              \
    .op_mode            = TWAI_MODE_NORMAL,                     \
    .bitrate_kbps       = 500,                                  \
    .rx_queue_len       = 32,                                   \
    .tx_queue_len       = 16,                                   \
    .filter_gt86_only   = true,                                 \
    .auto_recovery      = true,                                 \
    .rx_task_priority   = 9,                                    \
    .rx_task_core       = 0,                                    \
    .rx_task_stack_size = 6144,                                 \
    .thresholds         = GT86_WARN_THRESHOLDS_DEFAULT()        \
}

/* ============================================================================
 * CAN Bus Diagnostic Statistics
 * ============================================================================ */
typedef struct {
    uint32_t rx_count;              /*!< Successfully parsed GT86 frames */
    uint32_t tx_count;              /*!< Successfully transmitted frames */
    uint32_t rx_err_count;          /*!< Missed / dropped / overrun frames */
    uint32_t tx_err_count;          /*!< Transmission failures / arbitration lost */
    uint32_t bus_err_count;         /*!< Hardware bus error interrupts */
    uint32_t bus_off_count;         /*!< Times controller entered BUS_OFF */
    uint32_t bus_recovery_count;    /*!< Successful bus-off recoveries completed */
    uint32_t tec;                   /*!< Transmit Error Counter (TEC) */
    uint32_t rec;                   /*!< Receive Error Counter (REC) */
    twai_state_t state;             /*!< TWAI controller hardware state */
} gt86_can_stats_t;

/**
 * @brief User callback invoked when a valid GT86 CAN frame is processed
 */
typedef void (*gt86_can_rx_cb_t)(const twai_message_t *msg, const gt86_telemetry_t *telemetry, void *user_ctx);

/**
 * @brief Raw RX callback invoked in TWAI_MODE_LISTEN_ONLY mode for every CAN frame
 * @param ts_us Monotonic timestamp in microseconds (esp_timer_get_time())
 * @param msg   Pointer to received TWAI message
 */
typedef void (*gt86_can_raw_rx_cb_t)(int64_t ts_us, const twai_message_t *msg);

/* ============================================================================
 * Driving Simulator Scenarios & Configuration
 * ============================================================================ */
typedef enum {
    GT86_SIM_SCENARIO_NORMAL_CRUISE = 0,    /*!< 60 km/h, 2200 RPM, 92C water, 105C oil, 5.2 bar, 14.2V, 74% fuel */
    GT86_SIM_SCENARIO_TRACK_WARMUP  = 1,    /*!< 110 km/h, 4500 RPM, 106C water (Caution), 116C oil (Caution), 3.8 bar */
    GT86_SIM_SCENARIO_CIRCUIT_ATTACK= 2,    /*!< 165 km/h, 6800 RPM, 112C water (Danger), 127C oil (Danger), 0.8 bar (Danger Low) */
    GT86_SIM_SCENARIO_FUEL_LOW_ALERT= 3,    /*!< 35 km/h, 1500 RPM, 8% fuel (Danger), 11.8V battery, 2.1 bar */
    GT86_SIM_SCENARIO_COLD_START    = 4,    /*!< Cold idle sweep down to gauge mins (50C water, 50C oil, 0.0 bar oil press) */
    GT86_SIM_SCENARIO_MAX
} gt86_sim_scenario_t;

typedef struct {
    gt86_sim_scenario_t initial_scenario;   /*!< Initial driving scenario */
    bool                auto_cycle;         /*!< Auto-cycle between the 4 scenarios */
    uint32_t            cycle_interval_ms;  /*!< Duration per scenario in auto-cycle mode (default 8000ms) */
    bool                send_to_twai;       /*!< Transmit frames onto the physical TWAI bus via twai_transmit() */
    bool                direct_feed_parser; /*!< Directly update local telemetry parser (works with no transceiver) */
    UBaseType_t         task_priority;      /*!< Simulator task FreeRTOS priority (default 5) */
    BaseType_t          task_core;          /*!< Simulator task CPU core (default 0) */
    uint32_t            task_stack_size;    /*!< Simulator task stack size in bytes (default 6144) */
} gt86_sim_config_t;

#define GT86_SIM_CONFIG_DEFAULT() {                         \
    .initial_scenario   = GT86_SIM_SCENARIO_NORMAL_CRUISE,  \
    .auto_cycle         = true,                             \
    .cycle_interval_ms  = 8000,                             \
    .send_to_twai       = false,                            \
    .direct_feed_parser = true,                             \
    .task_priority      = 5,                                \
    .task_core          = 0,                                \
    .task_stack_size    = 6144                              \
}

/* ============================================================================
 * TWAI Driver & Telemetry API
 * ============================================================================ */

/**
 * @brief Initialize TWAI controller hardware and internal telemetry state machine
 * @param config Pointer to configuration struct, or NULL for default
 * @return ESP_OK on success, or appropriate esp_err_t
 */
esp_err_t gt86_can_init(const gt86_can_config_t *config);

/**
 * @brief Start TWAI driver and spawn FreeRTOS RX & bus-off monitor tasks
 * @return ESP_OK on success
 */
esp_err_t gt86_can_start(void);

/**
 * @brief Stop TWAI driver and suspend RX task
 * @return ESP_OK on success
 */
esp_err_t gt86_can_stop(void);

/**
 * @brief Uninstall TWAI driver and release FreeRTOS resources
 * @return ESP_OK on success
 */
esp_err_t gt86_can_deinit(void);

/**
 * @brief Transmit a raw CAN frame onto the TWAI bus
 * @param msg Pointer to TWAI message structure
 * @param wait_ticks FreeRTOS ticks to wait for TX queue space
 * @return ESP_OK on success
 */
esp_err_t gt86_can_transmit(const twai_message_t *msg, TickType_t wait_ticks);

/**
 * @brief Thread-safe retrieval of the latest vehicle telemetry snapshot
 * @param out_telemetry Pointer to destination telemetry struct
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if out_telemetry is NULL
 */
esp_err_t gt86_can_get_telemetry(gt86_telemetry_t *out_telemetry);

/**
 * @brief Get real-time CAN bus diagnostic statistics and error counters
 * @param out_stats Pointer to destination stats struct
 * @return ESP_OK on success
 */
esp_err_t gt86_can_get_stats(gt86_can_stats_t *out_stats);

/**
 * @brief Trigger hardware bus-off recovery sequence manually
 * @return ESP_OK on success
 */
esp_err_t gt86_can_recover_bus_off(void);

/**
 * @brief Reset telemetry peak and minimum hold registers (Water peak, Oil peak, Oil press min)
 */
void gt86_can_reset_peaks(void);

/**
 * @brief Update oil pressure from external analog ADC sensor (ADS1115 / ESP32 ADC)
 *        Applies 0.5V~4.5V -> 0~10.0 bar linear conversion and EMA low-pass filter
 * @param voltage Sensor voltage in volts (0.5V = 0.0 bar, 4.5V = 10.0 bar)
 */
void gt86_can_set_oil_pressure_adc(float voltage);

/**
 * @brief Directly set oil pressure in bar (e.g. from simulator or custom CAN)
 * @param bar Oil pressure in bar
 */
void gt86_can_set_oil_pressure(float bar);

/**
 * @brief Register user callback for CAN frame arrival
 * @param cb Callback function
 * @param user_ctx User context pointer
 * @return ESP_OK on success
 */
esp_err_t gt86_can_register_rx_callback(gt86_can_rx_cb_t cb, void *user_ctx);

/**
 * @brief Parse a single raw CAN frame and update telemetry state machine
 *        Can be called directly for simulation, unit testing, or loopback
 * @param can_id Standard 11-bit CAN ID
 * @param data Pointer to payload bytes
 * @param dlc Data length code (number of bytes)
 * @return true if ID was recognized and parsed, false otherwise
 */
bool gt86_can_parse_frame(uint32_t can_id, const uint8_t *data, uint8_t dlc);

/**
 * @brief Parse and dispatch a simulated or injected CAN message directly to callbacks
 * @param msg Pointer to message
 * @return ESP_OK on success
 */
esp_err_t gt86_can_enqueue_rx(const twai_message_t *msg);

/**
 * @brief Enable or disable periodic OBD-II Mode 01 AFR polling on physical CAN bus
 * @param enable true to enable polling (real car mode), false to disable (demo mode)
 */
void gt86_can_set_obd_poll_enabled(bool enable);

/**
 * @brief Enable or disable High-Speed WOT (20-25 Hz) adaptive OBD+SSM polling mode
 */
void gt86_can_set_wot_mode(bool enable);
bool gt86_can_is_wot_mode(void);

/**
 * @brief Clear OBD-II AFR telemetry fields back to 0.0f (thread-safe)
 */
void gt86_can_clear_obd_telemetry(void);

/**
 * @brief Reset live CAN telemetry fields (temps, fuel, speed, RPM, AFR, FLKC) back to 0
 */
void gt86_can_reset_live_telemetry(void);

/**
 * @brief Set simulated Fine Learning / Feedback Knock Correction (FLKC / FBKC) for Demo mode
 */
void gt86_can_set_sim_flkc(bool valid, float flkc_deg);
void gt86_can_set_sim_fbkc(bool valid, float fbkc_deg);

/**
 * @brief Set active vehicle CAN parser profile (GT86 ZN6 vs GR86 ZN8), thread-safe
 * @param profile Vehicle profile (GT86_VEHICLE_GT86_ZN6 or GT86_VEHICLE_GR86_ZN8)
 */
void gt86_can_set_vehicle_profile(gt86_vehicle_profile_t profile);

/**
 * @brief Get active vehicle CAN parser profile, thread-safe (default GT86_VEHICLE_GT86_ZN6)
 * @return Active vehicle profile
 */
gt86_vehicle_profile_t gt86_can_get_vehicle_profile(void);

/* ============================================================================
 * Vehicle Control (Trac-Box style CAN Utilities) & OBD-II DTC API
 * ============================================================================ */
typedef struct {
    bool pedal_dance;       /*!< One-touch Pedal Dance (stopped only, resets on IGN off) */
    bool fan_100_on;        /*!< Radiator Fan 100% forced cooldown (ECU active test) */
    bool abs_disable;       /*!< ABS disable (track only, stopped only, resets on IGN off) */
    bool auto_door_lock;    /*!< Speed-linked auto door lock/unlock (BIU) */
    bool seatbelt_mute;     /*!< Seatbelt chime disable (BIU) */
    bool tpms_suppress;     /*!< TPMS warning light suppress */
} gt86_vehicle_ctrl_t;

#define GT86_DTC_MAX_CODES 24

typedef enum {
    GT86_DTC_SRC_ECU_CONFIRMED = 0,
    GT86_DTC_SRC_ECU_PENDING   = 1,
    GT86_DTC_SRC_ECU_PERMANENT = 2,
    GT86_DTC_SRC_ABS           = 3,
    GT86_DTC_SRC_SRS           = 4,
    GT86_DTC_SRC_EPS           = 5,
    GT86_DTC_SRC_METER         = 6,
} gt86_dtc_source_t;

typedef struct {
    bool     valid;
    char     dtc_code[6];
    float    water_temp_c;
    uint16_t rpm;
    float    speed_kmh;
    float    throttle_pct;
} gt86_dtc_freeze_t;

typedef struct {
    bool              valid;            /*!< True once a DTC scan or clear completes */
    bool              cleared;          /*!< True after Mode 04 clear positive response */
    bool              scan_in_progress; /*!< True while multi-module DTC scan is running */
    uint8_t           count;            /*!< Number of stored DTCs (0..GT86_DTC_MAX_CODES) */
    char              codes[GT86_DTC_MAX_CODES][6];   /*!< Decoded OBD-II/UDS DTC strings e.g. "P0300" */
    uint8_t           sources[GT86_DTC_MAX_CODES];    /*!< gt86_dtc_source_t origin per DTC */
    gt86_dtc_freeze_t freeze;           /*!< Mode 02 Freeze Frame snapshot */
    uint32_t          updated_ms;       /*!< Millisecond timestamp of last DTC update */
} gt86_dtc_result_t;

esp_err_t gt86_can_set_vehicle_ctrl(const gt86_vehicle_ctrl_t *ctrl);
esp_err_t gt86_can_get_vehicle_ctrl(gt86_vehicle_ctrl_t *out_ctrl);
esp_err_t gt86_can_request_dtc_read(void);
esp_err_t gt86_can_request_dtc_clear(void);
esp_err_t gt86_can_get_dtc_result(gt86_dtc_result_t *out_res);
void gt86_can_get_fan_probe_status(char *out_buf, size_t out_len);
void gt86_can_flush_pending_logs(void);
void gt86_can_set_dump_mode(uint8_t mode);
esp_err_t gt86_can_diag_tx(const uint8_t *data, uint8_t len);

/* ============================================================================
 * External Diagnostic Tool Auto-Yield & Passive Listen-Only Sniffer API
 * ============================================================================ */

/**
 * @brief Check if an external diagnostic tool (OFTv2, Techstream, OBD dongle) is active
 * @return true while periodic OBD-II/UDS polling is yielded (10 s holdoff)
 */
bool gt86_can_is_ext_diag_active(void);

/**
 * @brief Register or unregister raw CAN RX callback used in TWAI_MODE_LISTEN_ONLY mode
 * @param cb Callback function, or NULL to unregister
 */
void gt86_can_register_raw_rx_cb(gt86_can_raw_rx_cb_t cb);

/**
 * @brief Dynamically switch TWAI controller between TWAI_MODE_LISTEN_ONLY and TWAI_MODE_NORMAL
 * @param enable true for zero-TX Listen-Only mode, false to restore Normal mode
 * @return ESP_OK on success
 */
esp_err_t gt86_can_set_listen_only(bool enable);

/**
 * @brief Check whether TWAI controller is currently in TWAI_MODE_LISTEN_ONLY mode
 * @return true if in Listen-Only mode, false otherwise
 */
bool gt86_can_is_listen_only(void);

/* ============================================================================
 * Real-Time GT86 CAN Simulator API
 * ============================================================================ */

/**
 * @brief Start the real-time GT86 CAN traffic generator task with specific configuration
 * @param config Simulator configuration, or NULL for default
 * @return ESP_OK on success
 */
esp_err_t gt86_can_sim_start_cfg(const gt86_sim_config_t *config);

/**
 * @brief Start simulator with default configuration
 * @return ESP_OK on success
 */
esp_err_t gt86_can_sim_start_default(void);

/**
 * @brief Flexible macro supporting both gt86_can_sim_start() and gt86_can_sim_start(&cfg)
 */
#define GT86_SIM_START_EXPAND(arg) gt86_can_sim_start_cfg(arg)
#define GT86_SIM_START_NOARG()     gt86_can_sim_start_default()
#define GT86_SIM_START_GET_MACRO(_0, _1, NAME, ...) NAME
#define gt86_can_sim_start(...) \
    GT86_SIM_START_GET_MACRO(_0, ##__VA_ARGS__, GT86_SIM_START_EXPAND, GT86_SIM_START_NOARG)(__VA_ARGS__)

/**
 * @brief Stop the real-time simulator task
 * @return ESP_OK on success
 */
esp_err_t gt86_can_sim_stop(void);

/**
 * @brief Check if simulator task is currently active
 * @return true if running, false otherwise
 */
bool gt86_can_sim_is_running(void);

/**
 * @brief Manually select active driving scenario
 * @param scenario Scenario enum (NORMAL_CRUISE, TRACK_WARMUP, CIRCUIT_ATTACK, FUEL_LOW_ALERT)
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG on invalid scenario
 */
esp_err_t gt86_can_sim_set_scenario(gt86_sim_scenario_t scenario);

/**
 * @brief Get currently active simulation scenario
 * @return Scenario enum
 */
gt86_sim_scenario_t gt86_can_sim_get_scenario(void);

/**
 * @brief Enable or disable automatic cycling between driving scenarios
 * @param enable true to auto cycle, false to hold current scenario
 * @param interval_ms Duration per scenario in milliseconds
 * @return ESP_OK on success
 */
esp_err_t gt86_can_sim_set_auto_cycle(bool enable, uint32_t interval_ms);

/**
 * @brief Get human-readable string name of scenario
 * @param scenario Scenario enum
 * @return Constant string pointer
 */
const char* gt86_can_sim_scenario_name(gt86_sim_scenario_t scenario);

/**
 * @brief Set the redline shift RPM used by the 6-stage driving cycle simulator
 * @param max_rpm Shift RPM (clamped 5000..8000; 0 resets to default 7400)
 */
void gt86_can_sim_set_max_rpm(uint16_t max_rpm);

#ifdef __cplusplus
}
#endif

#endif /* GT86_CAN_H */
