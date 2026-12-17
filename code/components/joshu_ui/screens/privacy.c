#include "ui_internal.h"

#include "esp_heap_caps.h"

#include "joshu_character.h"
#include "joshu_ui_draw.h"

#define PRIVACY_AVATAR_SIZE 240
#define PRIVACY_AVATAR_BYTES \
    (PRIVACY_AVATAR_SIZE * PRIVACY_AVATAR_SIZE * sizeof(uint16_t))

/* The main display shows only the privacy avatar while privacy mode is
 * engaged: no clock, apps, notifications or diagnostics. */
void joshu_ui_screen_privacy(void)
{
    static uint16_t *s_privacy_frame;

    joshu_ui_draw_fill_rect(0, 0, joshu_ui_width(), joshu_ui_height(), 0x0000);

    if (s_privacy_frame == NULL) {
        s_privacy_frame = (uint16_t *)heap_caps_malloc(
            PRIVACY_AVATAR_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (s_privacy_frame == NULL) {
            s_privacy_frame = (uint16_t *)heap_caps_malloc(PRIVACY_AVATAR_BYTES,
                                                           MALLOC_CAP_8BIT);
        }
    }
    if (s_privacy_frame == NULL) {
        return;
    }

    if (joshu_character_render_frame(JOSHU_CHAR_PRIVACY, s_privacy_frame,
                                     PRIVACY_AVATAR_BYTES) != ESP_OK) {
        return;
    }

    int panel_w = joshu_ui_width();
    int panel_h = joshu_ui_height();
    int side = panel_h < panel_w ? panel_h : panel_w;
    int dst_x = (panel_w - side) / 2;
    int dst_y = (panel_h - side) / 2;
    joshu_ui_draw_rgb565_scaled(s_privacy_frame, PRIVACY_AVATAR_SIZE,
                                PRIVACY_AVATAR_SIZE, dst_x, dst_y, side, side);
}
