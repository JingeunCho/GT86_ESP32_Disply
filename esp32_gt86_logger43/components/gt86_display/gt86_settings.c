/**
 * @file gt86_settings.c
 * @brief Persistent Non-Volatile Storage (NVS) & Dual-Mode Backlight Configuration Implementation
 * NVS Namespace: "gt86_cfg"
 */

#include "gt86_settings.h"
#include "gt86_display.h"
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "nvs.h"

static const char *TAG = "GT86_CFG";

#define GT86_DRIVETRAIN_DEFAULTS_INIT {                                         \
    .gear_ratio_m = {                                                           \
        GT86_GEAR_RATIO_1_DEFAULT, GT86_GEAR_RATIO_2_DEFAULT,                   \
        GT86_GEAR_RATIO_3_DEFAULT, GT86_GEAR_RATIO_4_DEFAULT,                   \
        GT86_GEAR_RATIO_5_DEFAULT, GT86_GEAR_RATIO_6_DEFAULT,                   \
    },                                                                          \
    .final_drive_m   = GT86_FINAL_DRIVE_DEFAULT,                                \
    .tire_width_mm   = GT86_TIRE_WIDTH_DEFAULT,                                 \
    .tire_aspect_pct = GT86_TIRE_ASPECT_DEFAULT,                                \
    .tire_rim_in     = GT86_TIRE_RIM_DEFAULT,                                   \
}

/* Thread-safe state variables */
static SemaphoreHandle_t s_settings_mutex  = NULL;
static SemaphoreHandle_t s_nvs_flush_mutex = NULL;
static uint8_t s_day_brightness   = GT86_BL_DAY_DEFAULT;
static uint8_t s_night_brightness = GT86_BL_NIGHT_DEFAULT;
static uint8_t s_ble_enabled      = GT86_BLE_EN_DEFAULT;
static uint8_t s_wifi_enabled     = GT86_WIFI_EN_DEFAULT;
static uint8_t s_sim_enabled      = GT86_SIM_EN_DEFAULT;
static uint8_t s_usb_enabled      = GT86_USB_EN_DEFAULT;
static uint8_t s_trip_auto_reset  = GT86_TRIP_RST_DEFAULT;
static uint8_t s_car_model        = GT86_CAR_MDL_DEFAULT;
static uint8_t s_auto_door_lock   = GT86_DOOR_LOCK_DEFAULT;
static uint8_t s_wifi_auto_off    = GT86_WIFI_OFF_DEFAULT;
static bool    s_is_night_mode    = false;
static bool    s_initialized      = false;
static gt86_drivetrain_cfg_t s_drivetrain_cfg = GT86_DRIVETRAIN_DEFAULTS_INIT;

/* Deferred NVS commit dirty bitmask & debounce timestamp (flushed on Core 0) */
#define CFG_DIRTY_DAY_BL      (1U << 0)
#define CFG_DIRTY_NIGHT_BL    (1U << 1)
#define CFG_DIRTY_BLE_EN      (1U << 2)
#define CFG_DIRTY_WIFI_EN     (1U << 3)
#define CFG_DIRTY_SIM_EN      (1U << 4)
#define CFG_DIRTY_USB_EN      (1U << 5)
#define CFG_DIRTY_TRIP_RST    (1U << 6)
#define CFG_DIRTY_CAR_MDL     (1U << 7)
#define CFG_DIRTY_DOOR_LOCK   (1U << 8)
#define CFG_DIRTY_WIFI_OFF    (1U << 9)
#define CFG_DIRTY_DRIVETRAIN  (1U << 10)
#define CFG_DIRTY_THRESHOLDS  (1U << 11)
#define CFG_NVS_DEBOUNCE_MS   300LL

static volatile uint32_t s_nvs_dirty_mask = 0;
static volatile int64_t  s_nvs_dirty_ms   = 0;

static inline void mark_nvs_dirty(uint32_t bits)
{
    __atomic_store_n(&s_nvs_dirty_ms, esp_timer_get_time() / 1000LL, __ATOMIC_RELEASE);
    __atomic_fetch_or(&s_nvs_dirty_mask, bits, __ATOMIC_ACQ_REL);
}

#define GT86_THRESHOLDS_DEFAULTS_INIT {                                         \
    .water_cold_c    = GT86_TH_WATER_COLD_DEFAULT,                              \
    .water_warn_c    = GT86_TH_WATER_WARN_DEFAULT,                              \
    .water_danger_c  = GT86_TH_WATER_DANGER_DEFAULT,                            \
    .oil_cold_c      = GT86_TH_OIL_COLD_DEFAULT,                                \
    .oil_warn_c      = GT86_TH_OIL_WARN_DEFAULT,                                \
    .oil_danger_c    = GT86_TH_OIL_DANGER_DEFAULT,                              \
    .oilp_low_x10    = GT86_TH_OILP_LOW_DEFAULT,                                \
    .oilp_high_x10   = GT86_TH_OILP_HIGH_DEFAULT,                               \
    .fuel_warn_pct   = GT86_TH_FUEL_WARN_DEFAULT,                               \
    .fuel_danger_pct = GT86_TH_FUEL_DANGER_DEFAULT,                             \
    .rpm_warn_x100   = GT86_TH_RPM_WARN_DEFAULT,                                \
    .rpm_max_x100    = GT86_TH_RPM_MAX_DEFAULT,                                 \
}
static gt86_thresholds_cfg_t s_thresholds_cfg = GT86_THRESHOLDS_DEFAULTS_INIT;
static const gt86_thresholds_cfg_t s_thresholds_default = GT86_THRESHOLDS_DEFAULTS_INIT;

