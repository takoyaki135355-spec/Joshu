#pragma once

#include "esp_lcd_panel_io.h"

#include "joshu_display.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Panel-agnostic handle. The exact main panel controller is still a
 * PLACEHOLDER; swapping it only changes the init table and id in this
 * component, never app/UI code. */
typedef struct {
    joshu_display_id_t id;
    esp_lcd_panel_io_handle_t io;
    uint16_t width;
    uint16_t height;
    uint8_t rotation;
    bool inverted;
    bool ready;
} joshu_panel_t;

esp_err_t joshu_panel_main_init(joshu_panel_t *panel);
esp_err_t joshu_panel_character_init(joshu_panel_t *panel);

esp_err_t joshu_panel_set_window(joshu_panel_t *panel, uint16_t x0, uint16_t y0,
                                 uint16_t x1, uint16_t y1);
esp_err_t joshu_panel_flush(joshu_panel_t *panel, const void *pixels, size_t bytes);
esp_err_t joshu_panel_blit(joshu_panel_t *panel, uint16_t x, uint16_t y, uint16_t width,
                           uint16_t height, const uint16_t *pixels);
esp_err_t joshu_panel_fill(joshu_panel_t *panel, uint16_t color);

#ifdef __cplusplus
}
#endif
