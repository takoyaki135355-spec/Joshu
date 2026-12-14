idf_component_register(
    SRCS "main.cpp"
    INCLUDE_DIRS "../include"
    REQUIRES
        joshu_config
        joshu_core
        joshu_board
        joshu_display
        joshu_input
        joshu_storage
        joshu_network
        joshu_voice
        joshu_ui
)