typedef struct {
    const char *key;
    size_t offset;
    uint8_t def_val;
    uint8_t min_val;
    uint8_t max_val;
    uint8_t step;
} threshold_nvs_spec_t;

static const threshold_nvs_spec_t s_threshold_specs[12] = {
    { GT86_NVS_KEY_TH_WC, offsetof(gt86_thresholds_cfg_t, water_cold_c),    GT86_TH_WATER_COLD_DEFAULT,   GT86_TH_WATER_COLD_MIN,   GT86_TH_WATER_COLD_MAX,   1 },
    { GT86_NVS_KEY_TH_WW, offsetof(gt86_thresholds_cfg_t, water_warn_c),    GT86_TH_WATER_WARN_DEFAULT,   GT86_TH_WATER_WARN_MIN,   GT86_TH_WATER_WARN_MAX,   1 },
    { GT86_NVS_KEY_TH_WD, offsetof(gt86_thresholds_cfg_t, water_danger_c),  GT86_TH_WATER_DANGER_DEFAULT, GT86_TH_WATER_DANGER_MIN, GT86_TH_WATER_DANGER_MAX, 1 },
    { GT86_NVS_KEY_TH_OC, offsetof(gt86_thresholds_cfg_t, oil_cold_c),      GT86_TH_OIL_COLD_DEFAULT,     GT86_TH_OIL_COLD_MIN,     GT86_TH_OIL_COLD_MAX,     1 },
    { GT86_NVS_KEY_TH_OW, offsetof(gt86_thresholds_cfg_t, oil_warn_c),      GT86_TH_OIL_WARN_DEFAULT,     GT86_TH_OIL_WARN_MIN,     GT86_TH_OIL_WARN_MAX,     1 },
    { GT86_NVS_KEY_TH_OD, offsetof(gt86_thresholds_cfg_t, oil_danger_c),    GT86_TH_OIL_DANGER_DEFAULT,   GT86_TH_OIL_DANGER_MIN,   GT86_TH_OIL_DANGER_MAX,   1 },
    { GT86_NVS_KEY_TH_PL, offsetof(gt86_thresholds_cfg_t, oilp_low_x10),    GT86_TH_OILP_LOW_DEFAULT,     GT86_TH_OILP_LOW_MIN,     GT86_TH_OILP_LOW_MAX,     1 },
    { GT86_NVS_KEY_TH_PH, offsetof(gt86_thresholds_cfg_t, oilp_high_x10),   GT86_TH_OILP_HIGH_DEFAULT,    GT86_TH_OILP_HIGH_MIN,    GT86_TH_OILP_HIGH_MAX,    1 },
    { GT86_NVS_KEY_TH_FW, offsetof(gt86_thresholds_cfg_t, fuel_warn_pct),   GT86_TH_FUEL_WARN_DEFAULT,    GT86_TH_FUEL_WARN_MIN,    GT86_TH_FUEL_WARN_MAX,    GT86_TH_FUEL_STEP },
    { GT86_NVS_KEY_TH_FD, offsetof(gt86_thresholds_cfg_t, fuel_danger_pct), GT86_TH_FUEL_DANGER_DEFAULT,  GT86_TH_FUEL_DANGER_MIN,  GT86_TH_FUEL_DANGER_MAX,  GT86_TH_FUEL_STEP },
    { GT86_NVS_KEY_TH_RW, offsetof(gt86_thresholds_cfg_t, rpm_warn_x100),   GT86_TH_RPM_WARN_DEFAULT,     GT86_TH_RPM_WARN_MIN,     GT86_TH_RPM_WARN_MAX,     1 },
    { GT86_NVS_KEY_TH_RM, offsetof(gt86_thresholds_cfg_t, rpm_max_x100),    GT86_TH_RPM_MAX_DEFAULT,      GT86_TH_RPM_MAX_MIN,      GT86_TH_RPM_MAX_MAX,      1 },
};

static const char *const s_gear_nvs_keys[6] = {
    GT86_NVS_KEY_GR_1, GT86_NVS_KEY_GR_2, GT86_NVS_KEY_GR_3,
    GT86_NVS_KEY_GR_4, GT86_NVS_KEY_GR_5, GT86_NVS_KEY_GR_6,
};
static const gt86_drivetrain_cfg_t s_drivetrain_default = GT86_DRIVETRAIN_DEFAULTS_INIT;

static uint16_t clamp_snap_u16(uint16_t val, uint16_t lo, uint16_t hi, uint16_t step)
{
    if (val < lo) val = lo;
    if (val > hi) val = hi;
    if (step > 1) {
        val = (uint16_t)(lo + ((val - lo + step / 2) / step) * step);
        if (val > hi) val = hi;
    }
    return val;
}

