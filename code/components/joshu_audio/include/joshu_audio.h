#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t joshu_audio_init(void);
esp_err_t joshu_audio_deinit(void);

/* Capture starts only when the physical microphone privacy switch allows it.
 * Returns ESP_ERR_INVALID_STATE otherwise. */
esp_err_t joshu_audio_capture_start(void);
esp_err_t joshu_audio_capture_stop(void);
bool joshu_audio_capture_active(void);

/* Read mono signed 16-bit samples from the bounded capture ring.
 * Stale data is dropped on overflow and counted in diagnostics. */
esp_err_t joshu_audio_read(int16_t *samples, size_t max_samples, size_t *out_samples,
                           uint32_t timeout_ms);

/* Discard buffered microphone samples (privacy transition, wake reset). */
void joshu_audio_flush(void);

/* Blocking playback of mono signed 16-bit PCM at JOSHU_AUDIO_SAMPLE_RATE.
 * The capture path is stopped during playback (half-duplex) and restored
 * afterwards when it was running and privacy permits. */
esp_err_t joshu_audio_play_pcm(const int16_t *pcm, size_t samples, uint32_t timeout_ms);
esp_err_t joshu_audio_play_tone(uint16_t frequency_hz, uint16_t duration_ms);

esp_err_t joshu_audio_set_volume(uint8_t percent);
uint8_t joshu_audio_volume(void);

#ifdef __cplusplus
}
#endif
