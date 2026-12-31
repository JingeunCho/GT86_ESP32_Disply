/**
 * @file gt86_settings.h
 * @brief Persistent Non-Volatile Storage (NVS) & Dual-Mode Backlight Configuration for Toyota 86 Logger
 *
 * Hardware Target:
 *   - ESP32-S3 / ESP32-P4
 *   - 4.3" 800x480 RGB LCD Panel
 *
 * Features:
 *   - NVS Namespace: "gt86_cfg"
 *   - Keys:
 *       "day_bl":   Day mode backlight brightness (default: 85, range: 10..100 %)
 *       "night_bl": Night mode backlight brightness (default: 35, range: 5..80 %)
 *       "ble_en":   BLE RaceChrono telemetry service enable (default: 1)
 *       "wifi_en":  WiFi connectivity enable (default: 0)
 *   - Thread-safe getters & setters protected by FreeRTOS mutex
 *   - Flash thrashing prevention (commits only when values change)
 *   - Smooth 300~500ms backlight ramp on Day/Night headlight transitions
 *   - Direct callback hooks for CAN illumination & UI switch synchronization
 */

#ifndef GT86_SETTINGS_H
#define GT86_SETTINGS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif

/* NVS Storage Constants */
#define GT86_SETTINGS_NVS_NAMESPACE     "gt86_cfg"
#define GT86_NVS_KEY_DAY_BL             "day_bl"
#define GT86_NVS_KEY_NIGHT_BL           "night_bl"
#define GT86_NVS_KEY_BLE_EN             "ble_en"
#define GT86_NVS_KEY_WIFI_EN            "wifi_en"
#define GT86_NVS_KEY_SIM_EN             "sim_en"
#define GT86_NVS_KEY_USB_EN             "usb_en"
#define GT86_NVS_KEY_TRIP_RST           "trip_rst"
#define GT86_NVS_KEY_CAR_MDL            "car_mdl"
#define GT86_NVS_KEY_DOOR_LOCK          "door_lk"
#define GT86_NVS_KEY_WIFI_OFF           "wifi_off"
#define GT86_NVS_KEY_GR_1               "gr_1"
#define GT86_NVS_KEY_GR_2               "gr_2"
#define GT86_NVS_KEY_GR_3               "gr_3"
#define GT86_NVS_KEY_GR_4               "gr_4"
#define GT86_NVS_KEY_GR_5               "gr_5"
#define GT86_NVS_KEY_GR_6               "gr_6"
#define GT86_NVS_KEY_GR_FIN             "gr_fin"
#define GT86_NVS_KEY_TR_W               "tr_w"
#define GT86_NVS_KEY_TR_AR              "tr_ar"
#define GT86_NVS_KEY_TR_RIM             "tr_rim"
#define GT86_NVS_KEY_TH_WC              "th_wc"
#define GT86_NVS_KEY_TH_WW              "th_ww"
#define GT86_NVS_KEY_TH_WD              "th_wd"
#define GT86_NVS_KEY_TH_OC              "th_oc"
#define GT86_NVS_KEY_TH_OW              "th_ow"
#define GT86_NVS_KEY_TH_OD              "th_od"
#define GT86_NVS_KEY_TH_PL              "th_pl"
#define GT86_NVS_KEY_TH_PH              "th_ph"
#define GT86_NVS_KEY_TH_FW              "th_fw"
#define GT86_NVS_KEY_TH_FD              "th_fd"
#define GT86_NVS_KEY_TH_RW              "th_rw"
#define GT86_NVS_KEY_TH_RM              "th_rm"

/* Default Values & Limits */
#define GT86_BL_DAY_DEFAULT             85
#define GT86_BL_DAY_MIN                 10
#define GT86_BL_DAY_MAX                 100

#define GT86_BL_NIGHT_DEFAULT           35
#define GT86_BL_NIGHT_MIN               5
#define GT86_BL_NIGHT_MAX               80

