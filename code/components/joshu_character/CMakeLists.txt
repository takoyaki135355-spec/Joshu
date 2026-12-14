idf_component_register(
    SRCS
        "character_assets.c"
        "character_state.c"
        "character_renderer.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_state
        joshu_storage
        joshu_display
        joshu_diagnostics
        json
        heap
        esp_timer
)
