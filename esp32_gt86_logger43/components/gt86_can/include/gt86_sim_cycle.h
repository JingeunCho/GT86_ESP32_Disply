/**
 * @file gt86_sim_cycle.h
 * @brief Shared 6-Stage Physical Driving Cycle Model for Toyota 86 (Pure C, Zero RTOS)
 *
 * Implements a deterministic 135-second repeating 6-stage physical driving cycle:
 *   Stage 1 (  0.. 15s, 15s): IG ON -> Cranking -> Cold Start Fast Idle
 *   Stage 2 ( 15.. 75s, 60s): Daily Acceleration 1st->6th (@3000 RPM) + 6th Cruise
 *   Stage 3 ( 75.. 90s, 15s): Smooth Deceleration + 10s Idle Stop
 *   Stage 4 ( 90..120s, 30s): Full-Throttle Acceleration 1st->5th (@max_rpm)
 *   Stage 5 (120..130s, 10s): Max Braking Deceleration + 5s Stop Hold
 *   Stage 6 (130..135s,  5s): Engine OFF Cool-Down (wraps modulo 135s)
 *
 * Usable in both ESP-IDF (gt86_can_sim.c) and LVGL Live Preview (gt86_defi_ui_43.c).
 */

#ifndef GT86_SIM_CYCLE_H
#define GT86_SIM_CYCLE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#define GT86_SIM_CYCLE_PERIOD_SEC       135.0f
#define GT86_SIM_CYCLE_DEFAULT_MAX_RPM  7400U
#define GT86_SIM_CYCLE_FINAL_DRIVE      4.100f
#define GT86_SIM_CYCLE_TIRE_CIRC_M      1.964f

typedef struct {
    uint8_t     stage;          /* 1..6 */
    const char *stage_name;     /* Human-readable stage label */
    uint8_t     gear;           /* 0=N, 1..6 */
    uint16_t    rpm;
    float       speed_kmh;
    float       fl_kmh;
    float       fr_kmh;
    float       rl_kmh;
    float       rr_kmh;
    float       slip_ratio_pct;
    float       throttle_pct;
    float       brake_press_bar;
    float       water_temp_c;
    float       oil_temp_c;
    float       oil_press_bar;
    float       battery_volt;
    float       steering_deg;
    float       yaw_rate_dps;
    float       lat_g;
    float       lon_g;
    float       inst_fuel_kml;
    float       avg_fuel_kml;
    float       c_afr;
    float       r_afr;
    float       fuel_level_pct;
    float       trip_delta_km;  /* Cumulative distance (km) within current 135s cycle */
} gt86_sim_cycle_out_t;

static inline float gt86_sim_cycle_clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float gt86_sim_cycle_lerp(float a, float b, float u) {
    u = gt86_sim_cycle_clampf(u, 0.0f, 1.0f);
    return a + (b - a) * u;
}

static inline float gt86_sim_cycle_speed_from_rpm(float rpm, uint8_t gear) {
    static const float ratios[6] = { 3.626f, 2.188f, 1.541f, 1.213f, 1.000f, 0.767f };
    if (gear < 1 || gear > 6 || rpm <= 0.0f) return 0.0f;
    return (rpm * 60.0f * GT86_SIM_CYCLE_TIRE_CIRC_M) /
           (1000.0f * ratios[gear - 1] * GT86_SIM_CYCLE_FINAL_DRIVE);
}

static inline float gt86_sim_cycle_rpm_from_speed(float speed_kmh, uint8_t gear) {
    static const float ratios[6] = { 3.626f, 2.188f, 1.541f, 1.213f, 1.000f, 0.767f };
    if (gear < 1 || gear > 6 || speed_kmh <= 0.0f) return 0.0f;
    return (speed_kmh * 1000.0f * ratios[gear - 1] * GT86_SIM_CYCLE_FINAL_DRIVE) /
           (60.0f * GT86_SIM_CYCLE_TIRE_CIRC_M);
}

