/**
 * @file gt86_defi_ui_3w.h
 * @brief Toyota 86 (ZN6/ZN8) Defi ADVANCE FD Style LVGL Gauge UI (3.16" 820x320 / 3.4" 640x180)
 *
 * Supports:
 *   - 3.16-inch Bar LCD (820 x 320)
 *   - 3.4-inch Ultra-wide Bar LCD (640 x 180, LILYGO T-Display-S3-Long)
 *
 * Features:
 *   - 3x2 Grid cell layout with hairline dividers
 *   - Continuous vertical bar graphs for Water Temp, Oil Temp, Oil Pressure
 *   - Doubled-thickness segmented vertical bar for Fuel Level
 *   - Right-aligned high-visibility racing typography (White/Yellow/Red warning stages)
 *   - Page 1 (Engine & Fuel) / Page 2 (Trip & 4-Wheel Speed & Slip Ratio)
 */

#ifndef GT86_DEFI_UI_3W_H
#define GT86_DEFI_UI_3W_H

#ifdef __cplusplus
extern "C" {
#endif

/* 1. Header includes supporting multiple LVGL include conventions */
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

/* LVGL v8 / v9 point type and screen compatibility */
#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
  typedef lv_point_precise_t gt86_line_point_t;
  #if !defined(lv_scr_act)
    #define lv_scr_act() lv_screen_active()
  #endif
#else
  typedef lv_point_t gt86_line_point_t;
#endif

/* 2. Safe Montserrat Font Fallbacks */
#ifndef LV_FONT_DEFAULT
  #define LV_FONT_DEFAULT NULL
#endif

#if defined(LV_FONT_MONTSERRAT_12) && LV_FONT_MONTSERRAT_12
  LV_FONT_DECLARE(lv_font_montserrat_12);
  #define GT86_3W_FONT_12 (&lv_font_montserrat_12)
#else
  #define GT86_3W_FONT_12 LV_FONT_DEFAULT
#endif

#if defined(LV_FONT_MONTSERRAT_14) && LV_FONT_MONTSERRAT_14
  LV_FONT_DECLARE(lv_font_montserrat_14);
  #define GT86_3W_FONT_14 (&lv_font_montserrat_14)
#else
  #define GT86_3W_FONT_14 LV_FONT_DEFAULT
#endif

#if defined(LV_FONT_MONTSERRAT_16) && LV_FONT_MONTSERRAT_16
  LV_FONT_DECLARE(lv_font_montserrat_16);
  #define GT86_3W_FONT_16 (&lv_font_montserrat_16)
#else
  #define GT86_3W_FONT_16 LV_FONT_DEFAULT
#endif

#if defined(LV_FONT_MONTSERRAT_18) && LV_FONT_MONTSERRAT_18
  LV_FONT_DECLARE(lv_font_montserrat_18);
  #define GT86_3W_FONT_18 (&lv_font_montserrat_18)
#else
  #define GT86_3W_FONT_18 LV_FONT_DEFAULT
#endif

#if defined(LV_FONT_MONTSERRAT_20) && LV_FONT_MONTSERRAT_20
  LV_FONT_DECLARE(lv_font_montserrat_20);
  #define GT86_3W_FONT_20 (&lv_font_montserrat_20)
#else
  #define GT86_3W_FONT_20 LV_FONT_DEFAULT
#endif

#if defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  LV_FONT_DECLARE(lv_font_montserrat_24);
  #define GT86_3W_FONT_24 (&lv_font_montserrat_24)
#else
  #define GT86_3W_FONT_24 LV_FONT_DEFAULT
#endif

#if defined(LV_FONT_MONTSERRAT_32) && LV_FONT_MONTSERRAT_32
  LV_FONT_DECLARE(lv_font_montserrat_32);
  #define GT86_3W_FONT_32 (&lv_font_montserrat_32)
#else
  #define GT86_3W_FONT_32 LV_FONT_DEFAULT
#endif

/* Display Target Type */
typedef enum {
    GT86_DISP_316_820x320 = 0,  /* 3.16" Bar LCD (820x320) */
    GT86_DISP_340_640x180 = 1   /* 3.4"  Bar LCD (640x180) */
} gt86_disp_type_t;

/* Telemetry Data Structure (3W Bar Display UI Feed) */
typedef struct {
    /* Page 1 Data */
    float    water_temp;      /* Coolant temperature (deg C) [e.g. 92.0] */
    float    oil_temp;        /* Engine oil temperature (deg C) [e.g. 105.0] */
    float    oil_press;       /* Engine oil pressure (bar) [< 0 if no sensor] */
    float    inst_fuel;       /* Instant fuel economy (km/L) [e.g. 13.8] */
    float    avg_fuel;        /* Average fuel economy (km/L) [e.g. 11.4] */
    uint8_t  fuel_level_pct;  /* Fuel tank level (0..100 %) [e.g. 74] */

    /* Page 2 Data */
    float    trip_a;          /* Trip A distance (km) [e.g. 142.8] */
    float    slip_ratio;      /* Rear wheel slip ratio (%) [e.g. 0.0 ~ 15.0] */
    uint16_t wheel_spd_fl;    /* Front-Left wheel speed (km/h) [e.g. 100] */
    uint16_t wheel_spd_fr;    /* Front-Right wheel speed (km/h) [e.g. 100] */
    uint16_t wheel_spd_rl;    /* Rear-Left wheel speed (km/h) [e.g. 100] */
    uint16_t wheel_spd_rr;    /* Rear-Right wheel speed (km/h) [e.g. 100] */
    float    battery_volt;    /* Battery voltage (V) [e.g. 14.2] */
    const char *trc_state;    /* TRC / VDC state ("NORMAL", "VSC SPT", "TRC ACT!") */
} gt86_telemetry_3w_t;

/**
 * @brief Initialize Defi ADVANCE FD 3W Bar Gauge UI
 * @param parent Parent LVGL object (usually lv_scr_act())
 * @param disp_type Display target resolution (3.16" 820x320 or 3.4" 640x180)
 */
void gt86_defi_ui_init(lv_obj_t *parent, gt86_disp_type_t disp_type);

/**
 * @brief Update all 3W gauge widgets with latest telemetry values
 * @param data Pointer to live telemetry data
 */
void gt86_defi_ui_update(const gt86_telemetry_3w_t *data);

/**
 * @brief Switch active page
 * @param page_num Page number (1: Engine/Fuel, 2: Wheel/Slip/Battery)
 */
void gt86_defi_ui_set_page(uint8_t page_num);

/**
 * @brief Toggle between Page 1 and Page 2
 */
void gt86_defi_ui_toggle_page(void);

/**
 * @brief Get currently active page number
 * @return 1 or 2
 */
uint8_t gt86_defi_ui_get_page(void);

#ifdef __cplusplus
}
#endif

#endif /* GT86_DEFI_UI_3W_H */
