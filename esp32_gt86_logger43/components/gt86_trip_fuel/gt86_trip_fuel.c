/**
 * @file gt86_trip_fuel.c
 * @brief Toyota 86 (ZN6 / ZC6 / ZN8) Trip Computer & Fuel Economy Domain Component Implementation
 * 
 * Hardware Target: ESP32-S3 / ESP32-P4 (ESP-IDF 5.x)
 */

#include "gt86_trip_fuel.h"
#include "gt86_can.h"
#include <string.h>
#include <math.h>
#include <inttypes.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"

static const char *TAG = "gt86_trip_fuel";

#define MUTEX_TIMEOUT_MS                 50
#define NVS_NAMESPACE                    "gt86_trip"
#define NVS_KEY_TRIP_RECORD              "trip_blob"

#define GT86_TRIP_NVS_MAGIC              0x86545250  /* "86TRP" */
#define GT86_TRIP_NVS_VERSION            1

#define DEFAULT_TANK_CAPACITY_L          47.5f       /* GT86/BRZ usable sender span (0..95 raw = 0..47.5L) */
#define FUEL_RAW_FULL_PCT                95.0f       /* GT86 ZN6 full-tank raw saturation (95..98% -> 100%) */
#define FUEL_FILTER_TAU_S                120.0f      /* Heavy 120s EMA anti-slosh damping */
#define FUEL_MAX_SLEW_PCT_PER_S          0.025f      /* Max +/-1.5% per minute while moving */
#define DEFAULT_DISPLACEMENT_L           2.0f        /* Subaru FA20 1998cc */
#define DEFAULT_CAUTION_FUEL_PCT         20.0f       /* Caution <= 20% */
#define DEFAULT_DANGER_FUEL_PCT          10.0f       /* Danger <= 10% */
#define DEFAULT_NVS_AUTOSAVE_INTERVAL_S  60          /* 60 seconds interval */
#define DEFAULT_NVS_AUTOSAVE_DELTA_KM    0.1f        /* 100 meters delta */

#define INSTANT_FUEL_EMA_ALPHA           0.20f       /* Display low-pass filter */
#define MAX_FUEL_ECONOMY_KML             99.9f       /* Max clamped display value */

/* ============================================================================
 * NVS Storage Layout with Integrity Checksum
 * ============================================================================ */
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint8_t  active_trip;
    uint8_t  last_fuel_pct_enc; /* 0 = unset, 1..101 = 0..100% */
    float    trip_a_dist_km;
    float    trip_a_fuel_l;
    uint32_t trip_a_time_s;
    float    trip_b_dist_km;
    float    trip_b_fuel_l;
    uint32_t trip_b_time_s;
    uint32_t checksum;
} gt86_trip_nvs_record_t;

/* ============================================================================
 * Internal State Context
 * ============================================================================ */
static struct {
    bool                        initialized;
    SemaphoreHandle_t           mutex;
    gt86_trip_fuel_config_t     config;
    gt86_trip_fuel_telemetry_t  telemetry;

    /* Integration & Timing */
    int64_t                     last_integration_us;
    int64_t                     last_nvs_save_us;
    float                       last_nvs_saved_dist_km;
    bool                        pending_nvs_save;

    /* Instant Fuel Smoothing Filter */
    float                       filtered_inst_fuel_kml;
    bool                        filter_initialized;

    /* Distance-to-Empty (DTE / RANGE) State (independent of Trip A/B resets) */
    float                       dte_avg_kml;
    float                       dte_fuel_l;
    bool                        dte_fuel_init;
    int64_t                     last_dte_update_us;
    bool                        dte_range_valid;

    /* Refuel Auto-Reset State (resets Trip A on +30% or <=90%->99..100%) */
    gt86_trip_auto_reset_mode_t auto_reset_mode;
    bool                        refuel_ref_valid;
    float                       refuel_ref_pct;
    float                       refuel_cand_pct;
    int64_t                     refuel_cand_since_us;
    bool                        stopped_saved_flag;

    /* OBD-II MAF & AFR live inputs for accurate fuel flow calculation */
    float                       obd_maf_gps;
    int64_t                     last_maf_us;
    float                       obd_afr;           /* Commanded AFR (PID 0x44) */
    int64_t                     last_afr_us;
    float                       obd_real_afr;      /* Measured Wideband O2 AFR (PID 0x24/0x34, up to 30.0 for DFCO) */
    int64_t                     last_real_afr_us;
    float                       drive_time_frac_s;

    /* 60-second Fuel Tank Slosh Damping Filter */
    float                       fuel_pct_filtered;
    bool                        fuel_pct_filter_init;
    int64_t                     last_fuel_update_us;
    bool                        meter_fuel_active;
} s_ctx = {0};

static volatile bool            s_demo_freeze = false;
static volatile bool            s_trip_nvs_dirty = false;

/* ============================================================================
 * Private Helper Functions
 * ============================================================================ */