#define GT86_BLE_EN_DEFAULT             1
#define GT86_WIFI_EN_DEFAULT            0
#define GT86_USB_EN_DEFAULT             0
#define GT86_TRIP_RST_DEFAULT           2 /* 0=None, 1=On Ignition, 2=On Refuel */
#define GT86_CAR_MDL_DEFAULT            0 /* 0=GT86 (ZN6), 1=GR86 (ZN8) */
#define GT86_DOOR_LOCK_DEFAULT          0 /* 0=OFF, 1=ON (Speed-linked lock + Handbrake unlock) */
#define GT86_WIFI_OFF_DEFAULT           0 /* 0=OFF(never), 1=1 min, 2=5 min when disconnected */
#ifdef CONFIG_GT86_CAN_SIMULATION_MODE
#define GT86_SIM_EN_DEFAULT             1
#else
#define GT86_SIM_EN_DEFAULT             0
#endif

/* Drivetrain & Tire Defaults / Limits (AZ6 6MT + 4.10 + 215/45R17) */
#define GT86_GEAR_RATIO_1_DEFAULT       3626
#define GT86_GEAR_RATIO_2_DEFAULT       2188
#define GT86_GEAR_RATIO_3_DEFAULT       1541
#define GT86_GEAR_RATIO_4_DEFAULT       1213
#define GT86_GEAR_RATIO_5_DEFAULT       1000
#define GT86_GEAR_RATIO_6_DEFAULT       767
#define GT86_GEAR_RATIO_MIN             500
#define GT86_GEAR_RATIO_MAX             5000

#define GT86_FINAL_DRIVE_DEFAULT        4100
#define GT86_FINAL_DRIVE_MIN            2500
#define GT86_FINAL_DRIVE_MAX            5500

#define GT86_TIRE_WIDTH_DEFAULT         215
#define GT86_TIRE_WIDTH_MIN             205
#define GT86_TIRE_WIDTH_MAX             265
#define GT86_TIRE_WIDTH_STEP            10

#define GT86_TIRE_ASPECT_DEFAULT        45
#define GT86_TIRE_ASPECT_MIN            35
#define GT86_TIRE_ASPECT_MAX            60
#define GT86_TIRE_ASPECT_STEP           5

#define GT86_TIRE_RIM_DEFAULT           17
#define GT86_TIRE_RIM_MIN               16
#define GT86_TIRE_RIM_MAX               18

/* Warning & Threshold Defaults / Limits */
#define GT86_TH_WATER_COLD_DEFAULT      75
#define GT86_TH_WATER_COLD_MIN          40
#define GT86_TH_WATER_COLD_MAX          100

#define GT86_TH_WATER_WARN_DEFAULT      105
#define GT86_TH_WATER_WARN_MIN          75
#define GT86_TH_WATER_WARN_MAX          125

#define GT86_TH_WATER_DANGER_DEFAULT    110
#define GT86_TH_WATER_DANGER_MIN        80
#define GT86_TH_WATER_DANGER_MAX        135

#define GT86_TH_OIL_COLD_DEFAULT        60
#define GT86_TH_OIL_COLD_MIN            30
#define GT86_TH_OIL_COLD_MAX            95

#define GT86_TH_OIL_WARN_DEFAULT        115
#define GT86_TH_OIL_WARN_MIN            80
#define GT86_TH_OIL_WARN_MAX            135

#define GT86_TH_OIL_DANGER_DEFAULT      125
#define GT86_TH_OIL_DANGER_MIN          90
#define GT86_TH_OIL_DANGER_MAX          150

#define GT86_TH_OILP_LOW_DEFAULT        9    /* 0.9 bar (bar * 10) */
#define GT86_TH_OILP_LOW_MIN            3
#define GT86_TH_OILP_LOW_MAX            30

#define GT86_TH_OILP_HIGH_DEFAULT       55   /* 5.5 bar (bar * 10) */
#define GT86_TH_OILP_HIGH_MIN           35
#define GT86_TH_OILP_HIGH_MAX           95

#define GT86_TH_FUEL_WARN_DEFAULT       20   /* % */
#define GT86_TH_FUEL_WARN_MIN           10
#define GT86_TH_FUEL_WARN_MAX           50
#define GT86_TH_FUEL_STEP               5

#define GT86_TH_FUEL_DANGER_DEFAULT     10   /* % */
#define GT86_TH_FUEL_DANGER_MIN         5
#define GT86_TH_FUEL_DANGER_MAX         30

#define GT86_TH_RPM_WARN_DEFAULT        60   /* 6000 RPM (x100) */
#define GT86_TH_RPM_WARN_MIN            40
#define GT86_TH_RPM_WARN_MAX            87

