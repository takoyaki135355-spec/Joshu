#include "joshu_ui_draw.h"

#include <stdint.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "joshu/app_config.h"
#include "joshu_display.h"

static const char *TAG = "joshu_ui_draw";

static uint16_t *s_framebuffer;
static uint16_t s_width;
static uint16_t s_height;

static uint16_t s_bg = 0x0000;
static uint16_t s_fg = 0xFFFF;
static uint16_t s_muted = 0x7BEF;
static uint16_t s_accent = 0x07FF;
static uint16_t s_panel = 0x1082;

/* 5x7 'classic' bitmap font, column-major, ASCII offset 32.
 * Source: Adafruit GFX Library, BSD licence. */
extern const unsigned char joshu_ui_font5x7[256 * 5];

uint16_t joshu_ui_width(void) { return s_width; }
uint16_t joshu_ui_height(void) { return s_height; }
uint16_t joshu_ui_color_bg(void) { return s_bg; }
uint16_t joshu_ui_color_fg(void) { return s_fg; }
uint16_t joshu_ui_color_muted(void) { return s_muted; }
uint16_t joshu_ui_color_accent(void) { return s_accent; }
uint16_t joshu_ui_color_panel(void) { return s_panel; }

esp_err_t joshu_ui_draw_init(void)
{
    s_width = joshu_display_width(JOSHU_DISPLAY_MAIN);
    s_height = joshu_display_height(JOSHU_DISPLAY_MAIN);
    if (s_width == 0 || s_height == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    size_t bytes = (size_t)s_width * s_height * sizeof(uint16_t);
    s_framebuffer = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_framebuffer == NULL) {
        s_framebuffer = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
    }
    if (s_framebuffer == NULL) {
        ESP_LOGE(TAG, "Cannot allocate %u-byte framebuffer", (unsigned)bytes);
        return ESP_ERR_NO_MEM;
    }
    memset(s_framebuffer, 0, bytes);
    return ESP_OK;
}

void joshu_ui_draw_apply_palette(joshu_theme_mode_t theme, bool light)
{
    if (theme == JOSHU_THEME_LIGHT || (theme == JOSHU_THEME_AUTO && light)) {
        s_bg = 0xFFFF;
        s_fg = 0x0000;
        s_muted = 0x8410;
        s_accent = 0x001F;
        s_panel = 0xE71C;
    } else {
        s_bg = 0x0000;
        s_fg = 0xFFFF;
        s_muted = 0x7BEF;
        s_accent = 0x07FF;
        s_panel = 0x1082;
    }
}

void joshu_ui_draw_clear(void)
{
    if (s_framebuffer == NULL) {
        return;
    }
    size_t count = (size_t)s_width * s_height;
    for (size_t i = 0; i < count; ++i) {
        s_framebuffer[i] = s_bg;
    }
}

void joshu_ui_draw_fill_rect(int x, int y, int width, int height, uint16_t color)
{
    if (s_framebuffer == NULL || width <= 0 || height <= 0) {
        return;
    }
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + width;
    int y1 = y + height;
    if (x1 > (int)s_width) x1 = s_width;
    if (y1 > (int)s_height) y1 = s_height;
    for (int row = y0; row < y1; ++row) {
        uint16_t *line = &s_framebuffer[(size_t)row * s_width];
        for (int col = x0; col < x1; ++col) {
            line[col] = color;
        }
    }
}

void joshu_ui_draw_hline(int x, int y, int width, uint16_t color)
{
    joshu_ui_draw_fill_rect(x, y, width, 1, color);
}

void joshu_ui_draw_rgb565_scaled(const uint16_t *pixels, int src_width, int src_height,
                                 int dst_x, int dst_y, int dst_width, int dst_height)
{
    if (s_framebuffer == NULL || pixels == NULL || src_width <= 0 || src_height <= 0 ||
        dst_width <= 0 || dst_height <= 0) {
        return;
    }

    for (int row = 0; row < dst_height; ++row) {
        int y = dst_y + row;
        if (y < 0 || y >= (int)s_height) {
            continue;
        }
        int src_y = (int)(((int64_t)row * src_height) / dst_height);
        if (src_y >= src_height) {
            src_y = src_height - 1;
        }
        const uint16_t *src_row = &pixels[(size_t)src_y * src_width];
        uint16_t *dst_row = &s_framebuffer[(size_t)y * s_width];
        for (int col = 0; col < dst_width; ++col) {
            int x = dst_x + col;
            if (x < 0 || x >= (int)s_width) {
                continue;
            }
            int src_x = (int)(((int64_t)col * src_width) / dst_width);
            if (src_x >= src_width) {
                src_x = src_width - 1;
            }
            dst_row[x] = src_row[src_x];
        }
    }
}

void joshu_ui_draw_rect(int x, int y, int width, int height, uint16_t color)
{
    joshu_ui_draw_fill_rect(x, y, width, 1, color);
    joshu_ui_draw_fill_rect(x, y + height - 1, width, 1, color);
    joshu_ui_draw_fill_rect(x, y, 1, height, color);
    joshu_ui_draw_fill_rect(x + width - 1, y, 1, height, color);
}

int joshu_ui_draw_text_width(const char *text, int scale)
{
    if (text == NULL || scale <= 0) {
        return 0;
    }
    size_t len = strlen(text);
    if (len == 0) {
        return 0;
    }
    return (int)(len * 6 * (size_t)scale) - scale;
}

void joshu_ui_draw_text(int x, int y, const char *text, uint16_t color, int scale)
{
    if (s_framebuffer == NULL || text == NULL || scale <= 0) {
        return;
    }

    int cursor_x = x;
    for (const unsigned char *ch = (const unsigned char *)text; *ch != '\0'; ++ch) {
        unsigned char c = *ch;
        if (c < 32 || c > 126) {
            c = '?';
        }
        const unsigned char *glyph = &joshu_ui_font5x7[c * 5];
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; ++row) {
                if (bits & (1U << row)) {
                    joshu_ui_draw_fill_rect(cursor_x + col * scale, y + row * scale,
                                            scale, scale, color);
                }
            }
        }
        cursor_x += 6 * scale;
    }
}

void joshu_ui_draw_text_centered(int center_x, int y, const char *text, uint16_t color,
                                 int scale)
{
    int width = joshu_ui_draw_text_width(text, scale);
    joshu_ui_draw_text(center_x - width / 2, y, text, color, scale);
}

esp_err_t joshu_ui_draw_flush(void)
{
    if (s_framebuffer == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return joshu_display_main_flush(s_framebuffer,
                                    (size_t)s_width * s_height * sizeof(uint16_t));
}
