#include "joshu_vad.h"

#include <stdlib.h>

void joshu_vad_init(joshu_vad_t *vad, float threshold, uint32_t hangover_ms,
                    uint32_t max_utterance_ms)
{
    if (vad == NULL) {
        return;
    }
    vad->threshold = threshold > 0 ? threshold : 500.0f;
    vad->noise_floor = threshold > 0 ? threshold / 2.0f : 250.0f;
    vad->noise_alpha = 0.02f;
    vad->hangover_ms = hangover_ms > 0 ? hangover_ms : 700;
    vad->max_utterance_ms = max_utterance_ms > 0 ? max_utterance_ms : 15000;
    vad->silence_since_ms = 0;
    vad->utterance_started_ms = 0;
    vad->in_speech = false;
    vad->in_hangover = false;
}

static float frame_amplitude(const int16_t *samples, size_t count)
{
    if (samples == NULL || count == 0) {
        return 0.0f;
    }
    uint64_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        sum += (uint32_t)abs((int)samples[i]);
    }
    return (float)sum / (float)count;
}

joshu_vad_event_t joshu_vad_process(joshu_vad_t *vad, const int16_t *samples, size_t count,
                                    uint32_t now_ms)
{
    if (vad == NULL || samples == NULL || count == 0) {
        return JOSHU_VAD_IDLE;
    }

    float amplitude = frame_amplitude(samples, count);
    float effective_threshold = vad->threshold;
    if (vad->noise_floor * 2.0f > effective_threshold) {
        effective_threshold = vad->noise_floor * 2.0f;
    }
    bool speech = amplitude > effective_threshold;

    if (!vad->in_speech) {
        if (!speech) {
            vad->noise_floor = (1.0f - vad->noise_alpha) * vad->noise_floor +
                               vad->noise_alpha * amplitude;
        }
        if (speech) {
            vad->in_speech = true;
            vad->in_hangover = false;
            vad->utterance_started_ms = now_ms;
            vad->silence_since_ms = now_ms;
            return JOSHU_VAD_SPEECH_START;
        }
        return JOSHU_VAD_IDLE;
    }

    if ((uint32_t)(now_ms - vad->utterance_started_ms) >= vad->max_utterance_ms) {
        vad->in_speech = false;
        vad->in_hangover = false;
        return JOSHU_VAD_UTTERANCE_END;
    }

    if (speech) {
        vad->in_hangover = false;
        vad->silence_since_ms = now_ms;
        return JOSHU_VAD_SPEECH_ACTIVE;
    }

    if (!vad->in_hangover) {
        vad->in_hangover = true;
        vad->silence_since_ms = now_ms;
        return JOSHU_VAD_SILENCE_HANGOVER;
    }

    if ((uint32_t)(now_ms - vad->silence_since_ms) >= vad->hangover_ms) {
        vad->in_speech = false;
        vad->in_hangover = false;
        return JOSHU_VAD_UTTERANCE_END;
    }

    return JOSHU_VAD_SILENCE_HANGOVER;
}
