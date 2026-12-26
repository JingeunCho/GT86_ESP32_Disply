/**
 * @file gt86_telemetry_hub.c
 * @brief Telemetry Hub Implementation
 */

#include "gt86_telemetry_hub.h"
#include <string.h>
#include <math.h>

#if !defined(LVGL_LIVE_PREVIEW) && !defined(__EMSCRIPTEN__) && defined(__has_include) && __has_include("freertos/FreeRTOS.h")
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "gt86_display.h"
#include "gt86_trip_fuel.h"
#include "gt86_engine.h"
#else
typedef void *SemaphoreHandle_t;
typedef int BaseType_t;
typedef uint32_t TickType_t;
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
static int s_dummy_mutex;
#define xSemaphoreCreateMutex() ((SemaphoreHandle_t)&s_dummy_mutex)
#define xSemaphoreTake(m, t)    ((void)(m), (void)(t), pdTRUE)
#define xSemaphoreGive(m)       ((void)(m))
static inline int64_t esp_timer_get_time(void) { return 0; }
#define ESP_LOGI(tag, fmt, ...) ((void)(tag))
__attribute__((weak)) void gt86_display_update_telemetry(const gt86_telemetry_43_t *data) { (void)data; }
__attribute__((weak)) int gt86_trip_switch(uint8_t trip_idx) { (void)trip_idx; return 0; }
__attribute__((weak)) int gt86_trip_reset_active(void) { return 0; }
__attribute__((weak)) int gt86_engine_reset_peaks(void) { return 0; }
#endif

static const char *TAG = "GT86_HUB";

static SemaphoreHandle_t s_hub_mutex = NULL;
static gt86_hub_state_t s_current_state;

void gt86_hub_init(void)
{
    if (!s_hub_mutex) {
        s_hub_mutex = xSemaphoreCreateMutex();
    }

    memset(&s_current_state, 0, sizeof(s_current_state));

    /* Clean zero-initialized standby state until real CAN / NVS telemetry arrives */
    s_current_state.water_temp      = 0.0f;
    s_current_state.water_temp_peak = 0.0f;
    s_current_state.oil_temp        = 0.0f;
    s_current_state.oil_temp_peak   = 0.0f;
    s_current_state.oil_press       = -1.0f;
    s_current_state.oil_press_min   = 9.99f;

    s_current_state.trip_a_dist     = 0.0f;
    s_current_state.trip_b_dist     = 0.0f;
    s_current_state.trip_dist       = 0.0f;
    s_current_state.avg_fuel        = 0.0f;
    s_current_state.inst_fuel       = 0.0f;
    s_current_state.fuel_level_pct  = 0;
    s_current_state.battery_volt    = 0.0f;
    s_current_state.active_trip     = 0;

    s_current_state.rpm             = 0;
    s_current_state.speed_kmh       = 0.0f;

    ESP_LOGI(TAG, "Telemetry Hub initialized");
}

