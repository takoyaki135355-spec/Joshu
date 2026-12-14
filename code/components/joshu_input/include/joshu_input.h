#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Configure encoder GPIOs and interrupt handlers, privacy input and status
 * LED. Does not start the polling task. */
esp_err_t joshu_input_init(void);

/* Start the debounce/classification task that posts semantic events. */
esp_err_t joshu_input_start(void);
esp_err_t joshu_input_stop(void);

/* Physical microphone privacy boundary.
 *
 * The latching privacy switch physically disconnects the microphone. The GPIO
 * only reports its position. Firmware must never treat a software flag as
 * equivalent, and must never claim the microphone is muted unless this
 * physical state is engaged. */
bool joshu_input_mic_privacy_engaged(void);

/* Raw auxiliary button (used by tests/bring-up only). */
bool joshu_input_aux_button_pressed(void);

#ifdef __cplusplus
}
#endif