#define GT86_TH_RPM_MAX_DEFAULT         74   /* 7400 RPM (x100) */
#define GT86_TH_RPM_MAX_MIN             65
#define GT86_TH_RPM_MAX_MAX             90

#define GT86_HEADLIGHT_FADE_MS          400  /* 400ms smooth ramp between Day & Night */

/**
 * @brief Persistent drivetrain & tire configuration (plain C, no LVGL dependency)
 */
typedef struct {
    uint16_t gear_ratio_m[6];   /* 1st..6th gear * 1000 (500..5000) */
    uint16_t final_drive_m;     /* Final drive * 1000 (2500..5500) */
    uint16_t tire_width_mm;     /* 205..265 step 10 */
    uint8_t  tire_aspect_pct;   /* 35..60 step 5 */
    uint8_t  tire_rim_in;       /* 16..18 step 1 */
} gt86_drivetrain_cfg_t;

/**
 * @brief Persistent warning & threshold configuration (plain C, no LVGL dependency)
 */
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
} gt86_thresholds_cfg_t;

/**
 * @brief Callback function type invoked when headlight/illumination state transitions
 * @param lights_on true if headlights are ON (Night mode), false if OFF (Day mode)
 * @param user_ctx User-defined context pointer
 */
typedef void (*gt86_headlight_change_cb_t)(bool lights_on, void *user_ctx);

/**
 * @brief Initialize settings subsystem from NVS
 * Opens namespace "gt86_cfg", loads saved values or writes default values if not found.
 * Thread-safe and safe to call on boot.
 * @return ESP_OK on success, or ESP-IDF error code
 */
esp_err_t gt86_settings_init(void);

/**
 * @brief Get currently configured Day mode brightness (10..100 %)
 * @return Day brightness percentage
 */
uint8_t gt86_settings_get_day_brightness(void);

/**
 * @brief Set and persist Day mode brightness to NVS
 * Clamped to 10..100 %. If value changes, commits to NVS without thrashing.
 * If currently in Day mode, immediately ramps backlight smoothly.
 * @param val New brightness (10..100 %)
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_day_brightness(uint8_t val);

/**
 * @brief Get currently configured Night mode brightness (5..80 %)
 * @return Night brightness percentage
 */
uint8_t gt86_settings_get_night_brightness(void);

/**
 * @brief Set and persist Night mode brightness to NVS
 * Clamped to 5..80 %. If value changes, commits to NVS without thrashing.
 * If currently in Night mode, immediately ramps backlight smoothly.
 * @param val New brightness (5..80 %)
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_night_brightness(uint8_t val);

/**
 * @brief Set vehicle headlight state (Day vs Night mode switch)
 * Smoothly transitions backlight brightness with a 300~500ms ramp (400ms default)
 * to prevent eye strain and cockpit glare.
 * Triggers any registered headlight transition callbacks.
 * @param lights_on true if vehicle headlights / clearance lights are active
 */
void gt86_settings_set_headlight_state(bool lights_on);

/**
 * @brief Check if system is currently in Night Mode (Headlights ON)
 * @return true if Night mode active, false if Day mode active
 */
bool gt86_settings_is_night_mode(void);

/**
 * @brief Get active target brightness based on current Day/Night mode
 * @return Current target brightness percentage (Day BL or Night BL)
 */
uint8_t gt86_settings_get_current_brightness(void);

/**
 * @brief Get BLE Telemetry enable state
 * @return 1 if enabled, 0 if disabled
 */
uint8_t gt86_settings_get_ble_enabled(void);

/**
 * @brief Set and persist BLE Telemetry enable state
 * @param val 1 to enable, 0 to disable
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_ble_enabled(uint8_t val);

/**
 * @brief Get WiFi enable state
 * @return 1 if enabled, 0 if disabled
 */
uint8_t gt86_settings_get_wifi_enabled(void);

/**
 * @brief Set and persist WiFi enable state
 * @param val 1 to enable, 0 to disable
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_wifi_enabled(uint8_t val);

/**
 * @brief Get CAN Simulator (Demo Mode) enable state
 * @return 1 if enabled, 0 if disabled
 */
uint8_t gt86_settings_get_sim_enabled(void);

