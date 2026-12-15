# GT86 4.3" Display & LVGL 9.6 Migration — Session Handoff

- **Updated:** 2026-11-19
- **Project:** `esp32_gt86_logger43` (Waveshare ESP32-S3-Touch-LCD-4.3, `800×480` RGB565)
- **Toolchain / Dependencies:** ESP-IDF `5.5.6`, `lvgl/lvgl` `9.6.0~1` (`esp32_gt86_logger43/dependencies.lock`)

---

## 1. Display Driver & System Configuration (Completed Earlier)

### Hardware / RGB Panel & LVGL Port
- **`esp32_gt86_logger43/components/gt86_display/include/gt86_display.h`**
  - `LCD_PIXEL_CLOCK_HZ` set to `(14 * 1000 * 1000)` (14 MHz) for `800×480` ST7262 / PSRAM stability.
- **`esp32_gt86_logger43/components/gt86_display/gt86_display.c`**
  - RGB panel: `num_fbs = 1`, `fb_in_psram = 1`, `.bounce_buffer_size_px = LCD_H_RES * 16`, initialized via Core 1 task (`rgb_panel_init_core1_task`).
  - LVGL 9.6 draw buffer: single internal SRAM partial buffer (`buf1 = LCD_H_RES * 12` px, `buf2 = NULL`, `LV_DISPLAY_RENDER_MODE_PARTIAL`).
  - I2C driver migrated from legacy `driver/i2c.h` to `driver/i2c_master.h` (`s_i2c_bus`, `s_ch422g_set_dev`, `s_ch422g_io_dev`, `s_gt911_dev` with `s_i2c_mutex`).
  - Software dimming: `s_dimmer_overlay` on `lv_layer_top()` is hidden (`0%` alpha-blending cost) at `pct >= 85` (Day mode default `85%`) or while swiping (`s_dimmer_suppressed`); active only at `< 85%` (Night mode default `35%`).
- **`esp32_gt86_logger43/sdkconfig.defaults` & `esp32_gt86_logger43/sdkconfig`**
  - `CONFIG_SPIRAM_XIP_FROM_PSRAM=y`, `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y`, `CONFIG_SPIRAM_RODATA=y`, `CONFIG_LV_DEF_REFR_PERIOD=33`.
  - Enabled Montserrat fonts: `12, 14, 16, 18, 20, 24, 28, 32, 40, 48` (`40` newly added for Trip data values).

---

## 2. Tile 1 Gauge UI Redesign (Excel Grid, Font Scaling, Split Units)

Modified files:
- `esp32_gt86_logger43/components/gt86_display/gt86_defi_ui_43.c`
- `esp32_gt86_logger43/components/gt86_display/include/gt86_defi_ui_43.h`
- `esp32_gt86_logger43/sdkconfig` & `esp32_gt86_logger43/sdkconfig.defaults`

### Theme & Excel Flush Grid
- `COLOR_BG_PANEL`: `#000000` (pure black).
- Tile 1 (`s_tile_gauges`) uses `s_style_grid_zone` (`#000000` background, `radius = 0`, `border_width = 1`, `COLOR_ZONE_BORDER = COLOR_DIVIDER = 0x1E2634`), with 3 flush zones sharing 1px borders at `x = 199` and `x = 399`:
  1. **Far-Left Slot (`left_slot_zone`)**: `x = 0, y = 0, w = 200, h = 480`
  2. **Center-Left Trip Zone (`s_right_zone`)**: `x = 199, y = 0, w = 202, h = 480`
  3. **Right Gauge Zone (`s_left_zone`)**: `x = 399, y = 0, w = 401, h = 480`
- Settings / Thresholds / Drivetrain tiles retain `s_style_zone` (`0x0A0D13`, `radius = 6`).
- Added `COLOR_LABEL_BRIGHT` (`0xB8C4D4`) for high-visibility gray labels.

### Font & Layout Changes per Zone
1. **Far-Left Slot (`GEAR`, `THROTTLE`, `BRAKE`, `IAT`, `RANGE`)**
   - RPM vertical strip at `x = 5, y = 8, w = 10, h = 464`; vertical gridline at `x = 20`; 4 horizontal gridlines (`y = 88, 186, 284, 382`).
   - Titles: `FONT_MINI_16` (`16px`) + `COLOR_LABEL_BRIGHT`.
   - Values: `FONT_VAL_32` (`32px`) for all 5 items (`GEAR`, `THROTTLE`, `BRAKE`, `IAT`, `RANGE`).
