/**
 * @file gt86_can_sim.c
 * @brief Real-Time Toyota 86 CAN Telemetry Traffic Generator & Simulator
 *
 * Implements a standalone FreeRTOS simulation task broadcasting high-fidelity
 * GT86 vehicle telemetry at exact production cycle intervals (10ms / 20ms / 100ms).
 * Features 4 distinct realistic scenarios with automatic cycling or manual selection:
 *   1) NORMAL_CRUISE   : Highway cruise (92C Water, 105C Oil, 5.2 bar, 60 km/h, 2200 RPM, 14.2V, 74% Fuel)
 *   2) TRACK_WARMUP    : Pushing warmup lap (99C Water Caution, 116C Oil Caution, 3.8 bar, 110 km/h, 4500 RPM, VSC SPORT)
 *   3) CIRCUIT_ATTACK  : Time attack limit (108C Water Danger, 124C Oil Danger, 1.1 bar Danger Low, 165 km/h, 6800 RPM, 12% Slip)
 *   4) FUEL_LOW_ALERT  : Low fuel warning (8% Fuel Danger, 11.8V Battery Caution, 35 km/h, 1500 RPM)
 */

#include "gt86_can.h"
#include "gt86_sim_cycle.h"

#if !defined(CONFIG_GT86_PRODUCTION_BUILD)

#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "gt86_can_sim";

/* ============================================================================
 * Simulator State Variables
 * ============================================================================ */
static gt86_sim_config_t   s_sim_config;
static gt86_sim_scenario_t s_active_scenario    = GT86_SIM_SCENARIO_NORMAL_CRUISE;
static TaskHandle_t        s_sim_task_handle    = NULL;
static SemaphoreHandle_t   s_sim_mutex          = NULL;
static bool                s_sim_is_running     = false;
static uint32_t            s_scenario_tick_cnt  = 0;
static uint16_t            s_sim_max_rpm        = GT86_SIM_CYCLE_DEFAULT_MAX_RPM;

/* Human-readable scenario name table */
static const char *s_scenario_names[GT86_SIM_SCENARIO_MAX] = {
    [GT86_SIM_SCENARIO_NORMAL_CRUISE]  = "NORMAL_CRUISE (Street 60km/h 2200RPM)",
    [GT86_SIM_SCENARIO_TRACK_WARMUP]   = "TRACK_WARMUP (Caution 106C/116C 110km/h)",
    [GT86_SIM_SCENARIO_CIRCUIT_ATTACK] = "CIRCUIT_ATTACK (Danger 112C/127C 0.8bar 12%Slip)",
    [GT86_SIM_SCENARIO_FUEL_LOW_ALERT] = "FUEL_LOW_ALERT (Danger 8%Fuel 11.8V LowCruise)",
    [GT86_SIM_SCENARIO_COLD_START]     = "COLD_START (Cold Min 50C/50C 0.0-6.5bar)"
};

const char* gt86_can_sim_scenario_name(gt86_sim_scenario_t scenario) {
    if (scenario < GT86_SIM_SCENARIO_MAX) {
        return s_scenario_names[scenario];
    }
    return "UNKNOWN_SCENARIO";
}

/* ============================================================================
 * Scenario Parameter Synthesis
 * ============================================================================ */
typedef struct {
    float water_temp_c;
    float oil_temp_c;
    float oil_press_bar;
    float speed_kmh;
    uint16_t rpm;
    float throttle_pct;
    float steering_deg;
    float yaw_rate_dps;
    float lat_g;
    float lon_g;
    float brake_press_bar;
    float fl_kmh;
    float fr_kmh;
    float rl_kmh;
    float rr_kmh;
    gt86_traction_mode_t trc_mode;
    bool abs_active;
    bool trc_active;
    bool vdc_active;
    float fuel_level_pct;
    float battery_volt;
    float inst_fuel_kml;
    float avg_fuel_kml;
    float trip_a_km;
    float trip_b_km;
    bool  illumination_on;
    float c_afr;
    float r_afr;
} sim_dynamic_params_t;

