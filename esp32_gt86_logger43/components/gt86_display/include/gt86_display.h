/**
 * @file gt86_display.h
 * @brief ESP32-S3 / ESP32-P4 4.3" 800x480 RGB LCD Hardware Driver & LVGL Port
 */

#ifndef GT86_DISPLAY_H
#define GT86_DISPLAY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#if defined(__has_include)
  #if __has_include("sdkconfig.h")
    #include "sdkconfig.h"
  #endif
#endif
#include "gt86_defi_ui_43.h"
#if defined(CONFIG_GT86_DISPLAY_3W_820X320)
#include "gt86_defi_ui_3w.h"
#endif

/* ============================================================================
 * Display Resolution & RGB Interface Timing Parameters
 * ============================================================================ */
#if defined(CONFIG_GT86_DISPLAY_3W_820X320)
/* 3.16-inch Wide 820x320 Bar RGB LCD */
#define LCD_H_RES              820
#define LCD_V_RES              320
#define LCD_PIXEL_CLOCK_HZ     (18 * 1000 * 1000) /* 18 MHz */

#define LCD_HSYNC_BACK_PORCH   40
#define LCD_HSYNC_FRONT_PORCH  40
#define LCD_HSYNC_PULSE_WIDTH  20
#define LCD_VSYNC_BACK_PORCH   12
#define LCD_VSYNC_FRONT_PORCH  12
#define LCD_VSYNC_PULSE_WIDTH  4

#elif defined(CONFIG_GT86_DISPLAY_43_480X272)
/* 4.3-inch 480x272 RGB LCD */
#define LCD_H_RES              480
#define LCD_V_RES              272
#define LCD_PIXEL_CLOCK_HZ     (9 * 1000 * 1000)  /* 9 MHz */

#define LCD_HSYNC_BACK_PORCH   43
#define LCD_HSYNC_FRONT_PORCH  8
#define LCD_HSYNC_PULSE_WIDTH  4
#define LCD_VSYNC_BACK_PORCH   12
#define LCD_VSYNC_FRONT_PORCH  8
#define LCD_VSYNC_PULSE_WIDTH  4

#else
/* Default: Standard Sunton / Waveshare 4.3" 800x480 RGB LCD */
#define LCD_H_RES              800
#define LCD_V_RES              480
#define LCD_PIXEL_CLOCK_HZ     (14 * 1000 * 1000) /* 14 MHz (~30.1 Hz, 1:1 with 30fps LVGL, low PSRAM contention) */

#define LCD_HSYNC_BACK_PORCH   40
#define LCD_HSYNC_FRONT_PORCH  48
#define LCD_HSYNC_PULSE_WIDTH  48
#define LCD_VSYNC_BACK_PORCH   13
#define LCD_VSYNC_FRONT_PORCH  1
#define LCD_VSYNC_PULSE_WIDTH  3
#endif

/* ============================================================================
 * RGB LCD Hardware Pinout Profiles
 * Default: Waveshare ESP32-S3-Touch-LCD-4.3 (Onboard CAN)
 * Option:  Sunton ESP32-8048S043
 * ============================================================================ */
#if defined(CONFIG_GT86_BOARD_SUNTON_43)
/* Sunton ESP32-8048S043 Pinout */
#define LCD_PIN_DE             40
#define LCD_PIN_VSYNC          41
#define LCD_PIN_HSYNC          39
#define LCD_PIN_PCLK           42

#define LCD_PIN_DATA0          45 /* B0 */
#define LCD_PIN_DATA1          48 /* B1 */
#define LCD_PIN_DATA2          47 /* B2 */
#define LCD_PIN_DATA3          21 /* B3 */
#define LCD_PIN_DATA4          14 /* B4 */

#define LCD_PIN_DATA5          5  /* G0 */
#define LCD_PIN_DATA6          6  /* G1 */
#define LCD_PIN_DATA7          7  /* G2 */
#define LCD_PIN_DATA8          15 /* G3 */
#define LCD_PIN_DATA9          16 /* G4 */
#define LCD_PIN_DATA10         4  /* G5 */

#define LCD_PIN_DATA11         8  /* R0 */
#define LCD_PIN_DATA12         3  /* R1 */
#define LCD_PIN_DATA13         46 /* R2 */
#define LCD_PIN_DATA14         9  /* R3 */
#define LCD_PIN_DATA15         1  /* R4 */

#define LCD_PIN_BK_LIGHT       2  /* PWM Backlight */
#define LCD_PIN_RST            -1 /* Active Low Reset */

#else
/* Waveshare ESP32-S3-Touch-LCD-4.3 Default Pinout (Recommended) */
#define LCD_PIN_DE             5
#define LCD_PIN_VSYNC          3
#define LCD_PIN_HSYNC          46
#define LCD_PIN_PCLK           7

#define LCD_PIN_DATA0          14 /* B0 */
#define LCD_PIN_DATA1          38 /* B1 */
#define LCD_PIN_DATA2          18 /* B2 */
#define LCD_PIN_DATA3          17 /* B3 */
#define LCD_PIN_DATA4          10 /* B4 */

