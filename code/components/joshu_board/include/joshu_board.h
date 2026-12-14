#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t flash_size_bytes;
    uint32_t psram_size_bytes;
    uint16_t chip_revision;
    uint8_t chip_cores;
    char model[24];
} joshu_board_info_t;

/* Early board bring-up: safe GPIO defaults and detection of flash/PSRAM.
 * Must run before the core initialises subsystem drivers. */
esp_err_t joshu_board_init(void);

/* Detected flash/PSRAM sizes. Returns ESP_ERR_INVALID_STATE before init. */
esp_err_t joshu_board_get_info(joshu_board_info_t *out);

/* Log the detected hardware and validate it against the N16R8 target.
 * Returns ESP_ERR_INVALID_SIZE if the detected capacity is below the target,
 * so release builds can fail loudly instead of silently misbehaving. */
esp_err_t joshu_board_validate_capacity(void);

/* Physical privacy button raw state (pressed = true). The microphone
 * disconnect itself, not this GPIO, remains the privacy boundary. */
bool joshu_board_privacy_button_pressed(void);

/* Privacy indicator LED. */
esp_err_t joshu_board_set_privacy_led(bool on);

#ifdef __cplusplus
}
#endif
