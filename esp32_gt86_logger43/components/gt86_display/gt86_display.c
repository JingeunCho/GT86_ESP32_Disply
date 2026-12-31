/**
 * @file gt86_display.c
 * @brief ESP32-S3 / ESP32-P4 4.3" RGB LCD Driver & LVGL FreeRTOS Integration
 */

#include "gt86_display.h"
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"
#if __has_include("esp_system.h")
  #include "esp_system.h"
#endif
#if __has_include("esp_attr.h")
  #include "esp_attr.h"
#endif
#if __has_include("esp_heap_caps.h")
  #include "esp_heap_caps.h"
#endif
#ifndef IRAM_ATTR
  #define IRAM_ATTR
#endif
#include "driver/gpio.h"
#if __has_include("driver/ledc.h")
  #include "driver/ledc.h"
#endif
#if __has_include("driver/i2c_master.h")
  #include "driver/i2c_master.h"
  #define GT86_HAS_I2C_MASTER 1
#endif
#include "gt86_settings.h"
#include "gt86_can.h"
#include "gt86_ble.h"

/* Weak external linkage hooks for multi-domain actions */
esp_err_t gt86_trip_switch(uint8_t trip_idx) __attribute__((weak));
esp_err_t gt86_trip_reset_active(void) __attribute__((weak));
esp_err_t gt86_engine_reset_peaks(void) __attribute__((weak));
void gt86_ble_set_drivetrain_config(const uint16_t gear_ratio_m[6],
                                    uint16_t final_drive_m,
                                    uint16_t tire_width_mm,
                                    uint8_t tire_aspect_pct,
                                    uint8_t tire_rim_in) __attribute__((weak));
void gt86_trip_set_auto_reset_mode(int mode) __attribute__((weak));
esp_err_t gt86_engine_set_thresholds(float water_caution_c, float water_danger_c,
                                     float oil_temp_caution_c, float oil_temp_danger_c,
                                     float oil_press_caution_bar, float oil_press_danger_bar) __attribute__((weak));
esp_err_t gt86_trip_fuel_set_fuel_thresholds(uint8_t warn_pct, uint8_t danger_pct) __attribute__((weak));
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
esp_err_t gt86_engine_clear_oil_press_sensor(void) __attribute__((weak));
esp_err_t gt86_engine_reset_live_state(void) __attribute__((weak));
esp_err_t gt86_trip_fuel_reset_live(void) __attribute__((weak));
#endif

#if __has_include("esp_lcd_panel_rgb.h")
  #include "esp_lcd_panel_rgb.h"
  #include "esp_lcd_panel_ops.h"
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

static const char *TAG = "GT86_DISP";

static SemaphoreHandle_t s_lvgl_mutex = NULL;
static TaskHandle_t s_lvgl_task_handle = NULL;
static bool s_display_initialized = false;

#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
static lv_display_t *s_lv_display = NULL;
#if defined(GT86_HAS_I2C_MASTER)
static lv_indev_t *s_lv_indev = NULL;
#endif
#else
static lv_disp_drv_t s_disp_drv;
static lv_disp_draw_buf_t s_disp_buf;
#if defined(GT86_HAS_I2C_MASTER)
static lv_indev_drv_t s_indev_drv;
#endif
#endif

/* RGB Panel Handle */
#if __has_include("esp_lcd_panel_rgb.h")
static esp_lcd_panel_handle_t s_panel_handle = NULL;

static bool IRAM_ATTR on_vsync_event(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t *edata, void *user_ctx)
{
    (void)panel;
    (void)edata;
    BaseType_t need_yield = pdFALSE;
#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
    lv_display_t *disp = user_ctx ? (lv_display_t *)user_ctx : s_lv_display;
    if (disp) {
        lv_display_flush_ready(disp);
    }
#else
    lv_disp_drv_t *drv = (lv_disp_drv_t *)user_ctx;
    if (drv) {
        lv_disp_flush_ready(drv);
    }
#endif
    return (need_yield == pdTRUE);
}

typedef struct {
    const esp_lcd_rgb_panel_config_t *cfg;
    SemaphoreHandle_t                 done_sem;
    esp_err_t                         ret;
} rgb_panel_init_ctx_t;

static void rgb_panel_init_core1_task(void *arg)
{
    rgb_panel_init_ctx_t *ctx = (rgb_panel_init_ctx_t *)arg;
    ctx->ret = esp_lcd_new_rgb_panel(ctx->cfg, &s_panel_handle);
    if (ctx->ret == ESP_OK && s_panel_handle) {
        esp_lcd_panel_reset(s_panel_handle);
        esp_lcd_panel_init(s_panel_handle);
    }
    xSemaphoreGive(ctx->done_sem);
    vTaskDelete(NULL);
}
#endif

#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
/* Quantized RGB565 bit-shift dimmer levels (replaces full-screen LVGL alpha-blending overlay) */
typedef enum {
    SW_DIM_0    = 0,
    SW_DIM_12_5 = 1,
    SW_DIM_25   = 2,
    SW_DIM_37_5 = 3,
    SW_DIM_50   = 4,
    SW_DIM_62_5 = 5,
    SW_DIM_75   = 6,
    SW_DIM_100  = 7,
} sw_dim_level_t;

static volatile sw_dim_level_t s_sw_dim_level = SW_DIM_100;
static uint8_t s_last_dimmer_pct = 255;
static uint32_t s_last_dim_inval_tick = 0;
static bool s_dim_inval_tick_valid = false;
static volatile bool s_fade_active = false;

static sw_dim_level_t pct_to_sw_dim_level(uint8_t pct)
{
    if (pct == 0)  return SW_DIM_0;
    if (pct >= 85) return SW_DIM_100;
    if (pct >= 70) return SW_DIM_75;
    if (pct >= 56) return SW_DIM_62_5;
    if (pct >= 44) return SW_DIM_50;
    if (pct >= 30) return SW_DIM_37_5;
    if (pct >= 18) return SW_DIM_25;
    return SW_DIM_12_5;
}

static inline uint16_t dim_rgb565_px(uint16_t c, sw_dim_level_t lvl)
{
    switch (lvl) {
        case SW_DIM_0:    return 0;
        case SW_DIM_12_5: return (uint16_t)((c >> 3) & 0x18E3U);
        case SW_DIM_25:   return (uint16_t)((c >> 2) & 0x39E7U);
        case SW_DIM_37_5: return (uint16_t)(((c >> 2) & 0x39E7U) + ((c >> 3) & 0x18E3U));
        case SW_DIM_50:   return (uint16_t)((c >> 1) & 0x7BEFU);
        case SW_DIM_62_5: return (uint16_t)(((c >> 1) & 0x7BEFU) + ((c >> 3) & 0x18E3U));
        case SW_DIM_75:   return (uint16_t)(((c >> 1) & 0x7BEFU) + ((c >> 2) & 0x39E7U));
        default:          return c;
    }
}

static void apply_sw_dim_rgb565(uint16_t *px, size_t count)
{
    sw_dim_level_t lvl = s_sw_dim_level;
    if (lvl >= SW_DIM_100 || !px || count == 0) {
        return;
    }
    if (lvl == SW_DIM_0) {
        memset(px, 0, count * sizeof(uint16_t));
        return;
    }

    size_t i = 0;
    if (((uintptr_t)px & 3U) == 0U) {
        uint32_t *px32 = (uint32_t *)px;
        size_t count32 = count >> 1;
        switch (lvl) {
            case SW_DIM_12_5:
                for (size_t j = 0; j < count32; j++) {
                    uint32_t v = px32[j];
                    if (v) px32[j] = (v >> 3) & 0x18E318E3UL;
                }
                break;
            case SW_DIM_25:
                for (size_t j = 0; j < count32; j++) {
                    uint32_t v = px32[j];
                    if (v) px32[j] = (v >> 2) & 0x39E739E7UL;
                }
                break;
            case SW_DIM_37_5:
                for (size_t j = 0; j < count32; j++) {
                    uint32_t v = px32[j];
                    if (v) px32[j] = ((v >> 2) & 0x39E739E7UL) + ((v >> 3) & 0x18E318E3UL);
                }
                break;
            case SW_DIM_50:
                for (size_t j = 0; j < count32; j++) {
                    uint32_t v = px32[j];
                    if (v) px32[j] = (v >> 1) & 0x7BEF7BEFUL;
                }
                break;
            case SW_DIM_62_5:
                for (size_t j = 0; j < count32; j++) {
                    uint32_t v = px32[j];
                    if (v) px32[j] = ((v >> 1) & 0x7BEF7BEFUL) + ((v >> 3) & 0x18E318E3UL);
                }
                break;
            case SW_DIM_75:
                for (size_t j = 0; j < count32; j++) {
                    uint32_t v = px32[j];
                    if (v) px32[j] = ((v >> 1) & 0x7BEF7BEFUL) + ((v >> 2) & 0x39E739E7UL);
                }
                break;
            default:
                break;
        }
        i = count32 << 1;
    }
    for (; i < count; i++) {
        uint16_t c = px[i];
        if (c) px[i] = dim_rgb565_px(c, lvl);
    }
}
#endif