static void synthesize_scenario_data(gt86_sim_scenario_t scenario, uint32_t step_10ms, sim_dynamic_params_t *p) {
    float t_sec = (float)step_10ms * 0.010f;
    p->yaw_rate_dps = 0.0f;
    p->lat_g        = 0.0f;
    p->lon_g        = 0.0f;

    switch (scenario) {
        /* --------------------------------------------------------------------
         * Scenario 1: NORMAL_CRUISE
         * Normal street cruise, optimal operating temps, 5.2 bar oil pressure
         * -------------------------------------------------------------------- */
        case GT86_SIM_SCENARIO_NORMAL_CRUISE: {
            p->water_temp_c    = 92.0f + 0.3f * sinf(t_sec * 0.2f);
            p->oil_temp_c      = 105.0f + 0.2f * sinf(t_sec * 0.15f);
            p->oil_press_bar   = 5.20f + 0.05f * sinf(t_sec * 4.0f);   /* gentle pump pulse */
            p->speed_kmh       = 60.0f + 0.4f * sinf(t_sec * 0.5f);
            p->rpm             = (uint16_t)(2200.0f + 15.0f * sinf(t_sec * 1.5f));
            p->throttle_pct    = 18.0f + 1.0f * sinf(t_sec * 0.5f);
            p->steering_deg    = 0.5f * sinf(t_sec * 0.8f);            /* straight tracking */
            p->brake_press_bar = 0.0f;
            p->fl_kmh          = p->speed_kmh;
            p->fr_kmh          = p->speed_kmh;
            p->rl_kmh          = p->speed_kmh;
            p->rr_kmh          = p->speed_kmh;
            p->trc_mode        = GT86_TRC_MODE_NORMAL;
            p->abs_active      = false;
            p->trc_active      = false;
            p->vdc_active      = false;
            p->fuel_level_pct  = 74.0f;
            p->battery_volt    = 14.20f + 0.04f * sinf(t_sec * 0.5f);
            p->inst_fuel_kml   = 13.8f + 0.3f * sinf(t_sec * 0.4f);
            p->avg_fuel_kml    = 11.4f;
            p->trip_a_km       = 142.8f + (t_sec * 0.0167f);
            p->trip_b_km       = 584.2f + (t_sec * 0.0167f);
            p->illumination_on = false;
            p->c_afr           = 14.70f;
            p->r_afr           = 14.70f + 0.12f * sinf(t_sec * 2.2f);
            break;
        }

        /* --------------------------------------------------------------------
         * Scenario 2: TRACK_WARMUP
         * Warmed up for track, Water Caution (106C), Oil Caution (116C), 3.8 bar
         * -------------------------------------------------------------------- */
        case GT86_SIM_SCENARIO_TRACK_WARMUP: {
            p->water_temp_c    = 106.0f + 0.5f * sinf(t_sec * 0.3f);   /* Caution (>=105) */
            p->oil_temp_c      = 116.0f + 0.4f * sinf(t_sec * 0.25f);  /* Caution (>=115) */
            p->oil_press_bar   = 3.80f + 0.08f * sinf(t_sec * 6.0f);
            p->speed_kmh       = 110.0f + 1.2f * sinf(t_sec * 0.8f);
            p->rpm             = (uint16_t)(4500.0f + 60.0f * sinf(t_sec * 2.0f));
            p->throttle_pct    = 58.0f + 3.0f * sinf(t_sec * 0.7f);
            p->steering_deg    = 14.0f * sinf(t_sec * 1.8f);           /* slalom tire warmup weave */
            p->brake_press_bar = 0.0f;
            p->fl_kmh          = p->speed_kmh;
            p->fr_kmh          = p->speed_kmh;
            p->rl_kmh          = p->speed_kmh * 1.01f;                 /* 1% rear slip */
            p->rr_kmh          = p->speed_kmh * 1.01f;
            p->trc_mode        = GT86_TRC_MODE_VSC_SPORT;
            p->abs_active      = false;
            p->trc_active      = false;
            p->vdc_active      = false;
            p->fuel_level_pct  = 55.0f;
            p->battery_volt    = 14.00f + 0.05f * sinf(t_sec * 0.5f);
            p->inst_fuel_kml   = 9.8f + 0.4f * sinf(t_sec * 0.5f);
            p->avg_fuel_kml    = 10.2f;
            p->trip_a_km       = 148.5f + (t_sec * 0.0305f);
            p->trip_b_km       = 589.9f + (t_sec * 0.0305f);
            p->illumination_on = false;
            p->c_afr           = 13.00f;
            p->r_afr           = 13.04f + 0.15f * sinf(t_sec * 2.5f);
            break;
        }

        /* --------------------------------------------------------------------
         * Scenario 3: CIRCUIT_ATTACK
         * Redline limit attack: Water Danger (112C), Oil Danger (127C),
         * Low Oil Pressure Danger (0.8 bar), 165 km/h, 6800 RPM, 12% Slip Spin
         * -------------------------------------------------------------------- */
        case GT86_SIM_SCENARIO_CIRCUIT_ATTACK: {
            p->water_temp_c    = 112.0f + 0.6f * sinf(t_sec * 0.4f);   /* Danger (>=110) */
            p->oil_temp_c      = 127.0f + 0.5f * sinf(t_sec * 0.3f);   /* Danger (>=125) */
            p->oil_press_bar   = 0.80f + 0.04f * sinf(t_sec * 8.0f);   /* Danger Low (<=0.9) */
            p->speed_kmh       = 165.0f + 2.0f * sinf(t_sec * 1.2f);
            p->rpm             = (uint16_t)(6800.0f + 120.0f * sinf(t_sec * 3.0f));
            p->throttle_pct    = 98.0f;
            p->steering_deg    = -24.0f * sinf(t_sec * 2.5f);          /* aggressive counter-steer */
            p->brake_press_bar = 0.0f;

            /* 12% rear drive slip spin: Front = 147.3 km/h, Rear = 165.0 km/h */
            float v_rear       = p->speed_kmh;
            float v_front      = v_rear / 1.12f;                        /* 12% slip ratio */
            p->fl_kmh          = v_front;
            p->fr_kmh          = v_front;
            p->rl_kmh          = v_rear;
            p->rr_kmh          = v_rear;

            p->trc_mode        = GT86_TRC_MODE_VSC_SPORT;
            p->abs_active      = false;
            p->trc_active      = true;                                 /* TRC flashing intervention */
            p->vdc_active      = true;                                 /* VSC stability control active */
            p->fuel_level_pct  = 32.0f;
            p->battery_volt    = 13.90f + 0.06f * sinf(t_sec * 0.6f);
            p->inst_fuel_kml   = 4.5f + 0.3f * sinf(t_sec * 0.6f);
            p->avg_fuel_kml    = 8.1f;
            p->trip_a_km       = 156.2f + (t_sec * 0.0458f);
            p->trip_b_km       = 597.6f + (t_sec * 0.0458f);
            p->illumination_on = false;
            p->c_afr           = 12.10f;
            p->r_afr           = 12.06f + 0.65f * sinf(t_sec * 3.0f); /* Sweeps 11.41..12.71 (exercises WOT AFR caution) */
            break;
        }

        /* --------------------------------------------------------------------
         * Scenario 5: COLD_START
         * Cold idle sweep from 0.00 bar min up to 6.50 bar (~94 psi > 90 psi)
         * while Water (50..72C) and Oil (50..58C) remain cold -> Blue, no alarm
         * -------------------------------------------------------------------- */
        case GT86_SIM_SCENARIO_COLD_START: {
            float wave = 0.5f * (1.0f - cosf(t_sec * 1.2f)); /* 0.0 -> 1.0 -> 0.0 */
            p->water_temp_c    = 50.0f + 22.0f * wave;      /* 50..72 C (<75C cold) */
            p->oil_temp_c      = 50.0f + 8.0f * wave;       /* 50..58 C (<60C cold) */
            p->oil_press_bar   = 6.50f * wave;              /* 0.00..6.50 bar (~94 psi > 90 psi) */
            p->speed_kmh       = 0.0f;
            p->rpm             = (uint16_t)(1200.0f + 100.0f * wave);
            p->throttle_pct    = 0.0f;
            p->steering_deg    = 0.0f;
            p->brake_press_bar = 0.0f;
            p->fl_kmh          = 0.0f;
            p->fr_kmh          = 0.0f;
            p->rl_kmh          = 0.0f;
            p->rr_kmh          = 0.0f;
            p->trc_mode        = GT86_TRC_MODE_NORMAL;
            p->abs_active      = false;
            p->trc_active      = false;
            p->vdc_active      = false;
            p->fuel_level_pct  = 78.0f;
            p->battery_volt    = 14.30f;
            p->inst_fuel_kml   = 0.0f;
            p->avg_fuel_kml    = 11.4f;
            p->trip_a_km       = 142.8f;
            p->trip_b_km       = 584.2f;
            p->illumination_on = false;
            p->c_afr           = 13.80f;
            p->r_afr           = 13.85f + 0.10f * sinf(t_sec * 1.5f);
            break;
        }

        /* --------------------------------------------------------------------
         * Scenario 4: FUEL_LOW_ALERT
         * Low Fuel Danger (8%), Low Battery Caution (11.8V), Eco Low Speed Cruise
         * Headlights ON (Night Mode Simulation)
         * -------------------------------------------------------------------- */
        case GT86_SIM_SCENARIO_FUEL_LOW_ALERT:
        default: {
            p->water_temp_c    = 89.0f + 0.2f * sinf(t_sec * 0.2f);
            p->oil_temp_c      = 94.0f + 0.2f * sinf(t_sec * 0.2f);
            p->oil_press_bar   = 2.10f + 0.03f * sinf(t_sec * 3.0f);
            p->speed_kmh       = 35.0f + 0.3f * sinf(t_sec * 0.5f);
            p->rpm             = (uint16_t)(1500.0f + 10.0f * sinf(t_sec * 1.0f));
            p->throttle_pct    = 10.0f + 0.5f * sinf(t_sec * 0.4f);
            p->steering_deg    = 1.0f * sinf(t_sec * 0.6f);
            p->brake_press_bar = 0.0f;
            p->fl_kmh          = p->speed_kmh;
            p->fr_kmh          = p->speed_kmh;
            p->rl_kmh          = p->speed_kmh;
            p->rr_kmh          = p->speed_kmh;
            p->trc_mode        = GT86_TRC_MODE_NORMAL;
            p->abs_active      = false;
            p->trc_active      = false;
            p->vdc_active      = false;
            p->fuel_level_pct  = 8.0f;                                 /* Danger (<=10%) */
            p->battery_volt    = 11.80f + 0.03f * sinf(t_sec * 0.4f);  /* Caution (<12.0V) */
            p->inst_fuel_kml   = 15.2f + 0.4f * sinf(t_sec * 0.3f);
            p->avg_fuel_kml    = 12.0f;
            p->trip_a_km       = 172.4f + (t_sec * 0.0097f);
            p->trip_b_km       = 613.8f + (t_sec * 0.0097f);
            p->illumination_on = true; /* Night Driving - Headlights & Illumination Active */
            p->c_afr           = 14.70f;
            p->r_afr           = 14.72f + 0.10f * sinf(t_sec * 1.8f);
            break;
        }
    }
}

