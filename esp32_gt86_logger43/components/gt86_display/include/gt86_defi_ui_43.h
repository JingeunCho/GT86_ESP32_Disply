/**
 * @file gt86_defi_ui_43.h
 * @brief Toyota 86 Defi ADVANCE FD Style LVGL Gauge UI & Settings Control Center (800x480)
 * 
 * Hardware Target:
 *   - 4.3-inch IPS LCD (800 x 480, 217 PPI, 16:9 widescreen)
 *   - ESP32-S3 with 16MB Flash, 8MB PSRAM (RGB / QSPI display interface)
 *   - ESP32-P4 compatible
 * 
 * Tileview Architecture (2D Swipe):
 *   - Tile 0 (x=0, y=0): GT86_TILE_SETTINGS — Settings Control Center (800x480)
 *       * Header: Title, [ GEAR & TIRE ] Button, Live Day/Night Mode Badge
 *       * Card 1: Display & Backlight (Day/Night Sliders, Headlight Toggle, Replay Ceremony)
 *       * Card 2: Connectivity & Modules (RaceChrono BLE, Wi-Fi OTA/Web)
 *       * Card 3: Data & Trip Management (Trip/Avg/Peaks Reset Buttons, CAN Bus Simulator)
 *   - Tile 1 (x=1, y=0): GT86_TILE_GAUGES — Main Defi ADVANCE FD Telemetry Gauge Cluster
 *       * Left Zone (552x472px): AUX 4-Ch + Engine & Fuel Gauges (Water Temp, Oil Temp, Oil Press, Fuel Level)
 *       * Right Zone (236x472px): Trip Computer, Fuel Economy & Quick Action Buttons
 *   - Tile 3 (x=0, y=1): GT86_TILE_THRESHOLDS — Warning & Threshold Settings (below Settings)
 *       * Water Temp, Oil Temp, Oil Press & Fuel Level Cold/Warn/Danger Calibration
 *   - Tile 2 (x=0, y=2): GT86_TILE_DRIVETRAIN — Drivetrain & Tire Calibration (below Thresholds)
 *       * Gear Ratios (1st..6th) & Final Drive, Tire Width/Aspect/Rim & Live Speed/RPM Summary
 */

#ifndef GT86_DEFI_UI_43_H
#define GT86_DEFI_UI_43_H

