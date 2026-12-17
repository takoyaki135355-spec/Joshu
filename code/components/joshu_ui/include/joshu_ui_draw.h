#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#include "joshu_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Framebuffer drawing API for the 3.5" main display. All calls happen on the
 * UI task; apps must not draw from their own tasks. */

uint16_t joshu_ui_width(void);
uint16_t joshu_ui_height(void);

uint16_t joshu_ui_color_bg(void);
uint16_t joshu_ui_color_fg(void);
uint16_t joshu_ui_color_muted(void);
uint16_t joshu_ui_color_accent(void);
uint16_t joshu_ui_color_panel(void);

void joshu_ui_draw_clear(void);
void joshu_ui_draw_fill_rect(int x, int y, int width, int height, uint16_t color);
void joshu_ui_draw_rect(int x, int y, int width, int height, uint16_t color);
void joshu_ui_draw_text(int x, int y, const char *text, uint16_t color, int scale);
int joshu_ui_draw_text_width(const char *text, int scale);
void joshu_ui_draw_text_centered(int center_x, int y, const char *text, uint16_t color,
                                 int scale);
void joshu_ui_draw_hline(int x, int y, int width, uint16_t color);

/* Draw an RGB565 bitmap scaled with nearest-neighbour sampling into the
 * destination rectangle. Source and destination are clipped safely. */
void joshu_ui_draw_rgb565_scaled(const uint16_t *pixels, int src_width, int src_height,
                                 int dst_x, int dst_y, int dst_width, int dst_height);

/* Push the composed framebuffer to the main panel. */
esp_err_t joshu_ui_draw_flush(void);

#ifdef __cplusplus
}
#endif
