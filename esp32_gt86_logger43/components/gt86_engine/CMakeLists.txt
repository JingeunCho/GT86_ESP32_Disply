idf_component_register(
    SRCS "gt86_engine.c"
    INCLUDE_DIRS "include"
    REQUIRES freertos esp_timer log
    PRIV_REQUIRES gt86_can
)
