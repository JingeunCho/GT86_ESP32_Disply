/**
 * @file gt86_trip_fuel.h
 * @brief Toyota 86 (ZN6 / ZC6 / ZN8) Trip Computer & Fuel Economy Domain Component
 * 
 * Hardware Target: ESP32-S3 / ESP32-P4 (ESP-IDF 5.x)
 * 
 * Features:
 *  1. GT86 High-Speed 500kbps CAN Bus Decoding:
 *     - CAN ID 0x0D1 (209 dec): Vehicle speed (km/h) via uint16 LE * 0.015694f.
 *     - CAN ID 0x140 (320 dec): Engine RPM (14-bit uint16 LE & 0x3FFF),
 *                               Accelerator / throttle pedal % (data[0] / 2.55f).
 *     - CAN ID 0x361 (865 dec) / 0x140 / ADC: Battery voltage (10.0V ~ 16.0V).
 *     - CAN ID 0x361 (865 dec) / Sender: Fuel tank remaining percentage (0.0 ~ 100.0%).
 *  2. Independent Dual Trip Meter Integration (TRIP A & TRIP B):
 *     - High-resolution microsecond time integration: d = v * dt.
 *     - Independent accumulation of travel distance, operating time, and consumed fuel.
 *     - Non-Volatile Storage (NVS) wear-leveled persistence across reboots.
 *     - Active trip switching (gt86_trip_switch) & reset APIs (gt86_trip_reset).
 *  3. Real-Time Fuel Economy Calculation Engine:
 *     - Instant Fuel Economy (km/L):
 *       * Deceleration Fuel Cut-Off (DFCO) detection -> clamped to 99.9 km/L.
 *       * Stationary vehicle (speed < 1.0 km/h) -> clamped to 0.0 km/L (L/h idle mode).
 *       * Physics-based Boxer FA20/FA24 volumetric consumption with EMA display smoothing.
 *     - Average Fuel Economy (km/L):
 *       * Integrated distance / consumed fuel for the active trip (km/L).
 *  4. 3-Stage Fuel Warning State:
 *     - NORMAL (> 20.0%), CAUTION (<= 20.0%), DANGER (<= 10.0%).
 *  5. Thread-safe FreeRTOS architecture compatible with ESP32-S3 and ESP32-P4.
 */

#ifndef GT86_TRIP_FUEL_H
#define GT86_TRIP_FUEL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/* ============================================================================
 * 1. Toyota 86 500kbps Standard CAN Identifiers
 * ============================================================================ */
#ifndef GT86_CAN_ID_SPEED_BRAKE
#define GT86_CAN_ID_SPEED_BRAKE         0x0D1   /**< 209 dec: Vehicle Speed (km/h) */
#endif
#ifndef GT86_CAN_ID_ENGINE_RPM
#define GT86_CAN_ID_ENGINE_RPM          0x140   /**< 320 dec: Accel Pedal % & RPM & Alternator */
#endif
#define GT86_CAN_ID_COMB_METER          0x361   /**< 865 dec: Fuel Level sender & Battery Voltage */

/* ============================================================================
 * 2. 3-Stage Warning System (Standard Defi FD Palette)
 * ============================================================================ */
#ifndef GT86_WARN_LEVEL_DEFINED
#define GT86_WARN_LEVEL_DEFINED
typedef enum {
    GT86_WARN_NORMAL  = 0,  /**< Normal condition (Pure White #FFFFFF) */
    GT86_WARN_CAUTION = 1,  /**< Caution condition (Amber Yellow #FFB800) */
    GT86_WARN_DANGER  = 2   /**< Critical alarm (Defi Red #FF2244) */
} gt86_warn_level_t;
#endif

/* ============================================================================
 * 3. Trip Identifier Enum
 * ============================================================================ */
typedef enum {
    GT86_TRIP_A = 0,        /**< TRIP A meter */
    GT86_TRIP_B = 1,        /**< TRIP B meter */
    GT86_TRIP_MAX           /**< Number of independent trip meters */
} gt86_trip_idx_t;

/* ============================================================================
 * 4. Single Trip Record
 * ============================================================================ */
typedef struct {
    float    distance_km;       /**< Accumulated trip distance in kilometers */
    float    fuel_consumed_l;   /**< Accumulated fuel consumed in liters */
    float    avg_economy_kml;   /**< Average fuel economy in km/L (distance / fuel) */
    uint32_t drive_time_s;      /**< Total driving / engine run time in seconds */
} gt86_trip_data_t;