/* LVGL Flush Callback */
#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
#if __has_include("esp_lcd_panel_rgb.h")
    if (s_panel_handle) {
        int offsetx1 = area->x1;
        int offsetx2 = area->x2;
        int offsety1 = area->y1;
        int offsety2 = area->y2;
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
        size_t px_count = (size_t)(offsetx2 - offsetx1 + 1) * (size_t)(offsety2 - offsety1 + 1);
        apply_sw_dim_rgb565((uint16_t *)px_map, px_count);
#endif
        if (esp_lcd_panel_draw_bitmap(s_panel_handle, offsetx1, offsety1, offsetx2 + 1, offsety2 + 1, px_map) != ESP_OK) {
            lv_display_flush_ready(disp);
        }
    } else {
        lv_display_flush_ready(disp);
    }
#else
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
#endif
}
#else
static void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map)
{
#if __has_include("esp_lcd_panel_rgb.h")
    if (s_panel_handle) {
        int offsetx1 = area->x1;
        int offsetx2 = area->x2;
        int offsety1 = area->y1;
        int offsety2 = area->y2;
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
        size_t px_count = (size_t)(offsetx2 - offsetx1 + 1) * (size_t)(offsety2 - offsety1 + 1);
        apply_sw_dim_rgb565((uint16_t *)color_map, px_count);
#endif
        if (esp_lcd_panel_draw_bitmap(s_panel_handle, offsetx1, offsety1, offsetx2 + 1, offsety2 + 1, color_map) != ESP_OK) {
            lv_disp_flush_ready(drv);
        }
    } else {
        lv_disp_flush_ready(drv);
    }
#else
    (void)area;
    (void)color_map;
    lv_disp_flush_ready(drv);
#endif
}
#endif

#define GT86_LVGL_TICK_PERIOD_MS     5

static esp_timer_handle_t s_lvgl_tick_timer = NULL;
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
static void apply_software_dimmer_locked(uint8_t pct)
{
    if (pct > 100) pct = 100;
    sw_dim_level_t new_lvl = pct_to_sw_dim_level(pct);
    if (new_lvl != s_sw_dim_level) {
        /* Throttle intermediate full-screen 800x480 invalidations during 300-400ms fades
         * to prevent back-to-back PSRAM flushes; always apply immediately once settled or at 0%. */
        if (s_fade_active && new_lvl != SW_DIM_0 &&
            s_dim_inval_tick_valid && lv_tick_elaps(s_last_dim_inval_tick) < 100U) {
            return;
        }
        s_sw_dim_level = new_lvl;
        s_last_dim_inval_tick = lv_tick_get();
        s_dim_inval_tick_valid = true;
#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
        lv_obj_t *scr = lv_screen_active();
#else
        lv_obj_t *scr = lv_scr_act();
#endif
        if (scr) {
            lv_obj_invalidate(scr);
        }
    }
    s_last_dimmer_pct = pct;
}
#endif

static void lvgl_tick_timer_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(GT86_LVGL_TICK_PERIOD_MS);
}

static void lvgl_port_task(void *arg)
{
    ESP_LOGI(TAG, "LVGL render task started (Adaptive Low-Power Delay)");
    while (1) {
        uint32_t task_delay_ms = 10;
        if (xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
            uint8_t target_pct = gt86_display_get_backlight();
            if (s_last_dimmer_pct != target_pct) {
                apply_software_dimmer_locked(target_pct);
            }
#endif
            task_delay_ms = lv_timer_handler();
            xSemaphoreGive(s_lvgl_mutex);
        }
        /* Bound sleep interval: min 5ms for responsive swipe animations, max 30ms (33 Hz) */
        if (task_delay_ms > 30) task_delay_ms = 30;
        if (task_delay_ms < 5)  task_delay_ms = 5;
        vTaskDelay(pdMS_TO_TICKS(task_delay_ms));
    }
}

#define WAVESHARE_I2C_SDA_GPIO       8
#define WAVESHARE_I2C_SCL_GPIO       9
#define WAVESHARE_CH422G_ADDR_SET    0x24
#define WAVESHARE_CH422G_ADDR_IO     0x38
#define WAVESHARE_CH422G_BL_BIT      0x04 /* EXIO2: Backlight Power Rail */
#define WAVESHARE_CH422G_SD_CS_BIT   0x10 /* EXIO4: MicroSD SPI Chip Select (Active LOW) */
#define WAVESHARE_CH422G_USB_SEL_BIT 0x20 /* EXIO5: HIGH=CAN, LOW=USB */
#define WAVESHARE_GT911_RST_BIT      0x02 /* EXIO1: GT911 Touch Reset */
#define WAVESHARE_GT911_INT_GPIO     GPIO_NUM_4
#define WAVESHARE_GT911_ADDR_PRIMARY 0x5D
#define WAVESHARE_GT911_ADDR_ALT     0x14
#define GT911_REG_PRODUCT_ID         0x8140
#define GT911_REG_TOUCH_STATUS       0x814E
#define GT911_REG_POINT1_DATA        0x814F

static uint8_t s_waveshare_ch422g_io = 0x3E;
static bool    s_waveshare_i2c_ready = false;
#if defined(GT86_HAS_I2C_MASTER)
static SemaphoreHandle_t s_i2c_mutex = NULL;
static i2c_master_bus_handle_t s_i2c_bus = NULL;
static i2c_master_dev_handle_t s_ch422g_set_dev = NULL;
static i2c_master_dev_handle_t s_ch422g_io_dev = NULL;
static i2c_master_dev_handle_t s_gt911_dev = NULL;
static uint8_t s_gt911_addr = 0;

