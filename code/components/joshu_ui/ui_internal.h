#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "joshu_app.h"
#include "joshu_notifications.h"
#include "joshu_settings.h"
#include "joshu_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_VIEW_CLOCK = 0,
    JOSHU_VIEW_NAV,
    JOSHU_VIEW_APP,
    JOSHU_VIEW_SETTINGS,
    JOSHU_VIEW_NOTIFICATION,
    JOSHU_VIEW_DIAGNOSTICS,
} joshu_ui_view_t;

typedef struct {
    joshu_ui_view_t view;
    size_t nav_index;
    const joshu_app_t *app;
    joshu_notification_t notification;
    joshu_settings_t settings;
    joshu_ui_status_t status;
    uint32_t last_activity_ms;
    uint32_t last_brightness_apply_ms;
    int last_minute_key;
    bool settings_valid;
    bool privacy_engaged;
} joshu_ui_context_t;

joshu_ui_context_t *joshu_ui_state(void);

/* Internal framebuffer lifecycle (ui_draw.c). */
esp_err_t joshu_ui_draw_init(void);
void joshu_ui_draw_apply_palette(joshu_theme_mode_t theme, bool light);

/* Formats the current wall-clock time/date for the clock screen. Callers check
 * joshu_ui_get_time() first; screens show a placeholder before SNTP sync. */
void joshu_ui_format_clock(char *time_out, size_t time_size, char *date_out, size_t date_size);

void joshu_ui_screen_privacy(void);
void joshu_ui_screen_clock(void);
void joshu_ui_screen_nav(void);
void joshu_ui_screen_app(void);
void joshu_ui_screen_notification(void);
void joshu_ui_screen_diagnostics(void);

void joshu_ui_apply_theme(void);
void joshu_ui_apply_brightness(void);

#ifdef __cplusplus
}
#endif
