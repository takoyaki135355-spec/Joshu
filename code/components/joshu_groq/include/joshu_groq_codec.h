#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_GROQ_SSE_IGNORE = 0,
    JOSHU_GROQ_SSE_DATA,
    JOSHU_GROQ_SSE_DONE,
} joshu_groq_sse_kind_t;

typedef struct {
    uint32_t sample_rate;
    uint16_t channels;
    uint16_t bits_per_sample;
    size_t data_offset;
    size_t data_length;
} joshu_groq_wav_info_t;

/* Write a canonical 44-byte PCM16 WAV header. */
esp_err_t joshu_groq_wav_header(uint8_t *out, size_t out_size, uint32_t sample_rate,
                                uint16_t channels, uint16_t bits_per_sample,
                                uint32_t data_bytes);

/* Parse RIFF/WAVE PCM16 metadata and locate the data chunk. */
esp_err_t joshu_groq_wav_parse(const uint8_t *data, size_t length,
                               joshu_groq_wav_info_t *out);

/* Decode mono/stereo PCM16 WAV to mono PCM16 at 16 kHz (linear resample). */
esp_err_t joshu_groq_wav_decode_16k(const uint8_t *wav, size_t wav_len, int16_t *out,
                                    size_t out_capacity, size_t *out_samples);

/* Linear resample of mono PCM16. Returns samples written. */
size_t joshu_groq_resample_mono(const int16_t *in, size_t in_samples, uint32_t in_rate,
                                int16_t *out, size_t out_capacity, uint32_t out_rate);

/* Extract the string value of "key" from a JSON document. Handles common
 * escapes. Truncates safely if out is too small. */
esp_err_t joshu_groq_json_string(const char *json, size_t json_len, const char *key,
                                 char *out, size_t out_size);

/* Classify an SSE line; strips "data:" prefix and trims CR/LF into payload. */
joshu_groq_sse_kind_t joshu_groq_sse_line(const char *line, size_t line_len,
                                          char *payload, size_t payload_size);

/* Build the multipart/form-data body for Groq transcription. */
esp_err_t joshu_groq_build_transcription_body(const char *boundary, const uint8_t *wav,
                                              size_t wav_len, const char *model,
                                              uint8_t *out, size_t out_capacity,
                                              size_t *out_length);

#ifdef __cplusplus
}
#endif
