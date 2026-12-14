idf_component_register(
    SRCS "joshu_core.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_config
        joshu_state
        joshu_events
        joshu_board
        joshu_diagnostics
        joshu_storage
        joshu_display
        joshu_input
        joshu_audio
        joshu_voice
        joshu_character
        joshu_app_api
        joshu_apps
        joshu_ui
        joshu_notifications
        joshu_network
        joshu_cloud_client
        joshu_ota
        esp_timer
        esp_event
        freertos
        log
)
