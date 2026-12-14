idf_component_register(
    SRCS
        "display.c"
        "panel_common.c"
        "main_display.c"
        "character_display.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_config
        joshu_board
        esp_lcd
        driver
        log
)