static void sanitize_drivetrain_cfg(gt86_drivetrain_cfg_t *cfg)
{
    for (int i = 0; i < 6; i++) {
        cfg->gear_ratio_m[i] = clamp_snap_u16(cfg->gear_ratio_m[i],
                                              GT86_GEAR_RATIO_MIN, GT86_GEAR_RATIO_MAX, 1);
    }
    cfg->final_drive_m   = clamp_snap_u16(cfg->final_drive_m,
                                          GT86_FINAL_DRIVE_MIN, GT86_FINAL_DRIVE_MAX, 1);
    cfg->tire_width_mm   = clamp_snap_u16(cfg->tire_width_mm,
                                          GT86_TIRE_WIDTH_MIN, GT86_TIRE_WIDTH_MAX, GT86_TIRE_WIDTH_STEP);
    cfg->tire_aspect_pct = (uint8_t)clamp_snap_u16(cfg->tire_aspect_pct,
                                                   GT86_TIRE_ASPECT_MIN, GT86_TIRE_ASPECT_MAX, GT86_TIRE_ASPECT_STEP);
    cfg->tire_rim_in     = (uint8_t)clamp_snap_u16(cfg->tire_rim_in,
                                                   GT86_TIRE_RIM_MIN, GT86_TIRE_RIM_MAX, 1);
}

static void sanitize_thresholds_cfg(gt86_thresholds_cfg_t *cfg)
{
    for (size_t i = 0; i < sizeof(s_threshold_specs) / sizeof(s_threshold_specs[0]); i++) {
        uint8_t *field = (uint8_t *)cfg + s_threshold_specs[i].offset;
        *field = (uint8_t)clamp_snap_u16(*field,
                                         s_threshold_specs[i].min_val,
                                         s_threshold_specs[i].max_val,
                                         s_threshold_specs[i].step);
    }

    if (cfg->water_warn_c <= cfg->water_cold_c) {
        cfg->water_warn_c = (uint8_t)(cfg->water_cold_c + 1);
    }
    if (cfg->water_danger_c <= cfg->water_warn_c) {
        cfg->water_danger_c = (uint8_t)(cfg->water_warn_c + 1);
    }

    if (cfg->oil_warn_c <= cfg->oil_cold_c) {
        cfg->oil_warn_c = (uint8_t)(cfg->oil_cold_c + 1);
    }
    if (cfg->oil_danger_c <= cfg->oil_warn_c) {
        cfg->oil_danger_c = (uint8_t)(cfg->oil_warn_c + 1);
    }

    if (cfg->oilp_high_x10 < (uint8_t)(cfg->oilp_low_x10 + 5)) {
        cfg->oilp_high_x10 = (uint8_t)(cfg->oilp_low_x10 + 5);
    }

    if (cfg->fuel_warn_pct < (uint8_t)(cfg->fuel_danger_pct + 5)) {
        cfg->fuel_warn_pct = (uint8_t)(cfg->fuel_danger_pct + 5);
    }

    if (cfg->rpm_warn_x100 > (uint8_t)(cfg->rpm_max_x100 - 3)) {
        cfg->rpm_warn_x100 = (uint8_t)(cfg->rpm_max_x100 - 3);
    }
}

static uint16_t nvs_load_u16_range(nvs_handle_t h, const char *key, uint16_t def_val,
                                   uint16_t lo, uint16_t hi, uint16_t step, bool *dirty)
{
    uint16_t val = def_val;
    esp_err_t err = nvs_get_u16(h, key, &val);
    if (err != ESP_OK || val < lo || val > hi || (step > 1 && ((val - lo) % step) != 0)) {
        val = def_val;
        nvs_set_u16(h, key, val);
        *dirty = true;
    }
    return val;
}

static uint8_t nvs_load_u8_range(nvs_handle_t h, const char *key, uint8_t def_val,
                                 uint8_t lo, uint8_t hi, uint8_t step, bool *dirty)
{
    uint8_t val = def_val;
    esp_err_t err = nvs_get_u8(h, key, &val);
    if (err != ESP_OK || val < lo || val > hi || (step > 1 && ((val - lo) % step) != 0)) {
        val = def_val;
        nvs_set_u8(h, key, val);
        *dirty = true;
    }
    return val;
}

/* Headlight Transition Callbacks */
#define MAX_HEADLIGHT_CALLBACKS 4
typedef struct {
    gt86_headlight_change_cb_t cb;
    void *user_ctx;
} headlight_cb_entry_t;

static headlight_cb_entry_t s_headlight_cbs[MAX_HEADLIGHT_CALLBACKS];
static uint8_t s_num_headlight_cbs = 0;

static void notify_headlight_subscribers(bool lights_on)
{
    for (uint8_t i = 0; i < s_num_headlight_cbs; i++) {
        if (s_headlight_cbs[i].cb) {
            s_headlight_cbs[i].cb(lights_on, s_headlight_cbs[i].user_ctx);
        }
    }
}

