/**
 * @file gt86_defi_ui_3w.c
 * @brief Toyota 86 Defi ADVANCE FD Style LVGL Gauge UI Implementation (3.16" 820x320 / 3.4" 640x180)
 */

#include "gt86_defi_ui_3w.h"
#include <stdio.h>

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

#if !defined(LVGL_VERSION_MAJOR) || (LVGL_VERSION_MAJOR < 9)
  #ifndef lv_screen_active
    #define lv_screen_active() lv_scr_act()
  #endif
  #ifndef lv_obj_delete
    #define lv_obj_delete(obj) lv_obj_del(obj)
  #endif
  #ifndef lv_obj_remove_flag
    #define lv_obj_remove_flag(obj, flag) lv_obj_clear_flag((obj), (flag))
  #endif
#endif

#if !defined(LVGL_VERSION_MAJOR) || (LVGL_VERSION_MAJOR < 9) || \
    (LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR < 6)
  #define lv_obj_set_scrollable(obj, en) ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_SCROLLABLE) : lv_obj_remove_flag((obj), LV_OBJ_FLAG_SCROLLABLE))
  #define lv_obj_set_clickable(obj, en)  ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_CLICKABLE)  : lv_obj_remove_flag((obj), LV_OBJ_FLAG_CLICKABLE))
  #define lv_obj_set_hidden(obj, en)     ((en) ? lv_obj_add_flag((obj), LV_OBJ_FLAG_HIDDEN)     : lv_obj_remove_flag((obj), LV_OBJ_FLAG_HIDDEN))
#endif

/* ============================================================================
 * Color Palette Constants (Defi ADVANCE FD Theme, strictly 24-bit RGB)
 * ============================================================================ */
#define COLOR_BG_BLACK       lv_color_hex(0x000000)  /* Pure Jet Black */
#define COLOR_DIVIDER        lv_color_hex(0x161A22)  /* Hairline Grid Dividers */
#define COLOR_BAR_BG         lv_color_hex(0x10141D)  /* Bar Background Track */
#define COLOR_BAR_BORDER     lv_color_hex(0x1C2331)  /* Bar Border Line */
#define COLOR_DANGER_BG      lv_color_hex(0x3D0C15)  /* Danger Zone Track Tint */
#define COLOR_CYAN_ACCENT    lv_color_hex(0x00E5FF)  /* Header Pill Text */
#define COLOR_PILL_BG        lv_color_hex(0x141822)  /* Header Pill Background */
#define COLOR_SEGMENT_OFF    lv_color_hex(0x141822)  /* Inactive Fuel Segment */
#define COLOR_TEXT_MUTED     lv_color_hex(0x8A99AD)  /* Muted Gray for Missing Sensor */

#define COLOR_WARN_NORMAL    lv_color_hex(0xFFFFFF)  /* Normal: Pure White */
#define COLOR_WARN_CAUTION   lv_color_hex(0xFFB800)  /* Caution: Amber Yellow */
#define COLOR_WARN_DANGER    lv_color_hex(0xFF2244)  /* Danger: Vivid Red */

/* ============================================================================
 * Static UI State & Object References
 * ============================================================================ */
static gt86_disp_type_t s_disp_type = GT86_DISP_316_820x320;
static uint8_t s_current_page = 1;

/* Main Screens & Containers */
static lv_obj_t *s_root_cont = NULL;
static lv_obj_t *s_page1_cont = NULL;
static lv_obj_t *s_page2_cont = NULL;
static lv_obj_t *s_badge_lbl = NULL;

/* Page 1 Gauge Widgets: Water Temp */
static lv_obj_t *s_bar_water = NULL;
static lv_obj_t *s_lbl_water_title = NULL;
static lv_obj_t *s_lbl_water_val = NULL;

/* Page 1 Gauge Widgets: Oil Temp */
static lv_obj_t *s_bar_oilt = NULL;
static lv_obj_t *s_lbl_oilt_title = NULL;
static lv_obj_t *s_lbl_oilt_val = NULL;

/* Page 1 Gauge Widgets: Oil Pressure */
static lv_obj_t *s_bar_oilp = NULL;
static lv_obj_t *s_lbl_oilp_title = NULL;
static lv_obj_t *s_lbl_oilp_val = NULL;

/* Page 1 Gauge Widgets: Instant / Average Fuel */
static lv_obj_t *s_lbl_inst_title = NULL;
static lv_obj_t *s_lbl_inst_val = NULL;
static lv_obj_t *s_lbl_avg_title = NULL;
static lv_obj_t *s_lbl_avg_val = NULL;

/* Page 1 Gauge Widgets: Fuel Level */
static lv_obj_t *s_lbl_fuel_title = NULL;
static lv_obj_t *s_lbl_fuel_val = NULL;
static lv_obj_t *s_fuel_segs[10] = {0};