void gt86_hub_set_state(const gt86_hub_state_t *new_state)
{
    if (!new_state || !s_hub_mutex) return;

    if (xSemaphoreTake(s_hub_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        memcpy(&s_current_state, new_state, sizeof(gt86_hub_state_t));
        s_current_state.last_update_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
        xSemaphoreGive(s_hub_mutex);
    }
}

void gt86_hub_get_state(gt86_hub_state_t *out_state)
{
    if (!out_state || !s_hub_mutex) return;

    if (xSemaphoreTake(s_hub_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        memcpy(out_state, &s_current_state, sizeof(gt86_hub_state_t));
        xSemaphoreGive(s_hub_mutex);
    }
}

void gt86_hub_sync_to_display(void)
{
    if (!s_hub_mutex) return;

    gt86_telemetry_43_t ui_data;
    if (xSemaphoreTake(s_hub_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        ui_data.water_temp      = s_current_state.water_temp;
        ui_data.water_temp_peak = s_current_state.water_temp_peak;
        ui_data.oil_temp        = s_current_state.oil_temp;
        ui_data.oil_temp_peak   = s_current_state.oil_temp_peak;
        ui_data.oil_press       = s_current_state.oil_press;
        ui_data.oil_press_min   = s_current_state.oil_press_min;

        ui_data.trip_dist       = (s_current_state.active_trip == 0) ?
                                  s_current_state.trip_a_dist : s_current_state.trip_b_dist;
        ui_data.avg_fuel        = s_current_state.avg_fuel;
        ui_data.inst_fuel       = s_current_state.inst_fuel;
        ui_data.fuel_level_pct  = s_current_state.fuel_level_pct;
        ui_data.battery_volt    = s_current_state.battery_volt;
        ui_data.active_trip     = s_current_state.active_trip;
        ui_data.gear            = s_current_state.gear;
        ui_data.trc_mode        = s_current_state.trc_mode;
        ui_data.cruise_state    = s_current_state.cruise_state;
        ui_data.handbrake_on    = s_current_state.handbrake_on;
        ui_data.door_lock_state = s_current_state.door_lock_state;
        ui_data.flkc_valid       = s_current_state.flkc_valid;
        ui_data.fbkc_valid       = s_current_state.fbkc_valid;
        ui_data.iam_valid        = s_current_state.iam_valid;
        ui_data.knock_corr_valid = s_current_state.knock_corr_valid;
        ui_data.maf_volt_valid   = s_current_state.maf_volt_valid;
        ui_data.c_afr            = s_current_state.c_afr;
        ui_data.r_afr            = s_current_state.r_afr;
        ui_data.flkc_deg         = s_current_state.flkc_deg;
        ui_data.fbkc_deg         = s_current_state.fbkc_deg;
        ui_data.iam              = s_current_state.iam;
        ui_data.knock_corr_deg   = s_current_state.knock_corr_deg;
        ui_data.throttle_pct     = s_current_state.throttle_pct;
        ui_data.engine_load_pct  = s_current_state.engine_load_pct;
        ui_data.engine_load_valid = s_current_state.engine_load_valid;
        ui_data.brake_bar        = s_current_state.brake_bar;
        ui_data.intake_temp     = s_current_state.intake_temp;
        ui_data.ambient_temp    = s_current_state.ambient_temp;
        ui_data.cat_temp        = s_current_state.cat_temp;
        ui_data.range_km        = s_current_state.range_km;
        ui_data.rpm             = s_current_state.rpm;
        ui_data.speed_kmh       = s_current_state.speed_kmh;
        ui_data.wheel_fl_kmh    = s_current_state.wheel_fl_kmh;
        ui_data.wheel_fr_kmh    = s_current_state.wheel_fr_kmh;
        ui_data.wheel_rl_kmh    = s_current_state.wheel_rl_kmh;
        ui_data.wheel_rr_kmh    = s_current_state.wheel_rr_kmh;
        ui_data.slip_ratio_pct  = s_current_state.slip_ratio_pct;
        ui_data.steering_deg    = s_current_state.steering_deg;
        ui_data.yaw_rate_dps    = s_current_state.yaw_rate_dps;
        ui_data.lat_g           = s_current_state.lat_g;
        ui_data.lon_g           = s_current_state.lon_g;
        ui_data.maf_gps         = s_current_state.maf_gps;
        ui_data.maf_voltage     = s_current_state.maf_voltage;
        ui_data.ign_adv_deg     = s_current_state.ign_adv_deg;
        ui_data.wot_state       = s_current_state.wot_state;
        ui_data.wot_elapsed_s   = s_current_state.wot_elapsed_s;
        ui_data.wot_post_remain_s = s_current_state.wot_post_remain_s;
        ui_data.wot_peak_rpm    = s_current_state.wot_peak_rpm;
        ui_data.wot_peak_maf    = s_current_state.wot_peak_maf;
        ui_data.wot_hz          = s_current_state.wot_hz;
        ui_data.wot_log_count   = s_current_state.wot_log_count;
        ui_data.wot_sd_mounted  = s_current_state.wot_sd_mounted;
        ui_data.wot_wifi_active = s_current_state.wot_wifi_active;
        ui_data.wot_auto_en     = s_current_state.wot_auto_en;
        memcpy(ui_data.wot_filename, s_current_state.wot_filename, sizeof(ui_data.wot_filename));
        memcpy(ui_data.wot_status_msg, s_current_state.wot_status_msg, sizeof(ui_data.wot_status_msg));

        xSemaphoreGive(s_hub_mutex);

        /* Push to 4.3" Display */
        gt86_display_update_telemetry(&ui_data);
    }
}

void gt86_hub_switch_trip(uint8_t trip_idx)
{
    uint8_t idx = (trip_idx == 1) ? 1 : 0;
    gt86_trip_switch(idx);

    if (!s_hub_mutex) return;

    if (xSemaphoreTake(s_hub_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_current_state.active_trip = idx;
        xSemaphoreGive(s_hub_mutex);
    }
}

void gt86_hub_reset_trip(void)
{
    gt86_hub_reset_trip_and_avg();
}

void gt86_hub_reset_avg(void)
{
    gt86_hub_reset_trip_and_avg();
}

void gt86_hub_reset_trip_and_avg(void)
{
    gt86_trip_reset_active();

    if (!s_hub_mutex) return;

    if (xSemaphoreTake(s_hub_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (s_current_state.active_trip == 0) {
            s_current_state.trip_a_dist = 0.0f;
        } else {
            s_current_state.trip_b_dist = 0.0f;
        }
        s_current_state.trip_dist = 0.0f;
        s_current_state.avg_fuel  = 0.0f;
        xSemaphoreGive(s_hub_mutex);
    }
}

void gt86_hub_reset_peaks(void)
{
    gt86_engine_reset_peaks();

    if (!s_hub_mutex) return;

    if (xSemaphoreTake(s_hub_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_current_state.water_temp_peak = s_current_state.water_temp;
        s_current_state.oil_temp_peak   = s_current_state.oil_temp;
        s_current_state.oil_press_min   = 9.99f;
        xSemaphoreGive(s_hub_mutex);
    }
}