static inline float clampf(float val, float min_val, float max_val)
{
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

static void update_dte_fuel_locked(float rem_l)
{
    if (!s_ctx.dte_fuel_init || fabsf(rem_l - s_ctx.dte_fuel_l) > 5.0f) {
        s_ctx.dte_fuel_l = rem_l;
        s_ctx.dte_fuel_init = true;
    } else {
        s_ctx.dte_fuel_l = 0.05f * rem_l + 0.95f * s_ctx.dte_fuel_l;
    }
}

static void update_dte_range_locked(int64_t now_us, bool force)
{
    if (!force && s_ctx.dte_range_valid &&
        (now_us - s_ctx.last_dte_update_us) < 60000000LL) {
        return;
    }
    float target_km = (s_ctx.telemetry.fuel_level_pct <= 0.5f)
        ? 0.0f
        : clampf(s_ctx.dte_fuel_l * s_ctx.dte_avg_kml, 0.0f, 999.0f);
    if (force || !s_ctx.dte_range_valid || s_ctx.telemetry.range_km <= 0.5f ||
        target_km <= 0.5f || fabsf(target_km - s_ctx.telemetry.range_km) > 40.0f) {
        s_ctx.telemetry.range_km = target_km;
    } else {
        /* Blend 30% toward sensor target every 60s while preserving smooth distance deduction */
        s_ctx.telemetry.range_km = clampf(0.30f * target_km + 0.70f * s_ctx.telemetry.range_km, 0.0f, 999.0f);
    }
    s_ctx.last_dte_update_us = now_us;
    s_ctx.dte_range_valid = true;
}

static float apply_fuel_filter_and_cal_locked(float raw_fuel_pct, int64_t now_us, bool *out_snapped)
{
    /* Option A calibration: map GT86 usable sender span (0..95%) to display 0..100% */
    float cal_pct = clampf((raw_fuel_pct / FUEL_RAW_FULL_PCT) * 100.0f, 0.0f, 100.0f);
    float fuel_dt_s = (s_ctx.last_fuel_update_us > 0)
        ? clampf((float)(now_us - s_ctx.last_fuel_update_us) / 1000000.0f, 0.05f, 10.0f)
        : 1.0f;
    s_ctx.last_fuel_update_us = now_us;

    bool snapped = false;
    if (!s_ctx.fuel_pct_filter_init ||
        (s_ctx.telemetry.speed_kmh < 1.5f && (cal_pct - s_ctx.fuel_pct_filtered) >= 10.0f)) {
        s_ctx.fuel_pct_filtered    = cal_pct;
        s_ctx.fuel_pct_filter_init = true;
        snapped = true;
    } else {
        /* 120s EMA + strict slew-rate limiter (+/-1.5%/min) to eliminate saddle-tank slosh */
        float alpha = clampf(fuel_dt_s / (FUEL_FILTER_TAU_S + fuel_dt_s), 0.001f, 0.08f);
        float delta = alpha * (cal_pct - s_ctx.fuel_pct_filtered);
        float max_step = FUEL_MAX_SLEW_PCT_PER_S * fuel_dt_s;
        delta = clampf(delta, -max_step, max_step);
        s_ctx.fuel_pct_filtered = clampf(s_ctx.fuel_pct_filtered + delta, 0.0f, 100.0f);
    }
    if (out_snapped) {
        *out_snapped = snapped;
    }
    return cal_pct;
}

static inline uint16_t read_uint16_le(const uint8_t *buf)
{
    return (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
}

static inline bool take_mutex(void)
{
    if (!s_ctx.mutex) return false;
    return xSemaphoreTake(s_ctx.mutex, pdMS_TO_TICKS(MUTEX_TIMEOUT_MS)) == pdTRUE;
}

static inline void give_mutex(void)
{
    if (s_ctx.mutex) {
        xSemaphoreGive(s_ctx.mutex);
    }
}

/**
 * @brief Fast 32-bit checksum for NVS payload validation
 */
static uint32_t calculate_checksum(const uint8_t *data, size_t length)
{
    uint32_t sum1 = 0xffff, sum2 = 0xffff;
    while (length) {
        size_t tlen = length > 359 ? 359 : length;
        length -= tlen;
        do {
            sum1 += *data++;
            sum2 += sum1;
        } while (--tlen);
        sum1 = (sum1 & 0xffff) + (sum1 >> 16);
        sum2 = (sum2 & 0xffff) + (sum2 >> 16);
    }
    sum1 = (sum1 & 0xffff) + (sum1 >> 16);
    sum2 = (sum2 & 0xffff) + (sum2 >> 16);
    return (sum2 << 16) | sum1;
}

/**
 * @brief Evaluate 3-stage fuel level warning (Normal > 20%, Caution <= 20%, Danger <= 10%)
 */
static gt86_warn_level_t evaluate_fuel_warning(float fuel_pct, const gt86_trip_fuel_config_t *cfg)
{
    if (fuel_pct <= cfg->fuel_danger_pct) {
        return GT86_WARN_DANGER;
    } else if (fuel_pct <= cfg->fuel_caution_pct) {
        return GT86_WARN_CAUTION;
    } else {
        return GT86_WARN_NORMAL;
    }
}

/**
 * @brief Physics-based fuel flow estimation for Toyota Boxer FA20/FA24 engine
 * 
 * Computes instantaneous fuel consumption rate (Liters / Hour) based on:
 *  - Displacement: 2.0L (FA20) / 2.4L (FA24)
 *  - Engine RPM & Throttle load (0..100%)
 *  - Manifold Pressure Ratio PR(T)
 *  - Volumetric efficiency curve eta_v(RPM)
 *  - Deceleration Fuel Cut-Off (DFCO)
 *  - Power enrichment AFR at high throttle
 */
static float calculate_engine_fuel_rate_lph(
    uint16_t rpm,
    float throttle_pct,
    float speed_kmh,
    float displacement_l,
    bool *out_dfco_active
) {
    if (rpm < 350) {
        /* Engine stalled / stopped */
        if (out_dfco_active) *out_dfco_active = false;
        return 0.0f;
    }

    float throttle_norm = clampf(throttle_pct / 100.0f, 0.0f, 1.0f);

    /* 1. Deceleration Fuel Cut-Off (DFCO) Check */
    if (throttle_norm < 0.015f && rpm > 1250 && speed_kmh > 12.0f) {
        if (out_dfco_active) *out_dfco_active = true;
        return 0.0f;
    }
    if (out_dfco_active) *out_dfco_active = false;

    /* 2. Manifold Pressure Ratio PR = MAP / P_atm (calibrated for FA20/FA24 warm idle ~0.78 L/h) */
    float pressure_ratio = 0.20f + 0.80f * powf(throttle_norm, 1.15f);

    /* 3. Volumetric Efficiency Model (Dual-AVCS FA20) */
    float rpm_norm = clampf((float)rpm / 6000.0f, 0.0f, 1.0f);
    float eta_v = 0.82f + 0.10f * sinf(rpm_norm * 1.570796f);

    /* Theoretical swept volume per hour (L/h) for 4-stroke engine */
    float v_air_theor_lph = ((float)rpm * 60.0f / 2.0f) * displacement_l;

    /* Air mass rate (g/h) with air density = 1.204 g/L */
    float m_air_gh = v_air_theor_lph * pressure_ratio * eta_v * 1.204f;

    /* 4. Air-Fuel Ratio (AFR) */
    float afr = 14.7f;
    if (throttle_norm > 0.70f) {
        /* Power enrichment curve towards 12.2 AFR at full throttle */
        float wot_factor = (throttle_norm - 0.70f) / 0.30f;
        afr = 14.7f - 2.5f * wot_factor;
    }

    /* 5. Fuel mass and volume rate (gasoline density ~ 745.0 g/L) */
    float m_fuel_gh = m_air_gh / afr;
    float v_fuel_lph = m_fuel_gh / 745.0f;

    /* Idle minimum fuel floor calibration (approx 0.70 ~ 0.85 L/h at 750 RPM) */
    float idle_floor = 0.75f * ((float)rpm / 750.0f);
    if (throttle_norm < 0.02f && v_fuel_lph < idle_floor) {
        v_fuel_lph = idle_floor;
    }

    return v_fuel_lph;
}

/**
 * @brief Internal time integration of distance & fuel (mutex must be held)
 */
static void perform_integration_locked(int64_t now_us, bool *out_need_nvs_save)
{
    if (out_need_nvs_save != NULL) {
        *out_need_nvs_save = false;
    }

    if (s_ctx.last_integration_us == 0) {
        s_ctx.last_integration_us = now_us;
        return;
    }

    int64_t dt_us = now_us - s_ctx.last_integration_us;
    s_ctx.last_integration_us = now_us;

    /* Reject glitches or long pauses (> 2.0s) */
    if (dt_us <= 0 || dt_us > 2000000) {
        return;
    }

    float dt_s = (float)dt_us / 1000000.0f;
    float dt_h = dt_s / 3600.0f;

    /* 1. Calculate Fuel Rate & DFCO (fast-path OBD-II MAF PID 0x10 avoids powf/sinf)
     *    Cruise-control safe DFCO: when OBD MAF is active, do NOT assume DFCO from
     *    accelerator pedal == 0% alone (cruise holds pedal at 0% while ECU opens throttle).
     *    Confirm real DFCO via wideband O2 lean spike (AFR >= 19.5) or ultra-low MAF. */
    bool dfco = false;
    float fuel_rate_lph = 0.0f;
    if (s_ctx.telemetry.rpm >= 350) {
        bool maf_fresh = (s_ctx.last_maf_us > 0 && (now_us - s_ctx.last_maf_us) <= 2000000LL);
        bool real_afr_fresh = (s_ctx.last_real_afr_us > 0 && (now_us - s_ctx.last_real_afr_us) <= 2000000LL);
        bool pedal_off_coasting = (s_ctx.telemetry.throttle_pct < 1.5f &&
                                   s_ctx.telemetry.rpm > 1250 &&
                                   s_ctx.telemetry.speed_kmh > 12.0f);

        if (maf_fresh) {
            bool real_dfco_confirmed = real_afr_fresh
                ? (s_ctx.obd_real_afr >= 19.5f)
                : (s_ctx.obd_maf_gps < 3.5f);

            if (pedal_off_coasting && real_dfco_confirmed) {
                dfco = true;
                fuel_rate_lph = 0.0f;
            } else {
                float afr = 14.7f;
                if (real_afr_fresh && s_ctx.obd_real_afr >= 9.0f && s_ctx.obd_real_afr <= 22.0f) {
                    afr = s_ctx.obd_real_afr;
                } else if (s_ctx.last_afr_us > 0 && (now_us - s_ctx.last_afr_us) <= 2000000LL &&
                           s_ctx.obd_afr >= 9.0f && s_ctx.obd_afr <= 22.0f) {
                    afr = s_ctx.obd_afr;
                }
                fuel_rate_lph = (s_ctx.obd_maf_gps * 3600.0f) / (afr * 745.0f);
            }
        } else {
            float disp_l = (gt86_can_get_vehicle_profile() == GT86_VEHICLE_GR86_ZN8)
                ? 2.4f
                : s_ctx.config.engine_displacement_l;
            fuel_rate_lph = calculate_engine_fuel_rate_lph(
                s_ctx.telemetry.rpm,
                s_ctx.telemetry.throttle_pct,
                s_ctx.telemetry.speed_kmh,
                disp_l,
                &dfco
            );
        }
    }

    s_ctx.telemetry.fuel_cut_active = dfco;
    s_ctx.telemetry.inst_fuel_lph   = fuel_rate_lph;
    s_ctx.telemetry.is_stationary   = (s_ctx.telemetry.speed_kmh < 1.0f);

    /* 2. Calculate Instant Fuel Economy (km/L) */
    float raw_inst_kml = 0.0f;
    if (s_ctx.telemetry.is_stationary) {
        /* Stationary: 0.0 km/L (as required for Defi display / L/h mode) */
        raw_inst_kml = 0.0f;
    } else if (dfco) {
        /* DFCO / Engine braking: maximum economy */
        raw_inst_kml = MAX_FUEL_ECONOMY_KML;
    } else if (fuel_rate_lph > 0.02f) {
        raw_inst_kml = s_ctx.telemetry.speed_kmh / fuel_rate_lph;
        raw_inst_kml = clampf(raw_inst_kml, 0.0f, MAX_FUEL_ECONOMY_KML);
    } else {
        raw_inst_kml = MAX_FUEL_ECONOMY_KML;
    }

    /* Rate-independent Exponential Moving Average (EMA) smoothing (tau = 0.5s) */
    float ema_alpha = clampf(dt_s / (0.5f + dt_s), 0.005f, 0.5f);
    if (!s_ctx.filter_initialized) {
        s_ctx.filtered_inst_fuel_kml = raw_inst_kml;
        s_ctx.filter_initialized = true;
    } else {
        s_ctx.filtered_inst_fuel_kml = (ema_alpha * raw_inst_kml) +
                                       ((1.0f - ema_alpha) * s_ctx.filtered_inst_fuel_kml);
    }
    s_ctx.telemetry.inst_fuel_kml = clampf(s_ctx.filtered_inst_fuel_kml, 0.0f, MAX_FUEL_ECONOMY_KML);

    /* 3. Numerical Integration of Distance and Consumed Fuel (frozen during Demo / USB simulation) */
    bool demo_frozen = __atomic_load_n(&s_demo_freeze, __ATOMIC_ACQUIRE);
    float delta_dist_km = 0.0f;
    if (!demo_frozen) {
        delta_dist_km = s_ctx.telemetry.speed_kmh * dt_h;
        float delta_fuel_l  = fuel_rate_lph * dt_h;
        uint32_t inc_drive_s = 0;
        if (s_ctx.telemetry.speed_kmh > 1.0f) {
            s_ctx.drive_time_frac_s += dt_s;
            if (s_ctx.drive_time_frac_s >= 1.0f) {
                inc_drive_s = (uint32_t)s_ctx.drive_time_frac_s;
                s_ctx.drive_time_frac_s -= (float)inc_drive_s;
            }
        }

        for (int i = 0; i < GT86_TRIP_MAX; i++) {
            gt86_trip_data_t *tr = &s_ctx.telemetry.trip[i];
            tr->distance_km += delta_dist_km;
            tr->fuel_consumed_l += delta_fuel_l;
            tr->drive_time_s += inc_drive_s;

            /* Calculate Average Economy (km / L) */
            if (tr->fuel_consumed_l > 0.005f && tr->distance_km > 0.01f) {
                tr->avg_economy_kml = clampf(tr->distance_km / tr->fuel_consumed_l, 0.0f, MAX_FUEL_ECONOMY_KML);
            } else {
                tr->avg_economy_kml = 0.0f;
            }
        }
    }

    /* Update Active Trip Shortcuts */
    gt86_trip_idx_t act = s_ctx.telemetry.active_trip;
    s_ctx.telemetry.active_trip_dist_km = s_ctx.telemetry.trip[act].distance_km;
    s_ctx.telemetry.active_trip_avg_kml  = s_ctx.telemetry.trip[act].avg_economy_kml;

    /* 3b. Trip-independent Distance-to-Empty (DTE / RANGE) Calculation */
    if (!demo_frozen && delta_dist_km > 0.0f && s_ctx.dte_range_valid && s_ctx.telemetry.range_km > 0.0f) {
        /* Deduct actual driven distance smoothly; 60s blend below keeps long-term accuracy */
        s_ctx.telemetry.range_km = clampf(s_ctx.telemetry.range_km - delta_dist_km, 0.0f, 999.0f);
    }
    if (!demo_frozen && s_ctx.telemetry.speed_kmh > 3.0f && fuel_rate_lph > 0.05f) {
        float dte_alpha = clampf(dt_s / 300.0f, 0.0002f, 0.02f);
        float target_kml = clampf(raw_inst_kml, 3.0f, 22.0f);
        s_ctx.dte_avg_kml = clampf((dte_alpha * target_kml) +
                                   ((1.0f - dte_alpha) * s_ctx.dte_avg_kml),
                                   3.0f, 22.0f);
    }
    update_dte_range_locked(now_us, false);

    /* 4. Periodic NVS Autosave Check (skipped while demo_freeze is active) */
    if (!demo_frozen && s_ctx.config.enable_nvs_autosave) {
        int64_t nvs_dt_us = now_us - s_ctx.last_nvs_save_us;
        float dist_diff = fabsf(s_ctx.telemetry.trip[act].distance_km - s_ctx.last_nvs_saved_dist_km);
        if (nvs_dt_us >= ((int64_t)s_ctx.config.nvs_autosave_interval_s * 1000000LL) &&
            dist_diff >= s_ctx.config.nvs_autosave_dist_delta_km) {
            /* Defer wear-leveled save until after mutex release */
            if (out_need_nvs_save != NULL) {
                *out_need_nvs_save = true;
            }
        }
    }
}

/* ============================================================================
 * Public API Implementation
 * ============================================================================ */

esp_err_t gt86_trip_fuel_init(const gt86_trip_fuel_config_t *config)
{
    if (s_ctx.initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    memset(&s_ctx, 0, sizeof(s_ctx));

    /* Create Thread-Safe Mutex */
    s_ctx.mutex = xSemaphoreCreateMutex();
    if (!s_ctx.mutex) {
        ESP_LOGE(TAG, "Failed to create FreeRTOS mutex");
        return ESP_ERR_NO_MEM;
    }

    /* Apply Configuration or Defaults */
    if (config) {
        s_ctx.config = *config;
    } else {
        s_ctx.config.fuel_tank_capacity_l       = DEFAULT_TANK_CAPACITY_L;
        s_ctx.config.engine_displacement_l      = DEFAULT_DISPLACEMENT_L;
        s_ctx.config.fuel_caution_pct           = DEFAULT_CAUTION_FUEL_PCT;
        s_ctx.config.fuel_danger_pct            = DEFAULT_DANGER_FUEL_PCT;
        s_ctx.config.enable_nvs_autosave        = true;
        s_ctx.config.nvs_autosave_interval_s    = DEFAULT_NVS_AUTOSAVE_INTERVAL_S;
        s_ctx.config.nvs_autosave_dist_delta_km = DEFAULT_NVS_AUTOSAVE_DELTA_KM;
    }

    /* Initialize Initial Telemetry Values (zero until real CAN/OBD arrives) */
    s_ctx.telemetry.battery_volt        = 0.0f;
    s_ctx.telemetry.fuel_level_pct      = 0.0f;
    s_ctx.auto_reset_mode               = GT86_TRIP_AUTO_RESET_ON_REFUEL;
    s_ctx.telemetry.fuel_remaining_l    = (s_ctx.telemetry.fuel_level_pct / 100.0f) * s_ctx.config.fuel_tank_capacity_l;
    s_ctx.telemetry.warn_fuel           = evaluate_fuel_warning(s_ctx.telemetry.fuel_level_pct, &s_ctx.config);
    s_ctx.telemetry.active_trip         = GT86_TRIP_A;
    s_ctx.dte_avg_kml                   = 10.0f;
    s_ctx.dte_fuel_l                    = 0.0f;
    s_ctx.dte_fuel_init                 = false;
    s_ctx.dte_range_valid               = false;
    s_ctx.last_dte_update_us            = 0;
    s_ctx.telemetry.range_km            = 0.0f;

    /* Initialize NVS Flash Subsystem if needed */
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    /* Restore Persistent Trip Data from NVS */
    gt86_trip_fuel_load_nvs();

    s_ctx.last_integration_us = esp_timer_get_time();
    s_ctx.last_nvs_save_us    = s_ctx.last_integration_us;
    s_ctx.last_nvs_saved_dist_km = s_ctx.telemetry.trip[s_ctx.telemetry.active_trip].distance_km;

    s_ctx.initialized = true;
    ESP_LOGI(TAG, "gt86_trip_fuel initialized successfully (TRIP A: %.1f km, TRIP B: %.1f km)",
             s_ctx.telemetry.trip[GT86_TRIP_A].distance_km,
             s_ctx.telemetry.trip[GT86_TRIP_B].distance_km);

    return ESP_OK;
}

esp_err_t gt86_trip_fuel_deinit(void)
{
    if (!s_ctx.initialized) {
        return ESP_OK;
    }

    /* Flush uncommitted state to NVS before deinit */
    gt86_trip_fuel_save_nvs();

    if (take_mutex()) {
        s_ctx.initialized = false;
        give_mutex();
    }

    if (s_ctx.mutex) {
        vSemaphoreDelete(s_ctx.mutex);
        s_ctx.mutex = NULL;
    }

    ESP_LOGI(TAG, "gt86_trip_fuel deinitialized");
    return ESP_OK;
}

bool gt86_trip_fuel_parse_can(uint32_t can_id, const uint8_t *data, uint8_t dlc)
{
    if (!s_ctx.initialized || !data || dlc < 3) {
        return false;
    }

    if (!take_mutex()) {
        return false;
    }

    int64_t now_us = esp_timer_get_time();
    bool handled = false;
    bool need_nvs_save = false;

    switch (can_id) {
        /* ====================================================================
         * 0x0D1 (209 dec): Vehicle Speed & Brake Pressure
         * Formula: readUInt16LE(data, 0) * 0.05625f (km/h, 9/160 km/h/LSB)
         * ==================================================================== */
        case GT86_CAN_ID_SPEED_BRAKE: {
            if (gt86_can_get_vehicle_profile() != GT86_VEHICLE_GT86_ZN6) {
                break;
            }
            uint16_t raw_spd = read_uint16_le(data);
            float speed = gt86_can_scale_speed_kmh(raw_spd);
            if (speed < 0.5f) {
                speed = 0.0f;
            } else if (speed > 350.0f) {
                /* Corrupt speed spike rejection */
                break;
            }

            s_ctx.telemetry.speed_kmh = speed;

            /* Integration runs at 50 Hz in gt86_trip_fuel_periodic_update() */
            handled = true;
            break;
        }

        /* ====================================================================
         * 0x140 (320 dec): Throttle Pedal (%) & Engine RPM
         * Accel: data[0] / 2.55f (%)
         * RPM: readUInt16LE(data, 2) & 0x3FFF
         * Battery Voltage (optional byte 6 on select GT86 ECUs)
         * ==================================================================== */
        case GT86_CAN_ID_ENGINE_RPM: {
            if (gt86_can_get_vehicle_profile() != GT86_VEHICLE_GT86_ZN6) {
                break;
            }
            s_ctx.telemetry.throttle_pct = clampf((float)data[0] / 2.55f, 0.0f, 100.0f);
            s_ctx.telemetry.rpm = read_uint16_le(&data[2]) & 0x3FFF;

            /* Integration runs at 50 Hz in gt86_trip_fuel_periodic_update() */
            handled = true;
            break;
        }

        /* ====================================================================
         * 0x361 (865 dec): On real ZN6, 0x361 is gear/transmission status (NOT fuel).
         * Ignored here so real 0x361 never overwrites OBD-II PID 0x2F fuel level.
         * ==================================================================== */
        case GT86_CAN_ID_COMB_METER: {
            break;
        }

        /* ====================================================================
         * GR86 (ZN8/ZD8) 0x139 (313 dec): Vehicle Speed (13-bit LE bytes 2..3)
         * Formula: (readUInt16LE(data, 2) & 0x1FFF) * 0.05625f (km/h)
         * ==================================================================== */
        case GR86_CAN_ID_SPEED_BRAKE: {
            if (gt86_can_get_vehicle_profile() != GT86_VEHICLE_GR86_ZN8 || dlc < 4) {
                break;
            }
            float speed = gr86_can_scale_speed_kmh(read_uint16_le(&data[2]));
            if (speed < 0.5f) {
                speed = 0.0f;
            } else if (speed > 350.0f) {
                /* Corrupt speed spike rejection */
                break;
            }

            s_ctx.telemetry.speed_kmh = speed;

            /* Integration runs at 50 Hz in gt86_trip_fuel_periodic_update() */
            handled = true;
            break;
        }

        /* ====================================================================
         * GR86 (ZN8/ZD8) 0x040 (64 dec): Engine RPM & Accel Pedal (%)
         * RPM:   readUInt16LE(data, 2) & 0x3FFF
         * Accel: data[4] / 2.55f (%)
         * ==================================================================== */
        case GR86_CAN_ID_ENGINE_RPM: {
            if (gt86_can_get_vehicle_profile() != GT86_VEHICLE_GR86_ZN8 || dlc < 4) {
                break;
            }
            s_ctx.telemetry.rpm = read_uint16_le(&data[2]) & 0x3FFFU;
            if (dlc >= 5) {
                s_ctx.telemetry.throttle_pct = clampf((float)data[4] / 2.55f, 0.0f, 100.0f);
            }

            /* Integration runs at 50 Hz in gt86_trip_fuel_periodic_update() */
            handled = true;
            break;
        }

        /* ====================================================================
         * 0x7C8: Combination Meter (Cluster) Mode 21 PID 0x29 Fuel Level
         * Formula: raw 0..95 -> display 0..100%, usable capacity 47.5 L
         * ==================================================================== */
        case GT86_CAN_ID_METER_RESP: {
            if (dlc >= 4 && (data[0] & 0xF0) == 0x00 &&
                data[1] == (GT86_METER_MODE_21 + 0x40) &&
                data[2] == GT86_METER_PID_FUEL_LEVEL) {
                s_ctx.meter_fuel_active = true;
                float raw_fuel_pct = clampf((float)data[3], 0.0f, 100.0f);
                bool snapped = false;
                float fuel_pct = apply_fuel_filter_and_cal_locked(raw_fuel_pct, now_us, &snapped);

                s_ctx.telemetry.fuel_level_pct   = s_ctx.fuel_pct_filtered;
                s_ctx.telemetry.fuel_remaining_l = (s_ctx.fuel_pct_filtered * s_ctx.config.fuel_tank_capacity_l) / 100.0f;
                s_ctx.telemetry.warn_fuel        = evaluate_fuel_warning(s_ctx.fuel_pct_filtered, &s_ctx.config);
                if (snapped) {
                    s_ctx.dte_fuel_l    = s_ctx.telemetry.fuel_remaining_l;
                    s_ctx.dte_fuel_init = true;
                } else {
                    update_dte_fuel_locked(s_ctx.telemetry.fuel_remaining_l);
                }
                update_dte_range_locked(now_us, snapped);
                if (!__atomic_load_n(&s_demo_freeze, __ATOMIC_ACQUIRE)) {
                    if (!s_ctx.refuel_ref_valid) {
                        s_ctx.refuel_ref_pct   = fuel_pct;
                        s_ctx.refuel_ref_valid = true;
                    } else if (s_ctx.telemetry.speed_kmh < 1.5f) {
                        bool cond_delta = (fuel_pct - s_ctx.refuel_ref_pct) >= 30.0f;
                        bool cond_full  = (s_ctx.refuel_ref_pct <= 90.0f) && (fuel_pct >= 99.0f);
                        if (s_ctx.auto_reset_mode == GT86_TRIP_AUTO_RESET_ON_REFUEL &&
                            (cond_delta || cond_full)) {
                            if (s_ctx.refuel_cand_since_us == 0 ||
                                fabsf(fuel_pct - s_ctx.refuel_cand_pct) > 3.0f) {
                                s_ctx.refuel_cand_since_us = now_us;
                                s_ctx.refuel_cand_pct      = fuel_pct;
                            } else if ((now_us - s_ctx.refuel_cand_since_us) >= 2000000LL) {
                                gt86_trip_data_t *tr_a = &s_ctx.telemetry.trip[GT86_TRIP_A];
                                tr_a->distance_km     = 0.0f;
                                tr_a->fuel_consumed_l = 0.0f;
                                tr_a->avg_economy_kml = 0.0f;
                                tr_a->drive_time_s    = 0;
                                if (s_ctx.telemetry.active_trip == GT86_TRIP_A) {
                                    s_ctx.telemetry.active_trip_dist_km = 0.0f;
                                    s_ctx.telemetry.active_trip_avg_kml  = 0.0f;
                                }
                                ESP_LOGI(TAG, "Refuel detected via 0x7C8 (%.0f%% -> %.0f%%): Trip A reset",
                                         s_ctx.refuel_ref_pct, fuel_pct);
                                s_ctx.refuel_ref_pct       = fuel_pct;
                                s_ctx.refuel_cand_since_us = 0;
                                update_dte_range_locked(now_us, true);
                                need_nvs_save = true;
                            }
                        } else {
                            s_ctx.refuel_cand_since_us = 0;
                            if (fuel_pct < s_ctx.refuel_ref_pct) {
                                s_ctx.refuel_ref_pct = fuel_pct;
                            }
                        }
                    } else {
                        s_ctx.refuel_cand_since_us = 0;
                        s_ctx.refuel_ref_pct       = fuel_pct;
                    }
                }
                handled = true;
            }
            break;
        }

        /* ====================================================================
         * 0x7E8: OBD-II Mode 01 Response (PID 0x2F fallback, PID 0x42 Voltage)
         * Real Toyota 86 (ZN6) / GR86 (ZN8) fuel level & ECU voltage feed
         * ==================================================================== */
        case GT86_CAN_ID_OBD_RESP: {
            if (dlc >= 4 && (data[0] & 0xF0) == 0x00 &&
                data[1] == (GT86_OBD_MODE_CURRENT + 0x40)) {
                uint8_t pid = data[2];
                if (pid == GT86_OBD_PID_FUEL_LEVEL && !s_ctx.meter_fuel_active) {
                    float raw_fuel_pct = clampf(((float)data[3] * 100.0f) / 255.0f, 0.0f, 100.0f);
                    bool snapped = false;
                    float fuel_pct = apply_fuel_filter_and_cal_locked(raw_fuel_pct, now_us, &snapped);

                    s_ctx.telemetry.fuel_level_pct   = s_ctx.fuel_pct_filtered;
                    s_ctx.telemetry.fuel_remaining_l = (s_ctx.fuel_pct_filtered / 100.0f) * s_ctx.config.fuel_tank_capacity_l;
                    s_ctx.telemetry.warn_fuel        = evaluate_fuel_warning(s_ctx.fuel_pct_filtered, &s_ctx.config);
                    if (snapped) {
                        s_ctx.dte_fuel_l    = s_ctx.telemetry.fuel_remaining_l;
                        s_ctx.dte_fuel_init = true;
                    } else {
                        update_dte_fuel_locked(s_ctx.telemetry.fuel_remaining_l);
                    }
                    update_dte_range_locked(now_us, snapped);

                    if (!__atomic_load_n(&s_demo_freeze, __ATOMIC_ACQUIRE)) {
                        if (!s_ctx.refuel_ref_valid) {
                            s_ctx.refuel_ref_pct   = fuel_pct;
                            s_ctx.refuel_ref_valid = true;
                        } else if (s_ctx.telemetry.speed_kmh < 1.5f) {
                            bool cond_delta = (fuel_pct - s_ctx.refuel_ref_pct) >= 30.0f;
                            bool cond_full  = (s_ctx.refuel_ref_pct <= 90.0f) && (fuel_pct >= 99.0f);
                            if (s_ctx.auto_reset_mode == GT86_TRIP_AUTO_RESET_ON_REFUEL &&
                                (cond_delta || cond_full)) {
                                if (s_ctx.refuel_cand_since_us == 0 ||
                                    fabsf(fuel_pct - s_ctx.refuel_cand_pct) > 3.0f) {
                                    s_ctx.refuel_cand_since_us = now_us;
                                    s_ctx.refuel_cand_pct      = fuel_pct;
                                } else if ((now_us - s_ctx.refuel_cand_since_us) >= 2000000LL) {
                                    gt86_trip_data_t *tr_a = &s_ctx.telemetry.trip[GT86_TRIP_A];
                                    tr_a->distance_km     = 0.0f;
                                    tr_a->fuel_consumed_l = 0.0f;
                                    tr_a->avg_economy_kml = 0.0f;
                                    tr_a->drive_time_s    = 0;
                                    if (s_ctx.telemetry.active_trip == GT86_TRIP_A) {
                                        s_ctx.telemetry.active_trip_dist_km = 0.0f;
                                        s_ctx.telemetry.active_trip_avg_kml  = 0.0f;
                                    }
                                    ESP_LOGI(TAG, "Refuel detected via OBD-II (%.0f%% -> %.0f%%): Trip A reset",
                                             s_ctx.refuel_ref_pct, fuel_pct);
                                    s_ctx.refuel_ref_pct       = fuel_pct;
                                    s_ctx.refuel_cand_since_us = 0;
                                    update_dte_range_locked(now_us, true);
                                    need_nvs_save = true;
                                }
                            } else {
                                s_ctx.refuel_cand_since_us = 0;
                                if (fuel_pct < s_ctx.refuel_ref_pct) {
                                    s_ctx.refuel_ref_pct = fuel_pct;
                                }
                            }
                        } else {
                            s_ctx.refuel_cand_since_us = 0;
                            s_ctx.refuel_ref_pct       = fuel_pct;
                        }
                    }
                    handled = true;
                } else if (pid == GT86_OBD_PID_CTRL_VOLT && dlc >= 5) {
                    float v = (float)(((uint16_t)data[3] << 8) | data[4]) * 0.001f;
                    if (v >= 8.0f && v <= 18.0f) {
                        s_ctx.telemetry.battery_volt = v;
                    }
                    handled = true;
                } else if (pid == GT86_OBD_PID_MAF_RATE && dlc >= 5) {
                    float maf = (float)(((uint16_t)data[3] << 8) | data[4]) * 0.01f;
                    if (maf >= 0.0f && maf <= 400.0f) {
                        s_ctx.obd_maf_gps = maf;
                        s_ctx.last_maf_us = now_us;
                    }
                    handled = true;
                } else if (dlc >= 5 &&
                           (pid == GT86_OBD_PID_O2_S1_LAMBDA ||
                            pid == GT86_OBD_PID_O2_S1_WR_LAMBDA)) {
                    float lambda = (2.0f / 65536.0f) * (float)(((uint16_t)data[3] << 8) | data[4]);
                    float afr = lambda * 14.7f;
                    if (afr >= 8.0f && afr <= 30.0f) {
                        s_ctx.obd_real_afr = afr;
                        s_ctx.last_real_afr_us = now_us;
                    }
                    handled = true;
                } else if (dlc >= 5 && pid == GT86_OBD_PID_CMD_EQUIV_RATIO) {
                    float lambda = (2.0f / 65536.0f) * (float)(((uint16_t)data[3] << 8) | data[4]);
                    float afr = lambda * 14.7f;
                    if (afr >= 9.0f && afr <= 22.0f) {
                        s_ctx.obd_afr = afr;
                        s_ctx.last_afr_us = now_us;
                    }
                    handled = true;
                }
            }
            break;
        }

        default:
            break;
    }

    if (need_nvs_save) {
        /* Defer NVS flash commit to gt86_trip_fuel_periodic_update() so prio-9 CAN RX never stalls */
        s_ctx.pending_nvs_save = true;
    }

    give_mutex();

    return handled;
}

esp_err_t gt86_trip_fuel_periodic_update(void)
{
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    int64_t now_us = esp_timer_get_time();
    bool need_nvs_save = false;
    perform_integration_locked(now_us, &need_nvs_save);
    if (s_ctx.pending_nvs_save) {
        s_ctx.pending_nvs_save = false;
        if (!__atomic_load_n(&s_demo_freeze, __ATOMIC_ACQUIRE)) {
            need_nvs_save = true;
        }
    }

    give_mutex();

    if (need_nvs_save) {
        __atomic_store_n(&s_trip_nvs_dirty, true, __ATOMIC_RELEASE);
    }

    return ESP_OK;
}

esp_err_t gt86_trip_switch(uint8_t trip_idx)
{
    if (trip_idx >= GT86_TRIP_MAX) {
        ESP_LOGE(TAG, "Invalid trip index: %u (must be 0 or 1)", trip_idx);
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    s_ctx.telemetry.active_trip         = (gt86_trip_idx_t)trip_idx;
    s_ctx.telemetry.active_trip_dist_km = s_ctx.telemetry.trip[trip_idx].distance_km;
    s_ctx.telemetry.active_trip_avg_kml  = s_ctx.telemetry.trip[trip_idx].avg_economy_kml;

    give_mutex();

    /* Defer NVS persistence to Core 0 low-priority task (never block Core 1 LVGL) */
    __atomic_store_n(&s_trip_nvs_dirty, true, __ATOMIC_RELEASE);

    ESP_LOGI(TAG, "Switched to TRIP %c (Dist: %.1f km, Avg: %.1f km/L)",
             trip_idx == GT86_TRIP_A ? 'A' : 'B',
             s_ctx.telemetry.trip[trip_idx].distance_km,
             s_ctx.telemetry.trip[trip_idx].avg_economy_kml);

    return ESP_OK;
}

esp_err_t gt86_trip_reset(uint8_t trip_idx)
{
    if (trip_idx >= GT86_TRIP_MAX) {
        ESP_LOGE(TAG, "Invalid trip index: %u", trip_idx);
        return ESP_ERR_INVALID_ARG;
    }

    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_trip_data_t *tr = &s_ctx.telemetry.trip[trip_idx];
    tr->distance_km     = 0.0f;
    tr->fuel_consumed_l = 0.0f;
    tr->avg_economy_kml = 0.0f;
    tr->drive_time_s    = 0;

    if (s_ctx.telemetry.active_trip == trip_idx) {
        s_ctx.telemetry.active_trip_dist_km = 0.0f;
        s_ctx.telemetry.active_trip_avg_kml  = 0.0f;
    }

    give_mutex();

    /* Defer NVS persistence to Core 0 low-priority task (never block Core 1 LVGL) */
    __atomic_store_n(&s_trip_nvs_dirty, true, __ATOMIC_RELEASE);

    ESP_LOGI(TAG, "TRIP %c reset to 0.0 km", trip_idx == GT86_TRIP_A ? 'A' : 'B');
    return ESP_OK;
}

esp_err_t gt86_trip_reset_active(void)
{
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    return gt86_trip_reset(s_ctx.telemetry.active_trip);
}

void gt86_trip_fuel_set_demo_freeze(bool freeze)
{
    __atomic_store_n(&s_demo_freeze, freeze, __ATOMIC_RELEASE);
}

esp_err_t gt86_trip_fuel_reset_live(void)
{
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    s_ctx.telemetry.speed_kmh        = 0.0f;
    s_ctx.telemetry.rpm              = 0;
    s_ctx.telemetry.throttle_pct     = 0.0f;
    s_ctx.telemetry.battery_volt     = 0.0f;
    s_ctx.telemetry.fuel_level_pct   = 0.0f;
    s_ctx.telemetry.fuel_remaining_l = 0.0f;
    s_ctx.telemetry.inst_fuel_kml    = 0.0f;
    s_ctx.telemetry.inst_fuel_lph    = 0.0f;
    s_ctx.telemetry.range_km         = 0.0f;
    s_ctx.telemetry.fuel_cut_active  = false;
    s_ctx.telemetry.is_stationary    = true;
    s_ctx.telemetry.warn_fuel        = evaluate_fuel_warning(0.0f, &s_ctx.config);
    s_ctx.last_integration_us        = 0;
    s_ctx.drive_time_frac_s          = 0.0f;
    s_ctx.meter_fuel_active          = false;
    s_ctx.filtered_inst_fuel_kml     = 0.0f;
    s_ctx.filter_initialized         = false;
    s_ctx.dte_fuel_l                 = 0.0f;
    s_ctx.dte_fuel_init              = false;
    s_ctx.dte_range_valid            = false;
    s_ctx.last_dte_update_us         = 0;
    s_ctx.refuel_ref_valid           = false;
    s_ctx.refuel_cand_since_us       = 0;
    s_ctx.stopped_saved_flag         = false;
    s_ctx.fuel_pct_filter_init       = false;
    s_ctx.last_fuel_update_us        = 0;
    s_ctx.obd_maf_gps                = 0.0f;
    s_ctx.last_maf_us                = 0;
    s_ctx.obd_afr                    = 0.0f;
    s_ctx.last_afr_us                = 0;
    s_ctx.obd_real_afr               = 0.0f;
    s_ctx.last_real_afr_us           = 0;
    if (s_ctx.dte_avg_kml < 3.0f) {
        s_ctx.dte_avg_kml = 10.0f;
    }

    give_mutex();
    return ESP_OK;
}

esp_err_t gt86_trip_fuel_get_telemetry(gt86_trip_fuel_telemetry_t *out_telemetry)
{
    if (!out_telemetry) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    *out_telemetry = s_ctx.telemetry;

    give_mutex();
    return ESP_OK;
}

esp_err_t gt86_trip_fuel_set_battery_volt(float voltage)
{
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    s_ctx.telemetry.battery_volt = clampf(voltage, 10.0f, 16.0f);

    give_mutex();
    return ESP_OK;
}

esp_err_t gt86_trip_fuel_set_fuel_level(float fuel_pct)
{
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    float clamped_pct = clampf(fuel_pct, 0.0f, 100.0f);
    s_ctx.telemetry.fuel_level_pct   = clamped_pct;
    s_ctx.telemetry.fuel_remaining_l = (clamped_pct / 100.0f) * s_ctx.config.fuel_tank_capacity_l;
    s_ctx.telemetry.warn_fuel        = evaluate_fuel_warning(clamped_pct, &s_ctx.config);
    update_dte_fuel_locked(s_ctx.telemetry.fuel_remaining_l);
    update_dte_range_locked(esp_timer_get_time(), true);

    give_mutex();
    return ESP_OK;
}

esp_err_t gt86_trip_fuel_save_nvs(void)
{
    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    gt86_trip_nvs_record_t rec;
    memset(&rec, 0, sizeof(rec));

    rec.magic           = GT86_TRIP_NVS_MAGIC;
    rec.version         = GT86_TRIP_NVS_VERSION;
    rec.active_trip     = (uint8_t)s_ctx.telemetry.active_trip;
    if (s_ctx.refuel_ref_valid) {
        rec.last_fuel_pct_enc = (uint8_t)roundf(clampf(s_ctx.refuel_ref_pct, 0.0f, 100.0f)) + 1U;
    } else {
        rec.last_fuel_pct_enc = 0;
    }
    rec.trip_a_dist_km  = s_ctx.telemetry.trip[GT86_TRIP_A].distance_km;
    rec.trip_a_fuel_l   = s_ctx.telemetry.trip[GT86_TRIP_A].fuel_consumed_l;
    rec.trip_a_time_s   = s_ctx.telemetry.trip[GT86_TRIP_A].drive_time_s;
    rec.trip_b_dist_km  = s_ctx.telemetry.trip[GT86_TRIP_B].distance_km;
    rec.trip_b_fuel_l   = s_ctx.telemetry.trip[GT86_TRIP_B].fuel_consumed_l;
    rec.trip_b_time_s   = s_ctx.telemetry.trip[GT86_TRIP_B].drive_time_s;

    /* Checksum calculated over all payload bytes excluding checksum field itself */
    rec.checksum = calculate_checksum((const uint8_t *)&rec, sizeof(rec) - sizeof(uint32_t));

    s_ctx.last_nvs_save_us       = esp_timer_get_time();
    s_ctx.last_nvs_saved_dist_km = s_ctx.telemetry.trip[s_ctx.telemetry.active_trip].distance_km;

    give_mutex();

    /* NVS Write Operation */
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS namespace: %s (0x%x)", NVS_NAMESPACE, err);
        return err;
    }

    err = nvs_set_blob(handle, NVS_KEY_TRIP_RECORD, &rec, sizeof(rec));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
        ESP_LOGD(TAG, "Saved trip record to NVS (Trip A: %.1f km, Trip B: %.1f km)",
                 rec.trip_a_dist_km, rec.trip_b_dist_km);
    } else {
        ESP_LOGE(TAG, "Failed to write NVS blob: 0x%x", err);
    }

    nvs_close(handle);
    return err;
}

void gt86_trip_fuel_flush_pending_nvs(void)
{
    if (!s_ctx.initialized) {
        return;
    }
    if (__atomic_exchange_n(&s_trip_nvs_dirty, false, __ATOMIC_ACQ_REL)) {
        if (gt86_trip_fuel_save_nvs() == ESP_ERR_TIMEOUT) {
            __atomic_store_n(&s_trip_nvs_dirty, true, __ATOMIC_RELEASE);
        }
    }
}

esp_err_t gt86_trip_fuel_load_nvs(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No existing NVS trip record found, starting fresh");
        return err;
    }

    gt86_trip_nvs_record_t rec;
    size_t req_size = sizeof(rec);
    err = nvs_get_blob(handle, NVS_KEY_TRIP_RECORD, &rec, &req_size);
    nvs_close(handle);

    if (err != ESP_OK || req_size != sizeof(rec)) {
        ESP_LOGW(TAG, "Failed to read NVS record or size mismatch (err: 0x%x)", err);
        return err;
    }

    /* Integrity Check */
    if (rec.magic != GT86_TRIP_NVS_MAGIC || rec.version != GT86_TRIP_NVS_VERSION) {
        ESP_LOGW(TAG, "NVS magic/version mismatch (magic=0x%08" PRIx32 ", ver=%u)", rec.magic, rec.version);
        return ESP_ERR_INVALID_CRC;
    }

    uint32_t expected_cs = calculate_checksum((const uint8_t *)&rec, sizeof(rec) - sizeof(uint32_t));
    if (rec.checksum != expected_cs) {
        ESP_LOGE(TAG, "NVS checksum failure: calculated 0x%08" PRIx32 ", stored 0x%08" PRIx32,
                 expected_cs, rec.checksum);
        return ESP_ERR_INVALID_CRC;
    }

    /* Apply Loaded Records */
    if (take_mutex()) {
        s_ctx.telemetry.trip[GT86_TRIP_A].distance_km     = rec.trip_a_dist_km;
        s_ctx.telemetry.trip[GT86_TRIP_A].fuel_consumed_l = rec.trip_a_fuel_l;
        s_ctx.telemetry.trip[GT86_TRIP_A].drive_time_s    = rec.trip_a_time_s;
        if (rec.trip_a_fuel_l > 0.005f && rec.trip_a_dist_km > 0.01f) {
            s_ctx.telemetry.trip[GT86_TRIP_A].avg_economy_kml = clampf(
                rec.trip_a_dist_km / rec.trip_a_fuel_l, 0.0f, MAX_FUEL_ECONOMY_KML);
        }

        s_ctx.telemetry.trip[GT86_TRIP_B].distance_km     = rec.trip_b_dist_km;
        s_ctx.telemetry.trip[GT86_TRIP_B].fuel_consumed_l = rec.trip_b_fuel_l;
        s_ctx.telemetry.trip[GT86_TRIP_B].drive_time_s    = rec.trip_b_time_s;
        if (rec.trip_b_fuel_l > 0.005f && rec.trip_b_dist_km > 0.01f) {
            s_ctx.telemetry.trip[GT86_TRIP_B].avg_economy_kml = clampf(
                rec.trip_b_dist_km / rec.trip_b_fuel_l, 0.0f, MAX_FUEL_ECONOMY_KML);
        }

        s_ctx.telemetry.active_trip = (rec.active_trip < GT86_TRIP_MAX) ? (gt86_trip_idx_t)rec.active_trip : GT86_TRIP_A;
        s_ctx.telemetry.active_trip_dist_km = s_ctx.telemetry.trip[s_ctx.telemetry.active_trip].distance_km;
        s_ctx.telemetry.active_trip_avg_kml  = s_ctx.telemetry.trip[s_ctx.telemetry.active_trip].avg_economy_kml;

        if (rec.last_fuel_pct_enc >= 1U && rec.last_fuel_pct_enc <= 101U) {
            s_ctx.refuel_ref_pct   = (float)(rec.last_fuel_pct_enc - 1U);
            s_ctx.refuel_ref_valid = true;
        }

        give_mutex();
    }

    ESP_LOGI(TAG, "Loaded NVS trip record: Trip A=%.1f km, Trip B=%.1f km, Active=%c",
             rec.trip_a_dist_km, rec.trip_b_dist_km, rec.active_trip == GT86_TRIP_A ? 'A' : 'B');
    return ESP_OK;
}

esp_err_t gt86_trip_fuel_get_ui_fields(
    float *trip_dist,
    float *avg_fuel,
    float *inst_fuel,
    uint8_t *fuel_pct,
    float *battery_volt,
    uint8_t *active_trip
) {
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }

    if (trip_dist)    *trip_dist    = s_ctx.telemetry.active_trip_dist_km;
    if (avg_fuel)     *avg_fuel     = s_ctx.telemetry.active_trip_avg_kml;
    if (inst_fuel)    *inst_fuel    = s_ctx.telemetry.inst_fuel_kml;
    if (fuel_pct)     *fuel_pct     = (uint8_t)roundf(clampf(s_ctx.telemetry.fuel_level_pct, 0.0f, 100.0f));
    if (battery_volt) *battery_volt = s_ctx.telemetry.battery_volt;
    if (active_trip)  *active_trip  = (uint8_t)s_ctx.telemetry.active_trip;

    give_mutex();
    return ESP_OK;
}

