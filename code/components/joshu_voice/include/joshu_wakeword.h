#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Local wake-word engine boundary.
 *
 * The canonical phrase is "josh" (see include/config.h). Stock ESP-SR models
 * do not recognise it, so this implementation reports the engine as
 * unavailable until a custom model is benchmarked on the target board.
 * Microphone audio is never uploaded before this engine reports a wake. */
esp_err_t joshu_wakeword_init(void);
bool joshu_wakeword_available(void);

/* Feed mono 16 kHz PCM16. detected is set when the wake word is recognised. */
esp_err_t joshu_wakeword_feed(const int16_t *samples, size_t count, bool *detected);

#ifdef __cplusplus
}
#endif