static esp_err_t waveshare_ch422g_set_io_bit(uint8_t bit_mask, bool high)
{
    esp_err_t ret = ESP_ERR_INVALID_STATE;
    if (!s_waveshare_i2c_ready || !s_i2c_mutex || !s_ch422g_io_dev) {
        return ret;
    }
    if (xSemaphoreTake(s_i2c_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        if (high) {
            s_waveshare_ch422g_io |= bit_mask;
        } else {
            s_waveshare_ch422g_io &= (uint8_t)~bit_mask;
        }
        ret = i2c_master_transmit(s_ch422g_io_dev, &s_waveshare_ch422g_io, 1, 20);
        xSemaphoreGive(s_i2c_mutex);
    }
    return ret;
}
#endif

/* ============================================================================
 * Hardware Backlight PWM Driver (LEDC + CH422G + Software Ramp)
 * Supports Waveshare ESP32-S3-Touch-LCD-4.3 & Sunton ESP32-8048S043 (GPIO 2)
 * ============================================================================ */
#define BACKLIGHT_LEDC_TIMER    LEDC_TIMER_0
#define BACKLIGHT_LEDC_MODE     LEDC_LOW_SPEED_MODE
#define BACKLIGHT_LEDC_CHANNEL  LEDC_CHANNEL_0
#define BACKLIGHT_LEDC_DUTY_RES LEDC_TIMER_10_BIT /* 0..1023 (1024 levels) */
#if defined(LCD_BK_LIGHT_RS485_FB) && (LCD_BK_LIGHT_RS485_FB == 1)
#define BACKLIGHT_LEDC_FREQ_HZ  2000              /* 2 kHz: smooth through R11(10k)+C11(1uF) 16Hz LPF & SP3485 */
#else
#define BACKLIGHT_LEDC_FREQ_HZ  5000              /* 5 kHz flicker-free */
#endif

static bool s_ledc_initialized = false;
static int  s_backlight_gpio   = LCD_PIN_BK_LIGHT; /* >= 0 for PWM/GPIO pin, -1 for CH422G EXIO2 */
static volatile uint8_t s_current_brightness = 85;

typedef struct {
    uint8_t  start_pct;
    uint8_t  target_pct;
    uint32_t total_steps;
    uint32_t current_step;
} backlight_fade_ctx_t;

static backlight_fade_ctx_t s_fade_ctx;
static esp_timer_handle_t   s_fade_timer = NULL;

#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
static void waveshare_set_backlight_enable(bool enable)
{
#if defined(GT86_HAS_I2C_MASTER)
    static int8_t s_bl_en_cached = -1;
    int8_t req = enable ? 1 : 0;
    if (s_bl_en_cached == req) {
        return;
    }
    if (waveshare_ch422g_set_io_bit(WAVESHARE_CH422G_BL_BIT, enable) == ESP_OK) {
        s_bl_en_cached = req;
    }
#else
    (void)enable;
#endif
}
#endif

static uint32_t backlight_pct_to_duty(uint8_t pct)
{
    if (pct >= 100) return 1023U;
    if (pct == 0)   return 0U;
#if defined(LCD_BK_LIGHT_RS485_FB) && (LCD_BK_LIGHT_RS485_FB == 1)
    /* Waveshare 4.3B RS485 B -> BL pad (AP3032 FB) charge-balance compensation:
     * IO44=HIGH -> SP3485 Hi-Z -> B=0V via R63(10k) (discharge R=20k) -> 100% brightness
     * IO44=LOW  -> SP3485 drives B~4.0-4.4V (charge R=10k) -> FB >= 0.20V -> 0% brightness
     * Hardware-calibrated span: remap UI 10..100% onto previous 20..100% effective range
     * so 10% sits cleanly at minimum visible brightness without blanking out. */
    float eff_pct = (pct <= 10U)
        ? 20.0f
        : (20.0f + ((float)(pct - 10U) * 80.0f) / 90.0f);
    float target_v = 3.10f * (1.0f - (eff_pct / 100.0f));
    float r = target_v / 4.0f;
    if (r < 0.0f) r = 0.0f;
    if (r > 0.95f) r = 0.95f;
    float d = (2.0f - 2.0f * r) / (2.0f - r);
    int32_t duty = (int32_t)(d * 1023.0f + 0.5f);
    if (duty < 0) duty = 0;
    if (duty > 1023) duty = 1023;
    return (uint32_t)duty;
#else
    return ((uint32_t)pct * 1023U) / 100U;
#endif
}

static void apply_hardware_backlight_duty(uint8_t pct)
{
    if (pct > 100) pct = 100;

#if defined(LCD_PIN_BK_LIGHT) && (LCD_PIN_BK_LIGHT >= 0)
#if __has_include("driver/ledc.h")
    if (s_ledc_initialized) {
        uint32_t duty = backlight_pct_to_duty(pct);
        ledc_set_duty(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, duty);
        ledc_update_duty(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL);
        return;
    }
#endif
    gpio_set_level((gpio_num_t)LCD_PIN_BK_LIGHT, (pct > 0) ? 1 : 0);
#else
    /* Waveshare 4.3/4.3B: LCD_PIN_BK_LIGHT < 0; control EXIO2 only, never touch GPIO 2 (LCD R1) */
    waveshare_set_backlight_enable(pct > 0);
#endif
}

static void backlight_timer_step_cb(void *arg)
{
    (void)arg;
    s_fade_ctx.current_step++;
    if (s_fade_ctx.current_step >= s_fade_ctx.total_steps) {
        s_current_brightness = s_fade_ctx.target_pct;
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
        s_fade_active = false;
#endif
        apply_hardware_backlight_duty(s_current_brightness);
        if (s_fade_timer) {
            esp_timer_stop(s_fade_timer);
        }
        ESP_LOGD(TAG, "Backlight smooth fade reached target: %d%%", s_current_brightness);
    } else {
        int32_t diff = (int32_t)s_fade_ctx.target_pct - (int32_t)s_fade_ctx.start_pct;
        int32_t val = (int32_t)s_fade_ctx.start_pct + (diff * (int32_t)s_fade_ctx.current_step) / (int32_t)s_fade_ctx.total_steps;
        if (val < 0) val = 0;
        if (val > 100) val = 100;
        s_current_brightness = (uint8_t)val;
        apply_hardware_backlight_duty(s_current_brightness);
    }
}

static void init_backlight_hardware(void)
{
#if defined(LCD_PIN_BK_LIGHT) && (LCD_PIN_BK_LIGHT >= 0)
    s_backlight_gpio = LCD_PIN_BK_LIGHT;

#if __has_include("driver/ledc.h")
    ledc_timer_config_t timer_conf = {
        .speed_mode       = BACKLIGHT_LEDC_MODE,
        .timer_num        = BACKLIGHT_LEDC_TIMER,
        .duty_resolution  = BACKLIGHT_LEDC_DUTY_RES,
        .freq_hz          = BACKLIGHT_LEDC_FREQ_HZ,
        .clk_cfg          = LEDC_AUTO_CLK
    };
    if (ledc_timer_config(&timer_conf) == ESP_OK) {
        ledc_channel_config_t ch_conf = {
            .gpio_num   = s_backlight_gpio,
            .speed_mode = BACKLIGHT_LEDC_MODE,
            .channel    = BACKLIGHT_LEDC_CHANNEL,
            .intr_type  = LEDC_INTR_DISABLE,
            .timer_sel  = BACKLIGHT_LEDC_TIMER,
            .duty       = 1023, /* Start at 100% brightness until saved setting is applied */
            .hpoint     = 0
        };
        if (ledc_channel_config(&ch_conf) == ESP_OK) {
            ledc_fade_func_install(0);
            s_ledc_initialized = true;
            ESP_LOGI(TAG, "Backlight hardware LEDC PWM initialized on GPIO %d (%d Hz, 10-bit)",
                     s_backlight_gpio, BACKLIGHT_LEDC_FREQ_HZ);
        }
    }
#endif

    if (!s_ledc_initialized) {
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << LCD_PIN_BK_LIGHT),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&io_conf);
    }
#else
    /* Waveshare 4.3/4.3B: LCD_PIN_BK_LIGHT < 0; GPIO 2 is LCD R1 (DATA12).
     * Backlight enable is controlled via CH422G EXIO2, so do not configure LEDC or GPIO 2. */
    s_backlight_gpio = -1;
    s_ledc_initialized = false;
    ESP_LOGI(TAG, "Backlight controlled via CH422G EXIO2 (LCD_PIN_BK_LIGHT=%d, GPIO 2 preserved for LCD R1)", s_backlight_gpio);
#endif
}

static void on_headlight_state_sync_cb(bool lights_on, void *user_ctx)
{
    (void)user_ctx;
    gt86_display_set_headlight_ui_state(lights_on);
}

static void waveshare_init_bsp(void)
{
#if defined(GT86_HAS_I2C_MASTER)
    if (!s_i2c_mutex) {
        s_i2c_mutex = xSemaphoreCreateMutex();
        if (!s_i2c_mutex) {
            ESP_LOGE(TAG, "Failed to create I2C mutex");
            return;
        }
    }

    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = WAVESHARE_I2C_SDA_GPIO,
        .scl_io_num = WAVESHARE_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&bus_cfg, &s_i2c_bus) == ESP_OK) {
        const i2c_device_config_t set_dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = WAVESHARE_CH422G_ADDR_SET,
            .scl_speed_hz = 100000,
        };
        const i2c_device_config_t io_dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = WAVESHARE_CH422G_ADDR_IO,
            .scl_speed_hz = 100000,
        };
        if (i2c_master_bus_add_device(s_i2c_bus, &set_dev_cfg, &s_ch422g_set_dev) == ESP_OK &&
            i2c_master_bus_add_device(s_i2c_bus, &io_dev_cfg, &s_ch422g_io_dev) == ESP_OK) {
            if (xSemaphoreTake(s_i2c_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                /* 1. Set CH422G to output mode */
                uint8_t set_cmd = 0x01;
                i2c_master_transmit(s_ch422g_set_dev, &set_cmd, 1, 50);

                /* 2. Set EXIO1(TP_RST), EXIO2(BL), EXIO3(LCD_RST), EXIO4(SD_CS) HIGH.
                 *    On Waveshare 4.3B, CAN uses dedicated GPIO15/16 (EXIO5 is DI1),
                 *    so keep EXIO5 LOW (0x1E) and allow USB + CAN concurrently. */
                s_waveshare_ch422g_io = 0x1E;
                esp_err_t ret = i2c_master_transmit(s_ch422g_io_dev, &s_waveshare_ch422g_io, 1, 50);
                if (ret == ESP_OK) {
                    s_waveshare_i2c_ready = true;
                    ESP_LOGI(TAG, "Waveshare 4.3B CH422G Expander initialized: LCD/BL enabled, USB+CAN active");
                }
                xSemaphoreGive(s_i2c_mutex);
            }
        }
    }
