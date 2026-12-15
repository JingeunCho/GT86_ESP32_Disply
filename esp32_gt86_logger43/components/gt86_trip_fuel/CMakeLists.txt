idf_component_register(
    SRCS "gt86_trip_fuel.c"
    INCLUDE_DIRS "include"
    REQUIRES freertos esp_timer log nvs_flash
    PRIV_REQUIRES gt86_can
)