/*
 * Helper: Real-world GT86 FA20 WOT torque-curve progress shaping.
 * Models the ~3500-4500 RPM torque dip, strong 4500-6500 RPM mid-range pull,
 * and >6800 RPM top-end taper observed in the OFT 3rd-gear WOT log.
 * Maps normalized time u in [0, 1] -> monotonic progress in [0, 1].
 */
static inline float gt86_sim_cycle_wot_shape(float u, bool include_torque_dip) {
    u = gt86_sim_cycle_clampf(u, 0.0f, 1.0f);
    if (include_torque_dip) {
        /* 1st gear sweeps 750 -> max_rpm through the 3500-4500 RPM dip (u ~ 0.45..0.58) */
        const float k_x[6] = { 0.00f, 0.22f, 0.44f, 0.62f, 0.82f, 1.00f };
        const float k_y[6] = { 0.00f, 0.24f, 0.41f, 0.64f, 0.86f, 1.00f };
        for (int i = 0; i < 5; ++i) {
            if (u <= k_x[i + 1]) {
                float seg = (u - k_x[i]) / (k_x[i + 1] - k_x[i]);
                return k_y[i] + (k_y[i + 1] - k_y[i]) * seg;
            }
        }
        return 1.0f;
    } else {
        /* 2nd-5th gears start >= 4465 RPM: strong mid-range pull, gentle taper near redline */
        return gt86_sim_cycle_clampf(u + 0.075f * sinf(u * 3.14159265f), 0.0f, 1.0f);
    }
}

/*
 * Helper: Realistic GT86 OFT WOT throttle taper (97.1% mid-RPM -> 90.3% redline).
 */
static inline float gt86_sim_cycle_wot_throttle(float rpm_ratio) {
    float r = gt86_sim_cycle_clampf((rpm_ratio - 0.50f) / 0.50f, 0.0f, 1.0f);
    return gt86_sim_cycle_lerp(97.1f, 90.3f, r);
}

