/**
 * @file gt86_engine.h
 * @brief Toyota 86 (ZN6 / ZC6 / ZN8) Engine State & Oil Pressure Domain Component
 * 
 * Hardware Target: ESP32-S3 / ESP32-P4 (ESP-IDF 5.x)
 * 
 * Capabilities:
 *  1. GT86 High-Speed 500kbps CAN ID 0x360 (864 dec) decoding:
 *     - Water Coolant Temperature (ECT): Byte 3 - 40.0 (℃)
 *     - Engine Oil Temperature (EOT):    Byte 2 - 40.0 (℃)
 *     - Optional CAN ID 0x140 (320 dec) RPM tracking for safety logic.
 *  2. Dual Oil Pressure Processing Modes:
 *     - External 0.5V ~ 4.5V linear pressure sensor (0.0 ~ 10.0 bar) via ADC
 *       with Exponential Moving Average (EMA) pulsation filtering & fault detection.
 *     - Aftermarket CAN Oil Pressure frame (CAN ID 0x362 uint16 LE * 0.01 bar).
 *  3. Peak Hold & Conditioned Min Hold:
 *     - Water Temp Peak, Oil Temp Peak, Oil Pressure Peak.
 *     - Oil Pressure Min Hold with safety validation (Engine RPM >= 1000 & Warm-up threshold)
 *       to prevent false 0.00 bar capture during cold start / engine shutdown.
 *     - Peak reset API.
 *  4. 3-Stage Warning System (Normal, Caution, Danger):
 *     - Water Temp:   <98℃ (Normal), 98~104℃ (Caution), >=105℃ (Danger)
 *     - Oil Temp:     <115℃ (Normal), 115~121℃ (Caution), >=122℃ (Danger)
 *     - Oil Pressure: >1.8 bar (Normal), <=1.8 bar (Caution), <=1.2 bar (Danger)
 *  5. Thread-safe FreeRTOS implementation compatible with ESP32-S3 and ESP32-P4.
 */

#ifndef GT86_ENGINE_H
#define GT86_ENGINE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/* ============================================================================
 * 1. CAN Identifiers (GT86 500kbps Standard 11-bit CAN)
 * ============================================================================ */
#ifndef GT86_CAN_ID_ENGINE_RPM
#define GT86_CAN_ID_ENGINE_RPM          0x140   /**< 320 dec: Throttle & Engine RPM */
#endif
#define GT86_CAN_ID_ENGINE_TEMPS        0x360   /**< 864 dec: Coolant & Oil Temp */
#define GT86_CAN_ID_AFTERMARKET_PRESS_1 0x362   /**< 866 dec: Custom/Aftermarket CAN oil press (0x362) */

/* ============================================================================
 * 2. 3-Stage Warning Levels
 * ============================================================================ */
#ifndef GT86_WARN_LEVEL_DEFINED
#define GT86_WARN_LEVEL_DEFINED
typedef enum {
    GT86_WARN_NORMAL  = 0,  /**< Normal condition (UI White  #FFFFFF) */
    GT86_WARN_CAUTION = 1,  /**< Caution threshold (UI Amber  #FFB800) */
    GT86_WARN_DANGER  = 2   /**< Critical alarm (UI Defi Red #FF2244) */
} gt86_warn_level_t;
#endif

/* ============================================================================
 * 3. Oil Pressure Sensor Input Modes
 * ============================================================================ */
typedef enum {
    /** External linear 0.5V ~ 4.5V pressure sensor (0.0 ~ 10.0 bar) via ADC / API */
    GT86_OIL_PRESS_MODE_ANALOG_VOLTAGE = 0,
    /** Aftermarket CAN bus oil pressure message (0x362 uint16 LE) */
    GT86_OIL_PRESS_MODE_CAN_BUS        = 1,
} gt86_oil_press_mode_t;

/* ============================================================================
 * 4. Diagnostic Fault Bitmasks
 * ============================================================================ */
typedef enum {
    GT86_ENGINE_FAULT_NONE           = 0,
    GT86_ENGINE_FAULT_PRESS_OPEN     = (1 << 0), /**< Sensor disconnected / voltage < 0.20V */
    GT86_ENGINE_FAULT_PRESS_SHORT    = (1 << 1), /**< Sensor shorted to 5V / voltage > 4.80V */
    GT86_ENGINE_FAULT_WATER_TEMP_ERR = (1 << 2), /**< Coolant temp sensor signal out of range */
    GT86_ENGINE_FAULT_OIL_TEMP_ERR   = (1 << 3), /**< Oil temp sensor signal out of range */
} gt86_engine_fault_flags_t;

/* ============================================================================
 * 5. Configuration Structure
 * ============================================================================ */
