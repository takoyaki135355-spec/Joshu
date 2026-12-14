#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t joshu_voice_init(void);
esp_err_t joshu_voice_start(void);
esp_err_t joshu_voice_stop(void);

bool joshu_voice_wake_word_available(void);
bool joshu_voice_listening(void);

/* Called by the input/privacy path. When engaged, capture is stopped and all
 * buffered microphone data is discarded. */
void joshu_voice_handle_privacy(bool engaged);

/* Provider-independent local TTS boundary. Q100 selects local English TTS,
 * which is a hard blocker until a benchmarked engine is chosen. */
typedef esp_err_t (*joshu_tts_pcm_cb_t)(const int16_t *pcm, size_t sample_count,
                                        void *user_ctx);
typedef struct {
    esp_err_t (*init)(void);
    esp_err_t (*synthesize_stream)(const char *utf8_text, joshu_tts_pcm_cb_t on_pcm,
                                   void *user_ctx);
} joshu_tts_engine_t;

typedef struct {
    const joshu_tts_engine_t *engine;
    bool initialised;
} joshu_speech_output_t;

esp_err_t joshu_speech_output_init(void);
bool joshu_speech_output_available(void);
esp_err_t joshu_speech_speak(const char *text);

#ifdef __cplusplus
}
#endif
