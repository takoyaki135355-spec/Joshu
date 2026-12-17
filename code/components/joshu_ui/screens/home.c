#include "ui_internal.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "joshu_ui_draw.h"

#define JOSHU_UI_HEADER_HEIGHT 44

void joshu_ui_screen_clock(void)
{
    char time_text[16];
    char date_text[32];
    joshu_ui_format_clock(time_text, sizeof(time_text), date_text, sizeof(date_text));

    joshu_ui_draw_clear();

    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 86, time_text,
                                joshu_ui_color_fg(), 7);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 170, date_text,
                                joshu_ui_color_muted(), 2);

    joshu_ui_status_t *status = &joshu_ui_state()->status;
    char line[96];
    snprintf(line, sizeof(line), "%s%s%s",
             status->wifi_connected ? "Wi-Fi connected" : "Wi-Fi offline",
             status->storage_ready ? "  |  SD ready" : "  |  SD unavailable",
             status->cloud_connected ? "  |  Cloud" : "");
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 218, line,
                                status->degraded ? joshu_ui_color_accent()
                                                 : joshu_ui_color_muted(), 1);

    if (status->status_text[0] != '\0') {
        joshu_ui_draw_text_centered(joshu_ui_width() / 2, 240, status->status_text,
                                    joshu_ui_color_accent(), 1);
    }

    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 288,
                                "Turn the dial to browse apps", joshu_ui_color_muted(), 1);

    if (joshu_ui_state()->settings.brightness_override_enabled) {
        joshu_ui_draw_text(8, 8, "BRIGHTNESS OVERRIDE", joshu_ui_color_muted(), 1);
    }
}

void joshu_ui_screen_nav(void)
{
    joshu_ui_context_t *ui = joshu_ui_state();
    size_t count = joshu_app_registry_count();

    joshu_ui_draw_clear();
    joshu_ui_draw_text(16, 10, "Apps", joshu_ui_color_fg(), 3);
    joshu_ui_draw_hline(16, 38, joshu_ui_width() - 32, joshu_ui_color_panel());

    if (count == 0) {
        joshu_ui_draw_text_centered(joshu_ui_width() / 2, 150, "No apps registered",
                                    joshu_ui_color_muted(), 2);
        return;
    }

    for (int offset = -2; offset <= 2; ++offset) {
        int index = (int)ui->nav_index + offset;
        while (index < 0) {
            index += (int)count;
        }
        index %= (int)count;

        const joshu_app_t *app = joshu_app_registry_at((size_t)index);
        if (app == NULL) {
            continue;
        }

        int center_x = (int)joshu_ui_width() / 2 + offset * 150;
        int width = offset == 0 ? 150 : 120;
        int height = offset == 0 ? 120 : 90;
        int y = offset == 0 ? 80 : 95;

        uint16_t bg = offset == 0 ? joshu_ui_color_panel() : joshu_ui_color_bg();
        uint16_t fg = offset == 0 ? joshu_ui_color_accent() : joshu_ui_color_muted();
        joshu_ui_draw_fill_rect(center_x - width / 2, y, width, height, bg);
        joshu_ui_draw_rect(center_x - width / 2, y, width, height, fg);

        int text_scale = offset == 0 ? 2 : 1;
        int text_width = joshu_ui_draw_text_width(app->display_name, text_scale);
        if (text_width > width - 16) {
            text_scale = 1;
        }
        joshu_ui_draw_text_centered(center_x, y + height / 2 - 8, app->display_name, fg,
                                    text_scale);
    }

    char hint[64];
    snprintf(hint, sizeof(hint), "%u / %u   Press the dial to open",
             (unsigned)(ui->nav_index + 1), (unsigned)count);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 248, hint, joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 272,
                                "Long press returns home", joshu_ui_color_muted(), 1);
}

void joshu_ui_screen_app(void)
{
    joshu_ui_context_t *ui = joshu_ui_state();
    if (ui->app == NULL) {
        return;
    }

    joshu_ui_draw_clear();
    joshu_ui_draw_fill_rect(0, 0, joshu_ui_width(), JOSHU_UI_HEADER_HEIGHT,
                            joshu_ui_color_panel());
    joshu_ui_draw_text(14, 10, ui->app->display_name, joshu_ui_color_fg(), 2);

    char time_text[16];
    char date_text[32];
    joshu_ui_format_clock(time_text, sizeof(time_text), date_text, sizeof(date_text));
    int time_width = joshu_ui_draw_text_width(time_text, 2);
    joshu_ui_draw_text((int)joshu_ui_width() - time_width - 14, 10, time_text,
                       joshu_ui_color_accent(), 2);

    if (ui->app->build_view != NULL) {
        ui->app->build_view(NULL);
    }

    joshu_ui_draw_text_centered(joshu_ui_width() / 2, (int)joshu_ui_height() - 18,
                                "Long press returns home", joshu_ui_color_muted(), 1);
}

void joshu_ui_screen_notification(void)
{
    joshu_ui_context_t *ui = joshu_ui_state();
    joshu_ui_draw_clear();
    joshu_ui_draw_fill_rect(0, 0, joshu_ui_width(), joshu_ui_height(),
                            joshu_ui_color_panel());
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 52, "Notification",
                                joshu_ui_color_accent(), 2);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 108, ui->notification.title,
                                joshu_ui_color_fg(), 3);

    /* Simple two-line wrap for the 192-character message. */
    char line[42];
    const char *cursor = ui->notification.message;
    int y = 168;
    for (int i = 0; i < 3 && cursor != NULL && cursor[0] != '\0'; ++i) {
        size_t take = strlen(cursor);
        if (take > 40) {
            take = 40;
            while (take > 0 && cursor[take] != ' ') {
                --take;
            }
            if (take == 0) {
                take = 40;
            }
        }
        memcpy(line, cursor, take);
        line[take] = '\0';
        joshu_ui_draw_text_centered(joshu_ui_width() / 2, y, line,
                                    joshu_ui_color_fg(), 1);
        cursor += take;
        while (*cursor == ' ') {
            ++cursor;
        }
        y += 14;
    }

    joshu_ui_draw_text_centered(joshu_ui_width() / 2, (int)joshu_ui_height() - 34,
                                "Press the dial to dismiss", joshu_ui_color_muted(), 1);
}
