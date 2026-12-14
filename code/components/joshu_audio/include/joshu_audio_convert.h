#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Convert mono PCM16 into interleaved stereo duplicates (for the class-D
 * amplifier's I2S input) while applying a 0..100 volume scale. */
void joshu_audio_mono_to_stereo_scaled(const int16_t *mono, size_t samples,
                                       int16_t *stereo, uint8_t volume_percent);

/* Mean absolute amplitude of a PCM16 block, used by the VAD. */
float joshu_audio_mean_amplitude(const int16_t *samples, size_t count);

#ifdef __cplusplus
}
#endif