typedef struct {
    /* --- Oil Pressure Input Mode & Filtering --- */
    gt86_oil_press_mode_t press_mode;
    
    /** Analog 0.5V ~ 4.5V Linear Sensor Calibration */
    float press_v_min;                  /**< Voltage at min pressure (default 0.50 V) */
    float press_v_max;                  /**< Voltage at max pressure (default 4.50 V) */
    float press_bar_min;                /**< Min pressure at v_min (default 0.00 bar) */
    float press_bar_max;                /**< Max pressure at v_max (default 10.00 bar) */
    float press_ema_alpha;              /**< EMA filter smoothing factor: 0.01~1.0 (default 0.25) */

    /** Aftermarket CAN Oil Pressure Settings */
    uint32_t aftermarket_can_id;        /**< CAN ID for pressure (default 0x362) */
    uint8_t  can_press_byte_offset;     /**< Byte offset of uint16_t LE in frame (default 0) */
    float    can_press_scale;           /**< Scale factor in bar/LSB (default 0.01 bar) */

    /* --- Peak / Min Hold Safety Logic --- */
    uint16_t min_hold_rpm_threshold;     /**< Min RPM to enable min-hold capture (default 1000 RPM) */
    float    min_hold_water_temp_c;      /**< Coolant temp required for warm-up (default 60.0 ℃) */
    float    min_hold_oil_temp_c;        /**< Oil temp required for warm-up (default 50.0 ℃) */

    /* --- 3-Stage Warning Thresholds --- */
    float water_warn_caution_c;         /**< Water caution threshold (default 98.0 ℃) */
    float water_warn_danger_c;          /**< Water danger threshold (default 105.0 ℃) */

    float oil_temp_warn_caution_c;      /**< Oil temp caution threshold (default 115.0 ℃) */
    float oil_temp_warn_danger_c;       /**< Oil temp danger threshold (default 122.0 ℃) */

    float oil_press_warn_caution_bar;   /**< Low oil press caution threshold (default 1.80 bar) */
    float oil_press_warn_danger_bar;    /**< Low oil press danger threshold (default 1.20 bar) */

    /** Suppress low oil pressure alarm if engine is stopped (RPM < 500) */
    bool  oil_press_warn_require_running;
} gt86_engine_config_t;

/* ============================================================================
 * 6. Peak & Min Hold Metrics
 * ============================================================================ */
typedef struct {
    float water_temp_peak_c;            /**< Peak Coolant Temperature (℃) */
    float oil_temp_peak_c;              /**< Peak Engine Oil Temperature (℃) */
    float oil_press_peak_bar;           /**< Peak Engine Oil Pressure (bar) */
    float oil_press_min_bar;            /**< Minimum Engine Oil Pressure under load (bar) */
    bool  min_hold_active;              /**< True if warm-up & RPM criteria met for min-hold */
} gt86_engine_peaks_t;

/* ============================================================================
 * 7. Warning Evaluations
 * ============================================================================ */
typedef struct {
    gt86_warn_level_t water_temp;       /**< Water Temp Warning level */
    gt86_warn_level_t oil_temp;         /**< Oil Temp Warning level */
    gt86_warn_level_t oil_press;        /**< Oil Pressure Warning level */
    gt86_warn_level_t overall;          /**< Highest level among the three */
    bool              alarm_active;     /**< True if overall == GT86_WARN_DANGER */
} gt86_engine_warning_t;

/* ============================================================================
 * 8. Complete Engine Telemetry Snapshot
 * ============================================================================ */
typedef struct {
    /* Real-time telemetry */
    float    water_temp_c;              /**< Coolant temperature (℃) */
    float    oil_temp_c;                /**< Engine oil temperature (℃) */
    float    oil_press_bar;             /**< Engine oil pressure (bar, filtered) */
    float    oil_press_raw_bar;         /**< Unfiltered oil pressure (bar) */
    float    oil_press_raw_v;           /**< Raw sensor voltage (V) */
    uint16_t engine_rpm;                /**< Current Engine RPM */

    /* Peaks & Mins */
    gt86_engine_peaks_t peaks;

    /* 3-Stage Warning status */
    gt86_engine_warning_t warnings;

    /* Diagnostic flags & run status */
    uint32_t fault_flags;               /**< Bitmask of gt86_engine_fault_flags_t */
    bool     oil_press_sensor_present;  /**< True if valid external oil pressure sensor signal active */
    bool     engine_running;            /**< True if RPM >= 500 */
    bool     engine_warmed_up;          /**< True if warm-up criteria reached */
    uint32_t sample_count;              /**< Total valid samples processed */
    int64_t  last_sample_us;            /**< Microsecond timestamp of last update */
} gt86_engine_data_t;

/* ============================================================================
 * 9. Public API Function Declarations
 * ============================================================================ */

/**
 * @brief Populate configuration struct with recommended default values
 * @param[out] config Pointer to config structure
 */