esp_err_t gt86_settings_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    if (!s_settings_mutex) {
        s_settings_mutex = xSemaphoreCreateMutex();
        if (!s_settings_mutex) {
            ESP_LOGE(TAG, "Failed to allocate settings mutex");
            return ESP_ERR_NO_MEM;
        }
    }
    if (!s_nvs_flush_mutex) {
        s_nvs_flush_mutex = xSemaphoreCreateMutex();
        if (!s_nvs_flush_mutex) {
            ESP_LOGE(TAG, "Failed to allocate NVS flush mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(GT86_SETTINGS_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS namespace '%s': %s", GT86_SETTINGS_NVS_NAMESPACE, esp_err_to_name(err));
        return err;
    }

    bool need_commit = false;

    /* 1. Day Mode Backlight Brightness (default: 85, range: 10..100) */
    uint8_t day_val = GT86_BL_DAY_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_DAY_BL, &day_val);
    if (err != ESP_OK || day_val < GT86_BL_DAY_MIN || day_val > GT86_BL_DAY_MAX) {
        day_val = GT86_BL_DAY_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_DAY_BL, day_val);
        need_commit = true;
    }

    /* 2. Night Mode Backlight Brightness (default: 35, range: 5..80) */
    uint8_t night_val = GT86_BL_NIGHT_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_NIGHT_BL, &night_val);
    if (err != ESP_OK || night_val < GT86_BL_NIGHT_MIN || night_val > GT86_BL_NIGHT_MAX) {
        night_val = GT86_BL_NIGHT_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_NIGHT_BL, night_val);
        need_commit = true;
    }

    /* 3. BLE Telemetry Service Enable (default: 1, range: 0..1) */
    uint8_t ble_val = GT86_BLE_EN_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_BLE_EN, &ble_val);
    if (err != ESP_OK || ble_val > 1) {
        ble_val = GT86_BLE_EN_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_BLE_EN, ble_val);
        need_commit = true;
    }

    /* 4. WiFi Connectivity Enable (default: 0, range: 0..1) */
    uint8_t wifi_val = GT86_WIFI_EN_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_WIFI_EN, &wifi_val);
    if (err != ESP_OK || wifi_val > 1) {
        wifi_val = GT86_WIFI_EN_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_WIFI_EN, wifi_val);
        need_commit = true;
    }

    /* Enforce BLE / Wi-Fi mutual exclusivity (prefer Wi-Fi if both set) */
    if (wifi_val && ble_val) {
        ble_val = 0;
        nvs_set_u8(handle, GT86_NVS_KEY_BLE_EN, ble_val);
        need_commit = true;
    }

    /* 5. CAN Simulator (Demo Mode) Enable (default: GT86_SIM_EN_DEFAULT, range: 0..1) */
    uint8_t sim_val = GT86_SIM_EN_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_SIM_EN, &sim_val);
    if (err != ESP_OK || sim_val > 1) {
        sim_val = GT86_SIM_EN_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_SIM_EN, sim_val);
        need_commit = true;
    }

    /* 5b. USB Flash Mode Enable (default: 0 = CAN mode, 1 = USB COM7 flash mode) */
    uint8_t usb_val = GT86_USB_EN_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_USB_EN, &usb_val);
    if (err != ESP_OK || usb_val > 1) {
        usb_val = GT86_USB_EN_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_USB_EN, usb_val);
        need_commit = true;
    }

    /* 5c. Trip A Auto-Reset Mode (0=None, 1=On Ignition, 2=On Refuel) */
    uint8_t trip_rst_val = GT86_TRIP_RST_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_TRIP_RST, &trip_rst_val);
    if (err != ESP_OK || trip_rst_val > 2) {
        trip_rst_val = GT86_TRIP_RST_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_TRIP_RST, trip_rst_val);
        need_commit = true;
    }

    /* 5d. Vehicle Model Profile (0=GT86 ZN6, 1=GR86 ZN8) */
    uint8_t car_mdl_val = GT86_CAR_MDL_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_CAR_MDL, &car_mdl_val);
    if (err != ESP_OK || car_mdl_val > 1) {
        car_mdl_val = GT86_CAR_MDL_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_CAR_MDL, car_mdl_val);
        need_commit = true;
    }

    /* 5e. Speed-Linked Auto Door Lock & Handbrake Unlock (0=OFF, 1=ON) */
    uint8_t door_lk_val = GT86_DOOR_LOCK_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_DOOR_LOCK, &door_lk_val);
    if (err != ESP_OK || door_lk_val > 1) {
        door_lk_val = GT86_DOOR_LOCK_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_DOOR_LOCK, door_lk_val);
        need_commit = true;
    }

    /* 5f. Wi-Fi Auto-Off Timeout when Disconnected (0=OFF, 1=1min, 2=5min) */
    uint8_t wifi_off_val = GT86_WIFI_OFF_DEFAULT;
    err = nvs_get_u8(handle, GT86_NVS_KEY_WIFI_OFF, &wifi_off_val);
    if (err != ESP_OK || wifi_off_val > 2) {
        wifi_off_val = GT86_WIFI_OFF_DEFAULT;
        nvs_set_u8(handle, GT86_NVS_KEY_WIFI_OFF, wifi_off_val);
        need_commit = true;
    }

    /* 6. Drivetrain & Tire Ratios (10 keys) */
    gt86_drivetrain_cfg_t dt_val;
    for (int i = 0; i < 6; i++) {
        dt_val.gear_ratio_m[i] = nvs_load_u16_range(handle, s_gear_nvs_keys[i],
                                                    s_drivetrain_default.gear_ratio_m[i],
                                                    GT86_GEAR_RATIO_MIN, GT86_GEAR_RATIO_MAX, 1,
                                                    &need_commit);
    }
    dt_val.final_drive_m = nvs_load_u16_range(handle, GT86_NVS_KEY_GR_FIN,
                                              s_drivetrain_default.final_drive_m,
                                              GT86_FINAL_DRIVE_MIN, GT86_FINAL_DRIVE_MAX, 1,
                                              &need_commit);
    dt_val.tire_width_mm = nvs_load_u16_range(handle, GT86_NVS_KEY_TR_W,
                                              s_drivetrain_default.tire_width_mm,
                                              GT86_TIRE_WIDTH_MIN, GT86_TIRE_WIDTH_MAX, GT86_TIRE_WIDTH_STEP,
                                              &need_commit);
    dt_val.tire_aspect_pct = nvs_load_u8_range(handle, GT86_NVS_KEY_TR_AR,
                                               s_drivetrain_default.tire_aspect_pct,
                                               GT86_TIRE_ASPECT_MIN, GT86_TIRE_ASPECT_MAX, GT86_TIRE_ASPECT_STEP,
                                               &need_commit);
    dt_val.tire_rim_in = nvs_load_u8_range(handle, GT86_NVS_KEY_TR_RIM,
                                           s_drivetrain_default.tire_rim_in,
                                           GT86_TIRE_RIM_MIN, GT86_TIRE_RIM_MAX, 1,
                                           &need_commit);

    /* 7. Warning & Threshold Settings (10 keys) */
    gt86_thresholds_cfg_t th_val;
    for (size_t i = 0; i < sizeof(s_threshold_specs) / sizeof(s_threshold_specs[0]); i++) {
        uint8_t *field = (uint8_t *)&th_val + s_threshold_specs[i].offset;
        *field = nvs_load_u8_range(handle,
                                   s_threshold_specs[i].key,
                                   s_threshold_specs[i].def_val,
                                   s_threshold_specs[i].min_val,
                                   s_threshold_specs[i].max_val,
                                   s_threshold_specs[i].step,
                                   &need_commit);
    }
    gt86_thresholds_cfg_t th_clean = th_val;
    sanitize_thresholds_cfg(&th_clean);
    if (memcmp(&th_clean, &th_val, sizeof(th_val)) != 0) {
        th_val = th_clean;
        for (size_t i = 0; i < sizeof(s_threshold_specs) / sizeof(s_threshold_specs[0]); i++) {
            uint8_t v = *((const uint8_t *)&th_val + s_threshold_specs[i].offset);
            nvs_set_u8(handle, s_threshold_specs[i].key, v);
        }
        need_commit = true;
    }

    if (need_commit) {
        nvs_commit(handle);
        ESP_LOGI(TAG, "Initialized default parameters in NVS namespace '%s'", GT86_SETTINGS_NVS_NAMESPACE);
    }
    nvs_close(handle);

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    s_day_brightness   = day_val;
    s_night_brightness = night_val;
    s_ble_enabled      = ble_val;
    s_wifi_enabled     = wifi_val;
    s_sim_enabled      = sim_val;
    s_usb_enabled      = usb_val;
    s_trip_auto_reset  = trip_rst_val;
    s_car_model        = car_mdl_val;
    s_auto_door_lock   = door_lk_val;
    s_wifi_auto_off    = wifi_off_val;
    s_drivetrain_cfg   = dt_val;
    s_thresholds_cfg   = th_val;
    s_is_night_mode    = false; /* Always default to Day Mode at boot */
    s_initialized      = true;
    xSemaphoreGive(s_settings_mutex);

    ESP_LOGI(TAG, "Config loaded: Day BL=%d%%, Night BL=%d%%, BLE=%d, WiFi=%d, Sim=%d, FD=%.3f, Tire=%u/%uR%u",
             day_val, night_val, ble_val, wifi_val, sim_val,
             dt_val.final_drive_m / 1000.0f, dt_val.tire_width_mm,
             dt_val.tire_aspect_pct, dt_val.tire_rim_in);

    return ESP_OK;
}

