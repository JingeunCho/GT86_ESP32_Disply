/**
 * @file gt86_engine.c
 * @brief Implementation of Toyota 86 Engine State & Oil Pressure Domain Component
 * 
 * Hardware Target: ESP32-S3 / ESP32-P4 (ESP-IDF 5.x)
 */

#include "gt86_engine.h"
#include "gt86_can.h"
#include <string.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "gt86_engine";

/* Mutex acquisition timeout */
#define ENGINE_MUTEX_TIMEOUT_MS     50

/* Fallback default standby min pressure until warm condition triggers */
#define GT86_OIL_PRESS_STANDBY_MIN  9.99f

/* ============================================================================
 * Internal State Structure
 * ============================================================================ */
static struct {
    bool                  initialized;
    SemaphoreHandle_t     mutex;
    gt86_engine_config_t  config;
    gt86_engine_data_t    data;
    bool                  ema_initialized;
} s_engine_ctx = {0};

/* ============================================================================
 * Internal Static Helpers
 * ============================================================================ */

static inline float clampf(float val, float min_val, float max_val)
{
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

static inline uint16_t read_uint16_le(const uint8_t *buf)
{
    return (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
}

static inline bool lock_engine(TickType_t wait_ticks)
{
    if (s_engine_ctx.mutex == NULL) {
        return false;
    }
    return (xSemaphoreTake(s_engine_ctx.mutex, wait_ticks) == pdTRUE);
}

static inline void unlock_engine(void)
{
    if (s_engine_ctx.mutex != NULL) {
        xSemaphoreGive(s_engine_ctx.mutex);
    }
}

/**
 * @brief Internal warning evaluator (MUST be called with mutex held)
 */
static void evaluate_warnings_locked(void)
{
    gt86_engine_config_t *cfg = &s_engine_ctx.config;
    gt86_engine_data_t *d = &s_engine_ctx.data;

    /* 1. Coolant Water Temperature Evaluation */
    if (d->water_temp_c >= cfg->water_warn_danger_c) {
        d->warnings.water_temp = GT86_WARN_DANGER;
    } else if (d->water_temp_c >= cfg->water_warn_caution_c) {
        d->warnings.water_temp = GT86_WARN_CAUTION;
    } else {
        d->warnings.water_temp = GT86_WARN_NORMAL;
    }

    /* 2. Engine Oil Temperature Evaluation */
    if (d->oil_temp_c >= cfg->oil_temp_warn_danger_c) {
        d->warnings.oil_temp = GT86_WARN_DANGER;
    } else if (d->oil_temp_c >= cfg->oil_temp_warn_caution_c) {
        d->warnings.oil_temp = GT86_WARN_CAUTION;
    } else {
        d->warnings.oil_temp = GT86_WARN_NORMAL;
    }

    /* 3. Engine Oil Pressure Evaluation */
    if (!d->oil_press_sensor_present || d->oil_press_bar < 0.0f) {
        d->warnings.oil_press = GT86_WARN_NORMAL;
    } else if (cfg->oil_press_warn_require_running && !d->engine_running) {
        /* Silence low oil pressure alarm if engine is stopped (ACC / IGN ON before crank) */
        d->warnings.oil_press = GT86_WARN_NORMAL;
    } else {
        if (d->oil_press_bar <= cfg->oil_press_warn_danger_bar) {
            d->warnings.oil_press = GT86_WARN_DANGER;
        } else if (d->oil_press_bar <= cfg->oil_press_warn_caution_bar) {
            d->warnings.oil_press = GT86_WARN_CAUTION;
        } else {
            d->warnings.oil_press = GT86_WARN_NORMAL;
        }
    }

    /* 4. Determine overall worst warning state */
    gt86_warn_level_t max_warn = d->warnings.water_temp;
    if (d->warnings.oil_temp > max_warn) {
        max_warn = d->warnings.oil_temp;
    }
    if (d->warnings.oil_press > max_warn) {
        max_warn = d->warnings.oil_press;
    }

    d->warnings.overall = max_warn;
    d->warnings.alarm_active = (max_warn == GT86_WARN_DANGER);
}

/**
 * @brief Internal conditioned min-hold and peak update (MUST be called with mutex held)
 */
static void update_oil_press_metrics_locked(float filtered_bar)
{
    gt86_engine_config_t *cfg = &s_engine_ctx.config;
    gt86_engine_data_t *d = &s_engine_ctx.data;

    d->oil_press_bar = filtered_bar;

    /* Update Peak Pressure */
    if (filtered_bar > d->peaks.oil_press_peak_bar) {
        d->peaks.oil_press_peak_bar = filtered_bar;
    }

    /* Conditioned Min-Hold Algorithm:
     * To prevent false 0.00 bar capture during cold cranking or engine stop:
     * 1. Engine must be running at or above threshold (e.g. >= 1000 RPM)
     * 2. Engine warm-up status must be achieved (ECT or EOT reached target)
     * 3. No oil pressure sensor electrical faults
     */
    bool rpm_valid = (d->engine_rpm >= cfg->min_hold_rpm_threshold);
    bool no_fault = ((d->fault_flags & (GT86_ENGINE_FAULT_PRESS_OPEN | GT86_ENGINE_FAULT_PRESS_SHORT)) == 0);

    if (rpm_valid && d->engine_warmed_up && no_fault) {
        if (!d->peaks.min_hold_active) {
            /* First activation of valid min hold */
            d->peaks.oil_press_min_bar = filtered_bar;
            d->peaks.min_hold_active = true;
            ESP_LOGI(TAG, "Oil Press Min-Hold active! Initial base: %.2f bar (RPM: %u, ECT: %.1f C, EOT: %.1f C)",
                     filtered_bar, d->engine_rpm, d->water_temp_c, d->oil_temp_c);
        } else {
            if (filtered_bar < d->peaks.oil_press_min_bar) {
                d->peaks.oil_press_min_bar = filtered_bar;
            }
        }
    }
}

/* ============================================================================
 * Public API Implementations
 * ============================================================================ */

void gt86_engine_get_default_config(gt86_engine_config_t *config)
{
    if (config == NULL) {
        return;
    }

    memset(config, 0, sizeof(gt86_engine_config_t));

    /* Oil Pressure Sensor Default Configuration (0.5V ~ 4.5V -> 0.0 ~ 10.0 bar) */
    config->press_mode              = GT86_OIL_PRESS_MODE_ANALOG_VOLTAGE;
    config->press_v_min             = 0.50f;
    config->press_v_max             = 4.50f;
    config->press_bar_min           = 0.00f;
    config->press_bar_max           = 10.00f;
    config->press_ema_alpha         = 0.25f;

    /* Aftermarket CAN Settings */
    config->aftermarket_can_id      = GT86_CAN_ID_AFTERMARKET_PRESS_1; /* 0x362 */
    config->can_press_byte_offset   = 0;
    config->can_press_scale         = 0.01f;

    /* Peak & Min Hold Safety Thresholds */
    config->min_hold_rpm_threshold  = 1000;
    config->min_hold_water_temp_c   = 60.0f;
    config->min_hold_oil_temp_c     = 50.0f;

    /* 3-Stage Warning Thresholds */
    config->water_warn_caution_c        = 98.0f;
    config->water_warn_danger_c         = 105.0f;

    config->oil_temp_warn_caution_c     = 115.0f;
    config->oil_temp_warn_danger_c      = 122.0f;

    config->oil_press_warn_caution_bar  = 1.80f;
    config->oil_press_warn_danger_bar   = 1.20f;

    config->oil_press_warn_require_running = false;
}

esp_err_t gt86_engine_init(const gt86_engine_config_t *config)
{
    if (s_engine_ctx.initialized) {
        ESP_LOGW(TAG, "gt86_engine already initialized, re-configuring.");
    }

    if (s_engine_ctx.mutex == NULL) {
        s_engine_ctx.mutex = xSemaphoreCreateMutex();
        if (s_engine_ctx.mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create FreeRTOS mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    if (config != NULL) {
        memcpy(&s_engine_ctx.config, config, sizeof(gt86_engine_config_t));
    } else {
        gt86_engine_get_default_config(&s_engine_ctx.config);
    }

    /* Initialize runtime telemetry state */
    memset(&s_engine_ctx.data, 0, sizeof(gt86_engine_data_t));

    /* Clean zero standby values before first CAN message arrives */
    s_engine_ctx.data.water_temp_c            = 0.0f;
    s_engine_ctx.data.oil_temp_c              = 0.0f;
    s_engine_ctx.data.oil_press_sensor_present = false;
    s_engine_ctx.data.oil_press_bar           = -1.0f;
    s_engine_ctx.data.oil_press_raw_bar       = -1.0f;
    s_engine_ctx.data.oil_press_raw_v         = 0.0f;
    s_engine_ctx.data.engine_rpm              = 0;

    s_engine_ctx.data.peaks.water_temp_peak_c = 0.0f;
    s_engine_ctx.data.peaks.oil_temp_peak_c   = 0.0f;
    s_engine_ctx.data.peaks.oil_press_peak_bar= 0.0f;
    s_engine_ctx.data.peaks.oil_press_min_bar = GT86_OIL_PRESS_STANDBY_MIN;
    s_engine_ctx.data.peaks.min_hold_active   = false;

    s_engine_ctx.ema_initialized = false;
    s_engine_ctx.initialized     = true;

    if (lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        evaluate_warnings_locked();
        unlock_engine();
    }

    ESP_LOGI(TAG, "GT86 Engine component initialized (Mode: %s, Min-Hold RPM: %u)",
             (s_engine_ctx.config.press_mode == GT86_OIL_PRESS_MODE_CAN_BUS) ? "CAN" : "Analog Voltage",
             s_engine_ctx.config.min_hold_rpm_threshold);

    return ESP_OK;
}

esp_err_t gt86_engine_deinit(void)
{
    if (!s_engine_ctx.initialized) {
        return ESP_OK;
    }

    if (s_engine_ctx.mutex != NULL) {
        if (xSemaphoreTake(s_engine_ctx.mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            s_engine_ctx.initialized = false;
            xSemaphoreGive(s_engine_ctx.mutex);
        }
        vSemaphoreDelete(s_engine_ctx.mutex);
        s_engine_ctx.mutex = NULL;
    }

    s_engine_ctx.initialized = false;
    ESP_LOGI(TAG, "GT86 Engine component deinitialized");
    return ESP_OK;
}

bool gt86_engine_is_initialized(void)
{
    return s_engine_ctx.initialized;
}

bool gt86_engine_parse_can(uint32_t can_id, const uint8_t *data, uint8_t dlc)
{
    if (!s_engine_ctx.initialized || data == NULL || dlc == 0) {
        return false;
    }

    bool handled = false;

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return false;
    }

    gt86_engine_data_t *d = &s_engine_ctx.data;
    gt86_engine_config_t *cfg = &s_engine_ctx.config;

    uint32_t effective_id = can_id;
    if (gt86_can_get_vehicle_profile() == GT86_VEHICLE_GR86_ZN8) {
        if (can_id == GR86_CAN_ID_TEMPS) {
            effective_id = GT86_CAN_ID_ENGINE_TEMPS;
        } else if (can_id == GR86_CAN_ID_ENGINE_RPM) {
            effective_id = GT86_CAN_ID_ENGINE_RPM;
        } else if (can_id == GT86_CAN_ID_ENGINE_TEMPS || can_id == GT86_CAN_ID_ENGINE_RPM) {
            unlock_engine();
            return false;
        }
    }

    switch (effective_id) {
        /* ====================================================================
         * 0x360 (864 dec): Engine Coolant & Oil Temperatures
         * Byte 2: Engine Oil Temp  = data[2] - 40.0f (℃)
         * Byte 3: Coolant Temp     = data[3] - 40.0f (℃)
         * ==================================================================== */
        case GT86_CAN_ID_ENGINE_TEMPS: {
            if (dlc >= 4) {
                float eot = (float)data[2] - 40.0f;
                float ect = (float)data[3] - 40.0f;

                /* Sensor sanity range validation (-40.0℃ ~ 215.0℃) */
                if (data[2] == 0xFF) {
                    d->fault_flags |= GT86_ENGINE_FAULT_OIL_TEMP_ERR;
                } else {
                    d->fault_flags &= ~GT86_ENGINE_FAULT_OIL_TEMP_ERR;
                    d->oil_temp_c = eot;
                    if (eot > d->peaks.oil_temp_peak_c) {
                        d->peaks.oil_temp_peak_c = eot;
                    }
                }

                if (data[3] == 0xFF) {
                    d->fault_flags |= GT86_ENGINE_FAULT_WATER_TEMP_ERR;
                } else {
                    d->fault_flags &= ~GT86_ENGINE_FAULT_WATER_TEMP_ERR;
                    d->water_temp_c = ect;
                    if (ect > d->peaks.water_temp_peak_c) {
                        d->peaks.water_temp_peak_c = ect;
                    }
                }

                /* Warm-up status evaluation */
                if (d->water_temp_c >= cfg->min_hold_water_temp_c ||
                    d->oil_temp_c >= cfg->min_hold_oil_temp_c) {
                    d->engine_warmed_up = true;
                }

                evaluate_warnings_locked();
                d->sample_count++;
                d->last_sample_us = esp_timer_get_time();
                handled = true;
            }
            break;
        }

        /* ====================================================================
         * 0x140 (320 dec): Engine RPM (used for min-hold safety logic)
         * Bytes 2..3: uint16 LE & 0x3FFF
         * ==================================================================== */
        case GT86_CAN_ID_ENGINE_RPM: {
            if (dlc >= 4) {
                uint16_t raw_rpm = read_uint16_le(&data[2]) & 0x3FFF;
                d->engine_rpm = raw_rpm;
                d->engine_running = (raw_rpm >= 500);

                evaluate_warnings_locked();
                d->sample_count++;
                d->last_sample_us = esp_timer_get_time();
                handled = true;
            }
            break;
        }

        default: {
            /* Check if matches configured aftermarket CAN oil pressure frame (default 0x362) */
            if (can_id == cfg->aftermarket_can_id ||
                can_id == GT86_CAN_ID_AFTERMARKET_PRESS_1) {

                uint8_t offset = cfg->can_press_byte_offset;
                if (dlc >= 5 && data[4] != 0) {
                    /* Sensor open/short fault reported in gt86_can_362_raw_t.sensor_fault */
                    d->oil_press_sensor_present = false;
                    d->oil_press_bar = -1.0f;
                    d->oil_press_raw_bar = -1.0f;
                    s_engine_ctx.ema_initialized = false;
                    evaluate_warnings_locked();

                    d->sample_count++;
                    d->last_sample_us = esp_timer_get_time();
                    handled = true;
                } else if (dlc >= offset + 2) {
                    uint16_t raw_val = read_uint16_le(&data[offset]);
                    float raw_bar = (float)raw_val * cfg->can_press_scale;
                    d->oil_press_sensor_present = true;
                    d->oil_press_raw_bar = raw_bar;

                    /* EMA filtering */
                    float alpha = clampf(cfg->press_ema_alpha, 0.01f, 1.0f);
                    float filtered_bar;
                    if (!s_engine_ctx.ema_initialized) {
                        filtered_bar = raw_bar;
                        s_engine_ctx.ema_initialized = true;
                    } else {
                        filtered_bar = (alpha * raw_bar) + ((1.0f - alpha) * d->oil_press_bar);
                    }

                    update_oil_press_metrics_locked(filtered_bar);
                    evaluate_warnings_locked();

                    d->sample_count++;
                    d->last_sample_us = esp_timer_get_time();
                    handled = true;
                }
            }
            break;
        }
    }

    unlock_engine();
    return handled;
}

esp_err_t gt86_engine_update_oil_press_voltage(float voltage)
{
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_engine_config_t *cfg = &s_engine_ctx.config;
    gt86_engine_data_t *d = &s_engine_ctx.data;

    d->oil_press_raw_v = voltage;

    /* Electrical Fault Detection:
     * - Wire break / open circuit: typically pulls down < 0.20V
     * - Short circuit to 5V power: typically > 4.80V
     */
    if (voltage < 0.20f || voltage > 4.80f) {
        if (voltage < 0.20f) {
            d->fault_flags |= GT86_ENGINE_FAULT_PRESS_OPEN;
            d->fault_flags &= ~GT86_ENGINE_FAULT_PRESS_SHORT;
        } else {
            d->fault_flags |= GT86_ENGINE_FAULT_PRESS_SHORT;
            d->fault_flags &= ~GT86_ENGINE_FAULT_PRESS_OPEN;
        }
        d->oil_press_sensor_present = false;
        d->oil_press_bar = -1.0f;
        d->oil_press_raw_bar = -1.0f;
        s_engine_ctx.ema_initialized = false;
        evaluate_warnings_locked();
        d->sample_count++;
        d->last_sample_us = esp_timer_get_time();
        unlock_engine();
        return ESP_OK;
    }

    d->fault_flags &= ~(GT86_ENGINE_FAULT_PRESS_OPEN | GT86_ENGINE_FAULT_PRESS_SHORT);
    d->oil_press_sensor_present = true;

    /* Linear voltage to pressure mapping:
     * Pressure = MinBar + ((V - VMin) / (VMax - VMin)) * (MaxBar - MinBar)
     */
    float clamped_v = clampf(voltage, cfg->press_v_min, cfg->press_v_max);
    float span_v = cfg->press_v_max - cfg->press_v_min;
    if (span_v <= 0.001f) {
        span_v = 4.0f;
    }
    float span_bar = cfg->press_bar_max - cfg->press_bar_min;
    float raw_bar = cfg->press_bar_min + ((clamped_v - cfg->press_v_min) / span_v) * span_bar;

    d->oil_press_raw_bar = raw_bar;

    /* EMA low-pass filtering */
    float alpha = clampf(cfg->press_ema_alpha, 0.01f, 1.0f);
    float filtered_bar;
    if (!s_engine_ctx.ema_initialized) {
        filtered_bar = raw_bar;
        s_engine_ctx.ema_initialized = true;
    } else {
        filtered_bar = (alpha * raw_bar) + ((1.0f - alpha) * d->oil_press_bar);
    }

    update_oil_press_metrics_locked(filtered_bar);
    evaluate_warnings_locked();

    d->sample_count++;
    d->last_sample_us = esp_timer_get_time();

    unlock_engine();
    return ESP_OK;
}

void gt86_engine_set_rpm(uint16_t rpm)
{
    if (!s_engine_ctx.initialized) {
        return;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return;
    }

    s_engine_ctx.data.engine_rpm = rpm;
    s_engine_ctx.data.engine_running = (rpm >= 500);

    evaluate_warnings_locked();
    unlock_engine();
}

esp_err_t gt86_engine_get_data(gt86_engine_data_t *out_data)
{
    if (out_data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    memcpy(out_data, &s_engine_ctx.data, sizeof(gt86_engine_data_t));
    unlock_engine();

    return ESP_OK;
}

esp_err_t gt86_engine_get_peaks(gt86_engine_peaks_t *out_peaks)
{
    if (out_peaks == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    memcpy(out_peaks, &s_engine_ctx.data.peaks, sizeof(gt86_engine_peaks_t));
    unlock_engine();

    return ESP_OK;
}

esp_err_t gt86_engine_get_warnings(gt86_engine_warning_t *out_warnings)
{
    if (out_warnings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    memcpy(out_warnings, &s_engine_ctx.data.warnings, sizeof(gt86_engine_warning_t));
    unlock_engine();

    return ESP_OK;
}

esp_err_t gt86_engine_reset_peaks(void)
{
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_engine_data_t *d = &s_engine_ctx.data;
    gt86_engine_config_t *cfg = &s_engine_ctx.config;

    d->peaks.water_temp_peak_c = d->water_temp_c;
    d->peaks.oil_temp_peak_c   = d->oil_temp_c;
    d->peaks.oil_press_peak_bar= (d->oil_press_sensor_present && d->oil_press_bar >= 0.0f) ? d->oil_press_bar : 0.0f;

    /* Conditioned min-hold reset */
    bool rpm_valid = (d->engine_rpm >= cfg->min_hold_rpm_threshold);
    bool no_fault = ((d->fault_flags & (GT86_ENGINE_FAULT_PRESS_OPEN | GT86_ENGINE_FAULT_PRESS_SHORT)) == 0);

    if (d->oil_press_sensor_present && d->oil_press_bar >= 0.0f && rpm_valid && d->engine_warmed_up && no_fault) {
        d->peaks.oil_press_min_bar = d->oil_press_bar;
        d->peaks.min_hold_active   = true;
    } else {
        d->peaks.oil_press_min_bar = GT86_OIL_PRESS_STANDBY_MIN;
        d->peaks.min_hold_active   = false;
    }

    ESP_LOGI(TAG, "Peaks reset: ECT_pk=%.1f, EOT_pk=%.1f, OilP_pk=%.2f, OilP_min=%.2f (active=%d)",
             d->peaks.water_temp_peak_c, d->peaks.oil_temp_peak_c,
             d->peaks.oil_press_peak_bar, d->peaks.oil_press_min_bar, d->peaks.min_hold_active);

    unlock_engine();
    return ESP_OK;
}

esp_err_t gt86_engine_reset_oil_press_min(void)
{
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_engine_data_t *d = &s_engine_ctx.data;
    gt86_engine_config_t *cfg = &s_engine_ctx.config;

    bool rpm_valid = (d->engine_rpm >= cfg->min_hold_rpm_threshold);
    bool no_fault = ((d->fault_flags & (GT86_ENGINE_FAULT_PRESS_OPEN | GT86_ENGINE_FAULT_PRESS_SHORT)) == 0);

    if (d->oil_press_sensor_present && d->oil_press_bar >= 0.0f && rpm_valid && d->engine_warmed_up && no_fault) {
        d->peaks.oil_press_min_bar = d->oil_press_bar;
        d->peaks.min_hold_active   = true;
    } else {
        d->peaks.oil_press_min_bar = GT86_OIL_PRESS_STANDBY_MIN;
        d->peaks.min_hold_active   = false;
    }

    unlock_engine();
    return ESP_OK;
}

esp_err_t gt86_engine_clear_oil_press_sensor(void)
{
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_engine_data_t *d = &s_engine_ctx.data;
    d->oil_press_sensor_present  = false;
    d->oil_press_bar             = -1.0f;
    d->oil_press_raw_bar         = -1.0f;
    d->peaks.oil_press_peak_bar  = 0.0f;
    d->peaks.oil_press_min_bar   = GT86_OIL_PRESS_STANDBY_MIN;
    d->peaks.min_hold_active     = false;
    s_engine_ctx.ema_initialized = false;

    evaluate_warnings_locked();
    unlock_engine();
    return ESP_OK;
}

esp_err_t gt86_engine_reset_live_state(void)
{
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_engine_data_t *d = &s_engine_ctx.data;
    d->water_temp_c              = 0.0f;
    d->oil_temp_c                = 0.0f;
    d->engine_rpm                = 0;
    d->engine_running            = false;
    d->engine_warmed_up          = false;
    d->fault_flags               = 0;
    d->oil_press_sensor_present  = false;
    d->oil_press_bar             = -1.0f;
    d->oil_press_raw_bar         = -1.0f;
    d->oil_press_raw_v           = 0.0f;
    d->peaks.water_temp_peak_c   = 0.0f;
    d->peaks.oil_temp_peak_c     = 0.0f;
    d->peaks.oil_press_peak_bar  = 0.0f;
    d->peaks.oil_press_min_bar   = GT86_OIL_PRESS_STANDBY_MIN;
    d->peaks.min_hold_active     = false;
    s_engine_ctx.ema_initialized = false;

    evaluate_warnings_locked();
    unlock_engine();
    return ESP_OK;
}

void gt86_engine_get_ui_metrics(float *water_temp, float *water_peak,
                                float *oil_temp, float *oil_peak,
                                float *oil_press, float *oil_min)
{
    if (!s_engine_ctx.initialized) {
        return;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return;
    }

    gt86_engine_data_t *d = &s_engine_ctx.data;

    if (water_temp)  *water_temp  = d->water_temp_c;
    if (water_peak)  *water_peak  = d->peaks.water_temp_peak_c;
    if (oil_temp)    *oil_temp    = d->oil_temp_c;
    if (oil_peak)    *oil_peak    = d->peaks.oil_temp_peak_c;
    if (oil_press)   *oil_press   = d->oil_press_bar;
    if (oil_min)     *oil_min     = d->peaks.oil_press_min_bar;

    unlock_engine();
}

esp_err_t gt86_engine_set_thresholds(float water_caution_c, float water_danger_c,
                                     float oil_temp_caution_c, float oil_temp_danger_c,
                                     float oil_press_caution_bar, float oil_press_danger_bar)
{
    if (!s_engine_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lock_engine(pdMS_TO_TICKS(ENGINE_MUTEX_TIMEOUT_MS))) {
        return ESP_ERR_TIMEOUT;
    }

    s_engine_ctx.config.water_warn_caution_c       = water_caution_c;
    s_engine_ctx.config.water_warn_danger_c        = water_danger_c;
    s_engine_ctx.config.oil_temp_warn_caution_c    = oil_temp_caution_c;
    s_engine_ctx.config.oil_temp_warn_danger_c     = oil_temp_danger_c;
    s_engine_ctx.config.oil_press_warn_caution_bar = oil_press_caution_bar;
    s_engine_ctx.config.oil_press_warn_danger_bar  = oil_press_danger_bar;

    evaluate_warnings_locked();
    unlock_engine();
    return ESP_OK;
}
