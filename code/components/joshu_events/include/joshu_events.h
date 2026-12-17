#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_event.h"

#ifdef __cplusplus
extern "C" {
#endif

/* All cross-component Joshu events use one ESP-IDF event base. The base is
 * defined exactly once in joshu_events.c. High-volume audio never uses this
 * event loop; it uses FreeRTOS ring buffers instead. */
ESP_EVENT_DECLARE_BASE(JOSHU_EVENT);

typedef enum {
    JOSHU_EVT_BOOT_COMPLETE = 1,
    JOSHU_EVT_WIFI_CONNECTED,
    JOSHU_EVT_WIFI_DISCONNECTED,
    JOSHU_EVT_STORAGE_READY,
    JOSHU_EVT_STORAGE_FAILED,
    JOSHU_EVT_ENCODER_ROTATED,
    JOSHU_EVT_ENCODER_PRESSED,
    JOSHU_EVT_ENCODER_LONG_PRESSED,
    JOSHU_EVT_MIC_PRIVACY_CHANGED,
    JOSHU_EVT_WAKE_WORD_DETECTED,
    JOSHU_EVT_VAD_SPEECH_STARTED,
    JOSHU_EVT_VAD_SILENCE_TIMEOUT,
    JOSHU_EVT_TRANSCRIPT_FINAL,
    JOSHU_EVT_AI_STREAM_STARTED,
    JOSHU_EVT_AI_TEXT_CHUNK,
    JOSHU_EVT_AI_STREAM_FINISHED,
    JOSHU_EVT_TTS_PLAYBACK_STARTED,
    JOSHU_EVT_TTS_PLAYBACK_FINISHED,
    JOSHU_EVT_CLOUD_ERROR,
    JOSHU_EVT_TIMER_FINISHED,
    JOSHU_EVT_NOTIFICATION_READY,
    JOSHU_EVT_OTA_AVAILABLE,
    JOSHU_EVT_OTA_FAILED,
    JOSHU_EVT_APP_OPEN,
    JOSHU_EVT_APP_CLOSE,
    JOSHU_EVT_UI_HOME,
    JOSHU_EVT_USER_ACTIVITY,
    JOSHU_EVT_SYSTEM_DEGRADED,
    JOSHU_EVT_AI_PROVIDER_READY,
    JOSHU_EVT_PAIRING_FAILED,
} joshu_event_id_t;

typedef struct {
    int32_t delta;
} joshu_encoder_event_t;

typedef struct {
    bool muted;
} joshu_privacy_event_t;

typedef struct {
    uint32_t notification_id;
} joshu_notification_event_t;

typedef struct {
    const char *subsystem;
    int32_t code;
    bool recoverable;
    char message[96];
} joshu_error_event_t;

typedef struct {
    const char *app_id;
} joshu_app_event_t;

typedef struct {
    char request_id[32];
    char text[96];
} joshu_ai_text_event_t;

/* Post a typed event on the default event loop. data may be NULL.
 * Copies are made by the ESP event loop, so stack payloads are safe. */
esp_err_t joshu_events_post(joshu_event_id_t id, const void *data, size_t data_size);

/* Convenience: post without payload. */
esp_err_t joshu_events_post_simple(joshu_event_id_t id);

/* Optional debug-level logging for error-class events. Never logs payloads. */
esp_err_t joshu_events_register_logging(void);

#ifdef __cplusplus
}
#endif
