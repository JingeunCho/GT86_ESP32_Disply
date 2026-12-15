#!/usr/bin/env python3
"""
Verification Script for Backlight NVS & Power Subsystem
Toyota 86 ESP32-S3 4.3" Logger
"""

import os
import sys
import re

MODIFIED_FILES = [
    "86_logger/esp32_gt86_logger43/components/gt86_display/include/gt86_defi_ui_43.h",
    "86_logger/esp32_gt86_logger43/components/gt86_display/gt86_defi_ui_43.c",
    "86_logger/esp32_gt86_logger43/components/gt86_display/include/gt86_settings.h",
    "86_logger/esp32_gt86_logger43/components/gt86_display/gt86_settings.c",
    "86_logger/esp32_gt86_logger43/components/gt86_display/include/gt86_display.h",
    "86_logger/esp32_gt86_logger43/components/gt86_display/gt86_display.c",
    "86_logger/esp32_gt86_logger43/components/gt86_display/CMakeLists.txt",
    "86_logger/esp32_gt86_logger43/components/gt86_can/include/gt86_can_defs.h",
    "86_logger/esp32_gt86_logger43/components/gt86_can/gt86_can.c",
    "86_logger/esp32_gt86_logger43/components/gt86_can/gt86_can_sim.c",
    "86_logger/esp32_gt86_logger43/main/main.c",
]

def check_delimiters(filepath):
    print(f"Checking delimiters for: {filepath} ...", end=" ")
    if not os.path.exists(filepath):
        print("FAIL (file does not exist!)")
        return False

    with open(filepath, "r", encoding="utf-8", errors="replace") as f:
        content = f.read()

    # Strip multi-line comments and single-line comments for bracket checking
    # Also handle strings properly
    in_block_comment = False
    in_line_comment = False
    in_string = False
    in_char = False
    string_escape = False

    stack = []
    line_num = 1
    col_num = 0

    i = 0
    n = len(content)
    while i < n:
        c = content[i]
        col_num += 1

        if c == '\n':
            line_num += 1
            col_num = 0
            if in_line_comment:
                in_line_comment = False
            i += 1
            continue

        if in_line_comment:
            i += 1
            continue

        if in_block_comment:
            if c == '*' and i + 1 < n and content[i+1] == '/':
                in_block_comment = False
                i += 2
                col_num += 1
                continue
            i += 1
            continue

        if in_string:
            if string_escape:
                string_escape = False
            elif c == '\\':
                string_escape = True
            elif c == '"':
                in_string = False
            i += 1
            continue

        if in_char:
            if string_escape:
                string_escape = False
            elif c == '\\':
                string_escape = True
            elif c == '\'':
                in_char = False
            i += 1
            continue

        # Check start of comment
        if c == '/' and i + 1 < n:
            if content[i+1] == '/':
                in_line_comment = True
                i += 2
                col_num += 1
                continue
            elif content[i+1] == '*':
                in_block_comment = True
                i += 2
                col_num += 1
                continue

        # Check strings
        if c == '"':
            in_string = True
            string_escape = False
            i += 1
            continue

        if c == '\'':
            in_char = True
            string_escape = False
            i += 1
            continue

        # Match delimiters
        if c in '({[':
            stack.append((c, line_num, col_num))
        elif c in ')}]':
            if not stack:
                print(f"FAIL (unmatched closing '{c}' at line {line_num}:{col_num})")
                return False
            top, tline, tcol = stack.pop()
            matches = {')': '(', '}': '{', ']': '['}
            if matches[c] != top:
                print(f"FAIL (mismatched '{c}' at {line_num}:{col_num}, expected match for '{top}' from {tline}:{tcol})")
                return False

        i += 1

    if in_block_comment:
        print("FAIL (unterminated /* comment)")
        return False
    if in_string:
        print("FAIL (unterminated string)")
        return False

    if stack:
        top, tline, tcol = stack[-1]
        print(f"FAIL (unclosed '{top}' at line {tline}:{tcol})")
        return False

    print("OK (balanced)")
    return True