/* Page 2 Gauge Widgets */
static lv_obj_t *s_lbl_trip_title = NULL;
static lv_obj_t *s_lbl_trip_val = NULL;
static lv_obj_t *s_lbl_slip_title = NULL;
static lv_obj_t *s_lbl_slip_val = NULL;
static lv_obj_t *s_lbl_trc_title = NULL;
static lv_obj_t *s_lbl_trc_val = NULL;
static lv_obj_t *s_lbl_fspd_title = NULL;
static lv_obj_t *s_lbl_fspd_val = NULL;
static lv_obj_t *s_lbl_rspd_title = NULL;
static lv_obj_t *s_lbl_rspd_val = NULL;
static lv_obj_t *s_lbl_volt_title = NULL;
static lv_obj_t *s_lbl_volt_val = NULL;

#define UNIT_DEG_C "\xC2\xB0" "C"

/* Persistent Line Point Buffers for Grid Dividers */
static gt86_line_point_t s_vline1[2];
static gt86_line_point_t s_vline2[2];
static gt86_line_point_t s_hline[2];

/* Style Objects */
static lv_style_t s_style_root;
static lv_style_t s_style_bar_bg;
static lv_style_t s_style_bar_indic;
static lv_style_t s_style_lbl_title;
static lv_style_t s_style_lbl_val;
static bool s_styles_initialized = false;

/* ============================================================================
 * Helper Functions
 * ============================================================================ */
static void set_label_1dp(lv_obj_t *lbl, float val, const char *unit)
{
    if (!lbl) return;
    int32_t tenths = (val >= 0.0f) ? (int32_t)(val * 10.0f + 0.5f)
                                   : -(int32_t)(-val * 10.0f + 0.5f);
    int32_t abs_t = (tenths < 0) ? -tenths : tenths;
    char buf[24];
    snprintf(buf, sizeof(buf), "%s%d.%d %s",
             (tenths < 0) ? "-" : "", (int)(abs_t / 10), (int)(abs_t % 10), unit);
    lv_label_set_text(lbl, buf);
}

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

static void init_styles(void)
{
    if (s_styles_initialized) return;

    /* Root Background Style */
    lv_style_init(&s_style_root);
    lv_style_set_bg_color(&s_style_root, COLOR_BG_BLACK);
    lv_style_set_bg_opa(&s_style_root, LV_OPA_COVER);
    lv_style_set_border_width(&s_style_root, 0);
    lv_style_set_pad_all(&s_style_root, 0);

    /* Bar Track Background Style */
    lv_style_init(&s_style_bar_bg);
    lv_style_set_bg_color(&s_style_bar_bg, COLOR_BAR_BG);
    lv_style_set_bg_opa(&s_style_bar_bg, LV_OPA_COVER);
    lv_style_set_border_width(&s_style_bar_bg, 0);
    lv_style_set_radius(&s_style_bar_bg, 3);
    lv_style_set_pad_all(&s_style_bar_bg, 0);

    /* Bar Indicator (Fill) Style */
    lv_style_init(&s_style_bar_indic);
    lv_style_set_bg_color(&s_style_bar_indic, COLOR_WARN_NORMAL);
    lv_style_set_bg_opa(&s_style_bar_indic, LV_OPA_COVER);
    lv_style_set_radius(&s_style_bar_indic, 3);

    /* Text Title Style */
    lv_style_init(&s_style_lbl_title);
    lv_style_set_text_color(&s_style_lbl_title, COLOR_WARN_NORMAL);
    lv_style_set_text_align(&s_style_lbl_title, LV_TEXT_ALIGN_RIGHT);
    lv_style_set_pad_all(&s_style_lbl_title, 0);

    /* Text Value Style */
    lv_style_init(&s_style_lbl_val);
    lv_style_set_text_color(&s_style_lbl_val, COLOR_WARN_NORMAL);
    lv_style_set_text_align(&s_style_lbl_val, LV_TEXT_ALIGN_RIGHT);
    lv_style_set_pad_all(&s_style_lbl_val, 0);
    lv_style_set_pad_bottom(&s_style_lbl_val, 0);

    s_styles_initialized = true;
}

/**
 * @brief Helper to create a vertical gauge continuous bar
 */
static lv_obj_t *create_vertical_bar(lv_obj_t *parent, int32_t x, int32_t y,
                                     int32_t w, int32_t h, int32_t min, int32_t max)
{
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_set_pos(bar, x, y);
    lv_obj_set_size(bar, w, h); /* height > width -> Vertical orientation in LVGL */
    lv_bar_set_range(bar, min, max);
    lv_obj_add_style(bar, &s_style_bar_bg, LV_PART_MAIN);
    lv_obj_add_style(bar, &s_style_bar_indic, LV_PART_INDICATOR);
    return bar;
}

/**
 * @brief Helper to create danger zone track background block (distinguished purely by color)
 */