uint8_t gt86_settings_get_day_brightness(void)
{
    uint8_t val = GT86_BL_DAY_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_day_brightness;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_day_brightness(uint8_t val)
{
    /* Clamp to valid day brightness range */
    if (val < GT86_BL_DAY_MIN) val = GT86_BL_DAY_MIN;
    if (val > GT86_BL_DAY_MAX) val = GT86_BL_DAY_MAX;

    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);

    /* Anti-flash-thrashing: check if value actually changed */
    if (s_day_brightness == val) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    /* Update RAM shadow immediately and defer NVS commit to Core 0 */
    s_day_brightness = val;
    bool should_apply = !s_is_night_mode;
    mark_nvs_dirty(CFG_DIRTY_DAY_BL);
    xSemaphoreGive(s_settings_mutex);

    /* If currently in Day mode, immediately ramp backlight to new setting */
    if (should_apply) {
        gt86_display_set_backlight_fade(val, 300);
    }

    return ESP_OK;
}

uint8_t gt86_settings_get_night_brightness(void)
{
    uint8_t val = GT86_BL_NIGHT_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_night_brightness;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_night_brightness(uint8_t val)
{
    /* Clamp to valid night brightness range */
    if (val < GT86_BL_NIGHT_MIN) val = GT86_BL_NIGHT_MIN;
    if (val > GT86_BL_NIGHT_MAX) val = GT86_BL_NIGHT_MAX;

    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);

    /* Anti-flash-thrashing: check if value actually changed */
    if (s_night_brightness == val) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    /* Update RAM shadow immediately and defer NVS commit to Core 0 */
    s_night_brightness = val;
    bool should_apply = s_is_night_mode;
    mark_nvs_dirty(CFG_DIRTY_NIGHT_BL);
    xSemaphoreGive(s_settings_mutex);

    /* If currently in Night mode, immediately ramp backlight to new setting */
    if (should_apply) {
        gt86_display_set_backlight_fade(val, 300);
    }

    return ESP_OK;
}

