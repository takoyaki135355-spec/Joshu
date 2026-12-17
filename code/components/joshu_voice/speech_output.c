#include "joshu_voice.h"

#include <stddef.h>

#include "esp_log.h"

#include "joshu_diagnostics.h"
#include "joshu_groq.h"

static const char *TAG = "joshu_tts";

static bool s_initialised;

esp_err_t joshu_speech_output_init(void)
{
    s_initialised = true;

    /* ESP-SR's documented speech synthesis is Chinese-only, and no separate
     * local English engine has passed the Milestone 7 benchmark. The owner
     * opted into cloud TTS from the paired Groq key, so playback is available
     * whenever joshu_groq_ready() is true; local synthesis remains blocked. */
    ESP_LOGI(TAG, "Local English TTS unavailable; Groq cloud TTS is used when paired");
    joshu_diagnostics_report("tts", ESP_ERR_NOT_SUPPORTED, JOSHU_SEV_WARNING, true,
                             "local English TTS engine not selected");
    return ESP_OK;
}

bool joshu_speech_output_available(void)
{
    return s_initialised && joshu_groq_ready();
}

esp_err_t joshu_speech_speak(const char *text)
{
    if (text == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialised) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!joshu_groq_ready()) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return joshu_groq_speak(text);
}
