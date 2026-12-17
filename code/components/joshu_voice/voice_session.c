#include "joshu_voice.h"
#include "joshu_vad.h"
#include "joshu_wakeword.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "joshu/app_config.h"
#include "joshu_audio.h"
#include "joshu_diagnostics.h"
#include "joshu_events.h"
#include "joshu_groq.h"
#include "joshu_input.h"
#include "joshu_storage.h"

static const char *TAG = "joshu_voice";

#define VOICE_TASK_STACK 5120
#define VOICE_TASK_PRIORITY 9

static TaskHandle_t s_task;
static volatile bool s_running;
static volatile bool s_listening;
static bool s_initialised;
static joshu_vad_t s_vad;
static int16_t *s_utterance;
static size_t s_utterance_len;
static size_t s_utterance_cap;
static bool s_utterance_collect;

static void utterance_reset(void)
{
    if (s_utterance != NULL) {
        free(s_utterance);
        s_utterance = NULL;
    }
    s_utterance_len = 0;
    s_utterance_cap = 0;
    s_utterance_collect = false;
}

esp_err_t joshu_voice_init(void)
{
    if (s_initialised) {
        return ESP_OK;
    }
    esp_err_t err = joshu_wakeword_init();
    (void)joshu_speech_output_init();
    s_initialised = true;

    /* An unavailable wake engine is a known blocker, not a crash. The voice
     * task is not started, so no microphone samples are processed or sent. */
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Voice input disabled until a \"josh\" wake model exists");
        return ESP_OK;
    }
    return ESP_OK;
}

bool joshu_voice_wake_word_available(void)
{
    return joshu_wakeword_available();
}

bool joshu_voice_listening(void)
{
    return s_listening;
}

static void handle_wake_detected(void)
{
    s_listening = true;
    joshu_events_post_simple(JOSHU_EVT_WAKE_WORD_DETECTED);

    joshu_settings_t settings;
    uint32_t hangover_ms = 700;
    uint32_t max_utterance_ms = 15000;
    if (joshu_storage_load_settings(&settings) == ESP_OK) {
        hangover_ms = settings.silence_timeout_ms;
        max_utterance_ms = settings.max_utterance_ms;
    }
    joshu_vad_init(&s_vad, 500.0f, hangover_ms, max_utterance_ms);

    /* Discard pre-wake audio: only post-wake utterance audio may leave the
     * device. Collect the utterance in PSRAM so a paired device can send it
     * to Groq after the VAD detects silence. */
    joshu_audio_flush();
    utterance_reset();
    size_t capacity = (size_t)max_utterance_ms * JOSHU_AUDIO_SAMPLE_RATE / 1000U;
    s_utterance = heap_caps_malloc(capacity * sizeof(int16_t),
                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_utterance == NULL) {
        s_utterance = malloc(capacity * sizeof(int16_t));
    }
    if (s_utterance != NULL) {
        s_utterance_cap = capacity;
        s_utterance_collect = true;
    }
}

static void handle_utterance_end(void)
{
    s_listening = false;
    joshu_events_post_simple(JOSHU_EVT_VAD_SILENCE_TIMEOUT);
    s_utterance_collect = false;

    if (s_utterance != NULL && s_utterance_len > 0) {
        if (joshu_groq_ready()) {
            esp_err_t err = joshu_groq_submit_turn(s_utterance, s_utterance_len);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "AI turn not queued: %s", esp_err_to_name(err));
            }
        } else {
            joshu_error_event_t event = {0};
            event.subsystem = "ai";
            event.code = ESP_ERR_INVALID_STATE;
            event.recoverable = true;
            snprintf(event.message, sizeof(event.message), "%s",
                     "No Groq key. Pair with the laptop backend.");
            joshu_events_post(JOSHU_EVT_CLOUD_ERROR, &event, sizeof(event));
        }
    }
    utterance_reset();
}

static void voice_task(void *arg)
{
    (void)arg;
    int16_t block[JOSHU_AUDIO_BLOCK_SAMPLES];

    while (s_running) {
        if (joshu_input_mic_privacy_engaged()) {
            if (s_listening) {
                s_listening = false;
            }
            if (s_utterance != NULL) {
                utterance_reset();
            }
            joshu_audio_capture_stop();
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        if (!joshu_audio_capture_active()) {
            esp_err_t err = joshu_audio_capture_start();
            if (err != ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(200));
                continue;
            }
        }

        size_t samples = 0;
        esp_err_t err = joshu_audio_read(block, JOSHU_AUDIO_BLOCK_SAMPLES, &samples, 100);
        if (err != ESP_OK || samples == 0) {
            continue;
        }

        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);

        if (!s_listening) {
            bool detected = false;
            if (joshu_wakeword_feed(block, samples, &detected) == ESP_OK && detected) {
                handle_wake_detected();
            }
            continue;
        }

        if (s_utterance_collect && s_utterance != NULL &&
            s_utterance_len + samples <= s_utterance_cap) {
            memcpy(s_utterance + s_utterance_len, block,
                   samples * sizeof(int16_t));
            s_utterance_len += samples;
        } else if (s_utterance_collect) {
            s_utterance_collect = false;
        }

        joshu_vad_event_t event = joshu_vad_process(&s_vad, block, samples, now_ms);
        switch (event) {
        case JOSHU_VAD_SPEECH_START:
            joshu_events_post_simple(JOSHU_EVT_VAD_SPEECH_STARTED);
            break;
        case JOSHU_VAD_UTTERANCE_END:
            handle_utterance_end();
            break;
        default:
            break;
        }

        /* Cloud streaming is owned by joshu_cloud_client; it refuses audio
         * until an authenticated session exists. No upload happens here
         * before the wake word. */
    }

    joshu_audio_capture_stop();
    utterance_reset();
    s_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t joshu_voice_start(void)
{
    if (!joshu_voice_wake_word_available()) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (joshu_input_mic_privacy_engaged()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_task != NULL) {
        return ESP_OK;
    }
    s_running = true;
    BaseType_t ok = xTaskCreate(voice_task, "joshu_voice", VOICE_TASK_STACK, NULL,
                                VOICE_TASK_PRIORITY, &s_task);
    if (ok != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t joshu_voice_stop(void)
{
    if (s_task == NULL) {
        return ESP_OK;
    }
    s_running = false;
    while (s_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    s_listening = false;
    utterance_reset();
    return joshu_audio_capture_stop();
}

void joshu_voice_handle_privacy(bool engaged)
{
    if (engaged) {
        s_listening = false;
        utterance_reset();
        joshu_audio_capture_stop();
        joshu_audio_flush();
        ESP_LOGW(TAG, "Microphone capture stopped: physical privacy engaged");
    } else if (s_running && !joshu_input_mic_privacy_engaged()) {
        joshu_audio_capture_start();
    }
}
