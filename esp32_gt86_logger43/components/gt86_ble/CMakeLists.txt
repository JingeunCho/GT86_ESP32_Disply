idf_component_register(
    SRCS "gt86_ble.c" "gt86_elm327.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash freertos esp_timer log bt
)