static void create_danger_zone(lv_obj_t *parent, int32_t x, int32_t y,
                               int32_t w, int32_t h)
{
    /* Dark red danger zone track tint: no borders, no tick lines, no text */
    lv_obj_t *tint = lv_obj_create(parent);
    lv_obj_set_pos(tint, x, y);
    lv_obj_set_size(tint, w, h);
    lv_obj_set_style_bg_color(tint, COLOR_DANGER_BG, 0);
    lv_obj_set_style_bg_opa(tint, LV_OPA_80, 0);
    lv_obj_set_style_border_width(tint, 0, 0);
    lv_obj_set_style_radius(tint, 2, 0);
    lv_obj_set_scrollable(tint, false);
    lv_obj_set_clickable(tint, false);
}

/* ============================================================================
 * Public UI Initialization
 * ============================================================================ */
void gt86_defi_ui_init(lv_obj_t *parent, gt86_disp_type_t disp_type)
{
    s_disp_type = disp_type;

    const bool is_316 = (disp_type == GT86_DISP_316_820x320);
    const int32_t screen_w = is_316 ? 820 : 640;
    const int32_t screen_h = is_316 ? 320 : 180;

    /* Initialize base styles */
    init_styles();

    /* Apply resolution-adaptive racing typography */
    const lv_font_t *font_title = is_316 ? GT86_3W_FONT_18 : GT86_3W_FONT_14;
    const lv_font_t *font_val   = is_316 ? GT86_3W_FONT_32 : GT86_3W_FONT_24;
    if (font_title) lv_style_set_text_font(&s_style_lbl_title, font_title);
    if (font_val)   lv_style_set_text_font(&s_style_lbl_val, font_val);

    /* Layout Geometry Parameters */
    const int32_t col_w = is_316 ? 273 : 213;
    const int32_t row_h = is_316 ? 160 : 90;
    const int32_t bar_w = is_316 ? 48  : 32;   /* Doubled thickness */
    const int32_t bar_h = is_316 ? 137 : 76;
    const int32_t bar_x = is_316 ? 12  : 8;
    const int32_t bar_y = is_316 ? 8   : 5;
    const int32_t txt_r = col_w - (is_316 ? 20 : 15);

    /* Clean up existing objects if re-initialized */
    if (s_root_cont && lv_obj_is_valid(s_root_cont)) {
        lv_obj_delete(s_root_cont);
        s_root_cont = NULL;
    }

    /* Root Container */
    s_root_cont = lv_obj_create(parent ? parent : lv_screen_active());
    lv_obj_set_size(s_root_cont, screen_w, screen_h);
    lv_obj_set_pos(s_root_cont, 0, 0);
    lv_obj_add_style(s_root_cont, &s_style_root, 0);
    lv_obj_set_scrollable(s_root_cont, false);

    /* Top Center Page Indicator Pill Badge */
    lv_obj_t *badge_box = lv_obj_create(s_root_cont);
    lv_obj_set_size(badge_box, is_316 ? 150 : 120, is_316 ? 16 : 13);
    lv_obj_set_pos(badge_box, (screen_w - (is_316 ? 150 : 120)) / 2, is_316 ? 6 : 4);
    lv_obj_set_style_bg_color(badge_box, COLOR_PILL_BG, 0);
    lv_obj_set_style_border_width(badge_box, 0, 0);
    lv_obj_set_style_radius(badge_box, 3, 0);
    lv_obj_set_style_pad_all(badge_box, 0, 0);
    lv_obj_set_scrollable(badge_box, false);

    s_badge_lbl = lv_label_create(badge_box);
    lv_label_set_text(s_badge_lbl, "PAGE 1 // NORMAL");
    lv_obj_center(s_badge_lbl);
    lv_obj_set_style_text_color(s_badge_lbl, COLOR_CYAN_ACCENT, 0);
    lv_obj_set_style_text_font(s_badge_lbl, GT86_3W_FONT_14, 0);

    /* Hairline Grid Dividers (2 Vertical + 1 Horizontal) */
    s_vline1[0].x = col_w; s_vline1[0].y = 8;
    s_vline1[1].x = col_w; s_vline1[1].y = screen_h - 8;
    s_vline2[0].x = col_w * 2; s_vline2[0].y = 8;
    s_vline2[1].x = col_w * 2; s_vline2[1].y = screen_h - 8;
    s_hline[0].x  = 8;     s_hline[0].y  = row_h;
    s_hline[1].x  = screen_w - 8; s_hline[1].y = row_h;

    lv_obj_t *lv1 = lv_line_create(s_root_cont);
    lv_line_set_points(lv1, s_vline1, 2);
    lv_obj_set_style_line_color(lv1, COLOR_DIVIDER, 0);

    lv_obj_t *lv2 = lv_line_create(s_root_cont);
    lv_line_set_points(lv2, s_vline2, 2);
    lv_obj_set_style_line_color(lv2, COLOR_DIVIDER, 0);

    lv_obj_t *lh = lv_line_create(s_root_cont);
    lv_line_set_points(lh, s_hline, 2);
    lv_obj_set_style_line_color(lh, COLOR_DIVIDER, 0);

    /* ------------------------------------------------------------------------
     * PAGE 1 CONTAINER (Engine 3-Items + Fuel 3-Items)
     * ------------------------------------------------------------------------ */
    s_page1_cont = lv_obj_create(s_root_cont);
    lv_obj_set_size(s_page1_cont, screen_w, screen_h);
    lv_obj_set_pos(s_page1_cont, 0, 0);
    lv_obj_add_style(s_page1_cont, &s_style_root, 0);
    lv_obj_set_scrollable(s_page1_cont, false);

    /* 1. Cell 1 (Row 1, Col 1): WATER TEMP */
    {
        int32_t cx = 0, cy = 0;
        s_bar_water = create_vertical_bar(s_page1_cont, cx + bar_x, cy + bar_y,
                                          bar_w, bar_h, 50, 125);

        /* Danger Zone: 105 ~ 125 */
        int32_t danger_h = (int32_t)((125 - 105) / 75.0f * bar_h);
        create_danger_zone(s_page1_cont, cx + bar_x, cy + bar_y, bar_w, danger_h);

        s_lbl_water_title = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_water_title, "WATER T.");
        lv_obj_set_pos(s_lbl_water_title, cx + txt_r - 120, cy + (is_316 ? 44 : 20));
        lv_obj_set_size(s_lbl_water_title, 120, 30);
        lv_obj_add_style(s_lbl_water_title, &s_style_lbl_title, 0);

        s_lbl_water_val = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_water_val, "92 " UNIT_DEG_C);
        lv_obj_set_pos(s_lbl_water_val, cx + txt_r - 190, cy + (is_316 ? 80 : 42));
        lv_obj_set_size(s_lbl_water_val, 190, is_316 ? 56 : 42);
        lv_obj_add_style(s_lbl_water_val, &s_style_lbl_val, 0);
    }

    /* 2. Cell 2 (Row 1, Col 2): OIL TEMP */
    {
        int32_t cx = col_w, cy = 0;
        s_bar_oilt = create_vertical_bar(s_page1_cont, cx + bar_x, cy + bar_y,
                                         bar_w, bar_h, 50, 140);

        /* Danger Zone: 120 ~ 140 */
        int32_t danger_h = (int32_t)((140 - 120) / 90.0f * bar_h);
        create_danger_zone(s_page1_cont, cx + bar_x, cy + bar_y, bar_w, danger_h);

        s_lbl_oilt_title = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_oilt_title, "OIL T.");
        lv_obj_set_pos(s_lbl_oilt_title, cx + txt_r - 120, cy + (is_316 ? 44 : 20));
        lv_obj_set_size(s_lbl_oilt_title, 120, 30);
        lv_obj_add_style(s_lbl_oilt_title, &s_style_lbl_title, 0);

        s_lbl_oilt_val = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_oilt_val, "105 " UNIT_DEG_C);
        lv_obj_set_pos(s_lbl_oilt_val, cx + txt_r - 190, cy + (is_316 ? 80 : 42));
        lv_obj_set_size(s_lbl_oilt_val, 190, is_316 ? 56 : 42);
        lv_obj_add_style(s_lbl_oilt_val, &s_style_lbl_val, 0);
    }

    /* 3. Cell 3 (Row 1, Col 3): OIL PRESS */
    {
        int32_t cx = col_w * 2, cy = 0;
        s_bar_oilp = create_vertical_bar(s_page1_cont, cx + bar_x, cy + bar_y,
                                         bar_w, bar_h, 0, 80); /* 0..8.0 bar x10 */
        lv_bar_set_value(s_bar_oilp, 0, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_bar_oilp, COLOR_TEXT_MUTED, LV_PART_INDICATOR);

        /* High Danger: 6.5..8.0 bar */
        int32_t danger_h = (int32_t)((8.0f - 6.5f) / 8.0f * bar_h);
        create_danger_zone(s_page1_cont, cx + bar_x, cy + bar_y, bar_w, danger_h);

        s_lbl_oilp_title = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_oilp_title, "OIL P.");
        lv_obj_set_pos(s_lbl_oilp_title, cx + txt_r - 120, cy + (is_316 ? 44 : 20));
        lv_obj_set_size(s_lbl_oilp_title, 120, 30);
        lv_obj_add_style(s_lbl_oilp_title, &s_style_lbl_title, 0);

        s_lbl_oilp_val = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_oilp_val, "NO SENSOR");
        lv_obj_set_pos(s_lbl_oilp_val, cx + txt_r - 190, cy + (is_316 ? 80 : 42));
        lv_obj_set_size(s_lbl_oilp_val, 190, is_316 ? 56 : 42);
        lv_obj_add_style(s_lbl_oilp_val, &s_style_lbl_val, 0);
        lv_obj_set_style_text_color(s_lbl_oilp_val, COLOR_TEXT_MUTED, 0);
        lv_obj_set_style_text_font(s_lbl_oilp_val, is_316 ? GT86_3W_FONT_20 : GT86_3W_FONT_14, 0);
    }

    /* 4. Cell 4 (Row 2, Col 1): INSTANT FUEL */
    {
        int32_t cx = 0, cy = row_h;
        s_lbl_inst_title = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_inst_title, "INST FUEL");
        lv_obj_set_pos(s_lbl_inst_title, cx + txt_r - 140, cy + (is_316 ? 30 : 15));
        lv_obj_set_size(s_lbl_inst_title, 140, 25);
        lv_obj_add_style(s_lbl_inst_title, &s_style_lbl_title, 0);

        s_lbl_inst_val = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_inst_val, "13.8 km/L");
        lv_obj_set_pos(s_lbl_inst_val, cx + txt_r - 190, cy + (is_316 ? 75 : 38));
        lv_obj_set_size(s_lbl_inst_val, 190, is_316 ? 56 : 42);
        lv_obj_add_style(s_lbl_inst_val, &s_style_lbl_val, 0);
    }

    /* 5. Cell 5 (Row 2, Col 2): AVERAGE FUEL */
    {
        int32_t cx = col_w, cy = row_h;
        s_lbl_avg_title = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_avg_title, "AVG FUEL");
        lv_obj_set_pos(s_lbl_avg_title, cx + txt_r - 140, cy + (is_316 ? 30 : 15));
        lv_obj_set_size(s_lbl_avg_title, 140, 25);
        lv_obj_add_style(s_lbl_avg_title, &s_style_lbl_title, 0);

        s_lbl_avg_val = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_avg_val, "11.4 km/L");
        lv_obj_set_pos(s_lbl_avg_val, cx + txt_r - 190, cy + (is_316 ? 75 : 38));
        lv_obj_set_size(s_lbl_avg_val, 190, is_316 ? 56 : 42);
        lv_obj_add_style(s_lbl_avg_val, &s_style_lbl_val, 0);
    }

    /* 6. Cell 6 (Row 2, Col 3): FUEL LEVEL (Doubled Thickness Segmented Bar) */
    {
        int32_t cx = col_w * 2, cy = row_h;
        const int32_t seg_h = is_316 ? 11 : 6;
        const int32_t seg_gap = is_316 ? 14 : 8;

        for (int i = 0; i < 10; i++) {
            s_fuel_segs[i] = lv_obj_create(s_page1_cont);
            lv_obj_set_pos(s_fuel_segs[i], cx + bar_x, cy + bar_y + (9 - i) * seg_gap);
            lv_obj_set_size(s_fuel_segs[i], bar_w, seg_h);
            lv_obj_set_style_bg_color(s_fuel_segs[i], (i == 0) ? COLOR_WARN_DANGER : COLOR_WARN_NORMAL, 0);
            lv_obj_set_style_bg_opa(s_fuel_segs[i], LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(s_fuel_segs[i], 0, 0);
            lv_obj_set_style_radius(s_fuel_segs[i], 2, 0);
            lv_obj_set_scrollable(s_fuel_segs[i], false);
        }

        s_lbl_fuel_title = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_fuel_title, "FUEL");
        lv_obj_set_pos(s_lbl_fuel_title, cx + txt_r - 120, cy + (is_316 ? 30 : 15));
        lv_obj_set_size(s_lbl_fuel_title, 120, 25);
        lv_obj_add_style(s_lbl_fuel_title, &s_style_lbl_title, 0);

        s_lbl_fuel_val = lv_label_create(s_page1_cont);
        lv_label_set_text(s_lbl_fuel_val, "74 %");
        lv_obj_set_pos(s_lbl_fuel_val, cx + txt_r - 180, cy + (is_316 ? 80 : 40));
        lv_obj_set_size(s_lbl_fuel_val, 180, 45);
        lv_obj_add_style(s_lbl_fuel_val, &s_style_lbl_val, 0);
    }

    /* ------------------------------------------------------------------------
     * PAGE 2 CONTAINER (Trip, Wheel Speed, Slip, TRC, Battery)
     * ------------------------------------------------------------------------ */
    s_page2_cont = lv_obj_create(s_root_cont);
    lv_obj_set_size(s_page2_cont, screen_w, screen_h);
    lv_obj_set_pos(s_page2_cont, 0, 0);
    lv_obj_add_style(s_page2_cont, &s_style_root, 0);
    lv_obj_set_scrollable(s_page2_cont, false);
    lv_obj_set_hidden(s_page2_cont, true);

    /* Cell 1: TRIP A */
    s_lbl_trip_title = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_trip_title, "TRIP A");
    lv_obj_set_pos(s_lbl_trip_title, txt_r - 140, is_316 ? 40 : 20);
    lv_obj_add_style(s_lbl_trip_title, &s_style_lbl_title, 0);

    s_lbl_trip_val = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_trip_val, "142.8 km");
    lv_obj_set_pos(s_lbl_trip_val, txt_r - 180, is_316 ? 85 : 45);
    lv_obj_add_style(s_lbl_trip_val, &s_style_lbl_val, 0);

    /* Cell 2: REAR SLIP */
    s_lbl_slip_title = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_slip_title, "REAR SLIP");
    lv_obj_set_pos(s_lbl_slip_title, col_w + txt_r - 140, is_316 ? 40 : 20);
    lv_obj_add_style(s_lbl_slip_title, &s_style_lbl_title, 0);

    s_lbl_slip_val = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_slip_val, "0.0 %");
    lv_obj_set_pos(s_lbl_slip_val, col_w + txt_r - 180, is_316 ? 85 : 45);
    lv_obj_add_style(s_lbl_slip_val, &s_style_lbl_val, 0);

    /* Cell 3: TRC / ABS STATE */
    s_lbl_trc_title = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_trc_title, "TRC / ABS");
    lv_obj_set_pos(s_lbl_trc_title, col_w * 2 + txt_r - 140, is_316 ? 40 : 20);
    lv_obj_add_style(s_lbl_trc_title, &s_style_lbl_title, 0);

    s_lbl_trc_val = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_trc_val, "NORMAL");
    lv_obj_set_pos(s_lbl_trc_val, col_w * 2 + txt_r - 180, is_316 ? 85 : 45);
    lv_obj_add_style(s_lbl_trc_val, &s_style_lbl_val, 0);

    /* Cell 4: FRONT L/R */
    s_lbl_fspd_title = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_fspd_title, "FRONT L/R");
    lv_obj_set_pos(s_lbl_fspd_title, txt_r - 140, row_h + (is_316 ? 30 : 15));
    lv_obj_add_style(s_lbl_fspd_title, &s_style_lbl_title, 0);

    s_lbl_fspd_val = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_fspd_val, "100/100");
    lv_obj_set_pos(s_lbl_fspd_val, txt_r - 180, row_h + (is_316 ? 80 : 40));
    lv_obj_add_style(s_lbl_fspd_val, &s_style_lbl_val, 0);

    /* Cell 5: REAR L/R */
    s_lbl_rspd_title = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_rspd_title, "REAR L/R");
    lv_obj_set_pos(s_lbl_rspd_title, col_w + txt_r - 140, row_h + (is_316 ? 30 : 15));
    lv_obj_add_style(s_lbl_rspd_title, &s_style_lbl_title, 0);

    s_lbl_rspd_val = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_rspd_val, "100/100");
    lv_obj_set_pos(s_lbl_rspd_val, col_w + txt_r - 180, row_h + (is_316 ? 80 : 40));
    lv_obj_add_style(s_lbl_rspd_val, &s_style_lbl_val, 0);

    /* Cell 6: BATTERY */
    s_lbl_volt_title = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_volt_title, "BATTERY");
    lv_obj_set_pos(s_lbl_volt_title, col_w * 2 + txt_r - 140, row_h + (is_316 ? 30 : 15));
    lv_obj_add_style(s_lbl_volt_title, &s_style_lbl_title, 0);

    s_lbl_volt_val = lv_label_create(s_page2_cont);
    lv_label_set_text(s_lbl_volt_val, "14.2 V");
    lv_obj_set_pos(s_lbl_volt_val, col_w * 2 + txt_r - 180, row_h + (is_316 ? 80 : 40));
    lv_obj_add_style(s_lbl_volt_val, &s_style_lbl_val, 0);
}

