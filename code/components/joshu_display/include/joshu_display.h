#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_DISPLAY_MAIN = 0,
    JOSHU_DISPLAY_CHARACTER,
} joshu_display_id_t;

/* Initialise both SPI panels on separate SPI hosts. A failed character panel
 * does not invalidate the main panel; query readiness per display. */
esp_err_t joshu_display_init(void);

bool joshu_display_ready(joshu_display_id_t id);
uint16_t joshu_display_width(joshu_display_id_t id);
uint16_t joshu_display_height(joshu_display_id_t id);

/* Backlight percentage 0..100 for the main display. The schedule/override
 * decision belongs to joshu_storage settings, not this driver. */
esp_err_t joshu_display_set_backlight(uint8_t percent);
esp_err_t joshu_display_set_backlight_for(joshu_display_id_t id, uint8_t percent);

/* Flush one full RGB565 frame, top-left origin. */
esp_err_t joshu_display_main_flush(const void *pixels, size_t bytes);

/* Blit an RGB565 rectangle to the round character display. */
esp_err_t joshu_display_character_blit_rgb565(uint16_t x, uint16_t y,
                                              uint16_t width, uint16_t height,
                                              const uint16_t *pixels);

/* Fill the whole panel with one RGB565 colour (used for startup tests). */
esp_err_t joshu_display_fill(joshu_display_id_t id, uint16_t color);

#ifdef __cplusplus
}
#endif
