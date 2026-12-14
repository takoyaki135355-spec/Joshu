idf_component_register(
    SRCS "audio.c" "audio_convert.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_config
        joshu_board
        joshu_input
        joshu_diagnostics
        driver
)