/* ============================================================================
 * Public Telemetry Update Function
 * ============================================================================ */
void gt86_defi_ui_update(const gt86_telemetry_3w_t *data)
{
    if (!data || !s_root_cont) return;

    const bool is_316 = (s_disp_type == GT86_DISP_316_820x320);
    const bool oilp_missing = (data->oil_press < 0.0f);

    /* 1. Calculate Multi-Stage Alert Colors */
    lv_color_t col_water = get_warn_color(data->water_temp, 98.0f, 105.0f, false);
    lv_color_t col_oilt  = get_warn_color(data->oil_temp, 115.0f, 120.0f, false);
    lv_color_t col_oilp  = oilp_missing ? COLOR_TEXT_MUTED
                                        : get_warn_color(data->oil_press, 1.8f, 1.2f, true);
    lv_color_t col_fuel  = get_warn_color((float)data->fuel_level_pct, 20.0f, 10.0f, true);
    lv_color_t col_slip  = get_warn_color(data->slip_ratio, 5.0f, 10.0f, false);

    /* 2. Update Water Temp Widgets */
    if (s_bar_water) {
        lv_bar_set_value(s_bar_water, (int32_t)data->water_temp, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_bar_water, col_water, LV_PART_INDICATOR);
    }
    if (s_lbl_water_title) lv_obj_set_style_text_color(s_lbl_water_title, col_water, 0);
    if (s_lbl_water_val) {
        lv_obj_set_style_text_color(s_lbl_water_val, col_water, 0);
        lv_label_set_text_fmt(s_lbl_water_val, "%d " UNIT_DEG_C, (int)data->water_temp);
    }

    /* 3. Update Oil Temp Widgets */
    if (s_bar_oilt) {
        lv_bar_set_value(s_bar_oilt, (int32_t)data->oil_temp, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_bar_oilt, col_oilt, LV_PART_INDICATOR);
    }
    if (s_lbl_oilt_title) lv_obj_set_style_text_color(s_lbl_oilt_title, col_oilt, 0);
    if (s_lbl_oilt_val) {
        lv_obj_set_style_text_color(s_lbl_oilt_val, col_oilt, 0);
        lv_label_set_text_fmt(s_lbl_oilt_val, "%d " UNIT_DEG_C, (int)data->oil_temp);
    }

    /* 4. Update Oil Pressure Widgets */
    if (s_bar_oilp) {
        lv_bar_set_value(s_bar_oilp, oilp_missing ? 0 : (int32_t)(data->oil_press * 10.0f), LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_bar_oilp, col_oilp, LV_PART_INDICATOR);
    }
    if (s_lbl_oilp_title) {
        lv_obj_set_style_text_color(s_lbl_oilp_title, oilp_missing ? COLOR_WARN_NORMAL : col_oilp, 0);
    }
    if (s_lbl_oilp_val) {
        lv_obj_set_style_text_color(s_lbl_oilp_val, col_oilp, 0);
        if (oilp_missing) {
            lv_obj_set_style_text_font(s_lbl_oilp_val, is_316 ? GT86_3W_FONT_20 : GT86_3W_FONT_14, 0);
            lv_label_set_text(s_lbl_oilp_val, "NO SENSOR");
        } else {
            char buf[24];
            int32_t val_x100 = (int32_t)(data->oil_press * 100.0f + 0.5f);
            snprintf(buf, sizeof(buf), "%d.%02d bar", (int)(val_x100 / 100), (int)(val_x100 % 100));
            lv_obj_set_style_text_font(s_lbl_oilp_val, is_316 ? GT86_3W_FONT_32 : GT86_3W_FONT_24, 0);
            lv_label_set_text(s_lbl_oilp_val, buf);
        }
    }

    /* 5. Update Economy Widgets */
    set_label_1dp(s_lbl_inst_val, data->inst_fuel, "km/L");
    set_label_1dp(s_lbl_avg_val, data->avg_fuel, "km/L");

    /* 6. Update Fuel Level Widgets (10 Segment Bar) */
    if (s_lbl_fuel_title) lv_obj_set_style_text_color(s_lbl_fuel_title, col_fuel, 0);
    if (s_lbl_fuel_val) {
        lv_obj_set_style_text_color(s_lbl_fuel_val, col_fuel, 0);
        lv_label_set_text_fmt(s_lbl_fuel_val, "%d %%", data->fuel_level_pct);
    }

    uint8_t active_segs = (data->fuel_level_pct + 9) / 10;
    if (active_segs > 10) active_segs = 10;
    for (int i = 0; i < 10; i++) {
        if (!s_fuel_segs[i]) continue;
        if (i < active_segs) {
            lv_color_t seg_col = (i == 0 || data->fuel_level_pct <= 10) ? COLOR_WARN_DANGER :
                                 (data->fuel_level_pct <= 20 ? COLOR_WARN_CAUTION : COLOR_WARN_NORMAL);
            lv_obj_set_style_bg_color(s_fuel_segs[i], seg_col, 0);
        } else {
            lv_obj_set_style_bg_color(s_fuel_segs[i], COLOR_SEGMENT_OFF, 0);
        }
    }

    /* 7. Update Page 2 Widgets */
    set_label_1dp(s_lbl_trip_val, data->trip_a, "km");

    if (s_lbl_slip_title) lv_obj_set_style_text_color(s_lbl_slip_title, col_slip, 0);
    if (s_lbl_slip_val) {
        lv_obj_set_style_text_color(s_lbl_slip_val, col_slip, 0);
        set_label_1dp(s_lbl_slip_val, data->slip_ratio, "%");
    }

    if (s_lbl_trc_title) lv_obj_set_style_text_color(s_lbl_trc_title, col_slip, 0);
    if (s_lbl_trc_val) {
        lv_obj_set_style_text_color(s_lbl_trc_val, col_slip, 0);
        lv_label_set_text(s_lbl_trc_val, data->trc_state ? data->trc_state : "NORMAL");
    }

    if (s_lbl_fspd_val) lv_label_set_text_fmt(s_lbl_fspd_val, "%d/%d", data->wheel_spd_fl, data->wheel_spd_fr);

    if (s_lbl_rspd_title) lv_obj_set_style_text_color(s_lbl_rspd_title, col_slip, 0);
    if (s_lbl_rspd_val) {
        lv_obj_set_style_text_color(s_lbl_rspd_val, col_slip, 0);
        lv_label_set_text_fmt(s_lbl_rspd_val, "%d/%d", data->wheel_spd_rl, data->wheel_spd_rr);
    }

    set_label_1dp(s_lbl_volt_val, data->battery_volt, "V");

    /* 8. Top Pill Badge Status */
    if (s_badge_lbl) {
        char badge_buf[32];
        snprintf(badge_buf, sizeof(badge_buf), "PAGE %d // %s", s_current_page,
                 (data->slip_ratio >= 10.0f) ? "TRC ACT!" : ((data->water_temp >= 105.0f || data->oil_temp >= 120.0f) ? "ALERT" : "NORMAL"));
        lv_label_set_text(s_badge_lbl, badge_buf);
    }
}