#ifdef __cplusplus
extern "C" {
#endif

#if defined(LV_CONF_INCLUDE_SIMPLE)
  #include "lvgl.h"
#elif defined(__has_include)
  #if __has_include("lvgl/lvgl.h")
    #include "lvgl/lvgl.h"
  #elif __has_include("lvgl.h")
    #include "lvgl.h"
  #else
    #include <lvgl.h>
  #endif
#else
  #include <lvgl.h>
#endif
#include <stdint.h>
#include <stdbool.h>
#if defined(__has_include)
  #if __has_include("sdkconfig.h")
    #include "sdkconfig.h"
  #endif
#endif

/* LVGL 9.6+ line point type */
typedef lv_point_precise_t gt86_ui_point_t;

/* ----------------------------------------------------------------------------
 * Safe Montserrat Font Declarations & Fallbacks
 * Resolves compilation errors if specific Montserrat fonts are disabled in lv_conf.h
 * ---------------------------------------------------------------------------- */
#ifndef LV_FONT_DEFAULT
  #define LV_FONT_DEFAULT NULL
#endif

#if defined(LV_FONT_MONTSERRAT_12) && LV_FONT_MONTSERRAT_12
  LV_FONT_DECLARE(lv_font_montserrat_12);
  #define GT86_FONT_12 (&lv_font_montserrat_12)
#else
  #define GT86_FONT_12 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_12)
    #define lv_font_montserrat_12 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_14) && LV_FONT_MONTSERRAT_14
  LV_FONT_DECLARE(lv_font_montserrat_14);
  #define GT86_FONT_14 (&lv_font_montserrat_14)
#else
  #define GT86_FONT_14 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_14)
    #define lv_font_montserrat_14 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_16) && LV_FONT_MONTSERRAT_16
  LV_FONT_DECLARE(lv_font_montserrat_16);
  #define GT86_FONT_16 (&lv_font_montserrat_16)
#else
  #define GT86_FONT_16 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_16)
    #define lv_font_montserrat_16 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_18) && LV_FONT_MONTSERRAT_18
  LV_FONT_DECLARE(lv_font_montserrat_18);
  #define GT86_FONT_18 (&lv_font_montserrat_18)
#else
  #define GT86_FONT_18 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_18)
    #define lv_font_montserrat_18 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_20) && LV_FONT_MONTSERRAT_20
  LV_FONT_DECLARE(lv_font_montserrat_20);
  #define GT86_FONT_20 (&lv_font_montserrat_20)
#else
  #define GT86_FONT_20 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_20)
    #define lv_font_montserrat_20 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  LV_FONT_DECLARE(lv_font_montserrat_24);
  #define GT86_FONT_24 (&lv_font_montserrat_24)
#else
  #define GT86_FONT_24 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_24)
    #define lv_font_montserrat_24 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_28) && LV_FONT_MONTSERRAT_28
  LV_FONT_DECLARE(lv_font_montserrat_28);
  #define GT86_FONT_28 (&lv_font_montserrat_28)
#else
  #define GT86_FONT_28 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_28)
    #define lv_font_montserrat_28 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_32) && LV_FONT_MONTSERRAT_32
  LV_FONT_DECLARE(lv_font_montserrat_32);
  #define GT86_FONT_32 (&lv_font_montserrat_32)
#else
  #define GT86_FONT_32 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_32)
    #define lv_font_montserrat_32 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_40) && LV_FONT_MONTSERRAT_40
  LV_FONT_DECLARE(lv_font_montserrat_40);
  #define GT86_FONT_40 (&lv_font_montserrat_40)
#else
  #define GT86_FONT_40 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_40)
    #define lv_font_montserrat_40 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(LV_FONT_MONTSERRAT_48) && LV_FONT_MONTSERRAT_48
  LV_FONT_DECLARE(lv_font_montserrat_48);
  #define GT86_FONT_48 (&lv_font_montserrat_48)
#else
  #define GT86_FONT_48 LV_FONT_DEFAULT
  #if !defined(lv_font_montserrat_48)
    #define lv_font_montserrat_48 (*((const lv_font_t *)LV_FONT_DEFAULT))
  #endif
#endif

#if defined(CONFIG_GT86_DISPLAY_43_480X272)
  #define GT86_DISP_43_WIDTH   480
  #define GT86_DISP_43_HEIGHT  272
#else
  #define GT86_DISP_43_WIDTH   800
  #define GT86_DISP_43_HEIGHT  480
#endif

/* Tile Indices */
typedef enum {
    GT86_TILE_SETTINGS     = 0,  /* Tile (0, 0): Settings Control Center */
    GT86_TILE_GAUGES       = 1,  /* Tile (1, 0): Main Telemetry Cluster */
    GT86_TILE_DRIVETRAIN   = 2,  /* Tile (0, 2): Drivetrain & Tire Calibration */
    GT86_TILE_THRESHOLDS   = 3,  /* Tile (0, 1): Warning & Threshold Settings */
    GT86_TILE_TRACK        = 4,  /* Tile (2, 0): Track / Drift / Gymkhana */
    GT86_TILE_VEHICLE_CTRL = 5,  /* Tile (0, 3): Vehicle Control (below Drivetrain) */
    GT86_TILE_WOT          = 6   /* Tile (1, 1): WOT / Virtual Dyno High-Speed Logger */
} gt86_tile_index_t;
typedef gt86_tile_index_t gt86_tile_id_t;
#define GT86_TILE_DRIVETRAIN   GT86_TILE_DRIVETRAIN
#define GT86_TILE_THRESHOLDS   GT86_TILE_THRESHOLDS
#define GT86_TILE_TRACK        GT86_TILE_TRACK
#define GT86_TILE_VEHICLE_CTRL GT86_TILE_VEHICLE_CTRL
#define GT86_TILE_WOT          GT86_TILE_WOT

/* Warning Level Enum */
#ifndef GT86_WARN_LEVEL_DEFINED
#define GT86_WARN_LEVEL_DEFINED
typedef enum {
    GT86_WARN_NORMAL  = 0,  /* White  #FFFFFF */
    GT86_WARN_CAUTION = 1,  /* Yellow #FFB800 */
    GT86_WARN_DANGER  = 2   /* Red    #FF2244 */
} gt86_warn_level_t;
#endif

/* Telemetry Data Structure */
typedef struct {
    /* Left Zone: Engine & Fuel (4 Gauges) */
    float    water_temp;       /* Coolant temperature (℃) [50..125] */
    float    water_temp_peak;  /* Water temp peak hold (℃) */
    float    oil_temp;         /* Engine oil temperature (℃) [50..140] */
    float    oil_temp_peak;    /* Oil temp peak hold (℃) */
    float    oil_press;        /* Engine oil pressure (bar) [0..10.0] */
    float    oil_press_min;    /* Oil press min hold (bar) */
    uint8_t  fuel_level_pct;   /* Fuel tank level (0..100 %) */

    /* Right Zone: Trip & Fuel */
    float    trip_dist;        /* Current active Trip distance (km) */
    float    avg_fuel;         /* Average fuel economy (km/L) [0..25] */
    float    inst_fuel;        /* Instant fuel economy (km/L) [0..25] */
    float    battery_volt;     /* Battery voltage (V) */

    uint8_t  active_trip;      /* 0: TRIP A, 1: TRIP B */
    uint8_t  gear;             /* Estimated gear: 0 = N, 1..6 = 1st..6th, 7 = R */
    uint8_t  trc_mode;         /* 0: NORMAL, 1: TRC_OFF, 2: TRACK/VSC_SPORT, 3: FULL_OFF, 4: PEDAL_DANCE */
    uint8_t  cruise_state;     /* 0: OFF, 1: READY, 2: ON (SET) */
    bool     handbrake_on;     /* Parking brake / handbrake engaged (unmapped on ZN6) */
    uint8_t  door_lock_state;  /* 0: UNKNOWN/OFF, 1: UNLOCKED, 2: LOCKED */
    bool     flkc_valid;       /* True once FLKC response is received; false renders "--.-" */
    bool     fbkc_valid;       /* True once FBKC response is received; false renders "--.-" */
    bool     iam_valid;        /* True once IAM response is received; false renders "--.-" */
    bool     knock_corr_valid; /* True once Knock Corr response is received; false renders "--.-" */
    bool     maf_volt_valid;   /* True once MAF Voltage response is received; false renders "--.-" */
    float    c_afr;            /* Commanded AFR (14.7 * lambda), 0.0f when unavailable */
    float    r_afr;            /* Actual / Measured AFR (14.7 * lambda), 0.0f when unavailable */
    float    flkc_deg;         /* Fine Learning Knock Correction (deg), UDS 0x23 / SSM 0xFFF8B048 */
    float    fbkc_deg;         /* Feedback Knock Correction (deg), UDS 0x23 / SSM 0xFFF8AFAC */
    float    iam;              /* Ignition Advance Multiplier (0..1), UDS 0x23 / SSM 0xFFF8119C */
    float    knock_corr_deg;   /* Total Knock Correction (deg), UDS 0x23 / SSM 0x000022 */
    float    throttle_pct;     /* Throttle pedal position (0..100 %) */
    float    engine_load_pct;  /* Calculated Engine Load (0..100 %, OBD PID 0x04) */
    bool     engine_load_valid;/* True once OBD PID 0x04 Engine Load is received */
    float    brake_bar;        /* Brake fluid pressure (bar) */
    float    intake_temp;      /* Intake air temperature (℃) */
    float    ambient_temp;     /* Ambient outside air temperature (℃) */
    float    cat_temp;         /* Catalyst temperature (℃, OBD PID 0x3C) */
    float    range_km;         /* Estimated distance to empty (km) */
    uint16_t rpm;              /* Engine RPM */

    /* Track / Drift / Gymkhana Tile */
    float    speed_kmh;        /* Vehicle speed (km/h) */
    float    wheel_fl_kmh;     /* Front-Left wheel speed (km/h) */
    float    wheel_fr_kmh;     /* Front-Right wheel speed (km/h) */
    float    wheel_rl_kmh;     /* Rear-Left wheel speed (km/h) */
    float    wheel_rr_kmh;     /* Rear-Right wheel speed (km/h) */
    float    slip_ratio_pct;   /* Rear vs Front wheel slip ratio (%) */
    float    steering_deg;     /* Steering wheel angle (deg) */
    float    yaw_rate_dps;     /* Vehicle yaw rate (deg/s) */
    float    lat_g;            /* Lateral acceleration (G) */
    float    lon_g;            /* Longitudinal acceleration (G) */

    /* WOT / Virtual Dyno Logger Tile (1,1) */
    float    maf_gps;          /* Actual MAF (g/s) */
    float    maf_voltage;      /* MAF Sensor Voltage (V) */
    float    ign_adv_deg;      /* Ignition Timing Advance (deg) */
    uint8_t  wot_state;        /* 0=IDLE, 1=ARMED, 2=REC, 3=POST, 4=SAVING, 5=SAVED */
    float    wot_elapsed_s;    /* Recording elapsed time (s) */
    float    wot_post_remain_s;/* Post-WOT +3s countdown (s) */
    uint16_t wot_peak_rpm;     /* Peak RPM in current/last pull */
    float    wot_peak_maf;     /* Peak MAF (g/s) in current/last pull */
    float    wot_hz;           /* Actual logging sample rate (Hz) */
    uint32_t wot_log_count;    /* Saved CSV file count */
    bool     wot_sd_mounted;   /* true=MicroSD, false=Flash fallback */
    bool     wot_wifi_active;  /* true=On-demand Wi-Fi Web UI active */
    bool     wot_auto_en;      /* true=Auto WOT trigger ON, false=Monitor-only */
    char     wot_filename[48]; /* Active or last saved filename */
    char     wot_status_msg[48]; /* Short status banner */
} gt86_telemetry_43_t;

/* ============================================================================
 * Settings Control Center Types & Callback Definitions
 * ============================================================================ */

/* Settings State Structure */
typedef struct {
    uint8_t day_brightness;      /* Daytime brightness (10..100%, default 85%) */
    uint8_t night_brightness;    /* Nighttime brightness (5..80%, default 35%) */
    bool    headlights_on;       /* Headlights state (false: DAY MODE, true: NIGHT MODE) */
    bool    ble_streaming_en;    /* RaceChrono BLE 50Hz streaming enable (default true) */
    bool    wifi_en;             /* Wi-Fi module enable for OTA/Web (default false) */
    bool    can_sim_en;          /* CAN bus desk simulator enable (default true) */
    bool    usb_flash_en;        /* USB Flash mode (EXIO5 LOW -> COM7 active, CAN HW off) */
    uint8_t trip_auto_reset;     /* 0=None, 1=On Ignition, 2=On Refuel (Trip A only) */
    uint8_t car_model;           /* 0=GT86 (ZN6), 1=GR86 (ZN8) */
    uint8_t wifi_auto_off;       /* 0=OFF(never), 1=1min, 2=5min when disconnected */
} gt86_ui_settings_t;

/* Drivetrain & Tire Calibration Structure (1000x milli-ratios for exact NVS persistence) */
typedef struct {
    uint16_t gear_ratio_m[6];   /* 1st..6th gear * 1000 (500..5000, default 3626,2188,1541,1213,1000,767) */
    uint16_t final_drive_m;     /* Final drive * 1000 (2500..5500, default 4100) */
    uint16_t tire_width_mm;     /* 205..265 step 10 (default 215) */
    uint8_t  tire_aspect_pct;   /* 35..60 step 5 (default 45) */
    uint8_t  tire_rim_in;       /* 16..18 step 1 (default 17) */
} gt86_ui_drivetrain_t;

/* Warning & Threshold Calibration Structure */
typedef struct {
    uint8_t water_cold_c;
    uint8_t water_warn_c;
    uint8_t water_danger_c;
    uint8_t oil_cold_c;
    uint8_t oil_warn_c;
    uint8_t oil_danger_c;
    uint8_t oilp_low_x10;
    uint8_t oilp_high_x10;
    uint8_t fuel_warn_pct;
    uint8_t fuel_danger_pct;
    uint8_t rpm_warn_x100;
    uint8_t rpm_max_x100;
} gt86_ui_thresholds_t;

/* Callback function types for settings events */
typedef void (*gt86_settings_brightness_cb_t)(uint8_t brightness_pct, bool is_night);
typedef void (*gt86_settings_headlights_cb_t)(bool headlights_on);
typedef void (*gt86_settings_ble_cb_t)(bool enabled);
typedef void (*gt86_settings_wifi_cb_t)(bool enabled);
typedef void (*gt86_settings_can_sim_cb_t)(bool enabled);
typedef void (*gt86_settings_usb_flash_cb_t)(bool enabled);
typedef void (*gt86_settings_reset_trip_cb_t)(void);
typedef void (*gt86_settings_switch_trip_cb_t)(uint8_t trip_idx);
typedef void (*gt86_settings_reset_avg_cb_t)(void);
typedef void (*gt86_settings_reset_peaks_cb_t)(void);
typedef void (*gt86_settings_drivetrain_cb_t)(const gt86_ui_drivetrain_t *cfg);
typedef void (*gt86_settings_thresholds_cb_t)(const gt86_ui_thresholds_t *cfg);
typedef void (*gt86_settings_tile_changed_cb_t)(uint8_t tile_index);
typedef void (*gt86_settings_trip_auto_reset_cb_t)(uint8_t mode);
typedef struct {
    bool pedal_dance;
    bool fan_100_on;
    bool abs_disable;
    bool auto_door_lock;
    bool seatbelt_mute;
    bool tpms_suppress;
} gt86_ui_vehicle_ctrl_t;

#define GT86_UI_DTC_MAX_ITEMS 24

typedef struct {
    char    code[6];
    uint8_t source;    /* 0=ECU_M03, 1=ECU_M07, 2=ECU_M0A, 3=ABS, 4=SRS, 5=EPS, 6=METER */
    char    desc_ko[72];
    char    desc_en[72];
} gt86_ui_dtc_item_t;

typedef struct {
    bool               valid;
    bool               cleared;
    bool               scan_in_progress;
    uint8_t            count;
    gt86_ui_dtc_item_t items[GT86_UI_DTC_MAX_ITEMS];
    bool               freeze_valid;
    char               freeze_dtc[6];
    float              freeze_water_c;
    uint16_t           freeze_rpm;
    float              freeze_speed_kmh;
    float              freeze_throttle_pct;
} gt86_ui_dtc_list_t;

typedef void (*gt86_settings_car_model_cb_t)(uint8_t model);
typedef void (*gt86_vehicle_ctrl_cb_t)(const gt86_ui_vehicle_ctrl_t *ctrl);
typedef void (*gt86_dtc_action_cb_t)(void);
typedef void (*gt86_wot_delete_cb_t)(const char *filename);
typedef void (*gt86_sniffer_mode_cb_t)(uint8_t mode);

typedef struct {
    bool     active;
    bool     recording;
    bool     sd_ready;
    bool     busy;
    uint8_t  filter_mode;      /* 0=ALL, 1=DIAG 0x7xx */
    uint8_t  format_mode;      /* 0=CSV, 1=CANDUMP */
    uint32_t bus_fps;
    uint32_t rx_frames;
    uint32_t saved_frames;
    uint32_t dropped_frames;
    uint32_t file_bytes;
    uint32_t elapsed_s;
    char     filename[48];
    char     status_msg[64];
} gt86_ui_sniffer_status_t;

#define GT86_UI_WOT_MAX_FILES 24
typedef struct {
    char     name[48];
    uint32_t size_bytes;
} gt86_ui_wot_file_t;

typedef struct {
    uint8_t            count;
    bool               sd_mounted;
    uint32_t           free_mb;
    bool               wifi_active;
    char               wifi_info[48];
    gt86_ui_wot_file_t files[GT86_UI_WOT_MAX_FILES];
} gt86_ui_wot_log_list_t;

typedef struct {
    gt86_settings_brightness_cb_t  on_brightness_changed;
    gt86_settings_headlights_cb_t  on_headlights_toggled;
    gt86_settings_ble_cb_t         on_ble_toggled;
    gt86_settings_wifi_cb_t        on_wifi_toggled;
    gt86_settings_can_sim_cb_t     on_can_sim_toggled;
    gt86_settings_usb_flash_cb_t   on_usb_flash_toggled;
    gt86_settings_reset_trip_cb_t  on_reset_trip;
    gt86_settings_switch_trip_cb_t on_trip_switched;
    gt86_settings_reset_avg_cb_t   on_reset_avg;
    gt86_settings_reset_peaks_cb_t on_reset_peaks;
    gt86_settings_drivetrain_cb_t  on_drivetrain_changed;
    gt86_settings_thresholds_cb_t  on_thresholds_changed;
    gt86_settings_tile_changed_cb_t on_tile_changed;
    gt86_settings_trip_auto_reset_cb_t on_trip_auto_reset_changed;
    gt86_settings_car_model_cb_t   on_car_model_changed;
    gt86_settings_car_model_cb_t   on_wifi_auto_off_changed;
    gt86_vehicle_ctrl_cb_t         on_vehicle_ctrl_changed;
    gt86_dtc_action_cb_t           on_dtc_read;
    gt86_dtc_action_cb_t           on_dtc_clear;
    gt86_dtc_action_cb_t           on_wot_manual_toggle;
    gt86_dtc_action_cb_t           on_wot_auto_toggle;
    gt86_dtc_action_cb_t           on_wot_wifi_toggle;
    gt86_dtc_action_cb_t           on_wot_logs_refresh;
    gt86_wot_delete_cb_t           on_wot_log_delete;
    gt86_dtc_action_cb_t           on_usb_disk_toggle;
    gt86_dtc_action_cb_t           on_sniffer_enter;
    gt86_dtc_action_cb_t           on_sniffer_exit;
    gt86_dtc_action_cb_t           on_sniffer_rec_toggle;
    gt86_sniffer_mode_cb_t         on_sniffer_filter_changed;
    gt86_sniffer_mode_cb_t         on_sniffer_format_changed;
} gt86_settings_callbacks_t;

/* ============================================================================
 * Public UI Management Functions
 * ============================================================================ */

/**
 * @brief Initialize 4.3" (800x480) Defi ADVANCE FD Gauge UI & Settings Tileview
 * @param parent Parent LVGL object (usually lv_screen_active())
 */
void gt86_ui_43_init(lv_obj_t *parent);

/**
 * @brief Start Defi ADVANCE FD opening ceremony gauge sweep animation
 * Sweeps all horizontal gauge bars and values up to peak, holds briefly,
 * and sweeps back down before smoothly transitioning to live telemetry data.
 */
void gt86_ui_43_start_ceremony(void);

/**
 * @brief Check if opening ceremony animation is currently active
 * @return true if ceremony is running, false otherwise
 */
bool gt86_ui_43_is_ceremony_active(void);

/**
 * @brief Update all 4.3" gauge widgets with live telemetry values
 * @param data Pointer to live telemetry data
 */
void gt86_ui_43_update(const gt86_telemetry_43_t *data);

/**
 * @brief Switch active trip meter between TRIP A and TRIP B
 * @param trip_idx 0 for TRIP A, 1 for TRIP B
 */
void gt86_ui_43_switch_trip(uint8_t trip_idx);

/**
 * @brief Reset the active trip distance to 0.0 km
 */
void gt86_ui_43_reset_trip(void);

/**
 * @brief Reset average fuel economy to 0.0 km/L
 */
void gt86_ui_43_reset_avg(void);

/**
 * @brief Reset both active trip distance and average fuel economy simultaneously
 */
void gt86_ui_43_reset_trip_and_avg(void);

/**
 * @brief Reset peak and min hold values
 */
void gt86_ui_43_reset_peaks(void);

/**
 * @brief Switch active tile programmatically with optional smooth animation
 * @param tile_index 0: GT86_TILE_SETTINGS, 1: GT86_TILE_GAUGES, 2: GT86_TILE_DRIVETRAIN, 3: GT86_TILE_THRESHOLDS
 * @param anim true to animate transition, false for instant switch
 */
void gt86_ui_43_set_active_tile(uint8_t tile_index, bool anim);

/**
 * @brief Get currently active tile index
 * @return 0: GT86_TILE_SETTINGS, 1: GT86_TILE_GAUGES, 2: GT86_TILE_DRIVETRAIN, 3: GT86_TILE_THRESHOLDS
 */
uint8_t gt86_ui_43_get_active_tile(void);

/**
 * @brief Check whether the Tileview is currently scrolling/animating between tiles
 * @return true while swipe/scroll animation is active, false when idle
 */
bool gt86_ui_43_is_scrolling(void);

/**
 * @brief Register callback hooks for UI settings interactions
 * @param cbs Pointer to callback table
 */
void gt86_ui_43_register_settings_callbacks(const gt86_settings_callbacks_t *cbs);

/**
 * @brief Get current UI settings state
 * @param out_settings Destination struct
 */
void gt86_ui_43_get_settings(gt86_ui_settings_t *out_settings);

/**
 * @brief Update UI settings state programmatically (e.g. loaded from NVS)
 * @param settings Pointer to settings
 */
void gt86_ui_43_set_settings(const gt86_ui_settings_t *settings);

/**
 * @brief Set headlights state externally (e.g. from CAN frame or light sensor)
 * @param headlights_on true for night mode, false for day mode
 */
void gt86_ui_43_set_headlights(bool headlights_on);

/**
 * @brief Set headlight state in UI (alias for gt86_ui_43_set_headlights)
 * @param lights_on true for night mode, false for day mode
 */
void gt86_ui_43_set_headlight_state(bool lights_on);

/**
 * @brief Get current drivetrain & tire calibration state
 * @param out_cfg Destination struct
 */
void gt86_ui_43_get_drivetrain(gt86_ui_drivetrain_t *out_cfg);

/**
 * @brief Update drivetrain & tire calibration state programmatically (e.g. loaded from NVS)
 * @param cfg Pointer to calibration config
 */
void gt86_ui_43_set_drivetrain(const gt86_ui_drivetrain_t *cfg);

/**
 * @brief Get current warning & threshold calibration state
 * @param out_cfg Destination struct
 */
void gt86_ui_43_get_thresholds(gt86_ui_thresholds_t *out_cfg);

/**
 * @brief Update warning & threshold calibration state programmatically (e.g. loaded from NVS)
 * @param cfg Pointer to threshold config
 */
void gt86_ui_43_set_thresholds(const gt86_ui_thresholds_t *cfg);

/**
 * @brief Calculate tire rolling circumference in meters
 * @param width_mm Tire section width in mm (e.g. 215)
 * @param aspect_pct Aspect ratio percentage (e.g. 45)
 * @param rim_in Wheel rim diameter in inches (e.g. 17)
 * @return Circumference in meters
 */
float gt86_ui_43_calc_tire_circumference_m(uint16_t width_mm, uint8_t aspect_pct, uint8_t rim_in);

/**
 * @brief Update ESP32-S3 internal MCU temperature label on the Settings header
 * @param temp_c Internal die temperature in Celsius
 */
void gt86_ui_43_set_mcu_temp(float temp_c);

/**
 * @brief Update live CAN bus diagnostic readout in Settings -> System/Connection card
 */
void gt86_ui_43_set_can_diag(uint32_t rx_count, uint32_t err_count, bool bus_ok);

/**
 * @brief Update OBD-II DTC readout box on Vehicle Control tile (0,-1)
 */
void gt86_ui_43_set_dtc_status(const char *text, uint8_t count, bool is_error);

/**
 * @brief Update dedicated DTC Diagnosis overlay screen with latest scan/clear results
 */
void gt86_ui_43_set_dtc_list(const gt86_ui_dtc_list_t *list);
void gt86_ui_43_set_wot_log_list(const gt86_ui_wot_log_list_t *list);
void gt86_ui_43_set_fan_status(const char *status_text);
void gt86_ui_43_set_vehicle_ctrl(const gt86_ui_vehicle_ctrl_t *ctrl);
void gt86_ui_43_set_usb_disk_state(bool active, const char *status_text);
void gt86_ui_43_set_sniffer_status(const gt86_ui_sniffer_status_t *st);

#ifdef __cplusplus
}
#endif

#endif /* GT86_DEFI_UI_43_H */