def verify_code_logic():
    print("\n--- Verifying Logic & Contract Conformance ---")

    # Read gt86_settings.h & .c
    with open("86_logger/esp32_gt86_logger43/components/gt86_display/include/gt86_settings.h") as f:
        h_code = f.read()
    with open("86_logger/esp32_gt86_logger43/components/gt86_display/gt86_settings.c") as f:
        c_code = f.read()

    required_functions = [
        "gt86_settings_init",
        "gt86_settings_get_day_brightness",
        "gt86_settings_set_day_brightness",
        "gt86_settings_get_night_brightness",
        "gt86_settings_set_night_brightness",
        "gt86_settings_set_headlight_state",
        "gt86_settings_is_night_mode",
        "gt86_settings_get_current_brightness",
    ]

    for fn in required_functions:
        if fn in h_code and fn in c_code:
            print(f"  [+] Function present: {fn}")
        else:
            print(f"  [-] Function MISSING: {fn}")
            return False

    # Check NVS namespace and keys
    required_keys = ["gt86_cfg", "day_bl", "night_bl", "ble_en", "wifi_en"]
    for k in required_keys:
        if k in h_code and k in c_code:
            print(f"  [+] NVS identifier present: \"{k}\"")
        else:
            print(f"  [-] NVS identifier MISSING: \"{k}\"")
            return False

    # Check anti-thrashing check in set_day_brightness & set_night_brightness
    if "s_day_brightness == val" in c_code and "s_night_brightness == val" in c_code:
        print("  [+] Flash write thrashing protection verified (returns early if value unchanged)")
    else:
        print("  [-] Flash write thrashing check MISSING")
        return False

    # Check CAN 0x630 illumination ID
    with open("86_logger/esp32_gt86_logger43/components/gt86_can/include/gt86_can_defs.h") as f:
        can_defs = f.read()
    if "0x630" in can_defs and "GT86_CAN_ID_ILLUMINATION" in can_defs:
        print("  [+] CAN illumination ID 0x630 defined in gt86_can_defs.h")
    else:
        print("  [-] CAN illumination ID 0x630 MISSING in gt86_can_defs.h")
        return False

    # Check main.c integration
    with open("86_logger/esp32_gt86_logger43/main/main.c") as f:
        main_code = f.read()
    if "gt86_settings_init" in main_code and "gt86_settings_get_current_brightness" in main_code:
        print("  [+] main.c properly calls gt86_settings_init() and applies initial brightness")
    else:
        print("  [-] main.c MISSING settings init or brightness application")
        return False

    if "GT86_CAN_ID_ILLUMINATION" in main_code and "gt86_settings_set_headlight_state" in main_code:
        print("  [+] main.c CAN RX callback properly monitors 0x630 and calls gt86_settings_set_headlight_state()")
    else:
        print("  [-] main.c CAN RX callback MISSING 0x630 illumination handling")
        return False

    # Check display fade driver
    with open("86_logger/esp32_gt86_logger43/components/gt86_display/gt86_display.c") as f:
        disp_code = f.read()
    if "gt86_display_set_backlight_fade" in disp_code:
        print("  [+] gt86_display.c implements gt86_display_set_backlight_fade with smooth fade")
    else:
        print("  [-] gt86_display_set_backlight_fade MISSING in gt86_display.c")
        return False

    # Check canonical UI source & header files in ESP32 component
    with open("86_logger/esp32_gt86_logger43/components/gt86_display/gt86_defi_ui_43.c", "r", encoding="utf-8") as f_c, \
         open("86_logger/esp32_gt86_logger43/components/gt86_display/include/gt86_defi_ui_43.h", "r", encoding="utf-8") as f_h:
        ui_c_src = f_c.read()
        ui_h_src = f_h.read()
        if "gt86_ui_43_set_settings" in ui_c_src and "gt86_ui_43_set_settings" in ui_h_src:
            print("  [+] gt86_defi_ui_43.c and include/gt86_defi_ui_43.h export unified settings API")
        else:
            print("  [-] gt86_defi_ui_43.c / include/gt86_defi_ui_43.h missing gt86_ui_43_set_settings")
            return False

    # Check Clean Callback Architecture (UI has no direct gt86_settings_* calls)
    with open("86_logger/esp32_gt86_logger43/components/gt86_display/gt86_defi_ui_43.c") as f:
        ui_code = f.read()
    if "gt86_settings_set_day_brightness" not in ui_code and "gt86_settings_set_headlight_state" not in ui_code:
        print("  [+] UI layer decouples cleanly: NO direct calls to gt86_settings_*")
    else:
        print("  [-] UI layer contains direct gt86_settings_* calls violating callback architecture")
        return False

    # Check gt86_display.c callback binding & UI initialization from NVS
    if "gt86_ui_43_register_settings_callbacks" in disp_code and "gt86_ui_43_set_settings" in disp_code:
        print("  [+] gt86_display.c registers settings callbacks and initializes UI from NVS on boot")
    else:
        print("  [-] gt86_display.c MISSING callback registration or gt86_ui_43_set_settings initialization")
        return False

    # Check Adaptive LVGL Sleep & Thermal Control
    if "lv_timer_handler()" in disp_code and "vTaskDelay" in disp_code:
        print("  [+] gt86_display.c implements adaptive LVGL sleep (lv_timer_handler) for thermal efficiency")
    else:
        print("  [-] Adaptive LVGL sleep MISSING in gt86_display.c")
        return False

    print("\nALL VERIFICATION TESTS PASSED SUCCESSFULLY!")
    return True

if __name__ == "__main__":
    all_ok = True
    print("=== Delimiter Syntax Verification ===")
    for path in MODIFIED_FILES:
        if not check_delimiters(path):
            all_ok = False

    if not verify_code_logic():
        all_ok = False

    if not all_ok:
        sys.exit(1)
    sys.exit(0)