/**
 * @brief Set and persist CAN Simulator (Demo Mode) enable state
 * @param val 1 to enable, 0 to disable
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_sim_enabled(uint8_t val);

/**
 * @brief Get USB Flash Mode enable state (GPIO 19/20 routed to USB instead of CAN)
 * @return 1 if USB Flash mode enabled, 0 if CAN mode active
 */
uint8_t gt86_settings_get_usb_enabled(void);

/**
 * @brief Set and persist USB Flash Mode enable state
 * @param val 1 for USB/Flash mode (COM7 active), 0 for CAN bus mode
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_usb_enabled(uint8_t val);

/**
 * @brief Get Trip A auto-reset mode (0=None, 1=On Ignition, 2=On Refuel)
 */
uint8_t gt86_settings_get_trip_auto_reset(void);

/**
 * @brief Set and persist Trip A auto-reset mode (0=None, 1=On Ignition, 2=On Refuel)
 */
esp_err_t gt86_settings_set_trip_auto_reset(uint8_t mode);

/**
 * @brief Get configured vehicle model profile (0=GT86 ZN6, 1=GR86 ZN8)
 * @return Vehicle model index (0 or 1)
 */
uint8_t gt86_settings_get_car_model(void);

/**
 * @brief Set and persist vehicle model profile to NVS (0=GT86 ZN6, 1=GR86 ZN8)
 * Clamped to 0..1, thread-safe, skips NVS write if unchanged.
 * @param model Vehicle model index (0=GT86, 1=GR86)
 * @return ESP_OK on success
 */
esp_err_t gt86_settings_set_car_model(uint8_t model);

/**
 * @brief Get speed-linked auto door lock & handbrake unlock enable (0=OFF, 1=ON)
 */
uint8_t gt86_settings_get_auto_door_lock(void);

/**
 * @brief Set and persist speed-linked auto door lock & handbrake unlock enable
 */
esp_err_t gt86_settings_set_auto_door_lock(uint8_t enable);

uint8_t   gt86_settings_get_wifi_auto_off(void);
esp_err_t gt86_settings_set_wifi_auto_off(uint8_t mode);

/**
 * @brief Get current drivetrain & tire configuration (thread-safe)
 * @param out_cfg Output struct populated with clamped/validated parameters
 */
void gt86_settings_get_drivetrain(gt86_drivetrain_cfg_t *out_cfg);

/**
 * @brief Set and persist drivetrain & tire configuration to NVS (thread-safe)
 * Clamps/snaps out-of-range inputs and skips NVS write if unchanged.
 * @param cfg New drivetrain & tire configuration
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if cfg is NULL, or NVS error
 */
esp_err_t gt86_settings_set_drivetrain(const gt86_drivetrain_cfg_t *cfg);

/**
 * @brief Get current warning & threshold configuration (thread-safe)
 * @param out_cfg Output struct populated with clamped/validated parameters
 */
void gt86_settings_get_thresholds(gt86_thresholds_cfg_t *out_cfg);

/**
 * @brief Set and persist warning & threshold configuration to NVS (thread-safe)
 * Clamps/snaps out-of-range inputs, enforces ordering invariants, and skips NVS write if unchanged.
 * @param cfg New warning & threshold configuration
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if cfg is NULL, or NVS error
 */
esp_err_t gt86_settings_set_thresholds(const gt86_thresholds_cfg_t *cfg);

/**
 * @brief Coalesce and commit any dirty settings to NVS after a 300 ms debounce.
 *        Call periodically from a low-priority Core 0 task (never from Core 1 LVGL).
 */
void gt86_settings_flush_pending_nvs(void);

/**
 * @brief Immediately commit any dirty settings to NVS (bypasses 300 ms debounce).
 *        Intended for Core 0 pre-reboot flush (e.g. before esp_restart()).
 */
void gt86_settings_flush_pending_nvs_now(void);

/**
 * @brief Register callback for headlight / night mode transitions
 * Allows UI widgets and external peripherals to sync immediately with headlight changes.
 * @param cb Callback function
 * @param user_ctx User context pointer
 * @return ESP_OK on success, or ESP_ERR_NO_MEM if callback list full
 */
esp_err_t gt86_settings_register_headlight_cb(gt86_headlight_change_cb_t cb, void *user_ctx);

#ifdef __cplusplus
}
#endif

#endif /* GT86_SETTINGS_H */
