idf_component_register(
    SRCS "main.c" "gt86_telemetry_hub.c"
    INCLUDE_DIRS "."
    REQUIRES gt86_can gt86_engine gt86_trip_fuel gt86_display gt86_ble gt86_wot nvs_flash esp_timer freertos esp_driver_tsens
)
