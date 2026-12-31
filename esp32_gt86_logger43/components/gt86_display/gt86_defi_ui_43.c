/**
 * @file gt86_defi_ui_43.c
 * @brief Toyota 86 Defi ADVANCE FD Style LVGL Gauge UI & Settings Control Center (800x480)
 */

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

#if defined(__has_include) && __has_include("gt86_defi_ui_43.h")
  #include "gt86_defi_ui_43.h"
#elif defined(__has_include) && __has_include("include/gt86_defi_ui_43.h")
  #include "include/gt86_defi_ui_43.h"
#else
  #include "gt86_defi_ui_43.h"
#endif
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

/* ============================================================================
 * Color Palette Constants (Defi ADVANCE FD Theme & Settings)
 * ============================================================================ */
#define COLOR_BG_PANEL       lv_color_hex(0x000000)  /* Pure Black Panel Background */
#define COLOR_ZONE_BG        lv_color_hex(0x0A0D13)  /* Settings/Card Dark Fill */
#define COLOR_ZONE_BORDER    lv_color_hex(0x1E2634)  /* Crisp Grid & Zone Border */
#define COLOR_DIVIDER        lv_color_hex(0x1E2634)  /* Hairline Grid Divider */
#define COLOR_BAR_BG         lv_color_hex(0x131720)  /* Dot Matrix Bar Inactive */
#define COLOR_BTN_BG         lv_color_hex(0x141A24)  /* Action Button Background */
#define COLOR_BTN_BORDER     lv_color_hex(0x283244)  /* Action Button Border */
#define COLOR_BTN_TEXT       lv_color_hex(0xE0E6ED)  /* Action Button Active Text */
#define COLOR_BTN_MUTED      lv_color_hex(0x8A99AD)  /* User Button Subdued Text */

#define COLOR_WARN_NORMAL    lv_color_hex(0xFFFFFF)  /* Normal: Pure White */
#define COLOR_WARN_COLD      lv_color_hex(0x7CC4FF)  /* Cold: Soft Light Blue */
#define COLOR_WARN_CAUTION   lv_color_hex(0xFFB800)  /* Caution: Amber Yellow */
#define COLOR_WARN_DANGER    lv_color_hex(0xFF2244)  /* Danger: Alert Red */

#define COLOR_ACCENT_CYAN    lv_color_hex(0x00E5FF)  /* Modern Ice Blue / Night Mode */
#define COLOR_ACCENT_GREEN   lv_color_hex(0x00E676)  /* Status Active Green */
#define COLOR_LABEL_BRIGHT   lv_color_hex(0xB8C4D4)  /* High-Visibility Bright Gray Label */
#define COLOR_TEXT_MUTED     lv_color_hex(0x8A99AD)  /* Secondary Muted Text */
#define COLOR_TEXT_DIM       lv_color_hex(0x556578)  /* Footnote Dim Text */

#define UNIT_DEG_C           "\xC2\xB0" "C"          /* Standard UTF-8 Degree Celsius */

#if !defined(LVGL_VERSION_MAJOR) || (LVGL_VERSION_MAJOR < 9) || \
    (LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR < 6)
  #define lv_obj_set_scrollable(obj, en)     ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_SCROLLABLE)     : lv_obj_remove_flag((obj), LV_OBJ_FLAG_SCROLLABLE))
  #define lv_obj_set_clickable(obj, en)      ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_CLICKABLE)      : lv_obj_remove_flag((obj), LV_OBJ_FLAG_CLICKABLE))
  #define lv_obj_set_hidden(obj, en)         ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_HIDDEN)         : lv_obj_remove_flag((obj), LV_OBJ_FLAG_HIDDEN))
  #define lv_obj_is_hidden(obj)              lv_obj_has_flag((obj), LV_OBJ_FLAG_HIDDEN)
  #define lv_obj_set_gesture_bubble(obj, en) ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_GESTURE_BUBBLE) : lv_obj_remove_flag((obj), LV_OBJ_FLAG_GESTURE_BUBBLE))
#endif

/* ============================================================================
 * Resolution Scaling & Safe Font Fallback Definitions
 * ============================================================================ */
#if defined(CONFIG_GT86_DISPLAY_43_480X272)
  #define UI_SCALE_X(v)  (((v) * 480) / 800)
  #define UI_SCALE_Y(v)  (((v) * 272) / 480)
#else
  #define UI_SCALE_X(v)  (v)
  #define UI_SCALE_Y(v)  (v)
#endif

#ifndef LV_FONT_DEFAULT
  #define LV_FONT_DEFAULT NULL
#endif

#if defined(LVGL_LIVE_PREVIEW) || defined(__EMSCRIPTEN__)
  #if defined(__has_include) && __has_include("../gt86_can/include/gt86_sim_cycle.h")
    #include "../gt86_can/include/gt86_sim_cycle.h"
  #else
    #include "gt86_sim_cycle.h"
  #endif
  #include "fonts/lv_font_noto_kr_12.c"
  #include "fonts/lv_font_noto_kr_14.c"
  #include "fonts/lv_font_noto_kr_18.c"
  #include "fonts/lv_font_noto_kr_20.c"
  #include "fonts/lv_font_speed_72.c"
  #include "fonts/lv_font_gear_56.c"
#else
  LV_FONT_DECLARE(lv_font_noto_kr_12);
  LV_FONT_DECLARE(lv_font_noto_kr_14);
  LV_FONT_DECLARE(lv_font_noto_kr_18);
  LV_FONT_DECLARE(lv_font_noto_kr_20);
  LV_FONT_DECLARE(lv_font_speed_72);
  LV_FONT_DECLARE(lv_font_gear_56);
#endif

#if defined(CONFIG_GT86_DISPLAY_43_480X272)
  #define FONT_SPEED_72  GT86_FONT_32
  #define FONT_GEAR_56   GT86_FONT_32
  #define FONT_VAL_48    GT86_FONT_32
  #define FONT_VAL_40    GT86_FONT_24
  #define FONT_VAL_36    GT86_FONT_24
  #define FONT_VAL_32    GT86_FONT_20
  #define FONT_VAL_28    GT86_FONT_18
  #define FONT_VAL_24    GT86_FONT_14
  #define FONT_TITLE_20  GT86_FONT_12
  #define FONT_SUB_18    GT86_FONT_12
  #define FONT_MINI_16   GT86_FONT_12
  #define FONT_MINI_14   GT86_FONT_12
  #define FONT_DESC_12   GT86_FONT_12
  #define FONT_KOR_20    (&lv_font_noto_kr_12)
  #define FONT_KOR_18    (&lv_font_noto_kr_12)
  #define FONT_KOR_14    (&lv_font_noto_kr_12)
  #define FONT_KOR_12    (&lv_font_noto_kr_12)
#else
  #define FONT_SPEED_72  (&lv_font_speed_72)
  #define FONT_GEAR_56   (&lv_font_gear_56)
  #define FONT_KOR_20    (&lv_font_noto_kr_20)
  #define FONT_KOR_18    (&lv_font_noto_kr_18)
  #define FONT_KOR_14    (&lv_font_noto_kr_14)
  #define FONT_KOR_12    (&lv_font_noto_kr_12)
/* 48px: Track Tile Primary Values (Gear, Speed, Wheel Speeds, Rear Slip) */
#if defined(LV_FONT_MONTSERRAT_48) && LV_FONT_MONTSERRAT_48
  #define FONT_VAL_48  GT86_FONT_48
#elif defined(LV_FONT_MONTSERRAT_40) && LV_FONT_MONTSERRAT_40
  #define FONT_VAL_48  GT86_FONT_40
#elif defined(LV_FONT_MONTSERRAT_32) && LV_FONT_MONTSERRAT_32
  #define FONT_VAL_48  GT86_FONT_32
#elif defined(LV_FONT_MONTSERRAT_28) && LV_FONT_MONTSERRAT_28
  #define FONT_VAL_48  GT86_FONT_28
#elif defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  #define FONT_VAL_48  GT86_FONT_24
#else
  #define FONT_VAL_48  LV_FONT_DEFAULT
#endif

/* 40px: Trip / Fuel Emphasized Values */
#if defined(LV_FONT_MONTSERRAT_40) && LV_FONT_MONTSERRAT_40
  #define FONT_VAL_40  GT86_FONT_40
#elif defined(LV_FONT_MONTSERRAT_32) && LV_FONT_MONTSERRAT_32
  #define FONT_VAL_40  GT86_FONT_32
#elif defined(LV_FONT_MONTSERRAT_28) && LV_FONT_MONTSERRAT_28
  #define FONT_VAL_40  GT86_FONT_28
#elif defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  #define FONT_VAL_40  GT86_FONT_24
#else
  #define FONT_VAL_40  LV_FONT_DEFAULT
#endif

/* 36px: Trip Computer Emphasized Values (160px column) */
#if defined(LV_FONT_MONTSERRAT_36) && LV_FONT_MONTSERRAT_36
  #define FONT_VAL_36  (&lv_font_montserrat_36)
#elif defined(LV_FONT_MONTSERRAT_32) && LV_FONT_MONTSERRAT_32
  #define FONT_VAL_36  GT86_FONT_32
#else
  #define FONT_VAL_36  LV_FONT_DEFAULT
#endif

/* 32px: Gauge Values (Water/Oil Temp, Oil Press, Fuel %) */
#if defined(LV_FONT_MONTSERRAT_32) && LV_FONT_MONTSERRAT_32
  #define FONT_VAL_32  GT86_FONT_32
#elif defined(LV_FONT_MONTSERRAT_28) && LV_FONT_MONTSERRAT_28
  #define FONT_VAL_32  GT86_FONT_28
#elif defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  #define FONT_VAL_32  GT86_FONT_24
#elif defined(LV_FONT_MONTSERRAT_20) && LV_FONT_MONTSERRAT_20
  #define FONT_VAL_32  GT86_FONT_20
#else
  #define FONT_VAL_32  LV_FONT_DEFAULT
#endif

/* 28px: Trip Computer Values (Trip Dist, Avg Fuel, Inst Fuel) */
#if defined(LV_FONT_MONTSERRAT_28) && LV_FONT_MONTSERRAT_28
  #define FONT_VAL_28  GT86_FONT_28
#elif defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  #define FONT_VAL_28  GT86_FONT_24
#elif defined(LV_FONT_MONTSERRAT_20) && LV_FONT_MONTSERRAT_20
  #define FONT_VAL_28  GT86_FONT_20
#elif defined(LV_FONT_MONTSERRAT_18) && LV_FONT_MONTSERRAT_18
  #define FONT_VAL_28  GT86_FONT_18
#else
  #define FONT_VAL_28  LV_FONT_DEFAULT
#endif

/* 24px: Compact Numeric Values */
#if defined(LV_FONT_MONTSERRAT_24) && LV_FONT_MONTSERRAT_24
  #define FONT_VAL_24  GT86_FONT_24
#elif defined(LV_FONT_MONTSERRAT_20) && LV_FONT_MONTSERRAT_20
  #define FONT_VAL_24  GT86_FONT_20
#elif defined(LV_FONT_MONTSERRAT_18) && LV_FONT_MONTSERRAT_18
  #define FONT_VAL_24  GT86_FONT_18
#else
  #define FONT_VAL_24  LV_FONT_DEFAULT
#endif

/* 20px: Sub-section Titles (WATER TEMP, OIL TEMP, TRIP DIST, AVG FUEL, etc.) */
#if defined(LV_FONT_MONTSERRAT_20) && LV_FONT_MONTSERRAT_20
  #define FONT_TITLE_20 GT86_FONT_20
#elif defined(LV_FONT_MONTSERRAT_18) && LV_FONT_MONTSERRAT_18
  #define FONT_TITLE_20 GT86_FONT_18
#elif defined(LV_FONT_MONTSERRAT_16) && LV_FONT_MONTSERRAT_16
  #define FONT_TITLE_20 GT86_FONT_16
#else
  #define FONT_TITLE_20 LV_FONT_DEFAULT
#endif

/* 18px: Tab Labels (TRIP A, TRIP B) */
#if defined(LV_FONT_MONTSERRAT_18) && LV_FONT_MONTSERRAT_18
  #define FONT_SUB_18   GT86_FONT_18
#elif defined(LV_FONT_MONTSERRAT_16) && LV_FONT_MONTSERRAT_16
  #define FONT_SUB_18   GT86_FONT_16
#elif defined(LV_FONT_MONTSERRAT_14) && LV_FONT_MONTSERRAT_14
  #define FONT_SUB_18   GT86_FONT_14
#else
  #define FONT_SUB_18   LV_FONT_DEFAULT
#endif

/* 16px: Far-Left Cell Titles */
#if defined(LV_FONT_MONTSERRAT_16) && LV_FONT_MONTSERRAT_16
  #define FONT_MINI_16  GT86_FONT_16
#elif defined(LV_FONT_MONTSERRAT_14) && LV_FONT_MONTSERRAT_14
  #define FONT_MINI_16  GT86_FONT_14
#elif defined(LV_FONT_MONTSERRAT_12) && LV_FONT_MONTSERRAT_12
  #define FONT_MINI_16  GT86_FONT_12
#else
  #define FONT_MINI_16  LV_FONT_DEFAULT
#endif

/* 14px: Action Buttons & Settings Labels */
#if defined(LV_FONT_MONTSERRAT_14) && LV_FONT_MONTSERRAT_14
  #define FONT_MINI_14  GT86_FONT_14
#elif defined(LV_FONT_MONTSERRAT_12) && LV_FONT_MONTSERRAT_12
  #define FONT_MINI_14  GT86_FONT_12
#elif defined(LV_FONT_MONTSERRAT_16) && LV_FONT_MONTSERRAT_16
  #define FONT_MINI_14  GT86_FONT_16
#else
  #define FONT_MINI_14  LV_FONT_DEFAULT
#endif

/* 12px: Secondary Descriptions */
#if defined(LV_FONT_MONTSERRAT_12) && LV_FONT_MONTSERRAT_12
  #define FONT_DESC_12  GT86_FONT_12
#else
  #define FONT_DESC_12  FONT_MINI_14
#endif
#endif /* CONFIG_GT86_DISPLAY_43_480X272 */

/* ============================================================================
 * Static UI References
 * ============================================================================ */

/* Root Tileview and Tiles */
static lv_obj_t *s_tileview = NULL;
static lv_obj_t *s_root_cont = NULL; /* Maintained as alias for backward compatibility */
static lv_obj_t *s_tile_gauges = NULL;
static lv_obj_t *s_tile_settings = NULL;
static lv_obj_t *s_tile_thresholds = NULL;
static lv_obj_t *s_tile_drivetrain = NULL;
static lv_obj_t *s_tile_vehicle_ctrl = NULL;
static lv_obj_t *s_tile_track = NULL;
static lv_obj_t *s_tile_wot = NULL;

/* Dedicated DTC Diagnosis Overlay Screen (v2, 800x480) */
static gt86_ui_dtc_list_t s_dtc_list = {0};
static uint8_t   s_dtc_page           = 0;
static bool      s_dtc_clear_pending  = false;
static lv_obj_t *s_dtc_overlay        = NULL;
static lv_obj_t *s_dtc_status_pill    = NULL;
static lv_obj_t *s_dtc_status_lbl     = NULL;
static lv_obj_t *s_dtc_row[4]         = {0};
static lv_obj_t *s_dtc_row_bar[4]     = {0};
static lv_obj_t *s_dtc_row_code[4]    = {0};
static lv_obj_t *s_dtc_row_ko[4]      = {0};
static lv_obj_t *s_dtc_row_en[4]      = {0};
static lv_obj_t *s_dtc_empty_cont     = NULL;
static lv_obj_t *s_dtc_empty_title    = NULL;
static lv_obj_t *s_dtc_empty_sub      = NULL;
static lv_obj_t *s_dtc_btn_up         = NULL;
static lv_obj_t *s_dtc_btn_dn         = NULL;
static lv_obj_t *s_dtc_lbl_page       = NULL;
static lv_obj_t *s_dtc_clear_modal    = NULL;
static lv_obj_t *s_dtc_detail_modal   = NULL;
static lv_obj_t *s_dtc_det_code       = NULL;
static lv_obj_t *s_dtc_det_src_badge  = NULL;
static lv_obj_t *s_dtc_det_src_lbl    = NULL;
static lv_obj_t *s_dtc_det_ko         = NULL;
static lv_obj_t *s_dtc_det_en         = NULL;
static lv_obj_t *s_dtc_det_freeze     = NULL;
static void create_dtc_overlay_43(lv_obj_t *root);
static void dtc_screen_open(void);
static void dtc_open_btn_cb(lv_event_t *e);

/* Forced Cooling Fan Toggle (Settings Right-Bottom Slot) */
static bool      s_fan_forced_on  = false;
static bool      s_auto_door_lock_on = false;
static lv_obj_t *s_btn_fan_forced = NULL;
static lv_obj_t *s_lbl_fan_forced = NULL;
static lv_obj_t *s_lbl_fan_diag   = NULL;
static lv_obj_t *s_btn_auto_door  = NULL;
static lv_obj_t *s_lbl_auto_door  = NULL;
static void update_fan_forced_ui(void);
static void fan_forced_btn_cb(lv_event_t *e);
static void update_auto_door_ui(void);
static void auto_door_btn_cb(lv_event_t *e);
static void vctrl_shortcut_btn_cb(lv_event_t *e);
static void create_vehicle_ctrl_tile_43(void);

/* Tile 4 (Track / Drift / Gymkhana) Widgets & State */
static lv_obj_t *s_lbl_track_gear   = NULL;
static lv_obj_t *s_lbl_track_speed  = NULL;
static lv_obj_t *s_lbl_track_throt  = NULL;
static lv_obj_t *s_lbl_track_brake  = NULL;
static lv_obj_t *s_lbl_track_wt     = NULL;
static lv_obj_t *s_lbl_track_ot     = NULL;
static lv_obj_t *s_lbl_track_op     = NULL;
static lv_obj_t *s_lbl_track_fl     = NULL;
static lv_obj_t *s_lbl_track_fr     = NULL;
static lv_obj_t *s_lbl_track_rl     = NULL;
static lv_obj_t *s_lbl_track_rr     = NULL;
static lv_obj_t *s_lbl_track_slip   = NULL;
static lv_obj_t *s_lbl_track_top    = NULL;
static lv_obj_t *s_lbl_track_pk_g   = NULL;
static lv_obj_t *s_obj_track_g_dot  = NULL;
static lv_obj_t *s_lbl_track_lat_g  = NULL;
static lv_obj_t *s_lbl_track_lon_g  = NULL;
static lv_obj_t *s_lbl_track_steer  = NULL;
static lv_obj_t *s_lbl_track_yaw    = NULL;

static float s_track_peak_g  = 0.0f;
static float s_track_top_spd = 0.0f;
static gt86_telemetry_43_t s_track_prev_data;
static bool s_track_has_prev_rendered = false;
static lv_color_t s_track_prev_col_wt;
static lv_color_t s_track_prev_col_ot;
static lv_color_t s_track_prev_col_op;
static lv_color_t s_track_prev_col_slip;
static lv_color_t s_track_prev_col_steer;
static int32_t s_track_prev_dot_x = -1;
static int32_t s_track_prev_dot_y = -1;

static void create_track_tile_43(void);
static void render_track_tile_43(const gt86_telemetry_43_t *data);

/* Tile (1,1): WOT / Virtual Dyno High-Speed Logger Widgets */
static lv_obj_t *s_wot_badge       = NULL;
static lv_obj_t *s_wot_lbl_status  = NULL;
static lv_obj_t *s_wot_lbl_timer   = NULL;
static lv_obj_t *s_wot_btn_auto    = NULL;
static lv_obj_t *s_wot_lbl_auto    = NULL;
static lv_obj_t *s_wot_lbl_cond    = NULL;
static lv_obj_t *s_wot_lbl_file    = NULL;
static lv_obj_t *s_wot_btn_logs    = NULL;
static lv_obj_t *s_wot_lbl_logs    = NULL;
static lv_obj_t *s_wot_btn_wifi    = NULL;
static lv_obj_t *s_wot_lbl_wifi    = NULL;
static lv_obj_t *s_wot_logs_overlay = NULL;
static lv_obj_t *s_wot_ov_storage  = NULL;
static lv_obj_t *s_wot_ov_btn_wifi = NULL;
static lv_obj_t *s_wot_ov_lbl_wifi = NULL;
static lv_obj_t *s_wot_ov_wifi_bar = NULL;
static lv_obj_t *s_wot_ov_empty    = NULL;
static lv_obj_t *s_wot_ov_page_lbl = NULL;
static lv_obj_t *s_wot_ov_rows[6]  = {0};
static lv_obj_t *s_wot_ov_r_name[6]= {0};
static lv_obj_t *s_wot_ov_r_size[6]= {0};
static lv_obj_t *s_wot_ov_r_del[6] = {0};
static gt86_ui_wot_log_list_t s_wot_log_list = {0};
static uint8_t   s_wot_log_page    = 0;

/* Dedicated Passive CAN Sniffer Overlay (800x480, ASCII-only) */
static lv_obj_t *s_sniffer_overlay      = NULL;
static lv_obj_t *s_snif_badge_bg        = NULL;
static lv_obj_t *s_snif_badge_lbl       = NULL;
static lv_obj_t *s_snif_btn_filter      = NULL;
static lv_obj_t *s_snif_lbl_filter      = NULL;
static lv_obj_t *s_snif_btn_fmt         = NULL;
static lv_obj_t *s_snif_lbl_fmt         = NULL;
static lv_obj_t *s_snif_btn_rec         = NULL;
static lv_obj_t *s_snif_lbl_rec         = NULL;
static lv_obj_t *s_snif_val_fps         = NULL;
static lv_obj_t *s_snif_sub_rx          = NULL;
static lv_obj_t *s_snif_val_saved       = NULL;
static lv_obj_t *s_snif_sub_elapsed     = NULL;
static lv_obj_t *s_snif_val_dropped     = NULL;
static lv_obj_t *s_snif_val_size        = NULL;
static lv_obj_t *s_snif_sub_status      = NULL;
static lv_obj_t *s_snif_lbl_file        = NULL;
static lv_obj_t *s_snif_lbl_sd          = NULL;
static uint8_t   s_snif_filter_mode     = 0;
static uint8_t   s_snif_format_mode     = 0;
static bool      s_snif_recording       = false;
static bool      s_snif_active          = false;
static bool      s_snif_busy            = false;
static void sniffer_open_btn_cb(lv_event_t *e);
static lv_obj_t *s_wot_lbl_rpm     = NULL;
static lv_obj_t *s_wot_bar_rpm     = NULL;
static lv_obj_t *s_wot_lbl_tps     = NULL;
static lv_obj_t *s_wot_bar_tps     = NULL;
static lv_obj_t *s_wot_lbl_gear    = NULL;
static lv_obj_t *s_wot_lbl_whp     = NULL;
static lv_obj_t *s_wot_lbl_whp_pk  = NULL;
static lv_obj_t *s_wot_lbl_trq     = NULL;
static lv_obj_t *s_wot_lbl_trq_pk  = NULL;
static float     s_wot_peak_whp    = 0.0f;
static float     s_wot_peak_trq    = 0.0f;
static int32_t   s_wot_prev_whp    = -1;
static int32_t   s_wot_prev_trq10  = -1;
static int32_t   s_wot_prev_pk_whp = -1;
static int32_t   s_wot_prev_pk_trq10 = -1;
static lv_obj_t *s_wot_btn_rec     = NULL;
static lv_obj_t *s_wot_lbl_rec     = NULL;
static lv_obj_t *s_wot_lbl_iam     = NULL;
static lv_obj_t *s_wot_lbl_kcorr   = NULL;
static lv_obj_t *s_wot_lbl_oilt    = NULL;
static lv_obj_t *s_wot_lbl_watert  = NULL;
static lv_obj_t *s_wot_lbl_maf     = NULL;
static lv_obj_t *s_wot_lbl_mafv    = NULL;
static lv_obj_t *s_wot_lbl_cafr    = NULL;
static lv_obj_t *s_wot_lbl_rafr    = NULL;
static lv_obj_t *s_wot_lbl_flkc    = NULL;
static lv_obj_t *s_wot_lbl_fbkc    = NULL;
static lv_obj_t *s_wot_lbl_iat     = NULL;
static lv_obj_t *s_wot_lbl_ign     = NULL;
static bool      s_wot_has_prev    = false;
static gt86_telemetry_43_t s_wot_prev_data;
static bool      s_wot_ov_wifi_valid = false;
static bool      s_wot_ov_wifi_prev  = false;
static char      s_wot_ov_info_prev[48] = {0};

static void create_wot_tile_43(void);
static void render_wot_tile_43(const gt86_telemetry_43_t *data);

/* Cold-oil progressive warm-up RPM caution band limits */
#define GT86_COLD_LIMIT_RPM       3000U
#define GT86_OIL_WARM_END_C       75.0f

/* Tile 0: Left & Right Zones */
static lv_obj_t *s_left_zone = NULL;
static lv_obj_t *s_right_zone = NULL;

/* Left Zone: 4 Gauges (Water Temp, Oil Temp, Oil Press, Fuel Level) */
static lv_obj_t *s_bar_water = NULL;
static lv_obj_t *s_lbl_water_title = NULL;
static lv_obj_t *s_lbl_water_val = NULL;

static lv_obj_t *s_bar_oilt = NULL;
static lv_obj_t *s_lbl_oilt_title = NULL;
static lv_obj_t *s_lbl_oilt_val = NULL;

static lv_obj_t *s_bar_oilp = NULL;
static lv_obj_t *s_lbl_oilp_title = NULL;
static lv_obj_t *s_lbl_oilp_val = NULL;

static lv_obj_t *s_bar_fuel = NULL;
static lv_obj_t *s_lbl_fuel_title = NULL;
static lv_obj_t *s_lbl_fuel_val = NULL;

static lv_obj_t *s_bar_rpm = NULL;

typedef struct {
    lv_obj_t  *obj;
    int32_t    min_v;
    int32_t    max_v;
    int32_t    fill_px;
    int32_t    target_px;
    bool       smooth_px;
    bool       zone_mode;
    bool       reverse_zone;
    bool       cold_override;
    bool       cold_band_en;   /* Draw semi-transparent amber cold-limit band (p1..p2) even when unfilled */
    int32_t    thresh1_v;
    int32_t    thresh2_v;
    lv_color_t solid_col;
} gt86_vbar_state_t;

static gt86_vbar_state_t s_vbars[5];
static gt86_vbar_state_t s_track_rpm_vbar;
static lv_timer_t *s_vbar_smooth_timer = NULL;

/* Left Slot Zone: Gear, Speed, IAT, Range + Right Zone Row 0/Row 1 AUX Cards */
static lv_obj_t *s_lbl_aux_gear = NULL;
static lv_obj_t *s_lbl_engine_load = NULL;
static lv_obj_t *s_lbl_speed = NULL;
static lv_obj_t *s_lbl_iat = NULL;
static lv_obj_t *s_lbl_range = NULL;
static lv_obj_t *s_lbl_aux_cafr = NULL;
static lv_obj_t *s_lbl_aux_rafr = NULL;
static lv_obj_t *s_lbl_aux_flkc = NULL;
static lv_obj_t *s_lbl_aux_fbkc = NULL;
static lv_obj_t *s_box_vdc_pill = NULL;
static lv_obj_t *s_lbl_vdc_pill = NULL;
static lv_obj_t *s_box_cruise_pill = NULL;
static lv_obj_t *s_lbl_cruise_pill = NULL;
static lv_obj_t *s_obj_pkb_icon = NULL;
static lv_obj_t *s_lbl_pkb_p = NULL;
static lv_obj_t *s_obj_door_icon = NULL;
static lv_obj_t *s_lbl_door_txt = NULL;
static bool      s_pkb_icon_on = false;
static uint8_t   s_door_icon_state = 0; /* 0=UNKNOWN/DIM, 1=OPEN/UNLOCK, 2=LOCK */
static lv_obj_t *s_lbl_aux_ot_peak = NULL;
static lv_obj_t *s_lbl_aux_op_min = NULL;
static uint32_t  s_last_inst_fuel_tick = 0;
static bool      s_inst_fuel_tick_valid = false;
static uint32_t  s_last_avg_fuel_tick = 0;
static bool      s_avg_fuel_tick_valid = false;
static int32_t   s_prev_range_int = -1;
static uint32_t  s_last_speed_tick = 0;
static bool      s_speed_tick_valid = false;
static uint32_t  s_last_track_spd_tick = 0;
static bool      s_track_spd_tick_valid = false;
static uint32_t  s_last_track_1hz_tick = 0;
static bool      s_track_1hz_tick_valid = false;

/* Right Zone: Trip Computer & Buttons */
static lv_obj_t *s_btn_tab_a = NULL;
static lv_obj_t *s_btn_tab_b = NULL;
static lv_obj_t *s_lbl_tab_a = NULL;
static lv_obj_t *s_lbl_tab_b = NULL;

static lv_obj_t *s_lbl_trip_title = NULL;
static lv_obj_t *s_lbl_trip_val = NULL;

static lv_obj_t *s_lbl_avg_title = NULL;
static lv_obj_t *s_lbl_avg_val = NULL;

static lv_obj_t *s_lbl_inst_title = NULL;
static lv_obj_t *s_lbl_inst_val = NULL;

/* Tile 1 (Gauges) Action Buttons */
static lv_obj_t *s_btn_reset_all = NULL;

/* Tile 0: Settings Control Center Objects */
static lv_obj_t *s_header_cont = NULL;
static lv_obj_t *s_lbl_header_title = NULL;
static lv_obj_t *s_badge_mode = NULL;
static lv_obj_t *s_dot_mode_badge = NULL;
static lv_obj_t *s_lbl_mode_badge = NULL;
static lv_obj_t *s_lbl_mcu_temp = NULL;

/* Block 1 (Left Top): Screen Brightness (Unified Single Control) */
static lv_obj_t *s_card1 = NULL;
static lv_obj_t *s_lbl_day_val = NULL;

/* Block 2 (Left Bottom): System / Connection (Live CAN Diagnostics + USB Disk Mode) */
static lv_obj_t *s_card_sys = NULL;
static lv_obj_t *s_lbl_can_diag_rx = NULL;
static lv_obj_t *s_lbl_can_diag_state = NULL;
static lv_obj_t *s_btn_usb_disk = NULL;
static lv_obj_t *s_lbl_usb_disk = NULL;
static bool      s_usb_disk_active = false;

/* Block 3 (Right Top): Communication Mode (OFF | BLE | WI-FI) */
static lv_obj_t *s_card2 = NULL;
static lv_obj_t *s_lbl_comm_status = NULL;
static lv_obj_t *s_btn_comm_mode[3] = {0};
static lv_obj_t *s_lbl_comm_mode[3] = {0};

/* Block 4 (Right Middle Top): Data Reset */
static lv_obj_t *s_card3 = NULL;
static lv_obj_t *s_btn_trip_auto_reset = NULL;
static lv_obj_t *s_lbl_trip_auto_reset = NULL;
static lv_obj_t *s_btn_reset_peaks = NULL;

/* Block 4b (Right Middle Bottom): Vehicle Model (GT86 ZN6 | GR86 ZN8) */
static lv_obj_t *s_card_car = NULL;
static lv_obj_t *s_lbl_car_status = NULL;
static lv_obj_t *s_btn_car_model[2] = {0};
static lv_obj_t *s_lbl_car_model[2] = {0};
static lv_obj_t *s_btn_wifi_off[3] = {0};
static lv_obj_t *s_lbl_wifi_off[3] = {0};
static lv_obj_t *s_lbl_wifi_off_status = NULL;

/* Block 5 (Right Bottom): Vehicle Diagnostics & Expansion Slot */
static lv_obj_t *s_card4 = NULL;
static lv_obj_t *s_card4_ext = NULL;
static lv_obj_t *s_btn_replay_ceremony = NULL;
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
static lv_obj_t *s_sw_can_sim = NULL;
static lv_obj_t *s_lbl_can_sim_status = NULL;
static lv_obj_t *s_btn_test_night = NULL;
static lv_obj_t *s_lbl_test_night = NULL;
#endif

/* Tile (0,2): Drivetrain & Tire Calibration Objects */
static lv_obj_t *s_lbl_dt_ratio_val[7] = {0};
static lv_obj_t *s_lbl_dt_ratio_info[7] = {0};
static lv_obj_t *s_lbl_dt_tire_val[3] = {0};
static lv_obj_t *s_lbl_dt_sum_spec = NULL;
static lv_obj_t *s_lbl_dt_sum_diam = NULL;
static lv_obj_t *s_lbl_dt_sum_circ = NULL;
static lv_obj_t *s_lbl_dt_sum_rpm = NULL;
static lv_obj_t *s_lbl_dt_save = NULL;
static lv_timer_t *s_dt_save_timer = NULL;

/* Tile (0,1): Warning & Threshold Calibration Objects */
static lv_obj_t *s_lbl_th_val[12] = {0};
static lv_obj_t *s_lbl_th_save = NULL;
static lv_timer_t *s_th_save_timer = NULL;

/* Active State Tracking */
static uint8_t s_active_trip_idx = 0;
static float s_trip_dist[2] = {0.0f, 0.0f};
static float s_avg_fuel_val = 0.0f;

/* Settings State Tracking */
static gt86_ui_settings_t s_settings = {
    .day_brightness   = 100,
    .night_brightness = 50,
    .headlights_on    = false,
    .ble_streaming_en = true,
    .wifi_en          = false,
    .can_sim_en       = false,
    .usb_flash_en     = false,
    .trip_auto_reset  = 2,
    .car_model        = 0
};

static gt86_settings_callbacks_t s_callbacks = {0};

/* Drivetrain & Tire Calibration State (ZN6 4.100 + 215/45R17 stock defaults) */
static gt86_ui_drivetrain_t s_drivetrain = {
    .gear_ratio_m    = { 3626, 2188, 1541, 1213, 1000, 767 },
    .final_drive_m   = 4100,
    .tire_width_mm   = 215,
    .tire_aspect_pct = 45,
    .tire_rim_in     = 17
};

/* Warning & Threshold Calibration State (GT86 defaults) */
static const gt86_ui_thresholds_t s_thresholds_default = {
    .water_cold_c    = 75,
    .water_warn_c    = 105,
    .water_danger_c  = 110,
    .oil_cold_c      = 60,
    .oil_warn_c      = 115,
    .oil_danger_c    = 125,
    .oilp_low_x10    = 9,
    .oilp_high_x10   = 55,
    .fuel_warn_pct   = 20,
    .fuel_danger_pct = 10,
    .rpm_warn_x100   = 60,
    .rpm_max_x100    = 74
};

static gt86_ui_thresholds_t s_thresholds = {
    .water_cold_c    = 75,
    .water_warn_c    = 105,
    .water_danger_c  = 110,
    .oil_cold_c      = 60,
    .oil_warn_c      = 115,
    .oil_danger_c    = 125,
    .oilp_low_x10    = 9,
    .oilp_high_x10   = 55,
    .fuel_warn_pct   = 20,
    .fuel_danger_pct = 10,
    .rpm_warn_x100   = 60,
    .rpm_max_x100    = 74
};

/* Ceremony Animation State */
static bool s_ceremony_active = false;
static int32_t s_ceremony_progress = 0; /* 0..1000 */
static gt86_telemetry_43_t s_cached_telemetry;
static bool s_has_cached_telemetry = false;
static bool s_has_prev_rendered = false;
static uint32_t s_tile_switch_tick = 0;
static bool s_tile_switch_cooldown = false;
static uint32_t s_last_render_tick = 0;
static bool s_last_render_tick_valid = false;
static uint32_t s_last_text_tick = 0;
static bool s_text_tick_valid = false;
static uint16_t s_main_prev_bar_rpm = 0xFFFFU;
static uint16_t s_track_prev_bar_rpm = 0xFFFFU;
static uint16_t s_wot_prev_bar_rpm = 0xFFFFU;
static int32_t  s_wot_prev_bar_tps = -1;

/* Common Styles */
static lv_style_t s_style_root;
static lv_style_t s_style_zone;
static lv_style_t s_style_grid_zone;
static lv_style_t s_style_bar_bg;
static lv_style_t s_style_title;
static lv_style_t s_style_val;
static lv_style_t s_style_action_btn;

/* Settings Specialized Styles */
static lv_style_t s_style_card_title;
static lv_style_t s_style_sw_bg;
static lv_style_t s_style_sw_indic;
static lv_style_t s_style_sw_knob;

static bool s_styles_init = false;

/* Static divider points (dedicated storage for each line to guarantee lifetime) */
static gt86_ui_point_t s_aux_hdiv[2];
static gt86_ui_point_t s_aux_vdiv[2][2];
static gt86_ui_point_t s_div1[2];
static gt86_ui_point_t s_div2[2];
static gt86_ui_point_t s_div3[2];
static gt86_ui_point_t s_div4[2];
static gt86_ui_point_t s_lslot_vdiv[2];
static gt86_ui_point_t s_lslot_hdiv[4][2];
static gt86_ui_point_t s_gear_vdiv[2];
static gt86_ui_point_t s_amb_vdiv[2];
static gt86_ui_point_t s_gear_hdiv[2];
static gt86_ui_point_t s_pkb_hdiv[2];
static gt86_ui_point_t s_rdiv_tabs[2];
static gt86_ui_point_t s_rdiv1[2];
static gt86_ui_point_t s_rdiv2[2];
static gt86_ui_point_t s_rdiv3[2];
static gt86_ui_point_t s_rdiv4[2];
static gt86_ui_point_t s_c1_div1[2];
static gt86_ui_point_t s_c_sys_div[2];
static gt86_ui_point_t s_c4_div1[2];
static gt86_ui_point_t s_c4_div2[2];
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
static gt86_ui_point_t s_c4_vdiv[2];
#endif
static gt86_ui_point_t s_dt_div1[2];
static gt86_ui_point_t s_dt_div2[2];
static gt86_ui_point_t s_th_div[5][2];

/* ============================================================================
 * Helper Functions
 * ============================================================================ */
static lv_color_t get_warn_color(float val, float caution, float danger, bool is_low_warn)
{
    if (!is_low_warn) {
        if (val >= danger) return COLOR_WARN_DANGER;
        if (val >= caution) return COLOR_WARN_CAUTION;
        return COLOR_WARN_NORMAL;
    } else {
        if (val <= danger) return COLOR_WARN_DANGER;
        if (val <= caution) return COLOR_WARN_CAUTION;
        return COLOR_WARN_NORMAL;
    }
}

static lv_color_t get_temp_warn_color(float val, uint8_t cold_c, uint8_t warn_c, uint8_t danger_c)
{
    if (val <= (float)cold_c) return COLOR_WARN_COLD;
    if (val >= (float)danger_c) return COLOR_WARN_DANGER;
    if (val >= (float)warn_c) return COLOR_WARN_CAUTION;
    return COLOR_WARN_NORMAL;
}

/* Helper functions for float-free decimal formatting (prevents "F" issue in WASM/embedded lv_snprintf) */
static void format_val_1dp(char *buf, size_t buf_len, float val, const char *unit)
{
    if (val < 0.0f) val = 0.0f;
    int32_t val_x10 = (int32_t)(val * 10.0f + 0.5f);
    int32_t integer_part = val_x10 / 10;
    int32_t frac_part = val_x10 % 10;
    if (unit && unit[0]) {
        snprintf(buf, buf_len, "%d.%d %s", (int)integer_part, (int)frac_part, unit);
    } else {
        snprintf(buf, buf_len, "%d.%d", (int)integer_part, (int)frac_part);
    }
}

static void format_val_2dp(char *buf, size_t buf_len, float val, const char *unit)
{
    if (val < 0.0f) val = 0.0f;
    int32_t val_x100 = (int32_t)(val * 100.0f + 0.5f);
    int32_t integer_part = val_x100 / 100;
    int32_t frac_part = val_x100 % 100;
    if (unit && unit[0]) {
        snprintf(buf, buf_len, "%d.%02d %s", (int)integer_part, (int)frac_part, unit);
    } else {
        snprintf(buf, buf_len, "%d.%02d", (int)integer_part, (int)frac_part);
    }
}

static void init_styles_43(void)
{
    if (s_styles_init) return;

    /* Root background */
    lv_style_init(&s_style_root);
    lv_style_set_bg_color(&s_style_root, COLOR_BG_PANEL);
    lv_style_set_bg_opa(&s_style_root, LV_OPA_COVER);
    lv_style_set_border_width(&s_style_root, 0);
    lv_style_set_pad_all(&s_style_root, 0);

    /* Zone container boxes (Settings / Thresholds / Drivetrain tiles) */
    lv_style_init(&s_style_zone);
    lv_style_set_bg_color(&s_style_zone, COLOR_ZONE_BG);
    lv_style_set_bg_opa(&s_style_zone, LV_OPA_COVER);
    lv_style_set_border_color(&s_style_zone, COLOR_ZONE_BORDER);
    lv_style_set_border_width(&s_style_zone, 1);
    lv_style_set_radius(&s_style_zone, 6);
    lv_style_set_pad_all(&s_style_zone, 0);

    /* Tile 1 Excel-style flush grid zone (pure black, sharp 0px radius) */
    lv_style_init(&s_style_grid_zone);
    lv_style_set_bg_color(&s_style_grid_zone, COLOR_BG_PANEL);
    lv_style_set_bg_opa(&s_style_grid_zone, LV_OPA_COVER);
    lv_style_set_border_color(&s_style_grid_zone, COLOR_ZONE_BORDER);
    lv_style_set_border_width(&s_style_grid_zone, 1);
    lv_style_set_radius(&s_style_grid_zone, 0);
    lv_style_set_pad_all(&s_style_grid_zone, 0);

    /* Bar Background (pure 0px sharp rectangle for differential slice updates) */
    lv_style_init(&s_style_bar_bg);
    lv_style_set_bg_color(&s_style_bar_bg, COLOR_BAR_BG);
    lv_style_set_bg_opa(&s_style_bar_bg, LV_OPA_COVER);
    lv_style_set_border_width(&s_style_bar_bg, 0);
    lv_style_set_radius(&s_style_bar_bg, 0);
    lv_style_set_pad_all(&s_style_bar_bg, 0);

    /* Gauge section title and values */
    lv_style_init(&s_style_title);
    lv_style_set_text_color(&s_style_title, COLOR_WARN_NORMAL);
    lv_style_set_text_font(&s_style_title, FONT_TITLE_20);
    lv_style_set_pad_all(&s_style_title, 0);

    lv_style_init(&s_style_val);
    lv_style_set_text_color(&s_style_val, COLOR_WARN_NORMAL);
    lv_style_set_text_align(&s_style_val, LV_TEXT_ALIGN_RIGHT);
    lv_style_set_text_font(&s_style_val, FONT_VAL_32);
    lv_style_set_pad_all(&s_style_val, 0);

    /* Action button style */
    lv_style_init(&s_style_action_btn);
    lv_style_set_bg_color(&s_style_action_btn, COLOR_BTN_BG);
    lv_style_set_bg_opa(&s_style_action_btn, LV_OPA_COVER);
    lv_style_set_border_color(&s_style_action_btn, COLOR_BTN_BORDER);
    lv_style_set_border_width(&s_style_action_btn, 1);
    lv_style_set_radius(&s_style_action_btn, 4);
    lv_style_set_pad_all(&s_style_action_btn, 0);

    /* Settings Card Titles */
    lv_style_init(&s_style_card_title);
    lv_style_set_text_color(&s_style_card_title, COLOR_WARN_NORMAL);
    lv_style_set_text_font(&s_style_card_title, FONT_KOR_20);

    /* Switch Background (OFF) */
    lv_style_init(&s_style_sw_bg);
    lv_style_set_bg_color(&s_style_sw_bg, COLOR_BAR_BG);
    lv_style_set_bg_opa(&s_style_sw_bg, LV_OPA_COVER);
    lv_style_set_border_color(&s_style_sw_bg, COLOR_ZONE_BORDER);
    lv_style_set_border_width(&s_style_sw_bg, 1);
    lv_style_set_radius(&s_style_sw_bg, LV_RADIUS_CIRCLE);

    /* Switch Indicator (ON) */
    lv_style_init(&s_style_sw_indic);
    lv_style_set_bg_color(&s_style_sw_indic, COLOR_WARN_CAUTION);
    lv_style_set_bg_opa(&s_style_sw_indic, LV_OPA_COVER);
    lv_style_set_radius(&s_style_sw_indic, LV_RADIUS_CIRCLE);

    /* Switch Knob */
    lv_style_init(&s_style_sw_knob);
    lv_style_set_bg_color(&s_style_sw_knob, COLOR_WARN_NORMAL);
    lv_style_set_bg_opa(&s_style_sw_knob, LV_OPA_COVER);
    lv_style_set_radius(&s_style_sw_knob, LV_RADIUS_CIRCLE);
    lv_style_set_pad_all(&s_style_sw_knob, -2);

    s_styles_init = true;
}

static inline bool vbar_color_diff(lv_color_t c1, lv_color_t c2)
{
    return (c1.red != c2.red) || (c1.green != c2.green) || (c1.blue != c2.blue);
}

static int32_t vbar_val_to_px(int32_t val, int32_t min_v, int32_t max_v, int32_t total_h)
{
    if (total_h <= 0 || max_v <= min_v) return 0;
    if (val <= min_v) return 0;
    if (val >= max_v) return total_h;
    return (int32_t)(((int64_t)(val - min_v) * total_h) / (max_v - min_v));
}

/* OEM Automotive ((P)) Parking Brake Vector Icon Draw Callback */
static void pkb_icon_draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    if (!obj || !layer) return;

    lv_area_t c;
    lv_obj_get_coords(obj, &c);
    int32_t cx = (c.x1 + c.x2) / 2;
    int32_t cy = (c.y1 + c.y2) / 2;
    lv_color_t col = s_pkb_icon_on ? COLOR_WARN_DANGER : lv_color_hex(0x2B2F36);

    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center.x = cx;
    arc.center.y = cy;
    arc.color    = col;
    arc.opa      = LV_OPA_COVER;
    arc.rounded  = 1;

    /* Inner full circle */
    arc.radius      = 11;
    arc.width       = 2;
    arc.start_angle = 0;
    arc.end_angle   = 360;
    lv_draw_arc(layer, &arc);

    /* Left & right brake shoe arcs: ( ) */
    arc.radius      = 16;
    arc.width       = 3;
    arc.start_angle = 135;
    arc.end_angle   = 225;
    lv_draw_arc(layer, &arc);

    arc.start_angle = 315;
    arc.end_angle   = 45;
    lv_draw_arc(layer, &arc);
}

/* OEM Automotive Padlock (Door Lock / Unlock) Vector Icon Draw Callback */
static void door_icon_draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    if (!obj || !layer) return;

    lv_area_t c;
    lv_obj_get_coords(obj, &c);
    int32_t cx = (c.x1 + c.x2) / 2;
    int32_t cy = (c.y1 + c.y2) / 2;

    lv_color_t col = (s_door_icon_state == 2) ? lv_color_hex(0x00E676)
                   : (s_door_icon_state == 1) ? COLOR_WARN_CAUTION
                   : lv_color_hex(0x2B2F36);

    /* Shackle arc */
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center.x    = cx;
    arc.center.y    = (s_door_icon_state == 1) ? (cy - 5) : (cy - 3);
    arc.radius      = 6;
    arc.width       = 2;
    arc.color       = col;
    arc.opa         = LV_OPA_COVER;
    arc.rounded     = 1;
    arc.start_angle = 180;
    arc.end_angle   = (s_door_icon_state == 1) ? 325 : 360;
    lv_draw_arc(layer, &arc);

    /* Lock body outline */
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa       = LV_OPA_TRANSP;
    rect.border_color = col;
    rect.border_opa   = LV_OPA_COVER;
    rect.border_width = 2;
    rect.radius       = 2;
    lv_area_t body = { cx - 8, cy - 1, cx + 8, cy + 11 };
    lv_draw_rect(layer, &rect, &body);

    /* Keyhole dot */
    lv_draw_rect_dsc_t dot;
    lv_draw_rect_dsc_init(&dot);
    dot.bg_color     = col;
    dot.bg_opa       = LV_OPA_COVER;
    dot.border_width = 0;
    dot.radius       = 1;
    lv_area_t kh = { cx - 1, cy + 4, cx + 1, cy + 6 };
    lv_draw_rect(layer, &dot, &kh);
}

static void vbar_draw_event_cb(lv_event_t *e)
{
    gt86_vbar_state_t *st = (gt86_vbar_state_t *)lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_target_obj(e);
    if (!st || !obj) return;
    if (st->fill_px <= 0 && !st->cold_band_en) return;

    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    int32_t bar_h = lv_area_get_height(&coords);
    if (bar_h <= 0) return;
    int32_t fill_px = (st->fill_px > bar_h) ? bar_h : st->fill_px;
    if (fill_px < 0) fill_px = 0;
    int32_t y2_bot = coords.y2;

    lv_layer_t *draw_target = lv_event_get_layer(e);
    if (!draw_target) return;

    lv_draw_rect_dsc_t rect_dsc;
    lv_draw_rect_dsc_init(&rect_dsc);
    rect_dsc.radius = 0;
    rect_dsc.bg_opa = LV_OPA_COVER;
    rect_dsc.border_width = 0;

    if (!st->zone_mode || st->cold_override) {
        if (fill_px <= 0) return;
        lv_area_t seg = {
            .x1 = coords.x1,
            .y1 = y2_bot - fill_px + 1,
            .x2 = coords.x2,
            .y2 = y2_bot
        };
        rect_dsc.bg_color = st->solid_col;
        lv_draw_rect(draw_target, &rect_dsc, &seg);
        return;
    }

    int32_t p1 = vbar_val_to_px(st->thresh1_v, st->min_v, st->max_v, bar_h);
    int32_t p2 = vbar_val_to_px(st->thresh2_v, st->min_v, st->max_v, bar_h);
    if (p2 < p1) p2 = p1;

    /* Cold-oil caution guide band (matching AE86 dial's LV_OPA_50 amber zone) */
    if (st->cold_band_en && p2 > p1) {
        lv_area_t band = {
            .x1 = coords.x1,
            .y1 = y2_bot - p2 + 1,
            .x2 = coords.x2,
            .y2 = y2_bot - p1
        };
        rect_dsc.bg_color = COLOR_WARN_CAUTION;
        rect_dsc.bg_opa = LV_OPA_50;
        lv_draw_rect(draw_target, &rect_dsc, &band);
        rect_dsc.bg_opa = LV_OPA_COVER;
    }

    if (fill_px <= 0) return;

    const lv_color_t cols[3] = {
        st->reverse_zone ? COLOR_WARN_DANGER : COLOR_WARN_NORMAL,
        COLOR_WARN_CAUTION,
        st->reverse_zone ? COLOR_WARN_NORMAL : COLOR_WARN_DANGER
    };
    const int32_t bounds[4] = { 0, p1, p2, bar_h };

    for (int b = 0; b < 3; b++) {
        int32_t lo = bounds[b];
        int32_t hi = (bounds[b + 1] < fill_px) ? bounds[b + 1] : fill_px;
        if (hi <= lo) continue;
        lv_area_t seg = {
            .x1 = coords.x1,
            .y1 = y2_bot - hi + 1,
            .x2 = coords.x2,
            .y2 = y2_bot - lo
        };
        rect_dsc.bg_color = cols[b];
        lv_draw_rect(draw_target, &rect_dsc, &seg);
    }
}

static void vbar_invalidate_diff(lv_obj_t *obj, int32_t old_fill, int32_t new_fill)
{
    if (!obj || old_fill == new_fill) return;
    int32_t min_px = (old_fill < new_fill) ? old_fill : new_fill;
    int32_t max_px = (old_fill > new_fill) ? old_fill : new_fill;
    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    lv_area_t dirty = {
        .x1 = coords.x1,
        .x2 = coords.x2,
        .y1 = coords.y2 - max_px + 1,
        .y2 = coords.y2 - min_px
    };
    lv_obj_invalidate_area(obj, &dirty);
}

static int32_t vbar_next_smooth_fill(int32_t old_fill, int32_t target_fill)
{
    int32_t diff = target_fill - old_fill;
    int32_t adiff = (diff >= 0) ? diff : -diff;
    int32_t step = (adiff <= 6) ? 1 : ((adiff + 3) / 4);
    return (diff > 0) ? (old_fill + step) : (old_fill - step);
}

static void vbar_smooth_timer_cb(lv_timer_t *t)
{
    if (!s_tileview || s_ceremony_active) {
        if (t) lv_timer_pause(t);
        return;
    }

    if (gt86_ui_43_get_active_tile() != GT86_TILE_GAUGES) {
        for (int i = 0; i < 5; i++) {
            s_vbars[i].fill_px = s_vbars[i].target_px;
        }
        if (t) lv_timer_pause(t);
        return;
    }

    bool any_pending = false;
    for (int i = 0; i < 5; i++) {
        gt86_vbar_state_t *st = &s_vbars[i];
        if (!st->obj || !st->smooth_px || st->fill_px == st->target_px) continue;

        int32_t old_fill = st->fill_px;
        int32_t new_fill = vbar_next_smooth_fill(old_fill, st->target_px);
        st->fill_px = new_fill;
        vbar_invalidate_diff(st->obj, old_fill, new_fill);

        if (new_fill != st->target_px) {
            any_pending = true;
        }
    }

    if (!any_pending && t) {
        lv_timer_pause(t);
    }
}

/* Compute progressive cold-oil amber RPM start threshold:
 * - oil_temp <= oil_cold_c       : full yellow band [3000 .. rpm_red]
 * - oil_cold_c < oil_temp < 75 C : linear shrink from 3000 -> rpm_red (50 RPM steps)
 * - oil_temp >= 75 C             : band disabled (returns false) */
static bool gt86_calc_cold_rpm_band(float oil_temp_c, int32_t rpm_red, int32_t *out_limit_rpm)
{
    float cold_c = (float)s_thresholds.oil_cold_c;
    if (rpm_red <= (int32_t)GT86_COLD_LIMIT_RPM) {
        if (out_limit_rpm) *out_limit_rpm = rpm_red;
        return false;
    }
    if (oil_temp_c <= cold_c) {
        if (out_limit_rpm) *out_limit_rpm = (int32_t)GT86_COLD_LIMIT_RPM;
        return true;
    }
    if (cold_c < GT86_OIL_WARM_END_C && oil_temp_c < GT86_OIL_WARM_END_C) {
        float frac = (oil_temp_c - cold_c) / (GT86_OIL_WARM_END_C - cold_c);
        int32_t span = rpm_red - (int32_t)GT86_COLD_LIMIT_RPM;
        int32_t lim  = (int32_t)GT86_COLD_LIMIT_RPM + (int32_t)(frac * (float)span + 0.5f);
        lim = ((lim + 25) / 50) * 50;
        if (lim < rpm_red) {
            if (out_limit_rpm) *out_limit_rpm = lim;
            return true;
        }
    }
    if (out_limit_rpm) *out_limit_rpm = rpm_red;
    return false;
}

static bool vbar_set_range(gt86_vbar_state_t *st, int32_t min_v, int32_t max_v)
{
    if (!st) return false;
    if (st->min_v == min_v && st->max_v == max_v) return false;
    st->min_v = min_v;
    st->max_v = max_v;
    return true;
}

static void vbar_set_state(gt86_vbar_state_t *st, int32_t val, bool cold_override,
                           int32_t t1, int32_t t2, lv_color_t solid_col, bool force_redraw)
{
    if (!st || !st->obj) return;

    lv_area_t coords;
    lv_obj_get_coords(st->obj, &coords);
    int32_t coords_h = lv_area_get_height(&coords);
    int32_t bar_h = (coords_h > 0) ? coords_h : lv_obj_get_style_height(st->obj, 0);
    int32_t new_target = vbar_val_to_px(val, st->min_v, st->max_v, bar_h);
    int32_t old_fill = st->fill_px;

    bool need_full = force_redraw ||
                     (st->cold_override != cold_override) ||
                     (st->thresh1_v != t1) || (st->thresh2_v != t2) ||
                     ((!st->zone_mode || cold_override) && vbar_color_diff(st->solid_col, solid_col));

    st->target_px     = new_target;
    st->cold_override = cold_override;
    st->thresh1_v     = t1;
    st->thresh2_v     = t2;
    st->solid_col     = solid_col;

    bool snap = force_redraw || s_ceremony_active || (coords_h <= 0) || !st->smooth_px;
    if (snap) {
        st->fill_px = new_target;
        if (need_full || coords_h <= 0) {
            lv_obj_invalidate(st->obj);
        } else {
            vbar_invalidate_diff(st->obj, old_fill, new_target);
        }
        return;
    }

    if (old_fill != new_target) {
        int32_t next_fill = vbar_next_smooth_fill(old_fill, new_target);
        st->fill_px = next_fill;
        if (need_full) {
            lv_obj_invalidate(st->obj);
        } else {
            vbar_invalidate_diff(st->obj, old_fill, next_fill);
        }
        if (next_fill != new_target) {
            if (!s_vbar_smooth_timer) {
                s_vbar_smooth_timer = lv_timer_create(vbar_smooth_timer_cb, 33, NULL);
            } else {
                lv_timer_reset(s_vbar_smooth_timer);
                lv_timer_resume(s_vbar_smooth_timer);
            }
        }
    } else if (need_full) {
        lv_obj_invalidate(st->obj);
    }
}

static lv_obj_t *create_diff_rect_bar(lv_obj_t *parent, int32_t x, int32_t y,
                                      int32_t w, int32_t h, gt86_vbar_state_t *st,
                                      int32_t min_v, int32_t max_v, bool zone_mode,
                                      bool reverse_zone, bool smooth_px)
{
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_set_pos(bar, x, y);
    lv_obj_set_size(bar, w, h);
    lv_obj_add_style(bar, &s_style_bar_bg, 0);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_clickable(bar, false);

    st->obj           = bar;
    st->min_v         = min_v;
    st->max_v         = max_v;
    st->fill_px       = 0;
    st->target_px     = 0;
    st->smooth_px     = smooth_px;
    st->zone_mode     = zone_mode;
    st->reverse_zone  = reverse_zone;
    st->cold_override = false;
    st->cold_band_en  = false;
    st->thresh1_v     = 0;
    st->thresh2_v     = 0;
    st->solid_col     = COLOR_WARN_NORMAL;

    lv_obj_add_event_cb(bar, vbar_draw_event_cb, LV_EVENT_DRAW_MAIN, st);
    return bar;
}

/* Place title and value (plus optional smaller unit label) directly in a flush grid cell */
static lv_obj_t *create_grid_cell(lv_obj_t *parent, int32_t x, int32_t y, int32_t w,
                                  int32_t title_y_ofs, const lv_font_t *title_font,
                                  lv_color_t title_col, const char *title,
                                  int32_t val_y_ofs, const lv_font_t *val_font,
                                  lv_color_t val_col, const char *def_val,
                                  const char *unit_text, const lv_font_t *unit_font)
{
    lv_obj_t *lbl_title = lv_label_create(parent);
    lv_label_set_text(lbl_title, title);
    lv_obj_set_pos(lbl_title, x, y + title_y_ofs);
    lv_obj_set_width(lbl_title, w);
    lv_obj_set_style_text_align(lbl_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(lbl_title, title_font, 0);
    lv_obj_set_style_text_color(lbl_title, title_col, 0);

    if (unit_text && unit_text[0] && unit_font) {
        lv_obj_t *row = lv_obj_create(parent);
        lv_obj_set_pos(row, x, y + val_y_ofs);
        lv_obj_set_size(row, w, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_pad_column(row, UI_SCALE_X(3), 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, false);

        lv_obj_t *lbl_val = lv_label_create(row);
        lv_label_set_text(lbl_val, def_val);
        lv_obj_set_style_text_font(lbl_val, val_font, 0);
        lv_obj_set_style_text_color(lbl_val, val_col, 0);

        lv_obj_t *lbl_unit = lv_label_create(row);
        lv_label_set_text(lbl_unit, unit_text);
        lv_obj_set_style_text_font(lbl_unit, unit_font, 0);
        lv_obj_set_style_text_color(lbl_unit, title_col, 0);
        lv_obj_set_style_pad_bottom(lbl_unit, UI_SCALE_Y(2), 0);
        return lbl_val;
    }

    lv_obj_t *lbl_val = lv_label_create(parent);
    lv_label_set_text(lbl_val, def_val);
    lv_obj_set_pos(lbl_val, x, y + val_y_ofs);
    lv_obj_set_width(lbl_val, w);
    lv_obj_set_style_text_align(lbl_val, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(lbl_val, val_font, 0);
    lv_obj_set_style_text_color(lbl_val, val_col, 0);

    return lbl_val;
}

static void add_grid_line(lv_obj_t *parent, gt86_ui_point_t pts[2],
                          int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    pts[0].x = UI_SCALE_X(x1);
    pts[0].y = UI_SCALE_Y(y1);
    pts[1].x = UI_SCALE_X(x2);
    pts[1].y = UI_SCALE_Y(y2);
    lv_obj_t *line = lv_line_create(parent);
    lv_line_set_points(line, pts, 2);
    lv_obj_set_style_line_color(line, COLOR_DIVIDER, 0);
}

static void create_trip_cell(lv_obj_t *parent, int32_t cell_y,
                             const char *title, const char *def_val, const char *unit_text,
                             lv_obj_t **out_title, lv_obj_t **out_val)
{
    lv_obj_t *lbl_t = lv_label_create(parent);
    lv_label_set_text(lbl_t, title);
    lv_obj_set_pos(lbl_t, UI_SCALE_X(10), UI_SCALE_Y(cell_y + 10));
    lv_obj_add_style(lbl_t, &s_style_title, 0);
    lv_obj_set_style_text_font(lbl_t, FONT_MINI_14, 0);
    lv_obj_set_style_text_color(lbl_t, COLOR_LABEL_BRIGHT, 0);
    if (out_title) *out_title = lbl_t;

    if (unit_text && unit_text[0]) {
        lv_obj_t *lbl_u = lv_label_create(parent);
        lv_label_set_text(lbl_u, unit_text);
        lv_obj_set_pos(lbl_u, UI_SCALE_X(10), UI_SCALE_Y(cell_y + 12));
        lv_obj_set_width(lbl_u, UI_SCALE_X(140));
        lv_obj_set_style_text_align(lbl_u, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(lbl_u, FONT_DESC_12, 0);
        lv_obj_set_style_text_color(lbl_u, COLOR_TEXT_MUTED, 0);
    }

    lv_obj_t *lbl_v = lv_label_create(parent);
    lv_label_set_text(lbl_v, def_val);
    lv_obj_set_pos(lbl_v, UI_SCALE_X(10), UI_SCALE_Y(cell_y + 38));
    lv_obj_set_width(lbl_v, UI_SCALE_X(140));
    lv_obj_set_style_text_align(lbl_v, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(lbl_v, FONT_VAL_36, 0);
    lv_obj_set_style_text_color(lbl_v, COLOR_WARN_NORMAL, 0);
    if (out_val) *out_val = lbl_v;
}

/* ============================================================================
 * Settings Dynamic UI Refresh Functions
 * ============================================================================ */
static void update_mode_badge(void)
{
    if (!s_lbl_mode_badge || !s_badge_mode) return;

    if (s_settings.headlights_on) {
        if (s_dot_mode_badge) {
            lv_obj_set_style_bg_color(s_dot_mode_badge, COLOR_ACCENT_CYAN, 0);
            lv_obj_set_style_shadow_color(s_dot_mode_badge, COLOR_ACCENT_CYAN, 0);
            lv_obj_set_style_shadow_width(s_dot_mode_badge, 8, 0);
            lv_obj_set_style_shadow_spread(s_dot_mode_badge, 2, 0);
        }
        lv_label_set_text(s_lbl_mode_badge, "야간");
        lv_obj_set_style_text_color(s_lbl_mode_badge, COLOR_ACCENT_CYAN, 0);
        lv_obj_set_style_border_color(s_badge_mode, COLOR_ACCENT_CYAN, 0);
    } else {
        if (s_dot_mode_badge) {
            lv_obj_set_style_bg_color(s_dot_mode_badge, COLOR_WARN_CAUTION, 0);
            lv_obj_set_style_shadow_color(s_dot_mode_badge, COLOR_WARN_CAUTION, 0);
            lv_obj_set_style_shadow_width(s_dot_mode_badge, 8, 0);
            lv_obj_set_style_shadow_spread(s_dot_mode_badge, 2, 0);
        }
        lv_label_set_text(s_lbl_mode_badge, "주간");
        lv_obj_set_style_text_color(s_lbl_mode_badge, COLOR_WARN_CAUTION, 0);
        lv_obj_set_style_border_color(s_badge_mode, COLOR_WARN_CAUTION, 0);
    }
}

static void update_day_brightness_label(uint8_t val)
{
    if (!s_lbl_day_val) return;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", (int)val);
    lv_label_set_text(s_lbl_day_val, buf);
    update_mode_badge();
}

static void update_comm_mode_ui(void)
{
    int mode = s_settings.wifi_en ? 2 : (s_settings.ble_streaming_en ? 1 : 0);

    if (s_lbl_comm_status) {
        if (mode == 2) {
            lv_label_set_text(s_lbl_comm_status, "Wi-Fi (OTA) 활성");
            lv_obj_set_style_text_color(s_lbl_comm_status, COLOR_ACCENT_CYAN, 0);
        } else if (mode == 1) {
            lv_label_set_text(s_lbl_comm_status, "BLE 50Hz 활성");
            lv_obj_set_style_text_color(s_lbl_comm_status, COLOR_ACCENT_GREEN, 0);
        } else {
            lv_label_set_text(s_lbl_comm_status, "모든 무선 OFF");
            lv_obj_set_style_text_color(s_lbl_comm_status, COLOR_TEXT_MUTED, 0);
        }
    }

    for (int i = 0; i < 3; i++) {
        if (!s_btn_comm_mode[i] || !s_lbl_comm_mode[i]) continue;
        if (i == mode) {
            lv_color_t bg = (i == 2) ? lv_color_hex(0x0A2636) :
                            (i == 1) ? lv_color_hex(0x0B2E22) : lv_color_hex(0x283244);
            lv_color_t fg = (i == 2) ? COLOR_ACCENT_CYAN :
                            (i == 1) ? COLOR_ACCENT_GREEN : COLOR_WARN_NORMAL;
            lv_color_t bd = (i == 0) ? COLOR_TEXT_MUTED : fg;
            lv_obj_set_style_bg_color(s_btn_comm_mode[i], bg, 0);
            lv_obj_set_style_border_color(s_btn_comm_mode[i], bd, 0);
            lv_obj_set_style_text_color(s_lbl_comm_mode[i], fg, 0);
        } else {
            lv_obj_set_style_bg_color(s_btn_comm_mode[i], COLOR_BTN_BG, 0);
            lv_obj_set_style_border_color(s_btn_comm_mode[i], COLOR_BTN_BORDER, 0);
            lv_obj_set_style_text_color(s_lbl_comm_mode[i], COLOR_BTN_MUTED, 0);
        }
    }
}

#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
static void update_can_sim_status_label(bool en)
{
    if (!s_lbl_can_sim_status) return;
    if (en) {
        lv_label_set_text(s_lbl_can_sim_status, "시뮬 활성");
        lv_obj_set_style_text_color(s_lbl_can_sim_status, COLOR_WARN_CAUTION, 0);
    } else {
        lv_label_set_text(s_lbl_can_sim_status, "실차 CAN");
        lv_obj_set_style_text_color(s_lbl_can_sim_status, COLOR_ACCENT_CYAN, 0);
    }
}

static void update_test_night_btn(void)
{
    if (!s_btn_test_night || !s_lbl_test_night) return;
    if (s_settings.headlights_on) {
        lv_label_set_text(s_lbl_test_night, "야간 테스트: ON");
        lv_obj_set_style_text_color(s_lbl_test_night, COLOR_ACCENT_CYAN, 0);
        lv_obj_set_style_border_color(s_btn_test_night, COLOR_ACCENT_CYAN, 0);
    } else {
        lv_label_set_text(s_lbl_test_night, "야간 테스트: OFF");
        lv_obj_set_style_text_color(s_lbl_test_night, COLOR_BTN_TEXT, 0);
        lv_obj_set_style_border_color(s_btn_test_night, COLOR_BTN_BORDER, 0);
    }
}
#endif



/* ============================================================================
 * Event Callbacks
 * ============================================================================ */
static void tab_click_event_cb(lv_event_t *e)
{
    if (!e) return;
    uintptr_t arg = (uintptr_t)lv_event_get_user_data(e);
    uint8_t trip_idx = (arg == 2U) ? (uint8_t)(s_active_trip_idx ^ 1U) : (uint8_t)arg;
    gt86_ui_43_switch_trip(trip_idx);
    if (s_callbacks.on_trip_switched) {
        s_callbacks.on_trip_switched(trip_idx);
    }
}

static void reset_trip_avg_click_event_cb(lv_event_t *e)
{
    (void)e;
    gt86_ui_43_reset_trip_and_avg();
}

static uint8_t snap_brightness_pct(uint8_t pct)
{
    uint8_t snapped = (uint8_t)(((pct + 5U) / 10U) * 10U);
    if (snapped < 10U) snapped = 10U;
    if (snapped > 100U) snapped = 100U;
    return snapped;
}

static void brightness_step_btn_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;

    int32_t delta = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int32_t cur = (int32_t)snap_brightness_pct(s_settings.day_brightness);
    int32_t next_i = cur + delta;
    if (next_i < 10) next_i = 10;
    if (next_i > 100) next_i = 100;
    uint8_t next = (uint8_t)next_i;
    if (next == s_settings.day_brightness) return;

    s_settings.day_brightness   = next;
    s_settings.night_brightness = next;
    update_day_brightness_label(next);

    if (s_callbacks.on_brightness_changed) {
        s_callbacks.on_brightness_changed(next, false);
    }
}

static void tileview_gesture_event_cb(lv_event_t *e)
{
    (void)e;
    if (s_dtc_overlay && !lv_obj_is_hidden(s_dtc_overlay)) {
        return;
    }
    if (s_wot_logs_overlay && !lv_obj_is_hidden(s_wot_logs_overlay)) {
        return;
    }
    if (s_sniffer_overlay && !lv_obj_is_hidden(s_sniffer_overlay)) {
        return;
    }
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;

    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    uint8_t cur = gt86_ui_43_get_active_tile();
    uint8_t next = cur;

    if (cur == GT86_TILE_GAUGES) {
        if (dir == LV_DIR_RIGHT) next = GT86_TILE_SETTINGS;
        else if (dir == LV_DIR_LEFT) next = GT86_TILE_TRACK;
        else if (dir == LV_DIR_TOP) next = GT86_TILE_WOT;
    } else if (cur == GT86_TILE_WOT) {
        if (dir == LV_DIR_BOTTOM) next = GT86_TILE_GAUGES;
    } else if (cur == GT86_TILE_TRACK) {
        if (dir == LV_DIR_RIGHT) next = GT86_TILE_GAUGES;
    } else if (cur == GT86_TILE_SETTINGS) {
        if (dir == LV_DIR_LEFT) next = GT86_TILE_GAUGES;
        else if (dir == LV_DIR_TOP) next = GT86_TILE_THRESHOLDS;
    } else if (cur == GT86_TILE_THRESHOLDS) {
        if (dir == LV_DIR_LEFT) next = GT86_TILE_GAUGES;
        else if (dir == LV_DIR_BOTTOM) next = GT86_TILE_SETTINGS;
        else if (dir == LV_DIR_TOP) next = GT86_TILE_DRIVETRAIN;
    } else if (cur == GT86_TILE_DRIVETRAIN) {
        if (dir == LV_DIR_LEFT) next = GT86_TILE_GAUGES;
        else if (dir == LV_DIR_BOTTOM) next = GT86_TILE_THRESHOLDS;
    } else if (cur == GT86_TILE_VEHICLE_CTRL) {
        if (dir == LV_DIR_BOTTOM) next = GT86_TILE_SETTINGS;
        else if (dir == LV_DIR_LEFT) next = GT86_TILE_GAUGES;
    }

    if (next != cur) {
        lv_indev_wait_release(indev);
        gt86_ui_43_set_active_tile(next, false);
    }
}

static void comm_mode_btn_click_cb(lv_event_t *e)
{
    int mode = (int)(intptr_t)lv_event_get_user_data(e);
    bool next_ble = (mode == 1);
    bool next_wifi = (mode == 2);

    bool ble_changed = (s_settings.ble_streaming_en != next_ble);
    bool wifi_changed = (s_settings.wifi_en != next_wifi);
    if (!ble_changed && !wifi_changed) return;

    s_settings.ble_streaming_en = next_ble;
    s_settings.wifi_en = next_wifi;
    update_comm_mode_ui();

    if (next_wifi) {
        if (ble_changed && s_callbacks.on_ble_toggled) {
            s_callbacks.on_ble_toggled(false);
        }
        if (wifi_changed && s_callbacks.on_wifi_toggled) {
            s_callbacks.on_wifi_toggled(true);
        }
    } else if (next_ble) {
        if (wifi_changed && s_callbacks.on_wifi_toggled) {
            s_callbacks.on_wifi_toggled(false);
        }
        if (ble_changed && s_callbacks.on_ble_toggled) {
            s_callbacks.on_ble_toggled(true);
        }
    } else {
        if (ble_changed && s_callbacks.on_ble_toggled) {
            s_callbacks.on_ble_toggled(false);
        }
        if (wifi_changed && s_callbacks.on_wifi_toggled) {
            s_callbacks.on_wifi_toggled(false);
        }
    }
}

static void usb_disk_btn_click_cb(lv_event_t *e)
{
    (void)e;
    if (s_lbl_can_diag_state) {
        lv_label_set_text(s_lbl_can_diag_state,
                          s_usb_disk_active ? "USB 디스크 종료" : "USB 디스크 연결중");
        lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_WARN_CAUTION, 0);
    }
    if (s_callbacks.on_usb_disk_toggle) {
        s_callbacks.on_usb_disk_toggle();
    }
}

static void update_trip_auto_reset_btn(void)
{
    if (!s_lbl_trip_auto_reset) return;
    switch (s_settings.trip_auto_reset) {
        case 0:
            lv_label_set_text(s_lbl_trip_auto_reset, "Trip A 초기화: 없음");
            lv_obj_set_style_text_color(s_lbl_trip_auto_reset, lv_color_hex(0x9BA3AE), 0);
            break;
        case 1:
            lv_label_set_text(s_lbl_trip_auto_reset, "Trip A 초기화: 시동 시");
            lv_obj_set_style_text_color(s_lbl_trip_auto_reset, COLOR_ACCENT_CYAN, 0);
            break;
        default:
            lv_label_set_text(s_lbl_trip_auto_reset, "Trip A 초기화: 주유 시");
            lv_obj_set_style_text_color(s_lbl_trip_auto_reset, COLOR_WARN_CAUTION, 0);
            break;
    }
}

static void trip_auto_reset_click_cb(lv_event_t *e)
{
    (void)e;
    s_settings.trip_auto_reset = (uint8_t)((s_settings.trip_auto_reset + 1U) % 3U);
    update_trip_auto_reset_btn();
    if (s_callbacks.on_trip_auto_reset_changed) {
        s_callbacks.on_trip_auto_reset_changed(s_settings.trip_auto_reset);
    }
}

static void reset_peaks_click_cb(lv_event_t *e)
{
    (void)e;
    gt86_ui_43_reset_peaks();
}

static void update_car_model_ui(void)
{
    uint8_t model = (s_settings.car_model == 1U) ? 1U : 0U;

    if (s_lbl_header_title) {
        lv_label_set_text(s_lbl_header_title,
                          (model == 1U) ? "GR86 시스템 설정" : "GT86 시스템 설정");
    }

    if (s_lbl_car_status) {
        if (model == 1U) {
            lv_label_set_text(s_lbl_car_status, "GR86 (ZN8) CAN");
            lv_obj_set_style_text_color(s_lbl_car_status, COLOR_WARN_DANGER, 0);
        } else {
            lv_label_set_text(s_lbl_car_status, "GT86 (ZN6) CAN");
            lv_obj_set_style_text_color(s_lbl_car_status, COLOR_ACCENT_CYAN, 0);
        }
    }

    for (int i = 0; i < 2; i++) {
        if (!s_btn_car_model[i] || !s_lbl_car_model[i]) continue;
        if ((uint8_t)i == model) {
            lv_color_t bg = (i == 1) ? lv_color_hex(0x360E16) : lv_color_hex(0x0A2636);
            lv_color_t fg = (i == 1) ? COLOR_WARN_DANGER : COLOR_ACCENT_CYAN;
            lv_obj_set_style_bg_color(s_btn_car_model[i], bg, 0);
            lv_obj_set_style_border_color(s_btn_car_model[i], fg, 0);
            lv_obj_set_style_text_color(s_lbl_car_model[i], fg, 0);
        } else {
            lv_obj_set_style_bg_color(s_btn_car_model[i], COLOR_BTN_BG, 0);
            lv_obj_set_style_border_color(s_btn_car_model[i], COLOR_BTN_BORDER, 0);
            lv_obj_set_style_text_color(s_lbl_car_model[i], COLOR_BTN_MUTED, 0);
        }
    }
}

static void car_model_btn_click_cb(lv_event_t *e)
{
    uint8_t model = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    if (model > 1U) model = 0U;
    if (s_settings.car_model == model) return;

    s_settings.car_model = model;
    update_car_model_ui();

    if (s_callbacks.on_car_model_changed) {
        s_callbacks.on_car_model_changed(model);
    }
}

static void update_wifi_auto_off_ui(void)
{
    uint8_t mode = (s_settings.wifi_auto_off <= 2U) ? s_settings.wifi_auto_off : 0U;
    if (s_lbl_wifi_off_status) {
        if (mode == 1U) {
            lv_label_set_text(s_lbl_wifi_off_status, "미연결 1분 후 끄기");
            lv_obj_set_style_text_color(s_lbl_wifi_off_status, COLOR_ACCENT_CYAN, 0);
        } else if (mode == 2U) {
            lv_label_set_text(s_lbl_wifi_off_status, "미연결 5분 후 끄기");
            lv_obj_set_style_text_color(s_lbl_wifi_off_status, COLOR_ACCENT_CYAN, 0);
        } else {
            lv_label_set_text(s_lbl_wifi_off_status, "미연결 시 유지");
            lv_obj_set_style_text_color(s_lbl_wifi_off_status, COLOR_TEXT_MUTED, 0);
        }
    }

    for (int i = 0; i < 3; i++) {
        if (!s_btn_wifi_off[i] || !s_lbl_wifi_off[i]) continue;
        if ((uint8_t)i == mode) {
            lv_color_t bg = (i == 0) ? lv_color_hex(0x1E2530) : lv_color_hex(0x0A2636);
            lv_color_t fg = (i == 0) ? COLOR_WARN_NORMAL : COLOR_ACCENT_CYAN;
            lv_obj_set_style_bg_color(s_btn_wifi_off[i], bg, 0);
            lv_obj_set_style_border_color(s_btn_wifi_off[i], fg, 0);
            lv_obj_set_style_text_color(s_lbl_wifi_off[i], fg, 0);
        } else {
            lv_obj_set_style_bg_color(s_btn_wifi_off[i], COLOR_BTN_BG, 0);
            lv_obj_set_style_border_color(s_btn_wifi_off[i], COLOR_BTN_BORDER, 0);
            lv_obj_set_style_text_color(s_lbl_wifi_off[i], COLOR_BTN_MUTED, 0);
        }
    }
}

static void wifi_auto_off_btn_click_cb(lv_event_t *e)
{
    uint8_t mode = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    if (mode > 2U) mode = 0U;
    if (s_settings.wifi_auto_off == mode) return;

    s_settings.wifi_auto_off = mode;
    update_wifi_auto_off_ui();

    if (s_callbacks.on_wifi_auto_off_changed) {
        s_callbacks.on_wifi_auto_off_changed(mode);
    }
}

/* (Demo/Test Night UI controls removed from Settings Card 4 in v2 DTC layout) */



/* ============================================================================
 * Drivetrain & Tire Calibration Helpers & Callbacks
 * ============================================================================ */
static float dt_calc_tire_diam_mm(uint16_t width_mm, uint8_t aspect_pct, uint8_t rim_in)
{
    float rim_mm = (float)rim_in * 25.4f;
    float sidewall_mm = (float)width_mm * ((float)aspect_pct / 100.0f);
    return rim_mm + 2.0f * sidewall_mm;
}

float gt86_ui_43_calc_tire_circumference_m(uint16_t width_mm, uint8_t aspect_pct, uint8_t rim_in)
{
    return (dt_calc_tire_diam_mm(width_mm, aspect_pct, rim_in) / 1000.0f) * 3.14159265f;
}

static void dt_clamp_cfg(gt86_ui_drivetrain_t *cfg)
{
    static const uint16_t def_gears[6] = { 3626, 2188, 1541, 1213, 1000, 767 };
    for (int i = 0; i < 6; i++) {
        if (cfg->gear_ratio_m[i] == 0) cfg->gear_ratio_m[i] = def_gears[i];
        if (cfg->gear_ratio_m[i] < 500)  cfg->gear_ratio_m[i] = 500;
        if (cfg->gear_ratio_m[i] > 5000) cfg->gear_ratio_m[i] = 5000;
    }
    if (cfg->final_drive_m == 0) cfg->final_drive_m = 4100;
    if (cfg->final_drive_m < 2500) cfg->final_drive_m = 2500;
    if (cfg->final_drive_m > 5500) cfg->final_drive_m = 5500;
    if (cfg->tire_width_mm == 0) cfg->tire_width_mm = 215;
    if (cfg->tire_width_mm < 205) cfg->tire_width_mm = 205;
    if (cfg->tire_width_mm > 265) cfg->tire_width_mm = 265;
    if (cfg->tire_aspect_pct == 0) cfg->tire_aspect_pct = 45;
    if (cfg->tire_aspect_pct < 35) cfg->tire_aspect_pct = 35;
    if (cfg->tire_aspect_pct > 60) cfg->tire_aspect_pct = 60;
    if (cfg->tire_rim_in == 0) cfg->tire_rim_in = 17;
    if (cfg->tire_rim_in < 16) cfg->tire_rim_in = 16;
    if (cfg->tire_rim_in > 18) cfg->tire_rim_in = 18;
}

static void dt_refresh_ui(void)
{
    char buf[48];
    float diam_mm = dt_calc_tire_diam_mm(s_drivetrain.tire_width_mm,
                                         s_drivetrain.tire_aspect_pct,
                                         s_drivetrain.tire_rim_in);
    float circ_m = (diam_mm / 1000.0f) * 3.14159265f;
    float final_ratio = (float)s_drivetrain.final_drive_m / 1000.0f;

    for (int i = 0; i < 7; i++) {
        uint16_t val_m = (i < 6) ? s_drivetrain.gear_ratio_m[i] : s_drivetrain.final_drive_m;
        if (s_lbl_dt_ratio_val[i]) {
            snprintf(buf, sizeof(buf), "%u.%03u", (unsigned)(val_m / 1000U), (unsigned)(val_m % 1000U));
            lv_label_set_text(s_lbl_dt_ratio_val[i], buf);
        }
        if (s_lbl_dt_ratio_info[i]) {
            if (i < 6) {
                float gear_ratio = (float)val_m / 1000.0f;
                float spd_3k = (3000.0f / (gear_ratio * final_ratio)) * circ_m * 0.06f;
                snprintf(buf, sizeof(buf), "3k@%dkm/h", (int)(spd_3k + 0.5f));
            } else {
                float g6 = (float)s_drivetrain.gear_ratio_m[5] / 1000.0f;
                float nv = (1000.0f / 60.0f) / circ_m * g6 * final_ratio;
                int32_t nv_x10 = (int32_t)(nv * 10.0f + 0.5f);
                snprintf(buf, sizeof(buf), "N/v: %d.%d", (int)(nv_x10 / 10), (int)(nv_x10 % 10));
            }
            lv_label_set_text(s_lbl_dt_ratio_info[i], buf);
        }
    }

    if (s_lbl_dt_tire_val[0]) {
        snprintf(buf, sizeof(buf), "%u mm", (unsigned)s_drivetrain.tire_width_mm);
        lv_label_set_text(s_lbl_dt_tire_val[0], buf);
    }
    if (s_lbl_dt_tire_val[1]) {
        snprintf(buf, sizeof(buf), "%u %%", (unsigned)s_drivetrain.tire_aspect_pct);
        lv_label_set_text(s_lbl_dt_tire_val[1], buf);
    }
    if (s_lbl_dt_tire_val[2]) {
        snprintf(buf, sizeof(buf), "%u 인치", (unsigned)s_drivetrain.tire_rim_in);
        lv_label_set_text(s_lbl_dt_tire_val[2], buf);
    }

    if (s_lbl_dt_sum_spec) {
        snprintf(buf, sizeof(buf), "규격: %u/%uR%u",
                 (unsigned)s_drivetrain.tire_width_mm,
                 (unsigned)s_drivetrain.tire_aspect_pct,
                 (unsigned)s_drivetrain.tire_rim_in);
        lv_label_set_text(s_lbl_dt_sum_spec, buf);
    }
    if (s_lbl_dt_sum_diam) {
        int32_t d_x10 = (int32_t)(diam_mm * 10.0f + 0.5f);
        snprintf(buf, sizeof(buf), "외경: %d.%d mm", (int)(d_x10 / 10), (int)(d_x10 % 10));
        lv_label_set_text(s_lbl_dt_sum_diam, buf);
    }
    if (s_lbl_dt_sum_circ) {
        int32_t c_x1000 = (int32_t)(circ_m * 1000.0f + 0.5f);
        snprintf(buf, sizeof(buf), "원주: %d.%03d m", (int)(c_x1000 / 1000), (int)(c_x1000 % 1000));
        lv_label_set_text(s_lbl_dt_sum_circ, buf);
    }
    if (s_lbl_dt_sum_rpm) {
        float g6 = (float)s_drivetrain.gear_ratio_m[5] / 1000.0f;
        float rpm_100 = ((100.0f * 1000.0f / 60.0f) / circ_m) * g6 * final_ratio;
        snprintf(buf, sizeof(buf), "6단 @100km/h: %d RPM", (int)(rpm_100 + 0.5f));
        lv_label_set_text(s_lbl_dt_sum_rpm, buf);
    }
}

static void dt_commit_save(void)
{
    if (s_callbacks.on_drivetrain_changed) {
        s_callbacks.on_drivetrain_changed(&s_drivetrain);
    }
    if (s_lbl_dt_save) {
        lv_label_set_text(s_lbl_dt_save, "NVS 저장 완료");
        lv_obj_set_style_text_color(s_lbl_dt_save, COLOR_ACCENT_GREEN, 0);
    }
}

static void dt_save_timer_cb(lv_timer_t *t)
{
    if (t) {
        lv_timer_pause(t);
    }
    dt_commit_save();
}

static void dt_schedule_save(void)
{
    if (s_lbl_dt_save) {
        lv_label_set_text(s_lbl_dt_save, "[ NVS에 저장 ]");
        lv_obj_set_style_text_color(s_lbl_dt_save, COLOR_WARN_CAUTION, 0);
    }
    if (!s_dt_save_timer) {
        s_dt_save_timer = lv_timer_create(dt_save_timer_cb, 500, NULL);
    } else {
        lv_timer_reset(s_dt_save_timer);
        lv_timer_resume(s_dt_save_timer);
    }
}

static void dt_preset_click_cb(lv_event_t *e)
{
    intptr_t preset_id = (intptr_t)lv_event_get_user_data(e);
    static const uint16_t zn6_gears[6] = { 3626, 2188, 1541, 1213, 1000, 767 };
    memcpy(s_drivetrain.gear_ratio_m, zn6_gears, sizeof(zn6_gears));
    s_drivetrain.final_drive_m   = (preset_id == 1) ? 4300 : 4100;
    s_drivetrain.tire_width_mm   = 215;
    s_drivetrain.tire_aspect_pct = 45;
    s_drivetrain.tire_rim_in     = 17;
    dt_refresh_ui();
    dt_schedule_save();
}

static void dt_gear_btn_event_cb(lv_event_t *e)
{
    lv_event_code_t ev = lv_event_get_code(e);
    if (ev != LV_EVENT_SHORT_CLICKED && ev != LV_EVENT_LONG_PRESSED_REPEAT) return;

    int code = (int)(intptr_t)lv_event_get_user_data(e);
    int idx = code >> 1;
    int dir = (code & 1) ? 1 : -1;
    int step = (ev == LV_EVENT_LONG_PRESSED_REPEAT) ? 10 : 1;

    int32_t min_v = (idx < 6) ? 500 : 2500;
    int32_t max_v = (idx < 6) ? 5000 : 5500;
    int32_t cur = (idx < 6) ? (int32_t)s_drivetrain.gear_ratio_m[idx]
                            : (int32_t)s_drivetrain.final_drive_m;
    cur += dir * step;
    if (cur < min_v) cur = min_v;
    if (cur > max_v) cur = max_v;

    if (idx < 6) s_drivetrain.gear_ratio_m[idx] = (uint16_t)cur;
    else s_drivetrain.final_drive_m = (uint16_t)cur;

    dt_refresh_ui();
    dt_schedule_save();
}

static void dt_tire_btn_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) return;

    static const struct { int32_t min_v; int32_t max_v; int32_t step; } limits[3] = {
        { 205, 265, 10 }, /* WIDTH (mm) */
        {  35,  60,  5 }, /* ASPECT (%) */
        {  16,  18,  1 }, /* RIM (in) */
    };
    int code = (int)(intptr_t)lv_event_get_user_data(e);
    int idx = code >> 1;
    int dir = (code & 1) ? 1 : -1;
    if (idx < 0 || idx > 2) return;

    int32_t cur = (idx == 0) ? (int32_t)s_drivetrain.tire_width_mm :
                  (idx == 1) ? (int32_t)s_drivetrain.tire_aspect_pct :
                               (int32_t)s_drivetrain.tire_rim_in;
    cur += dir * limits[idx].step;
    if (cur < limits[idx].min_v) cur = limits[idx].min_v;
    if (cur > limits[idx].max_v) cur = limits[idx].max_v;

    if (idx == 0) s_drivetrain.tire_width_mm = (uint16_t)cur;
    else if (idx == 1) s_drivetrain.tire_aspect_pct = (uint8_t)cur;
    else s_drivetrain.tire_rim_in = (uint8_t)cur;

    dt_refresh_ui();
    dt_schedule_save();
}

static void dt_save_btn_click_cb(lv_event_t *e)
{
    (void)e;
    if (s_dt_save_timer) {
        lv_timer_pause(s_dt_save_timer);
    }
    dt_commit_save();
}

static lv_obj_t *dt_create_btn(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h,
                               const char *txt, const lv_font_t *font, lv_color_t txt_col,
                               lv_event_cb_t cb, bool allow_repeat, intptr_t user_val)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_pos(btn, UI_SCALE_X(x), UI_SCALE_Y(y));
    lv_obj_set_size(btn, UI_SCALE_X(w), UI_SCALE_Y(h));
    lv_obj_add_style(btn, &s_style_action_btn, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_SHORT_CLICKED, (void *)user_val);
    if (allow_repeat) {
        lv_obj_add_event_cb(btn, cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)user_val);
    }
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    lv_obj_center(lbl);
    lv_obj_set_style_text_color(lbl, txt_col, 0);
    lv_obj_set_style_text_font(lbl, font, 0);
    return btn;
}

static void create_drivetrain_tile_43(void)
{
    /* Header Bar (x: 0, y: 0, w: 800, h: 48) */
    lv_obj_t *hdr = lv_obj_create(s_tile_drivetrain);
    lv_obj_set_pos(hdr, UI_SCALE_X(0), UI_SCALE_Y(0));
    lv_obj_set_size(hdr, UI_SCALE_X(800), UI_SCALE_Y(48));
    lv_obj_add_style(hdr, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *lbl_hdr = lv_label_create(hdr);
    lv_label_set_text(lbl_hdr, "구동계 및 타이어 설정");
    lv_obj_align(lbl_hdr, LV_ALIGN_LEFT_MID, UI_SCALE_X(16), 0);
    lv_obj_set_style_text_color(lbl_hdr, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_text_font(lbl_hdr, FONT_KOR_20, 0);

    dt_create_btn(hdr, 542, 6, 120, 36, "[ 4.100 ]", FONT_KOR_12, COLOR_ACCENT_CYAN,
                  dt_preset_click_cb, false, 0);
    dt_create_btn(hdr, 668, 6, 120, 36, "[ 4.300 ]", FONT_KOR_12, COLOR_ACCENT_CYAN,
                  dt_preset_click_cb, false, 1);

    /* Left Card: Gear Ratios & Final Drive (x: 0, y: 47, w: 480, h: 433) */
    lv_obj_t *card_gears = lv_obj_create(s_tile_drivetrain);
    lv_obj_set_pos(card_gears, UI_SCALE_X(0), UI_SCALE_Y(47));
    lv_obj_set_size(card_gears, UI_SCALE_X(480), UI_SCALE_Y(433));
    lv_obj_add_style(card_gears, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(card_gears, false);

    lv_obj_t *lbl_cg = lv_label_create(card_gears);
    lv_label_set_text(lbl_cg, "기어비 및 종감속비");
    lv_obj_set_pos(lbl_cg, UI_SCALE_X(16), UI_SCALE_Y(12));
    lv_obj_add_style(lbl_cg, &s_style_card_title, 0);

    s_dt_div1[0].x = UI_SCALE_X(16);  s_dt_div1[0].y = UI_SCALE_Y(38);
    s_dt_div1[1].x = UI_SCALE_X(464); s_dt_div1[1].y = UI_SCALE_Y(38);
    lv_obj_t *l1 = lv_line_create(card_gears);
    lv_line_set_points(l1, s_dt_div1, 2);
    lv_obj_set_style_line_color(l1, COLOR_DIVIDER, 0);

    static const char *const gear_names[7] = { "1단", "2단", "3단", "4단", "5단", "6단", "종감속" };
    for (int i = 0; i < 7; i++) {
        int32_t row_y = 48 + i * 53;
        lv_obj_t *lbl_name = lv_label_create(card_gears);
        lv_label_set_text(lbl_name, gear_names[i]);
        lv_obj_set_pos(lbl_name, UI_SCALE_X(16), UI_SCALE_Y(row_y + 9));
        lv_obj_set_style_text_font(lbl_name, FONT_KOR_18, 0);
        lv_obj_set_style_text_color(lbl_name, (i == 6) ? COLOR_WARN_CAUTION : COLOR_WARN_NORMAL, 0);

        dt_create_btn(card_gears, 92, row_y, 44, 38, "-", FONT_TITLE_20, COLOR_BTN_TEXT,
                      dt_gear_btn_event_cb, true, (intptr_t)((i << 1) | 0));

        s_lbl_dt_ratio_val[i] = lv_label_create(card_gears);
        lv_obj_set_pos(s_lbl_dt_ratio_val[i], UI_SCALE_X(140), UI_SCALE_Y(row_y + 8));
        lv_obj_set_size(s_lbl_dt_ratio_val[i], UI_SCALE_X(84), UI_SCALE_Y(24));
        lv_obj_set_style_text_align(s_lbl_dt_ratio_val[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_dt_ratio_val[i], FONT_SUB_18, 0);
        lv_obj_set_style_text_color(s_lbl_dt_ratio_val[i], COLOR_WARN_NORMAL, 0);

        dt_create_btn(card_gears, 228, row_y, 44, 38, "+", FONT_TITLE_20, COLOR_BTN_TEXT,
                      dt_gear_btn_event_cb, true, (intptr_t)((i << 1) | 1));

        s_lbl_dt_ratio_info[i] = lv_label_create(card_gears);
        lv_obj_set_pos(s_lbl_dt_ratio_info[i], UI_SCALE_X(282), UI_SCALE_Y(row_y + 10));
        lv_obj_set_size(s_lbl_dt_ratio_info[i], UI_SCALE_X(182), UI_SCALE_Y(22));
        lv_obj_set_style_text_align(s_lbl_dt_ratio_info[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(s_lbl_dt_ratio_info[i], FONT_MINI_14, 0);
        lv_obj_set_style_text_color(s_lbl_dt_ratio_info[i], COLOR_ACCENT_CYAN, 0);
    }

    /* Right Card: Tire Size & Live Summary (x: 479, y: 47, w: 321, h: 433) */
    lv_obj_t *card_tire = lv_obj_create(s_tile_drivetrain);
    lv_obj_set_pos(card_tire, UI_SCALE_X(479), UI_SCALE_Y(47));
    lv_obj_set_size(card_tire, UI_SCALE_X(321), UI_SCALE_Y(433));
    lv_obj_add_style(card_tire, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(card_tire, false);

    lv_obj_t *lbl_ct = lv_label_create(card_tire);
    lv_label_set_text(lbl_ct, "타이어 및 요약");
    lv_obj_set_pos(lbl_ct, UI_SCALE_X(16), UI_SCALE_Y(12));
    lv_obj_add_style(lbl_ct, &s_style_card_title, 0);

    s_dt_div2[0].x = UI_SCALE_X(16);  s_dt_div2[0].y = UI_SCALE_Y(38);
    s_dt_div2[1].x = UI_SCALE_X(305); s_dt_div2[1].y = UI_SCALE_Y(38);
    lv_obj_t *l2 = lv_line_create(card_tire);
    lv_line_set_points(l2, s_dt_div2, 2);
    lv_obj_set_style_line_color(l2, COLOR_DIVIDER, 0);

    static const char *const tire_names[3] = { "단면폭", "편평비", "휠 크기" };
    for (int j = 0; j < 3; j++) {
        int32_t row_y = 48 + j * 56;
        lv_obj_t *lbl_tn = lv_label_create(card_tire);
        lv_label_set_text(lbl_tn, tire_names[j]);
        lv_obj_set_pos(lbl_tn, UI_SCALE_X(16), UI_SCALE_Y(row_y + 10));
        lv_obj_set_style_text_font(lbl_tn, FONT_KOR_14, 0);
        lv_obj_set_style_text_color(lbl_tn, COLOR_WARN_NORMAL, 0);

        dt_create_btn(card_tire, 110, row_y, 48, 40, "-", FONT_TITLE_20, COLOR_BTN_TEXT,
                      dt_tire_btn_event_cb, false, (intptr_t)((j << 1) | 0));

        s_lbl_dt_tire_val[j] = lv_label_create(card_tire);
        lv_obj_set_pos(s_lbl_dt_tire_val[j], UI_SCALE_X(162), UI_SCALE_Y(row_y + 8));
        lv_obj_set_size(s_lbl_dt_tire_val[j], UI_SCALE_X(84), UI_SCALE_Y(24));
        lv_obj_set_style_text_align(s_lbl_dt_tire_val[j], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_dt_tire_val[j], FONT_KOR_18, 0);
        lv_obj_set_style_text_color(s_lbl_dt_tire_val[j], COLOR_WARN_NORMAL, 0);

        dt_create_btn(card_tire, 252, row_y, 48, 40, "+", FONT_TITLE_20, COLOR_BTN_TEXT,
                      dt_tire_btn_event_cb, false, (intptr_t)((j << 1) | 1));
    }

    /* Summary Box (x: 16, y: 228, w: 289, h: 136) */
    lv_obj_t *sum_box = lv_obj_create(card_tire);
    lv_obj_set_pos(sum_box, UI_SCALE_X(16), UI_SCALE_Y(228));
    lv_obj_set_size(sum_box, UI_SCALE_X(289), UI_SCALE_Y(136));
    lv_obj_set_style_bg_color(sum_box, COLOR_BG_PANEL, 0);
    lv_obj_set_style_bg_opa(sum_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(sum_box, COLOR_ZONE_BORDER, 0);
    lv_obj_set_style_border_width(sum_box, 1, 0);
    lv_obj_set_style_radius(sum_box, 0, 0);
    lv_obj_set_style_pad_all(sum_box, 0, 0);
    lv_obj_set_scrollable(sum_box, false);

    lv_obj_t **sum_ptrs[4] = {
        &s_lbl_dt_sum_spec, &s_lbl_dt_sum_diam, &s_lbl_dt_sum_circ, &s_lbl_dt_sum_rpm
    };
    const lv_color_t sum_cols[4] = {
        COLOR_ACCENT_CYAN, COLOR_WARN_NORMAL, COLOR_WARN_NORMAL, COLOR_WARN_CAUTION
    };
    for (int k = 0; k < 4; k++) {
        *sum_ptrs[k] = lv_label_create(sum_box);
        lv_obj_set_pos(*sum_ptrs[k], UI_SCALE_X(12), UI_SCALE_Y(10 + k * 30));
        lv_obj_set_style_text_font(*sum_ptrs[k], FONT_KOR_14, 0);
        lv_obj_set_style_text_color(*sum_ptrs[k], sum_cols[k], 0);
    }

    /* Bottom Status / Save Button (x: 16, y: 376, w: 289, h: 42) */
    lv_obj_t *btn_save = dt_create_btn(card_tire, 16, 376, 289, 42, "[ NVS에 저장 ]",
                                       FONT_KOR_14, COLOR_BTN_TEXT, dt_save_btn_click_cb, false, 0);
    s_lbl_dt_save = lv_obj_get_child(btn_save, 0);

    dt_refresh_ui();
}

/* ============================================================================
 * Tile (0,1): Warning & Threshold Settings Implementation
 * ============================================================================ */
typedef struct {
    int32_t min_v;
    int32_t max_v;
    int32_t step;
    uint8_t fmt; /* 0: degC, 1: bar (x10), 2: pct, 3: rpm (x100) */
} th_param_spec_t;

static const th_param_spec_t s_th_specs[12] = {
    { 40, 100, 1, 0 }, /* 0: water_cold_c */
    { 75, 125, 1, 0 }, /* 1: water_warn_c */
    { 80, 135, 1, 0 }, /* 2: water_danger_c */
    { 30,  95, 1, 0 }, /* 3: oil_cold_c */
    { 80, 135, 1, 0 }, /* 4: oil_warn_c */
    { 90, 150, 1, 0 }, /* 5: oil_danger_c */
    {  3,  30, 1, 1 }, /* 6: oilp_low_x10 */
    { 35,  95, 1, 1 }, /* 7: oilp_high_x10 */
    { 10,  50, 5, 2 }, /* 8: fuel_warn_pct */
    {  5,  30, 5, 2 }, /* 9: fuel_danger_pct */
    { 40,  87, 1, 3 }, /* 10: rpm_warn_x100 */
    { 65,  90, 1, 3 }, /* 11: rpm_max_x100 */
};

static uint8_t *th_field_ptr(gt86_ui_thresholds_t *cfg, int idx)
{
    switch (idx) {
        case 0: return &cfg->water_cold_c;
        case 1: return &cfg->water_warn_c;
        case 2: return &cfg->water_danger_c;
        case 3: return &cfg->oil_cold_c;
        case 4: return &cfg->oil_warn_c;
        case 5: return &cfg->oil_danger_c;
        case 6: return &cfg->oilp_low_x10;
        case 7: return &cfg->oilp_high_x10;
        case 8: return &cfg->fuel_warn_pct;
        case 9: return &cfg->fuel_danger_pct;
        case 10: return &cfg->rpm_warn_x100;
        case 11: return &cfg->rpm_max_x100;
        default: return NULL;
    }
}

static void th_clamp_cfg(gt86_ui_thresholds_t *cfg)
{
    if (!cfg) return;
    gt86_ui_thresholds_t def = s_thresholds_default;
    for (int i = 0; i < 12; i++) {
        uint8_t *p = th_field_ptr(cfg, i);
        const uint8_t *dp = th_field_ptr(&def, i);
        if (*p == 0) *p = *dp;
        int32_t v = *p;
        if (s_th_specs[i].step == 5) {
            v = ((v + 2) / 5) * 5;
        }
        if (v < s_th_specs[i].min_v) v = s_th_specs[i].min_v;
        if (v > s_th_specs[i].max_v) v = s_th_specs[i].max_v;
        *p = (uint8_t)v;
    }
    if (cfg->water_warn_c < cfg->water_cold_c + 1) {
        cfg->water_warn_c = (uint8_t)(cfg->water_cold_c + 1);
    }
    if (cfg->water_danger_c < cfg->water_warn_c + 1) {
        cfg->water_danger_c = (uint8_t)(cfg->water_warn_c + 1);
    }
    if (cfg->oil_warn_c < cfg->oil_cold_c + 1) {
        cfg->oil_warn_c = (uint8_t)(cfg->oil_cold_c + 1);
    }
    if (cfg->oil_danger_c < cfg->oil_warn_c + 1) {
        cfg->oil_danger_c = (uint8_t)(cfg->oil_warn_c + 1);
    }
    if (cfg->oilp_high_x10 < cfg->oilp_low_x10 + 5) {
        cfg->oilp_high_x10 = (uint8_t)(cfg->oilp_low_x10 + 5);
    }
    if (cfg->fuel_warn_pct < cfg->fuel_danger_pct + 5) {
        cfg->fuel_warn_pct = (uint8_t)(cfg->fuel_danger_pct + 5);
    }
    if (cfg->rpm_warn_x100 > (uint8_t)(cfg->rpm_max_x100 - 3)) {
        cfg->rpm_warn_x100 = (uint8_t)(cfg->rpm_max_x100 - 3);
    }
}

static void th_refresh_ui(void)
{
    char buf[24];
    for (int i = 0; i < 12; i++) {
        if (!s_lbl_th_val[i]) continue;
        uint8_t val = *th_field_ptr(&s_thresholds, i);
        if (s_th_specs[i].fmt == 0) {
            snprintf(buf, sizeof(buf), "%u " UNIT_DEG_C, (unsigned)val);
        } else if (s_th_specs[i].fmt == 1) {
            snprintf(buf, sizeof(buf), "%u.%u bar", (unsigned)(val / 10U), (unsigned)(val % 10U));
        } else if (s_th_specs[i].fmt == 2) {
            snprintf(buf, sizeof(buf), "%u %%", (unsigned)val);
        } else {
            snprintf(buf, sizeof(buf), "%u", (unsigned)val * 100U);
        }
        lv_label_set_text(s_lbl_th_val[i], buf);
    }
}

static void th_apply_live_gauge_refresh(void)
{
    s_has_prev_rendered = false;
    if (!s_ceremony_active) {
        if (s_has_cached_telemetry) {
            gt86_ui_43_update(&s_cached_telemetry);
        } else if (s_vbars[4].obj) {
            int32_t rpm_max = (int32_t)s_thresholds.rpm_max_x100 * 100;
            int32_t rpm_t1  = (int32_t)s_thresholds.rpm_warn_x100 * 100;
            int32_t rpm_t2  = rpm_max - 200;
            vbar_set_range(&s_vbars[4], 0, rpm_max);
            vbar_set_state(&s_vbars[4], 0, false, rpm_t1, rpm_t2, COLOR_WARN_NORMAL, true);
        }
    }
}

static void th_commit_save(void)
{
    if (s_callbacks.on_thresholds_changed) {
        s_callbacks.on_thresholds_changed(&s_thresholds);
    }
    if (s_lbl_th_save) {
        lv_label_set_text(s_lbl_th_save, "NVS 저장 완료");
        lv_obj_set_style_text_color(s_lbl_th_save, COLOR_ACCENT_GREEN, 0);
    }
}

static void th_save_timer_cb(lv_timer_t *t)
{
    if (t) {
        lv_timer_pause(t);
    }
    th_commit_save();
}

static void th_schedule_save(void)
{
    if (s_lbl_th_save) {
        lv_label_set_text(s_lbl_th_save, "[ NVS에 저장 ]");
        lv_obj_set_style_text_color(s_lbl_th_save, COLOR_WARN_CAUTION, 0);
    }
    if (!s_th_save_timer) {
        s_th_save_timer = lv_timer_create(th_save_timer_cb, 500, NULL);
    } else {
        lv_timer_reset(s_th_save_timer);
        lv_timer_resume(s_th_save_timer);
    }
}

static void th_step_btn_event_cb(lv_event_t *e)
{
    lv_event_code_t ev = lv_event_get_code(e);
    if (ev != LV_EVENT_SHORT_CLICKED && ev != LV_EVENT_LONG_PRESSED_REPEAT) return;

    int code = (int)(intptr_t)lv_event_get_user_data(e);
    int idx = code >> 1;
    int dir = (code & 1) ? 1 : -1;
    if (idx < 0 || idx >= 12) return;

    uint8_t *p = th_field_ptr(&s_thresholds, idx);
    int32_t min_v = s_th_specs[idx].min_v;
    int32_t max_v = s_th_specs[idx].max_v;

    if (idx == 0 && max_v > (int32_t)s_thresholds.water_warn_c - 1) max_v = (int32_t)s_thresholds.water_warn_c - 1;
    if (idx == 1) {
        if (min_v < (int32_t)s_thresholds.water_cold_c + 1) min_v = (int32_t)s_thresholds.water_cold_c + 1;
        if (max_v > (int32_t)s_thresholds.water_danger_c - 1) max_v = (int32_t)s_thresholds.water_danger_c - 1;
    }
    if (idx == 2 && min_v < (int32_t)s_thresholds.water_warn_c + 1) min_v = (int32_t)s_thresholds.water_warn_c + 1;
    if (idx == 3 && max_v > (int32_t)s_thresholds.oil_warn_c - 1) max_v = (int32_t)s_thresholds.oil_warn_c - 1;
    if (idx == 4) {
        if (min_v < (int32_t)s_thresholds.oil_cold_c + 1) min_v = (int32_t)s_thresholds.oil_cold_c + 1;
        if (max_v > (int32_t)s_thresholds.oil_danger_c - 1) max_v = (int32_t)s_thresholds.oil_danger_c - 1;
    }
    if (idx == 5 && min_v < (int32_t)s_thresholds.oil_warn_c + 1) min_v = (int32_t)s_thresholds.oil_warn_c + 1;
    if (idx == 6 && max_v > (int32_t)s_thresholds.oilp_high_x10 - 5) max_v = (int32_t)s_thresholds.oilp_high_x10 - 5;
    if (idx == 7 && min_v < (int32_t)s_thresholds.oilp_low_x10 + 5) min_v = (int32_t)s_thresholds.oilp_low_x10 + 5;
    if (idx == 8 && min_v < (int32_t)s_thresholds.fuel_danger_pct + 5) min_v = (int32_t)s_thresholds.fuel_danger_pct + 5;
    if (idx == 9 && max_v > (int32_t)s_thresholds.fuel_warn_pct - 5) max_v = (int32_t)s_thresholds.fuel_warn_pct - 5;
    if (idx == 10 && max_v > (int32_t)s_thresholds.rpm_max_x100 - 3) max_v = (int32_t)s_thresholds.rpm_max_x100 - 3;
    if (idx == 11 && min_v < (int32_t)s_thresholds.rpm_warn_x100 + 3) min_v = (int32_t)s_thresholds.rpm_warn_x100 + 3;

    int32_t cur = (int32_t)(*p) + dir * s_th_specs[idx].step;
    if (cur < min_v) cur = min_v;
    if (cur > max_v) cur = max_v;
    if ((uint8_t)cur == *p) return;

    *p = (uint8_t)cur;
    th_refresh_ui();
    th_apply_live_gauge_refresh();
    th_schedule_save();
}

static void th_reset_click_cb(lv_event_t *e)
{
    (void)e;
    if (s_th_save_timer) {
        lv_timer_pause(s_th_save_timer);
    }
    s_thresholds = s_thresholds_default;
    th_refresh_ui();
    th_apply_live_gauge_refresh();
    th_commit_save();
}

typedef struct {
    int         idx;
    const char *label;
    lv_color_t  color;
} th_row_desc_t;

static void th_create_card(int card_idx, int32_t x, int32_t y, int32_t w, int32_t h,
                           const char *title, const th_row_desc_t *rows, int row_cnt)
{
    lv_obj_t *card = lv_obj_create(s_tile_thresholds);
    lv_obj_set_pos(card, UI_SCALE_X(x), UI_SCALE_Y(y));
    lv_obj_set_size(card, UI_SCALE_X(w), UI_SCALE_Y(h));
    lv_obj_add_style(card, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(card, false);

    lv_obj_t *lbl_t = lv_label_create(card);
    lv_label_set_text(lbl_t, title);
    lv_obj_set_pos(lbl_t, UI_SCALE_X(14), UI_SCALE_Y(12));
    lv_obj_add_style(lbl_t, &s_style_card_title, 0);

    s_th_div[card_idx][0].x = UI_SCALE_X(16);     s_th_div[card_idx][0].y = UI_SCALE_Y(40);
    s_th_div[card_idx][1].x = UI_SCALE_X(w - 16); s_th_div[card_idx][1].y = UI_SCALE_Y(40);
    lv_obj_t *div = lv_line_create(card);
    lv_line_set_points(div, s_th_div[card_idx], 2);
    lv_obj_set_style_line_color(div, COLOR_DIVIDER, 0);

    for (int r = 0; r < row_cnt; r++) {
        int32_t row_y = 54 + r * 50;
        int idx = rows[r].idx;

        lv_obj_t *lbl_name = lv_label_create(card);
        lv_label_set_text(lbl_name, rows[r].label);
        lv_obj_set_pos(lbl_name, UI_SCALE_X(14), UI_SCALE_Y(row_y + 10));
        lv_obj_set_width(lbl_name, UI_SCALE_X(58));
        lv_obj_set_style_text_font(lbl_name, FONT_KOR_14, 0);
        lv_obj_set_style_text_color(lbl_name, rows[r].color, 0);

        dt_create_btn(card, 74, row_y, 44, 38, "-", FONT_TITLE_20, COLOR_BTN_TEXT,
                      th_step_btn_event_cb, true, (intptr_t)((idx << 1) | 0));

        s_lbl_th_val[idx] = lv_label_create(card);
        lv_obj_set_pos(s_lbl_th_val[idx], UI_SCALE_X(120), UI_SCALE_Y(row_y + 8));
        lv_obj_set_size(s_lbl_th_val[idx], UI_SCALE_X(86), UI_SCALE_Y(24));
        lv_obj_set_style_text_align(s_lbl_th_val[idx], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_th_val[idx], FONT_SUB_18, 0);
        lv_obj_set_style_text_color(s_lbl_th_val[idx], rows[r].color, 0);

        dt_create_btn(card, w - 58, row_y, 44, 38, "+", FONT_TITLE_20, COLOR_BTN_TEXT,
                      th_step_btn_event_cb, true, (intptr_t)((idx << 1) | 1));
    }
}

static void create_thresholds_tile_43(void)
{
    /* Header Bar (x: 0, y: 0, w: 800, h: 48) */
    lv_obj_t *hdr = lv_obj_create(s_tile_thresholds);
    lv_obj_set_pos(hdr, UI_SCALE_X(0), UI_SCALE_Y(0));
    lv_obj_set_size(hdr, UI_SCALE_X(800), UI_SCALE_Y(48));
    lv_obj_add_style(hdr, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *lbl_hdr = lv_label_create(hdr);
    lv_label_set_text(lbl_hdr, "경고 및 임계값 설정");
    lv_obj_align(lbl_hdr, LV_ALIGN_LEFT_MID, UI_SCALE_X(16), 0);
    lv_obj_set_style_text_color(lbl_hdr, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_text_font(lbl_hdr, FONT_KOR_20, 0);

    s_lbl_th_save = lv_label_create(hdr);
    lv_label_set_text(s_lbl_th_save, "NVS 저장 완료");
    lv_obj_set_pos(s_lbl_th_save, UI_SCALE_X(472), UI_SCALE_Y(14));
    lv_obj_set_width(s_lbl_th_save, UI_SCALE_X(152));
    lv_obj_set_style_text_align(s_lbl_th_save, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(s_lbl_th_save, FONT_KOR_12, 0);
    lv_obj_set_style_text_color(s_lbl_th_save, COLOR_ACCENT_GREEN, 0);

    dt_create_btn(hdr, 638, 6, 150, 36, "[ 기본값 복원 ]", FONT_KOR_12, COLOR_ACCENT_CYAN,
                  th_reset_click_cb, false, 0);

    const th_row_desc_t water_rows[3] = {
        { 0, "저온", COLOR_WARN_COLD },
        { 1, "임계", COLOR_WARN_CAUTION },
        { 2, "위험", COLOR_WARN_DANGER },
    };
    const th_row_desc_t oil_rows[3] = {
        { 3, "저온", COLOR_WARN_COLD },
        { 4, "임계", COLOR_WARN_CAUTION },
        { 5, "위험", COLOR_WARN_DANGER },
    };
    const th_row_desc_t oilp_rows[2] = {
        { 6, "저압", COLOR_WARN_DANGER },
        { 7, "고압", COLOR_WARN_DANGER },
    };
    const th_row_desc_t fuel_rows[2] = {
        { 8, "임계", COLOR_WARN_CAUTION },
        { 9, "위험", COLOR_WARN_DANGER },
    };
    const th_row_desc_t rpm_rows[2] = {
        { 10, "주의", COLOR_WARN_CAUTION },
        { 11, "최대", COLOR_WARN_DANGER },
    };

    th_create_card(0,   0,  47, 267, 217, "수온 (Water.T)", water_rows, 3);
    th_create_card(1, 266,  47, 268, 217, "유온 (Oil.T)",   oil_rows,   3);
    th_create_card(2, 533,  47, 267, 217, "유압 (Oil.P)",   oilp_rows,  2);
    th_create_card(3,   0, 263, 267, 217, "연료 (Fuel)",    fuel_rows,  2);
    th_create_card(4, 266, 263, 268, 217, "엔진 RPM",       rpm_rows,   2);

    /* Empty Cell (2, 1) to complete 2x3 flush Excel grid */
    lv_obj_t *empty = lv_obj_create(s_tile_thresholds);
    lv_obj_set_pos(empty, UI_SCALE_X(533), UI_SCALE_Y(263));
    lv_obj_set_size(empty, UI_SCALE_X(267), UI_SCALE_Y(217));
    lv_obj_add_style(empty, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(empty, false);

    th_refresh_ui();
}

/* ============================================================================
 * Defi Opening Ceremony Animation Implementation
 * Phase 1: 0% -> 100% Sweep Up (~700ms)
 * Phase 2: Hold Peak (~150ms)
 * Phase 3: 100% -> 0% Sweep Down (~700ms)
 * Ready: Restore / Apply Live Telemetry
 * ============================================================================ */
static void ceremony_anim_exec_cb(void *var, int32_t progress)
{
    (void)var;
    if (!s_tileview) return;

    if (progress < 0) progress = 0;
    if (progress > 1000) progress = 1000;

    char str_buf[32];

    /* 0. AUX Cards & Far-Left Slot (Standby during sweep) + RPM Strip Bar */
    if (s_lbl_aux_gear) {
        lv_label_set_text(s_lbl_aux_gear, "N");
        lv_obj_set_style_text_color(s_lbl_aux_gear, COLOR_ACCENT_CYAN, 0);
    }
    if (s_lbl_engine_load) {
        lv_label_set_text(s_lbl_engine_load, "--");
        lv_obj_set_style_text_color(s_lbl_engine_load, COLOR_TEXT_DIM, 0);
    }
    if (s_lbl_speed) {
        lv_label_set_text(s_lbl_speed, "0");
        lv_obj_set_style_text_color(s_lbl_speed, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_iat) {
        lv_label_set_text(s_lbl_iat, "--");
        lv_obj_set_style_text_color(s_lbl_iat, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_range) {
        lv_label_set_text(s_lbl_range, "0");
        lv_obj_set_style_text_color(s_lbl_range, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_aux_cafr) {
        lv_label_set_text(s_lbl_aux_cafr, "--.-");
        lv_obj_set_style_text_color(s_lbl_aux_cafr, COLOR_TEXT_DIM, 0);
    }
    if (s_lbl_aux_rafr) {
        lv_label_set_text(s_lbl_aux_rafr, "--.-");
        lv_obj_set_style_text_color(s_lbl_aux_rafr, COLOR_TEXT_DIM, 0);
    }
    if (s_lbl_aux_flkc) {
        lv_label_set_text(s_lbl_aux_flkc, "--.-");
        lv_obj_set_style_text_color(s_lbl_aux_flkc, COLOR_TEXT_DIM, 0);
    }
    if (s_lbl_aux_fbkc) {
        lv_label_set_text(s_lbl_aux_fbkc, "--.-");
        lv_obj_set_style_text_color(s_lbl_aux_fbkc, COLOR_TEXT_DIM, 0);
    }
    if (s_lbl_trip_val) {
        lv_label_set_text(s_lbl_trip_val, "0.0");
    }
    if (s_lbl_avg_val) {
        lv_label_set_text(s_lbl_avg_val, "0.0");
    }
    if (s_lbl_inst_val) {
        lv_label_set_text(s_lbl_inst_val, "0.0");
    }
    if (s_box_vdc_pill) {
        lv_obj_set_hidden(s_box_vdc_pill, true);
    }
    if (s_box_cruise_pill) {
        lv_obj_set_hidden(s_box_cruise_pill, true);
    }
    s_pkb_icon_on = false;
    if (s_obj_pkb_icon) lv_obj_invalidate(s_obj_pkb_icon);
    if (s_lbl_pkb_p) lv_obj_set_style_text_color(s_lbl_pkb_p, lv_color_hex(0x2B2F36), 0);
    s_door_icon_state = 0;
    if (s_obj_door_icon) lv_obj_invalidate(s_obj_door_icon);
    if (s_lbl_door_txt) {
        lv_label_set_text(s_lbl_door_txt, "--");
        lv_obj_set_style_text_color(s_lbl_door_txt, lv_color_hex(0x2B2F36), 0);
    }
    if (s_lbl_aux_ot_peak) {
        lv_label_set_text(s_lbl_aux_ot_peak, "--");
        lv_obj_set_style_text_color(s_lbl_aux_ot_peak, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_aux_op_min) {
        lv_label_set_text(s_lbl_aux_op_min, "--.--");
        lv_obj_set_style_text_color(s_lbl_aux_op_min, COLOR_WARN_NORMAL, 0);
    }

    /* 0b. RPM Strip Bar (0 .. rpm_max_x100 * 100) */
    {
        int32_t rpm_max = (int32_t)s_thresholds.rpm_max_x100 * 100;
        int32_t rpm_t1  = (int32_t)s_thresholds.rpm_warn_x100 * 100;
        int32_t rpm_t2  = rpm_max - 200;
        int32_t rpm_val = (int32_t)(((int64_t)rpm_max * progress + 500) / 1000);
        bool rpm_range_dirty = vbar_set_range(&s_vbars[4], 0, rpm_max);
        bool cold_dirty = s_vbars[4].cold_band_en;
        s_vbars[4].cold_band_en = false;
        vbar_set_state(&s_vbars[4], rpm_val, false,
                       rpm_t1, rpm_t2, COLOR_WARN_NORMAL, rpm_range_dirty || cold_dirty);
    }

    /* 1. Water Temp (Sweep 0 -> 130 °C -> 0 °C) */
    int32_t water_val = (int32_t)((130 * progress + 500) / 1000);
    lv_color_t col_water = (water_val >= 105) ? COLOR_WARN_DANGER :
                           ((water_val >= 98) ? COLOR_WARN_CAUTION : COLOR_WARN_NORMAL);
    vbar_set_state(&s_vbars[0], water_val, false,
                   s_thresholds.water_warn_c, s_thresholds.water_danger_c,
                   COLOR_WARN_NORMAL, false);
    if (s_lbl_water_title) {
        lv_obj_set_style_text_color(s_lbl_water_title, col_water, 0);
    }
    if (s_lbl_water_val) {
        lv_obj_set_style_text_color(s_lbl_water_val, col_water, 0);
        snprintf(str_buf, sizeof(str_buf), "%d " UNIT_DEG_C, (int)water_val);
        lv_label_set_text(s_lbl_water_val, str_buf);
    }

    /* 2. Oil Temp (Sweep 0 -> 130 °C -> 0 °C) */
    int32_t oilt_val = (int32_t)((130 * progress + 500) / 1000);
    lv_color_t col_oilt = (oilt_val >= 122) ? COLOR_WARN_DANGER :
                          ((oilt_val >= 115) ? COLOR_WARN_CAUTION : COLOR_WARN_NORMAL);
    vbar_set_state(&s_vbars[1], oilt_val, false,
                   s_thresholds.oil_warn_c, s_thresholds.oil_danger_c,
                   COLOR_WARN_NORMAL, false);
    if (s_lbl_oilt_title) {
        lv_obj_set_style_text_color(s_lbl_oilt_title, col_oilt, 0);
    }
    if (s_lbl_oilt_val) {
        lv_obj_set_style_text_color(s_lbl_oilt_val, col_oilt, 0);
        snprintf(str_buf, sizeof(str_buf), "%d " UNIT_DEG_C, (int)oilt_val);
        lv_label_set_text(s_lbl_oilt_val, str_buf);
    }

    /* 3. Oil Press (Min: 0, Max: 1000 = 10.00 bar in 0.01 bar steps, count 0.00 -> 9.90 bar) */
    int32_t oilp_bar = (int32_t)((1000 * progress + 500) / 1000);
    float oilp_disp = ((float)progress * 9.9f) / 1000.0f;
    vbar_set_state(&s_vbars[2], oilp_bar, false, 0, 0, COLOR_WARN_NORMAL, false);
    if (s_lbl_oilp_title) {
        lv_obj_set_style_text_color(s_lbl_oilp_title, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_oilp_val) {
        lv_obj_set_style_text_color(s_lbl_oilp_val, COLOR_WARN_NORMAL, 0);
        lv_obj_set_style_text_font(s_lbl_oilp_val, FONT_TITLE_20, 0);
        format_val_2dp(str_buf, sizeof(str_buf), oilp_disp, "bar");
        lv_label_set_text(s_lbl_oilp_val, str_buf);
    }

    /* 4. Fuel Level (Min: 0, Max: 100 % on bar, count 0 -> 99 %) */
    int32_t fuel_bar = (int32_t)((100 * progress + 500) / 1000);
    int32_t fuel_disp = (int32_t)((99 * progress + 500) / 1000);
    vbar_set_state(&s_vbars[3], fuel_bar, false,
                   s_thresholds.fuel_danger_pct, s_thresholds.fuel_warn_pct,
                   COLOR_WARN_NORMAL, false);
    if (s_lbl_fuel_title) {
        lv_obj_set_style_text_color(s_lbl_fuel_title, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_fuel_val) {
        lv_obj_set_style_text_color(s_lbl_fuel_val, COLOR_WARN_NORMAL, 0);
        snprintf(str_buf, sizeof(str_buf), "%d %%", (int)fuel_disp);
        lv_label_set_text(s_lbl_fuel_val, str_buf);
    }

    /* 5. Avg Fuel (count 0.0 -> 25.0 km/L) */
    float avg_disp = ((float)progress * 25.0f) / 1000.0f;
    if (s_lbl_avg_title) {
        lv_obj_set_style_text_color(s_lbl_avg_title, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_avg_val) {
        lv_obj_set_style_text_color(s_lbl_avg_val, COLOR_WARN_NORMAL, 0);
        format_val_1dp(str_buf, sizeof(str_buf), avg_disp, NULL);
        lv_label_set_text(s_lbl_avg_val, str_buf);
    }

    /* 6. Inst Fuel (count 0.0 -> 25.0 km/L) */
    float inst_disp = ((float)progress * 25.0f) / 1000.0f;
    if (s_lbl_inst_title) {
        lv_obj_set_style_text_color(s_lbl_inst_title, COLOR_WARN_NORMAL, 0);
    }
    if (s_lbl_inst_val) {
        lv_obj_set_style_text_color(s_lbl_inst_val, COLOR_WARN_NORMAL, 0);
        format_val_1dp(str_buf, sizeof(str_buf), inst_disp, NULL);
        lv_label_set_text(s_lbl_inst_val, str_buf);
    }
}

static void ceremony_ready_cb(lv_anim_t *a)
{
    (void)a;
    s_ceremony_active = false;
    s_has_prev_rendered = false;

    if (s_has_cached_telemetry) {
        gt86_ui_43_update(&s_cached_telemetry);
    } else {
        gt86_telemetry_43_t def_data = {
            .water_temp      = 0.0f,
            .water_temp_peak = 0.0f,
            .oil_temp        = 0.0f,
            .oil_temp_peak   = 0.0f,
            .oil_press       = -1.0f,
            .oil_press_min   = 9.99f,
            .fuel_level_pct  = 0,
            .trip_dist       = s_trip_dist[s_active_trip_idx],
            .avg_fuel        = 0.0f,
            .inst_fuel       = 0.0f,
            .battery_volt    = 0.0f,
            .active_trip     = s_active_trip_idx,
            .gear            = 0,
            .flkc_valid      = false,
            .c_afr           = 0.0f,
            .r_afr           = 0.0f,
            .flkc_deg        = 0.0f,
            .throttle_pct    = 0.0f,
            .brake_bar       = 0.0f,
            .intake_temp     = 0.0f,
            .ambient_temp    = 0.0f,
            .range_km        = 0.0f,
            .rpm             = 0
        };
        gt86_ui_43_update(&def_data);
    }
}

void gt86_ui_43_start_ceremony(void)
{
    if (!s_tileview) return;

    /* Delete any previous ongoing ceremony animation */
    lv_anim_delete(&s_ceremony_progress, NULL);
    if (s_vbar_smooth_timer) {
        lv_timer_pause(s_vbar_smooth_timer);
    }

    s_ceremony_active = true;
    s_ceremony_progress = 0;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &s_ceremony_progress);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)ceremony_anim_exec_cb);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, 700);               /* Phase 1: 700ms sweep up */
    lv_anim_set_playback_delay(&a, 150);       /* Phase 2: 150ms hold at peak */
    lv_anim_set_playback_duration(&a, 700);      /* Phase 3: 700ms sweep down */
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_completed_cb(&a, ceremony_ready_cb);

    /* Render starting frame at 0% */
    ceremony_anim_exec_cb(&s_ceremony_progress, 0);

    lv_anim_start(&a);
}

bool gt86_ui_43_is_ceremony_active(void)
{
    return s_ceremony_active;
}

/* ============================================================================
 * UI Initialization (800x480 Tileview Architecture)
 * ============================================================================ */
void gt86_ui_43_init(lv_obj_t *parent)
{
    init_styles_43();
    s_has_prev_rendered = false;
    s_tile_switch_cooldown = false;
    s_last_render_tick_valid = false;
    s_text_tick_valid = false;
    s_main_prev_bar_rpm = 0xFFFFU;
    s_track_prev_bar_rpm = 0xFFFFU;
    s_wot_prev_bar_rpm = 0xFFFFU;
    s_wot_prev_bar_tps = -1;
    s_wot_peak_whp = 0.0f;
    s_wot_peak_trq = 0.0f;
    s_wot_prev_whp = -1;
    s_wot_prev_trq10 = -1;
    s_wot_prev_pk_whp = -1;
    s_wot_prev_pk_trq10 = -1;

    if (s_dt_save_timer != NULL) {
        lv_timer_delete(s_dt_save_timer);
        s_dt_save_timer = NULL;
    }
    if (s_vbar_smooth_timer != NULL) {
        lv_timer_delete(s_vbar_smooth_timer);
        s_vbar_smooth_timer = NULL;
    }

    if (s_tileview != NULL) {
        lv_anim_delete(&s_ceremony_progress, NULL);
        s_ceremony_active = false;
        lv_obj_delete(s_tileview);
        s_tileview = NULL;
        s_root_cont = NULL;
    }
    if (s_dtc_overlay != NULL) {
        lv_obj_delete(s_dtc_overlay);
        s_dtc_overlay = NULL;
    }
    if (s_sniffer_overlay != NULL) {
        lv_obj_delete(s_sniffer_overlay);
        s_sniffer_overlay = NULL;
    }

    /* Reset widget pointers */
    memset(s_vbars, 0, sizeof(s_vbars));
    s_tile_gauges = NULL;
    s_tile_settings = NULL;
    s_tile_thresholds = NULL;
    s_tile_drivetrain = NULL;
    s_tile_vehicle_ctrl = NULL;
    s_btn_auto_door = NULL;
    s_lbl_auto_door = NULL;
    s_left_zone = NULL;
    s_right_zone = NULL;
    s_bar_water = NULL;
    s_lbl_water_title = NULL;
    s_lbl_water_val = NULL;
    s_bar_oilt = NULL;
    s_lbl_oilt_title = NULL;
    s_lbl_oilt_val = NULL;
    s_bar_oilp = NULL;
    s_lbl_oilp_title = NULL;
    s_lbl_oilp_val = NULL;
    s_bar_fuel = NULL;
    s_lbl_fuel_title = NULL;
    s_lbl_fuel_val = NULL;
    s_bar_rpm = NULL;
    s_lbl_aux_gear = NULL;
    s_lbl_engine_load = NULL;
    s_lbl_speed = NULL;
    s_lbl_iat = NULL;
    s_lbl_range = NULL;
    s_lbl_aux_cafr = NULL;
    s_lbl_aux_rafr = NULL;
    s_lbl_aux_flkc = NULL;
    s_lbl_aux_fbkc = NULL;
    s_box_vdc_pill = NULL;
    s_lbl_vdc_pill = NULL;
    s_box_cruise_pill = NULL;
    s_lbl_cruise_pill = NULL;
    s_obj_pkb_icon = NULL;
    s_lbl_pkb_p = NULL;
    s_obj_door_icon = NULL;
    s_lbl_door_txt = NULL;
    s_lbl_aux_ot_peak = NULL;
    s_inst_fuel_tick_valid = false;
    s_avg_fuel_tick_valid = false;
    s_prev_range_int = -1;
    s_speed_tick_valid = false;
    s_track_spd_tick_valid = false;
    s_track_1hz_tick_valid = false;
    s_lbl_aux_op_min = NULL;
    s_btn_tab_a = NULL;
    s_btn_tab_b = NULL;
    s_lbl_tab_a = NULL;
    s_lbl_tab_b = NULL;
    s_lbl_trip_title = NULL;
    s_lbl_trip_val = NULL;
    s_lbl_avg_title = NULL;
    s_lbl_avg_val = NULL;
    s_lbl_inst_title = NULL;
    s_lbl_inst_val = NULL;
    s_btn_reset_all = NULL;

    s_header_cont = NULL;
    s_lbl_header_title = NULL;
    s_badge_mode = NULL;
    s_dot_mode_badge = NULL;
    s_lbl_mode_badge = NULL;

    s_card1 = NULL;
    s_lbl_day_val = NULL;

    s_card_sys = NULL;
    s_lbl_can_diag_rx = NULL;
    s_lbl_can_diag_state = NULL;
    s_btn_usb_disk = NULL;
    s_lbl_usb_disk = NULL;
    s_usb_disk_active = false;

    s_card2 = NULL;
    s_lbl_comm_status = NULL;
    memset(s_btn_comm_mode, 0, sizeof(s_btn_comm_mode));
    memset(s_lbl_comm_mode, 0, sizeof(s_lbl_comm_mode));

    s_card3 = NULL;
    s_btn_trip_auto_reset = NULL;
    s_lbl_trip_auto_reset = NULL;
    s_btn_reset_peaks = NULL;

    s_card_car = NULL;
    s_lbl_car_status = NULL;
    memset(s_btn_car_model, 0, sizeof(s_btn_car_model));
    memset(s_lbl_car_model, 0, sizeof(s_lbl_car_model));
    s_tile_track = NULL;
    s_lbl_track_gear = NULL;
    s_lbl_track_speed = NULL;
    s_lbl_track_throt = NULL;
    s_lbl_track_brake = NULL;
    s_lbl_track_wt = NULL;
    s_lbl_track_ot = NULL;
    s_lbl_track_op = NULL;
    s_lbl_track_fl = NULL;
    s_lbl_track_fr = NULL;
    s_lbl_track_rl = NULL;
    s_lbl_track_rr = NULL;
    s_lbl_track_slip = NULL;
    s_lbl_track_top = NULL;
    s_lbl_track_pk_g = NULL;
    s_obj_track_g_dot = NULL;
    s_lbl_track_lat_g = NULL;
    s_lbl_track_lon_g = NULL;
    s_lbl_track_steer = NULL;
    s_lbl_track_yaw = NULL;
    s_track_has_prev_rendered = false;
    s_track_prev_dot_x = -1;
    s_track_prev_dot_y = -1;

    s_card4 = NULL;
    s_card4_ext = NULL;
    s_btn_replay_ceremony = NULL;
    s_dtc_overlay = NULL;
    s_sniffer_overlay = NULL;
    s_snif_badge_bg = NULL;
    s_snif_badge_lbl = NULL;
    s_snif_btn_filter = NULL;
    s_snif_lbl_filter = NULL;
    s_snif_btn_fmt = NULL;
    s_snif_lbl_fmt = NULL;
    s_snif_btn_rec = NULL;
    s_snif_lbl_rec = NULL;
    s_snif_val_fps = NULL;
    s_snif_sub_rx = NULL;
    s_snif_val_saved = NULL;
    s_snif_sub_elapsed = NULL;
    s_snif_val_dropped = NULL;
    s_snif_val_size = NULL;
    s_snif_sub_status = NULL;
    s_snif_lbl_file = NULL;
    s_snif_lbl_sd = NULL;
    s_snif_recording = false;
    s_snif_active = false;
    s_snif_busy = false;
    s_dtc_status_pill = NULL;
    s_dtc_status_lbl = NULL;
    memset(s_dtc_row, 0, sizeof(s_dtc_row));
    memset(s_dtc_row_bar, 0, sizeof(s_dtc_row_bar));
    memset(s_dtc_row_code, 0, sizeof(s_dtc_row_code));
    memset(s_dtc_row_ko, 0, sizeof(s_dtc_row_ko));
    memset(s_dtc_row_en, 0, sizeof(s_dtc_row_en));
    s_dtc_empty_cont = NULL;
    s_dtc_empty_title = NULL;
    s_dtc_empty_sub = NULL;
    s_dtc_btn_up = NULL;
    s_dtc_btn_dn = NULL;
    s_dtc_lbl_page = NULL;
    s_dtc_clear_modal = NULL;
    s_dtc_detail_modal = NULL;
    s_dtc_det_code = NULL;
    s_dtc_det_src_badge = NULL;
    s_dtc_det_src_lbl = NULL;
    s_dtc_det_ko = NULL;
    s_dtc_det_en = NULL;
    s_dtc_det_freeze = NULL;
    s_dtc_page = 0;
    s_dtc_clear_pending = false;
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    s_sw_can_sim = NULL;
    s_lbl_can_sim_status = NULL;
    s_btn_test_night = NULL;
    s_lbl_test_night = NULL;
#endif
    memset(s_lbl_dt_ratio_val, 0, sizeof(s_lbl_dt_ratio_val));
    memset(s_lbl_dt_ratio_info, 0, sizeof(s_lbl_dt_ratio_info));
    memset(s_lbl_dt_tire_val, 0, sizeof(s_lbl_dt_tire_val));
    s_lbl_dt_sum_spec = NULL;
    s_lbl_dt_sum_diam = NULL;
    s_lbl_dt_sum_circ = NULL;
    s_lbl_dt_sum_rpm = NULL;
    s_lbl_dt_save = NULL;
    if (s_dt_save_timer) {
        lv_timer_delete(s_dt_save_timer);
        s_dt_save_timer = NULL;
    }

    memset(s_lbl_th_val, 0, sizeof(s_lbl_th_val));
    s_lbl_th_save = NULL;
    if (s_th_save_timer) {
        lv_timer_delete(s_th_save_timer);
        s_th_save_timer = NULL;
    }

    /* ------------------------------------------------------------------------
     * 0. ROOT TILEVIEW (800x480)
     * 2D Tiles: Settings (0,0) <-> Gauges (1,0),
     *           Settings (0,0) <-> Thresholds (0,1) <-> Drivetrain (0,2)
     * ------------------------------------------------------------------------ */
    s_tileview = lv_tileview_create(parent ? parent : lv_screen_active());
    s_root_cont = s_tileview;
    lv_obj_set_size(s_tileview, GT86_DISP_43_WIDTH, GT86_DISP_43_HEIGHT);
    lv_obj_set_pos(s_tileview, 0, 0);
    lv_obj_add_style(s_tileview, &s_style_root, 0);
    lv_obj_set_scrollable(s_tileview, false);
    lv_obj_set_gesture_bubble(s_tileview, false);
    lv_obj_set_scrollbar_mode(s_tileview, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_tileview, tileview_gesture_event_cb, LV_EVENT_GESTURE, NULL);

    /* Tile (0,0): Settings Control Center */
    s_tile_settings = lv_tileview_add_tile(s_tileview, 0, 0, LV_DIR_ALL);
    lv_obj_add_style(s_tile_settings, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_settings, false);
    lv_obj_set_scrollbar_mode(s_tile_settings, LV_SCROLLBAR_MODE_OFF);

    /* Tile (1,0): Telemetry Gauges */
    s_tile_gauges = lv_tileview_add_tile(s_tileview, 1, 0, LV_DIR_ALL);
    lv_obj_add_style(s_tile_gauges, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_gauges, false);
    lv_obj_set_scrollbar_mode(s_tile_gauges, LV_SCROLLBAR_MODE_OFF);

    /* Tile (1,1): WOT / Virtual Dyno High-Speed Logger */
    s_tile_wot = lv_tileview_add_tile(s_tileview, 1, 1, LV_DIR_ALL);
    lv_obj_add_style(s_tile_wot, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_wot, false);
    lv_obj_set_scrollbar_mode(s_tile_wot, LV_SCROLLBAR_MODE_OFF);

    /* Tile (2,0): Track / Drift / Gymkhana */
    s_tile_track = lv_tileview_add_tile(s_tileview, 2, 0, LV_DIR_ALL);
    lv_obj_add_style(s_tile_track, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_track, false);
    lv_obj_set_scrollbar_mode(s_tile_track, LV_SCROLLBAR_MODE_OFF);

    /* Tile (0,1): Warning & Threshold Settings */
    s_tile_thresholds = lv_tileview_add_tile(s_tileview, 0, 1, LV_DIR_ALL);
    lv_obj_add_style(s_tile_thresholds, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_thresholds, false);
    lv_obj_set_scrollbar_mode(s_tile_thresholds, LV_SCROLLBAR_MODE_OFF);

    /* Tile (0,2): Drivetrain & Tire Calibration */
    s_tile_drivetrain = lv_tileview_add_tile(s_tileview, 0, 2, LV_DIR_ALL);
    lv_obj_add_style(s_tile_drivetrain, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_drivetrain, false);
    lv_obj_set_scrollbar_mode(s_tile_drivetrain, LV_SCROLLBAR_MODE_OFF);

    /* Tile (0,3): Vehicle Control Settings (2x3 Grid, below Drivetrain) */
    s_tile_vehicle_ctrl = lv_tileview_add_tile(s_tileview, 0, 3, LV_DIR_ALL);
    lv_obj_add_style(s_tile_vehicle_ctrl, &s_style_root, 0);
    lv_obj_set_scrollable(s_tile_vehicle_ctrl, false);
    lv_obj_set_scrollbar_mode(s_tile_vehicle_ctrl, LV_SCROLLBAR_MODE_OFF);

    /* ========================================================================
     * TILE 1: DEFI ADVANCE FD TELEMETRY GAUGES (Full-Bleed Pure Black Excel Grid)
     * ======================================================================== */

    /* ------------------------------------------------------------------------
     * 1. RIGHT ZONE (50% = Width 401px x Height 480px / x: 399, y: 0)
     *   Row 0 (y: 0..86):    C.AFR | R.AFR | FLKC (32px Regular)
     *   Row 1 (y: 86..172):  CAT TEMP | O.P MIN | FBKC (32px Regular)
     *   4 Vertical Gauge Columns (y: 172..479, Dividers at x=100, 200, 300)
     * ------------------------------------------------------------------------ */
    s_left_zone = lv_obj_create(s_tile_gauges);
    lv_obj_set_size(s_left_zone, UI_SCALE_X(401), UI_SCALE_Y(480));
    lv_obj_set_pos(s_left_zone, UI_SCALE_X(399), 0);
    lv_obj_add_style(s_left_zone, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_left_zone, false);

    {
        static const int32_t col_x[3] = { 1, 134, 267 };
        static const int32_t col_w[3] = { 132, 132, 132 };

        /* --- ROW 0: C.AFR (Col 0) | R.AFR (Col 1) | FLKC (Col 2) --- */
        static const char *const aux_titles[2] = { "C.AFR", "R.AFR" };
        static const char *const aux_defs[2]   = { "--.-", "--.-" };
        lv_obj_t **const aux_lbls[2] = {
            &s_lbl_aux_cafr, &s_lbl_aux_rafr
        };
        for (int col = 0; col < 2; col++) {
            *(aux_lbls[col]) = create_grid_cell(
                s_left_zone, UI_SCALE_X(col_x[col]), 0, UI_SCALE_X(col_w[col]),
                UI_SCALE_Y(10), FONT_MINI_14, COLOR_LABEL_BRIGHT, aux_titles[col],
                UI_SCALE_Y(36), FONT_VAL_32, COLOR_TEXT_DIM, aux_defs[col],
                NULL, NULL);
        }

        s_lbl_aux_flkc = create_grid_cell(
            s_left_zone, UI_SCALE_X(col_x[2]), 0, UI_SCALE_X(col_w[2]),
            UI_SCALE_Y(10), FONT_MINI_14, COLOR_LABEL_BRIGHT, "FLKC",
            UI_SCALE_Y(36), FONT_VAL_32, COLOR_TEXT_DIM, "--.-",
            "\xC2\xB0", FONT_MINI_14);

        /* --- ROW 1: CAT TEMP (Col 0) | O.P MIN (Col 1) | FBKC (Col 2) --- */
        s_lbl_aux_ot_peak = create_grid_cell(
            s_left_zone, UI_SCALE_X(col_x[0]), UI_SCALE_Y(86), UI_SCALE_X(col_w[0]),
            UI_SCALE_Y(10), FONT_MINI_14, COLOR_LABEL_BRIGHT, "CAT TEMP",
            UI_SCALE_Y(34), FONT_VAL_32, COLOR_WARN_NORMAL, "--",
            UNIT_DEG_C, FONT_MINI_14);

        s_lbl_aux_op_min = create_grid_cell(
            s_left_zone, UI_SCALE_X(col_x[1]), UI_SCALE_Y(86), UI_SCALE_X(col_w[1]),
            UI_SCALE_Y(10), FONT_MINI_14, COLOR_LABEL_BRIGHT, "O.P MIN",
            UI_SCALE_Y(34), FONT_VAL_32, COLOR_WARN_NORMAL, "--.--",
            "bar", FONT_MINI_14);

        s_lbl_aux_fbkc = create_grid_cell(
            s_left_zone, UI_SCALE_X(col_x[2]), UI_SCALE_Y(86), UI_SCALE_X(col_w[2]),
            UI_SCALE_Y(10), FONT_MINI_14, COLOR_LABEL_BRIGHT, "FBKC",
            UI_SCALE_Y(34), FONT_VAL_32, COLOR_TEXT_DIM, "--.-",
            "\xC2\xB0", FONT_MINI_14);

        /* Top 2x3 Excel Gridlines (400px Right Zone) */
        add_grid_line(s_left_zone, s_aux_hdiv,    0,   86, 400,  86);
        add_grid_line(s_left_zone, s_aux_vdiv[0], 133, 0,  133, 172);
        add_grid_line(s_left_zone, s_aux_vdiv[1], 266, 0,  266, 172);
        add_grid_line(s_left_zone, s_div1,        0,  172, 400, 172);
    }

    /* --- 4 VERTICAL GAUGE COLUMNS (Label -> Value -> Differential Rect Bar) --- */
    {
        typedef struct {
            const char *title;
            const char *def_val;
            int32_t     min_v;
            int32_t     max_v;
            int32_t     init_v;
            bool        zone_mode;
            bool        reverse_zone;
            bool        muted;
            lv_obj_t  **title_lbl;
            lv_obj_t  **val_lbl;
            lv_obj_t  **bar;
        } vgauge_spec_t;

        const vgauge_spec_t specs[4] = {
            { "Water.T", "0 " UNIT_DEG_C,   50, 130,  50, true,  false, false, &s_lbl_water_title, &s_lbl_water_val, &s_bar_water },
            { "Oil.T",   "0 " UNIT_DEG_C,   30, 130,  30, true,  false, false, &s_lbl_oilt_title,  &s_lbl_oilt_val,  &s_bar_oilt  },
            { "Oil.P",   "NO SENSOR",        0, 1000,  0, false, false, true,  &s_lbl_oilp_title,  &s_lbl_oilp_val,  &s_bar_oilp  },
            { "Fuel",    "0 %",              0, 100,   0, true,  true,  false, &s_lbl_fuel_title,  &s_lbl_fuel_val,  &s_bar_fuel  },
        };
        const int32_t init_t1[4] = {
            s_thresholds.water_warn_c, s_thresholds.oil_warn_c, 0, s_thresholds.fuel_danger_pct
        };
        const int32_t init_t2[4] = {
            s_thresholds.water_danger_c, s_thresholds.oil_danger_c, 0, s_thresholds.fuel_warn_pct
        };
        gt86_ui_point_t *const vdivs[3] = { s_div2, s_div3, s_div4 };

        for (int col = 0; col < 4; col++) {
            int32_t col_x = UI_SCALE_X(1 + col * 100);
            int32_t col_w = UI_SCALE_X(98);
            int32_t bar_w = UI_SCALE_X(36);
            int32_t bar_h = UI_SCALE_Y(200);
            int32_t bar_x = col_x + (col_w - bar_w) / 2;

            lv_obj_t *lbl_t = lv_label_create(s_left_zone);
            lv_label_set_text(lbl_t, specs[col].title);
            lv_obj_set_pos(lbl_t, col_x, UI_SCALE_Y(190));
            lv_obj_set_size(lbl_t, col_w, LV_SIZE_CONTENT);
            lv_obj_add_style(lbl_t, &s_style_title, 0);
            lv_obj_set_style_text_align(lbl_t, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(lbl_t, FONT_SUB_18, 0);
            *(specs[col].title_lbl) = lbl_t;

            lv_obj_t *lbl_v = lv_label_create(s_left_zone);
            lv_label_set_text(lbl_v, specs[col].def_val);
            lv_obj_set_pos(lbl_v, col_x, UI_SCALE_Y(226));
            lv_obj_set_size(lbl_v, col_w, LV_SIZE_CONTENT);
            lv_obj_add_style(lbl_v, &s_style_val, 0);
            lv_obj_set_style_text_align(lbl_v, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(lbl_v, specs[col].muted ? FONT_MINI_14 : FONT_TITLE_20, 0);
            if (specs[col].muted) {
                lv_obj_set_style_text_color(lbl_v, COLOR_TEXT_MUTED, 0);
            }
            *(specs[col].val_lbl) = lbl_v;

            lv_obj_t *bar = create_diff_rect_bar(s_left_zone, bar_x, UI_SCALE_Y(260),
                                                 bar_w, bar_h, &s_vbars[col],
                                                 specs[col].min_v, specs[col].max_v,
                                                 specs[col].zone_mode, specs[col].reverse_zone,
                                                 (col != 2));
            vbar_set_state(&s_vbars[col], specs[col].init_v, false,
                           init_t1[col], init_t2[col], COLOR_WARN_NORMAL, true);
            *(specs[col].bar) = bar;

            if (col < 3) {
                int32_t vx = (col + 1) * 100;
                add_grid_line(s_left_zone, vdivs[col], vx, 172, vx, 479);
            }
        }
    }

    /* ------------------------------------------------------------------------
     * 2. LEFT 50% EXCEL GRID (Shared 1px borders at x=239 and x=399):
     *    - Far-Left Slot (x: 0, y: 0, w: 240, h: 480) -> RPM strip + SPEED + GEAR|VDC/CRUISE + IAT|PKB/DOOR
     *    - Center-Left Trip Zone (x: 239, y: 0, w: 161, h: 480) -> TRIP A/B + RANGE + TRIP DIST + AVG + INST + RESET
     * ------------------------------------------------------------------------ */
    {
        lv_obj_t *left_slot_zone = lv_obj_create(s_tile_gauges);
        lv_obj_set_size(left_slot_zone, UI_SCALE_X(240), UI_SCALE_Y(480));
        lv_obj_set_pos(left_slot_zone, 0, 0);
        lv_obj_add_style(left_slot_zone, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(left_slot_zone, false);

        int32_t rpm_max = (int32_t)s_thresholds.rpm_max_x100 * 100;
        int32_t rpm_t1  = (int32_t)s_thresholds.rpm_warn_x100 * 100;
        int32_t rpm_t2  = rpm_max - 200;
        s_bar_rpm = create_diff_rect_bar(left_slot_zone,
                                         UI_SCALE_X(5), UI_SCALE_Y(8),
                                         UI_SCALE_X(10), UI_SCALE_Y(464),
                                         &s_vbars[4], 0, rpm_max, true, false, false);
        vbar_set_state(&s_vbars[4], 0, false, rpm_t1, rpm_t2, COLOR_WARN_NORMAL, true);

        add_grid_line(left_slot_zone, s_lslot_vdiv, 20, 0, 20, 479);

        /* Cell 1: SPEED (y:0..160, h:160, w:218) */
        {
            lv_obj_t *speed_cell = lv_obj_create(left_slot_zone);
            lv_obj_remove_style_all(speed_cell);
            lv_obj_set_pos(speed_cell, UI_SCALE_X(21), 0);
            lv_obj_set_size(speed_cell, UI_SCALE_X(218), UI_SCALE_Y(160));
            lv_obj_set_scrollable(speed_cell, false);
            lv_obj_set_flex_flow(speed_cell, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(speed_cell, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_top(speed_cell, UI_SCALE_Y(8), 0);
            lv_obj_set_style_pad_bottom(speed_cell, UI_SCALE_Y(8), 0);

            lv_obj_t *lbl_spd_title = lv_label_create(speed_cell);
            lv_label_set_text(lbl_spd_title, "SPEED");
            lv_obj_set_style_text_font(lbl_spd_title, FONT_MINI_16, 0);
            lv_obj_set_style_text_color(lbl_spd_title, COLOR_LABEL_BRIGHT, 0);

            s_lbl_speed = lv_label_create(speed_cell);
            lv_label_set_text(s_lbl_speed, "0");
            lv_obj_set_style_text_font(s_lbl_speed, FONT_SPEED_72, 0);
            lv_obj_set_style_text_color(s_lbl_speed, COLOR_WARN_NORMAL, 0);
            lv_obj_set_style_text_letter_space(s_lbl_speed, -2, 0);

            lv_obj_t *lbl_spd_unit = lv_label_create(speed_cell);
            lv_label_set_text(lbl_spd_unit, "km/h");
            lv_obj_set_style_text_font(lbl_spd_unit, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(lbl_spd_unit, COLOR_TEXT_MUTED, 0);
        }

        add_grid_line(left_slot_zone, s_lslot_hdiv[0], 20, 160, 239, 160);

        /* Cell 2: 2x2 Grid (y:160..368, h:208) — Top-Left: GEAR (104px) / Bottom-Left: LOAD (104px) | Top-Right: VDC (104px) / Bottom-Right: CRUISE (104px) */
        {
            /* Left-Top: GEAR (x:21..129, y:160..264, w:108, h:104) */
            lv_obj_t *gear_cell = lv_obj_create(left_slot_zone);
            lv_obj_remove_style_all(gear_cell);
            lv_obj_set_pos(gear_cell, UI_SCALE_X(21), UI_SCALE_Y(160));
            lv_obj_set_size(gear_cell, UI_SCALE_X(108), UI_SCALE_Y(104));
            lv_obj_set_scrollable(gear_cell, false);
            lv_obj_set_flex_flow(gear_cell, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(gear_cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(gear_cell, UI_SCALE_Y(2), 0);

            lv_obj_t *lbl_gear_title = lv_label_create(gear_cell);
            lv_label_set_text(lbl_gear_title, "GEAR");
            lv_obj_set_style_text_font(lbl_gear_title, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(lbl_gear_title, COLOR_LABEL_BRIGHT, 0);

            s_lbl_aux_gear = lv_label_create(gear_cell);
            lv_label_set_text(s_lbl_aux_gear, "N");
            lv_obj_set_style_text_font(s_lbl_aux_gear, FONT_GEAR_56, 0);
            lv_obj_set_style_text_color(s_lbl_aux_gear, COLOR_ACCENT_CYAN, 0);

            /* Left-Bottom: Engine Load % (x:21..129, y:264..368, w:108, h:104) */
            s_lbl_engine_load = create_grid_cell(
                left_slot_zone, UI_SCALE_X(21), UI_SCALE_Y(264), UI_SCALE_X(108),
                UI_SCALE_Y(14), FONT_MINI_14, COLOR_LABEL_BRIGHT, "LOAD",
                UI_SCALE_Y(44), FONT_VAL_32, COLOR_TEXT_DIM, "--",
                "%", FONT_MINI_14);

            /* Right-Top: VDC Mode (x:131..239, y:160..263, w:108, h:104) */
            lv_obj_t *vdc_cell = lv_obj_create(left_slot_zone);
            lv_obj_remove_style_all(vdc_cell);
            lv_obj_set_pos(vdc_cell, UI_SCALE_X(131), UI_SCALE_Y(160));
            lv_obj_set_size(vdc_cell, UI_SCALE_X(108), UI_SCALE_Y(104));
            lv_obj_set_scrollable(vdc_cell, false);

            lv_obj_t *lbl_vdc_t = lv_label_create(vdc_cell);
            lv_label_set_text(lbl_vdc_t, "VDC");
            lv_obj_set_width(lbl_vdc_t, UI_SCALE_X(108));
            lv_obj_set_style_text_align(lbl_vdc_t, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(lbl_vdc_t, 0, UI_SCALE_Y(14));
            lv_obj_set_style_text_font(lbl_vdc_t, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(lbl_vdc_t, COLOR_LABEL_BRIGHT, 0);

            s_box_vdc_pill = lv_obj_create(vdc_cell);
            lv_obj_remove_style_all(s_box_vdc_pill);
            lv_obj_set_size(s_box_vdc_pill, UI_SCALE_X(96), UI_SCALE_Y(40));
            lv_obj_set_pos(s_box_vdc_pill, UI_SCALE_X(6), UI_SCALE_Y(42));
            lv_obj_set_style_radius(s_box_vdc_pill, 5, 0);
            lv_obj_set_style_bg_opa(s_box_vdc_pill, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(s_box_vdc_pill, 2, 0);
            lv_obj_set_style_border_opa(s_box_vdc_pill, LV_OPA_COVER, 0);
            lv_obj_set_scrollable(s_box_vdc_pill, false);
            lv_obj_set_hidden(s_box_vdc_pill, true); /* NORMAL: blank */

            s_lbl_vdc_pill = lv_label_create(s_box_vdc_pill);
            lv_label_set_text(s_lbl_vdc_pill, "");
            lv_obj_center(s_lbl_vdc_pill);
            lv_obj_set_style_text_font(s_lbl_vdc_pill, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(s_lbl_vdc_pill, lv_color_hex(0x000000), 0);

            /* Right-Bottom: Cruise Control (x:131..239, y:264..367, w:108, h:104) */
            lv_obj_t *cc_cell = lv_obj_create(left_slot_zone);
            lv_obj_remove_style_all(cc_cell);
            lv_obj_set_pos(cc_cell, UI_SCALE_X(131), UI_SCALE_Y(264));
            lv_obj_set_size(cc_cell, UI_SCALE_X(108), UI_SCALE_Y(104));
            lv_obj_set_scrollable(cc_cell, false);

            lv_obj_t *lbl_cc_t = lv_label_create(cc_cell);
            lv_label_set_text(lbl_cc_t, "CRUISE");
            lv_obj_set_width(lbl_cc_t, UI_SCALE_X(108));
            lv_obj_set_style_text_align(lbl_cc_t, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_pos(lbl_cc_t, 0, UI_SCALE_Y(14));
            lv_obj_set_style_text_font(lbl_cc_t, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(lbl_cc_t, COLOR_LABEL_BRIGHT, 0);

            s_box_cruise_pill = lv_obj_create(cc_cell);
            lv_obj_remove_style_all(s_box_cruise_pill);
            lv_obj_set_size(s_box_cruise_pill, UI_SCALE_X(96), UI_SCALE_Y(40));
            lv_obj_set_pos(s_box_cruise_pill, UI_SCALE_X(6), UI_SCALE_Y(42));
            lv_obj_set_style_radius(s_box_cruise_pill, 5, 0);
            lv_obj_set_style_bg_opa(s_box_cruise_pill, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(s_box_cruise_pill, 2, 0);
            lv_obj_set_style_border_opa(s_box_cruise_pill, LV_OPA_COVER, 0);
            lv_obj_set_scrollable(s_box_cruise_pill, false);
            lv_obj_set_hidden(s_box_cruise_pill, true); /* OFF: blank */

            s_lbl_cruise_pill = lv_label_create(s_box_cruise_pill);
            lv_label_set_text(s_lbl_cruise_pill, "");
            lv_obj_center(s_lbl_cruise_pill);
            lv_obj_set_style_text_font(s_lbl_cruise_pill, FONT_MINI_14, 0);

            add_grid_line(left_slot_zone, s_gear_vdiv, 130, 160, 130, 368);
            add_grid_line(left_slot_zone, s_gear_hdiv, 20, 264, 239, 264);
        }

        add_grid_line(left_slot_zone, s_lslot_hdiv[1], 20, 368, 239, 368);

        /* Cell 3: 5:5 Split (y:368..480, h:112) — Left: IAT (w:108) | Right: Top ((P)) (56px) / Bottom Door Lock (56px) */
        s_lbl_iat = create_grid_cell(
            left_slot_zone, UI_SCALE_X(21), UI_SCALE_Y(368), UI_SCALE_X(108),
            UI_SCALE_Y(18), FONT_MINI_14, COLOR_LABEL_BRIGHT, "IAT",
            UI_SCALE_Y(52), FONT_VAL_32, COLOR_WARN_NORMAL, "--",
            UNIT_DEG_C, FONT_MINI_14);

        add_grid_line(left_slot_zone, s_amb_vdiv, 130, 368, 130, 480);

        /* Right-Top: Parking Brake ((P)) Vector Icon (x:131..239, y:368..424, h:56) */
        {
            lv_obj_t *pkb_cell = lv_obj_create(left_slot_zone);
            lv_obj_remove_style_all(pkb_cell);
            lv_obj_set_pos(pkb_cell, UI_SCALE_X(131), UI_SCALE_Y(368));
            lv_obj_set_size(pkb_cell, UI_SCALE_X(108), UI_SCALE_Y(56));
            lv_obj_set_scrollable(pkb_cell, false);

            s_obj_pkb_icon = lv_obj_create(pkb_cell);
            lv_obj_remove_style_all(s_obj_pkb_icon);
            lv_obj_set_size(s_obj_pkb_icon, 44, 34);
            lv_obj_center(s_obj_pkb_icon);
            lv_obj_set_scrollable(s_obj_pkb_icon, false);
            lv_obj_add_event_cb(s_obj_pkb_icon, pkb_icon_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

            s_lbl_pkb_p = lv_label_create(s_obj_pkb_icon);
            lv_label_set_text(s_lbl_pkb_p, "P");
            lv_obj_center(s_lbl_pkb_p);
            lv_obj_set_style_text_font(s_lbl_pkb_p, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(s_lbl_pkb_p, lv_color_hex(0x2B2F36), 0);
        }

        add_grid_line(left_slot_zone, s_pkb_hdiv, 130, 424, 239, 424);

        /* Right-Bottom: Door Lock Padlock Icon + Label (x:131..239, y:424..480, h:56) */
        {
            lv_obj_t *door_cell = lv_obj_create(left_slot_zone);
            lv_obj_remove_style_all(door_cell);
            lv_obj_set_pos(door_cell, UI_SCALE_X(131), UI_SCALE_Y(424));
            lv_obj_set_size(door_cell, UI_SCALE_X(108), UI_SCALE_Y(56));
            lv_obj_set_scrollable(door_cell, false);
            lv_obj_set_flex_flow(door_cell, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(door_cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(door_cell, 6, 0);

            s_obj_door_icon = lv_obj_create(door_cell);
            lv_obj_remove_style_all(s_obj_door_icon);
            lv_obj_set_size(s_obj_door_icon, 24, 26);
            lv_obj_set_scrollable(s_obj_door_icon, false);
            lv_obj_add_event_cb(s_obj_door_icon, door_icon_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

            s_lbl_door_txt = lv_label_create(door_cell);
            lv_label_set_text(s_lbl_door_txt, "--");
            lv_obj_set_style_text_font(s_lbl_door_txt, FONT_MINI_14, 0);
            lv_obj_set_style_text_color(s_lbl_door_txt, lv_color_hex(0x2B2F36), 0);
        }
    }

    s_right_zone = lv_obj_create(s_tile_gauges);
    lv_obj_set_size(s_right_zone, UI_SCALE_X(161), UI_SCALE_Y(480));
    lv_obj_set_pos(s_right_zone, UI_SCALE_X(239), 0);
    lv_obj_add_style(s_right_zone, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_right_zone, false);

    /* --- Single TRIP A / TRIP B Toggle Button (Top Cell: y = 0 ~ 50) --- */
    s_btn_tab_a = lv_button_create(s_right_zone);
    lv_obj_set_size(s_btn_tab_a, UI_SCALE_X(140), UI_SCALE_Y(34));
    lv_obj_set_pos(s_btn_tab_a, UI_SCALE_X(10), UI_SCALE_Y(8));
    lv_obj_set_style_bg_opa(s_btn_tab_a, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_btn_tab_a, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_border_color(s_btn_tab_a, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_border_width(s_btn_tab_a, 2, 0);
    lv_obj_set_style_radius(s_btn_tab_a, 2, 0);
    lv_obj_add_event_cb(s_btn_tab_a, tab_click_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)2);

    s_lbl_tab_a = lv_label_create(s_btn_tab_a);
    lv_label_set_text(s_lbl_tab_a, "TRIP A");
    lv_obj_center(s_lbl_tab_a);
    lv_obj_set_style_text_color(s_lbl_tab_a, lv_color_hex(0x000000), 0);
    lv_obj_set_style_text_font(s_lbl_tab_a, FONT_MINI_14, 0);

    s_btn_tab_b = NULL;
    s_lbl_tab_b = NULL;

    add_grid_line(s_right_zone, s_rdiv_tabs, 0, 50, 160, 50);

    /* --- SECTION 1: RANGE (y = 50 ~ 145, 95px Excel cell height — TOP!) --- */
    create_trip_cell(s_right_zone, 50, "RANGE", "0", "km",
                     NULL, &s_lbl_range);
    add_grid_line(s_right_zone, s_rdiv1, 0, 145, 160, 145);

    /* --- SECTION 2: TRIP DIST (y = 145 ~ 240, 95px Excel cell height) --- */
    create_trip_cell(s_right_zone, 145, "TRIP DIST", "0.0", "km",
                     &s_lbl_trip_title, &s_lbl_trip_val);
    add_grid_line(s_right_zone, s_rdiv2, 0, 240, 160, 240);

    /* --- SECTION 3: AVG FUEL (y = 240 ~ 335, 95px Excel cell height) --- */
    create_trip_cell(s_right_zone, 240, "AVG FUEL", "0.0", "km/L",
                     &s_lbl_avg_title, &s_lbl_avg_val);
    add_grid_line(s_right_zone, s_rdiv3, 0, 335, 160, 335);

    /* --- SECTION 4: INST FUEL (y = 335 ~ 430, 95px Excel cell height) --- */
    create_trip_cell(s_right_zone, 335, "INST FUEL", "0.0", "km/L",
                     &s_lbl_inst_title, &s_lbl_inst_val);
    add_grid_line(s_right_zone, s_rdiv4, 0, 430, 160, 430);

    /* --- SECTION 5: TOUCH ACTION BUTTON CELL (y = 430 ~ 479) --- */
    {
        /* RESET TRIP Button (pos: 10, 438, size: 140x34) */
        s_btn_reset_all = lv_button_create(s_right_zone);
        lv_obj_set_pos(s_btn_reset_all, UI_SCALE_X(10), UI_SCALE_Y(438));
        lv_obj_set_size(s_btn_reset_all, UI_SCALE_X(140), UI_SCALE_Y(34));
        lv_obj_add_style(s_btn_reset_all, &s_style_action_btn, 0);
        lv_obj_set_style_radius(s_btn_reset_all, 2, 0);
        lv_obj_add_event_cb(s_btn_reset_all, reset_trip_avg_click_event_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl_btn_all = lv_label_create(s_btn_reset_all);
        lv_label_set_text(lbl_btn_all, "RESET TRIP");
        lv_obj_center(lbl_btn_all);
        lv_obj_set_style_text_color(lbl_btn_all, COLOR_BTN_TEXT, 0);
        lv_obj_set_style_text_font(lbl_btn_all, FONT_MINI_14, 0);
    }

    /* ========================================================================
     * TILE 0: SETTINGS CONTROL CENTER (800x480 / scaled for 480x272)
     * ======================================================================== */

    /* ------------------------------------------------------------------------
     * Header Bar: (x: 0, y: 0, w: 800, h: 48)
     * Title "GT86 SYSTEM SETTINGS", Live Mode Badge
     * ------------------------------------------------------------------------ */
    s_header_cont = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_header_cont, UI_SCALE_X(0), UI_SCALE_Y(0));
    lv_obj_set_size(s_header_cont, UI_SCALE_X(800), UI_SCALE_Y(48));
    lv_obj_add_style(s_header_cont, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_header_cont, false);

    /* Title: "GT86 시스템 설정" / "GR86 시스템 설정" */
    s_lbl_header_title = lv_label_create(s_header_cont);
    lv_label_set_text(s_lbl_header_title,
                      (s_settings.car_model == 1U) ? "GR86 시스템 설정" : "GT86 시스템 설정");
    lv_obj_align(s_lbl_header_title, LV_ALIGN_LEFT_MID, UI_SCALE_X(16), 0);
    lv_obj_set_style_text_color(s_lbl_header_title, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_text_font(s_lbl_header_title, FONT_KOR_20, 0);

    /* Live Mode Badge on Top Right: Vector LED Indicator + Clean Text */
    s_badge_mode = lv_obj_create(s_header_cont);
    lv_obj_set_pos(s_badge_mode, UI_SCALE_X(692), UI_SCALE_Y(8));
    lv_obj_set_size(s_badge_mode, UI_SCALE_X(96), UI_SCALE_Y(32));
    lv_obj_add_style(s_badge_mode, &s_style_action_btn, 0);
    lv_obj_set_scrollable(s_badge_mode, false);
    lv_obj_set_style_pad_all(s_badge_mode, 0, 0);

    /* Glowing LED Indicator Dot */
    s_dot_mode_badge = lv_obj_create(s_badge_mode);
    lv_obj_set_size(s_dot_mode_badge, UI_SCALE_X(10), UI_SCALE_Y(10));
    lv_obj_set_pos(s_dot_mode_badge, UI_SCALE_X(12), UI_SCALE_Y(11));
    lv_obj_set_style_radius(s_dot_mode_badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_dot_mode_badge, 0, 0);
    lv_obj_set_scrollable(s_dot_mode_badge, false);

    /* Mode Text Label */
    s_lbl_mode_badge = lv_label_create(s_badge_mode);
    lv_obj_set_pos(s_lbl_mode_badge, UI_SCALE_X(30), UI_SCALE_Y(7));
    lv_obj_set_style_text_font(s_lbl_mode_badge, FONT_KOR_14, 0);

    /* MCU Die Temperature Label on Top Right (left of Day/Night badge) */
    s_lbl_mcu_temp = lv_label_create(s_header_cont);
    lv_label_set_text(s_lbl_mcu_temp, "MCU --.-C");
    lv_obj_set_pos(s_lbl_mcu_temp, UI_SCALE_X(544), UI_SCALE_Y(16));
    lv_obj_set_size(s_lbl_mcu_temp, UI_SCALE_X(136), UI_SCALE_Y(20));
    lv_obj_set_style_text_align(s_lbl_mcu_temp, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(s_lbl_mcu_temp, FONT_MINI_14, 0);
    lv_obj_set_style_text_color(s_lbl_mcu_temp, lv_color_hex(0x9BA3AE), 0);

    /* ------------------------------------------------------------------------
     * Left Top (x: 0, y: 47, w: 280, h: 288): 화면 밝기
     * ------------------------------------------------------------------------ */
    s_card1 = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card1, UI_SCALE_X(0), UI_SCALE_Y(47));
    lv_obj_set_size(s_card1, UI_SCALE_X(280), UI_SCALE_Y(288));
    lv_obj_add_style(s_card1, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card1, false);

    lv_obj_t *lbl_c1_title = lv_label_create(s_card1);
    lv_label_set_text(lbl_c1_title, "화면 밝기");
    lv_obj_set_pos(lbl_c1_title, UI_SCALE_X(16), UI_SCALE_Y(12));
    lv_obj_add_style(lbl_c1_title, &s_style_card_title, 0);

    s_c1_div1[0].x = UI_SCALE_X(16);  s_c1_div1[0].y = UI_SCALE_Y(40);
    s_c1_div1[1].x = UI_SCALE_X(264); s_c1_div1[1].y = UI_SCALE_Y(40);
    lv_obj_t *c1_l1 = lv_line_create(s_card1);
    lv_line_set_points(c1_l1, s_c1_div1, 2);
    lv_obj_set_style_line_color(c1_l1, COLOR_DIVIDER, 0);

    /* 통합 화면 밝기 (10% ~ 100%, 10% 단위 - / + 스텝 버튼) */
    lv_obj_t *btn_bright_dec = lv_button_create(s_card1);
    lv_obj_set_pos(btn_bright_dec, UI_SCALE_X(16), UI_SCALE_Y(102));
    lv_obj_set_size(btn_bright_dec, UI_SCALE_X(68), UI_SCALE_Y(68));
    lv_obj_add_style(btn_bright_dec, &s_style_action_btn, 0);
    lv_obj_add_event_cb(btn_bright_dec, brightness_step_btn_event_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(-10));

    lv_obj_t *lbl_bright_dec = lv_label_create(btn_bright_dec);
    lv_label_set_text(lbl_bright_dec, "-");
    lv_obj_center(lbl_bright_dec);
    lv_obj_set_style_text_font(lbl_bright_dec, FONT_VAL_32, 0);
    lv_obj_set_style_text_color(lbl_bright_dec, COLOR_WARN_NORMAL, 0);

    s_lbl_day_val = lv_label_create(s_card1);
    lv_obj_set_pos(s_lbl_day_val, UI_SCALE_X(84), UI_SCALE_Y(118));
    lv_obj_set_width(s_lbl_day_val, UI_SCALE_X(112));
    lv_obj_set_style_text_align(s_lbl_day_val, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_lbl_day_val, FONT_VAL_32, 0);
    lv_obj_set_style_text_color(s_lbl_day_val, COLOR_WARN_CAUTION, 0);
    update_day_brightness_label(s_settings.day_brightness);

    lv_obj_t *btn_bright_inc = lv_button_create(s_card1);
    lv_obj_set_pos(btn_bright_inc, UI_SCALE_X(196), UI_SCALE_Y(102));
    lv_obj_set_size(btn_bright_inc, UI_SCALE_X(68), UI_SCALE_Y(68));
    lv_obj_add_style(btn_bright_inc, &s_style_action_btn, 0);
    lv_obj_add_event_cb(btn_bright_inc, brightness_step_btn_event_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(10));

    lv_obj_t *lbl_bright_inc = lv_label_create(btn_bright_inc);
    lv_label_set_text(lbl_bright_inc, "+");
    lv_obj_center(lbl_bright_inc);
    lv_obj_set_style_text_font(lbl_bright_inc, FONT_VAL_32, 0);
    lv_obj_set_style_text_color(lbl_bright_inc, COLOR_WARN_NORMAL, 0);

    lv_obj_t *lbl_bright_hint = lv_label_create(s_card1);
    lv_label_set_text(lbl_bright_hint, "10% ~ 100% (10% step)");
    lv_obj_set_pos(lbl_bright_hint, UI_SCALE_X(16), UI_SCALE_Y(188));
    lv_obj_set_width(lbl_bright_hint, UI_SCALE_X(248));
    lv_obj_set_style_text_align(lbl_bright_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(lbl_bright_hint, FONT_MINI_14, 0);
    lv_obj_set_style_text_color(lbl_bright_hint, lv_color_hex(0x8B949E), 0);

    /* ------------------------------------------------------------------------
     * Left Bottom (x: 0, y: 334, w: 280, h: 146): 시스템 / 연결 + USB 디스크 모드
     * ------------------------------------------------------------------------ */
    s_card_sys = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card_sys, UI_SCALE_X(0), UI_SCALE_Y(334));
    lv_obj_set_size(s_card_sys, UI_SCALE_X(280), UI_SCALE_Y(146));
    lv_obj_add_style(s_card_sys, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card_sys, false);

    lv_obj_t *lbl_csys_title = lv_label_create(s_card_sys);
    lv_label_set_text(lbl_csys_title, "시스템 / 연결");
    lv_obj_set_pos(lbl_csys_title, UI_SCALE_X(16), UI_SCALE_Y(10));
    lv_obj_add_style(lbl_csys_title, &s_style_card_title, 0);

    s_c_sys_div[0].x = UI_SCALE_X(16);  s_c_sys_div[0].y = UI_SCALE_Y(36);
    s_c_sys_div[1].x = UI_SCALE_X(264); s_c_sys_div[1].y = UI_SCALE_Y(36);
    lv_obj_t *csys_l1 = lv_line_create(s_card_sys);
    lv_line_set_points(csys_l1, s_c_sys_div, 2);
    lv_obj_set_style_line_color(csys_l1, COLOR_DIVIDER, 0);

    s_lbl_can_diag_rx = lv_label_create(s_card_sys);
    lv_label_set_text(s_lbl_can_diag_rx, "CAN 500k  RX:0 ERR:0");
    lv_obj_set_pos(s_lbl_can_diag_rx, UI_SCALE_X(16), UI_SCALE_Y(44));
    lv_obj_set_style_text_font(s_lbl_can_diag_rx, FONT_MINI_14, 0);
    lv_obj_set_style_text_color(s_lbl_can_diag_rx, lv_color_hex(0x9BA3AE), 0);

    s_lbl_can_diag_state = lv_label_create(s_card_sys);
    lv_label_set_text(s_lbl_can_diag_state, "USB + CAN READY");
    lv_obj_set_pos(s_lbl_can_diag_state, UI_SCALE_X(16), UI_SCALE_Y(66));
    lv_obj_set_style_text_font(s_lbl_can_diag_state, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_ACCENT_CYAN, 0);

    s_btn_usb_disk = lv_button_create(s_card_sys);
    lv_obj_set_pos(s_btn_usb_disk, UI_SCALE_X(16), UI_SCALE_Y(92));
    lv_obj_set_size(s_btn_usb_disk, UI_SCALE_X(248), UI_SCALE_Y(42));
    lv_obj_add_style(s_btn_usb_disk, &s_style_action_btn, 0);
    lv_obj_set_style_border_color(s_btn_usb_disk, COLOR_ACCENT_CYAN, 0);
    lv_obj_add_event_cb(s_btn_usb_disk, usb_disk_btn_click_cb, LV_EVENT_CLICKED, NULL);

    s_lbl_usb_disk = lv_label_create(s_btn_usb_disk);
    lv_label_set_text(s_lbl_usb_disk, "USB 디스크 모드");
    lv_obj_center(s_lbl_usb_disk);
    lv_obj_set_style_text_font(s_lbl_usb_disk, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(s_lbl_usb_disk, COLOR_ACCENT_CYAN, 0);

    /* ------------------------------------------------------------------------
     * Right Top (x: 279, y: 47, w: 521, h: 96): 통신 모드 (OFF | BLE | WI-FI)
     * ------------------------------------------------------------------------ */
    s_card2 = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card2, UI_SCALE_X(279), UI_SCALE_Y(47));
    lv_obj_set_size(s_card2, UI_SCALE_X(521), UI_SCALE_Y(96));
    lv_obj_add_style(s_card2, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card2, false);

    lv_obj_t *lbl_c2_title = lv_label_create(s_card2);
    lv_label_set_text(lbl_c2_title, "통신 모드");
    lv_obj_set_pos(lbl_c2_title, UI_SCALE_X(16), UI_SCALE_Y(16));
    lv_obj_add_style(lbl_c2_title, &s_style_card_title, 0);

    s_lbl_comm_status = lv_label_create(s_card2);
    lv_obj_set_pos(s_lbl_comm_status, UI_SCALE_X(16), UI_SCALE_Y(54));
    lv_obj_set_width(s_lbl_comm_status, UI_SCALE_X(166));
    lv_obj_set_style_text_align(s_lbl_comm_status, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(s_lbl_comm_status, FONT_KOR_14, 0);

    {
        static const char *const comm_labels[3] = { "OFF", "BLE", "WI-FI" };
        static const int32_t comm_rel_x[3] = { 192, 300, 408 };

        for (int i = 0; i < 3; i++) {
            lv_obj_t *btn = lv_button_create(s_card2);
            lv_obj_set_pos(btn, UI_SCALE_X(comm_rel_x[i]), UI_SCALE_Y(23));
            lv_obj_set_size(btn, UI_SCALE_X(98), UI_SCALE_Y(48));
            lv_obj_add_style(btn, &s_style_action_btn, 0);
            lv_obj_add_event_cb(btn, comm_mode_btn_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

            lv_obj_t *lbl = lv_label_create(btn);
            lv_label_set_text(lbl, comm_labels[i]);
            lv_obj_center(lbl);
            lv_obj_set_style_text_font(lbl, FONT_SUB_18, 0);

            s_btn_comm_mode[i] = btn;
            s_lbl_comm_mode[i] = lbl;
        }
    }
    update_comm_mode_ui();

    /* ------------------------------------------------------------------------
     * Right Middle Top (x: 279, y: 142, w: 521, h: 97): 데이터 초기화
     * ------------------------------------------------------------------------ */
    s_card3 = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card3, UI_SCALE_X(279), UI_SCALE_Y(142));
    lv_obj_set_size(s_card3, UI_SCALE_X(521), UI_SCALE_Y(97));
    lv_obj_add_style(s_card3, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card3, false);

    lv_obj_t *lbl_c3_title = lv_label_create(s_card3);
    lv_label_set_text(lbl_c3_title, "데이터 초기화");
    lv_obj_set_pos(lbl_c3_title, UI_SCALE_X(16), UI_SCALE_Y(16));
    lv_obj_add_style(lbl_c3_title, &s_style_card_title, 0);

    lv_obj_t *lbl_c3_sub = lv_label_create(s_card3);
    lv_label_set_text(lbl_c3_sub, "Trip A / 피크");
    lv_obj_set_pos(lbl_c3_sub, UI_SCALE_X(16), UI_SCALE_Y(54));
    lv_obj_set_style_text_color(lbl_c3_sub, lv_color_hex(0x8B949E), 0);
    lv_obj_set_style_text_font(lbl_c3_sub, FONT_KOR_14, 0);

    /* Button 1: Trip A 자동 초기화 순회 (없음 -> 시동 시 -> 주유 시) */
    s_btn_trip_auto_reset = lv_button_create(s_card3);
    lv_obj_set_pos(s_btn_trip_auto_reset, UI_SCALE_X(148), UI_SCALE_Y(24));
    lv_obj_set_size(s_btn_trip_auto_reset, UI_SCALE_X(222), UI_SCALE_Y(48));
    lv_obj_add_style(s_btn_trip_auto_reset, &s_style_action_btn, 0);
    lv_obj_add_event_cb(s_btn_trip_auto_reset, trip_auto_reset_click_cb, LV_EVENT_CLICKED, NULL);

    s_lbl_trip_auto_reset = lv_label_create(s_btn_trip_auto_reset);
    lv_obj_center(s_lbl_trip_auto_reset);
    lv_obj_set_style_text_font(s_lbl_trip_auto_reset, FONT_KOR_14, 0);
    update_trip_auto_reset_btn();

    /* Button 2: 피크 초기화 */
    s_btn_reset_peaks = lv_button_create(s_card3);
    lv_obj_set_pos(s_btn_reset_peaks, UI_SCALE_X(382), UI_SCALE_Y(24));
    lv_obj_set_size(s_btn_reset_peaks, UI_SCALE_X(124), UI_SCALE_Y(48));
    lv_obj_add_style(s_btn_reset_peaks, &s_style_action_btn, 0);
    lv_obj_add_event_cb(s_btn_reset_peaks, reset_peaks_click_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_rp = lv_label_create(s_btn_reset_peaks);
    lv_label_set_text(lbl_rp, "피크 초기화");
    lv_obj_center(lbl_rp);
    lv_obj_set_style_text_color(lbl_rp, COLOR_BTN_TEXT, 0);
    lv_obj_set_style_text_font(lbl_rp, FONT_KOR_14, 0);

    /* ------------------------------------------------------------------------
     * Right Middle Bottom (x: 279, y: 238, w: 521, h: 97): Wi-Fi 자동 끄기 (OFF | 1분 | 5분)
     * ------------------------------------------------------------------------ */
    s_card_car = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card_car, UI_SCALE_X(279), UI_SCALE_Y(238));
    lv_obj_set_size(s_card_car, UI_SCALE_X(521), UI_SCALE_Y(97));
    lv_obj_add_style(s_card_car, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card_car, false);

    lv_obj_t *lbl_woff_title = lv_label_create(s_card_car);
    lv_label_set_text(lbl_woff_title, "Wi-Fi 자동 끄기");
    lv_obj_set_pos(lbl_woff_title, UI_SCALE_X(16), UI_SCALE_Y(16));
    lv_obj_add_style(lbl_woff_title, &s_style_card_title, 0);

    s_lbl_wifi_off_status = lv_label_create(s_card_car);
    lv_obj_set_pos(s_lbl_wifi_off_status, UI_SCALE_X(16), UI_SCALE_Y(54));
    lv_obj_set_width(s_lbl_wifi_off_status, UI_SCALE_X(166));
    lv_obj_set_style_text_align(s_lbl_wifi_off_status, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(s_lbl_wifi_off_status, FONT_KOR_14, 0);

    {
        static const char *const woff_labels[3] = { "OFF", "1분", "5분" };
        static const int32_t woff_rel_x[3] = { 192, 300, 408 };

        for (int i = 0; i < 3; i++) {
            lv_obj_t *btn = lv_button_create(s_card_car);
            lv_obj_set_pos(btn, UI_SCALE_X(woff_rel_x[i]), UI_SCALE_Y(24));
            lv_obj_set_size(btn, UI_SCALE_X(98), UI_SCALE_Y(48));
            lv_obj_add_style(btn, &s_style_action_btn, 0);
            lv_obj_add_event_cb(btn, wifi_auto_off_btn_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

            lv_obj_t *lbl = lv_label_create(btn);
            lv_label_set_text(lbl, woff_labels[i]);
            lv_obj_center(lbl);
            lv_obj_set_style_text_font(lbl, FONT_KOR_18, 0);

            s_btn_wifi_off[i] = btn;
            s_lbl_wifi_off[i] = lbl;
        }
    }
    update_wifi_auto_off_ui();

    /* ------------------------------------------------------------------------
     * Right Bottom Split:
     *   Left  (x: 279, y: 334, w: 261, h: 146): 차량 진단 (DTC)
     *   Right (x: 539, y: 334, w: 261, h: 146): 확장 슬롯 (여유 공간)
     * ------------------------------------------------------------------------ */
    s_card4 = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card4, UI_SCALE_X(279), UI_SCALE_Y(334));
    lv_obj_set_size(s_card4, UI_SCALE_X(261), UI_SCALE_Y(146));
    lv_obj_add_style(s_card4, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card4, false);

    lv_obj_t *lbl_c4_title = lv_label_create(s_card4);
    lv_label_set_text(lbl_c4_title, "차량 진단");
    lv_obj_set_pos(lbl_c4_title, UI_SCALE_X(16), UI_SCALE_Y(12));
    lv_obj_add_style(lbl_c4_title, &s_style_card_title, 0);

    s_c4_div1[0].x = UI_SCALE_X(16);  s_c4_div1[0].y = UI_SCALE_Y(40);
    s_c4_div1[1].x = UI_SCALE_X(245); s_c4_div1[1].y = UI_SCALE_Y(40);
    lv_obj_t *c4_l1 = lv_line_create(s_card4);
    lv_line_set_points(c4_l1, s_c4_div1, 2);
    lv_obj_set_style_line_color(c4_l1, COLOR_DIVIDER, 0);

    {
        lv_obj_t *btn_dtc = lv_button_create(s_card4);
        lv_obj_set_pos(btn_dtc, UI_SCALE_X(16), UI_SCALE_Y(48));
        lv_obj_set_size(btn_dtc, UI_SCALE_X(229), UI_SCALE_Y(42));
        lv_obj_set_style_bg_color(btn_dtc, lv_color_hex(0x071E26), 0);
        lv_obj_set_style_bg_color(btn_dtc, lv_color_hex(0x0D3442), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(btn_dtc, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(btn_dtc, COLOR_ACCENT_CYAN, 0);
        lv_obj_set_style_border_width(btn_dtc, 1, 0);
        lv_obj_set_style_radius(btn_dtc, 6, 0);
        lv_obj_set_style_shadow_width(btn_dtc, 0, 0);
        lv_obj_set_style_pad_all(btn_dtc, 0, 0);
        lv_obj_add_event_cb(btn_dtc, dtc_open_btn_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl_dtc = lv_label_create(btn_dtc);
        lv_label_set_text(lbl_dtc, "고장코드 진단 (DTC)");
        lv_obj_set_style_text_font(lbl_dtc, FONT_KOR_14, 0);
        lv_obj_set_style_text_color(lbl_dtc, COLOR_ACCENT_CYAN, 0);
        lv_obj_center(lbl_dtc);

        lv_obj_t *btn_snif = lv_button_create(s_card4);
        lv_obj_set_pos(btn_snif, UI_SCALE_X(16), UI_SCALE_Y(96));
        lv_obj_set_size(btn_snif, UI_SCALE_X(229), UI_SCALE_Y(42));
        lv_obj_set_style_bg_color(btn_snif, lv_color_hex(0x0B2214), 0);
        lv_obj_set_style_bg_color(btn_snif, lv_color_hex(0x133A22), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(btn_snif, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(btn_snif, COLOR_ACCENT_GREEN, 0);
        lv_obj_set_style_border_width(btn_snif, 1, 0);
        lv_obj_set_style_radius(btn_snif, 6, 0);
        lv_obj_set_style_shadow_width(btn_snif, 0, 0);
        lv_obj_set_style_pad_all(btn_snif, 0, 0);
        lv_obj_add_event_cb(btn_snif, sniffer_open_btn_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl_snif = lv_label_create(btn_snif);
        lv_label_set_text(lbl_snif, "CAN SNIFFER");
        lv_obj_set_style_text_font(lbl_snif, GT86_FONT_16, 0);
        lv_obj_set_style_text_color(lbl_snif, COLOR_ACCENT_GREEN, 0);
        lv_obj_center(lbl_snif);
    }

    s_card4_ext = lv_obj_create(s_tile_settings);
    lv_obj_set_pos(s_card4_ext, UI_SCALE_X(539), UI_SCALE_Y(334));
    lv_obj_set_size(s_card4_ext, UI_SCALE_X(261), UI_SCALE_Y(146));
    lv_obj_add_style(s_card4_ext, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(s_card4_ext, false);

    lv_obj_t *lbl_ext_title = lv_label_create(s_card4_ext);
    lv_label_set_text(lbl_ext_title, "차량 제어");
    lv_obj_set_pos(lbl_ext_title, UI_SCALE_X(16), UI_SCALE_Y(12));
    lv_obj_add_style(lbl_ext_title, &s_style_card_title, 0);

    s_c4_div2[0].x = UI_SCALE_X(16);  s_c4_div2[0].y = UI_SCALE_Y(40);
    s_c4_div2[1].x = UI_SCALE_X(245); s_c4_div2[1].y = UI_SCALE_Y(40);
    lv_obj_t *c4_l2 = lv_line_create(s_card4_ext);
    lv_line_set_points(c4_l2, s_c4_div2, 2);
    lv_obj_set_style_line_color(c4_l2, COLOR_DIVIDER, 0);

    {
        lv_obj_t *btn_vctrl = lv_button_create(s_card4_ext);
        lv_obj_set_pos(btn_vctrl, UI_SCALE_X(16), UI_SCALE_Y(54));
        lv_obj_set_size(btn_vctrl, UI_SCALE_X(229), UI_SCALE_Y(64));
        lv_obj_set_style_bg_color(btn_vctrl, COLOR_BTN_BG, 0);
        lv_obj_set_style_bg_color(btn_vctrl, lv_color_hex(0x1B2432), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(btn_vctrl, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(btn_vctrl, COLOR_BTN_BORDER, 0);
        lv_obj_set_style_border_width(btn_vctrl, 1, 0);
        lv_obj_set_style_radius(btn_vctrl, 6, 0);
        lv_obj_set_style_shadow_width(btn_vctrl, 0, 0);
        lv_obj_set_style_pad_all(btn_vctrl, 0, 0);
        lv_obj_add_event_cb(btn_vctrl, vctrl_shortcut_btn_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl_vctrl = lv_label_create(btn_vctrl);
        lv_label_set_text(lbl_vctrl, "차량 제어 설정 >");
        lv_obj_set_style_text_font(lbl_vctrl, FONT_KOR_18, 0);
        lv_obj_set_style_text_color(lbl_vctrl, COLOR_BTN_TEXT, 0);
        lv_obj_center(lbl_vctrl);
    }

    /* Build Tile (0,1): Warning & Threshold Settings */
    create_thresholds_tile_43();

    /* Build Tile (0,2): Drivetrain & Tire Calibration */
    create_drivetrain_tile_43();

    /* Build Tile (0,3): Vehicle Control Settings (2x3 Grid) */
    create_vehicle_ctrl_tile_43();

    /* Build Tile (2,0): Track / Drift / Gymkhana */
    create_track_tile_43();
    create_wot_tile_43();

    /* Build Dedicated DTC Diagnosis Overlay Screen (800x480, initially hidden) */
    create_dtc_overlay_43(parent ? parent : lv_screen_active());

    /* Initialize Mode Badge Display */
    update_mode_badge();

    /* Default active tile is GAUGES (Tile 1) so driver sees telemetry upon boot */
    gt86_ui_43_set_active_tile(GT86_TILE_GAUGES, false);
}

static void update_fan_forced_ui(void)
{
    if (!s_btn_fan_forced || !s_lbl_fan_forced) return;
    if (s_fan_forced_on) {
        lv_obj_set_style_bg_color(s_btn_fan_forced, lv_color_hex(0x0A261A), 0);
        lv_obj_set_style_bg_color(s_btn_fan_forced, lv_color_hex(0x113B29), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_fan_forced, COLOR_ACCENT_GREEN, 0);
        lv_obj_set_style_text_color(s_lbl_fan_forced, COLOR_ACCENT_GREEN, 0);
        lv_label_set_text(s_lbl_fan_forced, "강제 팬 구동 : ON");
    } else {
        lv_obj_set_style_bg_color(s_btn_fan_forced, COLOR_BTN_BG, 0);
        lv_obj_set_style_bg_color(s_btn_fan_forced, lv_color_hex(0x1B2432), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_fan_forced, COLOR_BTN_BORDER, 0);
        lv_obj_set_style_text_color(s_lbl_fan_forced, COLOR_BTN_TEXT, 0);
        lv_label_set_text(s_lbl_fan_forced, "강제 팬 구동 : OFF");
    }
}

static void fan_forced_btn_cb(lv_event_t *e)
{
    (void)e;
    s_fan_forced_on = !s_fan_forced_on;
    update_fan_forced_ui();
    if (s_callbacks.on_vehicle_ctrl_changed) {
        gt86_ui_vehicle_ctrl_t ctrl = {0};
        ctrl.fan_100_on     = s_fan_forced_on;
        ctrl.auto_door_lock = s_auto_door_lock_on;
        s_callbacks.on_vehicle_ctrl_changed(&ctrl);
    }
}

static void update_auto_door_ui(void)
{
    if (!s_btn_auto_door || !s_lbl_auto_door) return;
    if (s_auto_door_lock_on) {
        lv_obj_set_style_bg_color(s_btn_auto_door, lv_color_hex(0x0A261A), 0);
        lv_obj_set_style_bg_color(s_btn_auto_door, lv_color_hex(0x113B29), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_auto_door, COLOR_ACCENT_GREEN, 0);
        lv_obj_set_style_text_color(s_lbl_auto_door, COLOR_ACCENT_GREEN, 0);
        lv_label_set_text(s_lbl_auto_door, "차속 잠금/해제 : ON");
    } else {
        lv_obj_set_style_bg_color(s_btn_auto_door, COLOR_BTN_BG, 0);
        lv_obj_set_style_bg_color(s_btn_auto_door, lv_color_hex(0x1B2432), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_auto_door, COLOR_BTN_BORDER, 0);
        lv_obj_set_style_text_color(s_lbl_auto_door, COLOR_BTN_TEXT, 0);
        lv_label_set_text(s_lbl_auto_door, "차속 잠금/해제 : OFF");
    }
}

static void auto_door_btn_cb(lv_event_t *e)
{
    (void)e;
    s_auto_door_lock_on = !s_auto_door_lock_on;
    update_auto_door_ui();
    if (s_callbacks.on_vehicle_ctrl_changed) {
        gt86_ui_vehicle_ctrl_t ctrl = {0};
        ctrl.fan_100_on     = s_fan_forced_on;
        ctrl.auto_door_lock = s_auto_door_lock_on;
        s_callbacks.on_vehicle_ctrl_changed(&ctrl);
    }
}

static void vctrl_shortcut_btn_cb(lv_event_t *e)
{
    (void)e;
    gt86_ui_43_set_active_tile(GT86_TILE_VEHICLE_CTRL, false);
}

static void vctrl_back_btn_cb(lv_event_t *e)
{
    (void)e;
    gt86_ui_43_set_active_tile(GT86_TILE_SETTINGS, false);
}

static void create_vehicle_ctrl_tile_43(void)
{
    if (!s_tile_vehicle_ctrl) return;

    /* Header Bar (x: 0, y: 0, w: 800, h: 48) */
    lv_obj_t *hdr = lv_obj_create(s_tile_vehicle_ctrl);
    lv_obj_set_pos(hdr, UI_SCALE_X(0), UI_SCALE_Y(0));
    lv_obj_set_size(hdr, UI_SCALE_X(800), UI_SCALE_Y(48));
    lv_obj_add_style(hdr, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *btn_back = lv_button_create(hdr);
    lv_obj_set_pos(btn_back, UI_SCALE_X(10), UI_SCALE_Y(6));
    lv_obj_set_size(btn_back, UI_SCALE_X(92), UI_SCALE_Y(34));
    lv_obj_add_style(btn_back, &s_style_action_btn, 0);
    lv_obj_set_style_radius(btn_back, 4, 0);
    lv_obj_add_event_cb(btn_back, vctrl_back_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, "< 설정");
    lv_obj_center(lbl_back);
    lv_obj_set_style_text_color(lbl_back, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_text_font(lbl_back, FONT_KOR_14, 0);

    lv_obj_t *lbl_hdr = lv_label_create(hdr);
    lv_label_set_text(lbl_hdr, "차량 제어 설정");
    lv_obj_align(lbl_hdr, LV_ALIGN_LEFT_MID, UI_SCALE_X(116), 0);
    lv_obj_set_style_text_color(lbl_hdr, COLOR_WARN_NORMAL, 0);
    lv_obj_set_style_text_font(lbl_hdr, FONT_KOR_20, 0);

    /* 2x3 Grid (2 rows x 3 columns, y: 47..480) */
    static const int32_t col_x[3] = { 0, 266, 533 };
    static const int32_t col_w[3] = { 267, 268, 267 };
    static const int32_t row_y[2] = { 47, 263 };
    static const int32_t row_h[2] = { 217, 217 };

    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < 3; c++) {
            lv_obj_t *cell = lv_obj_create(s_tile_vehicle_ctrl);
            lv_obj_set_pos(cell, UI_SCALE_X(col_x[c]), UI_SCALE_Y(row_y[r]));
            lv_obj_set_size(cell, UI_SCALE_X(col_w[c]), UI_SCALE_Y(row_h[r]));
            lv_obj_add_style(cell, &s_style_grid_zone, 0);
            lv_obj_set_scrollable(cell, false);

            if (r == 0 && c == 0) {
                /* Cell (1,1): 강제 팬 구동 */
                lv_obj_t *lbl_t = lv_label_create(cell);
                lv_label_set_text(lbl_t, "강제 팬 구동");
                lv_obj_set_pos(lbl_t, UI_SCALE_X(16), UI_SCALE_Y(14));
                lv_obj_add_style(lbl_t, &s_style_card_title, 0);

                s_btn_fan_forced = lv_button_create(cell);
                lv_obj_set_pos(s_btn_fan_forced, UI_SCALE_X(16), UI_SCALE_Y(66));
                lv_obj_set_size(s_btn_fan_forced, UI_SCALE_X(col_w[c] - 32), UI_SCALE_Y(72));
                lv_obj_set_style_bg_opa(s_btn_fan_forced, LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(s_btn_fan_forced, 1, 0);
                lv_obj_set_style_radius(s_btn_fan_forced, 6, 0);
                lv_obj_set_style_shadow_width(s_btn_fan_forced, 0, 0);
                lv_obj_set_style_pad_all(s_btn_fan_forced, 0, 0);
                lv_obj_add_event_cb(s_btn_fan_forced, fan_forced_btn_cb, LV_EVENT_CLICKED, NULL);

                s_lbl_fan_forced = lv_label_create(s_btn_fan_forced);
                lv_obj_set_style_text_font(s_lbl_fan_forced, FONT_KOR_18, 0);
                lv_obj_center(s_lbl_fan_forced);
                update_fan_forced_ui();

                s_lbl_fan_diag = lv_label_create(cell);
                lv_label_set_text(s_lbl_fan_diag, "ECU 7E8: READY");
                lv_obj_set_pos(s_lbl_fan_diag, UI_SCALE_X(12), UI_SCALE_Y(156));
                lv_obj_set_width(s_lbl_fan_diag, UI_SCALE_X(col_w[c] - 24));
                lv_obj_set_style_text_align(s_lbl_fan_diag, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_set_style_text_font(s_lbl_fan_diag, FONT_KOR_12, 0);
                lv_obj_set_style_text_color(s_lbl_fan_diag, COLOR_ACCENT_CYAN, 0);
            } else if (r == 0 && c == 1) {
                /* Cell (1,2): 차속 연동 도어 잠금 및 해제 */
                lv_obj_t *lbl_t = lv_label_create(cell);
                lv_label_set_text(lbl_t, "차속 연동 잠금/해제");
                lv_obj_set_pos(lbl_t, UI_SCALE_X(16), UI_SCALE_Y(14));
                lv_obj_add_style(lbl_t, &s_style_card_title, 0);

                s_btn_auto_door = lv_button_create(cell);
                lv_obj_set_pos(s_btn_auto_door, UI_SCALE_X(16), UI_SCALE_Y(66));
                lv_obj_set_size(s_btn_auto_door, UI_SCALE_X(col_w[c] - 32), UI_SCALE_Y(72));
                lv_obj_set_style_bg_opa(s_btn_auto_door, LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(s_btn_auto_door, 1, 0);
                lv_obj_set_style_radius(s_btn_auto_door, 6, 0);
                lv_obj_set_style_shadow_width(s_btn_auto_door, 0, 0);
                lv_obj_set_style_pad_all(s_btn_auto_door, 0, 0);
                lv_obj_add_event_cb(s_btn_auto_door, auto_door_btn_cb, LV_EVENT_CLICKED, NULL);

                s_lbl_auto_door = lv_label_create(s_btn_auto_door);
                lv_obj_set_style_text_font(s_lbl_auto_door, FONT_KOR_18, 0);
                lv_obj_center(s_lbl_auto_door);
                update_auto_door_ui();

                lv_obj_t *lbl_sub = lv_label_create(cell);
                lv_label_set_text(lbl_sub, "20km/h 잠금 / 사이드 해제");
                lv_obj_set_pos(lbl_sub, UI_SCALE_X(12), UI_SCALE_Y(156));
                lv_obj_set_width(lbl_sub, UI_SCALE_X(col_w[c] - 24));
                lv_obj_set_style_text_align(lbl_sub, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_set_style_text_font(lbl_sub, FONT_KOR_12, 0);
                lv_obj_set_style_text_color(lbl_sub, COLOR_TEXT_MUTED, 0);
            } else if (r == 0 && c == 2) {
                /* Cell (1,3): CAN 대상 차량 모드 (GT86 ZN6 기본 / GR86 ZN8) */
                lv_obj_t *lbl_t = lv_label_create(cell);
                lv_label_set_text(lbl_t, "CAN 대상 차량");
                lv_obj_set_pos(lbl_t, UI_SCALE_X(16), UI_SCALE_Y(14));
                lv_obj_add_style(lbl_t, &s_style_card_title, 0);

                static const char *const car_labels[2] = { "GT86 (ZN6)", "GR86 (ZN8)" };
                static const int32_t car_rel_y[2] = { 56, 114 };
                for (int i = 0; i < 2; i++) {
                    lv_obj_t *btn = lv_button_create(cell);
                    lv_obj_set_pos(btn, UI_SCALE_X(16), UI_SCALE_Y(car_rel_y[i]));
                    lv_obj_set_size(btn, UI_SCALE_X(col_w[c] - 32), UI_SCALE_Y(48));
                    lv_obj_add_style(btn, &s_style_action_btn, 0);
                    lv_obj_add_event_cb(btn, car_model_btn_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

                    lv_obj_t *lbl = lv_label_create(btn);
                    lv_label_set_text(lbl, car_labels[i]);
                    lv_obj_center(lbl);
                    lv_obj_set_style_text_font(lbl, FONT_MINI_16, 0);

                    s_btn_car_model[i] = btn;
                    s_lbl_car_model[i] = lbl;
                }

                s_lbl_car_status = lv_label_create(cell);
                lv_obj_set_pos(s_lbl_car_status, UI_SCALE_X(12), UI_SCALE_Y(172));
                lv_obj_set_width(s_lbl_car_status, UI_SCALE_X(col_w[c] - 24));
                lv_obj_set_style_text_align(s_lbl_car_status, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_set_style_text_font(s_lbl_car_status, FONT_MINI_14, 0);
                update_car_model_ui();
            }
        }
    }
}

void gt86_ui_43_set_vehicle_ctrl(const gt86_ui_vehicle_ctrl_t *ctrl)
{
    if (!ctrl) return;
    s_fan_forced_on     = ctrl->fan_100_on;
    s_auto_door_lock_on = ctrl->auto_door_lock;
    update_fan_forced_ui();
    update_auto_door_ui();
}

void gt86_ui_43_set_fan_status(const char *status_text)
{
    if (!s_lbl_fan_diag || !status_text || status_text[0] == '\0') return;
    lv_label_set_text(s_lbl_fan_diag, status_text);
}

/* ============================================================================
 * Dedicated OBD-II / UDS DTC Diagnosis Overlay Screen (v2, 800x480)
 * ============================================================================ */

static const char *dtc_source_name(uint8_t src)
{
    switch (src) {
        case 0:  return "ECU 확정";
        case 1:  return "ECU 대기";
        case 2:  return "ECU 영구";
        case 3:  return "ABS/VSC";
        case 4:  return "에어백 SRS";
        case 5:  return "EPS";
        case 6:  return "계기판";
        default: return "기타";
    }
}

static lv_color_t dtc_source_color(uint8_t src)
{
    return (src == 1U) ? COLOR_WARN_CAUTION : COLOR_WARN_DANGER;
}

static void dtc_ui_refresh(void)
{
    if (!s_dtc_overlay) return;

    /* 1. Header Status Pill */
    if (s_dtc_status_pill && s_dtc_status_lbl) {
        char pill_buf[36];
        lv_color_t fg = COLOR_TEXT_MUTED;
        lv_color_t bg = lv_color_hex(0x111622);
        lv_color_t bd = lv_color_hex(0x263042);

        if (s_dtc_clear_pending) {
            snprintf(pill_buf, sizeof(pill_buf), "소거 요청 중...");
            fg = COLOR_WARN_CAUTION;
            bg = lv_color_hex(0x261E07);
            bd = COLOR_WARN_CAUTION;
        } else if (s_dtc_list.scan_in_progress) {
            snprintf(pill_buf, sizeof(pill_buf), "스캔 중...");
            fg = COLOR_ACCENT_CYAN;
            bg = lv_color_hex(0x071E26);
            bd = COLOR_ACCENT_CYAN;
        } else if (!s_dtc_list.valid) {
            snprintf(pill_buf, sizeof(pill_buf), "대기 중");
        } else if (s_dtc_list.count == 0) {
            snprintf(pill_buf, sizeof(pill_buf), "정상 · 0 DTC");
            fg = COLOR_ACCENT_GREEN;
            bg = lv_color_hex(0x072617);
            bd = COLOR_ACCENT_GREEN;
        } else {
            snprintf(pill_buf, sizeof(pill_buf), "고장코드 %u건 감지", (unsigned)s_dtc_list.count);
            fg = COLOR_WARN_DANGER;
            bg = lv_color_hex(0x26080F);
            bd = COLOR_WARN_DANGER;
        }

        lv_label_set_text(s_dtc_status_lbl, pill_buf);
        lv_obj_set_style_text_color(s_dtc_status_lbl, fg, 0);
        lv_obj_set_style_bg_color(s_dtc_status_pill, bg, 0);
        lv_obj_set_style_border_color(s_dtc_status_pill, bd, 0);
    }

    /* 2. Clamp page & compute pagination */
    uint8_t count = s_dtc_list.count;
    if (count > GT86_UI_DTC_MAX_ITEMS) count = GT86_UI_DTC_MAX_ITEMS;
    uint8_t total_pages = (count > 0) ? (uint8_t)((count + 3U) / 4U) : 0U;
    if (total_pages == 0U) {
        s_dtc_page = 0;
    } else if (s_dtc_page >= total_pages) {
        s_dtc_page = (uint8_t)(total_pages - 1U);
    }

    /* 3. Rows vs Empty/Standby State */
    if (count == 0) {
        for (int i = 0; i < 4; i++) {
            if (s_dtc_row[i]) lv_obj_set_hidden(s_dtc_row[i], true);
        }
        if (s_dtc_empty_cont) lv_obj_set_hidden(s_dtc_empty_cont, false);
        if (s_dtc_empty_title) {
            if (s_dtc_list.scan_in_progress) {
                lv_label_set_text(s_dtc_empty_title, "ECU 전체 모듈 스캔 중...");
                lv_obj_set_style_text_color(s_dtc_empty_title, COLOR_ACCENT_CYAN, 0);
            } else if (!s_dtc_list.valid) {
                lv_label_set_text(s_dtc_empty_title, "스캔 버튼을 눌러 진단하세요");
                lv_obj_set_style_text_color(s_dtc_empty_title, COLOR_WARN_NORMAL, 0);
            } else {
                lv_label_set_text(s_dtc_empty_title, "저장된 고장코드가 없습니다");
                lv_obj_set_style_text_color(s_dtc_empty_title, COLOR_ACCENT_GREEN, 0);
            }
        }
    } else {
        if (s_dtc_empty_cont) lv_obj_set_hidden(s_dtc_empty_cont, true);
        uint8_t base = (uint8_t)(s_dtc_page * 4U);
        for (int i = 0; i < 4; i++) {
            uint8_t idx = (uint8_t)(base + i);
            if (!s_dtc_row[i]) continue;
            if (idx < count) {
                const gt86_ui_dtc_item_t *it = &s_dtc_list.items[idx];
                lv_obj_set_hidden(s_dtc_row[i], false);
                if (s_dtc_row_bar[i]) {
                    lv_obj_set_style_bg_color(s_dtc_row_bar[i], dtc_source_color(it->source), 0);
                }
                if (s_dtc_row_code[i]) {
                    lv_label_set_text(s_dtc_row_code[i], it->code[0] ? it->code : "-----");
                }
                if (s_dtc_row_ko[i]) {
                    lv_label_set_text(s_dtc_row_ko[i], it->desc_ko[0] ? it->desc_ko : "상세 정보 없음");
                }
                if (s_dtc_row_en[i]) {
                    lv_label_set_text(s_dtc_row_en[i], it->desc_en[0] ? it->desc_en : "");
                }
            } else {
                lv_obj_set_hidden(s_dtc_row[i], true);
            }
        }
    }

    /* 4. Pagination Controls */
    if (s_dtc_lbl_page) {
        if (total_pages == 0U) {
            lv_label_set_text(s_dtc_lbl_page, "-/-");
        } else {
            char pbuf[16];
            snprintf(pbuf, sizeof(pbuf), "%u/%u", (unsigned)(s_dtc_page + 1U), (unsigned)total_pages);
            lv_label_set_text(s_dtc_lbl_page, pbuf);
        }
    }
    if (s_dtc_btn_up) {
        bool en_up = (count > 4U && s_dtc_page > 0U);
        lv_obj_set_style_opa(s_dtc_btn_up, en_up ? LV_OPA_COVER : 80, 0);
        lv_obj_set_clickable(s_dtc_btn_up, en_up);
    }
    if (s_dtc_btn_dn) {
        bool en_dn = ((uint32_t)(s_dtc_page + 1U) * 4U < (uint32_t)count);
        lv_obj_set_style_opa(s_dtc_btn_dn, en_dn ? LV_OPA_COVER : 80, 0);
        lv_obj_set_clickable(s_dtc_btn_dn, en_dn);
    }
}

static void dtc_screen_open(void)
{
    if (!s_dtc_overlay) return;
    if (s_dtc_clear_modal)  lv_obj_set_hidden(s_dtc_clear_modal, true);
    if (s_dtc_detail_modal) lv_obj_set_hidden(s_dtc_detail_modal, true);
    dtc_ui_refresh();
    lv_obj_set_hidden(s_dtc_overlay, false);
    lv_obj_move_foreground(s_dtc_overlay);
    lv_obj_invalidate(s_dtc_overlay);
}

static void dtc_screen_close(void)
{
    if (s_dtc_clear_modal)  lv_obj_set_hidden(s_dtc_clear_modal, true);
    if (s_dtc_detail_modal) lv_obj_set_hidden(s_dtc_detail_modal, true);
    if (s_dtc_overlay)      lv_obj_set_hidden(s_dtc_overlay, true);
    if (s_tileview) {
        lv_obj_t *scr = lv_obj_get_screen(s_tileview);
        lv_obj_invalidate(scr ? scr : s_tileview);
    }
}

static void dtc_open_btn_cb(lv_event_t *e)
{
    (void)e;
    dtc_screen_open();
}

static void dtc_back_btn_cb(lv_event_t *e)
{
    (void)e;
    dtc_screen_close();
}

static void dtc_page_up_cb(lv_event_t *e)
{
    (void)e;
    if (s_dtc_page > 0U) {
        s_dtc_page--;
        dtc_ui_refresh();
    }
}

static void dtc_page_dn_cb(lv_event_t *e)
{
    (void)e;
    if ((uint32_t)(s_dtc_page + 1U) * 4U < (uint32_t)s_dtc_list.count) {
        s_dtc_page++;
        dtc_ui_refresh();
    }
}

static void dtc_scan_btn_cb(lv_event_t *e)
{
    (void)e;
    s_dtc_clear_pending = false;
    s_dtc_list.scan_in_progress = true;
    dtc_ui_refresh();
    if (s_callbacks.on_dtc_read) {
        s_callbacks.on_dtc_read();
    }
}

static void dtc_clear_open_cb(lv_event_t *e)
{
    (void)e;
    if (s_dtc_clear_modal) {
        lv_obj_set_hidden(s_dtc_clear_modal, false);
        lv_obj_move_foreground(s_dtc_clear_modal);
    }
}

static void dtc_clear_cancel_cb(lv_event_t *e)
{
    (void)e;
    if (s_dtc_clear_modal) {
        lv_obj_set_hidden(s_dtc_clear_modal, true);
    }
}

static void dtc_clear_confirm_cb(lv_event_t *e)
{
    (void)e;
    if (s_dtc_clear_modal) {
        lv_obj_set_hidden(s_dtc_clear_modal, true);
    }
    s_dtc_clear_pending = true;
    dtc_ui_refresh();
    if (s_callbacks.on_dtc_clear) {
        s_callbacks.on_dtc_clear();
    }
}

static void dtc_row_click_cb(lv_event_t *e)
{
    int slot = (int)(intptr_t)lv_event_get_user_data(e);
    uint8_t idx = (uint8_t)(s_dtc_page * 4U + (uint8_t)slot);
    if (idx >= s_dtc_list.count || idx >= GT86_UI_DTC_MAX_ITEMS || !s_dtc_detail_modal) return;

    const gt86_ui_dtc_item_t *it = &s_dtc_list.items[idx];
    lv_color_t sc = dtc_source_color(it->source);

    if (s_dtc_det_code) {
        lv_label_set_text(s_dtc_det_code, it->code[0] ? it->code : "-----");
    }
    if (s_dtc_det_src_badge && s_dtc_det_src_lbl) {
        lv_label_set_text(s_dtc_det_src_lbl, dtc_source_name(it->source));
        lv_obj_set_style_text_color(s_dtc_det_src_lbl, sc, 0);
        lv_obj_set_style_border_color(s_dtc_det_src_badge, sc, 0);
        lv_obj_set_style_bg_color(s_dtc_det_src_badge,
                                  (it->source == 1U) ? lv_color_hex(0x261E07) : lv_color_hex(0x26080F), 0);
    }
    if (s_dtc_det_ko) {
        lv_label_set_text(s_dtc_det_ko, it->desc_ko[0] ? it->desc_ko : "상세 정보 없음");
    }
    if (s_dtc_det_en) {
        lv_label_set_text(s_dtc_det_en, it->desc_en[0] ? it->desc_en : "");
    }
    if (s_dtc_det_freeze) {
        if (s_dtc_list.freeze_valid) {
            char fbuf[96];
            snprintf(fbuf, sizeof(fbuf),
                     "프리즈 프레임: %u RPM  |  %d km/h  |  수온 %d C  |  TPS %d%%",
                     (unsigned)s_dtc_list.freeze_rpm,
                     (int)(s_dtc_list.freeze_speed_kmh + 0.5f),
                     (int)(s_dtc_list.freeze_water_c + (s_dtc_list.freeze_water_c >= 0.0f ? 0.5f : -0.5f)),
                     (int)(s_dtc_list.freeze_throttle_pct + 0.5f));
            lv_label_set_text(s_dtc_det_freeze, fbuf);
            lv_obj_set_style_text_color(s_dtc_det_freeze, COLOR_ACCENT_CYAN, 0);
        } else {
            lv_label_set_text(s_dtc_det_freeze, "프리즈 프레임 데이터 없음");
            lv_obj_set_style_text_color(s_dtc_det_freeze, COLOR_TEXT_MUTED, 0);
        }
    }

    lv_obj_set_hidden(s_dtc_detail_modal, false);
    lv_obj_move_foreground(s_dtc_detail_modal);
}

static void dtc_detail_close_cb(lv_event_t *e)
{
    (void)e;
    if (s_dtc_detail_modal) {
        lv_obj_set_hidden(s_dtc_detail_modal, true);
    }
}

static void create_dtc_overlay_43(lv_obj_t *root)
{
    if (!root) return;

    s_dtc_overlay = lv_obj_create(root);
    lv_obj_set_pos(s_dtc_overlay, 0, 0);
    lv_obj_set_size(s_dtc_overlay, GT86_DISP_43_WIDTH, GT86_DISP_43_HEIGHT);
    lv_obj_set_style_bg_color(s_dtc_overlay, COLOR_BG_PANEL, 0);
    lv_obj_set_style_bg_opa(s_dtc_overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_dtc_overlay, 0, 0);
    lv_obj_set_style_radius(s_dtc_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_dtc_overlay, 0, 0);
    lv_obj_set_scrollable(s_dtc_overlay, false);
    lv_obj_set_gesture_bubble(s_dtc_overlay, false);
    lv_obj_set_clickable(s_dtc_overlay, true);
    lv_obj_set_hidden(s_dtc_overlay, true);

    /* 1. Header (x:0, y:0, w:800, h:52) */
    lv_obj_t *hdr = lv_obj_create(s_dtc_overlay);
    lv_obj_set_pos(hdr, 0, 0);
    lv_obj_set_size(hdr, UI_SCALE_X(800), UI_SCALE_Y(52));
    lv_obj_add_style(hdr, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *btn_back = lv_button_create(hdr);
    lv_obj_set_pos(btn_back, UI_SCALE_X(12), UI_SCALE_Y(9));
    lv_obj_set_size(btn_back, UI_SCALE_X(108), UI_SCALE_Y(34));
    lv_obj_set_style_bg_color(btn_back, COLOR_BTN_BG, 0);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0x222C3D), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn_back, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_back, COLOR_BTN_BORDER, 0);
    lv_obj_set_style_border_width(btn_back, 1, 0);
    lv_obj_set_style_radius(btn_back, 6, 0);
    lv_obj_set_style_shadow_width(btn_back, 0, 0);
    lv_obj_set_style_pad_all(btn_back, 0, 0);
    lv_obj_add_event_cb(btn_back, dtc_back_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, "< 설정");
    lv_obj_set_style_text_font(lbl_back, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(lbl_back, COLOR_WARN_NORMAL, 0);
    lv_obj_center(lbl_back);

    lv_obj_t *lbl_title = lv_label_create(hdr);
    lv_label_set_text(lbl_title, "OBD-II 고장코드 진단");
    lv_obj_set_pos(lbl_title, UI_SCALE_X(132), UI_SCALE_Y(14));
    lv_obj_set_style_text_font(lbl_title, FONT_KOR_20, 0);
    lv_obj_set_style_text_color(lbl_title, COLOR_WARN_NORMAL, 0);

    s_dtc_status_pill = lv_obj_create(hdr);
    lv_obj_set_pos(s_dtc_status_pill, UI_SCALE_X(598), UI_SCALE_Y(10));
    lv_obj_set_size(s_dtc_status_pill, UI_SCALE_X(190), UI_SCALE_Y(32));
    lv_obj_set_style_bg_color(s_dtc_status_pill, lv_color_hex(0x111622), 0);
    lv_obj_set_style_bg_opa(s_dtc_status_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_dtc_status_pill, lv_color_hex(0x263042), 0);
    lv_obj_set_style_border_width(s_dtc_status_pill, 1, 0);
    lv_obj_set_style_radius(s_dtc_status_pill, 16, 0);
    lv_obj_set_style_pad_all(s_dtc_status_pill, 0, 0);
    lv_obj_set_scrollable(s_dtc_status_pill, false);

    s_dtc_status_lbl = lv_label_create(s_dtc_status_pill);
    lv_label_set_text(s_dtc_status_lbl, "대기 중");
    lv_obj_set_style_text_font(s_dtc_status_lbl, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(s_dtc_status_lbl, COLOR_TEXT_MUTED, 0);
    lv_obj_center(s_dtc_status_lbl);

    /* 2. Left Wide DTC List Panel (x:0, y:51, w:600, h:429) */
    lv_obj_t *list_panel = lv_obj_create(s_dtc_overlay);
    lv_obj_set_pos(list_panel, 0, UI_SCALE_Y(51));
    lv_obj_set_size(list_panel, UI_SCALE_X(600), UI_SCALE_Y(429));
    lv_obj_add_style(list_panel, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(list_panel, false);

    /* 4 Fixed DTC Rows (no touch scroll) */
    for (int i = 0; i < 4; i++) {
        lv_obj_t *row = lv_obj_create(list_panel);
        lv_obj_set_pos(row, UI_SCALE_X(12), UI_SCALE_Y(10 + i * 104));
        lv_obj_set_size(row, UI_SCALE_X(516), UI_SCALE_Y(95));
        lv_obj_set_style_bg_color(row, lv_color_hex(0x0A0E16), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x141C2B), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(0x232D40), 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_radius(row, 6, 0);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_set_hidden(row, true);
        lv_obj_add_event_cb(row, dtc_row_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *bar = lv_obj_create(row);
        lv_obj_set_pos(bar, 0, 0);
        lv_obj_set_size(bar, UI_SCALE_X(5), UI_SCALE_Y(93));
        lv_obj_set_style_bg_color(bar, COLOR_WARN_DANGER, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_radius(bar, 0, 0);
        lv_obj_set_style_pad_all(bar, 0, 0);
        lv_obj_set_clickable(bar, false);

        lv_obj_t *lbl_code = lv_label_create(row);
        lv_label_set_text(lbl_code, "P0000");
        lv_obj_set_pos(lbl_code, UI_SCALE_X(16), UI_SCALE_Y(30));
        lv_obj_set_width(lbl_code, UI_SCALE_X(112));
        lv_obj_set_style_text_font(lbl_code, FONT_VAL_28, 0);
        lv_obj_set_style_text_color(lbl_code, COLOR_WARN_NORMAL, 0);
        lv_obj_set_clickable(lbl_code, false);

        lv_obj_t *lbl_ko = lv_label_create(row);
        lv_label_set_text(lbl_ko, "");
        lv_obj_set_pos(lbl_ko, UI_SCALE_X(136), UI_SCALE_Y(18));
        lv_obj_set_width(lbl_ko, UI_SCALE_X(366));
        lv_label_set_long_mode(lbl_ko, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(lbl_ko, FONT_KOR_18, 0);
        lv_obj_set_style_text_color(lbl_ko, lv_color_hex(0xF0F4F8), 0);
        lv_obj_set_clickable(lbl_ko, false);

        lv_obj_t *lbl_en = lv_label_create(row);
        lv_label_set_text(lbl_en, "");
        lv_obj_set_pos(lbl_en, UI_SCALE_X(136), UI_SCALE_Y(54));
        lv_obj_set_width(lbl_en, UI_SCALE_X(366));
        lv_label_set_long_mode(lbl_en, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(lbl_en, FONT_DESC_12, 0);
        lv_obj_set_style_text_color(lbl_en, lv_color_hex(0x828E9E), 0);
        lv_obj_set_clickable(lbl_en, false);

        s_dtc_row[i]      = row;
        s_dtc_row_bar[i]  = bar;
        s_dtc_row_code[i] = lbl_code;
        s_dtc_row_ko[i]   = lbl_ko;
        s_dtc_row_en[i]   = lbl_en;
    }

    /* Empty / Standby State Container */
    s_dtc_empty_cont = lv_obj_create(list_panel);
    lv_obj_set_pos(s_dtc_empty_cont, UI_SCALE_X(12), UI_SCALE_Y(10));
    lv_obj_set_size(s_dtc_empty_cont, UI_SCALE_X(516), UI_SCALE_Y(409));
    lv_obj_set_style_bg_opa(s_dtc_empty_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_dtc_empty_cont, 0, 0);
    lv_obj_set_style_pad_all(s_dtc_empty_cont, 0, 0);
    lv_obj_set_scrollable(s_dtc_empty_cont, false);
    lv_obj_set_clickable(s_dtc_empty_cont, false);

    s_dtc_empty_title = lv_label_create(s_dtc_empty_cont);
    lv_label_set_text(s_dtc_empty_title, "스캔 버튼을 눌러 진단하세요");
    lv_obj_set_width(s_dtc_empty_title, UI_SCALE_X(500));
    lv_obj_set_style_text_align(s_dtc_empty_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_dtc_empty_title, FONT_KOR_20, 0);
    lv_obj_set_style_text_color(s_dtc_empty_title, COLOR_WARN_NORMAL, 0);
    lv_obj_align(s_dtc_empty_title, LV_ALIGN_CENTER, 0, UI_SCALE_Y(-18));

    s_dtc_empty_sub = lv_label_create(s_dtc_empty_cont);
    lv_label_set_text(s_dtc_empty_sub, "ECU · ABS · 에어백 · EPS 통합 진단");
    lv_obj_set_width(s_dtc_empty_sub, UI_SCALE_X(500));
    lv_obj_set_style_text_align(s_dtc_empty_sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_dtc_empty_sub, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(s_dtc_empty_sub, COLOR_TEXT_MUTED, 0);
    lv_obj_align(s_dtc_empty_sub, LV_ALIGN_CENTER, 0, UI_SCALE_Y(20));

    /* Right Edge Pagination Strip inside List Panel (x:538, y:0, w:62, h:429) */
    lv_obj_t *page_bar = lv_obj_create(list_panel);
    lv_obj_set_pos(page_bar, UI_SCALE_X(538), 0);
    lv_obj_set_size(page_bar, UI_SCALE_X(62), UI_SCALE_Y(429));
    lv_obj_set_style_bg_color(page_bar, lv_color_hex(0x05070B), 0);
    lv_obj_set_style_bg_opa(page_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(page_bar, lv_color_hex(0x263042), 0);
    lv_obj_set_style_border_width(page_bar, 1, 0);
    lv_obj_set_style_border_side(page_bar, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_radius(page_bar, 0, 0);
    lv_obj_set_style_pad_all(page_bar, 0, 0);
    lv_obj_set_scrollable(page_bar, false);

    s_dtc_btn_up = lv_button_create(page_bar);
    lv_obj_set_pos(s_dtc_btn_up, UI_SCALE_X(8), UI_SCALE_Y(10));
    lv_obj_set_size(s_dtc_btn_up, UI_SCALE_X(46), UI_SCALE_Y(162));
    lv_obj_set_style_bg_color(s_dtc_btn_up, COLOR_BTN_BG, 0);
    lv_obj_set_style_bg_color(s_dtc_btn_up, lv_color_hex(0x222C3D), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(s_dtc_btn_up, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_dtc_btn_up, COLOR_BTN_BORDER, 0);
    lv_obj_set_style_border_width(s_dtc_btn_up, 1, 0);
    lv_obj_set_style_radius(s_dtc_btn_up, 6, 0);
    lv_obj_set_style_shadow_width(s_dtc_btn_up, 0, 0);
    lv_obj_set_style_pad_all(s_dtc_btn_up, 0, 0);
    lv_obj_add_event_cb(s_dtc_btn_up, dtc_page_up_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_up = lv_label_create(s_dtc_btn_up);
    lv_label_set_text(lbl_up, LV_SYMBOL_UP);
    lv_obj_set_style_text_font(lbl_up, FONT_VAL_24, 0);
    lv_obj_set_style_text_color(lbl_up, COLOR_WARN_NORMAL, 0);
    lv_obj_center(lbl_up);

    s_dtc_lbl_page = lv_label_create(page_bar);
    lv_label_set_text(s_dtc_lbl_page, "-/-");
    lv_obj_set_pos(s_dtc_lbl_page, 0, UI_SCALE_Y(198));
    lv_obj_set_width(s_dtc_lbl_page, UI_SCALE_X(62));
    lv_obj_set_style_text_align(s_dtc_lbl_page, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_dtc_lbl_page, FONT_MINI_14, 0);
    lv_obj_set_style_text_color(s_dtc_lbl_page, COLOR_TEXT_MUTED, 0);

    s_dtc_btn_dn = lv_button_create(page_bar);
    lv_obj_set_pos(s_dtc_btn_dn, UI_SCALE_X(8), UI_SCALE_Y(256));
    lv_obj_set_size(s_dtc_btn_dn, UI_SCALE_X(46), UI_SCALE_Y(162));
    lv_obj_set_style_bg_color(s_dtc_btn_dn, COLOR_BTN_BG, 0);
    lv_obj_set_style_bg_color(s_dtc_btn_dn, lv_color_hex(0x222C3D), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(s_dtc_btn_dn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_dtc_btn_dn, COLOR_BTN_BORDER, 0);
    lv_obj_set_style_border_width(s_dtc_btn_dn, 1, 0);
    lv_obj_set_style_radius(s_dtc_btn_dn, 6, 0);
    lv_obj_set_style_shadow_width(s_dtc_btn_dn, 0, 0);
    lv_obj_set_style_pad_all(s_dtc_btn_dn, 0, 0);
    lv_obj_add_event_cb(s_dtc_btn_dn, dtc_page_dn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_dn = lv_label_create(s_dtc_btn_dn);
    lv_label_set_text(lbl_dn, LV_SYMBOL_DOWN);
    lv_obj_set_style_text_font(lbl_dn, FONT_VAL_24, 0);
    lv_obj_set_style_text_color(lbl_dn, COLOR_WARN_NORMAL, 0);
    lv_obj_center(lbl_dn);

    /* 3. Right Compact Action Panel (x:599, y:51, w:201, h:429) */
    lv_obj_t *act_panel = lv_obj_create(s_dtc_overlay);
    lv_obj_set_pos(act_panel, UI_SCALE_X(599), UI_SCALE_Y(51));
    lv_obj_set_size(act_panel, UI_SCALE_X(201), UI_SCALE_Y(429));
    lv_obj_add_style(act_panel, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(act_panel, false);

    /* Scan Button (x:12, y:14, w:177, h:92) */
    lv_obj_t *btn_scan = lv_button_create(act_panel);
    lv_obj_set_pos(btn_scan, UI_SCALE_X(12), UI_SCALE_Y(14));
    lv_obj_set_size(btn_scan, UI_SCALE_X(177), UI_SCALE_Y(92));
    lv_obj_set_style_bg_color(btn_scan, lv_color_hex(0x071E26), 0);
    lv_obj_set_style_bg_color(btn_scan, lv_color_hex(0x0E3645), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn_scan, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_scan, COLOR_ACCENT_CYAN, 0);
    lv_obj_set_style_border_width(btn_scan, 1, 0);
    lv_obj_set_style_radius(btn_scan, 6, 0);
    lv_obj_set_style_shadow_width(btn_scan, 0, 0);
    lv_obj_set_style_pad_all(btn_scan, 0, 0);
    lv_obj_add_event_cb(btn_scan, dtc_scan_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_scan_t = lv_label_create(btn_scan);
    lv_label_set_text(lbl_scan_t, "고장코드 스캔");
    lv_obj_set_style_text_font(lbl_scan_t, FONT_KOR_18, 0);
    lv_obj_set_style_text_color(lbl_scan_t, COLOR_ACCENT_CYAN, 0);
    lv_obj_align(lbl_scan_t, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(22));

    lv_obj_t *lbl_scan_s = lv_label_create(btn_scan);
    lv_label_set_text(lbl_scan_s, "ECU 전체 코드 읽기");
    lv_obj_set_style_text_font(lbl_scan_s, FONT_KOR_12, 0);
    lv_obj_set_style_text_color(lbl_scan_s, lv_color_hex(0x82D8E6), 0);
    lv_obj_align(lbl_scan_s, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(54));

    /* Clear Button (x:12, y:120, w:177, h:92) */
    lv_obj_t *btn_clear = lv_button_create(act_panel);
    lv_obj_set_pos(btn_clear, UI_SCALE_X(12), UI_SCALE_Y(120));
    lv_obj_set_size(btn_clear, UI_SCALE_X(177), UI_SCALE_Y(92));
    lv_obj_set_style_bg_color(btn_clear, lv_color_hex(0x26080F), 0);
    lv_obj_set_style_bg_color(btn_clear, lv_color_hex(0x400E19), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn_clear, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_clear, COLOR_WARN_DANGER, 0);
    lv_obj_set_style_border_width(btn_clear, 1, 0);
    lv_obj_set_style_radius(btn_clear, 6, 0);
    lv_obj_set_style_shadow_width(btn_clear, 0, 0);
    lv_obj_set_style_pad_all(btn_clear, 0, 0);
    lv_obj_add_event_cb(btn_clear, dtc_clear_open_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_clr_t = lv_label_create(btn_clear);
    lv_label_set_text(lbl_clr_t, "고장코드 소거");
    lv_obj_set_style_text_font(lbl_clr_t, FONT_KOR_18, 0);
    lv_obj_set_style_text_color(lbl_clr_t, COLOR_WARN_DANGER, 0);
    lv_obj_align(lbl_clr_t, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(22));

    lv_obj_t *lbl_clr_s = lv_label_create(btn_clear);
    lv_label_set_text(lbl_clr_s, "경고등 초기화");
    lv_obj_set_style_text_font(lbl_clr_s, FONT_KOR_12, 0);
    lv_obj_set_style_text_color(lbl_clr_s, lv_color_hex(0xD67A8A), 0);
    lv_obj_align(lbl_clr_s, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(54));

    /* Notice Box (x:12, y:280, w:177, h:134) */
    lv_obj_t *notice = lv_obj_create(act_panel);
    lv_obj_set_pos(notice, UI_SCALE_X(12), UI_SCALE_Y(280));
    lv_obj_set_size(notice, UI_SCALE_X(177), UI_SCALE_Y(134));
    lv_obj_set_style_bg_color(notice, lv_color_hex(0x0A0E16), 0);
    lv_obj_set_style_bg_opa(notice, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(notice, lv_color_hex(0x232D40), 0);
    lv_obj_set_style_border_width(notice, 1, 0);
    lv_obj_set_style_radius(notice, 6, 0);
    lv_obj_set_style_pad_all(notice, 10, 0);
    lv_obj_set_scrollable(notice, false);

    lv_obj_t *lbl_notice = lv_label_create(notice);
    lv_label_set_text(lbl_notice,
                      "키 ON 정차 시 권장\n"
                      "우측 화살표로 4개씩\n"
                      "페이지를 이동합니다.\n"
                      "항목 터치: 상세 확인");
    lv_obj_set_width(lbl_notice, UI_SCALE_X(155));
    lv_label_set_long_mode(lbl_notice, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(lbl_notice, FONT_KOR_12, 0);
    lv_obj_set_style_text_color(lbl_notice, lv_color_hex(0x8B949E), 0);
    lv_obj_set_style_text_line_space(lbl_notice, 8, 0);

    /* 4. Clear Confirmation Modal (centered 460x220 inside dimmed backdrop) */
    s_dtc_clear_modal = lv_obj_create(s_dtc_overlay);
    lv_obj_set_pos(s_dtc_clear_modal, 0, 0);
    lv_obj_set_size(s_dtc_clear_modal, GT86_DISP_43_WIDTH, GT86_DISP_43_HEIGHT);
    lv_obj_set_style_bg_color(s_dtc_clear_modal, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_dtc_clear_modal, 180, 0);
    lv_obj_set_style_border_width(s_dtc_clear_modal, 0, 0);
    lv_obj_set_style_radius(s_dtc_clear_modal, 0, 0);
    lv_obj_set_style_pad_all(s_dtc_clear_modal, 0, 0);
    lv_obj_set_scrollable(s_dtc_clear_modal, false);
    lv_obj_set_clickable(s_dtc_clear_modal, true);
    lv_obj_set_hidden(s_dtc_clear_modal, true);

    lv_obj_t *clr_card = lv_obj_create(s_dtc_clear_modal);
    lv_obj_set_size(clr_card, UI_SCALE_X(460), UI_SCALE_Y(220));
    lv_obj_center(clr_card);
    lv_obj_set_style_bg_color(clr_card, lv_color_hex(0x0D121C), 0);
    lv_obj_set_style_bg_opa(clr_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(clr_card, COLOR_WARN_DANGER, 0);
    lv_obj_set_style_border_width(clr_card, 2, 0);
    lv_obj_set_style_radius(clr_card, 8, 0);
    lv_obj_set_style_pad_all(clr_card, 0, 0);
    lv_obj_set_scrollable(clr_card, false);

    lv_obj_t *lbl_cm_title = lv_label_create(clr_card);
    lv_label_set_text(lbl_cm_title, "고장코드 소거 확인 (Mode 04)");
    lv_obj_set_pos(lbl_cm_title, UI_SCALE_X(20), UI_SCALE_Y(20));
    lv_obj_set_style_text_font(lbl_cm_title, FONT_KOR_18, 0);
    lv_obj_set_style_text_color(lbl_cm_title, COLOR_WARN_DANGER, 0);

    lv_obj_t *lbl_cm_body = lv_label_create(clr_card);
    lv_label_set_text(lbl_cm_body,
                      "ECU에 저장된 모든 고장코드와\n"
                      "체크엔진 경고등을 초기화합니다.");
    lv_obj_set_pos(lbl_cm_body, UI_SCALE_X(20), UI_SCALE_Y(64));
    lv_obj_set_width(lbl_cm_body, UI_SCALE_X(420));
    lv_obj_set_style_text_font(lbl_cm_body, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(lbl_cm_body, COLOR_BTN_TEXT, 0);
    lv_obj_set_style_text_line_space(lbl_cm_body, 6, 0);

    lv_obj_t *btn_cm_cancel = lv_button_create(clr_card);
    lv_obj_set_pos(btn_cm_cancel, UI_SCALE_X(20), UI_SCALE_Y(148));
    lv_obj_set_size(btn_cm_cancel, UI_SCALE_X(200), UI_SCALE_Y(52));
    lv_obj_set_style_bg_color(btn_cm_cancel, COLOR_BTN_BG, 0);
    lv_obj_set_style_bg_opa(btn_cm_cancel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_cm_cancel, COLOR_BTN_BORDER, 0);
    lv_obj_set_style_border_width(btn_cm_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cm_cancel, 6, 0);
    lv_obj_set_style_shadow_width(btn_cm_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cm_cancel, dtc_clear_cancel_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_cm_cancel = lv_label_create(btn_cm_cancel);
    lv_label_set_text(lbl_cm_cancel, "취소");
    lv_obj_set_style_text_font(lbl_cm_cancel, FONT_KOR_18, 0);
    lv_obj_set_style_text_color(lbl_cm_cancel, COLOR_WARN_NORMAL, 0);
    lv_obj_center(lbl_cm_cancel);

    lv_obj_t *btn_cm_ok = lv_button_create(clr_card);
    lv_obj_set_pos(btn_cm_ok, UI_SCALE_X(240), UI_SCALE_Y(148));
    lv_obj_set_size(btn_cm_ok, UI_SCALE_X(200), UI_SCALE_Y(52));
    lv_obj_set_style_bg_color(btn_cm_ok, lv_color_hex(0x3A0B14), 0);
    lv_obj_set_style_bg_opa(btn_cm_ok, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_cm_ok, COLOR_WARN_DANGER, 0);
    lv_obj_set_style_border_width(btn_cm_ok, 1, 0);
    lv_obj_set_style_radius(btn_cm_ok, 6, 0);
    lv_obj_set_style_shadow_width(btn_cm_ok, 0, 0);
    lv_obj_add_event_cb(btn_cm_ok, dtc_clear_confirm_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_cm_ok = lv_label_create(btn_cm_ok);
    lv_label_set_text(lbl_cm_ok, "소거 실행");
    lv_obj_set_style_text_font(lbl_cm_ok, FONT_KOR_18, 0);
    lv_obj_set_style_text_color(lbl_cm_ok, COLOR_WARN_DANGER, 0);
    lv_obj_center(lbl_cm_ok);

    /* 5. DTC Detail + Freeze Frame Modal (centered 540x290 inside dimmed backdrop) */
    s_dtc_detail_modal = lv_obj_create(s_dtc_overlay);
    lv_obj_set_pos(s_dtc_detail_modal, 0, 0);
    lv_obj_set_size(s_dtc_detail_modal, GT86_DISP_43_WIDTH, GT86_DISP_43_HEIGHT);
    lv_obj_set_style_bg_color(s_dtc_detail_modal, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_dtc_detail_modal, 180, 0);
    lv_obj_set_style_border_width(s_dtc_detail_modal, 0, 0);
    lv_obj_set_style_radius(s_dtc_detail_modal, 0, 0);
    lv_obj_set_style_pad_all(s_dtc_detail_modal, 0, 0);
    lv_obj_set_scrollable(s_dtc_detail_modal, false);
    lv_obj_set_clickable(s_dtc_detail_modal, true);
    lv_obj_set_hidden(s_dtc_detail_modal, true);

    lv_obj_t *det_card = lv_obj_create(s_dtc_detail_modal);
    lv_obj_set_size(det_card, UI_SCALE_X(540), UI_SCALE_Y(290));
    lv_obj_center(det_card);
    lv_obj_set_style_bg_color(det_card, lv_color_hex(0x0D121C), 0);
    lv_obj_set_style_bg_opa(det_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(det_card, COLOR_BTN_BORDER, 0);
    lv_obj_set_style_border_width(det_card, 2, 0);
    lv_obj_set_style_radius(det_card, 8, 0);
    lv_obj_set_style_pad_all(det_card, 0, 0);
    lv_obj_set_scrollable(det_card, false);

    s_dtc_det_code = lv_label_create(det_card);
    lv_label_set_text(s_dtc_det_code, "P0000");
    lv_obj_set_pos(s_dtc_det_code, UI_SCALE_X(22), UI_SCALE_Y(18));
    lv_obj_set_style_text_font(s_dtc_det_code, FONT_VAL_28, 0);
    lv_obj_set_style_text_color(s_dtc_det_code, COLOR_WARN_NORMAL, 0);

    s_dtc_det_src_badge = lv_obj_create(det_card);
    lv_obj_set_pos(s_dtc_det_src_badge, UI_SCALE_X(150), UI_SCALE_Y(20));
    lv_obj_set_size(s_dtc_det_src_badge, UI_SCALE_X(136), UI_SCALE_Y(30));
    lv_obj_set_style_bg_color(s_dtc_det_src_badge, lv_color_hex(0x26080F), 0);
    lv_obj_set_style_bg_opa(s_dtc_det_src_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_dtc_det_src_badge, COLOR_WARN_DANGER, 0);
    lv_obj_set_style_border_width(s_dtc_det_src_badge, 1, 0);
    lv_obj_set_style_radius(s_dtc_det_src_badge, 15, 0);
    lv_obj_set_style_pad_all(s_dtc_det_src_badge, 0, 0);
    lv_obj_set_scrollable(s_dtc_det_src_badge, false);

    s_dtc_det_src_lbl = lv_label_create(s_dtc_det_src_badge);
    lv_label_set_text(s_dtc_det_src_lbl, "ECU 확정");
    lv_obj_set_style_text_font(s_dtc_det_src_lbl, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(s_dtc_det_src_lbl, COLOR_WARN_DANGER, 0);
    lv_obj_center(s_dtc_det_src_lbl);

    s_dtc_det_ko = lv_label_create(det_card);
    lv_label_set_text(s_dtc_det_ko, "");
    lv_obj_set_pos(s_dtc_det_ko, UI_SCALE_X(22), UI_SCALE_Y(64));
    lv_obj_set_width(s_dtc_det_ko, UI_SCALE_X(496));
    lv_label_set_long_mode(s_dtc_det_ko, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_dtc_det_ko, FONT_KOR_18, 0);
    lv_obj_set_style_text_color(s_dtc_det_ko, lv_color_hex(0xF0F4F8), 0);

    s_dtc_det_en = lv_label_create(det_card);
    lv_label_set_text(s_dtc_det_en, "");
    lv_obj_set_pos(s_dtc_det_en, UI_SCALE_X(22), UI_SCALE_Y(122));
    lv_obj_set_width(s_dtc_det_en, UI_SCALE_X(496));
    lv_label_set_long_mode(s_dtc_det_en, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_dtc_det_en, FONT_MINI_14, 0);
    lv_obj_set_style_text_color(s_dtc_det_en, lv_color_hex(0x828E9E), 0);

    lv_obj_t *ff_box = lv_obj_create(det_card);
    lv_obj_set_pos(ff_box, UI_SCALE_X(22), UI_SCALE_Y(172));
    lv_obj_set_size(ff_box, UI_SCALE_X(496), UI_SCALE_Y(46));
    lv_obj_set_style_bg_color(ff_box, lv_color_hex(0x05070B), 0);
    lv_obj_set_style_bg_opa(ff_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ff_box, lv_color_hex(0x232D40), 0);
    lv_obj_set_style_border_width(ff_box, 1, 0);
    lv_obj_set_style_radius(ff_box, 6, 0);
    lv_obj_set_style_pad_all(ff_box, 0, 0);
    lv_obj_set_scrollable(ff_box, false);

    s_dtc_det_freeze = lv_label_create(ff_box);
    lv_label_set_text(s_dtc_det_freeze, "프리즈 프레임 데이터 없음");
    lv_obj_set_pos(s_dtc_det_freeze, UI_SCALE_X(12), UI_SCALE_Y(12));
    lv_obj_set_width(s_dtc_det_freeze, UI_SCALE_X(472));
    lv_label_set_long_mode(s_dtc_det_freeze, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_dtc_det_freeze, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(s_dtc_det_freeze, COLOR_TEXT_MUTED, 0);

    lv_obj_t *btn_det_close = lv_button_create(det_card);
    lv_obj_set_pos(btn_det_close, UI_SCALE_X(378), UI_SCALE_Y(230));
    lv_obj_set_size(btn_det_close, UI_SCALE_X(140), UI_SCALE_Y(44));
    lv_obj_set_style_bg_color(btn_det_close, COLOR_BTN_BG, 0);
    lv_obj_set_style_bg_opa(btn_det_close, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_det_close, COLOR_BTN_BORDER, 0);
    lv_obj_set_style_border_width(btn_det_close, 1, 0);
    lv_obj_set_style_radius(btn_det_close, 6, 0);
    lv_obj_set_style_shadow_width(btn_det_close, 0, 0);
    lv_obj_add_event_cb(btn_det_close, dtc_detail_close_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_det_close = lv_label_create(btn_det_close);
    lv_label_set_text(lbl_det_close, "닫기");
    lv_obj_set_style_text_font(lbl_det_close, FONT_KOR_14, 0);
    lv_obj_set_style_text_color(lbl_det_close, COLOR_WARN_NORMAL, 0);
    lv_obj_center(lbl_det_close);

    dtc_ui_refresh();
}

void gt86_ui_43_set_dtc_list(const gt86_ui_dtc_list_t *list)
{
    if (!list) return;
    s_dtc_list = *list;
    if (s_dtc_list.count > GT86_UI_DTC_MAX_ITEMS) {
        s_dtc_list.count = GT86_UI_DTC_MAX_ITEMS;
    }
    if (!s_dtc_list.scan_in_progress && s_dtc_list.valid) {
        s_dtc_clear_pending = false;
    }
    if (s_dtc_list.count == 0) {
        s_dtc_page = 0;
    } else if ((uint32_t)s_dtc_page * 4U >= (uint32_t)s_dtc_list.count) {
        s_dtc_page = (uint8_t)((s_dtc_list.count - 1U) / 4U);
    }
    dtc_ui_refresh();
}

void gt86_ui_43_set_dtc_status(const char *text, uint8_t count, bool is_error)
{
    (void)text;
    (void)count;
    (void)is_error;
}

static void track_peak_reset_btn_cb(lv_event_t *e)
{
    (void)e;
    s_track_peak_g = 0.0f;
    s_track_top_spd = 0.0f;
    if (s_lbl_track_pk_g) {
        lv_label_set_text(s_lbl_track_pk_g, "PK 0.0");
    }
    if (s_lbl_track_top) {
        lv_label_set_text(s_lbl_track_top, "0 km/h");
    }
    s_track_has_prev_rendered = false;
    gt86_ui_43_reset_peaks();
}

static lv_obj_t *create_track_hline(lv_obj_t *parent, int32_t x, int32_t y, int32_t w)
{
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_set_pos(line, x, y);
    lv_obj_set_size(line, w, 1);
    lv_obj_set_style_bg_color(line, COLOR_DIVIDER, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_pad_all(line, 0, 0);
    lv_obj_set_scrollable(line, false);
    lv_obj_set_clickable(line, false);
    return line;
}

static lv_obj_t *create_track_vline(lv_obj_t *parent, int32_t x, int32_t y, int32_t h)
{
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_set_pos(line, x, y);
    lv_obj_set_size(line, 1, h);
    lv_obj_set_style_bg_color(line, COLOR_DIVIDER, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_pad_all(line, 0, 0);
    lv_obj_set_scrollable(line, false);
    lv_obj_set_clickable(line, false);
    return line;
}

static void create_track_tile_43(void)
{
    if (!s_tile_track) return;

    /* ========================================================================
     * 1. LEFT COLUMN (x=0, w=328, h=480)
     * ======================================================================== */
    lv_obj_t *col_left = lv_obj_create(s_tile_track);
    lv_obj_set_pos(col_left, 0, 0);
    lv_obj_set_size(col_left, UI_SCALE_X(328), UI_SCALE_Y(480));
    lv_obj_add_style(col_left, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(col_left, false);

    /* Far-left thin RPM stripe (x=5, y=8, w=10, h=464) */
    {
        int32_t rpm_max = (int32_t)s_thresholds.rpm_max_x100 * 100;
        int32_t rpm_t1  = (int32_t)s_thresholds.rpm_warn_x100 * 100;
        int32_t rpm_t2  = rpm_max - 200;
        create_diff_rect_bar(col_left,
                             UI_SCALE_X(5), UI_SCALE_Y(8),
                             UI_SCALE_X(10), UI_SCALE_Y(464),
                             &s_track_rpm_vbar, 0, rpm_max, true, false, false);
        vbar_set_state(&s_track_rpm_vbar, 0, false, rpm_t1, rpm_t2, COLOR_WARN_NORMAL, true);
    }
    create_track_vline(col_left, UI_SCALE_X(21), 0, UI_SCALE_Y(480));

    /* Top cell (x=22..328, y=0, h=148): GEAR (left) + SPEED km/h (right) */
    {
        lv_obj_t *cell_top = lv_obj_create(col_left);
        lv_obj_set_pos(cell_top, UI_SCALE_X(22), 0);
        lv_obj_set_size(cell_top, UI_SCALE_X(306), UI_SCALE_Y(148));
        lv_obj_add_style(cell_top, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_top, false);

        lv_obj_t *lbl_g_t = lv_label_create(cell_top);
        lv_label_set_text(lbl_g_t, "GEAR");
        lv_obj_set_pos(lbl_g_t, 0, UI_SCALE_Y(14));
        lv_obj_set_width(lbl_g_t, UI_SCALE_X(108));
        lv_obj_set_style_text_align(lbl_g_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_g_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_g_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_gear = lv_label_create(cell_top);
        lv_label_set_text(s_lbl_track_gear, "N");
        lv_obj_set_pos(s_lbl_track_gear, 0, UI_SCALE_Y(52));
        lv_obj_set_width(s_lbl_track_gear, UI_SCALE_X(108));
        lv_obj_set_style_text_align(s_lbl_track_gear, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_gear, FONT_VAL_48, 0);
        lv_obj_set_style_text_color(s_lbl_track_gear, COLOR_ACCENT_CYAN, 0);

        create_track_vline(cell_top, UI_SCALE_X(108), 0, UI_SCALE_Y(148));

        lv_obj_t *lbl_s_t = lv_label_create(cell_top);
        lv_label_set_text(lbl_s_t, "SPEED (km/h)");
        lv_obj_set_pos(lbl_s_t, UI_SCALE_X(110), UI_SCALE_Y(14));
        lv_obj_set_width(lbl_s_t, UI_SCALE_X(194));
        lv_obj_set_style_text_align(lbl_s_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_s_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_s_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_speed = lv_label_create(cell_top);
        lv_label_set_text(s_lbl_track_speed, "0");
        lv_obj_set_pos(s_lbl_track_speed, UI_SCALE_X(110), UI_SCALE_Y(52));
        lv_obj_set_width(s_lbl_track_speed, UI_SCALE_X(194));
        lv_obj_set_style_text_align(s_lbl_track_speed, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_speed, FONT_VAL_48, 0);
        lv_obj_set_style_text_color(s_lbl_track_speed, COLOR_WARN_NORMAL, 0);
    }

    /* Mid cell (x=22..328, y=148, h=140): Throttle (green) & Brake (red) numeric only */
    {
        lv_obj_t *cell_mid = lv_obj_create(col_left);
        lv_obj_set_pos(cell_mid, UI_SCALE_X(22), UI_SCALE_Y(148));
        lv_obj_set_size(cell_mid, UI_SCALE_X(306), UI_SCALE_Y(140));
        lv_obj_add_style(cell_mid, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_mid, false);

        lv_obj_t *lbl_th_t = lv_label_create(cell_mid);
        lv_label_set_text(lbl_th_t, "THROTTLE");
        lv_obj_set_pos(lbl_th_t, 0, UI_SCALE_Y(14));
        lv_obj_set_width(lbl_th_t, UI_SCALE_X(152));
        lv_obj_set_style_text_align(lbl_th_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_th_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_th_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_throt = lv_label_create(cell_mid);
        lv_label_set_text(s_lbl_track_throt, "0%");
        lv_obj_set_pos(s_lbl_track_throt, 0, UI_SCALE_Y(54));
        lv_obj_set_width(s_lbl_track_throt, UI_SCALE_X(152));
        lv_obj_set_style_text_align(s_lbl_track_throt, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_throt, FONT_VAL_40, 0);
        lv_obj_set_style_text_color(s_lbl_track_throt, COLOR_ACCENT_GREEN, 0);

        create_track_vline(cell_mid, UI_SCALE_X(153), 0, UI_SCALE_Y(140));

        lv_obj_t *lbl_br_t = lv_label_create(cell_mid);
        lv_label_set_text(lbl_br_t, "BRAKE");
        lv_obj_set_pos(lbl_br_t, UI_SCALE_X(154), UI_SCALE_Y(14));
        lv_obj_set_width(lbl_br_t, UI_SCALE_X(152));
        lv_obj_set_style_text_align(lbl_br_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_br_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_br_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_brake = lv_label_create(cell_mid);
        lv_label_set_text(s_lbl_track_brake, "0 bar");
        lv_obj_set_pos(s_lbl_track_brake, UI_SCALE_X(154), UI_SCALE_Y(54));
        lv_obj_set_width(s_lbl_track_brake, UI_SCALE_X(152));
        lv_obj_set_style_text_align(s_lbl_track_brake, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_brake, FONT_VAL_40, 0);
        lv_obj_set_style_text_color(s_lbl_track_brake, COLOR_WARN_DANGER, 0);
    }

    /* Bot cell (x=22..328, y=288, h=192): Water.T, Oil.T, Oil.P (FONT_VAL_32, warning-color synced) */
    {
        lv_obj_t *cell_bot = lv_obj_create(col_left);
        lv_obj_set_pos(cell_bot, UI_SCALE_X(22), UI_SCALE_Y(288));
        lv_obj_set_size(cell_bot, UI_SCALE_X(306), UI_SCALE_Y(192));
        lv_obj_add_style(cell_bot, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_bot, false);

        static const char *row_names[3] = { "Water.T", "Oil.T", "Oil.P" };
        static const char *row_defs[3]  = { "-- " UNIT_DEG_C, "-- " UNIT_DEG_C, "-- bar" };
        lv_obj_t **row_ptrs[3] = { &s_lbl_track_wt, &s_lbl_track_ot, &s_lbl_track_op };

        for (int i = 0; i < 3; i++) {
            int32_t ry = UI_SCALE_Y(i * 64);
            if (i > 0) {
                create_track_hline(cell_bot, 0, ry, UI_SCALE_X(306));
            }
            lv_obj_t *lbl_n = lv_label_create(cell_bot);
            lv_label_set_text(lbl_n, row_names[i]);
            lv_obj_set_pos(lbl_n, UI_SCALE_X(16), ry + UI_SCALE_Y(19));
            lv_obj_set_style_text_font(lbl_n, FONT_TITLE_20, 0);
            lv_obj_set_style_text_color(lbl_n, COLOR_LABEL_BRIGHT, 0);

            lv_obj_t *lbl_v = lv_label_create(cell_bot);
            lv_label_set_text(lbl_v, row_defs[i]);
            lv_obj_set_pos(lbl_v, UI_SCALE_X(120), ry + UI_SCALE_Y(14));
            lv_obj_set_width(lbl_v, UI_SCALE_X(170));
            lv_obj_set_style_text_align(lbl_v, LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_set_style_text_font(lbl_v, FONT_VAL_32, 0);
            lv_obj_set_style_text_color(lbl_v, COLOR_WARN_NORMAL, 0);
            *row_ptrs[i] = lbl_v;
        }
    }

    /* ========================================================================
     * 2. MIDDLE COLUMN (x=327, w=328, h=480)
     * ======================================================================== */
    lv_obj_t *col_mid = lv_obj_create(s_tile_track);
    lv_obj_set_pos(col_mid, UI_SCALE_X(327), 0);
    lv_obj_set_size(col_mid, UI_SCALE_X(328), UI_SCALE_Y(480));
    lv_obj_add_style(col_mid, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(col_mid, false);

    /* Top cell (y=0, h=330): WHEEL SPEEDS (km/h) 2x2 sub-boxes */
    {
        lv_obj_t *cell_wheels = lv_obj_create(col_mid);
        lv_obj_set_pos(cell_wheels, 0, 0);
        lv_obj_set_size(cell_wheels, UI_SCALE_X(328), UI_SCALE_Y(330));
        lv_obj_add_style(cell_wheels, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_wheels, false);

        lv_obj_t *lbl_wh_hdr = lv_label_create(cell_wheels);
        lv_label_set_text(lbl_wh_hdr, "WHEEL SPEEDS (km/h)");
        lv_obj_set_pos(lbl_wh_hdr, 0, UI_SCALE_Y(10));
        lv_obj_set_width(lbl_wh_hdr, UI_SCALE_X(328));
        lv_obj_set_style_text_align(lbl_wh_hdr, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_wh_hdr, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_wh_hdr, COLOR_LABEL_BRIGHT, 0);

        create_track_hline(cell_wheels, 0, UI_SCALE_Y(36), UI_SCALE_X(328));

        static const char *wh_names[4] = { "FL", "FR", "RL", "RR" };
        lv_obj_t **wh_ptrs[4] = { &s_lbl_track_fl, &s_lbl_track_fr, &s_lbl_track_rl, &s_lbl_track_rr };
        for (int i = 0; i < 4; i++) {
            int col = i % 2;
            int row = i / 2;
            int32_t bx = UI_SCALE_X(6 + col * 160);
            int32_t by = UI_SCALE_Y(44 + row * 141);
            lv_obj_t *box = lv_obj_create(cell_wheels);
            lv_obj_set_pos(box, bx, by);
            lv_obj_set_size(box, UI_SCALE_X(156), UI_SCALE_Y(135));
            lv_obj_add_style(box, &s_style_grid_zone, 0);
            lv_obj_set_scrollable(box, false);

            lv_obj_t *lbl_t = lv_label_create(box);
            lv_label_set_text(lbl_t, wh_names[i]);
            lv_obj_set_pos(lbl_t, 0, UI_SCALE_Y(12));
            lv_obj_set_width(lbl_t, UI_SCALE_X(156));
            lv_obj_set_style_text_align(lbl_t, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(lbl_t, FONT_TITLE_20, 0);
            lv_obj_set_style_text_color(lbl_t, (row == 0) ? COLOR_ACCENT_CYAN : COLOR_WARN_CAUTION, 0);

            lv_obj_t *lbl_v = lv_label_create(box);
            lv_label_set_text(lbl_v, "0");
            lv_obj_set_pos(lbl_v, 0, UI_SCALE_Y(52));
            lv_obj_set_width(lbl_v, UI_SCALE_X(156));
            lv_obj_set_style_text_align(lbl_v, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(lbl_v, FONT_VAL_48, 0);
            lv_obj_set_style_text_color(lbl_v, COLOR_WARN_NORMAL, 0);
            *wh_ptrs[i] = lbl_v;
        }
    }

    /* Bot cell (y=329, h=151): REAR SLIP + TOP speed + [ PEAK RESET ] button */
    {
        lv_obj_t *cell_slip = lv_obj_create(col_mid);
        lv_obj_set_pos(cell_slip, 0, UI_SCALE_Y(329));
        lv_obj_set_size(cell_slip, UI_SCALE_X(328), UI_SCALE_Y(151));
        lv_obj_add_style(cell_slip, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_slip, false);

        lv_obj_t *lbl_sl_t = lv_label_create(cell_slip);
        lv_label_set_text(lbl_sl_t, "REAR SLIP");
        lv_obj_set_pos(lbl_sl_t, 0, UI_SCALE_Y(14));
        lv_obj_set_width(lbl_sl_t, UI_SCALE_X(174));
        lv_obj_set_style_text_align(lbl_sl_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_sl_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_sl_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_slip = lv_label_create(cell_slip);
        lv_label_set_text(s_lbl_track_slip, "0.0%");
        lv_obj_set_pos(s_lbl_track_slip, 0, UI_SCALE_Y(56));
        lv_obj_set_width(s_lbl_track_slip, UI_SCALE_X(174));
        lv_obj_set_style_text_align(s_lbl_track_slip, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_slip, FONT_VAL_48, 0);
        lv_obj_set_style_text_color(s_lbl_track_slip, COLOR_WARN_NORMAL, 0);

        create_track_vline(cell_slip, UI_SCALE_X(174), 0, UI_SCALE_Y(151));

        lv_obj_t *lbl_top_t = lv_label_create(cell_slip);
        lv_label_set_text(lbl_top_t, "TOP");
        lv_obj_set_pos(lbl_top_t, UI_SCALE_X(176), UI_SCALE_Y(12));
        lv_obj_set_width(lbl_top_t, UI_SCALE_X(150));
        lv_obj_set_style_text_align(lbl_top_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_top_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_top_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_top = lv_label_create(cell_slip);
        lv_label_set_text(s_lbl_track_top, "0 km/h");
        lv_obj_set_pos(s_lbl_track_top, UI_SCALE_X(176), UI_SCALE_Y(40));
        lv_obj_set_width(s_lbl_track_top, UI_SCALE_X(150));
        lv_obj_set_style_text_align(s_lbl_track_top, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_top, FONT_VAL_28, 0);
        lv_obj_set_style_text_color(s_lbl_track_top, COLOR_ACCENT_CYAN, 0);

        lv_obj_t *btn_rst = lv_button_create(cell_slip);
        lv_obj_set_pos(btn_rst, UI_SCALE_X(186), UI_SCALE_Y(92));
        lv_obj_set_size(btn_rst, UI_SCALE_X(130), UI_SCALE_Y(42));
        lv_obj_add_style(btn_rst, &s_style_action_btn, 0);
        lv_obj_add_event_cb(btn_rst, track_peak_reset_btn_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl_rst = lv_label_create(btn_rst);
        lv_label_set_text(lbl_rst, "PEAK RESET");
        lv_obj_center(lbl_rst);
        lv_obj_set_style_text_font(lbl_rst, FONT_MINI_14, 0);
        lv_obj_set_style_text_color(lbl_rst, COLOR_BTN_TEXT, 0);
    }

    /* ========================================================================
     * 3. RIGHT COLUMN (x=654, w=146, h=480)
     * ======================================================================== */
    lv_obj_t *col_right = lv_obj_create(s_tile_track);
    lv_obj_set_pos(col_right, UI_SCALE_X(654), 0);
    lv_obj_set_size(col_right, UI_SCALE_X(146), UI_SCALE_Y(480));
    lv_obj_add_style(col_right, &s_style_grid_zone, 0);
    lv_obj_set_scrollable(col_right, false);

    /* Top cell (y=0, h=246): G-MTR + PK G + 96x96 Kamm's circle + LAT / LON */
    {
        lv_obj_t *cell_g = lv_obj_create(col_right);
        lv_obj_set_pos(cell_g, 0, 0);
        lv_obj_set_size(cell_g, UI_SCALE_X(146), UI_SCALE_Y(246));
        lv_obj_add_style(cell_g, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_g, false);

        lv_obj_t *lbl_gm = lv_label_create(cell_g);
        lv_label_set_text(lbl_gm, "G-MTR");
        lv_obj_set_pos(lbl_gm, UI_SCALE_X(8), UI_SCALE_Y(8));
        lv_obj_set_style_text_font(lbl_gm, FONT_MINI_14, 0);
        lv_obj_set_style_text_color(lbl_gm, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_pk_g = lv_label_create(cell_g);
        lv_label_set_text(s_lbl_track_pk_g, "PK 0.0");
        lv_obj_set_pos(s_lbl_track_pk_g, UI_SCALE_X(68), UI_SCALE_Y(8));
        lv_obj_set_width(s_lbl_track_pk_g, UI_SCALE_X(70));
        lv_obj_set_style_text_align(s_lbl_track_pk_g, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(s_lbl_track_pk_g, FONT_MINI_14, 0);
        lv_obj_set_style_text_color(s_lbl_track_pk_g, COLOR_WARN_CAUTION, 0);

        /* 96x96 Kamm's circle */
        int32_t kamm_sz = UI_SCALE_X(96);
        lv_obj_t *kamm = lv_obj_create(cell_g);
        lv_obj_set_pos(kamm, UI_SCALE_X(25), UI_SCALE_Y(34));
        lv_obj_set_size(kamm, kamm_sz, kamm_sz);
        lv_obj_set_style_bg_color(kamm, lv_color_hex(0x05070A), 0);
        lv_obj_set_style_bg_opa(kamm, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(kamm, COLOR_BTN_BORDER, 0);
        lv_obj_set_style_border_width(kamm, 1, 0);
        lv_obj_set_style_radius(kamm, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_all(kamm, 0, 0);
        lv_obj_set_scrollable(kamm, false);
        lv_obj_set_clickable(kamm, false);

        /* Inner concentric ring (0.75G) */
        int32_t inner_sz = kamm_sz / 2;
        lv_obj_t *ring_inner = lv_obj_create(kamm);
        lv_obj_set_pos(ring_inner, (kamm_sz - inner_sz) / 2, (kamm_sz - inner_sz) / 2);
        lv_obj_set_size(ring_inner, inner_sz, inner_sz);
        lv_obj_set_style_bg_opa(ring_inner, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(ring_inner, COLOR_ZONE_BORDER, 0);
        lv_obj_set_style_border_width(ring_inner, 1, 0);
        lv_obj_set_style_radius(ring_inner, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_all(ring_inner, 0, 0);
        lv_obj_set_scrollable(ring_inner, false);
        lv_obj_set_clickable(ring_inner, false);

        /* Crosshairs */
        create_track_hline(kamm, 0, kamm_sz / 2, kamm_sz);
        create_track_vline(kamm, kamm_sz / 2, 0, kamm_sz);

        /* Live orange G dot */
        int32_t dot_sz = UI_SCALE_X(10);
        s_obj_track_g_dot = lv_obj_create(kamm);
        lv_obj_set_size(s_obj_track_g_dot, dot_sz, dot_sz);
        lv_obj_set_pos(s_obj_track_g_dot, (kamm_sz - dot_sz) / 2, (kamm_sz - dot_sz) / 2);
        lv_obj_set_style_bg_color(s_obj_track_g_dot, lv_color_hex(0xFF7A00), 0);
        lv_obj_set_style_bg_opa(s_obj_track_g_dot, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(s_obj_track_g_dot, 0, 0);
        lv_obj_set_style_radius(s_obj_track_g_dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_all(s_obj_track_g_dot, 0, 0);
        lv_obj_set_scrollable(s_obj_track_g_dot, false);
        lv_obj_set_clickable(s_obj_track_g_dot, false);

        /* LAT / LON readouts */
        lv_obj_t *lbl_lat_t = lv_label_create(cell_g);
        lv_label_set_text(lbl_lat_t, "LAT");
        lv_obj_set_pos(lbl_lat_t, UI_SCALE_X(8), UI_SCALE_Y(148));
        lv_obj_set_style_text_font(lbl_lat_t, FONT_MINI_14, 0);
        lv_obj_set_style_text_color(lbl_lat_t, COLOR_TEXT_MUTED, 0);

        s_lbl_track_lat_g = lv_label_create(cell_g);
        lv_label_set_text(s_lbl_track_lat_g, "+0.00G");
        lv_obj_set_pos(s_lbl_track_lat_g, UI_SCALE_X(42), UI_SCALE_Y(144));
        lv_obj_set_width(s_lbl_track_lat_g, UI_SCALE_X(96));
        lv_obj_set_style_text_align(s_lbl_track_lat_g, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(s_lbl_track_lat_g, FONT_TITLE_20, 0);
        lv_obj_set_style_text_color(s_lbl_track_lat_g, COLOR_WARN_NORMAL, 0);

        lv_obj_t *lbl_lon_t = lv_label_create(cell_g);
        lv_label_set_text(lbl_lon_t, "LON");
        lv_obj_set_pos(lbl_lon_t, UI_SCALE_X(8), UI_SCALE_Y(194));
        lv_obj_set_style_text_font(lbl_lon_t, FONT_MINI_14, 0);
        lv_obj_set_style_text_color(lbl_lon_t, COLOR_TEXT_MUTED, 0);

        s_lbl_track_lon_g = lv_label_create(cell_g);
        lv_label_set_text(s_lbl_track_lon_g, "+0.00G");
        lv_obj_set_pos(s_lbl_track_lon_g, UI_SCALE_X(42), UI_SCALE_Y(190));
        lv_obj_set_width(s_lbl_track_lon_g, UI_SCALE_X(96));
        lv_obj_set_style_text_align(s_lbl_track_lon_g, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(s_lbl_track_lon_g, FONT_TITLE_20, 0);
        lv_obj_set_style_text_color(s_lbl_track_lon_g, COLOR_WARN_NORMAL, 0);
    }

    /* Mid cell (y=245, h=118): STEER */
    {
        lv_obj_t *cell_st = lv_obj_create(col_right);
        lv_obj_set_pos(cell_st, 0, UI_SCALE_Y(245));
        lv_obj_set_size(cell_st, UI_SCALE_X(146), UI_SCALE_Y(118));
        lv_obj_add_style(cell_st, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_st, false);

        lv_obj_t *lbl_st_t = lv_label_create(cell_st);
        lv_label_set_text(lbl_st_t, "STEER");
        lv_obj_set_pos(lbl_st_t, 0, UI_SCALE_Y(12));
        lv_obj_set_width(lbl_st_t, UI_SCALE_X(146));
        lv_obj_set_style_text_align(lbl_st_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_st_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_st_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_steer = lv_label_create(cell_st);
        lv_label_set_text(s_lbl_track_steer, "0\xC2\xB0");
        lv_obj_set_pos(s_lbl_track_steer, 0, UI_SCALE_Y(52));
        lv_obj_set_width(s_lbl_track_steer, UI_SCALE_X(146));
        lv_obj_set_style_text_align(s_lbl_track_steer, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_steer, FONT_VAL_32, 0);
        lv_obj_set_style_text_color(s_lbl_track_steer, COLOR_WARN_NORMAL, 0);
    }

    /* Bot cell (y=362, h=118): YAW */
    {
        lv_obj_t *cell_yw = lv_obj_create(col_right);
        lv_obj_set_pos(cell_yw, 0, UI_SCALE_Y(362));
        lv_obj_set_size(cell_yw, UI_SCALE_X(146), UI_SCALE_Y(118));
        lv_obj_add_style(cell_yw, &s_style_grid_zone, 0);
        lv_obj_set_scrollable(cell_yw, false);

        lv_obj_t *lbl_yw_t = lv_label_create(cell_yw);
        lv_label_set_text(lbl_yw_t, "YAW");
        lv_obj_set_pos(lbl_yw_t, 0, UI_SCALE_Y(12));
        lv_obj_set_width(lbl_yw_t, UI_SCALE_X(146));
        lv_obj_set_style_text_align(lbl_yw_t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl_yw_t, FONT_MINI_16, 0);
        lv_obj_set_style_text_color(lbl_yw_t, COLOR_LABEL_BRIGHT, 0);

        s_lbl_track_yaw = lv_label_create(cell_yw);
        lv_label_set_text(s_lbl_track_yaw, "+0 \xC2\xB0/s");
        lv_obj_set_pos(s_lbl_track_yaw, 0, UI_SCALE_Y(54));
        lv_obj_set_width(s_lbl_track_yaw, UI_SCALE_X(146));
        lv_obj_set_style_text_align(s_lbl_track_yaw, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(s_lbl_track_yaw, FONT_VAL_28, 0);
        lv_obj_set_style_text_color(s_lbl_track_yaw, COLOR_WARN_NORMAL, 0);
    }
}

/* ============================================================================
 * Public Telemetry Update Function (with Differential Rendering for Thermal Reduction)
 * ============================================================================ */
static gt86_telemetry_43_t s_prev_rendered_data;
static lv_color_t s_prev_col_water;
static lv_color_t s_prev_col_oilt;
static lv_color_t s_prev_col_oilp;
static lv_color_t s_prev_col_fuel;
static lv_color_t s_prev_col_rafr;

static inline bool color_changed(lv_color_t c1, lv_color_t c2) {
    return (c1.red != c2.red) || (c1.green != c2.green) || (c1.blue != c2.blue);
}

static inline int32_t round_tenths(float v)
{
    return (v >= 0.0f) ? (int32_t)(v * 10.0f + 0.5f) : (int32_t)(v * 10.0f - 0.5f);
}

static inline int round_temp_i(float v)
{
    return (v >= 0.0f) ? (int)(v + 0.5f) : (int)(v - 0.5f);
}

static void update_aux_afr_label(lv_obj_t *lbl, bool force, float curr_v, float prev_v,
                                 lv_color_t active_col, lv_color_t prev_col)
{
    int32_t curr = (curr_v > 0.0f) ? (int32_t)(curr_v * 10.0f + 0.5f) : -1;
    int32_t prev = (prev_v > 0.0f) ? (int32_t)(prev_v * 10.0f + 0.5f) : -1;
    bool valid_changed = ((curr >= 0) != (prev >= 0));
    bool col_dirty = (curr >= 0) && color_changed(active_col, prev_col);
    if (!lbl || (!force && curr == prev && !col_dirty)) return;

    if (curr >= 0) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d.%d", (int)(curr / 10), (int)(curr % 10));
        lv_label_set_text(lbl, buf);
        if (force || valid_changed || col_dirty) {
            lv_obj_set_style_text_color(lbl, active_col, 0);
        }
    } else {
        lv_label_set_text(lbl, "--.-");
        if (force || valid_changed) {
            lv_obj_set_style_text_color(lbl, COLOR_TEXT_DIM, 0);
        }
    }
}

static void update_vertical_gauge(gt86_vbar_state_t *vbar, lv_obj_t *lbl_title, lv_obj_t *lbl_val,
                                  int32_t bar_val, bool cold_override, int32_t t1, int32_t t2,
                                  const char *val_text, lv_color_t col, bool col_dirty, bool force)
{
    vbar_set_state(vbar, bar_val, cold_override, t1, t2, col, force);
    if (col_dirty && lbl_title) {
        lv_obj_set_style_text_color(lbl_title, col, 0);
    }
    if (lbl_val) {
        if (col_dirty) {
            lv_obj_set_style_text_color(lbl_val, col, 0);
        }
        lv_label_set_text(lbl_val, val_text);
    }
}

static void render_telemetry_43(const gt86_telemetry_43_t *data)
{
    if (!data || !s_tileview) return;

    char str_buf[32];
    bool force = !s_has_prev_rendered;

    /* 1. RPM Strip Bar at full 30 fps (33 ms, progressive cold-oil amber band from oil_cold_c -> 75C) */
    {
        int32_t rpm_max = (int32_t)s_thresholds.rpm_max_x100 * 100;
        int32_t rpm_t1  = (int32_t)s_thresholds.rpm_warn_x100 * 100;
        int32_t rpm_t2  = rpm_max - 200;
        int32_t cold_lim = rpm_t2;
        bool oil_cold = gt86_calc_cold_rpm_band(data->oil_temp, rpm_t2, &cold_lim);
        if (oil_cold) {
            rpm_t1 = cold_lim;
        }
        bool cold_band_dirty = (s_vbars[4].cold_band_en != oil_cold);
        s_vbars[4].cold_band_en = oil_cold;
        bool rpm_range_dirty = vbar_set_range(&s_vbars[4], 0, rpm_max);
        if (force || rpm_range_dirty || cold_band_dirty || data->rpm != s_main_prev_bar_rpm ||
            s_vbars[4].thresh1_v != rpm_t1 || s_vbars[4].thresh2_v != rpm_t2) {
            vbar_set_state(&s_vbars[4], (int32_t)data->rpm, false,
                           rpm_t1, rpm_t2, COLOR_WARN_NORMAL,
                           force || rpm_range_dirty || cold_band_dirty || (s_vbars[4].thresh1_v != rpm_t1));
            s_main_prev_bar_rpm = data->rpm;
        }
    }

    /* Throttle numeric text labels to 15 Hz (66 ms) while keeping RPM bar & swipe at 30 fps (33 ms) */
    {
        uint32_t now_txt = lv_tick_get();
        if (!force && s_text_tick_valid && ((uint32_t)(now_txt - s_last_text_tick) < 66U)) {
            s_last_render_tick = now_txt;
            s_last_render_tick_valid = true;
            return;
        }
        s_last_text_tick = now_txt;
        s_text_tick_valid = true;
    }

    /* 2. Calculate Warning Colors (Dynamic Cold/Warn/Danger Thresholds, 15 Hz) */
    bool oilp_missing      = (data->oil_press < 0.0f);
    bool prev_oilp_missing = (s_prev_rendered_data.oil_press < 0.0f);
    lv_color_t col_water = get_temp_warn_color(data->water_temp,
                                               s_thresholds.water_cold_c,
                                               s_thresholds.water_warn_c,
                                               s_thresholds.water_danger_c);
    lv_color_t col_oilt  = get_temp_warn_color(data->oil_temp,
                                               s_thresholds.oil_cold_c,
                                               s_thresholds.oil_warn_c,
                                               s_thresholds.oil_danger_c);
    lv_color_t col_oilp;
    if (oilp_missing) {
        col_oilp = COLOR_TEXT_MUTED;
    } else if (data->oil_temp <= (float)s_thresholds.oil_cold_c) {
        col_oilp = COLOR_WARN_COLD;
    } else {
        float low_bar  = (float)s_thresholds.oilp_low_x10 / 10.0f;
        float high_bar = (float)s_thresholds.oilp_high_x10 / 10.0f;
        col_oilp = (data->oil_press <= low_bar || data->oil_press >= high_bar)
                   ? COLOR_WARN_DANGER : COLOR_WARN_NORMAL;
    }
    lv_color_t col_fuel  = get_warn_color((float)data->fuel_level_pct,
                                          (float)s_thresholds.fuel_warn_pct,
                                          (float)s_thresholds.fuel_danger_pct, true);

    /* AUX: GEAR (0=N, 1..6, 7=R) */
    if (force || data->gear != s_prev_rendered_data.gear) {
        if (s_lbl_aux_gear) {
            if (data->gear == 0) {
                lv_label_set_text(s_lbl_aux_gear, "N");
                lv_obj_set_style_text_color(s_lbl_aux_gear, COLOR_ACCENT_CYAN, 0);
            } else if (data->gear >= 1 && data->gear <= 6) {
                snprintf(str_buf, sizeof(str_buf), "%u", (unsigned)data->gear);
                lv_label_set_text(s_lbl_aux_gear, str_buf);
                lv_obj_set_style_text_color(s_lbl_aux_gear, COLOR_WARN_NORMAL, 0);
            } else if (data->gear == 7) {
                lv_label_set_text(s_lbl_aux_gear, "R");
                lv_obj_set_style_text_color(s_lbl_aux_gear, COLOR_WARN_CAUTION, 0);
            } else {
                lv_label_set_text(s_lbl_aux_gear, "-");
                lv_obj_set_style_text_color(s_lbl_aux_gear, COLOR_TEXT_DIM, 0);
            }
        }
    }

    /* Far-Left Cards: SPEED (6 Hz = 167 ms), IAT, RANGE */
    {
        static int32_t s_prev_spd_int = -1;
        uint32_t spd_now = lv_tick_get();
        bool spd_due = force || !s_speed_tick_valid ||
                       ((uint32_t)(spd_now - s_last_speed_tick) >= 167U);
        if (spd_due) {
            s_last_speed_tick = spd_now;
            s_speed_tick_valid = true;
            int32_t spd_curr = (data->speed_kmh > 0.0f) ? (int32_t)(data->speed_kmh + 0.5f) : 0;
            if (spd_curr > 399) spd_curr = 399;
            if ((force || spd_curr != s_prev_spd_int) && s_lbl_speed) {
                s_prev_spd_int = spd_curr;
                snprintf(str_buf, sizeof(str_buf), "%d", (int)spd_curr);
                lv_label_set_text(s_lbl_speed, str_buf);
            }
        }

        /* Engine Load % (OBD-II PID 0x04) */
        {
            int32_t load_curr = data->engine_load_valid
                ? (int32_t)(data->engine_load_pct + 0.5f) : -1;
            if (load_curr > 100) load_curr = 100;
            int32_t load_prev = s_prev_rendered_data.engine_load_valid
                ? (int32_t)(s_prev_rendered_data.engine_load_pct + 0.5f) : -1;
            if (load_prev > 100) load_prev = 100;
            if ((force || load_curr != load_prev) && s_lbl_engine_load) {
                if (load_curr < 0) {
                    lv_label_set_text(s_lbl_engine_load, "--");
                    lv_obj_set_style_text_color(s_lbl_engine_load, COLOR_TEXT_DIM, 0);
                } else {
                    snprintf(str_buf, sizeof(str_buf), "%d", (int)load_curr);
                    lv_label_set_text(s_lbl_engine_load, str_buf);
                    lv_obj_set_style_text_color(s_lbl_engine_load, COLOR_WARN_NORMAL, 0);
                }
            }
        }

        int iat_curr = round_temp_i(data->intake_temp);
        int iat_prev = round_temp_i(s_prev_rendered_data.intake_temp);
        if (force || iat_curr != iat_prev) {
            if (s_lbl_iat) {
                snprintf(str_buf, sizeof(str_buf), "%d", iat_curr);
                lv_label_set_text(s_lbl_iat, str_buf);
            }
        }

        /* Estimated Range (km): integer diff-guarded (60s blend + 1 km deduction handled in gt86_trip_fuel) */
        {
            int32_t range_curr = (data->range_km > 0.0f) ? (int32_t)(data->range_km + 0.5f) : 0;
            if ((force || range_curr != s_prev_range_int) && s_lbl_range) {
                s_prev_range_int = range_curr;
                snprintf(str_buf, sizeof(str_buf), "%d", (int)range_curr);
                lv_label_set_text(s_lbl_range, str_buf);
            }
        }
    }

    /* AUX: C.AFR & R.AFR
     * Warn yellow on R.AFR when RPM >= 4600 and TPS >= 50% and AFR > 12.4 (lean) or < 11.5 (rich) */
    int32_t rafr_x10 = (data->r_afr > 0.0f) ? (int32_t)(data->r_afr * 10.0f + 0.5f) : -1;
    bool rafr_wot_warn = (data->rpm >= 4600U && data->throttle_pct >= 50.0f &&
                          rafr_x10 >= 0 && (rafr_x10 > 124 || rafr_x10 < 115));
    lv_color_t col_rafr = rafr_wot_warn ? COLOR_WARN_CAUTION : COLOR_WARN_NORMAL;

    update_aux_afr_label(s_lbl_aux_cafr, force, data->c_afr, s_prev_rendered_data.c_afr,
                         COLOR_ACCENT_CYAN, COLOR_ACCENT_CYAN);
    update_aux_afr_label(s_lbl_aux_rafr, force, data->r_afr, s_prev_rendered_data.r_afr,
                         col_rafr, s_prev_col_rafr);

    /* AUX Row 0 Col 2: FLKC (Subaru SSM 0xFFF8B048) & Row 1 Col 2: FBKC (0xFFF8AFAC) */
    {
        int32_t flkc_x100 = (int32_t)(data->flkc_deg >= 0.0f ? (data->flkc_deg * 100.0f + 0.5f) : (data->flkc_deg * 100.0f - 0.5f));
        int32_t prev_flkc_x100 = (int32_t)(s_prev_rendered_data.flkc_deg >= 0.0f ? (s_prev_rendered_data.flkc_deg * 100.0f + 0.5f) : (s_prev_rendered_data.flkc_deg * 100.0f - 0.5f));
        if (force || data->flkc_valid != s_prev_rendered_data.flkc_valid || flkc_x100 != prev_flkc_x100) {
            if (s_lbl_aux_flkc) {
                if (!data->flkc_valid) {
                    lv_label_set_text(s_lbl_aux_flkc, "--.-");
                    lv_obj_set_style_text_color(s_lbl_aux_flkc, COLOR_TEXT_DIM, 0);
                } else {
                    float v = (fabsf(data->flkc_deg) < 0.005f) ? 0.0f : data->flkc_deg;
                    snprintf(str_buf, sizeof(str_buf), "%.2f", (double)v);
                    lv_label_set_text(s_lbl_aux_flkc, str_buf);
                    lv_color_t col = (v <= -2.0f) ? COLOR_WARN_DANGER
                                   : (v < -0.05f) ? COLOR_WARN_CAUTION
                                   : COLOR_WARN_NORMAL;
                    lv_obj_set_style_text_color(s_lbl_aux_flkc, col, 0);
                }
            }
        }

        int32_t fbkc_x100 = (int32_t)(data->fbkc_deg >= 0.0f ? (data->fbkc_deg * 100.0f + 0.5f) : (data->fbkc_deg * 100.0f - 0.5f));
        int32_t prev_fbkc_x100 = (int32_t)(s_prev_rendered_data.fbkc_deg >= 0.0f ? (s_prev_rendered_data.fbkc_deg * 100.0f + 0.5f) : (s_prev_rendered_data.fbkc_deg * 100.0f - 0.5f));
        if (force || data->fbkc_valid != s_prev_rendered_data.fbkc_valid || fbkc_x100 != prev_fbkc_x100) {
            if (s_lbl_aux_fbkc) {
                if (!data->fbkc_valid) {
                    lv_label_set_text(s_lbl_aux_fbkc, "--.-");
                    lv_obj_set_style_text_color(s_lbl_aux_fbkc, COLOR_TEXT_DIM, 0);
                } else {
                    float v = (fabsf(data->fbkc_deg) < 0.005f) ? 0.0f : data->fbkc_deg;
                    snprintf(str_buf, sizeof(str_buf), "%.2f", (double)v);
                    lv_label_set_text(s_lbl_aux_fbkc, str_buf);
                    lv_color_t col = (v <= -2.0f) ? COLOR_WARN_DANGER
                                   : (v < -0.05f) ? COLOR_WARN_CAUTION
                                   : COLOR_WARN_NORMAL;
                    lv_obj_set_style_text_color(s_lbl_aux_fbkc, col, 0);
                }
            }
        }
    }

    /* Row 1: VDC / TRC Indicator (NORMAL=hidden, TRC OFF / TRACK / OFF = unified amber) */
    if (force || data->trc_mode != s_prev_rendered_data.trc_mode) {
        if (s_box_vdc_pill && s_lbl_vdc_pill) {
            switch (data->trc_mode) {
                case 1: /* TRC OFF */
                    lv_obj_set_style_bg_color(s_box_vdc_pill, lv_color_hex(0xFF9500), 0);
                    lv_obj_set_style_border_color(s_box_vdc_pill, lv_color_hex(0xFFB74D), 0);
                    lv_label_set_text(s_lbl_vdc_pill, "TRC OFF");
                    lv_obj_set_hidden(s_box_vdc_pill, false);
                    break;
                case 2: /* TRACK / VSC SPORT */
                    lv_obj_set_style_bg_color(s_box_vdc_pill, lv_color_hex(0xFF9500), 0);
                    lv_obj_set_style_border_color(s_box_vdc_pill, lv_color_hex(0xFFB74D), 0);
                    lv_label_set_text(s_lbl_vdc_pill, "TRACK");
                    lv_obj_set_hidden(s_box_vdc_pill, false);
                    break;
                case 3: /* OFF */
                case 4: /* PEDAL DANCE */
                    lv_obj_set_style_bg_color(s_box_vdc_pill, lv_color_hex(0xFF9500), 0);
                    lv_obj_set_style_border_color(s_box_vdc_pill, lv_color_hex(0xFFB74D), 0);
                    lv_label_set_text(s_lbl_vdc_pill, "OFF");
                    lv_obj_set_hidden(s_box_vdc_pill, false);
                    break;
                default: /* 0: NORMAL -> display nothing */
                    lv_obj_set_hidden(s_box_vdc_pill, true);
                    break;
            }
        }
    }

    /* Cruise Control Indicator (0=OFF hidden, 1=READY cyan outline, 2=ON green outline) */
    if (force || data->cruise_state != s_prev_rendered_data.cruise_state) {
        if (s_box_cruise_pill && s_lbl_cruise_pill) {
            switch (data->cruise_state) {
                case 1: /* READY */
                    lv_obj_set_style_bg_color(s_box_cruise_pill, lv_color_hex(0x131C29), 0);
                    lv_obj_set_style_border_color(s_box_cruise_pill, lv_color_hex(0x38BDF8), 0);
                    lv_obj_set_style_text_color(s_lbl_cruise_pill, lv_color_hex(0x38BDF8), 0);
                    lv_label_set_text(s_lbl_cruise_pill, "READY");
                    lv_obj_set_hidden(s_box_cruise_pill, false);
                    break;
                case 2: /* ON (SET) */
                    lv_obj_set_style_bg_color(s_box_cruise_pill, lv_color_hex(0x102418), 0);
                    lv_obj_set_style_border_color(s_box_cruise_pill, lv_color_hex(0x22C55E), 0);
                    lv_obj_set_style_text_color(s_lbl_cruise_pill, lv_color_hex(0x22C55E), 0);
                    lv_label_set_text(s_lbl_cruise_pill, "ON");
                    lv_obj_set_hidden(s_box_cruise_pill, false);
                    break;
                default: /* 0: OFF -> hidden */
                    lv_obj_set_hidden(s_box_cruise_pill, true);
                    break;
            }
        }
    }

    /* Parking Brake ((P)) Vector Icon (0x0D3 B2 & 0x20: ON = Red, OFF = Dim) */
    if (force || data->handbrake_on != s_prev_rendered_data.handbrake_on) {
        s_pkb_icon_on = data->handbrake_on;
        if (s_obj_pkb_icon) {
            lv_obj_invalidate(s_obj_pkb_icon);
        }
        if (s_lbl_pkb_p) {
            lv_obj_set_style_text_color(s_lbl_pkb_p,
                s_pkb_icon_on ? COLOR_WARN_DANGER : lv_color_hex(0x2B2F36), 0);
        }
    }

    /* Door Lock Padlock Vector Icon + Label (0=UNKNOWN/DIM, 1=OPEN amber, 2=LOCK green) */
    if (force || data->door_lock_state != s_prev_rendered_data.door_lock_state) {
        s_door_icon_state = data->door_lock_state;
        if (s_obj_door_icon) {
            lv_obj_invalidate(s_obj_door_icon);
        }
        if (s_lbl_door_txt) {
            if (s_door_icon_state == 2) {
                lv_label_set_text(s_lbl_door_txt, "LOCK");
                lv_obj_set_style_text_color(s_lbl_door_txt, lv_color_hex(0x00E676), 0);
            } else if (s_door_icon_state == 1) {
                lv_label_set_text(s_lbl_door_txt, "OPEN");
                lv_obj_set_style_text_color(s_lbl_door_txt, COLOR_WARN_CAUTION, 0);
            } else {
                lv_label_set_text(s_lbl_door_txt, "--");
                lv_obj_set_style_text_color(s_lbl_door_txt, lv_color_hex(0x2B2F36), 0);
            }
        }
    }

    int32_t cat_curr = (int32_t)(data->cat_temp + 0.5f);
    int32_t cat_prev = (int32_t)(s_prev_rendered_data.cat_temp + 0.5f);
    if (force || cat_curr != cat_prev) {
        if (s_lbl_aux_ot_peak) {
            if (cat_curr > 0) {
                snprintf(str_buf, sizeof(str_buf), "%d", (int)cat_curr);
                lv_label_set_text(s_lbl_aux_ot_peak, str_buf);
                lv_color_t cat_col = COLOR_WARN_NORMAL;
                if (cat_curr >= 900) {
                    cat_col = COLOR_WARN_DANGER;
                } else if (cat_curr >= 800) {
                    cat_col = COLOR_WARN_CAUTION;
                }
                lv_obj_set_style_text_color(s_lbl_aux_ot_peak, cat_col, 0);
            } else {
                lv_label_set_text(s_lbl_aux_ot_peak, "--");
                lv_obj_set_style_text_color(s_lbl_aux_ot_peak, COLOR_WARN_NORMAL, 0);
            }
        }
    }

    {
        int32_t opmin_curr = (data->oil_press_min >= 9.9f || data->oil_press_min < 0.0f)
                             ? -1 : (int32_t)(data->oil_press_min * 100.0f + 0.5f);
        int32_t opmin_prev = (s_prev_rendered_data.oil_press_min >= 9.9f || s_prev_rendered_data.oil_press_min < 0.0f)
                             ? -1 : (int32_t)(s_prev_rendered_data.oil_press_min * 100.0f + 0.5f);
        if (force || opmin_curr != opmin_prev) {
            if (s_lbl_aux_op_min) {
                if (opmin_curr < 0) {
                    lv_label_set_text(s_lbl_aux_op_min, "--.--");
                } else {
                    format_val_2dp(str_buf, sizeof(str_buf), data->oil_press_min, NULL);
                    lv_label_set_text(s_lbl_aux_op_min, str_buf);
                }
            }
        }
    }

    /* Water Temp (Segmented Zone + Cold Override + Differential Strip Redraw) */
    bool water_col_dirty = force || color_changed(col_water, s_prev_col_water);
    int wt_curr = round_temp_i(data->water_temp);
    int wt_prev = round_temp_i(s_prev_rendered_data.water_temp);
    if (water_col_dirty || wt_curr != wt_prev) {
        bool water_cold = (data->water_temp <= (float)s_thresholds.water_cold_c);
        snprintf(str_buf, sizeof(str_buf), "%d " UNIT_DEG_C, wt_curr);
        update_vertical_gauge(&s_vbars[0], s_lbl_water_title, s_lbl_water_val,
                              (int32_t)wt_curr, water_cold,
                              s_thresholds.water_warn_c, s_thresholds.water_danger_c,
                              str_buf, col_water, water_col_dirty, force);
    }

    /* Oil Temp (Segmented Zone + Cold Override + Differential Strip Redraw) */
    bool oilt_col_dirty = force || color_changed(col_oilt, s_prev_col_oilt);
    int ot_curr = round_temp_i(data->oil_temp);
    int ot_prev = round_temp_i(s_prev_rendered_data.oil_temp);
    if (oilt_col_dirty || ot_curr != ot_prev) {
        bool oilt_cold = (data->oil_temp <= (float)s_thresholds.oil_cold_c);
        snprintf(str_buf, sizeof(str_buf), "%d " UNIT_DEG_C, ot_curr);
        update_vertical_gauge(&s_vbars[1], s_lbl_oilt_title, s_lbl_oilt_val,
                              (int32_t)ot_curr, oilt_cold,
                              s_thresholds.oil_warn_c, s_thresholds.oil_danger_c,
                              str_buf, col_oilt, oilt_col_dirty, force);
    }

    /* Oil Press (Solid Warning Color + 0.01 bar / 1px Differential Strip Redraw) */
    int32_t oilp_val_curr = oilp_missing ? -1 : (int32_t)(data->oil_press * 100.0f + 0.5f);
    int32_t oilp_val_prev = prev_oilp_missing ? -1 : (int32_t)(s_prev_rendered_data.oil_press * 100.0f + 0.5f);
    int32_t oilp_bar_curr = oilp_missing ? 0 : oilp_val_curr;
    int32_t oilp_bar_prev = prev_oilp_missing ? 0 : oilp_val_prev;
    bool oilp_state_dirty = force || (oilp_missing != prev_oilp_missing);
    bool oilp_col_dirty   = oilp_state_dirty || (!oilp_missing && color_changed(col_oilp, s_prev_col_oilp));
    if (oilp_col_dirty || (!oilp_missing && oilp_val_curr != oilp_val_prev)) {
        if (oilp_col_dirty || oilp_bar_curr != oilp_bar_prev) {
            vbar_set_state(&s_vbars[2], oilp_bar_curr, false, 0, 0, col_oilp, force);
        }
        if (oilp_col_dirty && s_lbl_oilp_title) {
            lv_obj_set_style_text_color(s_lbl_oilp_title,
                oilp_missing ? COLOR_WARN_NORMAL : col_oilp, 0);
        }
        if (s_lbl_oilp_val) {
            if (oilp_col_dirty) {
                lv_obj_set_style_text_color(s_lbl_oilp_val, col_oilp, 0);
            }
            if (oilp_state_dirty) {
                lv_obj_set_style_text_font(s_lbl_oilp_val,
                    oilp_missing ? FONT_MINI_14 : FONT_TITLE_20, 0);
            }
            if (oilp_missing) {
                lv_label_set_text(s_lbl_oilp_val, "NO SENSOR");
            } else {
                format_val_2dp(str_buf, sizeof(str_buf), data->oil_press, "bar");
                lv_label_set_text(s_lbl_oilp_val, str_buf);
            }
        }
    }

    /* Fuel Level (Segmented Red/Amber/White Zone Stack + Differential Strip Redraw) */
    bool fuel_col_dirty = force || color_changed(col_fuel, s_prev_col_fuel);
    if (fuel_col_dirty || data->fuel_level_pct != s_prev_rendered_data.fuel_level_pct) {
        snprintf(str_buf, sizeof(str_buf), "%d %%", data->fuel_level_pct);
        update_vertical_gauge(&s_vbars[3], s_lbl_fuel_title, s_lbl_fuel_val,
                              (int32_t)data->fuel_level_pct, false,
                              s_thresholds.fuel_danger_pct, s_thresholds.fuel_warn_pct,
                              str_buf, col_fuel, fuel_col_dirty, force);
    }

    /* 3. Update Right Zone (Trip & Fuel) */
    bool active_trip_changed = (!s_has_prev_rendered || data->active_trip != s_prev_rendered_data.active_trip);
    if (active_trip_changed && data->active_trip != s_active_trip_idx) {
        gt86_ui_43_switch_trip(data->active_trip);
    }
    int32_t trip_curr = (int32_t)(data->trip_dist * 10.0f);
    int32_t trip_prev = (int32_t)(s_prev_rendered_data.trip_dist * 10.0f);
    if (force || active_trip_changed || trip_curr != trip_prev) {
        s_trip_dist[s_active_trip_idx] = data->trip_dist;
        if (s_lbl_trip_val) {
            format_val_1dp(str_buf, sizeof(str_buf), data->trip_dist, NULL);
            lv_label_set_text(s_lbl_trip_val, str_buf);
        }
    }

    /* Average Fuel Economy UI display throttled to 0.1 Hz (every 10 seconds; immediate on trip switch/reset) */
    {
        uint32_t avg_now = lv_tick_get();
        bool avg_due = force || active_trip_changed || !s_avg_fuel_tick_valid ||
                       ((uint32_t)(avg_now - s_last_avg_fuel_tick) >= 10000U);
        if (avg_due) {
            s_last_avg_fuel_tick = avg_now;
            s_avg_fuel_tick_valid = true;
            s_avg_fuel_val = data->avg_fuel;
            if (s_lbl_avg_val) {
                format_val_1dp(str_buf, sizeof(str_buf), data->avg_fuel, NULL);
                lv_label_set_text(s_lbl_avg_val, str_buf);
            }
        }
    }

    /* Instant Fuel Economy UI display throttled to 2 Hz (500 ms, 2 times per second) */
    {
        uint32_t now_tick = lv_tick_get();
        bool inst_2hz_due = force || !s_inst_fuel_tick_valid ||
                            ((uint32_t)(now_tick - s_last_inst_fuel_tick) >= 500U);
        if (inst_2hz_due) {
            s_last_inst_fuel_tick = now_tick;
            s_inst_fuel_tick_valid = true;
            if (s_lbl_inst_val) {
                format_val_1dp(str_buf, sizeof(str_buf), data->inst_fuel, NULL);
                lv_label_set_text(s_lbl_inst_val, str_buf);
            }
        }
    }

    /* Save rendered states for next cycle */
    s_prev_rendered_data = *data;
    s_prev_col_water = col_water;
    s_prev_col_oilt = col_oilt;
    s_prev_col_oilp = col_oilp;
    s_prev_col_fuel = col_fuel;
    s_prev_col_rafr = col_rafr;
    s_has_prev_rendered = true;
    s_last_render_tick = lv_tick_get();
    s_last_render_tick_valid = true;
}

static void format_signed_2dp(char *buf, size_t buf_len, float val, const char *unit)
{
    int32_t v100 = (val >= 0.0f) ? (int32_t)(val * 100.0f + 0.5f) : (int32_t)(val * 100.0f - 0.5f);
    char sign = (v100 < 0) ? '-' : '+';
    int32_t abs_v = (v100 < 0) ? -v100 : v100;
    snprintf(buf, buf_len, "%c%d.%02d%s", sign, (int)(abs_v / 100), (int)(abs_v % 100), unit ? unit : "");
}

static void render_track_tile_43(const gt86_telemetry_43_t *data)
{
    if (!data || !s_tile_track) return;

    char str_buf[32];
    bool force = !s_track_has_prev_rendered;

    /* 1. RPM Vertical Stripe (progressive cold-oil amber band from oil_cold_c -> 75C) */
    {
        int32_t rpm_max = (int32_t)s_thresholds.rpm_max_x100 * 100;
        int32_t rpm_t1  = (int32_t)s_thresholds.rpm_warn_x100 * 100;
        int32_t rpm_t2  = rpm_max - 200;
        int32_t cold_lim = rpm_t2;
        bool oil_cold = gt86_calc_cold_rpm_band(data->oil_temp, rpm_t2, &cold_lim);
        if (oil_cold) {
            rpm_t1 = cold_lim;
        }
        bool cold_band_dirty = (s_track_rpm_vbar.cold_band_en != oil_cold);
        s_track_rpm_vbar.cold_band_en = oil_cold;
        bool rpm_range_dirty = vbar_set_range(&s_track_rpm_vbar, 0, rpm_max);
        if (force || rpm_range_dirty || cold_band_dirty || data->rpm != s_track_prev_bar_rpm ||
            s_track_rpm_vbar.thresh1_v != rpm_t1 || s_track_rpm_vbar.thresh2_v != rpm_t2) {
            vbar_set_state(&s_track_rpm_vbar, (int32_t)data->rpm, false,
                           rpm_t1, rpm_t2, COLOR_WARN_NORMAL,
                           force || rpm_range_dirty || cold_band_dirty || (s_track_rpm_vbar.thresh1_v != rpm_t1));
            s_track_prev_bar_rpm = data->rpm;
        }
    }

    /* Throttle track numeric text labels to 15 Hz (66 ms) while keeping RPM bar at 30 fps (33 ms) */
    {
        uint32_t now_txt = lv_tick_get();
        if (!force && s_text_tick_valid && ((uint32_t)(now_txt - s_last_text_tick) < 66U)) {
            s_last_render_tick = now_txt;
            s_last_render_tick_valid = true;
            return;
        }
        s_last_text_tick = now_txt;
        s_text_tick_valid = true;
    }

    /* 2. Gear & Speed */
    if (force || data->gear != s_track_prev_data.gear) {
        if (s_lbl_track_gear) {
            static const char *const gear_str[8] = { "N", "1", "2", "3", "4", "5", "6", "R" };
            uint8_t g = (data->gear <= 7U) ? data->gear : 0U;
            lv_label_set_text(s_lbl_track_gear, gear_str[g]);
        }
    }
    {
        static int32_t s_prev_track_spd_int = -1;
        uint32_t tspd_now = lv_tick_get();
        bool tspd_due = force || !s_track_spd_tick_valid ||
                        ((uint32_t)(tspd_now - s_last_track_spd_tick) >= 167U);
        if (tspd_due) {
            s_last_track_spd_tick = tspd_now;
            s_track_spd_tick_valid = true;
            int32_t spd_curr = (int32_t)(data->speed_kmh + 0.5f);
            if (spd_curr < 0) spd_curr = 0;
            if ((force || spd_curr != s_prev_track_spd_int) && s_lbl_track_speed) {
                s_prev_track_spd_int = spd_curr;
                snprintf(str_buf, sizeof(str_buf), "%d", (int)spd_curr);
                lv_label_set_text(s_lbl_track_speed, str_buf);
            }
        }
        if (data->speed_kmh > s_track_top_spd) {
            s_track_top_spd = data->speed_kmh;
            if (s_lbl_track_top) {
                snprintf(str_buf, sizeof(str_buf), "%d km/h", (int)(s_track_top_spd + 0.5f));
                lv_label_set_text(s_lbl_track_top, str_buf);
            }
        } else if (force && s_lbl_track_top) {
            snprintf(str_buf, sizeof(str_buf), "%d km/h", (int)(s_track_top_spd + 0.5f));
            lv_label_set_text(s_lbl_track_top, str_buf);
        }
    }

    /* 3. Throttle & Brake (numeric only) */
    {
        int32_t th_curr = (int32_t)(data->throttle_pct + 0.5f);
        int32_t th_prev = (int32_t)(s_track_prev_data.throttle_pct + 0.5f);
        if (th_curr < 0) th_curr = 0;
        if (th_curr > 100) th_curr = 100;
        if ((force || th_curr != th_prev) && s_lbl_track_throt) {
            snprintf(str_buf, sizeof(str_buf), "%d%%", (int)th_curr);
            lv_label_set_text(s_lbl_track_throt, str_buf);
        }
    }
    {
        int32_t br_curr = (int32_t)(data->brake_bar + 0.5f);
        int32_t br_prev = (int32_t)(s_track_prev_data.brake_bar + 0.5f);
        if (br_curr < 0) br_curr = 0;
        if ((force || br_curr != br_prev) && s_lbl_track_brake) {
            snprintf(str_buf, sizeof(str_buf), "%d bar", (int)br_curr);
            lv_label_set_text(s_lbl_track_brake, str_buf);
        }
    }

    /* 4. Water.T, Oil.T, Oil.P (warning-color synced) */
    lv_color_t col_wt = get_temp_warn_color(data->water_temp,
                                            s_thresholds.water_cold_c,
                                            s_thresholds.water_warn_c,
                                            s_thresholds.water_danger_c);
    lv_color_t col_ot = get_temp_warn_color(data->oil_temp,
                                            s_thresholds.oil_cold_c,
                                            s_thresholds.oil_warn_c,
                                            s_thresholds.oil_danger_c);
    bool oilp_missing      = (data->oil_press < 0.0f);
    bool prev_oilp_missing = (s_track_prev_data.oil_press < 0.0f);
    lv_color_t col_op;
    if (oilp_missing) {
        col_op = COLOR_TEXT_MUTED;
    } else if (data->oil_temp <= (float)s_thresholds.oil_cold_c) {
        col_op = COLOR_WARN_COLD;
    } else {
        float low_bar  = (float)s_thresholds.oilp_low_x10 / 10.0f;
        float high_bar = (float)s_thresholds.oilp_high_x10 / 10.0f;
        col_op = (data->oil_press <= low_bar || data->oil_press >= high_bar)
                 ? COLOR_WARN_DANGER : COLOR_WARN_NORMAL;
    }

    if (s_lbl_track_wt) {
        bool col_dirty = force || color_changed(col_wt, s_track_prev_col_wt);
        if (col_dirty) lv_obj_set_style_text_color(s_lbl_track_wt, col_wt, 0);
        int wt_curr = round_temp_i(data->water_temp);
        int wt_prev = round_temp_i(s_track_prev_data.water_temp);
        if (force || wt_curr != wt_prev) {
            snprintf(str_buf, sizeof(str_buf), "%d " UNIT_DEG_C, wt_curr);
            lv_label_set_text(s_lbl_track_wt, str_buf);
        }
    }
    if (s_lbl_track_ot) {
        bool col_dirty = force || color_changed(col_ot, s_track_prev_col_ot);
        if (col_dirty) lv_obj_set_style_text_color(s_lbl_track_ot, col_ot, 0);
        int ot_curr = round_temp_i(data->oil_temp);
        int ot_prev = round_temp_i(s_track_prev_data.oil_temp);
        if (force || ot_curr != ot_prev) {
            snprintf(str_buf, sizeof(str_buf), "%d " UNIT_DEG_C, ot_curr);
            lv_label_set_text(s_lbl_track_ot, str_buf);
        }
    }
    if (s_lbl_track_op) {
        bool col_dirty = force || color_changed(col_op, s_track_prev_col_op);
        if (col_dirty) lv_obj_set_style_text_color(s_lbl_track_op, col_op, 0);
        if (force || (oilp_missing != prev_oilp_missing) ||
            (!oilp_missing && round_tenths(data->oil_press) != round_tenths(s_track_prev_data.oil_press))) {
            if (oilp_missing) {
                lv_label_set_text(s_lbl_track_op, "-- bar");
            } else {
                format_val_1dp(str_buf, sizeof(str_buf), data->oil_press, "bar");
                lv_label_set_text(s_lbl_track_op, str_buf);
            }
        }
    }

    /* 5. 4-Wheel Speeds */
    {
        lv_obj_t *wh_lbls[4] = { s_lbl_track_fl, s_lbl_track_fr, s_lbl_track_rl, s_lbl_track_rr };
        float wh_curr[4]     = { data->wheel_fl_kmh, data->wheel_fr_kmh, data->wheel_rl_kmh, data->wheel_rr_kmh };
        float wh_prev[4]     = { s_track_prev_data.wheel_fl_kmh, s_track_prev_data.wheel_fr_kmh,
                                 s_track_prev_data.wheel_rl_kmh, s_track_prev_data.wheel_rr_kmh };
        for (int i = 0; i < 4; i++) {
            int32_t vc = (wh_curr[i] > 0.0f) ? (int32_t)(wh_curr[i] + 0.5f) : 0;
            int32_t vp = (wh_prev[i] > 0.0f) ? (int32_t)(wh_prev[i] + 0.5f) : 0;
            if ((force || vc != vp) && wh_lbls[i]) {
                snprintf(str_buf, sizeof(str_buf), "%d", (int)vc);
                lv_label_set_text(wh_lbls[i], str_buf);
            }
        }
    }

    /* 6 & 7. Rear Slip % and G-Meter throttled to 1 Hz (PK G stays real-time) */
    uint32_t track_now_tick = lv_tick_get();
    bool track_1hz_due = force || !s_track_1hz_tick_valid ||
                         ((uint32_t)(track_now_tick - s_last_track_1hz_tick) >= 1000U);
    if (track_1hz_due) {
        s_last_track_1hz_tick = track_now_tick;
        s_track_1hz_tick_valid = true;
    }

    /* 6. Rear Slip % (1 Hz UI update) */
    if (track_1hz_due) {
        int32_t sl_curr = round_tenths(data->slip_ratio_pct);
        lv_color_t col_slip = (data->slip_ratio_pct >= 15.0f || data->slip_ratio_pct <= -15.0f)
                              ? COLOR_WARN_DANGER
                              : ((data->slip_ratio_pct >= 5.0f || data->slip_ratio_pct <= -5.0f)
                                 ? COLOR_WARN_CAUTION : COLOR_WARN_NORMAL);
        if (s_lbl_track_slip) {
            if (force || color_changed(col_slip, s_track_prev_col_slip)) {
                lv_obj_set_style_text_color(s_lbl_track_slip, col_slip, 0);
            }
            char sign = (sl_curr < 0) ? '-' : '\0';
            int32_t abs_sl = (sl_curr < 0) ? -sl_curr : sl_curr;
            if (sign) {
                snprintf(str_buf, sizeof(str_buf), "-%d.%d%%", (int)(abs_sl / 10), (int)(abs_sl % 10));
            } else {
                snprintf(str_buf, sizeof(str_buf), "%d.%d%%", (int)(abs_sl / 10), (int)(abs_sl % 10));
            }
            lv_label_set_text(s_lbl_track_slip, str_buf);
        }
        s_track_prev_col_slip = col_slip;
    }

    /* 7. Kamm's Circle G-Meter (1 Hz display), Peak G (real-time capture) */
    {
        float mag_g = sqrtf(data->lat_g * data->lat_g + data->lon_g * data->lon_g);
        if (mag_g > s_track_peak_g) {
            s_track_peak_g = mag_g;
            if (s_lbl_track_pk_g) {
                int32_t pk10 = (int32_t)(s_track_peak_g * 10.0f + 0.5f);
                snprintf(str_buf, sizeof(str_buf), "PK %d.%d", (int)(pk10 / 10), (int)(pk10 % 10));
                lv_label_set_text(s_lbl_track_pk_g, str_buf);
            }
        } else if (force && s_lbl_track_pk_g) {
            int32_t pk10 = (int32_t)(s_track_peak_g * 10.0f + 0.5f);
            snprintf(str_buf, sizeof(str_buf), "PK %d.%d", (int)(pk10 / 10), (int)(pk10 % 10));
            lv_label_set_text(s_lbl_track_pk_g, str_buf);
        }

        if (track_1hz_due) {
            if (s_obj_track_g_dot) {
                int32_t kamm_sz = UI_SCALE_X(96);
                int32_t dot_sz  = UI_SCALE_X(10);
                float max_r = (float)(kamm_sz - dot_sz) * 0.5f;
                float gx = data->lat_g / 1.5f;
                float gy = -data->lon_g / 1.5f;
                float r = sqrtf(gx * gx + gy * gy);
                if (r > 1.0f) {
                    gx /= r;
                    gy /= r;
                }
                int32_t dx = (int32_t)((float)(kamm_sz - dot_sz) * 0.5f + gx * max_r + 0.5f);
                int32_t dy = (int32_t)((float)(kamm_sz - dot_sz) * 0.5f + gy * max_r + 0.5f);
                if (force || dx != s_track_prev_dot_x || dy != s_track_prev_dot_y) {
                    lv_obj_set_pos(s_obj_track_g_dot, dx, dy);
                    s_track_prev_dot_x = dx;
                    s_track_prev_dot_y = dy;
                }
            }

            if (s_lbl_track_lat_g) {
                format_signed_2dp(str_buf, sizeof(str_buf), data->lat_g, "G");
                lv_label_set_text(s_lbl_track_lat_g, str_buf);
            }
            if (s_lbl_track_lon_g) {
                format_signed_2dp(str_buf, sizeof(str_buf), data->lon_g, "G");
                lv_label_set_text(s_lbl_track_lon_g, str_buf);
            }
        }
    }

    /* 8. Steering Angle (L xxx° cyan, R xxx° amber, 0° white) */
    {
        int32_t st_curr = (int32_t)(data->steering_deg >= 0.0f ? (data->steering_deg + 0.5f) : (data->steering_deg - 0.5f));
        int32_t st_prev = (int32_t)(s_track_prev_data.steering_deg >= 0.0f ? (s_track_prev_data.steering_deg + 0.5f) : (s_track_prev_data.steering_deg - 0.5f));
        lv_color_t col_st = COLOR_WARN_NORMAL;
        if (data->steering_deg < -0.5f) {
            col_st = COLOR_ACCENT_CYAN;
        } else if (data->steering_deg > 0.5f) {
            col_st = COLOR_WARN_CAUTION;
        }
        if (s_lbl_track_steer) {
            if (force || color_changed(col_st, s_track_prev_col_steer)) {
                lv_obj_set_style_text_color(s_lbl_track_steer, col_st, 0);
            }
            if (force || st_curr != st_prev || color_changed(col_st, s_track_prev_col_steer)) {
                if (data->steering_deg < -0.5f) {
                    int32_t a = (st_curr < 0) ? -st_curr : st_curr;
                    snprintf(str_buf, sizeof(str_buf), "L %d\xC2\xB0", (int)a);
                } else if (data->steering_deg > 0.5f) {
                    int32_t a = (st_curr < 0) ? -st_curr : st_curr;
                    snprintf(str_buf, sizeof(str_buf), "R %d\xC2\xB0", (int)a);
                } else {
                    snprintf(str_buf, sizeof(str_buf), "0\xC2\xB0");
                }
                lv_label_set_text(s_lbl_track_steer, str_buf);
            }
        }
        s_track_prev_col_steer = col_st;
    }

    /* 9. Yaw Rate (+xx °/s) */
    {
        int32_t yw_curr = (int32_t)(data->yaw_rate_dps >= 0.0f ? (data->yaw_rate_dps + 0.5f) : (data->yaw_rate_dps - 0.5f));
        int32_t yw_prev = (int32_t)(s_track_prev_data.yaw_rate_dps >= 0.0f ? (s_track_prev_data.yaw_rate_dps + 0.5f) : (s_track_prev_data.yaw_rate_dps - 0.5f));
        if ((force || yw_curr != yw_prev) && s_lbl_track_yaw) {
            snprintf(str_buf, sizeof(str_buf), "%+d \xC2\xB0/s", (int)yw_curr);
            lv_label_set_text(s_lbl_track_yaw, str_buf);
        }
    }

    s_track_prev_data = *data;
    s_track_prev_col_wt = col_wt;
    s_track_prev_col_ot = col_ot;
    s_track_prev_col_op = col_op;
    s_track_has_prev_rendered = true;
    s_last_render_tick = lv_tick_get();
    s_last_render_tick_valid = true;
}

/* ============================================================================
 * Tile (1,1): WOT / Virtual Dyno High-Speed CSV Logger UI (800x480)
 * ============================================================================ */
static void wot_btn_rec_cb(lv_event_t *e)
{
    (void)e;
    if (s_callbacks.on_wot_manual_toggle) {
        s_callbacks.on_wot_manual_toggle();
    }
}

static void wot_btn_auto_cb(lv_event_t *e)
{
    (void)e;
    if (s_callbacks.on_wot_auto_toggle) {
        s_callbacks.on_wot_auto_toggle();
    }
}

static void wot_dyno_reset_cb(lv_event_t *e)
{
    (void)e;
    s_wot_peak_whp      = 0.0f;
    s_wot_peak_trq      = 0.0f;
    s_wot_prev_pk_whp   = -1;
    s_wot_prev_pk_trq10 = -1;
    s_wot_has_prev      = false;
}

static void wot_btn_wifi_cb(lv_event_t *e)
{
    (void)e;
    if (s_callbacks.on_wot_wifi_toggle) {
        s_callbacks.on_wot_wifi_toggle();
    }
}

static void wot_logs_render_page(void)
{
    if (!s_wot_logs_overlay) return;
    char buf[96];

    uint8_t total = s_wot_log_list.count;
    uint8_t pages = (total == 0) ? 1U : (uint8_t)((total + 5U) / 6U);
    if (s_wot_log_page >= pages) s_wot_log_page = (uint8_t)(pages - 1U);

    if (s_wot_ov_storage) {
        snprintf(buf, sizeof(buf), "%s · %lu MB free · %u files",
                 s_wot_log_list.sd_mounted ? "MicroSD" : "Flash",
                 (unsigned long)s_wot_log_list.free_mb, (unsigned)total);
        lv_label_set_text(s_wot_ov_storage, buf);
    }
    if (s_wot_ov_page_lbl) {
        snprintf(buf, sizeof(buf), "PAGE %u / %u", (unsigned)(s_wot_log_page + 1U), (unsigned)pages);
        lv_label_set_text(s_wot_ov_page_lbl, buf);
    }
    if (s_wot_ov_empty) {
        lv_obj_set_hidden(s_wot_ov_empty, total != 0);
    }

    uint8_t start = (uint8_t)(s_wot_log_page * 6U);
    for (uint8_t i = 0; i < 6U; i++) {
        uint8_t idx = (uint8_t)(start + i);
        if (!s_wot_ov_rows[i]) continue;
        if (idx < total) {
            lv_obj_set_hidden(s_wot_ov_rows[i], false);
            snprintf(buf, sizeof(buf), "%2u.  %s", (unsigned)(idx + 1U), s_wot_log_list.files[idx].name);
            lv_label_set_text(s_wot_ov_r_name[i], buf);
            float kb = (float)s_wot_log_list.files[idx].size_bytes / 1024.0f;
            snprintf(buf, sizeof(buf), "%.1f KB", kb);
            lv_label_set_text(s_wot_ov_r_size[i], buf);
        } else {
            lv_obj_set_hidden(s_wot_ov_rows[i], true);
        }
    }
}

static void wot_logs_update_wifi_ui(bool wifi_on, const char *info)
{
    if (!s_wot_logs_overlay) return;
    const char *safe_info = info ? info : "";
    if (s_wot_ov_wifi_valid && s_wot_ov_wifi_prev == wifi_on &&
        strncmp(s_wot_ov_info_prev, safe_info, sizeof(s_wot_ov_info_prev) - 1) == 0) {
        return;
    }
    s_wot_ov_wifi_valid = true;
    s_wot_ov_wifi_prev  = wifi_on;
    snprintf(s_wot_ov_info_prev, sizeof(s_wot_ov_info_prev), "%.47s", safe_info);
    if (s_wot_ov_btn_wifi && s_wot_ov_lbl_wifi) {
        if (wifi_on) {
            lv_obj_set_style_bg_color(s_wot_ov_btn_wifi, lv_color_hex(0x082B1C), 0);
            lv_obj_set_style_border_color(s_wot_ov_btn_wifi, lv_color_hex(0x00E676), 0);
            lv_obj_set_style_text_color(s_wot_ov_lbl_wifi, lv_color_hex(0x00E676), 0);
            lv_label_set_text(s_wot_ov_lbl_wifi, "Wi-Fi ON");
        } else {
            lv_obj_set_style_bg_color(s_wot_ov_btn_wifi, lv_color_hex(0x11151C), 0);
            lv_obj_set_style_border_color(s_wot_ov_btn_wifi, lv_color_hex(0x555E6E), 0);
            lv_obj_set_style_text_color(s_wot_ov_lbl_wifi, lv_color_hex(0xC8D0DC), 0);
            lv_label_set_text(s_wot_ov_lbl_wifi, "Wi-Fi OFF");
        }
    }
    if (s_wot_ov_wifi_bar) {
        if (wifi_on) {
            char b[96];
            snprintf(b, sizeof(b), "WEB UI ACTIVE: %s  (PW: 86868686)",
                     (info && info[0]) ? info : "AP: GT86_LOGGER / 192.168.4.1");
            lv_label_set_text(s_wot_ov_wifi_bar, b);
            lv_obj_set_style_text_color(s_wot_ov_wifi_bar, lv_color_hex(0x00E676), 0);
        } else if (info && strncmp(info, "Wi-Fi ERR", 9) == 0) {
            lv_label_set_text(s_wot_ov_wifi_bar, info);
            lv_obj_set_style_text_color(s_wot_ov_wifi_bar, lv_color_hex(0xFF4466), 0);
        } else {
            lv_label_set_text(s_wot_ov_wifi_bar, "Tap [Wi-Fi OFF] to start Web UI (SSID: GT86_LOGGER / PW: 86868686)");
            lv_obj_set_style_text_color(s_wot_ov_wifi_bar, lv_color_hex(0x8E97A4), 0);
        }
    }
}

static void wot_logs_close_cb(lv_event_t *e)
{
    (void)e;
    if (s_wot_logs_overlay) {
        lv_obj_set_hidden(s_wot_logs_overlay, true);
    }
}

static void wot_logs_refresh_cb(lv_event_t *e)
{
    (void)e;
    if (s_callbacks.on_wot_logs_refresh) {
        s_callbacks.on_wot_logs_refresh();
    }
}

static void wot_logs_prev_cb(lv_event_t *e)
{
    (void)e;
    if (s_wot_log_page > 0) {
        s_wot_log_page--;
        wot_logs_render_page();
    }
}

static void wot_logs_next_cb(lv_event_t *e)
{
    (void)e;
    uint8_t pages = (s_wot_log_list.count == 0) ? 1U : (uint8_t)((s_wot_log_list.count + 5U) / 6U);
    if (s_wot_log_page + 1U < pages) {
        s_wot_log_page++;
        wot_logs_render_page();
    }
}

static void wot_logs_del_cb(lv_event_t *e)
{
    uint32_t row_idx = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    uint8_t idx = (uint8_t)(s_wot_log_page * 6U + row_idx);
    if (idx < s_wot_log_list.count && s_callbacks.on_wot_log_delete) {
        s_callbacks.on_wot_log_delete(s_wot_log_list.files[idx].name);
    }
}

static void create_wot_logs_overlay_43(void)
{
    if (s_wot_logs_overlay) return;
    lv_obj_t *scr = s_tileview ? lv_obj_get_screen(s_tileview) : lv_screen_active();
    s_wot_logs_overlay = lv_obj_create(scr);
    lv_obj_remove_style_all(s_wot_logs_overlay);
    lv_obj_set_pos(s_wot_logs_overlay, 0, 0);
    lv_obj_set_size(s_wot_logs_overlay, UI_SCALE_X(800), UI_SCALE_Y(480));
    lv_obj_set_style_bg_color(s_wot_logs_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_wot_logs_overlay, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(s_wot_logs_overlay, false);
    lv_obj_set_hidden(s_wot_logs_overlay, true);

    /* Top Header (y: 0..56) */
    lv_obj_t *hdr = lv_obj_create(s_wot_logs_overlay);
    lv_obj_remove_style_all(hdr);
    lv_obj_set_pos(hdr, 0, 0);
    lv_obj_set_size(hdr, UI_SCALE_X(800), UI_SCALE_Y(56));
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x07090D), 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(hdr, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(hdr, 1, 0);
    lv_obj_set_style_border_side(hdr, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *btn_back = lv_button_create(hdr);
    lv_obj_set_size(btn_back, UI_SCALE_X(92), UI_SCALE_Y(36));
    lv_obj_align(btn_back, LV_ALIGN_LEFT_MID, UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(btn_back, 4, 0);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0x161B24), 0);
    lv_obj_set_style_border_color(btn_back, lv_color_hex(0x444B58), 0);
    lv_obj_set_style_border_width(btn_back, 1, 0);
    lv_obj_add_event_cb(btn_back, wot_logs_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lb = lv_label_create(btn_back);
    lv_label_set_text(lb, "< BACK");
    lv_obj_set_style_text_font(lb, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lb, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(lb);

    lv_obj_t *lt = lv_label_create(hdr);
    lv_label_set_text(lt, "WOT CSV LOGS");
    lv_obj_set_style_text_font(lt, GT86_FONT_20, 0);
    lv_obj_set_style_text_color(lt, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(lt, LV_ALIGN_LEFT_MID, UI_SCALE_X(122), 0);

    s_wot_ov_storage = lv_label_create(hdr);
    lv_label_set_text(s_wot_ov_storage, "MicroSD · 0 files");
    lv_obj_set_style_text_font(s_wot_ov_storage, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_wot_ov_storage, lv_color_hex(0x9BA3AE), 0);
    lv_obj_align(s_wot_ov_storage, LV_ALIGN_LEFT_MID, UI_SCALE_X(300), 0);

    s_wot_ov_btn_wifi = lv_button_create(hdr);
    lv_obj_set_size(s_wot_ov_btn_wifi, UI_SCALE_X(120), UI_SCALE_Y(36));
    lv_obj_align(s_wot_ov_btn_wifi, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(s_wot_ov_btn_wifi, 4, 0);
    lv_obj_set_style_bg_color(s_wot_ov_btn_wifi, lv_color_hex(0x11151C), 0);
    lv_obj_set_style_border_color(s_wot_ov_btn_wifi, lv_color_hex(0x555E6E), 0);
    lv_obj_set_style_border_width(s_wot_ov_btn_wifi, 1, 0);
    lv_obj_add_event_cb(s_wot_ov_btn_wifi, wot_btn_wifi_cb, LV_EVENT_CLICKED, NULL);
    s_wot_ov_lbl_wifi = lv_label_create(s_wot_ov_btn_wifi);
    lv_label_set_text(s_wot_ov_lbl_wifi, "Wi-Fi OFF");
    lv_obj_set_style_text_font(s_wot_ov_lbl_wifi, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_wot_ov_lbl_wifi, lv_color_hex(0xC8D0DC), 0);
    lv_obj_center(s_wot_ov_lbl_wifi);

    /* Wi-Fi Status Bar (y: 56..94) */
    lv_obj_t *wbar = lv_obj_create(s_wot_logs_overlay);
    lv_obj_remove_style_all(wbar);
    lv_obj_set_pos(wbar, 0, UI_SCALE_Y(56));
    lv_obj_set_size(wbar, UI_SCALE_X(800), UI_SCALE_Y(38));
    lv_obj_set_style_bg_color(wbar, lv_color_hex(0x0B1018), 0);
    lv_obj_set_style_bg_opa(wbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(wbar, lv_color_hex(0x283242), 0);
    lv_obj_set_style_border_width(wbar, 1, 0);
    lv_obj_set_style_border_side(wbar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(wbar, false);

    s_wot_ov_wifi_bar = lv_label_create(wbar);
    lv_label_set_text(s_wot_ov_wifi_bar, "Tap [Wi-Fi OFF] to start Web UI (SSID: GT86_LOGGER / PW: 86868686)");
    lv_obj_set_style_text_font(s_wot_ov_wifi_bar, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_wot_ov_wifi_bar, lv_color_hex(0x8E97A4), 0);
    lv_obj_align(s_wot_ov_wifi_bar, LV_ALIGN_LEFT_MID, UI_SCALE_X(16), 0);

    /* 6 CSV Rows (y: 94..418, 54px each) */
    s_wot_ov_empty = lv_label_create(s_wot_logs_overlay);
    lv_label_set_text(s_wot_ov_empty, "No WOT CSV files saved yet.");
    lv_obj_set_style_text_font(s_wot_ov_empty, GT86_FONT_18, 0);
    lv_obj_set_style_text_color(s_wot_ov_empty, lv_color_hex(0x64748B), 0);
    lv_obj_align(s_wot_ov_empty, LV_ALIGN_CENTER, 0, UI_SCALE_Y(10));

    for (uint32_t i = 0; i < 6U; i++) {
        lv_obj_t *row = lv_obj_create(s_wot_logs_overlay);
        lv_obj_remove_style_all(row);
        lv_obj_set_pos(row, 0, UI_SCALE_Y(94 + (int32_t)i * 54));
        lv_obj_set_size(row, UI_SCALE_X(800), UI_SCALE_Y(54));
        lv_obj_set_style_bg_color(row, (i & 1U) ? lv_color_hex(0x070A0F) : lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(0x222832), 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_hidden(row, true);

        lv_obj_t *rn = lv_label_create(row);
        lv_label_set_text(rn, "");
        lv_obj_set_style_text_font(rn, GT86_FONT_18, 0);
        lv_obj_set_style_text_color(rn, lv_color_hex(0xFFFFFF), 0);
        lv_obj_align(rn, LV_ALIGN_LEFT_MID, UI_SCALE_X(18), 0);

        lv_obj_t *rs = lv_label_create(row);
        lv_label_set_text(rs, "");
        lv_obj_set_style_text_font(rs, GT86_FONT_16, 0);
        lv_obj_set_style_text_color(rs, lv_color_hex(0x00D4FF), 0);
        lv_obj_align(rs, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(116), 0);

        lv_obj_t *bd = lv_button_create(row);
        lv_obj_set_size(bd, UI_SCALE_X(82), UI_SCALE_Y(34));
        lv_obj_align(bd, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(16), 0);
        lv_obj_set_style_radius(bd, 4, 0);
        lv_obj_set_style_bg_color(bd, lv_color_hex(0x2A0A10), 0);
        lv_obj_set_style_border_color(bd, lv_color_hex(0xFF2244), 0);
        lv_obj_set_style_border_width(bd, 1, 0);
        lv_obj_add_event_cb(bd, wot_logs_del_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_t *ld = lv_label_create(bd);
        lv_label_set_text(ld, "DELETE");
        lv_obj_set_style_text_font(ld, GT86_FONT_12, 0);
        lv_obj_set_style_text_color(ld, lv_color_hex(0xFF4466), 0);
        lv_obj_center(ld);

        s_wot_ov_rows[i]   = row;
        s_wot_ov_r_name[i] = rn;
        s_wot_ov_r_size[i] = rs;
        s_wot_ov_r_del[i]  = bd;
    }

    /* Footer (y: 418..480) */
    lv_obj_t *ftr = lv_obj_create(s_wot_logs_overlay);
    lv_obj_remove_style_all(ftr);
    lv_obj_set_pos(ftr, 0, UI_SCALE_Y(418));
    lv_obj_set_size(ftr, UI_SCALE_X(800), UI_SCALE_Y(62));
    lv_obj_set_style_bg_color(ftr, lv_color_hex(0x07090D), 0);
    lv_obj_set_style_bg_opa(ftr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ftr, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(ftr, 1, 0);
    lv_obj_set_style_border_side(ftr, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_scrollable(ftr, false);

    lv_obj_t *bp = lv_button_create(ftr);
    lv_obj_set_size(bp, UI_SCALE_X(110), UI_SCALE_Y(38));
    lv_obj_align(bp, LV_ALIGN_LEFT_MID, UI_SCALE_X(16), 0);
    lv_obj_set_style_bg_color(bp, lv_color_hex(0x161B24), 0);
    lv_obj_set_style_border_color(bp, lv_color_hex(0x444B58), 0);
    lv_obj_set_style_border_width(bp, 1, 0);
    lv_obj_add_event_cb(bp, wot_logs_prev_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lp = lv_label_create(bp);
    lv_label_set_text(lp, "< PREV");
    lv_obj_set_style_text_font(lp, GT86_FONT_14, 0);
    lv_obj_center(lp);

    s_wot_ov_page_lbl = lv_label_create(ftr);
    lv_label_set_text(s_wot_ov_page_lbl, "PAGE 1 / 1");
    lv_obj_set_style_text_font(s_wot_ov_page_lbl, GT86_FONT_16, 0);
    lv_obj_set_style_text_color(s_wot_ov_page_lbl, lv_color_hex(0xC8D0DC), 0);
    lv_obj_align(s_wot_ov_page_lbl, LV_ALIGN_LEFT_MID, UI_SCALE_X(150), 0);

    lv_obj_t *bn = lv_button_create(ftr);
    lv_obj_set_size(bn, UI_SCALE_X(110), UI_SCALE_Y(38));
    lv_obj_align(bn, LV_ALIGN_LEFT_MID, UI_SCALE_X(276), 0);
    lv_obj_set_style_bg_color(bn, lv_color_hex(0x161B24), 0);
    lv_obj_set_style_border_color(bn, lv_color_hex(0x444B58), 0);
    lv_obj_set_style_border_width(bn, 1, 0);
    lv_obj_add_event_cb(bn, wot_logs_next_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ln = lv_label_create(bn);
    lv_label_set_text(ln, "NEXT >");
    lv_obj_set_style_text_font(ln, GT86_FONT_14, 0);
    lv_obj_center(ln);

    lv_obj_t *br = lv_button_create(ftr);
    lv_obj_set_size(br, UI_SCALE_X(130), UI_SCALE_Y(38));
    lv_obj_align(br, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(16), 0);
    lv_obj_set_style_bg_color(br, lv_color_hex(0x0A1F2A), 0);
    lv_obj_set_style_border_color(br, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_style_border_width(br, 1, 0);
    lv_obj_add_event_cb(br, wot_logs_refresh_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lr = lv_label_create(br);
    lv_label_set_text(lr, "REFRESH");
    lv_obj_set_style_text_font(lr, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lr, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(lr);
}

static void wot_btn_logs_open_cb(lv_event_t *e)
{
    (void)e;
    if (!s_wot_logs_overlay) {
        create_wot_logs_overlay_43();
    }
    if (s_wot_logs_overlay) {
        s_wot_log_page = 0;
        lv_obj_set_hidden(s_wot_logs_overlay, false);
        lv_obj_move_foreground(s_wot_logs_overlay);
        if (s_callbacks.on_wot_logs_refresh) {
            s_callbacks.on_wot_logs_refresh();
        }
    }
}

void gt86_ui_43_set_wot_log_list(const gt86_ui_wot_log_list_t *list)
{
    if (!list) return;
    s_wot_log_list = *list;
    if (s_wot_log_list.count > GT86_UI_WOT_MAX_FILES) {
        s_wot_log_list.count = GT86_UI_WOT_MAX_FILES;
    }
    wot_logs_render_page();
    wot_logs_update_wifi_ui(list->wifi_active, list->wifi_info);
}

/* ============================================================================
 * Dedicated Passive CAN Sniffer Overlay (800x480, TWAI_MODE_LISTEN_ONLY)
 * ============================================================================ */

static void sniffer_exit_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_sniffer_overlay) {
        lv_obj_set_hidden(s_sniffer_overlay, true);
    }
    if (s_callbacks.on_sniffer_exit) {
        s_callbacks.on_sniffer_exit();
    }
}

static void sniffer_filter_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_snif_recording || !s_snif_active || s_snif_busy) return;
    s_snif_filter_mode = (s_snif_filter_mode == 0U) ? 1U : 0U;
    if (s_snif_lbl_filter) {
        lv_label_set_text(s_snif_lbl_filter,
                          (s_snif_filter_mode == 0U) ? "FILTER: ALL" : "FILTER: DIAG 0x7xx");
    }
    if (s_callbacks.on_sniffer_filter_changed) {
        s_callbacks.on_sniffer_filter_changed(s_snif_filter_mode);
    }
}

static void sniffer_fmt_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_snif_recording || !s_snif_active || s_snif_busy) return;
    s_snif_format_mode = (s_snif_format_mode == 0U) ? 1U : 0U;
    if (s_snif_lbl_fmt) {
        lv_label_set_text(s_snif_lbl_fmt,
                          (s_snif_format_mode == 0U) ? "FMT: CSV" : "FMT: CANDUMP");
    }
    if (s_callbacks.on_sniffer_format_changed) {
        s_callbacks.on_sniffer_format_changed(s_snif_format_mode);
    }
}

static void sniffer_rec_btn_cb(lv_event_t *e)
{
    (void)e;
    if (!s_snif_active || s_snif_busy) return;
    if (s_callbacks.on_sniffer_rec_toggle) {
        s_callbacks.on_sniffer_rec_toggle();
    }
}

static lv_obj_t *sniffer_create_stat_card(lv_obj_t *parent, int32_t x, int32_t y,
                                          int32_t w, int32_t h, const char *title,
                                          const char *init_val, lv_color_t val_col,
                                          lv_obj_t **out_val, const char *init_sub,
                                          lv_obj_t **out_sub)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_pos(card, UI_SCALE_X(x), UI_SCALE_Y(y));
    lv_obj_set_size(card, UI_SCALE_X(w), UI_SCALE_Y(h));
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0B0F17), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x283242), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 6, 0);
    lv_obj_set_scrollable(card, false);

    lv_obj_t *lt = lv_label_create(card);
    lv_label_set_text(lt, title);
    lv_obj_set_pos(lt, UI_SCALE_X(14), UI_SCALE_Y(8));
    lv_obj_set_style_text_font(lt, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lt, lv_color_hex(0x8E97A4), 0);

    lv_obj_t *lv = lv_label_create(card);
    lv_label_set_text(lv, init_val);
    lv_obj_set_pos(lv, UI_SCALE_X(14), UI_SCALE_Y(32));
    lv_obj_set_style_text_font(lv, GT86_FONT_32, 0);
    lv_obj_set_style_text_color(lv, val_col, 0);
    if (out_val) *out_val = lv;

    lv_obj_t *ls = lv_label_create(card);
    lv_label_set_text(ls, init_sub);
    lv_obj_set_pos(ls, UI_SCALE_X(14), UI_SCALE_Y(72));
    lv_obj_set_style_text_font(ls, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(ls, lv_color_hex(0x9BA3AE), 0);
    if (out_sub) *out_sub = ls;

    return card;
}

static void create_sniffer_overlay_43(void)
{
    if (s_sniffer_overlay) return;
    lv_obj_t *scr = s_tileview ? lv_obj_get_screen(s_tileview) : lv_screen_active();

    s_sniffer_overlay = lv_obj_create(scr);
    lv_obj_remove_style_all(s_sniffer_overlay);
    lv_obj_set_pos(s_sniffer_overlay, 0, 0);
    lv_obj_set_size(s_sniffer_overlay, UI_SCALE_X(800), UI_SCALE_Y(480));
    lv_obj_set_style_bg_color(s_sniffer_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_sniffer_overlay, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(s_sniffer_overlay, false);
    lv_obj_set_gesture_bubble(s_sniffer_overlay, false);
    lv_obj_set_clickable(s_sniffer_overlay, true);
    lv_obj_set_hidden(s_sniffer_overlay, true);

    /* 1. Header Bar (y: 0..56) */
    lv_obj_t *hdr = lv_obj_create(s_sniffer_overlay);
    lv_obj_remove_style_all(hdr);
    lv_obj_set_pos(hdr, 0, 0);
    lv_obj_set_size(hdr, UI_SCALE_X(800), UI_SCALE_Y(56));
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x07090D), 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(hdr, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(hdr, 1, 0);
    lv_obj_set_style_border_side(hdr, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *btn_exit = lv_button_create(hdr);
    lv_obj_set_size(btn_exit, UI_SCALE_X(96), UI_SCALE_Y(36));
    lv_obj_align(btn_exit, LV_ALIGN_LEFT_MID, UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(btn_exit, 4, 0);
    lv_obj_set_style_bg_color(btn_exit, lv_color_hex(0x161B24), 0);
    lv_obj_set_style_border_color(btn_exit, lv_color_hex(0x444B58), 0);
    lv_obj_set_style_border_width(btn_exit, 1, 0);
    lv_obj_set_style_shadow_width(btn_exit, 0, 0);
    lv_obj_add_event_cb(btn_exit, sniffer_exit_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_exit = lv_label_create(btn_exit);
    lv_label_set_text(lbl_exit, "< EXIT");
    lv_obj_set_style_text_font(lbl_exit, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_exit, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(lbl_exit);

    lv_obj_t *lbl_title = lv_label_create(hdr);
    lv_label_set_text(lbl_title, "PASSIVE CAN SNIFFER (LISTEN-ONLY)");
    lv_obj_set_style_text_font(lbl_title, GT86_FONT_20, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(lbl_title, LV_ALIGN_LEFT_MID, UI_SCALE_X(126), 0);

    s_snif_badge_bg = lv_obj_create(hdr);
    lv_obj_remove_style_all(s_snif_badge_bg);
    lv_obj_set_size(s_snif_badge_bg, UI_SCALE_X(118), UI_SCALE_Y(32));
    lv_obj_align(s_snif_badge_bg, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(14), 0);
    lv_obj_set_style_bg_color(s_snif_badge_bg, lv_color_hex(0x0B2618), 0);
    lv_obj_set_style_bg_opa(s_snif_badge_bg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_snif_badge_bg, COLOR_ACCENT_GREEN, 0);
    lv_obj_set_style_border_width(s_snif_badge_bg, 1, 0);
    lv_obj_set_style_radius(s_snif_badge_bg, 4, 0);
    lv_obj_set_scrollable(s_snif_badge_bg, false);

    s_snif_badge_lbl = lv_label_create(s_snif_badge_bg);
    lv_label_set_text(s_snif_badge_lbl, "ZERO-TX");
    lv_obj_set_style_text_font(s_snif_badge_lbl, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_snif_badge_lbl, COLOR_ACCENT_GREEN, 0);
    lv_obj_center(s_snif_badge_lbl);

    /* 2. Control Row (y: 68..132) */
    s_snif_btn_filter = lv_button_create(s_sniffer_overlay);
    lv_obj_set_pos(s_snif_btn_filter, UI_SCALE_X(16), UI_SCALE_Y(70));
    lv_obj_set_size(s_snif_btn_filter, UI_SCALE_X(230), UI_SCALE_Y(56));
    lv_obj_set_style_radius(s_snif_btn_filter, 6, 0);
    lv_obj_set_style_bg_color(s_snif_btn_filter, lv_color_hex(0x111722), 0);
    lv_obj_set_style_border_color(s_snif_btn_filter, lv_color_hex(0x3B4659), 0);
    lv_obj_set_style_border_width(s_snif_btn_filter, 1, 0);
    lv_obj_set_style_shadow_width(s_snif_btn_filter, 0, 0);
    lv_obj_add_event_cb(s_snif_btn_filter, sniffer_filter_btn_cb, LV_EVENT_CLICKED, NULL);
    s_snif_lbl_filter = lv_label_create(s_snif_btn_filter);
    lv_label_set_text(s_snif_lbl_filter, "FILTER: ALL");
    lv_obj_set_style_text_font(s_snif_lbl_filter, GT86_FONT_16, 0);
    lv_obj_set_style_text_color(s_snif_lbl_filter, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(s_snif_lbl_filter);

    s_snif_btn_fmt = lv_button_create(s_sniffer_overlay);
    lv_obj_set_pos(s_snif_btn_fmt, UI_SCALE_X(260), UI_SCALE_Y(70));
    lv_obj_set_size(s_snif_btn_fmt, UI_SCALE_X(230), UI_SCALE_Y(56));
    lv_obj_set_style_radius(s_snif_btn_fmt, 6, 0);
    lv_obj_set_style_bg_color(s_snif_btn_fmt, lv_color_hex(0x111722), 0);
    lv_obj_set_style_border_color(s_snif_btn_fmt, lv_color_hex(0x3B4659), 0);
    lv_obj_set_style_border_width(s_snif_btn_fmt, 1, 0);
    lv_obj_set_style_shadow_width(s_snif_btn_fmt, 0, 0);
    lv_obj_add_event_cb(s_snif_btn_fmt, sniffer_fmt_btn_cb, LV_EVENT_CLICKED, NULL);
    s_snif_lbl_fmt = lv_label_create(s_snif_btn_fmt);
    lv_label_set_text(s_snif_lbl_fmt, "FMT: CSV");
    lv_obj_set_style_text_font(s_snif_lbl_fmt, GT86_FONT_16, 0);
    lv_obj_set_style_text_color(s_snif_lbl_fmt, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(s_snif_lbl_fmt);

    s_snif_btn_rec = lv_button_create(s_sniffer_overlay);
    lv_obj_set_pos(s_snif_btn_rec, UI_SCALE_X(504), UI_SCALE_Y(70));
    lv_obj_set_size(s_snif_btn_rec, UI_SCALE_X(280), UI_SCALE_Y(56));
    lv_obj_set_style_radius(s_snif_btn_rec, 6, 0);
    lv_obj_set_style_bg_color(s_snif_btn_rec, lv_color_hex(0x0B2E1A), 0);
    lv_obj_set_style_border_color(s_snif_btn_rec, COLOR_ACCENT_GREEN, 0);
    lv_obj_set_style_border_width(s_snif_btn_rec, 2, 0);
    lv_obj_set_style_shadow_width(s_snif_btn_rec, 0, 0);
    lv_obj_add_event_cb(s_snif_btn_rec, sniffer_rec_btn_cb, LV_EVENT_CLICKED, NULL);
    s_snif_lbl_rec = lv_label_create(s_snif_btn_rec);
    lv_label_set_text(s_snif_lbl_rec, "START LOG");
    lv_obj_set_style_text_font(s_snif_lbl_rec, GT86_FONT_20, 0);
    lv_obj_set_style_text_color(s_snif_lbl_rec, COLOR_ACCENT_GREEN, 0);
    lv_obj_center(s_snif_lbl_rec);

    /* 3. Live Stats Grid (2x2 cards, y: 142..356) */
    sniffer_create_stat_card(s_sniffer_overlay, 16, 142, 378, 100,
                             "BUS RATE", "0 fps", COLOR_ACCENT_CYAN,
                             &s_snif_val_fps, "RX TOTAL: 0", &s_snif_sub_rx);

    sniffer_create_stat_card(s_sniffer_overlay, 406, 142, 378, 100,
                             "SAVED FRAMES", "0", lv_color_hex(0xFFFFFF),
                             &s_snif_val_saved, "ELAPSED: 00:00", &s_snif_sub_elapsed);

    sniffer_create_stat_card(s_sniffer_overlay, 16, 254, 378, 100,
                             "DROPPED", "0", COLOR_ACCENT_GREEN,
                             &s_snif_val_dropped, "PSRAM SPSC RING: 384 KB", NULL);

    sniffer_create_stat_card(s_sniffer_overlay, 406, 254, 378, 100,
                             "FILE SIZE", "0.0 KB", COLOR_WARN_CAUTION,
                             &s_snif_val_size, "STATUS: INITIALIZING...", &s_snif_sub_status);

    /* 4. Footer / SD & File Status Panel (y: 368..466) */
    lv_obj_t *ftr = lv_obj_create(s_sniffer_overlay);
    lv_obj_remove_style_all(ftr);
    lv_obj_set_pos(ftr, UI_SCALE_X(16), UI_SCALE_Y(368));
    lv_obj_set_size(ftr, UI_SCALE_X(768), UI_SCALE_Y(98));
    lv_obj_set_style_bg_color(ftr, lv_color_hex(0x090D14), 0);
    lv_obj_set_style_bg_opa(ftr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ftr, lv_color_hex(0x283242), 0);
    lv_obj_set_style_border_width(ftr, 1, 0);
    lv_obj_set_style_radius(ftr, 6, 0);
    lv_obj_set_scrollable(ftr, false);

    s_snif_lbl_file = lv_label_create(ftr);
    lv_label_set_text(s_snif_lbl_file, "FILE: (not recording)");
    lv_obj_set_pos(s_snif_lbl_file, UI_SCALE_X(14), UI_SCALE_Y(10));
    lv_obj_set_style_text_font(s_snif_lbl_file, GT86_FONT_16, 0);
    lv_obj_set_style_text_color(s_snif_lbl_file, lv_color_hex(0xFFFFFF), 0);

    s_snif_lbl_sd = lv_label_create(ftr);
    lv_label_set_text(s_snif_lbl_sd, "SD: Checking...");
    lv_obj_set_pos(s_snif_lbl_sd, UI_SCALE_X(14), UI_SCALE_Y(38));
    lv_obj_set_style_text_font(s_snif_lbl_sd, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_snif_lbl_sd, COLOR_WARN_CAUTION, 0);

    lv_obj_t *lbl_hint = lv_label_create(ftr);
    lv_label_set_text(lbl_hint, "/sdcard/canlog/ (Use USB Disk Mode to copy)");
    lv_obj_set_pos(lbl_hint, UI_SCALE_X(14), UI_SCALE_Y(66));
    lv_obj_set_style_text_font(lbl_hint, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_hint, lv_color_hex(0x8E97A4), 0);
}

static void sniffer_open_btn_cb(lv_event_t *e)
{
    (void)e;
    if (!s_sniffer_overlay) {
        create_sniffer_overlay_43();
    }
    if (s_sniffer_overlay) {
        s_snif_active = false;
        s_snif_busy   = true;
        lv_obj_set_hidden(s_sniffer_overlay, false);
        lv_obj_move_foreground(s_sniffer_overlay);
        if (s_snif_badge_bg && s_snif_badge_lbl) {
            lv_obj_set_style_bg_color(s_snif_badge_bg, lv_color_hex(0x332200), 0);
            lv_obj_set_style_border_color(s_snif_badge_bg, COLOR_WARN_CAUTION, 0);
            lv_obj_set_style_text_color(s_snif_badge_lbl, COLOR_WARN_CAUTION, 0);
            lv_label_set_text(s_snif_badge_lbl, "BUSY");
        }
        if (s_snif_sub_status) {
            lv_label_set_text(s_snif_sub_status, "STATUS: ENTERING LISTEN-ONLY...");
        }
        if (s_callbacks.on_sniffer_enter) {
            s_callbacks.on_sniffer_enter();
        }
    }
}

void gt86_ui_43_set_sniffer_status(const gt86_ui_sniffer_status_t *st)
{
    if (!st || !s_sniffer_overlay) return;

    s_snif_active      = st->active;
    s_snif_busy        = st->busy;
    s_snif_recording   = st->recording;
    s_snif_filter_mode = st->filter_mode;
    s_snif_format_mode = st->format_mode;

    /* Badge: REC (red), BUSY (amber), ZERO-TX (green, only when active), INACTIVE (red) */
    if (s_snif_badge_bg && s_snif_badge_lbl) {
        if (st->recording) {
            lv_obj_set_style_bg_color(s_snif_badge_bg, lv_color_hex(0x3A0B14), 0);
            lv_obj_set_style_border_color(s_snif_badge_bg, COLOR_WARN_DANGER, 0);
            lv_obj_set_style_text_color(s_snif_badge_lbl, COLOR_WARN_DANGER, 0);
            lv_label_set_text(s_snif_badge_lbl, "REC");
        } else if (st->busy) {
            lv_obj_set_style_bg_color(s_snif_badge_bg, lv_color_hex(0x332200), 0);
            lv_obj_set_style_border_color(s_snif_badge_bg, COLOR_WARN_CAUTION, 0);
            lv_obj_set_style_text_color(s_snif_badge_lbl, COLOR_WARN_CAUTION, 0);
            lv_label_set_text(s_snif_badge_lbl, "BUSY");
        } else if (st->active) {
            lv_obj_set_style_bg_color(s_snif_badge_bg, lv_color_hex(0x0B2618), 0);
            lv_obj_set_style_border_color(s_snif_badge_bg, COLOR_ACCENT_GREEN, 0);
            lv_obj_set_style_text_color(s_snif_badge_lbl, COLOR_ACCENT_GREEN, 0);
            lv_label_set_text(s_snif_badge_lbl, "ZERO-TX");
        } else {
            lv_obj_set_style_bg_color(s_snif_badge_bg, lv_color_hex(0x3A0B14), 0);
            lv_obj_set_style_border_color(s_snif_badge_bg, COLOR_WARN_DANGER, 0);
            lv_obj_set_style_text_color(s_snif_badge_lbl, COLOR_WARN_DANGER, 0);
            lv_label_set_text(s_snif_badge_lbl, "INACTIVE");
        }
    }

    /* Filter / Format button disabled & dimmed state when recording or not active */
    bool opts_disabled = st->recording || !st->active || st->busy;
    if (s_snif_btn_filter && s_snif_lbl_filter) {
        lv_label_set_text(s_snif_lbl_filter,
                          (st->filter_mode == 0U) ? "FILTER: ALL" : "FILTER: DIAG 0x7xx");
        if (opts_disabled) {
            lv_obj_add_state(s_snif_btn_filter, LV_STATE_DISABLED);
            lv_obj_set_style_border_color(s_snif_btn_filter, lv_color_hex(0x232A36), 0);
            lv_obj_set_style_text_color(s_snif_lbl_filter, lv_color_hex(0x556070), 0);
        } else {
            lv_obj_remove_state(s_snif_btn_filter, LV_STATE_DISABLED);
            lv_obj_set_style_border_color(s_snif_btn_filter, lv_color_hex(0x3B4659), 0);
            lv_obj_set_style_text_color(s_snif_lbl_filter, lv_color_hex(0xFFFFFF), 0);
        }
    }
    if (s_snif_btn_fmt && s_snif_lbl_fmt) {
        lv_label_set_text(s_snif_lbl_fmt,
                          (st->format_mode == 0U) ? "FMT: CSV" : "FMT: CANDUMP");
        if (opts_disabled) {
            lv_obj_add_state(s_snif_btn_fmt, LV_STATE_DISABLED);
            lv_obj_set_style_border_color(s_snif_btn_fmt, lv_color_hex(0x232A36), 0);
            lv_obj_set_style_text_color(s_snif_lbl_fmt, lv_color_hex(0x556070), 0);
        } else {
            lv_obj_remove_state(s_snif_btn_fmt, LV_STATE_DISABLED);
            lv_obj_set_style_border_color(s_snif_btn_fmt, lv_color_hex(0x3B4659), 0);
            lv_obj_set_style_text_color(s_snif_lbl_fmt, lv_color_hex(0xFFFFFF), 0);
        }
    }

    /* Primary START/STOP LOG button */
    if (s_snif_btn_rec && s_snif_lbl_rec) {
        bool rec_disabled = !st->active || st->busy;
        if (rec_disabled) {
            lv_obj_add_state(s_snif_btn_rec, LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(s_snif_btn_rec, lv_color_hex(0x141820), 0);
            lv_obj_set_style_border_color(s_snif_btn_rec, lv_color_hex(0x333B4A), 0);
            lv_obj_set_style_text_color(s_snif_lbl_rec, lv_color_hex(0x556070), 0);
            lv_label_set_text(s_snif_lbl_rec, "START LOG");
        } else {
            lv_obj_remove_state(s_snif_btn_rec, LV_STATE_DISABLED);
            if (st->recording) {
                lv_obj_set_style_bg_color(s_snif_btn_rec, lv_color_hex(0x3A0B14), 0);
                lv_obj_set_style_border_color(s_snif_btn_rec, COLOR_WARN_DANGER, 0);
                lv_obj_set_style_text_color(s_snif_lbl_rec, COLOR_WARN_DANGER, 0);
                lv_label_set_text(s_snif_lbl_rec, "STOP LOG");
            } else {
                lv_obj_set_style_bg_color(s_snif_btn_rec, lv_color_hex(0x0B2E1A), 0);
                lv_obj_set_style_border_color(s_snif_btn_rec, COLOR_ACCENT_GREEN, 0);
                lv_obj_set_style_text_color(s_snif_lbl_rec, COLOR_ACCENT_GREEN, 0);
                lv_label_set_text(s_snif_lbl_rec, "START LOG");
            }
        }
    }

    char buf[80];
    if (s_snif_val_fps) {
        snprintf(buf, sizeof(buf), "%lu fps", (unsigned long)st->bus_fps);
        lv_label_set_text(s_snif_val_fps, buf);
    }
    if (s_snif_sub_rx) {
        snprintf(buf, sizeof(buf), "RX TOTAL: %lu", (unsigned long)st->rx_frames);
        lv_label_set_text(s_snif_sub_rx, buf);
    }
    if (s_snif_val_saved) {
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)st->saved_frames);
        lv_label_set_text(s_snif_val_saved, buf);
    }
    if (s_snif_sub_elapsed) {
        uint32_t mins = st->elapsed_s / 60U;
        uint32_t secs = st->elapsed_s % 60U;
        snprintf(buf, sizeof(buf), "ELAPSED: %02lu:%02lu", (unsigned long)mins, (unsigned long)secs);
        lv_label_set_text(s_snif_sub_elapsed, buf);
    }
    if (s_snif_val_dropped) {
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)st->dropped_frames);
        lv_label_set_text(s_snif_val_dropped, buf);
        lv_obj_set_style_text_color(s_snif_val_dropped,
                                    (st->dropped_frames == 0U) ? COLOR_ACCENT_GREEN : COLOR_WARN_DANGER, 0);
    }
    if (s_snif_val_size) {
        float kb = (float)st->file_bytes / 1024.0f;
        snprintf(buf, sizeof(buf), "%.1f KB", kb);
        lv_label_set_text(s_snif_val_size, buf);
    }
    if (s_snif_sub_status) {
        snprintf(buf, sizeof(buf), "STATUS: %.54s", st->status_msg[0] ? st->status_msg : "IDLE");
        lv_label_set_text(s_snif_sub_status, buf);
    }
    if (s_snif_lbl_file) {
        if (st->filename[0] != '\0') {
            snprintf(buf, sizeof(buf), "FILE: /sdcard/canlog/%.47s", st->filename);
        } else {
            snprintf(buf, sizeof(buf), "FILE: (not recording)");
        }
        lv_label_set_text(s_snif_lbl_file, buf);
    }
    if (s_snif_lbl_sd) {
        if (st->sd_ready) {
            lv_label_set_text(s_snif_lbl_sd, "SD: MOUNTED (READY)");
            lv_obj_set_style_text_color(s_snif_lbl_sd, COLOR_ACCENT_GREEN, 0);
        } else {
            lv_label_set_text(s_snif_lbl_sd, "SD: NO SD CARD");
            lv_obj_set_style_text_color(s_snif_lbl_sd, COLOR_WARN_DANGER, 0);
        }
    }
}

static void wot_btn_main_cb(lv_event_t *e)
{
    (void)e;
    gt86_ui_43_set_active_tile(GT86_TILE_GAUGES, true);
}

static lv_obj_t *wot_create_grid_cell(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h,
                                      const char *title, const char *unit, lv_color_t val_col)
{
    lv_obj_t *cell = lv_obj_create(parent);
    lv_obj_remove_style_all(cell);
    lv_obj_set_pos(cell, UI_SCALE_X(x), UI_SCALE_Y(y));
    lv_obj_set_size(cell, UI_SCALE_X(w), UI_SCALE_Y(h));
    lv_obj_set_style_bg_color(cell, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(cell, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(cell, 1, 0);
    lv_obj_set_style_border_side(cell, (lv_border_side_t)(LV_BORDER_SIDE_RIGHT | LV_BORDER_SIDE_BOTTOM), 0);
    lv_obj_set_scrollable(cell, false);

    lv_obj_t *lbl_t = lv_label_create(cell);
    lv_label_set_text(lbl_t, title);
    lv_obj_set_style_text_font(lbl_t, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_t, lv_color_hex(0xD0D8E4), 0);
    lv_obj_align(lbl_t, LV_ALIGN_TOP_LEFT, UI_SCALE_X(8), UI_SCALE_Y(9));

    lv_obj_t *lbl_u = lv_label_create(cell);
    lv_label_set_text(lbl_u, unit);
    lv_obj_set_style_text_font(lbl_u, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(lbl_u, lv_color_hex(0x7A828E), 0);
    lv_obj_align(lbl_u, LV_ALIGN_TOP_RIGHT, -UI_SCALE_X(8), UI_SCALE_Y(11));

    lv_obj_t *lbl_v = lv_label_create(cell);
    lv_label_set_text(lbl_v, "--");
    lv_obj_set_style_text_font(lbl_v, GT86_FONT_28, 0);
    lv_obj_set_style_text_color(lbl_v, val_col, 0);
    lv_obj_align(lbl_v, LV_ALIGN_CENTER, 0, UI_SCALE_Y(14));
    return lbl_v;
}

static void create_wot_tile_43(void)
{
    if (!s_tile_wot) return;

    /* ---- TOP STATUS BAR (y: 0..56) ---- */
    lv_obj_t *top = lv_obj_create(s_tile_wot);
    lv_obj_remove_style_all(top);
    lv_obj_set_pos(top, 0, 0);
    lv_obj_set_size(top, UI_SCALE_X(800), UI_SCALE_Y(56));
    lv_obj_set_style_bg_color(top, lv_color_hex(0x07090D), 0);
    lv_obj_set_style_bg_opa(top, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(top, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(top, 1, 0);
    lv_obj_set_style_border_side(top, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(top, false);

    s_wot_badge = lv_obj_create(top);
    lv_obj_remove_style_all(s_wot_badge);
    lv_obj_set_size(s_wot_badge, UI_SCALE_X(126), UI_SCALE_Y(32));
    lv_obj_align(s_wot_badge, LV_ALIGN_LEFT_MID, UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(s_wot_badge, 4, 0);
    lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0x162230), 0);
    lv_obj_set_style_bg_opa(s_wot_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_style_border_width(s_wot_badge, 1, 0);

    s_wot_lbl_status = lv_label_create(s_wot_badge);
    lv_label_set_text(s_wot_lbl_status, "ARMED");
    lv_obj_set_style_text_font(s_wot_lbl_status, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(s_wot_lbl_status);

    s_wot_lbl_timer = lv_label_create(top);
    lv_label_set_text(s_wot_lbl_timer, "00.0 s");
    lv_obj_set_style_text_font(s_wot_lbl_timer, GT86_FONT_20, 0);
    lv_obj_set_style_text_color(s_wot_lbl_timer, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(s_wot_lbl_timer, LV_ALIGN_LEFT_MID, UI_SCALE_X(152), 0);

    s_wot_btn_auto = lv_button_create(top);
    lv_obj_set_size(s_wot_btn_auto, UI_SCALE_X(116), UI_SCALE_Y(34));
    lv_obj_align(s_wot_btn_auto, LV_ALIGN_LEFT_MID, UI_SCALE_X(244), 0);
    lv_obj_set_style_radius(s_wot_btn_auto, 4, 0);
    lv_obj_set_style_bg_color(s_wot_btn_auto, lv_color_hex(0x082B1C), 0);
    lv_obj_set_style_border_color(s_wot_btn_auto, lv_color_hex(0x00E676), 0);
    lv_obj_set_style_border_width(s_wot_btn_auto, 1, 0);
    lv_obj_add_event_cb(s_wot_btn_auto, wot_btn_auto_cb, LV_EVENT_CLICKED, NULL);

    s_wot_lbl_auto = lv_label_create(s_wot_btn_auto);
    lv_label_set_text(s_wot_lbl_auto, "AUTO: ON");
    lv_obj_set_style_text_font(s_wot_lbl_auto, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_wot_lbl_auto, lv_color_hex(0x00E676), 0);
    lv_obj_center(s_wot_lbl_auto);

    s_wot_lbl_cond = lv_label_create(top);
    lv_label_set_text(s_wot_lbl_cond, "");
    lv_obj_set_style_text_font(s_wot_lbl_cond, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(s_wot_lbl_cond, lv_color_hex(0x8E97A4), 0);
    lv_obj_align(s_wot_lbl_cond, LV_ALIGN_LEFT_MID, UI_SCALE_X(370), 0);

    s_wot_btn_logs = lv_button_create(top);
    lv_obj_set_size(s_wot_btn_logs, UI_SCALE_X(104), UI_SCALE_Y(34));
    lv_obj_align(s_wot_btn_logs, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(s_wot_btn_logs, 4, 0);
    lv_obj_set_style_bg_color(s_wot_btn_logs, lv_color_hex(0x11151C), 0);
    lv_obj_set_style_border_color(s_wot_btn_logs, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_style_border_width(s_wot_btn_logs, 1, 0);
    lv_obj_add_event_cb(s_wot_btn_logs, wot_btn_logs_open_cb, LV_EVENT_CLICKED, NULL);

    s_wot_lbl_logs = lv_label_create(s_wot_btn_logs);
    lv_label_set_text(s_wot_lbl_logs, "LOGS (0)");
    lv_obj_set_style_text_font(s_wot_lbl_logs, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(s_wot_lbl_logs, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(s_wot_lbl_logs);

    s_wot_btn_wifi = lv_button_create(top);
    lv_obj_set_size(s_wot_btn_wifi, UI_SCALE_X(84), UI_SCALE_Y(34));
    lv_obj_align(s_wot_btn_wifi, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(126), 0);
    lv_obj_set_style_radius(s_wot_btn_wifi, 4, 0);
    lv_obj_set_style_bg_color(s_wot_btn_wifi, lv_color_hex(0x11151C), 0);
    lv_obj_set_style_border_color(s_wot_btn_wifi, lv_color_hex(0x444B58), 0);
    lv_obj_set_style_border_width(s_wot_btn_wifi, 1, 0);
    lv_obj_add_event_cb(s_wot_btn_wifi, wot_btn_wifi_cb, LV_EVENT_CLICKED, NULL);

    s_wot_lbl_wifi = lv_label_create(s_wot_btn_wifi);
    lv_label_set_text(s_wot_lbl_wifi, "Wi-Fi");
    lv_obj_set_style_text_font(s_wot_lbl_wifi, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(s_wot_lbl_wifi, lv_color_hex(0xC8D0DC), 0);
    lv_obj_center(s_wot_lbl_wifi);

    s_wot_lbl_file = lv_label_create(top);
    lv_label_set_text(s_wot_lbl_file, "SD READY");
    lv_obj_set_style_text_font(s_wot_lbl_file, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(s_wot_lbl_file, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(s_wot_lbl_file, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(220), 0);

    /* ---- LEFT COLUMN (x: 0..296, y: 56..480) ---- */
    lv_obj_t *left = lv_obj_create(s_tile_wot);
    lv_obj_remove_style_all(left);
    lv_obj_set_pos(left, 0, UI_SCALE_Y(56));
    lv_obj_set_size(left, UI_SCALE_X(296), UI_SCALE_Y(424));
    lv_obj_set_style_bg_color(left, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(left, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(left, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(left, 1, 0);
    lv_obj_set_style_border_side(left, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_scrollable(left, false);

    /* RPM Box (y: 0..150) */
    lv_obj_t *rpm_box = lv_obj_create(left);
    lv_obj_remove_style_all(rpm_box);
    lv_obj_set_pos(rpm_box, 0, 0);
    lv_obj_set_size(rpm_box, UI_SCALE_X(295), UI_SCALE_Y(150));
    lv_obj_set_style_border_color(rpm_box, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(rpm_box, 1, 0);
    lv_obj_set_style_border_side(rpm_box, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(rpm_box, false);

    lv_obj_t *lbl_rpm_t = lv_label_create(rpm_box);
    lv_label_set_text(lbl_rpm_t, "ENGINE RPM");
    lv_obj_set_style_text_font(lbl_rpm_t, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_rpm_t, lv_color_hex(0xB8C0CC), 0);
    lv_obj_align(lbl_rpm_t, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(8));

    s_wot_lbl_rpm = lv_label_create(rpm_box);
    lv_label_set_text(s_wot_lbl_rpm, "0");
    lv_obj_set_style_text_font(s_wot_lbl_rpm, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(s_wot_lbl_rpm, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(s_wot_lbl_rpm, LV_ALIGN_CENTER, 0, -UI_SCALE_Y(6));

    s_wot_bar_rpm = lv_bar_create(rpm_box);
    lv_obj_set_size(s_wot_bar_rpm, UI_SCALE_X(260), UI_SCALE_Y(14));
    lv_obj_align(s_wot_bar_rpm, LV_ALIGN_BOTTOM_MID, 0, -UI_SCALE_Y(24));
    lv_bar_set_range(s_wot_bar_rpm, 0, 8000);
    lv_obj_set_style_radius(s_wot_bar_rpm, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(s_wot_bar_rpm, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_wot_bar_rpm, lv_color_hex(0x161616), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_wot_bar_rpm, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_wot_bar_rpm, lv_color_hex(0x333333), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_wot_bar_rpm, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_wot_bar_rpm, lv_color_hex(0x00D4FF), LV_PART_INDICATOR);

    lv_obj_t *lbl_rpm_sc = lv_label_create(rpm_box);
    lv_label_set_text(lbl_rpm_sc, "0         3000        6000        8000");
    lv_obj_set_style_text_font(lbl_rpm_sc, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(lbl_rpm_sc, lv_color_hex(0x666666), 0);
    lv_obj_align(lbl_rpm_sc, LV_ALIGN_BOTTOM_MID, 0, -UI_SCALE_Y(5));

    /* TPS Box (x: 0..188, y: 150..264) */
    lv_obj_t *tps_box = lv_obj_create(left);
    lv_obj_remove_style_all(tps_box);
    lv_obj_set_pos(tps_box, 0, UI_SCALE_Y(150));
    lv_obj_set_size(tps_box, UI_SCALE_X(188), UI_SCALE_Y(114));
    lv_obj_set_style_border_color(tps_box, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(tps_box, 1, 0);
    lv_obj_set_style_border_side(tps_box, (lv_border_side_t)(LV_BORDER_SIDE_RIGHT | LV_BORDER_SIDE_BOTTOM), 0);
    lv_obj_set_scrollable(tps_box, false);

    lv_obj_t *lbl_tps_t = lv_label_create(tps_box);
    lv_label_set_text(lbl_tps_t, "THROTTLE (TPS)");
    lv_obj_set_style_text_font(lbl_tps_t, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_tps_t, lv_color_hex(0xB8C0CC), 0);
    lv_obj_align(lbl_tps_t, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(8));

    s_wot_lbl_tps = lv_label_create(tps_box);
    lv_label_set_text(s_wot_lbl_tps, "0.0%");
    lv_obj_set_style_text_font(s_wot_lbl_tps, GT86_FONT_32, 0);
    lv_obj_set_style_text_color(s_wot_lbl_tps, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(s_wot_lbl_tps, LV_ALIGN_CENTER, 0, UI_SCALE_Y(2));

    s_wot_bar_tps = lv_bar_create(tps_box);
    lv_obj_set_size(s_wot_bar_tps, UI_SCALE_X(154), UI_SCALE_Y(10));
    lv_obj_align(s_wot_bar_tps, LV_ALIGN_BOTTOM_MID, 0, -UI_SCALE_Y(14));
    lv_bar_set_range(s_wot_bar_tps, 0, 100);
    lv_obj_set_style_radius(s_wot_bar_tps, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(s_wot_bar_tps, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_wot_bar_tps, lv_color_hex(0x161616), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_wot_bar_tps, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_wot_bar_tps, lv_color_hex(0x00E676), LV_PART_INDICATOR);

    /* GEAR Box (x: 188..295, y: 150..264) */
    lv_obj_t *gear_box = lv_obj_create(left);
    lv_obj_remove_style_all(gear_box);
    lv_obj_set_pos(gear_box, UI_SCALE_X(188), UI_SCALE_Y(150));
    lv_obj_set_size(gear_box, UI_SCALE_X(107), UI_SCALE_Y(114));
    lv_obj_set_style_border_color(gear_box, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(gear_box, 1, 0);
    lv_obj_set_style_border_side(gear_box, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(gear_box, false);

    lv_obj_t *lbl_g_t = lv_label_create(gear_box);
    lv_label_set_text(lbl_g_t, "GEAR");
    lv_obj_set_style_text_font(lbl_g_t, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_g_t, lv_color_hex(0xB8C0CC), 0);
    lv_obj_align(lbl_g_t, LV_ALIGN_TOP_MID, 0, UI_SCALE_Y(8));

    s_wot_lbl_gear = lv_label_create(gear_box);
    lv_label_set_text(s_wot_lbl_gear, "N");
    lv_obj_set_style_text_font(s_wot_lbl_gear, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(s_wot_lbl_gear, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(s_wot_lbl_gear, LV_ALIGN_CENTER, 0, UI_SCALE_Y(10));

    /* Virtual Dyno Box: EST. WHP & EST. TRQ (y: 264..358, tap to reset PK) */
    lv_obj_t *dyno_box = lv_obj_create(left);
    lv_obj_remove_style_all(dyno_box);
    lv_obj_set_pos(dyno_box, 0, UI_SCALE_Y(264));
    lv_obj_set_size(dyno_box, UI_SCALE_X(295), UI_SCALE_Y(94));
    lv_obj_set_style_bg_color(dyno_box, lv_color_hex(0x05080D), 0);
    lv_obj_set_style_bg_opa(dyno_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(dyno_box, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(dyno_box, 1, 0);
    lv_obj_set_style_border_side(dyno_box, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scrollable(dyno_box, false);
    lv_obj_set_clickable(dyno_box, true);
    lv_obj_add_event_cb(dyno_box, wot_dyno_reset_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *whp_half = lv_obj_create(dyno_box);
    lv_obj_remove_style_all(whp_half);
    lv_obj_set_pos(whp_half, 0, 0);
    lv_obj_set_size(whp_half, UI_SCALE_X(147), UI_SCALE_Y(93));
    lv_obj_set_style_border_color(whp_half, lv_color_hex(0x222832), 0);
    lv_obj_set_style_border_width(whp_half, 1, 0);
    lv_obj_set_style_border_side(whp_half, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_scrollable(whp_half, false);
    lv_obj_set_clickable(whp_half, false);

    lv_obj_t *lbl_whp_t = lv_label_create(whp_half);
    lv_label_set_text(lbl_whp_t, "EST. WHP");
    lv_obj_set_style_text_font(lbl_whp_t, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(lbl_whp_t, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(lbl_whp_t, LV_ALIGN_TOP_LEFT, UI_SCALE_X(10), UI_SCALE_Y(8));

    lv_obj_t *lbl_whp_u = lv_label_create(whp_half);
    lv_label_set_text(lbl_whp_u, "hp");
    lv_obj_set_style_text_font(lbl_whp_u, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(lbl_whp_u, lv_color_hex(0x7A828E), 0);
    lv_obj_align(lbl_whp_u, LV_ALIGN_TOP_RIGHT, -UI_SCALE_X(10), UI_SCALE_Y(8));

    s_wot_lbl_whp = lv_label_create(whp_half);
    lv_label_set_text(s_wot_lbl_whp, "0");
    lv_obj_set_style_text_font(s_wot_lbl_whp, GT86_FONT_28, 0);
    lv_obj_set_style_text_color(s_wot_lbl_whp, lv_color_hex(0x00D4FF), 0);
    lv_obj_align(s_wot_lbl_whp, LV_ALIGN_CENTER, 0, UI_SCALE_Y(1));

    s_wot_lbl_whp_pk = lv_label_create(whp_half);
    lv_label_set_text(s_wot_lbl_whp_pk, "PK 0 hp");
    lv_obj_set_style_text_font(s_wot_lbl_whp_pk, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(s_wot_lbl_whp_pk, lv_color_hex(0x9BA3AE), 0);
    lv_obj_align(s_wot_lbl_whp_pk, LV_ALIGN_BOTTOM_MID, 0, -UI_SCALE_Y(6));

    lv_obj_t *trq_half = lv_obj_create(dyno_box);
    lv_obj_remove_style_all(trq_half);
    lv_obj_set_pos(trq_half, UI_SCALE_X(147), 0);
    lv_obj_set_size(trq_half, UI_SCALE_X(148), UI_SCALE_Y(93));
    lv_obj_set_scrollable(trq_half, false);
    lv_obj_set_clickable(trq_half, false);

    lv_obj_t *lbl_trq_t = lv_label_create(trq_half);
    lv_label_set_text(lbl_trq_t, "EST. TRQ");
    lv_obj_set_style_text_font(lbl_trq_t, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(lbl_trq_t, lv_color_hex(0xFFB800), 0);
    lv_obj_align(lbl_trq_t, LV_ALIGN_TOP_LEFT, UI_SCALE_X(10), UI_SCALE_Y(8));

    lv_obj_t *lbl_trq_u = lv_label_create(trq_half);
    lv_label_set_text(lbl_trq_u, "kg.m");
    lv_obj_set_style_text_font(lbl_trq_u, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(lbl_trq_u, lv_color_hex(0x7A828E), 0);
    lv_obj_align(lbl_trq_u, LV_ALIGN_TOP_RIGHT, -UI_SCALE_X(10), UI_SCALE_Y(8));

    s_wot_lbl_trq = lv_label_create(trq_half);
    lv_label_set_text(s_wot_lbl_trq, "0.0");
    lv_obj_set_style_text_font(s_wot_lbl_trq, GT86_FONT_28, 0);
    lv_obj_set_style_text_color(s_wot_lbl_trq, lv_color_hex(0xFFB800), 0);
    lv_obj_align(s_wot_lbl_trq, LV_ALIGN_CENTER, 0, UI_SCALE_Y(1));

    s_wot_lbl_trq_pk = lv_label_create(trq_half);
    lv_label_set_text(s_wot_lbl_trq_pk, "PK 0.0 kg.m");
    lv_obj_set_style_text_font(s_wot_lbl_trq_pk, GT86_FONT_12, 0);
    lv_obj_set_style_text_color(s_wot_lbl_trq_pk, lv_color_hex(0x9BA3AE), 0);
    lv_obj_align(s_wot_lbl_trq_pk, LV_ALIGN_BOTTOM_MID, 0, -UI_SCALE_Y(6));

    /* Bottom Control Box (y: 358..424) */
    lv_obj_t *bot = lv_obj_create(left);
    lv_obj_remove_style_all(bot);
    lv_obj_set_pos(bot, 0, UI_SCALE_Y(358));
    lv_obj_set_size(bot, UI_SCALE_X(295), UI_SCALE_Y(66));
    lv_obj_set_scrollable(bot, false);

    s_wot_btn_rec = lv_button_create(bot);
    lv_obj_set_size(s_wot_btn_rec, UI_SCALE_X(172), UI_SCALE_Y(46));
    lv_obj_align(s_wot_btn_rec, LV_ALIGN_LEFT_MID, UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(s_wot_btn_rec, 4, 0);
    lv_obj_set_style_bg_color(s_wot_btn_rec, lv_color_hex(0x0A1F2A), 0);
    lv_obj_set_style_border_color(s_wot_btn_rec, lv_color_hex(0x00D4FF), 0);
    lv_obj_set_style_border_width(s_wot_btn_rec, 2, 0);
    lv_obj_add_event_cb(s_wot_btn_rec, wot_btn_rec_cb, LV_EVENT_CLICKED, NULL);

    s_wot_lbl_rec = lv_label_create(s_wot_btn_rec);
    lv_label_set_text(s_wot_lbl_rec, "MANUAL REC");
    lv_obj_set_style_text_font(s_wot_lbl_rec, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(s_wot_lbl_rec, lv_color_hex(0x00D4FF), 0);
    lv_obj_center(s_wot_lbl_rec);

    lv_obj_t *btn_main = lv_button_create(bot);
    lv_obj_set_size(btn_main, UI_SCALE_X(88), UI_SCALE_Y(46));
    lv_obj_align(btn_main, LV_ALIGN_RIGHT_MID, -UI_SCALE_X(14), 0);
    lv_obj_set_style_radius(btn_main, 4, 0);
    lv_obj_set_style_bg_color(btn_main, lv_color_hex(0x111111), 0);
    lv_obj_set_style_border_color(btn_main, lv_color_hex(0x444444), 0);
    lv_obj_set_style_border_width(btn_main, 1, 0);
    lv_obj_add_event_cb(btn_main, wot_btn_main_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_m = lv_label_create(btn_main);
    lv_label_set_text(lbl_m, "^ MAIN");
    lv_obj_set_style_text_font(lbl_m, GT86_FONT_14, 0);
    lv_obj_set_style_text_color(lbl_m, lv_color_hex(0xC8D0DC), 0);
    lv_obj_center(lbl_m);

    /* ---- RIGHT 3x4 TELEMETRY GRID (x: 296..800, y: 56..480) ---- */
    const int32_t gx0 = 296;
    const int32_t gw  = 168;
    const int32_t gh  = 106;
    const int32_t gy0 = 56;

    /* Col 0: Knock/IAM & Engine Temps */
    s_wot_lbl_iam    = wot_create_grid_cell(s_tile_wot, gx0,          gy0 + 0 * gh, gw, gh, "IAM",          "",      lv_color_hex(0x00E676));
    s_wot_lbl_kcorr  = wot_create_grid_cell(s_tile_wot, gx0,          gy0 + 1 * gh, gw, gh, "KNOCK CORR",   "deg",   lv_color_hex(0x00E676));
    s_wot_lbl_oilt   = wot_create_grid_cell(s_tile_wot, gx0,          gy0 + 2 * gh, gw, gh, "OIL TEMP",     "C",     lv_color_hex(0xFFFFFF));
    s_wot_lbl_watert = wot_create_grid_cell(s_tile_wot, gx0,          gy0 + 3 * gh, gw, gh, "WATER TEMP",   "C",     lv_color_hex(0xFFFFFF));

    /* Col 1: Airflow, Commanded AFR, FLKC, IAT */
    s_wot_lbl_maf    = wot_create_grid_cell(s_tile_wot, gx0 + gw,     gy0 + 0 * gh, gw, gh, "MAF ACTUAL",   "g/s",   lv_color_hex(0xFFFFFF));
    s_wot_lbl_cafr   = wot_create_grid_cell(s_tile_wot, gx0 + gw,     gy0 + 1 * gh, gw, gh, "CMD AFR",      "AFR",   lv_color_hex(0xFFFFFF));
    s_wot_lbl_flkc   = wot_create_grid_cell(s_tile_wot, gx0 + gw,     gy0 + 2 * gh, gw, gh, "FLKC",         "deg",   lv_color_hex(0x00E676));
    s_wot_lbl_iat    = wot_create_grid_cell(s_tile_wot, gx0 + gw,     gy0 + 3 * gh, gw, gh, "INTAKE AIR",   "C",     lv_color_hex(0xFFFFFF));

    /* Col 2: MAF Voltage, Actual AFR, FBKC, Ignition Advance */
    s_wot_lbl_mafv   = wot_create_grid_cell(s_tile_wot, gx0 + 2 * gw, gy0 + 0 * gh, gw, gh, "MAF VOLTAGE",  "V",     lv_color_hex(0x00D4FF));
    s_wot_lbl_rafr   = wot_create_grid_cell(s_tile_wot, gx0 + 2 * gw, gy0 + 1 * gh, gw, gh, "ACTUAL AFR",   "AFR",   lv_color_hex(0x00E676));
    s_wot_lbl_fbkc   = wot_create_grid_cell(s_tile_wot, gx0 + 2 * gw, gy0 + 2 * gh, gw, gh, "FBKC",         "deg",   lv_color_hex(0x00E676));
    s_wot_lbl_ign    = wot_create_grid_cell(s_tile_wot, gx0 + 2 * gw, gy0 + 3 * gh, gw, gh, "IGNITION ADV", "deg",   lv_color_hex(0xFFFFFF));

    /* Pre-create CSV Log Manager overlay at boot (avoid lazy widget allocation inside click CB) */
    create_wot_logs_overlay_43();
}

static void render_wot_tile_43(const gt86_telemetry_43_t *data)
{
    if (!data || !s_tile_wot) return;

    char buf[64];
    bool force = !s_wot_has_prev;
    const gt86_telemetry_43_t *p = &s_wot_prev_data;

    /* 0. Smooth 30 fps (33 ms) RPM & TPS Bars */
    if (s_wot_bar_rpm && (force || data->rpm != s_wot_prev_bar_rpm)) {
        int32_t rv = (data->rpm > 8000U) ? 8000 : (int32_t)data->rpm;
        lv_bar_set_value(s_wot_bar_rpm, rv, LV_ANIM_OFF);
        uint8_t rz_c = (data->rpm >= 7000U) ? 2U : (data->rpm >= 5500U) ? 1U : 0U;
        uint8_t rz_p = (s_wot_prev_bar_rpm != 0xFFFFU && s_wot_prev_bar_rpm >= 7000U) ? 2U
                     : (s_wot_prev_bar_rpm != 0xFFFFU && s_wot_prev_bar_rpm >= 5500U) ? 1U : 0U;
        if (force || s_wot_prev_bar_rpm == 0xFFFFU || rz_c != rz_p) {
            lv_color_t rc = (rz_c == 2U) ? lv_color_hex(0xFF2244)
                          : (rz_c == 1U) ? lv_color_hex(0xFFB800)
                          : lv_color_hex(0x00D4FF);
            lv_obj_set_style_bg_color(s_wot_bar_rpm, rc, LV_PART_INDICATOR);
        }
        s_wot_prev_bar_rpm = data->rpm;
    }
    {
        int32_t tv_c = (int32_t)(data->throttle_pct + 0.5f);
        if (tv_c < 0) tv_c = 0;
        if (tv_c > 100) tv_c = 100;
        if (s_wot_bar_tps && (force || tv_c != s_wot_prev_bar_tps)) {
            lv_bar_set_value(s_wot_bar_tps, tv_c, LV_ANIM_OFF);
            s_wot_prev_bar_tps = tv_c;
        }
    }

    /* Throttle WOT numeric text labels to 15 Hz (66 ms) while keeping RPM/TPS bars at 30 fps (33 ms) */
    {
        uint32_t now_txt = lv_tick_get();
        if (!force && s_text_tick_valid && ((uint32_t)(now_txt - s_last_text_tick) < 66U)) {
            s_last_render_tick = now_txt;
            s_last_render_tick_valid = true;
            return;
        }
        s_last_text_tick = now_txt;
        s_text_tick_valid = true;
    }

    /* 1. Status badge, timer & button state (diff-guarded) */
    int32_t post10_c = (int32_t)(data->wot_post_remain_s * 10.0f + 0.5f);
    int32_t post10_p = (int32_t)(p->wot_post_remain_s * 10.0f + 0.5f);
    if (s_wot_badge && s_wot_lbl_status &&
        (force || data->wot_state != p->wot_state || data->wot_auto_en != p->wot_auto_en ||
         (data->wot_state == 3 && post10_c != post10_p))) {
        if (data->wot_state == 2) { /* REC */
            lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0xFF2244), 0);
            lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0xFF2244), 0);
            lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0xFFFFFF), 0);
            lv_label_set_text(s_wot_lbl_status, "REC * WOT");
        } else if (data->wot_state == 3) { /* POST +3s */
            lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0xFFB800), 0);
            lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0xFFB800), 0);
            lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0x000000), 0);
            snprintf(buf, sizeof(buf), "POST +%.1fs", data->wot_post_remain_s);
            lv_label_set_text(s_wot_lbl_status, buf);
        } else if (data->wot_state == 4) { /* SAVING */
            lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0x0088AA), 0);
            lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0xFFFFFF), 0);
            lv_label_set_text(s_wot_lbl_status, "SAVING...");
        } else if (data->wot_state == 5) { /* SAVED */
            lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0x00B85C), 0);
            lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0x00E676), 0);
            lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0x000000), 0);
            lv_label_set_text(s_wot_lbl_status, "SAVED OK");
        } else if (!data->wot_auto_en) { /* MONITOR (AUTO OFF) */
            lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0x141923), 0);
            lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0x64748B), 0);
            lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0xCBD5E1), 0);
            lv_label_set_text(s_wot_lbl_status, "MONITOR");
        } else { /* ARMED */
            lv_obj_set_style_bg_color(s_wot_badge, lv_color_hex(0x162230), 0);
            lv_obj_set_style_border_color(s_wot_badge, lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_text_color(s_wot_lbl_status, lv_color_hex(0x00D4FF), 0);
            lv_label_set_text(s_wot_lbl_status, "ARMED");
        }
    }

    if (s_wot_btn_auto && s_wot_lbl_auto && (force || data->wot_auto_en != p->wot_auto_en)) {
        if (data->wot_auto_en) {
            lv_obj_set_style_bg_color(s_wot_btn_auto, lv_color_hex(0x082B1C), 0);
            lv_obj_set_style_border_color(s_wot_btn_auto, lv_color_hex(0x00E676), 0);
            lv_obj_set_style_text_color(s_wot_lbl_auto, lv_color_hex(0x00E676), 0);
            lv_label_set_text(s_wot_lbl_auto, "AUTO: ON");
        } else {
            lv_obj_set_style_bg_color(s_wot_btn_auto, lv_color_hex(0x161B24), 0);
            lv_obj_set_style_border_color(s_wot_btn_auto, lv_color_hex(0x555E6E), 0);
            lv_obj_set_style_text_color(s_wot_lbl_auto, lv_color_hex(0x94A3B8), 0);
            lv_label_set_text(s_wot_lbl_auto, "AUTO: OFF");
        }
    }

    int32_t elap10_c = (int32_t)(data->wot_elapsed_s * 10.0f + 0.5f);
    int32_t elap10_p = (int32_t)(p->wot_elapsed_s * 10.0f + 0.5f);
    if (s_wot_lbl_timer && (force || elap10_c != elap10_p)) {
        snprintf(buf, sizeof(buf), "%04.1f s", data->wot_elapsed_s);
        lv_label_set_text(s_wot_lbl_timer, buf);
    }

    if (s_wot_lbl_cond &&
        (force || data->wot_wifi_active != p->wot_wifi_active ||
         strncmp(data->wot_status_msg, p->wot_status_msg, sizeof(p->wot_status_msg)) != 0)) {
        if (data->wot_wifi_active) {
            lv_label_set_text(s_wot_lbl_cond, data->wot_status_msg[0] ? data->wot_status_msg : "AP: GT86_LOGGER / 192.168.4.1");
            lv_obj_set_style_text_color(s_wot_lbl_cond, lv_color_hex(0x00E676), 0);
        } else {
            lv_label_set_text(s_wot_lbl_cond, data->wot_status_msg[0] ? data->wot_status_msg : "");
            lv_obj_set_style_text_color(s_wot_lbl_cond, lv_color_hex(0x8E97A4), 0);
        }
    }

    if (s_wot_lbl_file &&
        (force || data->wot_sd_mounted != p->wot_sd_mounted ||
         strncmp(data->wot_filename, p->wot_filename, sizeof(p->wot_filename)) != 0)) {
        if (data->wot_filename[0] && strcmp(data->wot_filename, "--") != 0) {
            lv_label_set_text(s_wot_lbl_file, data->wot_filename);
        } else {
            lv_label_set_text(s_wot_lbl_file, data->wot_sd_mounted ? "SD READY" : "FLASH READY");
        }
    }

    if (s_wot_lbl_logs && (force || data->wot_log_count != p->wot_log_count)) {
        snprintf(buf, sizeof(buf), "LOGS (%lu)", (unsigned long)data->wot_log_count);
        lv_label_set_text(s_wot_lbl_logs, buf);
    }

    if (s_wot_btn_wifi && s_wot_lbl_wifi && (force || data->wot_wifi_active != p->wot_wifi_active)) {
        if (data->wot_wifi_active) {
            lv_obj_set_style_bg_color(s_wot_btn_wifi, lv_color_hex(0x082B1C), 0);
            lv_obj_set_style_border_color(s_wot_btn_wifi, lv_color_hex(0x00E676), 0);
            lv_obj_set_style_text_color(s_wot_lbl_wifi, lv_color_hex(0x00E676), 0);
            lv_label_set_text(s_wot_lbl_wifi, "Wi-Fi ON");
        } else {
            lv_obj_set_style_bg_color(s_wot_btn_wifi, lv_color_hex(0x11151C), 0);
            lv_obj_set_style_border_color(s_wot_btn_wifi, lv_color_hex(0x444B58), 0);
            lv_obj_set_style_text_color(s_wot_lbl_wifi, lv_color_hex(0xC8D0DC), 0);
            lv_label_set_text(s_wot_lbl_wifi, "Wi-Fi");
        }
    }

    bool rec_c = (data->wot_state == 2 || data->wot_state == 3);
    bool rec_p = (p->wot_state == 2 || p->wot_state == 3);
    if (s_wot_btn_rec && s_wot_lbl_rec && (force || rec_c != rec_p)) {
        if (rec_c) {
            lv_obj_set_style_bg_color(s_wot_btn_rec, lv_color_hex(0x2A0A10), 0);
            lv_obj_set_style_border_color(s_wot_btn_rec, lv_color_hex(0xFF2244), 0);
            lv_obj_set_style_text_color(s_wot_lbl_rec, lv_color_hex(0xFF2244), 0);
            lv_label_set_text(s_wot_lbl_rec, "STOP REC");
        } else {
            lv_obj_set_style_bg_color(s_wot_btn_rec, lv_color_hex(0x0A1F2A), 0);
            lv_obj_set_style_border_color(s_wot_btn_rec, lv_color_hex(0x00D4FF), 0);
            lv_obj_set_style_text_color(s_wot_lbl_rec, lv_color_hex(0x00D4FF), 0);
            lv_label_set_text(s_wot_lbl_rec, "MANUAL REC");
        }
    }

    /* 2. Left Column: RPM, TPS, GEAR, PEAKS text (15 Hz, diff-guarded) */
    if (s_wot_lbl_rpm && (force || data->rpm != p->rpm)) {
        snprintf(buf, sizeof(buf), "%u", (unsigned)data->rpm);
        lv_label_set_text(s_wot_lbl_rpm, buf);
    }
    int32_t tps10_c = (int32_t)(data->throttle_pct * 10.0f + 0.5f);
    int32_t tps10_p = (int32_t)(p->throttle_pct * 10.0f + 0.5f);
    if (s_wot_lbl_tps && (force || tps10_c != tps10_p)) {
        snprintf(buf, sizeof(buf), "%.1f%%", data->throttle_pct);
        lv_label_set_text(s_wot_lbl_tps, buf);
        bool hi_c = (data->throttle_pct >= 85.0f);
        bool hi_p = (p->throttle_pct >= 85.0f);
        if (force || hi_c != hi_p) {
            lv_obj_set_style_text_color(s_wot_lbl_tps, hi_c ? lv_color_hex(0x00E676) : lv_color_hex(0xFFFFFF), 0);
        }
    }
    if (s_wot_lbl_gear && (force || data->gear != p->gear)) {
        if (data->gear >= 1U && data->gear <= 6U) {
            snprintf(buf, sizeof(buf), "%u", (unsigned)data->gear);
        } else if (data->gear == 7U) {
            snprintf(buf, sizeof(buf), "R");
        } else {
            snprintf(buf, sizeof(buf), "N");
        }
        lv_label_set_text(s_wot_lbl_gear, buf);
    }
    /* 2b. Live Virtual Dyno Estimation (Method A: MAF-based WHP & TRQ, 15 Hz diff-guarded) */
    {
        float est_whp = (data->maf_gps > 0.0f) ? (data->maf_gps * 1.0f) : 0.0f;
        float est_trq = (data->rpm >= 800U && est_whp > 0.0f) ? ((est_whp * 716.2f) / (float)data->rpm) : 0.0f;
        if (est_whp > s_wot_peak_whp) s_wot_peak_whp = est_whp;
        if (est_trq > s_wot_peak_trq) s_wot_peak_trq = est_trq;

        int32_t whp_i    = (int32_t)(est_whp + 0.5f);
        int32_t trq10_i  = (int32_t)(est_trq * 10.0f + 0.5f);
        int32_t pk_whp_i = (int32_t)(s_wot_peak_whp + 0.5f);
        int32_t pk_trq10 = (int32_t)(s_wot_peak_trq * 10.0f + 0.5f);

        if (s_wot_lbl_whp && (force || whp_i != s_wot_prev_whp)) {
            snprintf(buf, sizeof(buf), "%ld", (long)whp_i);
            lv_label_set_text(s_wot_lbl_whp, buf);
            s_wot_prev_whp = whp_i;
        }
        if (s_wot_lbl_whp_pk && (force || pk_whp_i != s_wot_prev_pk_whp)) {
            snprintf(buf, sizeof(buf), "PK %ld hp", (long)pk_whp_i);
            lv_label_set_text(s_wot_lbl_whp_pk, buf);
            s_wot_prev_pk_whp = pk_whp_i;
        }
        if (s_wot_lbl_trq && (force || trq10_i != s_wot_prev_trq10)) {
            snprintf(buf, sizeof(buf), "%.1f", (float)trq10_i * 0.1f);
            lv_label_set_text(s_wot_lbl_trq, buf);
            s_wot_prev_trq10 = trq10_i;
        }
        if (s_wot_lbl_trq_pk && (force || pk_trq10 != s_wot_prev_pk_trq10)) {
            snprintf(buf, sizeof(buf), "PK %.1f kg.m", (float)pk_trq10 * 0.1f);
            lv_label_set_text(s_wot_lbl_trq_pk, buf);
            s_wot_prev_pk_trq10 = pk_trq10;
        }
    }

    /* 3. Right 3x4 Telemetry Grid (diff-guarded) */
    int32_t iam100_c = (int32_t)(data->iam * 100.0f + (data->iam >= 0.0f ? 0.5f : -0.5f));
    int32_t iam100_p = (int32_t)(p->iam * 100.0f + (p->iam >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_iam && (force || data->iam_valid != p->iam_valid || iam100_c != iam100_p)) {
        if (data->iam_valid) {
            snprintf(buf, sizeof(buf), "%.2f", data->iam);
            lv_color_t c = (data->iam < 0.75f) ? lv_color_hex(0xFF2244)
                         : (data->iam < 0.99f) ? lv_color_hex(0xFFB800)
                         : lv_color_hex(0x00E676);
            lv_obj_set_style_text_color(s_wot_lbl_iam, c, 0);
        } else {
            snprintf(buf, sizeof(buf), "--.-");
            lv_obj_set_style_text_color(s_wot_lbl_iam, lv_color_hex(0x888888), 0);
        }
        lv_label_set_text(s_wot_lbl_iam, buf);
    }
    int32_t kcorr100_c = (int32_t)(data->knock_corr_deg * 100.0f + (data->knock_corr_deg >= 0.0f ? 0.5f : -0.5f));
    int32_t kcorr100_p = (int32_t)(p->knock_corr_deg * 100.0f + (p->knock_corr_deg >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_kcorr && (force || data->knock_corr_valid != p->knock_corr_valid || kcorr100_c != kcorr100_p)) {
        if (data->knock_corr_valid) {
            snprintf(buf, sizeof(buf), "%.2f", data->knock_corr_deg);
            lv_color_t c = (data->knock_corr_deg <= -2.0f) ? lv_color_hex(0xFF2244)
                         : (data->knock_corr_deg < -0.1f)  ? lv_color_hex(0xFFB800)
                         : lv_color_hex(0x00E676);
            lv_obj_set_style_text_color(s_wot_lbl_kcorr, c, 0);
        } else {
            snprintf(buf, sizeof(buf), "--.-");
            lv_obj_set_style_text_color(s_wot_lbl_kcorr, lv_color_hex(0x888888), 0);
        }
        lv_label_set_text(s_wot_lbl_kcorr, buf);
    }
    int32_t oilt10_c = (int32_t)(data->oil_temp * 10.0f + (data->oil_temp >= 0.0f ? 0.5f : -0.5f));
    int32_t oilt10_p = (int32_t)(p->oil_temp * 10.0f + (p->oil_temp >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_oilt && (force || oilt10_c != oilt10_p)) {
        snprintf(buf, sizeof(buf), "%.1f", data->oil_temp);
        lv_color_t c = (data->oil_temp >= (float)s_thresholds.oil_danger_c) ? lv_color_hex(0xFF2244)
                     : (data->oil_temp >= (float)s_thresholds.oil_warn_c)   ? lv_color_hex(0xFFB800)
                     : lv_color_hex(0xFFFFFF);
        lv_obj_set_style_text_color(s_wot_lbl_oilt, c, 0);
        lv_label_set_text(s_wot_lbl_oilt, buf);
    }
    int32_t wat10_c = (int32_t)(data->water_temp * 10.0f + (data->water_temp >= 0.0f ? 0.5f : -0.5f));
    int32_t wat10_p = (int32_t)(p->water_temp * 10.0f + (p->water_temp >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_watert && (force || wat10_c != wat10_p)) {
        snprintf(buf, sizeof(buf), "%.1f", data->water_temp);
        lv_color_t c = (data->water_temp >= (float)s_thresholds.water_danger_c) ? lv_color_hex(0xFF2244)
                     : (data->water_temp >= (float)s_thresholds.water_warn_c)   ? lv_color_hex(0xFFB800)
                     : lv_color_hex(0xFFFFFF);
        lv_obj_set_style_text_color(s_wot_lbl_watert, c, 0);
        lv_label_set_text(s_wot_lbl_watert, buf);
    }
    int32_t maf10_c  = (int32_t)(data->maf_gps * 10.0f + 0.5f);
    int32_t maf10_p  = (int32_t)(p->maf_gps * 10.0f + 0.5f);
    if (s_wot_lbl_maf && (force || maf10_c != maf10_p)) {
        snprintf(buf, sizeof(buf), "%.1f", data->maf_gps);
        lv_label_set_text(s_wot_lbl_maf, buf);
    }
    int32_t mafv100_c = (int32_t)(data->maf_voltage * 100.0f + 0.5f);
    int32_t mafv100_p = (int32_t)(p->maf_voltage * 100.0f + 0.5f);
    if (s_wot_lbl_mafv && (force || data->maf_volt_valid != p->maf_volt_valid || mafv100_c != mafv100_p)) {
        if (data->maf_volt_valid) {
            snprintf(buf, sizeof(buf), "%.2f", data->maf_voltage);
            lv_obj_set_style_text_color(s_wot_lbl_mafv, lv_color_hex(0x00D4FF), 0);
        } else {
            snprintf(buf, sizeof(buf), "--.-");
            lv_obj_set_style_text_color(s_wot_lbl_mafv, lv_color_hex(0x888888), 0);
        }
        lv_label_set_text(s_wot_lbl_mafv, buf);
    }
    int32_t cafr100_c = (int32_t)(data->c_afr * 100.0f + 0.5f);
    int32_t cafr100_p = (int32_t)(p->c_afr * 100.0f + 0.5f);
    if (s_wot_lbl_cafr && (force || cafr100_c != cafr100_p)) {
        if (data->c_afr > 1.0f) snprintf(buf, sizeof(buf), "%.2f", data->c_afr);
        else snprintf(buf, sizeof(buf), "--.-");
        lv_label_set_text(s_wot_lbl_cafr, buf);
    }
    int32_t rafr100_c = (int32_t)(data->r_afr * 100.0f + 0.5f);
    int32_t rafr100_p = (int32_t)(p->r_afr * 100.0f + 0.5f);
    if (s_wot_lbl_rafr && (force || rafr100_c != rafr100_p)) {
        if (data->r_afr > 1.0f) snprintf(buf, sizeof(buf), "%.2f", data->r_afr);
        else snprintf(buf, sizeof(buf), "--.-");
        lv_label_set_text(s_wot_lbl_rafr, buf);
    }
    int32_t flkc100_c = (int32_t)(data->flkc_deg * 100.0f + (data->flkc_deg >= 0.0f ? 0.5f : -0.5f));
    int32_t flkc100_p = (int32_t)(p->flkc_deg * 100.0f + (p->flkc_deg >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_flkc && (force || data->flkc_valid != p->flkc_valid || flkc100_c != flkc100_p)) {
        if (data->flkc_valid) {
            snprintf(buf, sizeof(buf), "%.2f", data->flkc_deg);
            lv_color_t c = (data->flkc_deg <= -2.0f) ? lv_color_hex(0xFF2244)
                         : (data->flkc_deg < -0.1f)  ? lv_color_hex(0xFFB800)
                         : lv_color_hex(0x00E676);
            lv_obj_set_style_text_color(s_wot_lbl_flkc, c, 0);
        } else {
            snprintf(buf, sizeof(buf), "--.-");
            lv_obj_set_style_text_color(s_wot_lbl_flkc, lv_color_hex(0x888888), 0);
        }
        lv_label_set_text(s_wot_lbl_flkc, buf);
    }
    int32_t fbkc100_c = (int32_t)(data->fbkc_deg * 100.0f + (data->fbkc_deg >= 0.0f ? 0.5f : -0.5f));
    int32_t fbkc100_p = (int32_t)(p->fbkc_deg * 100.0f + (p->fbkc_deg >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_fbkc && (force || data->fbkc_valid != p->fbkc_valid || fbkc100_c != fbkc100_p)) {
        if (data->fbkc_valid) {
            snprintf(buf, sizeof(buf), "%.2f", data->fbkc_deg);
            lv_color_t c = (data->fbkc_deg <= -2.0f) ? lv_color_hex(0xFF2244)
                         : (data->fbkc_deg < -0.1f)  ? lv_color_hex(0xFFB800)
                         : lv_color_hex(0x00E676);
            lv_obj_set_style_text_color(s_wot_lbl_fbkc, c, 0);
        } else {
            snprintf(buf, sizeof(buf), "--.-");
            lv_obj_set_style_text_color(s_wot_lbl_fbkc, lv_color_hex(0x888888), 0);
        }
        lv_label_set_text(s_wot_lbl_fbkc, buf);
    }
    int32_t iat10_c = (int32_t)(data->intake_temp * 10.0f + (data->intake_temp >= 0.0f ? 0.5f : -0.5f));
    int32_t iat10_p = (int32_t)(p->intake_temp * 10.0f + (p->intake_temp >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_iat && (force || iat10_c != iat10_p)) {
        snprintf(buf, sizeof(buf), "%.1f", data->intake_temp);
        lv_label_set_text(s_wot_lbl_iat, buf);
    }
    int32_t ign10_c = (int32_t)(data->ign_adv_deg * 10.0f + (data->ign_adv_deg >= 0.0f ? 0.5f : -0.5f));
    int32_t ign10_p = (int32_t)(p->ign_adv_deg * 10.0f + (p->ign_adv_deg >= 0.0f ? 0.5f : -0.5f));
    if (s_wot_lbl_ign && (force || ign10_c != ign10_p)) {
        snprintf(buf, sizeof(buf), "%.1f", data->ign_adv_deg);
        lv_label_set_text(s_wot_lbl_ign, buf);
    }

    s_wot_prev_data = *data;
    s_wot_has_prev = true;
    s_last_render_tick = lv_tick_get();
    s_last_render_tick_valid = true;
}

void gt86_ui_43_update(const gt86_telemetry_43_t *data)
{
    if (!data || !s_tileview) return;

    /* Always cache latest telemetry */
    s_cached_telemetry = *data;
    s_has_cached_telemetry = true;

    /* Suppress live rendering while opening ceremony or DTC overlay is active */
    if (s_ceremony_active) {
        return;
    }
    if (s_dtc_overlay && !lv_obj_is_hidden(s_dtc_overlay)) {
        return;
    }
    if (s_wot_logs_overlay && !lv_obj_is_hidden(s_wot_logs_overlay)) {
        wot_logs_update_wifi_ui(data->wot_wifi_active, data->wot_status_msg);
        return;
    }
    if (s_sniffer_overlay && !lv_obj_is_hidden(s_sniffer_overlay)) {
        return;
    }

    /* Skip off-screen gauge widget mutations while viewing Settings/Thresholds/Drivetrain */
    uint8_t active_tile = gt86_ui_43_get_active_tile();
    if (active_tile != GT86_TILE_GAUGES && active_tile != GT86_TILE_TRACK && active_tile != GT86_TILE_WOT) {
        return;
    }

    /* Cooldown after tile transitions so partial telemetry draws don't interleave with 800x480 redraws */
    if (s_tile_switch_cooldown) {
        if (lv_tick_elaps(s_tile_switch_tick) < 100U) {
            return;
        }
        s_tile_switch_cooldown = false;
    }

    /* Cap live gauge UI render loop to 30 fps (33 ms, matching CONFIG_LV_DEF_REFR_PERIOD=33) */
    bool has_prev = (active_tile == GT86_TILE_TRACK) ? s_track_has_prev_rendered
                  : (active_tile == GT86_TILE_WOT)   ? s_wot_has_prev
                  : s_has_prev_rendered;
    if (has_prev && s_last_render_tick_valid && lv_tick_elaps(s_last_render_tick) < 33U) {
        return;
    }

    if (active_tile == GT86_TILE_TRACK) {
        render_track_tile_43(data);
    } else if (active_tile == GT86_TILE_WOT) {
        render_wot_tile_43(data);
    } else {
        render_telemetry_43(data);
    }
}

/* ============================================================================
 * Trip Meter Switching & Reset Implementation
 * ============================================================================ */
void gt86_ui_43_switch_trip(uint8_t trip_idx)
{
    s_active_trip_idx = (trip_idx == 1) ? 1 : 0;
    s_avg_fuel_tick_valid = false;

    if (s_btn_tab_a && s_lbl_tab_a) {
        if (s_active_trip_idx == 0) {
            lv_label_set_text(s_lbl_tab_a, "TRIP A");
            lv_obj_set_style_bg_opa(s_btn_tab_a, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(s_btn_tab_a, COLOR_WARN_NORMAL, 0);
            lv_obj_set_style_border_color(s_btn_tab_a, COLOR_WARN_NORMAL, 0);
            lv_obj_set_style_border_width(s_btn_tab_a, 2, 0);
            lv_obj_set_style_text_color(s_lbl_tab_a, lv_color_hex(0x000000), 0);
        } else {
            lv_label_set_text(s_lbl_tab_a, "TRIP B");
            lv_obj_set_style_bg_opa(s_btn_tab_a, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(s_btn_tab_a, COLOR_WARN_NORMAL, 0);
            lv_obj_set_style_border_width(s_btn_tab_a, 2, 0);
            lv_obj_set_style_text_color(s_lbl_tab_a, COLOR_WARN_NORMAL, 0);
        }
    }

    if (s_lbl_trip_val) {
        char str_buf[32];
        format_val_1dp(str_buf, sizeof(str_buf), s_trip_dist[s_active_trip_idx], NULL);
        lv_label_set_text(s_lbl_trip_val, str_buf);
    }
}

void gt86_ui_43_reset_trip(void)
{
    s_trip_dist[s_active_trip_idx] = 0.0f;
    if (s_lbl_trip_val) {
        lv_label_set_text(s_lbl_trip_val, "0.0");
    }
    if (s_lbl_avg_val) {
        lv_label_set_text(s_lbl_avg_val, "0.0");
    }
    if (s_lbl_inst_val) {
        lv_label_set_text(s_lbl_inst_val, "0.0");
    }
    if (s_callbacks.on_reset_trip) {
        s_callbacks.on_reset_trip();
    }
}

void gt86_ui_43_reset_avg(void)
{
    s_avg_fuel_val = 0.0f;
    s_avg_fuel_tick_valid = false;
    if (s_lbl_avg_val) {
        lv_label_set_text(s_lbl_avg_val, "0.0");
    }
    if (s_callbacks.on_reset_avg) {
        s_callbacks.on_reset_avg();
    }
}

void gt86_ui_43_reset_trip_and_avg(void)
{
    /* Reset UI labels for both Trip & Avg, then invoke backend reset ONCE (avoids double NVS write) */
    s_trip_dist[s_active_trip_idx] = 0.0f;
    s_avg_fuel_val = 0.0f;
    s_avg_fuel_tick_valid = false;
    if (s_lbl_trip_val) lv_label_set_text(s_lbl_trip_val, "0.0");
    if (s_lbl_avg_val) lv_label_set_text(s_lbl_avg_val, "0.0");
    if (s_callbacks.on_reset_trip) {
        s_callbacks.on_reset_trip();
    } else if (s_callbacks.on_reset_avg) {
        s_callbacks.on_reset_avg();
    }
}

void gt86_ui_43_reset_peaks(void)
{
    s_track_peak_g  = 0.0f;
    s_track_top_spd = 0.0f;
    if (s_lbl_track_pk_g) lv_label_set_text(s_lbl_track_pk_g, "PK 0.0");
    if (s_lbl_track_top)  lv_label_set_text(s_lbl_track_top, "0 km/h");
    s_wot_peak_whp      = 0.0f;
    s_wot_peak_trq      = 0.0f;
    s_wot_prev_pk_whp   = -1;
    s_wot_prev_pk_trq10 = -1;
    if (s_wot_lbl_whp_pk) lv_label_set_text(s_wot_lbl_whp_pk, "PK 0 hp");
    if (s_wot_lbl_trq_pk) lv_label_set_text(s_wot_lbl_trq_pk, "PK 0.0 kg.m");
    if (s_callbacks.on_reset_peaks) {
        s_callbacks.on_reset_peaks();
    }
}

/* ============================================================================
 * Tileview Navigation & Settings Management Implementation
 * ============================================================================ */
void gt86_ui_43_set_active_tile(uint8_t tile_index, bool anim)
{
    if (!s_tileview) return;
    uint32_t col = 1;
    uint32_t row = 0; /* Default: Gauges at (1,0) */
    if (tile_index == GT86_TILE_SETTINGS) {
        col = 0;
        row = 0;
    } else if (tile_index == GT86_TILE_THRESHOLDS) {
        col = 0;
        row = 1;
    } else if (tile_index == GT86_TILE_DRIVETRAIN) {
        col = 0;
        row = 2;
    } else if (tile_index == GT86_TILE_VEHICLE_CTRL) {
        col = 0;
        row = 3;
    } else if (tile_index == GT86_TILE_TRACK) {
        col = 2;
        row = 0;
    } else if (tile_index == GT86_TILE_WOT) {
        col = 1;
        row = 1;
    }
    lv_anim_enable_t anim_en = anim ? LV_ANIM_ON : LV_ANIM_OFF;
    lv_tileview_set_tile_by_index(s_tileview, col, row, anim_en);

    s_tile_switch_tick = lv_tick_get();
    s_tile_switch_cooldown = true;

    if (tile_index == GT86_TILE_GAUGES && !s_ceremony_active && s_has_cached_telemetry) {
        s_has_prev_rendered = false;
        render_telemetry_43(&s_cached_telemetry);
    } else if (tile_index == GT86_TILE_TRACK && !s_ceremony_active && s_has_cached_telemetry) {
        s_track_has_prev_rendered = false;
        render_track_tile_43(&s_cached_telemetry);
    } else if (tile_index == GT86_TILE_WOT && !s_ceremony_active && s_has_cached_telemetry) {
        s_wot_has_prev = false;
        render_wot_tile_43(&s_cached_telemetry);
    }

    lv_obj_t *scr = lv_obj_get_screen(s_tileview);
    lv_obj_invalidate(scr ? scr : s_tileview);

    if (s_callbacks.on_tile_changed) {
        s_callbacks.on_tile_changed(tile_index);
    }
}

uint8_t gt86_ui_43_get_active_tile(void)
{
    if (!s_tileview) return GT86_TILE_GAUGES;
    lv_obj_t *act = lv_tileview_get_tile_active(s_tileview);
    if (act == s_tile_settings) return GT86_TILE_SETTINGS;
    if (act == s_tile_thresholds) return GT86_TILE_THRESHOLDS;
    if (act == s_tile_drivetrain) return GT86_TILE_DRIVETRAIN;
    if (act == s_tile_vehicle_ctrl) return GT86_TILE_VEHICLE_CTRL;
    if (act == s_tile_track) return GT86_TILE_TRACK;
    if (act == s_tile_wot) return GT86_TILE_WOT;
    return GT86_TILE_GAUGES;
}

bool gt86_ui_43_is_scrolling(void)
{
    if (!s_tileview) return false;
    return lv_obj_is_scrolling(s_tileview);
}

void gt86_ui_43_register_settings_callbacks(const gt86_settings_callbacks_t *cbs)
{
    if (cbs) {
        s_callbacks = *cbs;
    } else {
        memset(&s_callbacks, 0, sizeof(s_callbacks));
    }
}

void gt86_ui_43_get_settings(gt86_ui_settings_t *out_settings)
{
    if (!out_settings) return;
    *out_settings = s_settings;
}

void gt86_ui_43_set_settings(const gt86_ui_settings_t *settings)
{
    if (!settings) return;
    s_settings = *settings;
    s_settings.day_brightness   = snap_brightness_pct(s_settings.day_brightness);
    s_settings.night_brightness = s_settings.day_brightness;
    if (s_settings.trip_auto_reset > 2U) s_settings.trip_auto_reset = 2U;
    if (s_settings.car_model > 1U) s_settings.car_model = 0U;
    if (s_settings.wifi_en && s_settings.ble_streaming_en) {
        s_settings.ble_streaming_en = false;
    }

    update_day_brightness_label(s_settings.day_brightness);
    update_trip_auto_reset_btn();
    update_car_model_ui();
    update_wifi_auto_off_ui();
    update_comm_mode_ui();

#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    if (s_sw_can_sim) {
        if (s_settings.can_sim_en) lv_obj_add_state(s_sw_can_sim, LV_STATE_CHECKED);
        else lv_obj_remove_state(s_sw_can_sim, LV_STATE_CHECKED);
        update_can_sim_status_label(s_settings.can_sim_en);
    }
    if (s_btn_test_night) {
        lv_obj_set_hidden(s_btn_test_night, !s_settings.can_sim_en);
        update_test_night_btn();
    }
#endif
    update_mode_badge();
}

void gt86_ui_43_set_headlights(bool headlights_on)
{
    bool changed = (s_settings.headlights_on != headlights_on);
    s_settings.headlights_on = headlights_on;
    update_mode_badge();
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    update_test_night_btn();
#endif

    if (changed && s_callbacks.on_headlights_toggled) {
        s_callbacks.on_headlights_toggled(headlights_on);
    }
}

void gt86_ui_43_set_headlight_state(bool lights_on)
{
    gt86_ui_43_set_headlights(lights_on);
}

void gt86_ui_43_get_drivetrain(gt86_ui_drivetrain_t *out_cfg)
{
    if (!out_cfg) return;
    *out_cfg = s_drivetrain;
}

void gt86_ui_43_set_drivetrain(const gt86_ui_drivetrain_t *cfg)
{
    if (!cfg) return;
    s_drivetrain = *cfg;
    dt_clamp_cfg(&s_drivetrain);
    if (s_tile_drivetrain) {
        dt_refresh_ui();
    }
}

void gt86_ui_43_get_thresholds(gt86_ui_thresholds_t *out_cfg)
{
    if (!out_cfg) return;
    *out_cfg = s_thresholds;
}

void gt86_ui_43_set_thresholds(const gt86_ui_thresholds_t *cfg)
{
    if (!cfg) return;
    s_thresholds = *cfg;
    th_clamp_cfg(&s_thresholds);
    if (s_tile_thresholds) {
        th_refresh_ui();
    }
    th_apply_live_gauge_refresh();
}

void gt86_ui_43_set_mcu_temp(float temp_c)
{
    if (!s_lbl_mcu_temp) return;
    static int32_t s_prev_mcu_x10 = -9999;
    int32_t cur_x10 = (int32_t)(temp_c * 10.0f + (temp_c >= 0.0f ? 0.5f : -0.5f));
    if (cur_x10 == s_prev_mcu_x10) return;
    s_prev_mcu_x10 = cur_x10;
    char buf[24];
    snprintf(buf, sizeof(buf), "MCU %.1fC", (double)cur_x10 / 10.0);
    lv_label_set_text(s_lbl_mcu_temp, buf);
    if (temp_c >= 80.0f) {
        lv_obj_set_style_text_color(s_lbl_mcu_temp, COLOR_WARN_DANGER, 0);
    } else if (temp_c >= 65.0f) {
        lv_obj_set_style_text_color(s_lbl_mcu_temp, COLOR_WARN_CAUTION, 0);
    } else {
        lv_obj_set_style_text_color(s_lbl_mcu_temp, lv_color_hex(0x9BA3AE), 0);
    }
}

void gt86_ui_43_set_can_diag(uint32_t rx_count, uint32_t err_count, bool bus_ok)
{
    static bool s_can_diag_init = false;
    static uint32_t s_prev_rx = 0, s_prev_err = 0;
    static bool s_prev_ok = false;
    if (s_can_diag_init && rx_count == s_prev_rx && err_count == s_prev_err && bus_ok == s_prev_ok) {
        return;
    }
    s_can_diag_init = true;
    s_prev_rx = rx_count;
    s_prev_err = err_count;
    s_prev_ok = bus_ok;
    if (s_lbl_can_diag_rx) {
        char buf[40];
        snprintf(buf, sizeof(buf), "CAN 500k  RX:%lu ERR:%lu",
                 (unsigned long)rx_count, (unsigned long)err_count);
        lv_label_set_text(s_lbl_can_diag_rx, buf);
        if (err_count > 0) {
            lv_obj_set_style_text_color(s_lbl_can_diag_rx, COLOR_WARN_CAUTION, 0);
        } else if (rx_count > 0) {
            lv_obj_set_style_text_color(s_lbl_can_diag_rx, COLOR_ACCENT_GREEN, 0);
        } else {
            lv_obj_set_style_text_color(s_lbl_can_diag_rx, lv_color_hex(0x9BA3AE), 0);
        }
    }
    if (s_lbl_can_diag_state && !s_usb_disk_active) {
        if (!bus_ok) {
            lv_label_set_text(s_lbl_can_diag_state, "CAN BUS-OFF / STOP");
            lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_WARN_DANGER, 0);
        } else if (rx_count > 0) {
            lv_label_set_text(s_lbl_can_diag_state, "CAN ACTIVE (USB OK)");
            lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_ACCENT_GREEN, 0);
        } else {
            lv_label_set_text(s_lbl_can_diag_state, "USB + CAN READY");
            lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_ACCENT_CYAN, 0);
        }
    }
}

void gt86_ui_43_set_usb_disk_state(bool active, const char *status_text)
{
    s_usb_disk_active = active;
    if (s_btn_usb_disk && s_lbl_usb_disk) {
        if (active) {
            lv_obj_set_style_bg_color(s_btn_usb_disk, lv_color_hex(0x332200), 0);
            lv_obj_set_style_border_color(s_btn_usb_disk, COLOR_WARN_CAUTION, 0);
            lv_label_set_text(s_lbl_usb_disk, "USB 디스크 종료");
            lv_obj_set_style_text_color(s_lbl_usb_disk, COLOR_WARN_CAUTION, 0);
        } else {
            lv_obj_set_style_bg_color(s_btn_usb_disk, COLOR_BTN_BG, 0);
            lv_obj_set_style_border_color(s_btn_usb_disk, COLOR_ACCENT_CYAN, 0);
            lv_label_set_text(s_lbl_usb_disk, "USB 디스크 모드");
            lv_obj_set_style_text_color(s_lbl_usb_disk, COLOR_ACCENT_CYAN, 0);
        }
    }
    if (s_lbl_can_diag_state && status_text) {
        lv_label_set_text(s_lbl_can_diag_state, status_text);
        if (active) {
            lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_WARN_CAUTION, 0);
        } else if (strcmp(status_text, "SD 없음") == 0 || strcmp(status_text, "USB 연결 없음") == 0) {
            lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_WARN_DANGER, 0);
        } else {
            lv_obj_set_style_text_color(s_lbl_can_diag_state, COLOR_ACCENT_CYAN, 0);
        }
    }
}

#if defined(LVGL_LIVE_PREVIEW) || defined(__EMSCRIPTEN__)
static lv_timer_t *s_preview_43_timer = NULL;
static float s_preview_t_sec = 0.0f;
static float s_sim_water_peak = 0.0f;
static float s_sim_oilt_peak  = 0.0f;
static float s_sim_oilp_min   = 10.0f;
static float s_sim_trip_a     = 142.8f;
static float s_sim_trip_b     = 584.2f;
static float s_sim_avg_fuel_a = 10.8f;
static float s_sim_avg_fuel_b = 11.2f;
static float s_sim_range_km   = 399.0f;
static float s_sim_range_timer = 0.0f;
static bool  s_sim_range_init  = false;
static bool  s_sim_refuel_init = false;
static float s_sim_refuel_ref_pct = 50.0f;
static float s_sim_refuel_cand_pct = 50.0f;
static float s_sim_refuel_hold_s = 0.0f;

static void preview_on_reset_trip(void)
{
    if (s_active_trip_idx == 0) {
        s_sim_trip_a = 0.0f;
    } else {
        s_sim_trip_b = 0.0f;
    }
}

static void preview_on_reset_avg(void)
{
    if (s_active_trip_idx == 0) {
        s_sim_avg_fuel_a = 0.0f;
    } else {
        s_sim_avg_fuel_b = 0.0f;
    }
}

static void preview_on_reset_peaks(void)
{
    s_sim_water_peak = 0.0f;
    s_sim_oilt_peak  = 0.0f;
    s_sim_oilp_min   = 10.0f;
}

static void preview_on_demo_stopped(void)
{
    s_sim_trip_a         = 0.0f;
    s_sim_trip_b         = 0.0f;
    s_sim_avg_fuel_a     = 0.0f;
    s_sim_avg_fuel_b     = 0.0f;
    s_sim_range_km       = 0.0f;
    s_sim_range_init     = false;
    s_sim_refuel_init    = false;
    s_sim_refuel_hold_s  = 0.0f;
    s_preview_t_sec      = 0.0f;
}

static void preview_43_sim_timer_cb(lv_timer_t *t)
{
    (void)t;
    gt86_telemetry_43_t d;
    memset(&d, 0, sizeof(d));
    d.active_trip = s_active_trip_idx;
    gt86_ui_43_set_mcu_temp(46.5f);

    if (s_settings.can_sim_en) {
        const float dt_sec = 0.02f; /* 50Hz (20 ms timer) */
        gt86_sim_cycle_out_t out;
        gt86_sim_cycle_eval(s_preview_t_sec, (uint16_t)s_thresholds.rpm_max_x100 * 100U, &out);

        d.water_temp     = out.water_temp_c;
        d.oil_temp       = out.oil_temp_c;
        d.oil_press      = out.oil_press_bar;
        d.fuel_level_pct = (uint8_t)gt86_sim_cycle_clampf(out.fuel_level_pct + 0.5f, 0.0f, 100.0f);
        d.inst_fuel      = out.inst_fuel_kml;
        d.battery_volt   = out.battery_volt;
        d.gear           = out.gear;
        d.rpm            = out.rpm;
        d.throttle_pct   = out.throttle_pct;
        d.brake_bar      = out.brake_press_bar;
        d.intake_temp    = 28.0f + (out.water_temp_c - 48.0f) * 0.15f;
        d.ambient_temp   = 18.0f;
        d.c_afr          = out.c_afr;
        d.r_afr          = out.r_afr;
        d.flkc_valid     = true;
        d.flkc_deg       = 0.0f;

        /* Track / Drift / Gymkhana Tile fields */
        d.speed_kmh      = out.speed_kmh;
        d.wheel_fl_kmh   = out.fl_kmh;
        d.wheel_fr_kmh   = out.fr_kmh;
        d.wheel_rl_kmh   = out.rl_kmh;
        d.wheel_rr_kmh   = out.rr_kmh;
        d.slip_ratio_pct = out.slip_ratio_pct;
        d.steering_deg   = out.steering_deg;
        d.yaw_rate_dps   = out.yaw_rate_dps;
        d.lat_g          = out.lat_g;
        d.lon_g          = out.lon_g;

        if (d.water_temp > s_sim_water_peak) s_sim_water_peak = d.water_temp;
        if (d.oil_temp > s_sim_oilt_peak)    s_sim_oilt_peak  = d.oil_temp;
        if (out.rpm >= 1000U && d.oil_press < s_sim_oilp_min) {
            s_sim_oilp_min = d.oil_press;
        }
        {
            float delta_km = out.speed_kmh * (dt_sec / 3600.0f);
            s_sim_trip_a += delta_km;
            s_sim_trip_b += delta_km;
        }
        if (d.inst_fuel > 0.1f) {
            float dte_alpha = dt_sec / 300.0f;
            s_sim_avg_fuel_a = (s_sim_avg_fuel_a <= 0.01f)
                ? d.inst_fuel
                : (s_sim_avg_fuel_a * (1.0f - dte_alpha) + d.inst_fuel * dte_alpha);
            s_sim_avg_fuel_b = (s_sim_avg_fuel_b <= 0.01f)
                ? d.inst_fuel
                : (s_sim_avg_fuel_b * (1.0f - dte_alpha) + d.inst_fuel * dte_alpha);
        }

        /* Refuel / Ignition Auto-Reset in Live Preview (mirrors gt86_trip_fuel.c) */
        if (s_settings.trip_auto_reset == 1U && s_preview_t_sec < dt_sec) {
            s_sim_trip_a     = 0.0f;
            s_sim_avg_fuel_a = 0.0f;
        }
        if (!s_sim_refuel_init) {
            s_sim_refuel_ref_pct = out.fuel_level_pct;
            s_sim_refuel_init    = true;
        } else if (out.speed_kmh < 1.5f) {
            bool cond_delta = (out.fuel_level_pct - s_sim_refuel_ref_pct) >= 30.0f;
            bool cond_full  = (s_sim_refuel_ref_pct <= 90.0f) && (out.fuel_level_pct >= 99.0f);
            if (s_settings.trip_auto_reset == 2U && (cond_delta || cond_full)) {
                if (s_sim_refuel_hold_s == 0.0f ||
                    fabsf(out.fuel_level_pct - s_sim_refuel_cand_pct) > 3.0f) {
                    s_sim_refuel_cand_pct = out.fuel_level_pct;
                    s_sim_refuel_hold_s   = dt_sec;
                } else {
                    s_sim_refuel_hold_s += dt_sec;
                    if (s_sim_refuel_hold_s >= 2.0f) {
                        s_sim_trip_a          = 0.0f;
                        s_sim_avg_fuel_a      = 0.0f;
                        s_sim_refuel_ref_pct  = out.fuel_level_pct;
                        s_sim_refuel_hold_s   = 0.0f;
                    }
                }
            } else {
                s_sim_refuel_hold_s = 0.0f;
                if (out.fuel_level_pct < s_sim_refuel_ref_pct) {
                    s_sim_refuel_ref_pct = out.fuel_level_pct;
                }
            }
        } else {
            s_sim_refuel_hold_s  = 0.0f;
            s_sim_refuel_ref_pct = out.fuel_level_pct;
        }

        d.water_temp_peak = s_sim_water_peak;
        d.oil_temp_peak   = s_sim_oilt_peak;
        d.oil_press_min   = s_sim_oilp_min;
        d.cat_temp        = 480.0f + ((float)out.rpm / 7500.0f) * 380.0f;
        d.trip_dist       = (s_active_trip_idx == 0) ? s_sim_trip_a : s_sim_trip_b;
        d.avg_fuel        = (s_active_trip_idx == 0) ? s_sim_avg_fuel_a : s_sim_avg_fuel_b;
        s_sim_range_timer += dt_sec;
        if (!s_sim_range_init || s_sim_range_timer >= 30.0f) {
            s_sim_range_km = ((float)d.fuel_level_pct * 0.5f) * ((d.avg_fuel > 1.0f) ? d.avg_fuel : 10.0f);
            s_sim_range_timer = 0.0f;
            s_sim_range_init  = true;
        }
        d.range_km        = s_sim_range_km;

        s_preview_t_sec += dt_sec;
        if (s_preview_t_sec >= GT86_SIM_CYCLE_PERIOD_SEC) {
            s_preview_t_sec -= GT86_SIM_CYCLE_PERIOD_SEC;
        }
    } else {
        /* Demo OFF: simulate missing oil pressure sensor & zeroed CAN feed */
        d.oil_press  = -1.0f;
        d.gear       = 0;
        d.c_afr      = 0.0f;
        d.r_afr      = 0.0f;
        d.flkc_valid = false;
        d.flkc_deg   = 0.0f;
        d.trip_dist  = (s_active_trip_idx == 0) ? s_sim_trip_a : s_sim_trip_b;
        d.avg_fuel   = (s_active_trip_idx == 0) ? s_sim_avg_fuel_a : s_sim_avg_fuel_b;
    }

    gt86_ui_43_update(&d);
}

void gt86_ui_43_live_preview_start(void)
{
    gt86_ui_43_init(lv_screen_active());

    gt86_settings_callbacks_t cbs;
    memset(&cbs, 0, sizeof(cbs));
    cbs.on_reset_trip  = preview_on_reset_trip;
    cbs.on_reset_avg   = preview_on_reset_avg;
    cbs.on_reset_peaks = preview_on_reset_peaks;
    gt86_ui_43_register_settings_callbacks(&cbs);

    gt86_ui_settings_t cfg;
    gt86_ui_43_get_settings(&cfg);
    cfg.can_sim_en = true;
    gt86_ui_43_set_settings(&cfg);

    gt86_ui_43_start_ceremony();
    if (!s_preview_43_timer) {
        s_preview_43_timer = lv_timer_create(preview_43_sim_timer_cb, 20, NULL);
    }
}

#ifndef GT86_PREVIEW_INCLUDED_FROM_MAIN
__attribute__((weak)) void lvgl_live_preview_init(void)
{
    gt86_ui_43_live_preview_start();
}
#endif
#endif /* LVGL_LIVE_PREVIEW || __EMSCRIPTEN__ */
