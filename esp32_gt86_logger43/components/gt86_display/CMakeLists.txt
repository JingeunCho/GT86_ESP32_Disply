set(DISPLAY_SRCS "gt86_display.c" "gt86_settings.c")
if(CONFIG_GT86_DISPLAY_3W_820X320)
    list(APPEND DISPLAY_SRCS "gt86_defi_ui_3w.c")
else()
    list(APPEND DISPLAY_SRCS
        "gt86_defi_ui_43.c"
        "fonts/lv_font_noto_kr_12.c"
        "fonts/lv_font_noto_kr_14.c"
        "fonts/lv_font_noto_kr_18.c"
        "fonts/lv_font_noto_kr_20.c"
        "fonts/lv_font_speed_72.c"
        "fonts/lv_font_gear_56.c"
    )
endif()

idf_component_register(
    SRCS ${DISPLAY_SRCS}
    INCLUDE_DIRS "include" "."
    REQUIRES esp_lcd esp_timer driver freertos log lvgl__lvgl nvs_flash gt86_can gt86_engine gt86_trip_fuel gt86_ble
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE LV_LVGL_H_INCLUDE_SIMPLE)
