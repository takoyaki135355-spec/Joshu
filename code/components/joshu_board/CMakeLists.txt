idf_component_register(
    SRCS "joshu_board.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_psram spi_flash
)