#endif
}

#if defined(GT86_HAS_I2C_MASTER)
static esp_err_t gt911_i2c_read_reg(uint8_t dev_addr, uint16_t reg, uint8_t *buf, size_t len)
{
    (void)dev_addr;
    uint8_t reg_be[2] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFU) };
    esp_err_t ret = ESP_ERR_INVALID_STATE;
    if (s_i2c_mutex && s_gt911_dev && xSemaphoreTake(s_i2c_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        ret = i2c_master_transmit_receive(s_gt911_dev, reg_be, sizeof(reg_be), buf, len, 30);
        xSemaphoreGive(s_i2c_mutex);
    }
    return ret;
}

static esp_err_t gt911_i2c_write_reg_u8(uint8_t dev_addr, uint16_t reg, uint8_t val)
{
    (void)dev_addr;
    uint8_t tx[3] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFU), val };
    esp_err_t ret = ESP_ERR_INVALID_STATE;
    if (s_i2c_mutex && s_gt911_dev && xSemaphoreTake(s_i2c_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        ret = i2c_master_transmit(s_gt911_dev, tx, sizeof(tx), 30);
        xSemaphoreGive(s_i2c_mutex);
    }
    return ret;
}

static bool gt911_touch_init(void)
{
    if (!s_waveshare_i2c_ready || !s_i2c_mutex || !s_i2c_bus) {
        ESP_LOGW(TAG, "GT911 touch probe skipped: Waveshare I2C/CH422G not ready");
        return false;
    }

    /* Hardware reset sequence selecting I2C address 0x5D (INT=LOW during RST rising edge) */
    gpio_config_t int_conf = {
        .pin_bit_mask = (1ULL << WAVESHARE_GT911_INT_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_conf);
    gpio_set_level(WAVESHARE_GT911_INT_GPIO, 0);

    (void)waveshare_ch422g_set_io_bit(WAVESHARE_GT911_RST_BIT, false);
    vTaskDelay(pdMS_TO_TICKS(10));

    (void)waveshare_ch422g_set_io_bit(WAVESHARE_GT911_RST_BIT, true);
    vTaskDelay(pdMS_TO_TICKS(10));

    int_conf.mode = GPIO_MODE_INPUT;
    gpio_config(&int_conf);
    vTaskDelay(pdMS_TO_TICKS(50));

    static const uint8_t probe_addrs[2] = { WAVESHARE_GT911_ADDR_PRIMARY, WAVESHARE_GT911_ADDR_ALT };
    s_gt911_addr = 0;
    for (size_t i = 0; i < 2; i++) {
        esp_err_t probe_ret = ESP_ERR_INVALID_STATE;
        if (xSemaphoreTake(s_i2c_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            probe_ret = i2c_master_probe(s_i2c_bus, probe_addrs[i], 30);
            xSemaphoreGive(s_i2c_mutex);
        }
        if (probe_ret != ESP_OK) {
            continue;
        }
        const i2c_device_config_t gt911_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = probe_addrs[i],
            .scl_speed_hz = 100000,
        };
        if (i2c_master_bus_add_device(s_i2c_bus, &gt911_cfg, &s_gt911_dev) != ESP_OK) {
            s_gt911_dev = NULL;
            continue;
        }
        uint8_t pid[4] = {0};
        if (gt911_i2c_read_reg(probe_addrs[i], GT911_REG_PRODUCT_ID, pid, sizeof(pid)) == ESP_OK) {
            s_gt911_addr = probe_addrs[i];
            char pid_str[5] = {0};
            for (size_t j = 0; j < 4; j++) {
                if (pid[j] == 0) {
                    break;
                }
                pid_str[j] = (pid[j] >= 0x20 && pid[j] <= 0x7E) ? (char)pid[j] : '?';
            }
            ESP_LOGI(TAG, "GT911 touch controller detected at 0x%02X (Product ID: %s [%02X %02X %02X %02X])",
                     s_gt911_addr, pid_str, pid[0], pid[1], pid[2], pid[3]);
            break;
        }
        i2c_master_bus_rm_device(s_gt911_dev);
        s_gt911_dev = NULL;
    }

    if (s_gt911_addr == 0) {
        ESP_LOGW(TAG, "GT911 touch controller not detected at 0x%02X or 0x%02X; lv_indev skipped",
                 WAVESHARE_GT911_ADDR_PRIMARY, WAVESHARE_GT911_ADDR_ALT);
        return false;
    }
    return true;
}

static void gt911_touch_read_cb_impl(lv_indev_data_t *data)
{
    static bool s_touch_pressed = false;
    static int16_t s_touch_x = 0;
    static int16_t s_touch_y = 0;

    if (!data) {
        return;
    }

    if (s_gt911_addr != 0) {
        uint8_t status = 0;
        if (gt911_i2c_read_reg(s_gt911_addr, GT911_REG_TOUCH_STATUS, &status, 1) == ESP_OK) {
            if (status & 0x80U) {
                uint8_t touch_cnt = status & 0x0FU;
                if (touch_cnt > 0U) {
                    uint8_t pt[5] = {0};
                    if (gt911_i2c_read_reg(s_gt911_addr, GT911_REG_POINT1_DATA, pt, sizeof(pt)) == ESP_OK) {
                        uint16_t raw_x = (uint16_t)pt[1] | ((uint16_t)pt[2] << 8);
                        uint16_t raw_y = (uint16_t)pt[3] | ((uint16_t)pt[4] << 8);
                        if (raw_x >= (uint16_t)LCD_H_RES) {
                            raw_x = (uint16_t)(LCD_H_RES - 1);
                        }
                        if (raw_y >= (uint16_t)LCD_V_RES) {
                            raw_y = (uint16_t)(LCD_V_RES - 1);
                        }
                        s_touch_x = (int16_t)raw_x;
                        s_touch_y = (int16_t)raw_y;
                        s_touch_pressed = true;
                    }
                } else {
                    s_touch_pressed = false;
                }
                (void)gt911_i2c_write_reg_u8(s_gt911_addr, GT911_REG_TOUCH_STATUS, 0x00U);
            }
        }
    }

    data->point.x = s_touch_x;
    data->point.y = s_touch_y;
    data->state = s_touch_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
static void gt911_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    gt911_touch_read_cb_impl(data);
}
#else
static void gt911_touch_read_cb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;
    gt911_touch_read_cb_impl(data);
}
#endif
#endif /* GT86_HAS_I2C_MASTER */

/* ============================================================================
 * Settings Control Center UI Event Handlers
 * Binds UI tileview interactions to NVS settings subsystem and vehicle domains
 * ============================================================================ */
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
static bool s_headlight_ui_toggling = false;

static void on_display_brightness_changed(uint8_t brightness_pct, bool is_night)
{
    (void)is_night;
    /* Unified single brightness: keep day & night NVS values synced so backlight is always consistent */
    gt86_settings_set_day_brightness(brightness_pct);
    gt86_settings_set_night_brightness(brightness_pct);
    gt86_display_set_backlight_fade(brightness_pct, 200);
}

static void on_display_headlights_toggled(bool headlights_on)
{
    s_headlight_ui_toggling = true;
    gt86_settings_set_headlight_state(headlights_on);
    s_headlight_ui_toggling = false;
}

__attribute__((weak)) void gt86_app_on_wot_tile_changed(bool active) { (void)active; }
__attribute__((weak)) void gt86_app_on_wot_manual_toggle(void) {}
__attribute__((weak)) void gt86_app_on_wot_auto_toggle(void) {}
__attribute__((weak)) void gt86_app_on_wot_wifi_toggle(void) {}
__attribute__((weak)) void gt86_app_on_wot_logs_refresh(void) {}
__attribute__((weak)) void gt86_app_on_wot_log_delete(const char *filename) { (void)filename; }
__attribute__((weak)) void gt86_app_on_wifi_auto_off_changed(uint8_t mode) { (void)mode; }
__attribute__((weak)) void gt86_app_on_usb_disk_toggle(void) {}
__attribute__((weak)) void gt86_app_on_sniffer_enter(void) {}
__attribute__((weak)) void gt86_app_on_sniffer_exit(void) {}
__attribute__((weak)) void gt86_app_on_sniffer_rec_toggle(void) {}
__attribute__((weak)) void gt86_app_on_sniffer_filter_changed(uint8_t mode) { (void)mode; }
__attribute__((weak)) void gt86_app_on_sniffer_format_changed(uint8_t mode) { (void)mode; }
__attribute__((weak)) void gt86_app_request_reboot(void)
{
#if __has_include("esp_system.h")
    esp_restart();
#endif
}

