idf_component_register(
    SRCS
        "vad.c"
        "wakeword.c"
        "voice_session.c"
        "speech_output.c"
    INCLUDE_DIRS "include"
    REQUIRES
        joshu_config
        joshu_events
        joshu_input
        joshu_audio
        joshu_storage
        joshu_diagnostics
        joshu_groq
        esp_timer
        log
)