/* ============================================================================
 * 5. Complete Trip & Fuel Telemetry Snapshot
 * ============================================================================ */
typedef struct {
    /* Dynamics & Inputs */
    float             speed_kmh;            /**< Current vehicle speed in km/h */
    uint16_t          rpm;                  /**< Engine RPM (0..9000) */
    float             throttle_pct;         /**< Accelerator pedal position (0.0 ~ 100.0 %) */
    float             battery_volt;         /**< Battery voltage (10.0 ~ 16.0 V) */

    /* Fuel Level & Warnings */
    float             fuel_level_pct;       /**< Remaining fuel percentage (0.0 ~ 100.0 %) */
    float             fuel_remaining_l;     /**< Estimated fuel volume in liters */
    gt86_warn_level_t warn_fuel;            /**< 3-Stage fuel warning level */

    /* Active Trip & Real-time Economy */
    gt86_trip_idx_t   active_trip;          /**< Currently selected trip meter */
    float             active_trip_dist_km;  /**< Distance of active trip (km) */
    float             active_trip_avg_kml;  /**< Average economy of active trip (km/L) */
    float             inst_fuel_kml;        /**< Instantaneous fuel economy (km/L, 0.0 ~ 99.9) */
    float             inst_fuel_lph;        /**< Instantaneous fuel consumption rate (L/h) */
    float             range_km;             /**< Estimated distance to empty (km, 0.0 ~ 999.0) */

    /* Engine Fuel State Flags */
    bool              fuel_cut_active;      /**< True if deceleration fuel cut-off (DFCO) is active */
    bool              is_stationary;        /**< True if vehicle speed < 1.0 km/h */

    /* Independent Trip Accumulators */
    gt86_trip_data_t  trip[GT86_TRIP_MAX];  /**< TRIP A and TRIP B states */
} gt86_trip_fuel_telemetry_t;

/* ============================================================================
 * 6. Configuration Parameters
 * ============================================================================ */
typedef struct {
    float    fuel_tank_capacity_l;          /**< Usable fuel sender capacity (default: 47.5 L for GT86) */
    float    engine_displacement_l;         /**< Engine displacement (default: 2.0 L for FA20) */
    float    fuel_caution_pct;              /**< Caution fuel threshold (default: 20.0 %) */
    float    fuel_danger_pct;               /**< Danger fuel threshold (default: 10.0 %) */
    bool     enable_nvs_autosave;           /**< Enable periodic NVS auto-saving */
    uint32_t nvs_autosave_interval_s;       /**< Auto-save check interval (default: 60 sec) */
    float    nvs_autosave_dist_delta_km;    /**< Min distance change before NVS write (default: 0.1 km) */
} gt86_trip_fuel_config_t;

/* ============================================================================
 * 7. Public API Functions
 * ============================================================================ */

/**
 * @brief Initialize the GT86 Trip Computer & Fuel Management module.
 *        Restores persistent Trip A and Trip B values from ESP32 NVS flash,
 *        creates FreeRTOS mutex, and initializes default sensor thresholds.
 * 
 * @param config Pointer to custom configuration, or NULL to apply factory defaults.
 * @return ESP_OK on success, or ESP-IDF error code.
 */
esp_err_t gt86_trip_fuel_init(const gt86_trip_fuel_config_t *config);

/**
 * @brief Deinitialize the module and flush any uncommitted trip data to NVS.
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_deinit(void);

/**
 * @brief Ingest and parse a raw GT86 CAN frame.
 *        Thread-safe; updates vehicle speed, engine RPM, throttle, battery voltage,
 *        fuel level, and performs numerical integration.
 * 
 * @param can_id 11-bit standard CAN ID (0x0D1, 0x140, 0x361, etc.)
 * @param data 8-byte CAN frame payload
 * @param dlc Data length code (typically 8)
 * @return true if frame was recognized and processed, false otherwise.
 */
bool gt86_trip_fuel_parse_can(uint32_t can_id, const uint8_t *data, uint8_t dlc);

/**
 * @brief Periodic update hook for time-based integration and NVS auto-sync.
 *        Can be called from a periodic FreeRTOS timer or task loop (e.g., 20Hz ~ 100Hz).
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_periodic_update(void);

/**
 * @brief Switch the active trip meter between TRIP A and TRIP B.
 * 
 * @param trip_idx GT86_TRIP_A (0) or GT86_TRIP_B (1).
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if trip_idx is out of range.
 */