void gt86_trip_set_auto_reset_mode(gt86_trip_auto_reset_mode_t mode)
{
    if (mode > GT86_TRIP_AUTO_RESET_ON_REFUEL) {
        mode = GT86_TRIP_AUTO_RESET_ON_REFUEL;
    }
    if (!s_ctx.initialized) {
        s_ctx.auto_reset_mode = mode;
        return;
    }
    if (take_mutex()) {
        s_ctx.auto_reset_mode = mode;
        s_ctx.refuel_cand_since_us = 0;
        give_mutex();
    }
}

gt86_trip_auto_reset_mode_t gt86_trip_get_auto_reset_mode(void)
{
    gt86_trip_auto_reset_mode_t mode = GT86_TRIP_AUTO_RESET_ON_REFUEL;
    if (!s_ctx.initialized) {
        return s_ctx.auto_reset_mode;
    }
    if (take_mutex()) {
        mode = s_ctx.auto_reset_mode;
        give_mutex();
    }
    return mode;
}

esp_err_t gt86_trip_fuel_set_fuel_thresholds(uint8_t warn_pct, uint8_t danger_pct)
{
    if (!s_ctx.initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!take_mutex()) {
        return ESP_ERR_TIMEOUT;
    }
    s_ctx.config.fuel_caution_pct = (float)warn_pct;
    s_ctx.config.fuel_danger_pct  = (float)danger_pct;
    s_ctx.telemetry.warn_fuel     = evaluate_fuel_warning(s_ctx.telemetry.fuel_level_pct, &s_ctx.config);
    give_mutex();
    return ESP_OK;
}