void gt86_settings_set_headlight_state(bool lights_on)
{
    if (!s_settings_mutex) return;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);

    if (s_is_night_mode == lights_on) {
        /* No state change: prevent unnecessary backlight ramps & UI jitter */
        xSemaphoreGive(s_settings_mutex);
        return;
    }

    s_is_night_mode = lights_on;
    uint8_t target_brightness = lights_on ? s_night_brightness : s_day_brightness;
    xSemaphoreGive(s_settings_mutex);

    ESP_LOGI(TAG, "Headlight transition: %s -> Night Mode: %s, fading backlight to %d%% (%d ms)",
             lights_on ? "ON" : "OFF",
             lights_on ? "ACTIVE" : "INACTIVE",
             target_brightness,
             GT86_HEADLIGHT_FADE_MS);

    /* Smooth 300~500ms backlight transition to prevent cockpit glare / dark shock */
    gt86_display_set_backlight_fade(target_brightness, GT86_HEADLIGHT_FADE_MS);

    /* Notify UI and external subscribers */
    notify_headlight_subscribers(lights_on);
}

bool gt86_settings_is_night_mode(void)
{
    bool mode = false;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        mode = s_is_night_mode;
        xSemaphoreGive(s_settings_mutex);
    }
    return mode;
}

uint8_t gt86_settings_get_current_brightness(void)
{
    uint8_t br = GT86_BL_DAY_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        br = s_is_night_mode ? s_night_brightness : s_day_brightness;
        xSemaphoreGive(s_settings_mutex);
    }
    return br;
}