static void on_display_tile_changed(uint8_t tile_index)
{
    if (tile_index == GT86_TILE_GAUGES) {
        uint8_t target = gt86_settings_get_current_brightness();
        if (gt86_display_get_backlight() != target) {
            gt86_display_set_backlight_fade(target, 300);
        }
    }
    gt86_app_on_wot_tile_changed(tile_index == GT86_TILE_WOT);
}

static void on_display_wot_manual_toggle(void)
{
    gt86_app_on_wot_manual_toggle();
}

static void on_display_wot_auto_toggle(void)
{
    gt86_app_on_wot_auto_toggle();
}

static void on_display_wot_wifi_toggle(void)
{
    gt86_app_on_wot_wifi_toggle();
}

static void on_display_wot_logs_refresh(void)
{
    gt86_app_on_wot_logs_refresh();
}

static void on_display_wot_log_delete(const char *filename)
{
    gt86_app_on_wot_log_delete(filename);
}

static void on_display_wifi_auto_off_changed(uint8_t mode)
{
    gt86_settings_set_wifi_auto_off(mode);
    gt86_app_on_wifi_auto_off_changed(mode);
}

static void on_display_usb_disk_toggle(void)
{
    gt86_app_on_usb_disk_toggle();
}

static void on_display_sniffer_enter(void)
{
    gt86_app_on_sniffer_enter();
}

static void on_display_sniffer_exit(void)
{
    gt86_app_on_sniffer_exit();
}

static void on_display_sniffer_rec_toggle(void)
{
    gt86_app_on_sniffer_rec_toggle();
}

static void on_display_sniffer_filter_changed(uint8_t mode)
{
    gt86_app_on_sniffer_filter_changed(mode);
}

static void on_display_sniffer_format_changed(uint8_t mode)
{
    gt86_app_on_sniffer_format_changed(mode);
}

static void on_display_ble_toggled(bool enabled)
{
    gt86_settings_set_ble_enabled(enabled ? 1 : 0);
    gt86_ble_set_enabled(enabled);
}

static void on_display_wifi_toggled(bool enabled)
{
    gt86_settings_set_wifi_enabled(enabled ? 1 : 0);
}

static esp_timer_handle_t s_usb_reboot_timer = NULL;

static void usb_flash_reboot_timer_cb(void *arg)
{
    (void)arg;
    ESP_LOGW(TAG, "Requesting Core 0 NVS flush & reboot to apply USB Flash / CAN hardware mux on GPIO19/20...");
    gt86_app_request_reboot();
}

static void on_display_usb_flash_toggled(bool enabled)
{
    gt86_settings_set_usb_enabled(enabled ? 1 : 0);
    gt86_display_set_usb_mode(enabled);
    if (!s_usb_reboot_timer) {
        const esp_timer_create_args_t targs = {
            .callback = &usb_flash_reboot_timer_cb,
            .name     = "usb_reboot",
        };
        if (esp_timer_create(&targs, &s_usb_reboot_timer) == ESP_OK) {
            esp_timer_start_once(s_usb_reboot_timer, 150 * 1000ULL);
        }
    } else {
        esp_timer_stop(s_usb_reboot_timer);
        esp_timer_start_once(s_usb_reboot_timer, 150 * 1000ULL);
    }
}

#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
static void on_display_can_sim_toggled(bool enabled)
{
    gt86_settings_set_sim_enabled(enabled ? 1 : 0);
    gt86_can_set_obd_poll_enabled(!enabled);
    if (enabled) {
        gt86_can_sim_start_default();
        gt86_can_sim_set_auto_cycle(true, 15000);
    } else {
        gt86_can_sim_stop();
        if (gt86_engine_reset_live_state) {
            gt86_engine_reset_live_state();
        } else if (gt86_engine_clear_oil_press_sensor) {
            gt86_engine_clear_oil_press_sensor();
        }
        if (gt86_trip_fuel_reset_live) {
            gt86_trip_fuel_reset_live();
        }
        gt86_can_reset_live_telemetry();
    }
}
#endif

static void on_display_trip_switched(uint8_t trip_idx)
{
    if (gt86_trip_switch) {
        gt86_trip_switch(trip_idx);
    }
}

static void on_display_reset_trip(void)
{
    if (gt86_trip_reset_active) {
        gt86_trip_reset_active();
    }
}

static void on_display_reset_avg(void)
{
    if (gt86_trip_reset_active) {
        gt86_trip_reset_active();
    }
}

static void on_display_reset_peaks(void)
{
    if (gt86_engine_reset_peaks) {
        gt86_engine_reset_peaks();
    }
}

static void on_display_trip_auto_reset_changed(uint8_t mode)
{
    gt86_settings_set_trip_auto_reset(mode);
    if (gt86_trip_set_auto_reset_mode) {
        gt86_trip_set_auto_reset_mode((int)mode);
    }
}

static void on_display_car_model_changed(uint8_t model)
{
    gt86_settings_set_car_model(model);
    gt86_can_set_vehicle_profile((gt86_vehicle_profile_t)model);
}

static void on_display_vehicle_ctrl_changed(const gt86_ui_vehicle_ctrl_t *ui_ctrl)
{
    if (!ui_ctrl) return;
    gt86_settings_set_auto_door_lock(ui_ctrl->auto_door_lock ? 1U : 0U);
    gt86_vehicle_ctrl_t ctrl = {
        .pedal_dance    = ui_ctrl->pedal_dance,
        .fan_100_on     = ui_ctrl->fan_100_on,
        .abs_disable    = ui_ctrl->abs_disable,
        .auto_door_lock = ui_ctrl->auto_door_lock,
        .seatbelt_mute  = ui_ctrl->seatbelt_mute,
        .tpms_suppress  = ui_ctrl->tpms_suppress,
    };
    gt86_can_set_vehicle_ctrl(&ctrl);
}

static void on_display_dtc_read(void)
{
    gt86_can_request_dtc_read();
}

static void on_display_dtc_clear(void)
{
    gt86_can_request_dtc_clear();
}

static void push_drivetrain_to_ble(const gt86_drivetrain_cfg_t *cfg)
{
    if (cfg && gt86_ble_set_drivetrain_config) {
        gt86_ble_set_drivetrain_config(cfg->gear_ratio_m, cfg->final_drive_m,
                                       cfg->tire_width_mm, cfg->tire_aspect_pct,
                                       cfg->tire_rim_in);
    }
}

static void on_display_drivetrain_changed(const gt86_ui_drivetrain_t *ui_cfg)
{
    if (!ui_cfg) return;

    gt86_drivetrain_cfg_t cfg = {
        .final_drive_m   = ui_cfg->final_drive_m,
        .tire_width_mm   = ui_cfg->tire_width_mm,
        .tire_aspect_pct = ui_cfg->tire_aspect_pct,
        .tire_rim_in     = ui_cfg->tire_rim_in,
    };
    for (int i = 0; i < 6; i++) {
        cfg.gear_ratio_m[i] = ui_cfg->gear_ratio_m[i];
    }

    gt86_settings_set_drivetrain(&cfg);
    push_drivetrain_to_ble(&cfg);
}

static void push_thresholds_to_domains(const gt86_thresholds_cfg_t *cfg)
{
    if (!cfg) return;
    if (gt86_engine_set_thresholds) {
        float low_bar = (float)cfg->oilp_low_x10 / 10.0f;
        (void)gt86_engine_set_thresholds((float)cfg->water_warn_c,
                                         (float)cfg->water_danger_c,
                                         (float)cfg->oil_warn_c,
                                         (float)cfg->oil_danger_c,
                                         low_bar + 0.6f,
                                         low_bar);
    }
    if (gt86_trip_fuel_set_fuel_thresholds) {
        (void)gt86_trip_fuel_set_fuel_thresholds(cfg->fuel_warn_pct, cfg->fuel_danger_pct);
    }
}

