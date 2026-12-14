#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_VAD_IDLE = 0,
    JOSHU_VAD_SPEECH_START,
    JOSHU_VAD_SPEECH_ACTIVE,
    JOSHU_VAD_SILENCE_HANGOVER,
    JOSHU_VAD_UTTERANCE_END,
} joshu_vad_event_t;

typedef struct {
    float threshold;
    float noise_floor;
    float noise_alpha;
    uint32_t hangover_ms;
    uint32_t max_utterance_ms;
    uint32_t silence_since_ms;
    uint32_t utterance_started_ms;
    bool in_speech;
    bool in_hangover;
} joshu_vad_t;

void joshu_vad_init(joshu_vad_t *vad, float threshold, uint32_t hangover_ms,
                    uint32_t max_utterance_ms);

/* Process one PCM16 block. now_ms is a monotonic timestamp. Returns the
 * transition that occurred, or JOSHU_VAD_SPEECH_ACTIVE while speech
 * continues and JOSHU_VAD_IDLE while idle. */
joshu_vad_event_t joshu_vad_process(joshu_vad_t *vad, const int16_t *samples, size_t count,
                                    uint32_t now_ms);

#ifdef __cplusplus
}
#endif
