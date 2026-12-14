#include "joshu_voice.h"

#include <stddef.h>

#include "esp_log.h"

#include "joshu_diagnostics.h"

static const char *TAG = "joshu_tts";

static bool s_initialised;

esp_err_t joshu_speech_output_init(void)
{
    s_initialised = true;

    /* ESP-SR's documented speech synthesis is Chinese-only, and no separate
     * local English engine has passed the Milestone 7 benchmark. Do not
     * silently fall back to cloud TTS: Q100 selected local synthesis. */
    ESP_LOGW(TAG, "Local English TTS unavailable: engine selection is a blocker");
    joshu_diagnostics_report("tts", ESP_ERR_NOT_SUPPORTED, JOSHU_SEV_WARNING, true,
                             "local English TTS engine not selected");
    return ESP_OK;
}

bool joshu_speech_output_available(void)
{
    return false;
}

esp_err_t joshu_speech_speak(const char *text)
{
    if (text == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialised) {
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_ERR_NOT_SUPPORTED;
}