static void on_display_thresholds_changed(const gt86_ui_thresholds_t *ui_cfg)
{
    if (!ui_cfg) return;

    gt86_thresholds_cfg_t cfg = {
        .water_cold_c    = ui_cfg->water_cold_c,
        .water_warn_c    = ui_cfg->water_warn_c,
        .water_danger_c  = ui_cfg->water_danger_c,
        .oil_cold_c      = ui_cfg->oil_cold_c,
        .oil_warn_c      = ui_cfg->oil_warn_c,
        .oil_danger_c    = ui_cfg->oil_danger_c,
        .oilp_low_x10    = ui_cfg->oilp_low_x10,
        .oilp_high_x10   = ui_cfg->oilp_high_x10,
        .fuel_warn_pct   = ui_cfg->fuel_warn_pct,
        .fuel_danger_pct = ui_cfg->fuel_danger_pct,
        .rpm_warn_x100   = ui_cfg->rpm_warn_x100,
        .rpm_max_x100    = ui_cfg->rpm_max_x100,
    };
    gt86_settings_set_thresholds(&cfg);
    push_thresholds_to_domains(&cfg);
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    gt86_can_sim_set_max_rpm((uint16_t)cfg.rpm_max_x100 * 100U);
#endif
}
#endif /* !CONFIG_GT86_DISPLAY_3W_820X320 */

esp_err_t gt86_display_init(void)
{
    if (s_display_initialized) {
        return ESP_OK;
    }

    /* 0. Initialize Waveshare Onboard CH422G Expander (Powers LCD/Backlight, Activates CAN) */
    waveshare_init_bsp();

    /* Initialize Backlight PWM Hardware (LEDC 5kHz + GPIO) */
    init_backlight_hardware();

    /* Register headlight transition listener to sync LVGL UI switch */
    gt86_settings_register_headlight_cb(on_headlight_state_sync_cb, NULL);

    s_lvgl_mutex = xSemaphoreCreateMutex();
    if (!s_lvgl_mutex) {
        ESP_LOGE(TAG, "Failed to create LVGL mutex");
        return ESP_ERR_NO_MEM;
    }

    /* 1. Initialize LVGL Library & 2ms Periodic Tick Timer */
    lv_init();
    if (!s_lvgl_tick_timer) {
        const esp_timer_create_args_t tick_timer_args = {
            .callback = &lvgl_tick_timer_cb,
            .name     = "lvgl_tick",
        };
        if (esp_timer_create(&tick_timer_args, &s_lvgl_tick_timer) == ESP_OK) {
            esp_timer_start_periodic(s_lvgl_tick_timer, GT86_LVGL_TICK_PERIOD_MS * 1000ULL);
        }
    }

#if __has_include("esp_lcd_panel_rgb.h")
    /* 2. Configure RGB Panel Hardware (ESP32-S3) */
#if defined(CONFIG_GT86_DISPLAY_3W_820X320)
    ESP_LOGI(TAG, "Initializing 3.16\" 820x320 Wide Bar RGB LCD Panel...");
#elif defined(CONFIG_GT86_DISPLAY_43_480X272)
    ESP_LOGI(TAG, "Initializing 4.3\" 480x272 RGB LCD Panel...");
#else
    ESP_LOGI(TAG, "Initializing 4.3\" 800x480 RGB LCD Panel...");
#endif
    esp_lcd_rgb_panel_config_t rgb_config = {
        .data_width = 16,
        .psram_trans_align = 64,
        .num_fbs = 1, /* Single PSRAM FB scanned via bounce buffer; LVGL draws in internal SRAM */
#if defined(ESP_IDF_VERSION_MAJOR) && (ESP_IDF_VERSION_MAJOR >= 5)
        .bounce_buffer_size_px = LCD_H_RES * 10,
#endif
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .disp_gpio_num = -1,
        .pclk_gpio_num = LCD_PIN_PCLK,
        .vsync_gpio_num = LCD_PIN_VSYNC,
        .hsync_gpio_num = LCD_PIN_HSYNC,
        .de_gpio_num = LCD_PIN_DE,
        .data_gpio_nums = {
            LCD_PIN_DATA0, LCD_PIN_DATA1, LCD_PIN_DATA2, LCD_PIN_DATA3,
            LCD_PIN_DATA4, LCD_PIN_DATA5, LCD_PIN_DATA6, LCD_PIN_DATA7,
            LCD_PIN_DATA8, LCD_PIN_DATA9, LCD_PIN_DATA10, LCD_PIN_DATA11,
            LCD_PIN_DATA12, LCD_PIN_DATA13, LCD_PIN_DATA14, LCD_PIN_DATA15
        },
        .timings = {
            .pclk_hz = LCD_PIXEL_CLOCK_HZ,
            .h_res = LCD_H_RES,
            .v_res = LCD_V_RES,
            .hsync_pulse_width = LCD_HSYNC_PULSE_WIDTH,
            .hsync_back_porch = LCD_HSYNC_BACK_PORCH,
            .hsync_front_porch = LCD_HSYNC_FRONT_PORCH,
            .vsync_pulse_width = LCD_VSYNC_PULSE_WIDTH,
            .vsync_back_porch = LCD_VSYNC_BACK_PORCH,
            .vsync_front_porch = LCD_VSYNC_FRONT_PORCH,
            .flags.pclk_active_neg = 1,
        },
        .flags.fb_in_psram = 1,
    };

    esp_err_t ret = ESP_FAIL;
    SemaphoreHandle_t rgb_init_sem = xSemaphoreCreateBinary();
    if (rgb_init_sem) {
        rgb_panel_init_ctx_t init_ctx = {
            .cfg      = &rgb_config,
            .done_sem = rgb_init_sem,
            .ret      = ESP_FAIL,
        };
        if (xTaskCreatePinnedToCore(rgb_panel_init_core1_task, "rgb_isr_init",
                                    4096, &init_ctx, 5, NULL, 1) == pdPASS) {
            xSemaphoreTake(rgb_init_sem, portMAX_DELAY);
            ret = init_ctx.ret;
            if (ret == ESP_OK) {
                ESP_LOGI(TAG, "RGB Panel & bounce-buffer ISR initialized on Core 1");
            }
        } else {
            ret = esp_lcd_new_rgb_panel(&rgb_config, &s_panel_handle);
            if (ret == ESP_OK) {
                esp_lcd_panel_reset(s_panel_handle);
                esp_lcd_panel_init(s_panel_handle);
            }
        }
        vSemaphoreDelete(rgb_init_sem);
    } else {
        ret = esp_lcd_new_rgb_panel(&rgb_config, &s_panel_handle);
        if (ret == ESP_OK) {
            esp_lcd_panel_reset(s_panel_handle);
            esp_lcd_panel_init(s_panel_handle);
        }
    }
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "RGB Panel init skipped (headless or host simulation): %s", esp_err_to_name(ret));
    }
#endif

    /* 3. Register Display Driver in LVGL */
#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
    static uint8_t *buf1 = NULL;
    static uint8_t *buf2 = NULL;
    const size_t buf_px = (size_t)LCD_H_RES * 8U;
    const size_t buf_bytes = buf_px * sizeof(uint16_t);
#ifdef LV_DRAW_BUF_ALIGN
    const size_t buf_align = ((size_t)LV_DRAW_BUF_ALIGN > 4U) ? (size_t)LV_DRAW_BUF_ALIGN : 4U;
#else
    const size_t buf_align = 4U;