esp_err_t gt86_trip_switch(uint8_t trip_idx);

/**
 * @brief Reset the specified trip meter (resets accumulated distance and fuel to 0.0).
 *        Synchronizes the reset state to NVS immediately.
 * 
 * @param trip_idx GT86_TRIP_A (0) or GT86_TRIP_B (1).
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if trip_idx is out of range.
 */
esp_err_t gt86_trip_reset(uint8_t trip_idx);

/**
 * @brief Reset the currently active trip meter (resets accumulated distance and fuel to 0.0).
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_reset_active(void);

/**
 * @brief Reset live speed/RPM/throttle/fuel/instant-economy metrics to 0 (preserves saved Trip A/B NVS data).
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_reset_live(void);

/**
 * @brief Freeze Trip A/B distance, average fuel economy, and NVS autosave during Demo / USB simulation.
 *        Instant fuel economy (INST FUEL) and DFCO still calculate live for visual testing.
 */
void gt86_trip_fuel_set_demo_freeze(bool freeze);

/**
 * @brief Retrieve a thread-safe snapshot of all trip and fuel telemetry.
 * 
 * @param out_telemetry Destination pointer for telemetry struct.
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if out_telemetry is NULL.
 */
esp_err_t gt86_trip_fuel_get_telemetry(gt86_trip_fuel_telemetry_t *out_telemetry);

/**
 * @brief Direct input setter for battery voltage (e.g., from ESP32 ADC or supervisor IC).
 *        Automatically clamped to the valid range [10.0V, 16.0V].
 * 
 * @param voltage Measured battery voltage in volts.
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_set_battery_volt(float voltage);

/**
 * @brief Direct input setter for fuel tank percentage.
 *        Clamped to [0.0%, 100.0%], updates 3-stage warning state.
 * 
 * @param fuel_pct Fuel level percentage.
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_set_fuel_level(float fuel_pct);

/**
 * @brief Persist accumulated trip meters (TRIP A/B distance, fuel, active index) to NVS flash.
 * @return ESP_OK on success, or NVS error code.
 */
esp_err_t gt86_trip_fuel_save_nvs(void);

/**
 * @brief Flush any deferred trip NVS save (set by Core 1 UI actions or periodic autosave).
 *        Call periodically from a low-priority Core 0 task.
 */
void gt86_trip_fuel_flush_pending_nvs(void);

/**
 * @brief Restore accumulated trip meters from NVS flash storage.
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_load_nvs(void);

/**
 * @brief Direct helper to extract UI-ready fields matching `gt86_telemetry_43_t`.
 * 
 * @param[out] trip_dist Active trip distance (km)
 * @param[out] avg_fuel Active trip average economy (km/L)
 * @param[out] inst_fuel Instantaneous fuel economy (km/L)
 * @param[out] fuel_pct Fuel tank level percentage (0..100 %)
 * @param[out] battery_volt Battery voltage (10.0..16.0 V)
 * @param[out] active_trip Active trip index (0: TRIP A, 1: TRIP B)
 * @return ESP_OK on success.
 */
esp_err_t gt86_trip_fuel_get_ui_fields(
    float *trip_dist,
    float *avg_fuel,
    float *inst_fuel,
    uint8_t *fuel_pct,
    float *battery_volt,
    uint8_t *active_trip
);

typedef enum {
    GT86_TRIP_AUTO_RESET_NONE      = 0, /* 초기화 안함 */
    GT86_TRIP_AUTO_RESET_ON_IGN    = 1, /* 시동 시 (Trip A 초기화) */
    GT86_TRIP_AUTO_RESET_ON_REFUEL = 2, /* 주유 시 (Trip A 초기화) */
} gt86_trip_auto_reset_mode_t;

void gt86_trip_set_auto_reset_mode(gt86_trip_auto_reset_mode_t mode);
gt86_trip_auto_reset_mode_t gt86_trip_get_auto_reset_mode(void);

/**
 * @brief Update fuel level warning thresholds at runtime (thread-safe).
 * @param warn_pct Caution threshold (%)
 * @param danger_pct Danger threshold (%)
 * @return ESP_OK on success
 */
esp_err_t gt86_trip_fuel_set_fuel_thresholds(uint8_t warn_pct, uint8_t danger_pct);

#ifdef __cplusplus
}
#endif

#endif /* GT86_TRIP_FUEL_H */