uint8_t gt86_settings_get_ble_enabled(void)
{
    uint8_t val = GT86_BLE_EN_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_ble_enabled;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_ble_enabled(uint8_t val)
{
    val = (val != 0) ? 1 : 0;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    bool clear_wifi = (val != 0) && (s_wifi_enabled != 0);
    if (s_ble_enabled == val && !clear_wifi) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    uint32_t dirty = 0;
    if (s_ble_enabled != val) {
        s_ble_enabled = val;
        dirty |= CFG_DIRTY_BLE_EN;
    }
    if (clear_wifi) {
        s_wifi_enabled = 0;
        dirty |= CFG_DIRTY_WIFI_EN;
    }
    if (dirty != 0U) {
        mark_nvs_dirty(dirty);
    }
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_wifi_enabled(void)
{
    uint8_t val = GT86_WIFI_EN_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_wifi_enabled;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_wifi_enabled(uint8_t val)
{
    val = (val != 0) ? 1 : 0;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    bool clear_ble = (val != 0) && (s_ble_enabled != 0);
    if (s_wifi_enabled == val && !clear_ble) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    uint32_t dirty = 0;
    if (s_wifi_enabled != val) {
        s_wifi_enabled = val;
        dirty |= CFG_DIRTY_WIFI_EN;
    }
    if (clear_ble) {
        s_ble_enabled = 0;
        dirty |= CFG_DIRTY_BLE_EN;
    }
    if (dirty != 0U) {
        mark_nvs_dirty(dirty);
    }
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_sim_enabled(void)
{
    uint8_t val = GT86_SIM_EN_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_sim_enabled;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_sim_enabled(uint8_t val)
{
    val = (val != 0) ? 1 : 0;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (s_sim_enabled == val) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    s_sim_enabled = val;
    mark_nvs_dirty(CFG_DIRTY_SIM_EN);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_usb_enabled(void)
{
    uint8_t val = GT86_USB_EN_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_usb_enabled;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_usb_enabled(uint8_t val)
{
    val = (val != 0) ? 1 : 0;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (s_usb_enabled == val) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    s_usb_enabled = val;
    mark_nvs_dirty(CFG_DIRTY_USB_EN);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_trip_auto_reset(void)
{
    uint8_t val = GT86_TRIP_RST_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_trip_auto_reset;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_trip_auto_reset(uint8_t mode)
{
    if (mode > 2) mode = 2;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (s_trip_auto_reset == mode) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    s_trip_auto_reset = mode;
    mark_nvs_dirty(CFG_DIRTY_TRIP_RST);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_car_model(void)
{
    uint8_t val = GT86_CAR_MDL_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_car_model;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_car_model(uint8_t model)
{
    if (model > 1) model = 1;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (s_car_model == model) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    s_car_model = model;
    mark_nvs_dirty(CFG_DIRTY_CAR_MDL);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_auto_door_lock(void)
{
    uint8_t val = GT86_DOOR_LOCK_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_auto_door_lock;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_auto_door_lock(uint8_t enable)
{
    enable = (enable != 0) ? 1 : 0;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (s_auto_door_lock == enable) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    s_auto_door_lock = enable;
    mark_nvs_dirty(CFG_DIRTY_DOOR_LOCK);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

uint8_t gt86_settings_get_wifi_auto_off(void)
{
    uint8_t val = GT86_WIFI_OFF_DEFAULT;
    if (s_settings_mutex && xSemaphoreTake(s_settings_mutex, portMAX_DELAY) == pdTRUE) {
        val = s_wifi_auto_off;
        xSemaphoreGive(s_settings_mutex);
    }
    return val;
}

esp_err_t gt86_settings_set_wifi_auto_off(uint8_t mode)
{
    if (mode > 2U) mode = 0U;
    if (!s_settings_mutex) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (s_wifi_auto_off == mode) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK;
    }

    s_wifi_auto_off = mode;
    mark_nvs_dirty(CFG_DIRTY_WIFI_OFF);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

void gt86_settings_get_drivetrain(gt86_drivetrain_cfg_t *out_cfg)
{
    if (!out_cfg) return;
    if (!s_initialized || !s_settings_mutex) {
        *out_cfg = s_drivetrain_default;
        return;
    }
    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    *out_cfg = s_drivetrain_cfg;
    xSemaphoreGive(s_settings_mutex);
}

esp_err_t gt86_settings_set_drivetrain(const gt86_drivetrain_cfg_t *cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    if (!s_initialized || !s_settings_mutex) return ESP_ERR_INVALID_STATE;

    gt86_drivetrain_cfg_t next = *cfg;
    sanitize_drivetrain_cfg(&next);

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (memcmp(&next, &s_drivetrain_cfg, sizeof(next)) == 0) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK; /* Skip redundant flash write */
    }

    s_drivetrain_cfg = next;
    mark_nvs_dirty(CFG_DIRTY_DRIVETRAIN);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

void gt86_settings_get_thresholds(gt86_thresholds_cfg_t *out_cfg)
{
    if (!out_cfg) return;
    if (!s_initialized || !s_settings_mutex) {
        *out_cfg = s_thresholds_default;
        return;
    }
    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    *out_cfg = s_thresholds_cfg;
    xSemaphoreGive(s_settings_mutex);
}

esp_err_t gt86_settings_set_thresholds(const gt86_thresholds_cfg_t *cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    if (!s_initialized || !s_settings_mutex) return ESP_ERR_INVALID_STATE;

    gt86_thresholds_cfg_t next = *cfg;
    sanitize_thresholds_cfg(&next);

    xSemaphoreTake(s_settings_mutex, portMAX_DELAY);
    if (memcmp(&next, &s_thresholds_cfg, sizeof(next)) == 0) {
        xSemaphoreGive(s_settings_mutex);
        return ESP_OK; /* Skip redundant flash write */
    }

    s_thresholds_cfg = next;
    mark_nvs_dirty(CFG_DIRTY_THRESHOLDS);
    xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}

static void flush_pending_nvs_internal(bool force)
{
    if (!s_initialized || !s_settings_mutex || !s_nvs_flush_mutex) {
        return;
    }
    uint32_t mask = __atomic_load_n(&s_nvs_dirty_mask, __ATOMIC_ACQUIRE);
    if (mask == 0U) {
        return;
    }
    if (!force) {
        int64_t now_ms   = esp_timer_get_time() / 1000LL;
        int64_t dirty_ms = __atomic_load_n(&s_nvs_dirty_ms, __ATOMIC_ACQUIRE);
        if ((now_ms - dirty_ms) < CFG_NVS_DEBOUNCE_MS) {
            return;
        }
    }

    /* Serialize concurrent NVS flushes outside s_settings_mutex (lock order: s_nvs_flush_mutex -> s_settings_mutex) */
    TickType_t flush_wait = force ? portMAX_DELAY : pdMS_TO_TICKS(50);
    if (xSemaphoreTake(s_nvs_flush_mutex, flush_wait) != pdTRUE) {
        return;
    }

    /* Snapshot RAM shadow under mutex and atomically claim dirty bits */
    uint8_t day_bl = 0, night_bl = 0, ble_en = 0, wifi_en = 0, sim_en = 0;
    uint8_t usb_en = 0, trip_rst = 0, car_mdl = 0, door_lk = 0, wifi_off = 0;
    gt86_drivetrain_cfg_t dt_copy;
    gt86_thresholds_cfg_t th_copy;

    if (xSemaphoreTake(s_settings_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        xSemaphoreGive(s_nvs_flush_mutex);
        return;
    }
    mask = __atomic_exchange_n(&s_nvs_dirty_mask, 0U, __ATOMIC_ACQ_REL);
    if (mask == 0U) {
        xSemaphoreGive(s_settings_mutex);
        xSemaphoreGive(s_nvs_flush_mutex);
        return;
    }
    day_bl   = s_day_brightness;
    night_bl = s_night_brightness;
    ble_en   = s_ble_enabled;
    wifi_en  = s_wifi_enabled;
    sim_en   = s_sim_enabled;
    usb_en   = s_usb_enabled;
    trip_rst = s_trip_auto_reset;
    car_mdl  = s_car_model;
    door_lk  = s_auto_door_lock;
    wifi_off = s_wifi_auto_off;
    dt_copy  = s_drivetrain_cfg;
    th_copy  = s_thresholds_cfg;
    xSemaphoreGive(s_settings_mutex);

    /* Perform coalesced NVS commit outside settings mutex so Core 1 never stalls */
    nvs_handle_t handle;
    esp_err_t err = nvs_open(GT86_SETTINGS_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Deferred NVS open failed: %s", esp_err_to_name(err));
        __atomic_fetch_or(&s_nvs_dirty_mask, mask, __ATOMIC_ACQ_REL);
        xSemaphoreGive(s_nvs_flush_mutex);
        return;
    }

    if (mask & CFG_DIRTY_DAY_BL)    nvs_set_u8(handle, GT86_NVS_KEY_DAY_BL,    day_bl);
    if (mask & CFG_DIRTY_NIGHT_BL)  nvs_set_u8(handle, GT86_NVS_KEY_NIGHT_BL,  night_bl);
    if (mask & CFG_DIRTY_BLE_EN)    nvs_set_u8(handle, GT86_NVS_KEY_BLE_EN,    ble_en);
    if (mask & CFG_DIRTY_WIFI_EN)   nvs_set_u8(handle, GT86_NVS_KEY_WIFI_EN,   wifi_en);
    if (mask & CFG_DIRTY_SIM_EN)    nvs_set_u8(handle, GT86_NVS_KEY_SIM_EN,    sim_en);
    if (mask & CFG_DIRTY_USB_EN)    nvs_set_u8(handle, GT86_NVS_KEY_USB_EN,    usb_en);
    if (mask & CFG_DIRTY_TRIP_RST)  nvs_set_u8(handle, GT86_NVS_KEY_TRIP_RST,  trip_rst);
    if (mask & CFG_DIRTY_CAR_MDL)   nvs_set_u8(handle, GT86_NVS_KEY_CAR_MDL,   car_mdl);
    if (mask & CFG_DIRTY_DOOR_LOCK) nvs_set_u8(handle, GT86_NVS_KEY_DOOR_LOCK, door_lk);
    if (mask & CFG_DIRTY_WIFI_OFF)  nvs_set_u8(handle, GT86_NVS_KEY_WIFI_OFF,  wifi_off);
    if (mask & CFG_DIRTY_DRIVETRAIN) {
        for (int i = 0; i < 6; i++) {
            nvs_set_u16(handle, s_gear_nvs_keys[i], dt_copy.gear_ratio_m[i]);
        }
        nvs_set_u16(handle, GT86_NVS_KEY_GR_FIN, dt_copy.final_drive_m);
        nvs_set_u16(handle, GT86_NVS_KEY_TR_W,   dt_copy.tire_width_mm);
        nvs_set_u8(handle,  GT86_NVS_KEY_TR_AR,  dt_copy.tire_aspect_pct);
        nvs_set_u8(handle,  GT86_NVS_KEY_TR_RIM, dt_copy.tire_rim_in);
    }
    if (mask & CFG_DIRTY_THRESHOLDS) {
        for (size_t i = 0; i < sizeof(s_threshold_specs) / sizeof(s_threshold_specs[0]); i++) {
            uint8_t v = *((const uint8_t *)&th_copy + s_threshold_specs[i].offset);
            nvs_set_u8(handle, s_threshold_specs[i].key, v);
        }
    }

    err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Deferred NVS commit failed: %s", esp_err_to_name(err));
        __atomic_fetch_or(&s_nvs_dirty_mask, mask, __ATOMIC_ACQ_REL);
    } else {
        ESP_LOGI(TAG, "Deferred NVS commit completed (mask=0x%03lx)", (unsigned long)mask);
    }
    xSemaphoreGive(s_nvs_flush_mutex);
}

void gt86_settings_flush_pending_nvs(void)
{
    flush_pending_nvs_internal(false);
}

void gt86_settings_flush_pending_nvs_now(void)
{
    flush_pending_nvs_internal(true);
}

esp_err_t gt86_settings_register_headlight_cb(gt86_headlight_change_cb_t cb, void *user_ctx)
{
    if (!cb) return ESP_ERR_INVALID_ARG;

    if (s_settings_mutex) xSemaphoreTake(s_settings_mutex, portMAX_DELAY);

    if (s_num_headlight_cbs >= MAX_HEADLIGHT_CALLBACKS) {
        if (s_settings_mutex) xSemaphoreGive(s_settings_mutex);
        return ESP_ERR_NO_MEM;
    }

    s_headlight_cbs[s_num_headlight_cbs].cb = cb;
    s_headlight_cbs[s_num_headlight_cbs].user_ctx = user_ctx;
    s_num_headlight_cbs++;

    if (s_settings_mutex) xSemaphoreGive(s_settings_mutex);
    return ESP_OK;
}