#endif
    /* Single partial Internal SRAM buffer (12.8 KB) to avoid PSRAM bus contention with RGB LCD DMA */
    if (!buf1) {
#if __has_include("esp_heap_caps.h")
        buf1 = (uint8_t *)heap_caps_aligned_alloc(buf_align, buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!buf1) {
            buf1 = (uint8_t *)heap_caps_aligned_alloc(buf_align, buf_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        }
#endif
        if (!buf1) {
            buf1 = (uint8_t *)malloc(buf_bytes);
        }
    }
    if (!buf1) {
        ESP_LOGE(TAG, "Failed to allocate LVGL partial draw buffer (%u bytes)", (unsigned)buf_bytes);
        return ESP_ERR_NO_MEM;
    }
    if (((uintptr_t)buf1 % buf_align) != 0U) {
        ESP_LOGW(TAG, "LVGL buf1 (%p) not %u-byte aligned", (void *)buf1, (unsigned)buf_align);
    }

    s_lv_display = lv_display_create(LCD_H_RES, LCD_V_RES);
    if (!s_lv_display) {
        ESP_LOGE(TAG, "Failed to create LVGL display (%dx%d)", LCD_H_RES, LCD_V_RES);
        return ESP_ERR_NO_MEM;
    }
    lv_display_set_color_format(s_lv_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(s_lv_display, buf1, buf2, (uint32_t)buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_lv_display, lvgl_flush_cb);
#if __has_include("esp_lcd_panel_rgb.h")
    if (s_panel_handle) {
        esp_lcd_rgb_panel_event_callbacks_t cbs = {
            .on_color_trans_done = on_vsync_event,
        };
        /* Pass NULL user_ctx so CONFIG_LCD_RGB_ISR_IRAM_SAFE accepts it even when s_lv_display is in PSRAM */
        esp_err_t cb_err = esp_lcd_rgb_panel_register_event_callbacks(s_panel_handle, &cbs, NULL);
        if (cb_err != ESP_OK) {
            ESP_LOGE(TAG, "esp_lcd_rgb_panel_register_event_callbacks failed: %s", esp_err_to_name(cb_err));
        }
    }
#endif
    ESP_LOGI(TAG, "LVGL partial buffer mode enabled (RGB565, buf1=%p, buf2=%p, %u px, %u bytes)",
             (void *)buf1, (void *)buf2, (unsigned)buf_px, (unsigned)buf_bytes);
#else
    static lv_color_t *buf1 = NULL;
    static lv_color_t *buf2 = NULL;
    const size_t buf_px = (size_t)LCD_H_RES * 12U;
    const size_t buf_bytes = buf_px * sizeof(lv_color_t);
#if __has_include("esp_heap_caps.h")
    buf1 = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    buf2 = (lv_color_t *)heap_caps_malloc(buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#endif
    if (!buf1) {
        buf1 = (lv_color_t *)malloc(buf_bytes);
    }
    if (buf1) {
        lv_disp_draw_buf_init(&s_disp_buf, buf1, buf2, (uint32_t)buf_px);
        lv_disp_drv_init(&s_disp_drv);
        s_disp_drv.hor_res = LCD_H_RES;
        s_disp_drv.ver_res = LCD_V_RES;
        s_disp_drv.flush_cb = lvgl_flush_cb;
        s_disp_drv.draw_buf = &s_disp_buf;
        s_disp_drv.direct_mode = 0;
        s_disp_drv.full_refresh = 0;
        lv_disp_drv_register(&s_disp_drv);

#if __has_include("esp_lcd_panel_rgb.h")
        if (s_panel_handle) {
            esp_lcd_rgb_panel_event_callbacks_t cbs = {
                .on_color_trans_done = on_vsync_event,
            };
            esp_lcd_rgb_panel_register_event_callbacks(s_panel_handle, &cbs, &s_disp_drv);
        }
#endif
        ESP_LOGI(TAG, "LVGL partial buffer mode enabled (buf1=%p, buf2=%p, %u px)",
                 (void *)buf1, (void *)buf2, (unsigned)buf_px);
    }
#endif

#if defined(GT86_HAS_I2C_MASTER)
    /* 3b. Probe GT911 Touch Controller & Register LVGL Pointer Input Device */
    if (gt911_touch_init()) {
#if defined(LVGL_VERSION_MAJOR) && (LVGL_VERSION_MAJOR >= 9)
        s_lv_indev = lv_indev_create();
        if (s_lv_indev) {
            lv_indev_set_type(s_lv_indev, LV_INDEV_TYPE_POINTER);
            lv_indev_set_read_cb(s_lv_indev, gt911_touch_read_cb);
            if (s_lv_display) {
                lv_indev_set_display(s_lv_indev, s_lv_display);
            }
        }
#else
        lv_indev_drv_init(&s_indev_drv);
        s_indev_drv.type = LV_INDEV_TYPE_POINTER;
        s_indev_drv.read_cb = gt911_touch_read_cb;
        lv_indev_drv_register(&s_indev_drv);
#endif
    }
#endif

    /* 4. Build Defi ADVANCE FD Gauge UI & Register Settings Subsystem */
    if (xSemaphoreTake(s_lvgl_mutex, portMAX_DELAY) == pdTRUE) {
#if defined(CONFIG_GT86_DISPLAY_3W_820X320)
        gt86_defi_ui_init(NULL, GT86_DISP_316_820x320);
#else
        gt86_ui_43_init(NULL);

        /* Register UI callbacks binding to settings and domain handlers */
        static const gt86_settings_callbacks_t s_settings_cbs = {
            .on_brightness_changed = on_display_brightness_changed,
            .on_headlights_toggled = on_display_headlights_toggled,
            .on_ble_toggled        = on_display_ble_toggled,
            .on_wifi_toggled       = on_display_wifi_toggled,
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
            .on_can_sim_toggled    = on_display_can_sim_toggled,
#endif
            .on_usb_flash_toggled  = on_display_usb_flash_toggled,
            .on_reset_trip         = on_display_reset_trip,
            .on_trip_switched      = on_display_trip_switched,
            .on_reset_avg          = on_display_reset_avg,
            .on_reset_peaks        = on_display_reset_peaks,
            .on_drivetrain_changed   = on_display_drivetrain_changed,
            .on_vehicle_ctrl_changed = on_display_vehicle_ctrl_changed,
            .on_dtc_read             = on_display_dtc_read,
            .on_dtc_clear            = on_display_dtc_clear,
            .on_wot_manual_toggle    = on_display_wot_manual_toggle,
            .on_wot_auto_toggle      = on_display_wot_auto_toggle,
            .on_wot_wifi_toggle      = on_display_wot_wifi_toggle,
            .on_wot_logs_refresh     = on_display_wot_logs_refresh,
            .on_wot_log_delete       = on_display_wot_log_delete,
            .on_thresholds_changed = on_display_thresholds_changed,
            .on_tile_changed       = on_display_tile_changed,
            .on_trip_auto_reset_changed = on_display_trip_auto_reset_changed,
            .on_car_model_changed  = on_display_car_model_changed,
            .on_wifi_auto_off_changed = on_display_wifi_auto_off_changed,
            .on_usb_disk_toggle    = on_display_usb_disk_toggle,
            .on_sniffer_enter      = on_display_sniffer_enter,
            .on_sniffer_exit       = on_display_sniffer_exit,
            .on_sniffer_rec_toggle = on_display_sniffer_rec_toggle,
            .on_sniffer_filter_changed = on_display_sniffer_filter_changed,
            .on_sniffer_format_changed = on_display_sniffer_format_changed,
        };
        gt86_ui_43_register_settings_callbacks(&s_settings_cbs);

        /* Initialize UI controls from persistent NVS values upon startup */
        gt86_ui_settings_t init_settings = {
            .day_brightness   = gt86_settings_get_day_brightness(),
            .night_brightness = gt86_settings_get_night_brightness(),
            .headlights_on    = gt86_settings_is_night_mode(),
            .ble_streaming_en = (gt86_settings_get_ble_enabled() != 0),
            .wifi_en          = (gt86_settings_get_wifi_enabled() != 0),
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
            .can_sim_en       = (gt86_settings_get_sim_enabled() != 0),
#else
            .can_sim_en       = false,
#endif
            .usb_flash_en     = (gt86_settings_get_usb_enabled() != 0),
            .trip_auto_reset  = gt86_settings_get_trip_auto_reset(),
            .car_model        = gt86_settings_get_car_model(),
            .wifi_auto_off    = gt86_settings_get_wifi_auto_off(),
        };
        gt86_ui_43_set_settings(&init_settings);

        {
            bool door_lk = (gt86_settings_get_auto_door_lock() != 0);
            gt86_ui_vehicle_ctrl_t ui_vctrl = { .auto_door_lock = door_lk };
            gt86_ui_43_set_vehicle_ctrl(&ui_vctrl);
            gt86_vehicle_ctrl_t can_vctrl = { .auto_door_lock = door_lk };
            gt86_can_set_vehicle_ctrl(&can_vctrl);
        }

        gt86_drivetrain_cfg_t dt_cfg;
        gt86_settings_get_drivetrain(&dt_cfg);
        gt86_ui_drivetrain_t ui_dt = {
            .final_drive_m   = dt_cfg.final_drive_m,
            .tire_width_mm   = dt_cfg.tire_width_mm,
            .tire_aspect_pct = dt_cfg.tire_aspect_pct,
            .tire_rim_in     = dt_cfg.tire_rim_in,
        };
        for (int i = 0; i < 6; i++) {
            ui_dt.gear_ratio_m[i] = dt_cfg.gear_ratio_m[i];
        }
        gt86_ui_43_set_drivetrain(&ui_dt);
        push_drivetrain_to_ble(&dt_cfg);

        gt86_thresholds_cfg_t th_cfg;
        gt86_settings_get_thresholds(&th_cfg);
        gt86_ui_thresholds_t ui_th = {
            .water_cold_c    = th_cfg.water_cold_c,
            .water_warn_c    = th_cfg.water_warn_c,
            .water_danger_c  = th_cfg.water_danger_c,
            .oil_cold_c      = th_cfg.oil_cold_c,
            .oil_warn_c      = th_cfg.oil_warn_c,
            .oil_danger_c    = th_cfg.oil_danger_c,
            .oilp_low_x10    = th_cfg.oilp_low_x10,
            .oilp_high_x10   = th_cfg.oilp_high_x10,
            .fuel_warn_pct   = th_cfg.fuel_warn_pct,
            .fuel_danger_pct = th_cfg.fuel_danger_pct,
            .rpm_warn_x100   = th_cfg.rpm_warn_x100,
            .rpm_max_x100    = th_cfg.rpm_max_x100,
        };
        gt86_ui_43_set_thresholds(&ui_th);
        push_thresholds_to_domains(&th_cfg);
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
        gt86_can_sim_set_max_rpm((uint16_t)th_cfg.rpm_max_x100 * 100U);
#endif

        gt86_ui_43_start_ceremony();
#endif
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
        /* Initialize quantized RGB565 bit-shift dimmer (no full-screen alpha overlay) */
        apply_software_dimmer_locked(gt86_display_get_backlight());
#endif
        xSemaphoreGive(s_lvgl_mutex);
    }

    /* 5. Start Render Task on Core 1 (Affinity to FreeRTOS Core 1 for maximum frame rate) */
    xTaskCreatePinnedToCore(lvgl_port_task, "gt86_lvgl", 6144, NULL, 6, &s_lvgl_task_handle, 1);

    s_display_initialized = true;
    ESP_LOGI(TAG, "Defi Gauge UI ready (%dx%d)", LCD_H_RES, LCD_V_RES);
    return ESP_OK;
}

void gt86_display_update_telemetry(const gt86_telemetry_43_t *data)
{
    if (!data || !s_lvgl_mutex) return;

    if (xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
#if defined(CONFIG_GT86_DISPLAY_3W_820X320)
        gt86_telemetry_3w_t ui3w = {
            .water_temp     = data->water_temp,
            .oil_temp       = data->oil_temp,
            .oil_press      = data->oil_press,
            .inst_fuel      = data->inst_fuel,
            .avg_fuel       = data->avg_fuel,
            .fuel_level_pct = data->fuel_level_pct,
            .trip_a         = data->trip_dist,
            .slip_ratio     = 0.0f,
            .wheel_spd_fl   = 0,
            .wheel_spd_fr   = 0,
            .wheel_spd_rl   = 0,
            .wheel_spd_rr   = 0,
            .battery_volt   = data->battery_volt,
            .trc_state      = "NORMAL",
        };
        gt86_defi_ui_update(&ui3w);
#else
        if (!gt86_ui_43_is_scrolling()) {
            gt86_ui_43_update(data);
        }
#endif
        xSemaphoreGive(s_lvgl_mutex);
    }
}

void gt86_display_start_ceremony(void)
{
    if (!s_lvgl_mutex) return;

#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_43_start_ceremony();
        xSemaphoreGive(s_lvgl_mutex);
    }
#endif
}

void gt86_display_set_backlight(uint8_t brightness_pct)
{
    gt86_display_set_backlight_fade(brightness_pct, 0);
}

void gt86_display_set_backlight_fade(uint8_t brightness_pct, uint32_t fade_ms)
{
    if (brightness_pct > 100) brightness_pct = 100;

    if (fade_ms < 20) {
        /* Instantaneous transition */
        if (s_fade_timer && esp_timer_is_active(s_fade_timer)) {
            esp_timer_stop(s_fade_timer);
        }
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
        s_fade_active = false;
#endif
        s_current_brightness = brightness_pct;
        apply_hardware_backlight_duty(s_current_brightness);
        ESP_LOGI(TAG, "Backlight brightness set to %d%% (Immediate)", brightness_pct);
        return;
    }

    ESP_LOGI(TAG, "Fading backlight %d%% -> %d%% over %u ms", s_current_brightness, brightness_pct, (unsigned)fade_ms);

#if __has_include("driver/ledc.h")
    if (s_ledc_initialized) {
        uint32_t target_duty = backlight_pct_to_duty(brightness_pct);
        ledc_set_fade_with_time(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, target_duty, fade_ms);
        ledc_fade_start(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, LEDC_FADE_NO_WAIT);
    }
#endif

    /* Software timer ramp: maintains instantaneous state and provides universal fallback */
    if (!s_fade_timer) {
        esp_timer_create_args_t timer_args = {
            .callback = backlight_timer_step_cb,
            .name = "bl_fade"
        };
        esp_timer_create(&timer_args, &s_fade_timer);
    } else if (esp_timer_is_active(s_fade_timer)) {
        esp_timer_stop(s_fade_timer);
    }

    s_fade_ctx.start_pct = s_current_brightness;
    s_fade_ctx.target_pct = brightness_pct;
    s_fade_ctx.total_steps = (fade_ms + 19) / 20;
    if (s_fade_ctx.total_steps == 0) s_fade_ctx.total_steps = 1;
    s_fade_ctx.current_step = 0;

    if (s_fade_timer) {
#if !defined(LCD_PIN_BK_LIGHT) || (LCD_PIN_BK_LIGHT < 0)
        s_fade_active = true;
#endif
        esp_timer_start_periodic(s_fade_timer, 20 * 1000); /* 20ms step */
    }
}

uint8_t gt86_display_get_backlight(void)
{
    return s_current_brightness;
}

void gt86_display_set_headlight_ui_state(bool lights_on)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (s_headlight_ui_toggling) {
        return;
    }
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_43_set_headlight_state(lights_on);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)lights_on;
#endif
}

