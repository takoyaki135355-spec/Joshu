idf_component_register(
    SRCS "notifications.c" "notification_queue.c"
    INCLUDE_DIRS "include"
    REQUIRES joshu_events joshu_diagnostics esp_timer
)
