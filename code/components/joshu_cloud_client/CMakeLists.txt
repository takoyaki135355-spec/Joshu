idf_component_register(
    SRCS
        "cloud_api.c"
        "cloud_protocol.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_config
        joshu_events
        joshu_diagnostics
        json
        esp_timer
        log
)
