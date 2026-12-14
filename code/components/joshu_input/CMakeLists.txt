idf_component_register(
    SRCS "input.c" "encoder_math.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_events
        joshu_board
        esp_timer
        driver
)
