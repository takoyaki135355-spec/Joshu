#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Direct Groq client for the device.
 *
 * At first boot there is no key. The owner runs the Joshu backend on a laptop,
 * which prints a pairing code; the device's setup page stores the laptop
 * address and code. joshu_groq_pair() claims the key and stores it in NVS
 * (joshu_secrets), after which all calls go straight to Groq from the device.
 *
 * Keys are never written to logs, SD card, settings backups or source. NVS
 * encryption is off in this prototype, so flash readout exposes the key.
 */
esp_err_t joshu_groq_init(void);
bool joshu_groq_ready(void);
const char *joshu_groq_last_error(void);

/* Ask the laptop broker for the key and persist it in NVS. Clears the stored
 * pairing code and posting JOSHU_EVT_AI_PROVIDER_READY on success. */
esp_err_t joshu_groq_pair(const char *broker_url, const char *pairing_code);

/* Speech-to-text of mono PCM16 at 16 kHz. */
esp_err_t joshu_groq_transcribe(const int16_t *pcm, size_t samples, char *out,
                                size_t out_size);

/* Streamed reasoning reply. Posts AI_STREAM_* / AI_TEXT_CHUNK events and
 * appends text to the AI Assistant app. */
esp_err_t joshu_groq_reply(const char *transcript, char *out, size_t out_size);

/* Text-to-speech; plays the returned WAV through the I2S amplifier. */
esp_err_t joshu_groq_speak(const char *text);

/* Queue STT -> reasoning -> TTS for one captured utterance. Copies the PCM
 * and returns immediately; one turn runs at a time. */
esp_err_t joshu_groq_submit_turn(const int16_t *pcm, size_t samples);

#ifdef __cplusplus
}
#endif