/* ============================================================================
 * Page Switching Functions
 * ============================================================================ */
void gt86_defi_ui_set_page(uint8_t page_num)
{
    s_current_page = (page_num == 2) ? 2 : 1;
    if (s_page1_cont && s_page2_cont) {
        if (s_current_page == 1) {
            lv_obj_set_hidden(s_page1_cont, false);
            lv_obj_set_hidden(s_page2_cont, true);
        } else {
            lv_obj_set_hidden(s_page1_cont, true);
            lv_obj_set_hidden(s_page2_cont, false);
        }
    }
    if (s_badge_lbl) {
        char badge_buf[32];
        snprintf(badge_buf, sizeof(badge_buf), "PAGE %d // NORMAL", s_current_page);
        lv_label_set_text(s_badge_lbl, badge_buf);
    }
}

void gt86_defi_ui_toggle_page(void)
{
    gt86_defi_ui_set_page((s_current_page == 1) ? 2 : 1);
}

uint8_t gt86_defi_ui_get_page(void)
{
    return s_current_page;
}

#if defined(LVGL_LIVE_PREVIEW) || defined(__EMSCRIPTEN__)
static lv_timer_t *s_preview_3w_timer = NULL;
static uint32_t s_preview_3w_tick = 0;

static void preview_3w_sim_timer_cb(lv_timer_t *t)
{
    (void)t;
    const uint32_t period = 200U; /* 10s cycle at 20Hz */
    uint32_t pos = s_preview_3w_tick % period;
    uint32_t half = period / 2U;
    float phase = (pos < half) ? ((float)pos / (float)half)
                               : ((float)(period - pos) / (float)half);

    gt86_telemetry_3w_t d;
    d.water_temp     = 88.0f + 14.0f * phase;
    d.oil_temp       = 100.0f + 18.0f * phase;
    d.oil_press      = 2.1f + 4.5f * phase;
    d.inst_fuel      = 9.2f + 8.6f * phase;
    d.avg_fuel       = 11.4f + 0.6f * phase;
    d.fuel_level_pct = (uint8_t)(76U - (uint32_t)(phase * 10.0f));
    d.trip_a         = 142.8f + (float)s_preview_3w_tick * 0.01f;
    d.slip_ratio     = 0.4f + 6.2f * phase;
    d.wheel_spd_fl   = (uint16_t)(82 + (int)(28.0f * phase));
    d.wheel_spd_fr   = d.wheel_spd_fl;
    d.wheel_spd_rl   = d.wheel_spd_fl + (uint16_t)(phase * 4.0f);
    d.wheel_spd_rr   = d.wheel_spd_rl;
    d.battery_volt   = 14.1f + 0.2f * phase;
    d.trc_state      = (d.slip_ratio >= 5.0f) ? "VSC SPT" : "NORMAL";

    if (s_preview_3w_tick > 0 && (s_preview_3w_tick % 120U) == 0U) {
        gt86_defi_ui_toggle_page();
    }
    gt86_defi_ui_update(&d);
    s_preview_3w_tick++;
}

void gt86_ui_3w_live_preview_start(void)
{
    gt86_defi_ui_init(lv_screen_active(), GT86_DISP_316_820x320);
    if (!s_preview_3w_timer) {
        s_preview_3w_timer = lv_timer_create(preview_3w_sim_timer_cb, 50, NULL);
    }
}

#ifdef CONFIG_GT86_DISPLAY_3W_820X320
__attribute__((weak)) void lvgl_live_preview_init(void)
{
    gt86_ui_3w_live_preview_start();
}
#endif
#endif /* LVGL_LIVE_PREVIEW || __EMSCRIPTEN__ */