static inline void gt86_sim_cycle_eval(float t_sec, uint16_t max_rpm, gt86_sim_cycle_out_t *out) {
    if (!out) return;

    static const float ratios[6] = { 3.626f, 2.188f, 1.541f, 1.213f, 1.000f, 0.767f };

    if (max_rpm == 0U) max_rpm = GT86_SIM_CYCLE_DEFAULT_MAX_RPM;
    if (max_rpm < 5000U) max_rpm = 5000U;
    if (max_rpm > 8000U) max_rpm = 8000U;

    float t = fmodf(t_sec, GT86_SIM_CYCLE_PERIOD_SEC);
    if (t < 0.0f) t += GT86_SIM_CYCLE_PERIOD_SEC;

    /* Baseline defaults */
    out->stage           = 1;
    out->stage_name      = "COLD_START";
    out->gear            = 0;
    out->rpm             = 0;
    out->speed_kmh       = 0.0f;
    out->slip_ratio_pct  = 0.0f;
    out->throttle_pct    = 0.0f;
    out->brake_press_bar = 0.0f;
    out->water_temp_c    = 48.0f;
    out->oil_temp_c      = 45.0f;
    out->oil_press_bar   = 0.0f;
    out->battery_volt    = 12.2f;
    out->steering_deg    = 0.0f;
    out->yaw_rate_dps    = 0.0f;
    out->lat_g           = 0.0f;
    out->lon_g           = 0.0f;
    out->inst_fuel_kml   = 0.0f;
    out->avg_fuel_kml    = 10.8f;
    out->c_afr           = 14.70f;
    out->r_afr           = 14.70f;
    if (t < 80.0f) {
        out->fuel_level_pct = 50.0f - (0.0125f * t); /* 50.0% -> 49.0% */
    } else if (t < 83.0f) {
        /* Stage 3 Idle Stop Refuel Simulation: 50% -> 100% */
        out->fuel_level_pct = gt86_sim_cycle_lerp(50.0f, 100.0f, (t - 80.0f) / 3.0f);
    } else {
        out->fuel_level_pct = 100.0f - (0.019f * (t - 83.0f)); /* 100.0% -> ~99.0% */
    }
    out->trip_delta_km   = 0.0f;

    /* ------------------------------------------------------------------------
     * Stage 1 (0..15s): IG ON -> Cranking -> Cold Start Fast Idle
     * ------------------------------------------------------------------------ */
    if (t < 15.0f) {
        out->stage      = 1;
        out->stage_name = "COLD_START (IG ON -> Crank -> Fast Idle)";
        out->gear       = 0;

        if (t < 1.5f) {
            out->rpm           = 0;
            out->oil_press_bar = 0.0f;
            out->battery_volt  = 12.2f;
            out->water_temp_c  = 48.0f;
            out->oil_temp_c    = 45.0f;
            out->c_afr         = 14.70f;
            out->r_afr         = 14.70f;
        } else if (t < 2.2f) {
            float u = (t - 1.5f) / 0.7f;
            out->rpm           = 320;
            out->oil_press_bar = gt86_sim_cycle_lerp(0.0f, 1.8f, u);
            out->battery_volt  = 10.8f;
            out->water_temp_c  = 48.0f;
            out->oil_temp_c    = 45.0f;
            out->c_afr         = 13.50f;
            out->r_afr         = 13.50f;
        } else {
            float u = (t - 2.2f) / 12.8f;
            float rpm_f = gt86_sim_cycle_lerp(1450.0f, 850.0f, u);
            out->rpm           = (uint16_t)(rpm_f + 0.5f);
            out->battery_volt  = 14.3f;
            out->water_temp_c  = gt86_sim_cycle_lerp(48.0f, 62.0f, u);
            out->oil_temp_c    = gt86_sim_cycle_lerp(45.0f, 56.0f, u);
            if (t < 2.5f) {
                out->oil_press_bar = gt86_sim_cycle_lerp(1.8f, 5.6f, (t - 2.2f) / 0.3f);
            } else {
                out->oil_press_bar = gt86_sim_cycle_lerp(5.6f, 4.6f, (t - 2.5f) / 12.5f);
            }
            out->c_afr = 13.80f;
            out->r_afr = 13.80f + 0.10f * sinf(t * 2.0f);
        }
    }
    /* ------------------------------------------------------------------------
     * Stage 2 (15..75s): Daily Accel 1st->6th @ 3000 RPM + 6th Cruise
     * ------------------------------------------------------------------------ */
    else if (t < 75.0f) {
        out->stage      = 2;
        out->stage_name = "DAILY_CRUISE (1st->6th @3000RPM + Cruise)";
        float tau = t - 15.0f; /* 0..60s */
        float u_stage = tau / 60.0f;

        out->water_temp_c = gt86_sim_cycle_lerp(62.0f, 90.0f, u_stage);
        out->oil_temp_c   = gt86_sim_cycle_lerp(56.0f, 96.0f, u_stage);
        out->battery_volt = 14.2f;
        out->c_afr        = 14.70f;
        out->r_afr        = 14.70f + 0.12f * sinf(t * 2.2f);

        const float v1 = gt86_sim_cycle_speed_from_rpm(3000.0f, 1); /* ~23.78 */
        const float v2 = gt86_sim_cycle_speed_from_rpm(3000.0f, 2); /* ~39.41 */
        const float v3 = gt86_sim_cycle_speed_from_rpm(3000.0f, 3); /* ~55.96 */
        const float v4 = gt86_sim_cycle_speed_from_rpm(3000.0f, 4); /* ~71.09 */
        const float v5 = gt86_sim_cycle_speed_from_rpm(3000.0f, 5); /* ~86.24 */

        float rpm_f = 850.0f;
        if (tau < 4.0f) {
            float u = tau / 4.0f;
            out->gear         = 1;
            out->speed_kmh    = gt86_sim_cycle_lerp(0.0f, v1, u);
            rpm_f             = gt86_sim_cycle_lerp(850.0f, 3000.0f, u);
            out->throttle_pct = 30.0f;
            out->lon_g        = 0.17f;
        } else if (tau < 4.35f) {
            float u = (tau - 4.0f) / 0.35f;
            out->gear         = 2;
            out->speed_kmh    = v1;
            rpm_f             = gt86_sim_cycle_lerp(3000.0f, 3000.0f * (ratios[1] / ratios[0]), u);
            out->throttle_pct = 0.0f;
            out->lon_g        = -0.04f;
        } else if (tau < 8.35f) {
            float u = (tau - 4.35f) / 4.0f;
            out->gear         = 2;
            out->speed_kmh    = gt86_sim_cycle_lerp(v1, v2, u);
            rpm_f             = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 2);
            out->throttle_pct = 32.0f;
            out->lon_g        = 0.12f;
        } else if (tau < 8.70f) {
            float u = (tau - 8.35f) / 0.35f;
            out->gear         = 3;
            out->speed_kmh    = v2;
            rpm_f             = gt86_sim_cycle_lerp(3000.0f, 3000.0f * (ratios[2] / ratios[1]), u);
            out->throttle_pct = 0.0f;
            out->lon_g        = -0.04f;
        } else if (tau < 13.00f) {
            float u = (tau - 8.70f) / 4.30f;
            out->gear         = 3;
            out->speed_kmh    = gt86_sim_cycle_lerp(v2, v3, u);
            rpm_f             = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 3);
            out->throttle_pct = 34.0f;
            out->lon_g        = 0.11f;
        } else if (tau < 13.35f) {
            float u = (tau - 13.00f) / 0.35f;
            out->gear         = 4;
            out->speed_kmh    = v3;
            rpm_f             = gt86_sim_cycle_lerp(3000.0f, 3000.0f * (ratios[3] / ratios[2]), u);
            out->throttle_pct = 0.0f;
            out->lon_g        = -0.03f;
        } else if (tau < 18.00f) {
            float u = (tau - 13.35f) / 4.65f;
            out->gear         = 4;
            out->speed_kmh    = gt86_sim_cycle_lerp(v3, v4, u);
            rpm_f             = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 4);
            out->throttle_pct = 35.0f;
            out->lon_g        = 0.09f;
        } else if (tau < 18.35f) {
            float u = (tau - 18.00f) / 0.35f;
            out->gear         = 5;
            out->speed_kmh    = v4;
            rpm_f             = gt86_sim_cycle_lerp(3000.0f, 3000.0f * (ratios[4] / ratios[3]), u);
            out->throttle_pct = 0.0f;
            out->lon_g        = -0.03f;
        } else if (tau < 23.50f) {
            float u = (tau - 18.35f) / 5.15f;
            out->gear         = 5;
            out->speed_kmh    = gt86_sim_cycle_lerp(v4, v5, u);
            rpm_f             = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 5);
            out->throttle_pct = 35.0f;
            out->lon_g        = 0.08f;
        } else if (tau < 23.85f) {
            float u = (tau - 23.50f) / 0.35f;
            out->gear         = 6;
            out->speed_kmh    = v5;
            rpm_f             = gt86_sim_cycle_lerp(3000.0f, 3000.0f * (ratios[5] / ratios[4]), u);
            out->throttle_pct = 0.0f;
            out->lon_g        = -0.02f;
        } else {
            float u_cruise = (tau - 23.85f) / 36.15f;
            out->gear         = 6;
            out->speed_kmh    = v5 + 1.2f * sinf(u_cruise * 6.28318f);
            rpm_f             = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 6);
            out->throttle_pct = 25.0f + 1.5f * sinf(u_cruise * 6.28318f);
            out->lon_g        = 0.0f;
            out->steering_deg = 2.0f * sinf(tau * 0.4f);
            out->lat_g        = 0.04f * sinf(tau * 0.4f);
            out->yaw_rate_dps = 1.5f * sinf(tau * 0.4f);
        }

        out->rpm           = (uint16_t)(rpm_f + 0.5f);
        out->oil_press_bar = gt86_sim_cycle_clampf(
            3.2f + 1.8f * ((rpm_f - 850.0f) / 2150.0f) - 0.5f * u_stage, 3.2f, 5.0f);
        out->inst_fuel_kml = (out->throttle_pct > 1.0f) ? (14.5f - 0.12f * out->throttle_pct) : 35.0f;
        out->trip_delta_km = 0.30f * (tau / 23.85f);
        if (tau >= 23.85f) {
            out->trip_delta_km = 0.30f + (v5 * ((tau - 23.85f) / 3600.0f));
        }
    }
    /* ------------------------------------------------------------------------
     * Stage 3 (75..90s): Smooth Decel (5s) + Idle Stop (10s)
     * ------------------------------------------------------------------------ */
    else if (t < 90.0f) {
        out->stage      = 3;
        out->stage_name = "DECEL_IDLE_STOP (Decel -> 10s Stop)";
        float tau = t - 75.0f; /* 0..15s */
        const float v_cruise = gt86_sim_cycle_speed_from_rpm(3000.0f, 5);

        if (tau < 5.0f) {
            float u = tau / 5.0f;
            out->speed_kmh       = gt86_sim_cycle_lerp(v_cruise, 0.0f, u);
            out->gear            = (out->speed_kmh > 15.0f) ? 3 : 0;
            out->rpm             = (uint16_t)(gt86_sim_cycle_lerp(2301.0f, 750.0f, u) + 0.5f);
            out->brake_press_bar = 12.0f;
            out->lon_g           = -0.48f;
            out->water_temp_c    = gt86_sim_cycle_lerp(90.0f, 91.0f, u);
            out->oil_temp_c      = gt86_sim_cycle_lerp(96.0f, 97.0f, u);
            out->oil_press_bar   = gt86_sim_cycle_lerp(3.5f, 1.65f, u);
            out->inst_fuel_kml   = 30.0f;
            out->trip_delta_km   = 1.16f + (v_cruise * 0.5f * (tau / 3600.0f));
        } else {
            out->speed_kmh       = 0.0f;
            out->gear            = 0;
            out->rpm             = 750;
            out->brake_press_bar = 8.0f;
            out->lon_g           = 0.0f;
            out->water_temp_c    = 91.0f;
            out->oil_temp_c      = 97.0f;
            out->oil_press_bar   = 1.65f;
            out->inst_fuel_kml   = 0.0f;
            out->trip_delta_km   = 1.22f;
        }
        out->battery_volt = 14.1f;
        out->c_afr        = 14.70f;
        out->r_afr        = 14.70f + 0.08f * sinf(t * 1.8f);
    }
    /* ------------------------------------------------------------------------
     * Stage 4 (90..120s): Real-World GT86 WOT Pull 1st->5th (@max_rpm)
     * Calibrated from OFT WOT log: non-linear torque curve, 97%->90.3% TPS taper,
     * Command AFR 12.47->12.24, Measured AFR 12.06->11.60, realistic gear timings.
     * ------------------------------------------------------------------------ */
    else if (t < 120.0f) {
        out->stage      = 4;
        out->stage_name = "WOT_ATTACK (Real 86 Curve 1st->5th)";
        float tau = t - 90.0f; /* 0..30s */
        float u_stage = tau / 30.0f;

        out->water_temp_c = gt86_sim_cycle_lerp(91.0f, 106.0f, u_stage);
        out->oil_temp_c   = gt86_sim_cycle_lerp(97.0f, 120.0f, u_stage);
        out->battery_volt = 13.9f;

        const float rmax = (float)max_rpm;
        const float v1 = gt86_sim_cycle_speed_from_rpm(rmax, 1);
        const float v2 = gt86_sim_cycle_speed_from_rpm(rmax, 2);
        const float v3 = gt86_sim_cycle_speed_from_rpm(rmax, 3);
        const float v4 = gt86_sim_cycle_speed_from_rpm(rmax, 4);
        /* 5th gear reaches ~92.5% of max_rpm (~197 km/h @ 7400 max_rpm) in 30s WOT */
        const float v5_end = gt86_sim_cycle_speed_from_rpm(rmax * 0.925f, 5);

        float rpm_f = 750.0f;
        bool shifting = false;

        if (tau < 2.80f) {
            /* 1st gear launch + pull (2.80s): 750 -> max_rpm with 3.5-4.5k torque dip */
            float u = gt86_sim_cycle_wot_shape(tau / 2.80f, true);
            out->gear           = 1;
            out->speed_kmh      = gt86_sim_cycle_lerp(0.0f, v1, u);
            rpm_f               = gt86_sim_cycle_lerp(750.0f, rmax, u);
            out->throttle_pct   = (tau < 0.25f)
                                  ? gt86_sim_cycle_lerp(55.3f, 96.5f, tau / 0.25f)
                                  : gt86_sim_cycle_wot_throttle(rpm_f / rmax);
            out->lon_g          = 0.56f;
            out->slip_ratio_pct = (tau < 1.2f) ? 4.8f : 3.2f;
        } else if (tau < 3.10f) {
            /* Shift 1 -> 2 (0.30s) */
            float u = (tau - 2.80f) / 0.30f;
            shifting            = true;
            out->gear           = 2;
            out->speed_kmh      = v1;
            rpm_f               = gt86_sim_cycle_lerp(rmax, rmax * (ratios[1] / ratios[0]), u);
            out->throttle_pct   = (u < 0.5f) ? gt86_sim_cycle_lerp(90.3f, 12.0f, u * 2.0f)
                                             : gt86_sim_cycle_lerp(12.0f, 96.5f, (u - 0.5f) * 2.0f);
            out->lon_g          = -0.08f;
            out->slip_ratio_pct = 0.0f;
        } else if (tau < 7.30f) {
            /* 2nd gear pull (4.20s): ~4465 -> max_rpm */
            float u = gt86_sim_cycle_wot_shape((tau - 3.10f) / 4.20f, false);
            out->gear           = 2;
            out->speed_kmh      = gt86_sim_cycle_lerp(v1, v2, u);
            rpm_f               = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 2);
            out->throttle_pct   = gt86_sim_cycle_wot_throttle(rpm_f / rmax);
            out->lon_g          = 0.45f;
            out->slip_ratio_pct = 3.0f;
        } else if (tau < 7.60f) {
            /* Shift 2 -> 3 (0.30s) */
            float u = (tau - 7.30f) / 0.30f;
            shifting            = true;
            out->gear           = 3;
            out->speed_kmh      = v2;
            rpm_f               = gt86_sim_cycle_lerp(rmax, rmax * (ratios[2] / ratios[1]), u);
            out->throttle_pct   = (u < 0.5f) ? gt86_sim_cycle_lerp(90.3f, 12.0f, u * 2.0f)
                                             : gt86_sim_cycle_lerp(12.0f, 96.5f, (u - 0.5f) * 2.0f);
            out->lon_g          = -0.06f;
            out->slip_ratio_pct = 0.0f;
        } else if (tau < 13.80f) {
            /* 3rd gear pull (6.20s): ~5212 -> max_rpm (matches OFT 3rd-gear climb rate) */
            float u = gt86_sim_cycle_wot_shape((tau - 7.60f) / 6.20f, false);
            out->gear           = 3;
            out->speed_kmh      = gt86_sim_cycle_lerp(v2, v3, u);
            rpm_f               = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 3);
            out->throttle_pct   = gt86_sim_cycle_wot_throttle(rpm_f / rmax);
            out->lon_g          = 0.36f;
            out->slip_ratio_pct = 2.4f;
        } else if (tau < 14.10f) {
            /* Shift 3 -> 4 (0.30s) */
            float u = (tau - 13.80f) / 0.30f;
            shifting            = true;
            out->gear           = 4;
            out->speed_kmh      = v3;
            rpm_f               = gt86_sim_cycle_lerp(rmax, rmax * (ratios[3] / ratios[2]), u);
            out->throttle_pct   = (u < 0.5f) ? gt86_sim_cycle_lerp(90.3f, 12.0f, u * 2.0f)
                                             : gt86_sim_cycle_lerp(12.0f, 96.5f, (u - 0.5f) * 2.0f);
            out->lon_g          = -0.05f;
            out->slip_ratio_pct = 0.0f;
        } else if (tau < 23.60f) {
            /* 4th gear pull (9.50s): ~5825 -> max_rpm */
            float u = gt86_sim_cycle_wot_shape((tau - 14.10f) / 9.50f, false);
            out->gear           = 4;
            out->speed_kmh      = gt86_sim_cycle_lerp(v3, v4, u);
            rpm_f               = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 4);
            out->throttle_pct   = gt86_sim_cycle_wot_throttle(rpm_f / rmax);
            out->lon_g          = 0.27f;
            out->slip_ratio_pct = 1.8f;
        } else if (tau < 23.90f) {
            /* Shift 4 -> 5 (0.30s) */
            float u = (tau - 23.60f) / 0.30f;
            shifting            = true;
            out->gear           = 5;
            out->speed_kmh      = v4;
            rpm_f               = gt86_sim_cycle_lerp(rmax, rmax * (ratios[4] / ratios[3]), u);
            out->throttle_pct   = (u < 0.5f) ? gt86_sim_cycle_lerp(90.3f, 12.0f, u * 2.0f)
                                             : gt86_sim_cycle_lerp(12.0f, 96.5f, (u - 0.5f) * 2.0f);
            out->lon_g          = -0.04f;
            out->slip_ratio_pct = 0.0f;
        } else {
            /* 5th gear pull (6.10s): ~6101 -> ~92.5% max_rpm */
            float u = gt86_sim_cycle_wot_shape((tau - 23.90f) / 6.10f, false);
            out->gear           = 5;
            out->speed_kmh      = gt86_sim_cycle_lerp(v4, v5_end, u);
            rpm_f               = gt86_sim_cycle_rpm_from_speed(out->speed_kmh, 5);
            out->throttle_pct   = gt86_sim_cycle_wot_throttle(rpm_f / rmax);
            out->lon_g          = 0.19f;
            out->slip_ratio_pct = 1.4f;
        }

        float rpm_ratio = gt86_sim_cycle_clampf((rpm_f / rmax - 0.45f) / 0.55f, 0.0f, 1.0f);
        if (shifting) {
            out->c_afr = 14.70f;
            out->r_afr = 15.80f;
        } else if (tau < 0.30f) {
            float u_tip = tau / 0.30f;
            out->c_afr = gt86_sim_cycle_lerp(14.70f, 12.47f, u_tip);
            out->r_afr = gt86_sim_cycle_lerp(14.50f, 12.06f, u_tip);
        } else {
            out->c_afr = gt86_sim_cycle_lerp(12.47f, 12.24f, rpm_ratio);
            out->r_afr = gt86_sim_cycle_lerp(12.06f, 11.60f, rpm_ratio) + 0.08f * sinf(t * 3.0f);
        }

        out->rpm           = (uint16_t)(rpm_f + 0.5f);
        out->oil_press_bar = gt86_sim_cycle_clampf(4.5f + 0.9f * (rpm_f / rmax), 4.5f, 5.4f);
        out->inst_fuel_kml = shifting ? 25.0f : 4.2f;
        out->trip_delta_km = 1.22f + (out->speed_kmh * 0.5f * (tau / 3600.0f));
    }
    /* ------------------------------------------------------------------------
     * Stage 5 (120..130s): Lift-Off DFCO + Max Braking (5s) + Stop Hold (5s)
     * ------------------------------------------------------------------------ */
    else if (t < 130.0f) {
        out->stage      = 5;
        out->stage_name = "MAX_BRAKE_STOP (DFCO 92bar -1.05G -> 5s Hold)";
        float tau = t - 120.0f; /* 0..10s */
        const float rmax   = (float)max_rpm;
        const float r_end  = rmax * 0.925f;
        const float v5_end = gt86_sim_cycle_speed_from_rpm(r_end, 5);

        if (tau < 5.0f) {
            float u = tau / 5.0f;
            float rpm_f = gt86_sim_cycle_lerp(r_end, 750.0f, u);
            out->speed_kmh       = gt86_sim_cycle_lerp(v5_end, 0.0f, u);
            out->gear            = (out->speed_kmh > 20.0f) ? 3 : 0;
            out->rpm             = (uint16_t)(rpm_f + 0.5f);
            out->throttle_pct    = (tau < 0.25f) ? gt86_sim_cycle_lerp(90.3f, 0.0f, tau / 0.25f) : 0.0f;
            out->brake_press_bar = (tau < 0.25f) ? gt86_sim_cycle_lerp(0.0f, 92.0f, tau / 0.25f) : 92.0f;
            out->lon_g           = (tau < 0.25f) ? gt86_sim_cycle_lerp(-0.15f, -1.05f, tau / 0.25f) : -1.05f;
            out->water_temp_c    = gt86_sim_cycle_lerp(106.0f, 105.0f, u);
            out->oil_temp_c      = 120.0f;
            out->oil_press_bar   = gt86_sim_cycle_lerp(4.8f, 1.25f, u);
            out->inst_fuel_kml   = 30.0f;
            out->trip_delta_km   = 2.10f + (v5_end * 0.5f * (tau / 3600.0f));
            /* DFCO lean spike (~20.33 AFR) while coasting/braking above 1400 RPM */
            out->c_afr           = 14.70f;
            out->r_afr           = (rpm_f > 1400.0f) ? 20.33f : 14.70f;
        } else {
            out->speed_kmh       = 0.0f;
            out->gear            = 0;
            out->rpm             = 750;
            out->brake_press_bar = 25.0f;
            out->lon_g           = 0.0f;
            out->water_temp_c    = 105.0f;
            out->oil_temp_c      = 120.0f;
            out->oil_press_bar   = 1.25f;
            out->inst_fuel_kml   = 0.0f;
            out->trip_delta_km   = 2.25f;
            out->c_afr           = 14.70f;
            out->r_afr           = 14.70f;
        }
        out->battery_volt = 13.9f;
    }
    /* ------------------------------------------------------------------------
     * Stage 6 (130..135s): Engine OFF Cool-Down
     * ------------------------------------------------------------------------ */
    else {
        out->stage      = 6;
        out->stage_name = "ENGINE_OFF (Cool-Down -> Wrap)";
        float u = (t - 130.0f) / 5.0f;
        out->gear            = 0;
        out->rpm             = 0;
        out->speed_kmh       = 0.0f;
        out->throttle_pct    = 0.0f;
        out->brake_press_bar = 0.0f;
        out->oil_press_bar   = 0.0f;
        out->battery_volt    = 12.4f;
        out->water_temp_c    = gt86_sim_cycle_lerp(105.0f, 98.0f, u);
        out->oil_temp_c      = gt86_sim_cycle_lerp(120.0f, 112.0f, u);
        out->inst_fuel_kml   = 0.0f;
        out->trip_delta_km   = 2.25f;
    }

    /* Wheel speeds with rear drive slip */
    out->fl_kmh = out->speed_kmh;
    out->fr_kmh = out->speed_kmh;
    out->rl_kmh = out->speed_kmh * (1.0f + out->slip_ratio_pct * 0.01f);
    out->rr_kmh = out->speed_kmh * (1.0f + out->slip_ratio_pct * 0.01f);
}

#ifdef __cplusplus
}
#endif

#endif /* GT86_SIM_CYCLE_H */