2. **Right-Top 6 AUX / Peak Grid (`FLKC`, `CMD AFR`, `Actual AFR`, `W.T PEAK`, `O.T PEAK`, `O.P MIN`)**
   - 2×3 Excel cells (`w = 132~133px`, row boundary `y = 86`, bottom divider `y = 172`).
   - Titles: `FONT_MINI_14` (`14px`) + `COLOR_LABEL_BRIGHT`.
   - Row 0 (`FLKC`, `CMD AFR`, `Actual AFR`): `FONT_VAL_28` (`28px`).
   - Row 1 (`W.T PEAK`, `O.T PEAK`, `O.P MIN`): split via `create_grid_cell()` into **`FONT_VAL_28` (`28px`) number + `FONT_MINI_14` (`14px`) static unit (`°C` / `bar`)** inside a centered flex row.
   - `format_val_1dp()` / `format_val_2dp()` updated so `unit == NULL` omits the trailing space; `gt86_ui_43_play_boot_sweep()` and `render_telemetry_43()` pass `NULL` unit for Row 1 Peak/Min labels.
   - Bottom 4 vertical gauge columns (`Water.T`, `Oil.T`, `Oil.P`, `Fuel`) use `y = 172..479` (`bar_h = 200`, vertical dividers at `x = 100, 200, 300`).
3. **Trip Zone (`TRIP DIST`, `AVG FUEL`, `INST FUEL`)**
   - Expanded each row height from `84px` to `120px` (`y = 54..174..294..414`).
   - Implemented via `create_trip_cell()`:
     - Titles: `FONT_TITLE_20` (`20px`, `COLOR_LABEL_BRIGHT`) shifted left (`x = 6`).
     - Values + Units: split into **`FONT_VAL_40` (`40px`) numbers + `FONT_SUB_18` (`18px`, `COLOR_LABEL_BRIGHT`, `pad_bottom = 4`) static units (`km`, `km/L`)** inside a right-aligned flex row (`x = 2, w = 180`, right edge shifted `-10px` from `192` to `182`).
   - Updated `gt86_ui_43_play_boot_sweep()`, `render_telemetry_43()`, `gt86_ui_43_switch_trip()`, `gt86_ui_43_reset_trip()`, and `gt86_ui_43_reset_avg()` to set numbers without inline unit strings.

---

## 3. Korean Font Glyph Fix (`lv_font_noto_kr_{12,14,18,20}.c`)

- **Issue:** Original subset Noto KR fonts only contained 133 Hangul characters; 8 characters used in `gt86_defi_ui_43.c` were missing (`든, 래, 무, 선, 엔, 진, 최, 플`), causing tofu/broken glyphs in `"USB 플래시"`, `"모든 무선 OFF"`, `"엔진 RPM"`, and `"최대"`.
- **Fix:** Regenerated all 4 font files in `esp32_gt86_logger43/components/gt86_display/fonts/`:
  - `lv_font_noto_kr_12.c`
  - `lv_font_noto_kr_14.c`
  - `lv_font_noto_kr_18.c`
  - `lv_font_noto_kr_20.c`
  - Source: static `NotoSansCJKkr-Regular.otf` via `lv_font_conv 1.5.3` (`--bpp 4 --format lvgl --no-compress`), now containing all **141 Hangul glyphs** (`missing_in_ui = []`).

---

## 4. Verification Status & Next Step

- **Verified (Static / Syntax):**
  - Glyph audit confirmed `141` Hangul glyphs present and `0` missing characters across all 4 `lv_font_noto_kr_*.c` fonts.
  - `xtensa-esp32s3-elf-gcc -fsyntax-only -Wall -Wextra` passed (`rc = 0`, 0 errors / 0 warnings) on:
    - `gt86_defi_ui_43.c` (both with current `build/config/sdkconfig.h` and with `-DLV_FONT_MONTSERRAT_40=1`)
    - `lv_font_noto_kr_12.c`, `lv_font_noto_kr_14.c`, `lv_font_noto_kr_18.c`, `lv_font_noto_kr_20.c`
- **Next Action (Hardware Verification):**
  - Run `idf.py build` and `idf.py flash` from `esp32_gt86_logger43` (regenerates `sdkconfig.h` with `CONFIG_LV_FONT_MONTSERRAT_40=y` and links `lv_font_montserrat_40`).
  - Check on LCD:
    1. Tile 1 Excel grid alignment, `#000000` background, left slot `16px`/`32px` legibility, right-top Row 1 split `28px`/`14px` units.
    2. Trip `40px` numbers / `18px` units and `-10px` left-shifted position.
    3. Settings (`USB 플래시`, `모든 무선 OFF`) and Thresholds (`엔진 RPM`, `최대`) Korean rendering.