#define LCD_PIN_DATA5          39 /* G0 */
#define LCD_PIN_DATA6          0  /* G1 */
#define LCD_PIN_DATA7          45 /* G2 */
#define LCD_PIN_DATA8          48 /* G3 */
#define LCD_PIN_DATA9          47 /* G4 */
#define LCD_PIN_DATA10         21 /* G5 */

#define LCD_PIN_DATA11         1  /* R0 */
#define LCD_PIN_DATA12         2  /* R1 */
#define LCD_PIN_DATA13         42 /* R2 */
#define LCD_PIN_DATA14         41 /* R3 */
#define LCD_PIN_DATA15         40 /* R4 */

#define LCD_PIN_BK_LIGHT       44 /* GPIO 44 (RS485_TXD -> RS485 B terminal -> BL pad hardware PWM) */
#define LCD_BK_LIGHT_RS485_FB  1  /* Compensate RS485 B (10k/20k RC + ~4V) -> AP3032 FB (0.2V) curve */
#define LCD_PIN_RST            -1 /* Active Low Reset */
#endif

/**
 * @brief Initialize the 4.3" 800x480 RGB LCD panel and LVGL porting task
 * @return ESP_OK on success
 */
esp_err_t gt86_display_init(void);

/**
 * @brief Thread-safe update of the 4.3" gauge UI with latest telemetry
 * @param data Pointer to telemetry struct
 */
void gt86_display_update_telemetry(const gt86_telemetry_43_t *data);

/**
 * @brief Trigger the Defi ADVANCE FD opening ceremony gauge sweep animation
 */
void gt86_display_start_ceremony(void);

/**
 * @brief Set LCD backlight brightness immediately
 * @param brightness_pct Brightness 0~100%
 */
void gt86_display_set_backlight(uint8_t brightness_pct);

/**
 * @brief Set LCD backlight brightness with smooth fade ramp
 * Utilizes hardware LEDC PWM fade (or software timer ramp) to transition brightness
 * smoothly over fade_ms milliseconds.
 * @param brightness_pct Target brightness 0~100%
 * @param fade_ms Transition time in milliseconds (e.g. 300~500ms for Day/Night switch)
 */
void gt86_display_set_backlight_fade(uint8_t brightness_pct, uint32_t fade_ms);

/**
 * @brief Get currently active LCD backlight brightness percentage
 * @return Current brightness 0~100%
 */
uint8_t gt86_display_get_backlight(void);

/**
 * @brief Synchronize LVGL UI Headlight switch button with external state
 * Thread-safe wrapper taking LVGL mutex to update UI label and styling.
 * @param lights_on true if headlights are ON, false if OFF
 */
void gt86_display_set_headlight_ui_state(bool lights_on);

/**
 * @brief Synchronize LVGL UI Demo Mode (CAN Sim) switch with external state
 * Thread-safe wrapper taking LVGL mutex to update Settings UI switch.
 * No-op on Production builds or 3.16" Wide display builds.
 * @param enabled true if CAN simulator is active, false otherwise
 */
void gt86_display_sync_sim_state(bool enabled);

/**
 * @brief Switch Waveshare CH422G EXIO5 (USB_SEL) between USB Flash mode and CAN mode
 * @param usb_mode true to route GPIO 19/20 to USB-C (COM7 Flash), false for onboard CAN
 */
void gt86_display_set_usb_mode(bool usb_mode);

/**
 * @brief Control Waveshare CH422G EXIO4 (MicroSD CS) safely under I2C mutex
 * @param high true = deselect (HIGH), false = select (LOW)
 */
esp_err_t gt86_display_set_sd_cs(bool high);

/**
 * @brief Thread-safe update of ESP32-S3 internal MCU temperature on Settings header
 * @param temp_c Internal die temperature in Celsius
 */
void gt86_display_set_mcu_temp(float temp_c);

/**
 * @brief Thread-safe update of live CAN RX/ERR diagnostic counters in Settings
 */
void gt86_display_set_can_diag(uint32_t rx_count, uint32_t err_count, bool bus_ok);

/**
 * @brief Thread-safe update of OBD-II DTC readout on Vehicle Control tile (0,-1)
 */
void gt86_display_set_dtc_status(const char *text, uint8_t count, bool is_error);

/**
 * @brief Thread-safe update of the dedicated DTC Diagnosis overlay screen
 */
void gt86_display_set_dtc_list(const gt86_ui_dtc_list_t *list);
void gt86_display_set_wot_log_list(const gt86_ui_wot_log_list_t *list);
void gt86_display_set_fan_status(const char *status_text);
void gt86_display_set_usb_disk_state(bool active, const char *status_text);
void gt86_display_set_sniffer_status(const gt86_ui_sniffer_status_t *st);

#ifdef __cplusplus
}
#endif

#endif /* GT86_DISPLAY_H */