void gt86_display_sync_sim_state(bool enabled)
{
#if !defined(CONFIG_GT86_PRODUCTION_BUILD) && !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_settings_t cur;
        gt86_ui_43_get_settings(&cur);
        cur.can_sim_en = enabled;
        gt86_ui_43_set_settings(&cur);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)enabled;
#endif
}

void gt86_display_set_mcu_temp(float temp_c)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        gt86_ui_43_set_mcu_temp(temp_c);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)temp_c;
#endif
}

void gt86_display_set_can_diag(uint32_t rx_count, uint32_t err_count, bool bus_ok)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        gt86_ui_43_set_can_diag(rx_count, err_count, bus_ok);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)rx_count;
    (void)err_count;
    (void)bus_ok;
#endif
}

void gt86_display_set_dtc_status(const char *text, uint8_t count, bool is_error)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        gt86_ui_43_set_dtc_status(text, count, is_error);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)text;
    (void)count;
    (void)is_error;
#endif
}

void gt86_display_set_dtc_list(const gt86_ui_dtc_list_t *list)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (!list) return;
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_43_set_dtc_list(list);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)list;
#endif
}

void gt86_display_set_wot_log_list(const gt86_ui_wot_log_list_t *list)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (!list) return;
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_43_set_wot_log_list(list);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)list;
#endif
}

void gt86_display_set_fan_status(const char *status_text)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (!status_text) return;
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        gt86_ui_43_set_fan_status(status_text);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)status_text;
#endif
}

void gt86_display_set_usb_disk_state(bool active, const char *status_text)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_43_set_usb_disk_state(active, status_text);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)active;
    (void)status_text;
#endif
}

void gt86_display_set_sniffer_status(const gt86_ui_sniffer_status_t *st)
{
#if !defined(CONFIG_GT86_DISPLAY_3W_820X320)
    if (!st) return;
    if (s_lvgl_mutex && xSemaphoreTake(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gt86_ui_43_set_sniffer_status(st);
        xSemaphoreGive(s_lvgl_mutex);
    }
#else
    (void)st;
#endif
}

void gt86_display_set_usb_mode(bool usb_mode)
{
#if defined(GT86_HAS_I2C_MASTER)
    waveshare_ch422g_set_io_bit(WAVESHARE_CH422G_USB_SEL_BIT, !usb_mode);
#else
    (void)usb_mode;
#endif
}

esp_err_t gt86_display_set_sd_cs(bool high)
{
#if defined(GT86_HAS_I2C_MASTER)
    return waveshare_ch422g_set_io_bit(WAVESHARE_CH422G_SD_CS_BIT, high);
#else
    (void)high;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