void gt86_engine_get_default_config(gt86_engine_config_t *config);

/**
 * @brief Initialize the GT86 engine state component and create FreeRTOS mutex
 * @param config Pointer to configuration struct, or NULL to use defaults
 * @return ESP_OK on success, or ESP_ERR_NO_MEM / ESP_ERR_INVALID_ARG
 */
esp_err_t gt86_engine_init(const gt86_engine_config_t *config);

/**
 * @brief Deinitialize component, stop tasks if any, and free FreeRTOS mutex
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_deinit(void);

/**
 * @brief Check if the component is initialized and ready
 * @return true if initialized, false otherwise
 */
bool gt86_engine_is_initialized(void);

/**
 * @brief Parse incoming CAN frame from TWAI / MCP2515
 * 
 * Automatically handles:
 *  - 0x360: ECT (Water Temp = byte[3] - 40) & EOT (Oil Temp = byte[2] - 40)
 *  - 0x140: Engine RPM (bytes[2,3] & 0x3FFF) for min-hold safety logic
 *  - Configured Aftermarket CAN ID (default 0x362): Oil Pressure uint16 LE
 * 
 * @param can_id 11-bit Standard CAN Identifier
 * @param data Pointer to frame payload bytes
 * @param dlc Data length code (bytes in frame)
 * @return true if recognized and parsed, false if ignored
 */
bool gt86_engine_parse_can(uint32_t can_id, const uint8_t *data, uint8_t dlc);

/**
 * @brief Process external oil pressure sensor analog voltage
 * 
 * Converts 0.5V ~ 4.5V -> 0.0 ~ 10.0 bar, applies EMA low-pass filter,
 * validates against wire open (<0.20V) and short to 5V (>4.80V),
 * and updates conditioned min hold and peak hold.
 * 
 * @param voltage Sensor voltage in Volts (0.0f .. 5.0f)
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE if not initialized
 */
esp_err_t gt86_engine_update_oil_press_voltage(float voltage);

/**
 * @brief Manually inject or update Engine RPM (if parsed outside this component)
 *        Feeds the min-hold safety algorithm.
 * @param rpm Engine RPM
 */
void gt86_engine_set_rpm(uint16_t rpm);

/**
 * @brief Thread-safe retrieval of entire engine telemetry state
 * @param[out] out_data Destination buffer
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if out_data is NULL, or ESP_ERR_TIMEOUT
 */
esp_err_t gt86_engine_get_data(gt86_engine_data_t *out_data);

/**
 * @brief Thread-safe retrieval of peak and min hold values
 * @param[out] out_peaks Destination buffer
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_get_peaks(gt86_engine_peaks_t *out_peaks);

/**
 * @brief Thread-safe retrieval of evaluated 3-stage warning states
 * @param[out] out_warnings Destination buffer
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_get_warnings(gt86_engine_warning_t *out_warnings);

/**
 * @brief Reset peak values (Water Peak, Oil Temp Peak, Oil Press Peak)
 *        and reset Oil Press Min to current running pressure (or standby max).
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_reset_peaks(void);

/**
 * @brief Reset only oil pressure min-hold metric
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_reset_oil_press_min(void);

/**
 * @brief Clear external oil pressure sensor presence (sets oil_press_bar = -1.0f "NO SENSOR")
 *        Used when Demo/Simulator stops or external sensor disconnects.
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_clear_oil_press_sensor(void);

/**
 * @brief Reset live engine gauge values (temps, RPM, peaks, oil press "NO SENSOR") to 0
 *        Used when Demo/Simulator stops so gauges return to zeroed standby state.
 * @return ESP_OK on success
 */
esp_err_t gt86_engine_reset_live_state(void);

/**
 * @brief Fast accessor helper for LVGL UI (e.g. gt86_defi_ui_43)
 * @param[out] water_temp Coolant temperature (℃)
 * @param[out] water_peak Coolant peak hold (℃)
 * @param[out] oil_temp Oil temperature (℃)
 * @param[out] oil_peak Oil temp peak hold (℃)
 * @param[out] oil_press Oil pressure (bar)
 * @param[out] oil_min Oil pressure min hold (bar)
 */
void gt86_engine_get_ui_metrics(float *water_temp, float *water_peak,
                                float *oil_temp, float *oil_peak,
                                float *oil_press, float *oil_min);

/**
 * @brief Update warning thresholds at runtime (thread-safe) and re-evaluate warnings.
 */
esp_err_t gt86_engine_set_thresholds(float water_caution_c, float water_danger_c,
                                     float oil_temp_caution_c, float oil_temp_danger_c,
                                     float oil_press_caution_bar, float oil_press_danger_bar);

#ifdef __cplusplus
}
#endif

#endif /* GT86_ENGINE_H */
