idf_component_register(
    SRCS
        "storage.c"
        "settings_model.c"
        "settings_nvs.c"
        "sdcard.c"
        "backup.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_config
        joshu_board
        joshu_events
        nvs_flash
        fatfs
        sdmmc
        json
        driver
)