/* ============================================================================
 * CAN Message Builders
 * ============================================================================ */

static void dispatch_sim_frame(uint32_t can_id, const uint8_t *data, uint8_t dlc) {
    twai_message_t tx_msg = {
        .identifier       = can_id,
        .data_length_code = dlc,
        .extd             = 0,
        .rtr              = 0,
        .ss               = 0,
        .self             = 1, /* Flag as simulator generated frame */
        .dlc_non_comp     = 0,
    };
    memcpy(tx_msg.data, data, dlc);

    /* 1. Transmit to physical TWAI bus if enabled */
    bool twai_sent = false;
    if (s_sim_config.send_to_twai) {
        twai_sent = (gt86_can_transmit(&tx_msg, 0) == ESP_OK);
    }

    /* 2. Direct feed into local parser & RX callback (skip if TWAI already delivered) */
    if (s_sim_config.direct_feed_parser && !twai_sent) {
        gt86_can_enqueue_rx(&tx_msg);
    }
}

static void populate_params_from_cycle(const gt86_sim_cycle_out_t *c, float trip_a_km, float trip_b_km, sim_dynamic_params_t *p) {
    p->water_temp_c    = c->water_temp_c;
    p->oil_temp_c      = c->oil_temp_c;
    p->oil_press_bar   = c->oil_press_bar;
    p->speed_kmh       = c->speed_kmh;
    p->rpm             = c->rpm;
    p->throttle_pct    = c->throttle_pct;
    p->steering_deg    = c->steering_deg;
    p->yaw_rate_dps    = c->yaw_rate_dps;
    p->lat_g           = c->lat_g;
    p->lon_g           = c->lon_g;
    p->brake_press_bar = c->brake_press_bar;
    p->fl_kmh          = c->fl_kmh;
    p->fr_kmh          = c->fr_kmh;
    p->rl_kmh          = c->rl_kmh;
    p->rr_kmh          = c->rr_kmh;
    p->trc_mode        = (c->stage == 4) ? GT86_TRC_MODE_VSC_SPORT : GT86_TRC_MODE_NORMAL;
    p->abs_active      = (c->stage == 5 && c->brake_press_bar > 50.0f);
    p->trc_active      = (c->stage == 4 && c->slip_ratio_pct > 2.0f);
    p->vdc_active      = false;
    p->fuel_level_pct  = c->fuel_level_pct;
    p->battery_volt    = c->battery_volt;
    p->inst_fuel_kml   = c->inst_fuel_kml;
    p->avg_fuel_kml    = c->avg_fuel_kml;
    p->trip_a_km       = trip_a_km;
    p->trip_b_km       = trip_b_km;
    p->illumination_on = false;
    p->c_afr           = c->c_afr;
    p->r_afr           = c->r_afr;
}

