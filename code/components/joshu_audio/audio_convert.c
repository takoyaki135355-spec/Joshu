#include "joshu_audio_convert.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

void joshu_audio_mono_to_stereo_scaled(const int16_t *mono, size_t samples,
                                       int16_t *stereo, uint8_t volume_percent)
{
    if (mono == NULL || stereo == NULL) {
        return;
    }
    if (volume_percent > 100) {
        volume_percent = 100;
    }
    for (size_t i = 0; i < samples; ++i) {
        int32_t scaled = ((int32_t)mono[i] * volume_percent) / 100;
        if (scaled > INT16_MAX) {
            scaled = INT16_MAX;
        } else if (scaled < INT16_MIN) {
            scaled = INT16_MIN;
        }
        stereo[i * 2] = (int16_t)scaled;
        stereo[i * 2 + 1] = (int16_t)scaled;
    }
}

float joshu_audio_mean_amplitude(const int16_t *samples, size_t count)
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
