/**
 * @file gt86_telemetry_hub.h
 * @brief Central Thread-Safe Telemetry State Bus for GT86 Logger
 */

#ifndef GT86_TELEMETRY_HUB_H
#define GT86_TELEMETRY_HUB_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#if defined(__has_include) && __has_include("gt86_defi_ui_43.h")
#include "gt86_defi_ui_43.h"
#elif defined(__has_include) && __has_include("../components/gt86_display/include/gt86_defi_ui_43.h")
#include "../components/gt86_display/include/gt86_defi_ui_43.h"
#else
#include "gt86_defi_ui_43.h"
#endif

/**
 * @brief Unified Vehicle Telemetry Record
 */
typedef struct {
    /* 1. Left Zone: Engine Gauges */
    float    water_temp;       /* ECT (℃) */
    float    water_temp_peak;  /* ECT Peak (℃) */
    float    oil_temp;         /* EOT (℃) */
    float    oil_temp_peak;    /* EOT Peak (℃) */
    float    oil_press;        /* EOP (bar) */
    float    oil_press_min;    /* EOP Min (bar) */

    /* 2. Right Zone: Trip & Fuel */
    float    trip_dist;        /* Active trip distance (km) */
    float    trip_a_dist;      /* Trip A (km) */
    float    trip_b_dist;      /* Trip B (km) */
    float    avg_fuel;         /* Average fuel economy (km/L) */
    float    inst_fuel;        /* Instant fuel economy (km/L) */
    float    range_km;         /* Estimated distance to empty (km) */
    uint8_t  fuel_level_pct;   /* Fuel tank level (0..100 %) */
    float    battery_volt;     /* Battery voltage (V) */
    uint8_t  active_trip;      /* 0 = TRIP A, 1 = TRIP B */

    /* 3. Dynamics & Powertrain */
    uint16_t rpm;              /* Engine RPM */
    float    speed_kmh;        /* Vehicle Speed (km/h) */
    float    throttle_pct;     /* Throttle pedal (0..100 %) */
    float    engine_load_pct;  /* Calculated Engine Load (0..100 %, OBD PID 0x04) */
    bool     engine_load_valid;/* True once OBD PID 0x04 Engine Load is received */
    float    brake_bar;        /* Brake fluid pressure (bar) */
    float    intake_temp;      /* Intake air temperature (℃) */
    float    ambient_temp;     /* Ambient outside air temperature (℃) */
    float    cat_temp;         /* Catalyst temperature (℃, OBD PID 0x3C) */
    float    steering_deg;     /* Steering wheel angle (deg) */
    float    yaw_rate_dps;     /* Vehicle yaw rate (deg/s) */
    float    lat_g;            /* Lateral acceleration (G) */
    float    lon_g;            /* Longitudinal acceleration (G) */
    float    wheel_fl_kmh;     /* Front-Left wheel speed (km/h) */
    float    wheel_fr_kmh;     /* Front-Right wheel speed (km/h) */
    float    wheel_rl_kmh;     /* Rear-Left wheel speed (km/h) */
    float    wheel_rr_kmh;     /* Rear-Right wheel speed (km/h) */
    float    slip_ratio_pct;   /* Rear vs Front wheel slip ratio (%) */
    uint8_t  gear;             /* Estimated gear: 0 = N, 1..6 = 1st..6th, 7 = R */
    uint8_t  trc_mode;         /* Traction mode: 0=NORMAL, 1=TRC_OFF, 2=TRACK, 3=FULL_OFF, 4=PEDAL_DANCE */
    uint8_t  cruise_state;     /* Cruise control: 0=OFF, 1=READY, 2=ON (SET) */
    bool     handbrake_on;     /* Parking brake engaged (unmapped on ZN6) */
    uint8_t  door_lock_state;  /* 0=UNKNOWN/OFF, 1=UNLOCKED, 2=LOCKED */
    float    c_afr;            /* Commanded AFR (14.7 * lambda), 0.0f when unavailable */
    float    r_afr;            /* Actual / Measured AFR (14.7 * lambda), 0.0f when unavailable */
    float    flkc_deg;         /* Fine Learning Knock Correction (deg), UDS 0x23 / SSM 0xFFF8B048 */
    bool     flkc_valid;       /* True once FLKC response is received */
    float    fbkc_deg;         /* Feedback Knock Correction (deg), UDS 0x23 / SSM 0xFFF8AFAC */
    bool     fbkc_valid;       /* True once FBKC response is received */
    float    iam;              /* Ignition Advance Multiplier (0..1), UDS 0x23 / SSM 0xFFF8119C */
    bool     iam_valid;        /* True once IAM response is received */
    float    knock_corr_deg;   /* Total Knock Correction (deg), UDS 0x23 / SSM 0x000022 */
    bool     knock_corr_valid; /* True once Knock Correction response is received */

    /* 3b. WOT / Virtual Dyno Logger */
    float    maf_gps;
    float    maf_voltage;
    bool     maf_volt_valid;
    float    ign_adv_deg;
    uint8_t  wot_state;
    float    wot_elapsed_s;
    float    wot_post_remain_s;
    uint16_t wot_peak_rpm;
    float    wot_peak_maf;
    float    wot_hz;
    uint32_t wot_log_count;
    bool     wot_sd_mounted;
    bool     wot_wifi_active;
    bool     wot_auto_en;
    char     wot_filename[48];
    char     wot_status_msg[48];

    /* 4. Warning States */
    gt86_warn_level_t warn_water;
    gt86_warn_level_t warn_oilt;
    gt86_warn_level_t warn_oilp;
    gt86_warn_level_t warn_fuel;

    /* Timestamp */
    uint32_t last_update_ms;
} gt86_hub_state_t;

/**
 * @brief Initialize Telemetry Hub Mutex and Queues
 */
void gt86_hub_init(void);

/**
 * @brief Thread-safe update of the central telemetry state
 */
void gt86_hub_set_state(const gt86_hub_state_t *new_state);

/**
 * @brief Thread-safe read of the central telemetry state
 */
void gt86_hub_get_state(gt86_hub_state_t *out_state);

/**
 * @brief Convert hub state to UI telemetry format and dispatch to display
 */
void gt86_hub_sync_to_display(void);

/**
 * @brief Switch active trip (0 = Trip A, 1 = Trip B)
 */
void gt86_hub_switch_trip(uint8_t trip_idx);

/**
 * @brief Reset active trip distance
 */
void gt86_hub_reset_trip(void);

/**
 * @brief Reset average fuel economy
 */
void gt86_hub_reset_avg(void);

/**
 * @brief Reset both active trip distance and average fuel economy simultaneously
 */
void gt86_hub_reset_trip_and_avg(void);

/**
 * @brief Reset peak and min hold values
 */
void gt86_hub_reset_peaks(void);

#ifdef __cplusplus
}
#endif

#endif /* GT86_TELEMETRY_HUB_H */