static void send_frame_0d0(const sim_dynamic_params_t *p, uint8_t step) {
    gt86_can_0d0_raw_t f;
    int32_t lat_raw = (int32_t)lroundf((p->lat_g * 9.80665f) / 0.2f);
    int32_t lon_raw = (int32_t)lroundf((p->lon_g * 9.80665f) / -0.1f);
    if (lat_raw > 127) lat_raw = 127;
    if (lat_raw < -127) lat_raw = -127;
    if (lon_raw > 127) lon_raw = 127;
    if (lon_raw < -127) lon_raw = -127;

    f.steering_angle_raw = gt86_can_raw_from_steer_deg(p->steering_deg);
    f.yaw_rate_raw       = (int16_t)lroundf(p->yaw_rate_dps / 0.1f);
    f.counter            = step & 0x0F;
    f.reserved           = 0;
    f.lateral_g_raw      = (int8_t)lat_raw;
    f.longitudinal_g_raw = (int8_t)lon_raw;

    dispatch_sim_frame(GT86_CAN_ID_STEERING_YAW, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_0d1(const sim_dynamic_params_t *p, uint8_t step) {
    gt86_can_0d1_raw_t f;
    f.speed_raw       = gt86_can_raw_from_speed_kmh(p->speed_kmh);
    f.brake_press_raw = gt86_can_raw_from_brake_bar(p->brake_press_bar);
    f.status_reserved = 0;
    f.active_flags    = (p->abs_active ? GT86_FLAG_ABS_ACTIVE : 0) |
                        (p->trc_active ? GT86_FLAG_TRC_ACTIVE : 0) |
                        (p->vdc_active ? GT86_FLAG_VDC_ACTIVE : 0);
    f.mode_flags      = (uint8_t)p->trc_mode & 0x07;
    f.counter         = step & 0x0F;
    f.checksum        = (uint8_t)(f.speed_raw ^ f.active_flags ^ f.counter);

    dispatch_sim_frame(GT86_CAN_ID_SPEED_BRAKE, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_0d4(const sim_dynamic_params_t *p) {
    gt86_can_0d4_raw_t f;
    f.fl_raw = gt86_can_raw_from_wheel_kmh(p->fl_kmh);
    f.fr_raw = gt86_can_raw_from_wheel_kmh(p->fr_kmh);
    f.rl_raw = gt86_can_raw_from_wheel_kmh(p->rl_kmh);
    f.rr_raw = gt86_can_raw_from_wheel_kmh(p->rr_kmh);

    dispatch_sim_frame(GT86_CAN_ID_WHEEL_SPEEDS, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_140(const sim_dynamic_params_t *p, uint8_t step) {
    gt86_can_140_raw_t f;
    f.throttle_raw   = gt86_can_raw_from_throttle_pct(p->throttle_pct);
    f.throttle_plate = f.throttle_raw;
    f.rpm_raw        = gt86_can_raw_from_rpm(p->rpm);
    f.torque_req     = (uint8_t)(p->throttle_pct * 1.8f);
    f.engine_torque  = f.torque_req;
    f.engine_flags   = 0x01;
    f.checksum       = (uint8_t)(f.throttle_raw ^ (f.rpm_raw & 0xFF) ^ step);

    dispatch_sim_frame(GT86_CAN_ID_ENGINE_RPM, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_2d0(const sim_dynamic_params_t *p) {
    gt86_can_2d0_raw_t f;
    uint32_t raw_a  = (uint32_t)(p->trip_a_km * 10.0f);
    f.trip_a_b0     = (uint8_t)(raw_a & 0xFF);
    f.trip_a_b1     = (uint8_t)((raw_a >> 8) & 0xFF);
    f.trip_a_b2     = (uint8_t)((raw_a >> 16) & 0xFF);
    f.fuel_flow_raw = (uint8_t)(p->speed_kmh > 0 ? (100.0f / p->inst_fuel_kml) : 0);
    f.trip_b_raw    = (uint16_t)(p->trip_b_km * 10.0f);
    f.odo_raw       = 48520;

    dispatch_sim_frame(GT86_CAN_ID_ODOMETER_FUEL, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_360(const sim_dynamic_params_t *p) {
    gt86_can_360_raw_t f;
    f.engine_status  = 0x01;
    f.sub_temp_raw   = gt86_can_raw_from_temp_c(p->water_temp_c - 10.0f);
    f.oil_temp_raw   = gt86_can_raw_from_temp_c(p->oil_temp_c);
    f.water_temp_raw = gt86_can_raw_from_temp_c(p->water_temp_c);
    f.intake_air_raw = gt86_can_raw_from_temp_c(28.0f);
    f.ambient_raw    = gt86_can_raw_from_temp_c(24.0f);
    f.reserved1      = 0;
    f.reserved2      = 0;

    dispatch_sim_frame(GT86_CAN_ID_TEMPS, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_361(const sim_dynamic_params_t *p) {
    gt86_can_361_raw_t f;
    f.fuel_level_pct = (uint8_t)p->fuel_level_pct;
    f.battery_mv     = (uint16_t)(p->battery_volt * 100.0f); /* 14.2V -> 1420 */
    f.inst_fuel_x10  = (uint16_t)(p->inst_fuel_kml * 10.0f);
    f.avg_fuel_x10   = (uint16_t)(p->avg_fuel_kml * 10.0f);
    f.status_flags   = (p->fuel_level_pct <= 10.0f) ? 0x01 : 0x00;

    dispatch_sim_frame(GT86_CAN_ID_FUEL_BATTERY, (const uint8_t *)&f, sizeof(f));
}

static void send_frame_362(const sim_dynamic_params_t *p) {
    gt86_can_362_raw_t f;
    f.oil_press_cbar    = (uint16_t)(p->oil_press_bar * 100.0f);
    /* 0.5V + bar * 0.4V/bar */
    f.sensor_voltage_mv = (uint16_t)((0.5f + (p->oil_press_bar * 0.4f)) * 1000.0f);
    f.sensor_fault      = 0;
    memset(f.reserved, 0, sizeof(f.reserved));

    dispatch_sim_frame(GT86_CAN_ID_OIL_PRESS_CUSTOM, (const uint8_t *)&f, sizeof(f));
}

__attribute__((unused)) static void send_frame_630(bool lights_on) {
    uint8_t d[8] = {0};
    d[0] = lights_on ? 0x03 : 0x00; /* Bit 0: Clearance, Bit 1: Low beam */
    dispatch_sim_frame(GT86_CAN_ID_ILLUMINATION, d, sizeof(d));
}

static void send_frame_7e8_afr(uint8_t pid, float afr) {
    float raw_f = (afr / 14.7f) * 32768.0f;
    if (raw_f < 0.0f) raw_f = 0.0f;
    if (raw_f > 65535.0f) raw_f = 65535.0f;
    uint16_t raw16 = (uint16_t)(raw_f + 0.5f);

    uint8_t d[8] = {
        0x04,
        GT86_OBD_MODE_CURRENT + 0x40,
        pid,
        (uint8_t)((raw16 >> 8) & 0xFF),
        (uint8_t)(raw16 & 0xFF),
        0x55, 0x55, 0x55
    };
    dispatch_sim_frame(GT86_CAN_ID_OBD_RESP, d, sizeof(d));
}

/* ============================================================================
 * GR86 (ZN8/ZD8) CAN Message Builders
 * ============================================================================ */

static void send_frame_gr86_138(const sim_dynamic_params_t *p, uint8_t step) {
    int32_t lat_raw = (int32_t)lroundf(p->lat_g / 0.02f);
    int32_t lon_raw = (int32_t)lroundf(p->lon_g / 0.02f);
    if (lat_raw > 127) lat_raw = 127;
    if (lat_raw < -127) lat_raw = -127;
    if (lon_raw > 127) lon_raw = 127;
    if (lon_raw < -127) lon_raw = -127;

    uint16_t steer_u = (uint16_t)gt86_can_raw_from_steer_deg(p->steering_deg);
    uint16_t yaw_u   = (uint16_t)((int16_t)lroundf(p->yaw_rate_dps / 0.1f));

    uint8_t d[8];
    d[1] = step & 0x0FU;
    d[2] = (uint8_t)(steer_u & 0xFFU);
    d[3] = (uint8_t)((steer_u >> 8) & 0xFFU);
    d[4] = (uint8_t)(yaw_u & 0xFFU);
    d[5] = (uint8_t)((yaw_u >> 8) & 0xFFU);
    d[6] = (uint8_t)((int8_t)lat_raw);
    d[7] = (uint8_t)((int8_t)lon_raw);
    d[0] = (uint8_t)(d[1] ^ d[2] ^ d[3] ^ d[4]);

    dispatch_sim_frame(GR86_CAN_ID_STEERING_YAW, d, sizeof(d));
}

static void send_frame_gr86_139(const sim_dynamic_params_t *p, uint8_t step) {
    uint16_t spd_raw = gr86_can_raw_from_speed_kmh(p->speed_kmh);
    uint8_t  brk_raw = gt86_can_raw_from_brake_bar(p->brake_press_bar);

    uint8_t d[8] = {0};
    d[1] = step & 0x0FU;
    d[2] = (uint8_t)(spd_raw & 0xFFU);
    d[3] = (uint8_t)((spd_raw >> 8) & 0x1FU);
    d[5] = brk_raw;
    d[0] = (uint8_t)(d[1] ^ d[2] ^ d[3] ^ d[5]);

    dispatch_sim_frame(GR86_CAN_ID_SPEED_BRAKE, d, sizeof(d));
}

static void send_frame_gr86_13a(const sim_dynamic_params_t *p, uint8_t step) {
    uint64_t fl = (uint64_t)gr86_can_raw_from_speed_kmh(p->fl_kmh) & 0x1FFFULL;
    uint64_t fr = (uint64_t)gr86_can_raw_from_speed_kmh(p->fr_kmh) & 0x1FFFULL;
    uint64_t rl = (uint64_t)gr86_can_raw_from_speed_kmh(p->rl_kmh) & 0x1FFFULL;
    uint64_t rr = (uint64_t)gr86_can_raw_from_speed_kmh(p->rr_kmh) & 0x1FFFULL;

    uint64_t packed = ((uint64_t)(step & 0x0FU) << 8) |
                      (fl << 12) | (fr << 25) | (rl << 38) | (rr << 51);
    uint8_t d[8];
    for (int i = 0; i < 8; i++) {
        d[i] = (uint8_t)((packed >> (i * 8)) & 0xFFU);
    }
    d[0] = (uint8_t)(d[1] ^ d[2] ^ d[3] ^ d[4]);

    dispatch_sim_frame(GR86_CAN_ID_WHEEL_SPEEDS, d, sizeof(d));
}

static void send_frame_gr86_040(const sim_dynamic_params_t *p, uint8_t step) {
    uint16_t rpm_raw = gt86_can_raw_from_rpm(p->rpm);
    uint8_t  thr_raw = gt86_can_raw_from_throttle_pct(p->throttle_pct);

    uint8_t d[8] = {0};
    d[1] = step & 0x0FU;
    d[2] = (uint8_t)(rpm_raw & 0xFFU);
    d[3] = (uint8_t)((rpm_raw >> 8) & 0x3FU);
    d[4] = thr_raw;
    d[0] = (uint8_t)(d[1] ^ d[2] ^ d[3] ^ d[4]);

    dispatch_sim_frame(GR86_CAN_ID_ENGINE_RPM, d, sizeof(d));
}

static void send_frame_gr86_345(const sim_dynamic_params_t *p) {
    uint8_t d[8] = {0};
    d[0] = 0x01;
    d[1] = gt86_can_raw_from_temp_c(p->water_temp_c - 10.0f);
    d[2] = gt86_can_raw_from_temp_c(p->oil_temp_c);
    d[3] = gt86_can_raw_from_temp_c(p->water_temp_c);
    d[4] = gt86_can_raw_from_temp_c(28.0f);
    d[5] = gt86_can_raw_from_temp_c(24.0f);

    dispatch_sim_frame(GR86_CAN_ID_TEMPS, d, sizeof(d));
}

static void send_frame_7e8_obd_misc(const sim_dynamic_params_t *p) {
    /* Simulated OBD-II Mode 01 responses matching real ZN6/ZN8 polling */
    uint8_t d_iat[8] = { 0x03, 0x41, GT86_OBD_PID_INTAKE_TEMP, gt86_can_raw_from_temp_c(28.0f), 0x55, 0x55, 0x55, 0x55 };
    dispatch_sim_frame(GT86_CAN_ID_OBD_RESP, d_iat, 8);

    float fuel_clamped = (p->fuel_level_pct < 0.0f) ? 0.0f : (p->fuel_level_pct > 100.0f ? 100.0f : p->fuel_level_pct);
    uint8_t fuel_raw = (uint8_t)lroundf((fuel_clamped * 255.0f) / 100.0f);
    uint8_t d_fuel[8] = { 0x03, 0x41, GT86_OBD_PID_FUEL_LEVEL, fuel_raw, 0x55, 0x55, 0x55, 0x55 };
    dispatch_sim_frame(GT86_CAN_ID_OBD_RESP, d_fuel, 8);

    uint16_t mv = (uint16_t)lroundf(p->battery_volt * 1000.0f);
    uint8_t d_volt[8] = { 0x04, 0x41, GT86_OBD_PID_CTRL_VOLT, (uint8_t)(mv >> 8), (uint8_t)(mv & 0xFFU), 0x55, 0x55, 0x55 };
    dispatch_sim_frame(GT86_CAN_ID_OBD_RESP, d_volt, 8);

    float load_sim = 14.0f + p->throttle_pct * 0.84f;
    if (load_sim < 0.0f) load_sim = 0.0f;
    if (load_sim > 100.0f) load_sim = 100.0f;
    uint8_t load_raw = (uint8_t)lroundf((load_sim * 255.0f) / 100.0f);
    uint8_t d_load[8] = { 0x03, 0x41, GT86_OBD_PID_CALC_LOAD, load_raw, 0x55, 0x55, 0x55, 0x55 };
    dispatch_sim_frame(GT86_CAN_ID_OBD_RESP, d_load, 8);
}

/* ============================================================================
 * FreeRTOS Simulator Task (100 Hz / 10ms Tick)
 * ============================================================================ */

static void gt86_can_sim_task(void *pvParameters) {
    ESP_LOGI(TAG, "CAN Simulator task running on core %d (priority %d)",
             xPortGetCoreID(), uxTaskPriorityGet(NULL));

    TickType_t last_wake_time = xTaskGetTickCount();
    uint32_t tick_count = 0;
    uint8_t  last_cycle_stage = 0;
    float    sim_trip_a_km = 142.8f;
    float    sim_trip_b_km = 584.2f;

    while (s_sim_is_running) {
        /* 1. Synthesize dynamic vehicle metrics:
         *    - auto_cycle=true : 135-second 6-stage physical driving cycle
         *    - auto_cycle=false: manual static scenario hold */
        sim_dynamic_params_t p;
        if (s_sim_config.auto_cycle) {
            gt86_sim_cycle_out_t cycle_out;
            float t_sec = (float)tick_count * 0.010f;
            gt86_sim_cycle_eval(t_sec, s_sim_max_rpm, &cycle_out);
            if (cycle_out.stage != last_cycle_stage) {
                last_cycle_stage = cycle_out.stage;
                ESP_LOGI(TAG, "[SIM] Driving cycle stage -> %u (%s)",
                         (unsigned)cycle_out.stage, cycle_out.stage_name);
            }
            float step_km = cycle_out.speed_kmh * (0.010f / 3600.0f);
            sim_trip_a_km += step_km;
            sim_trip_b_km += step_km;
            populate_params_from_cycle(&cycle_out, sim_trip_a_km, sim_trip_b_km, &p);
        } else {
            synthesize_scenario_data(s_active_scenario, tick_count, &p);
        }

        /* 3. Schedule CAN packet transmissions according to active vehicle profile:
         *    ZN6: 10ms (0x0D0, 0x0D1, 0x0D4), 20ms (0x140), 100ms (0x360)
         *    ZN8: 10ms (0x138, 0x139, 0x13A), 20ms (0x040), 100ms (0x345)
         *    Shared 100ms: 0x2D0, 0x361, 0x362, 0x7E8
         */
        const bool is_gr86 = (gt86_can_get_vehicle_profile() == GT86_VEHICLE_GR86_ZN8);

        if (is_gr86) {
            send_frame_gr86_138(&p, (uint8_t)tick_count);
            send_frame_gr86_139(&p, (uint8_t)tick_count);
            send_frame_gr86_13a(&p, (uint8_t)tick_count);
        } else {
            send_frame_0d0(&p, (uint8_t)tick_count);
            send_frame_0d1(&p, (uint8_t)tick_count);
            send_frame_0d4(&p);
        }

        if ((tick_count % 2) == 0) {
            if (is_gr86) {
                send_frame_gr86_040(&p, (uint8_t)(tick_count / 2));
            } else {
                send_frame_140(&p, (uint8_t)(tick_count / 2));
            }
        }

        if ((tick_count % 10) == 0) {
            send_frame_2d0(&p);
            if (is_gr86) {
                send_frame_gr86_345(&p);
            } else {
                send_frame_360(&p);
            }
            send_frame_361(&p);
            send_frame_362(&p);
            /* Illumination (0x630) is controlled manually via UI night test toggle */
            /* send_frame_630(p.illumination_on); */
            send_frame_7e8_afr(GT86_OBD_PID_CMD_EQUIV_RATIO, p.c_afr);
            send_frame_7e8_afr(GT86_OBD_PID_O2_S1_LAMBDA, p.r_afr);
            send_frame_7e8_obd_misc(&p);
            /* Demo FLKC sweep: 0.0 -> +2.6 -> 0.0 -> -2.6 -> 0.0 deg */
            float flkc_sim = 2.6f * sinf(((float)tick_count * 0.010f) * 1.05f);
            gt86_can_set_sim_flkc(true, flkc_sim);
        }

        tick_count++;
        s_scenario_tick_cnt++;

        /* Accurate 10ms FreeRTOS tick timing with overrun yield guard */
        TickType_t now = xTaskGetTickCount();
        const TickType_t period = pdMS_TO_TICKS(10);
        if ((TickType_t)(now - last_wake_time) >= period) {
            last_wake_time = now;
            vTaskDelay(1);
        } else {
            vTaskDelayUntil(&last_wake_time, period);
        }
    }

    gt86_can_set_sim_flkc(false, 0.0f);
    ESP_LOGI(TAG, "CAN Simulator task stopped.");
    s_sim_task_handle = NULL;
    vTaskDelete(NULL);
}

/* ============================================================================
 * Simulator Public APIs
 * ============================================================================ */

esp_err_t gt86_can_sim_start_default(void) {
    gt86_sim_config_t def = GT86_SIM_CONFIG_DEFAULT();
    return gt86_can_sim_start_cfg(&def);
}

esp_err_t gt86_can_sim_start_cfg(const gt86_sim_config_t *config) {
    if (s_sim_is_running) {
        ESP_LOGW(TAG, "Simulator is already running.");
        return ESP_OK;
    }

    if (config != NULL) {
        s_sim_config = *config;
    } else {
        gt86_sim_config_t def = GT86_SIM_CONFIG_DEFAULT();
        s_sim_config = def;
    }

    s_active_scenario   = s_sim_config.initial_scenario;
    s_scenario_tick_cnt = 0;

    if (s_sim_mutex == NULL) {
        s_sim_mutex = xSemaphoreCreateMutex();
        if (s_sim_mutex == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    s_sim_is_running = true;

    BaseType_t ret = xTaskCreatePinnedToCore(
        gt86_can_sim_task,
        "gt86_can_sim",
        s_sim_config.task_stack_size,
        NULL,
        s_sim_config.task_priority,
        &s_sim_task_handle,
        s_sim_config.task_core
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create gt86_can_sim task");
        s_sim_is_running = false;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Simulator started: initial scenario '%s', auto-cycle=%s (%lu ms)",
             gt86_can_sim_scenario_name(s_active_scenario),
             s_sim_config.auto_cycle ? "ON" : "OFF",
             (unsigned long)s_sim_config.cycle_interval_ms);
    return ESP_OK;
}

esp_err_t gt86_can_sim_stop(void) {
    if (!s_sim_is_running) {
        return ESP_OK;
    }

    s_sim_is_running = false;

    for (int i = 0; i < 20 && s_sim_task_handle != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    ESP_LOGI(TAG, "Simulator stopped successfully.");
    return ESP_OK;
}

bool gt86_can_sim_is_running(void) {
    return s_sim_is_running;
}

esp_err_t gt86_can_sim_set_scenario(gt86_sim_scenario_t scenario) {
    if (scenario >= GT86_SIM_SCENARIO_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    s_active_scenario = scenario;
    ESP_LOGI(TAG, "[SIM] Active scenario set to: %s", gt86_can_sim_scenario_name(scenario));
    return ESP_OK;
}

gt86_sim_scenario_t gt86_can_sim_get_scenario(void) {
    return s_active_scenario;
}

esp_err_t gt86_can_sim_set_auto_cycle(bool enable, uint32_t interval_ms) {
    s_sim_config.auto_cycle = enable;
    if (interval_ms > 0) {
        s_sim_config.cycle_interval_ms = interval_ms;
    }
    ESP_LOGI(TAG, "[SIM] Auto cycle %s (interval: %lu ms)",
             enable ? "ENABLED" : "DISABLED",
             (unsigned long)s_sim_config.cycle_interval_ms);
    return ESP_OK;
}

void gt86_can_sim_set_max_rpm(uint16_t max_rpm) {
    if (max_rpm == 0U) {
        s_sim_max_rpm = GT86_SIM_CYCLE_DEFAULT_MAX_RPM;
    } else if (max_rpm < 5000U) {
        s_sim_max_rpm = 5000U;
    } else if (max_rpm > 8000U) {
        s_sim_max_rpm = 8000U;
    } else {
        s_sim_max_rpm = max_rpm;
    }
}

#endif /* !CONFIG_GT86_PRODUCTION_BUILD */
