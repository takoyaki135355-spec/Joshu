#pragma once

#include <stdbool.h>
#include <time.h>

#include "esp_err.h"

#include "joshu_notifications.h"
#include "joshu_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool wifi_connected;
    bool cloud_connected;
    bool storage_ready;
    bool degraded;
    char status_text[64];
} joshu_ui_status_t;

esp_err_t joshu_ui_init(void);
esp_err_t joshu_ui_start(void);
esp_err_t joshu_ui_stop(void);

/* All of these are thread-safe: they enqueue a command for the UI task. */
esp_err_t joshu_ui_show_home(void);
esp_err_t joshu_ui_open_app(const char *app_id);
esp_err_t joshu_ui_open_settings(void);
esp_err_t joshu_ui_show_notification(const joshu_notification_t *notification);
esp_err_t joshu_ui_show_diagnostics(void);
void joshu_ui_note_activity(void);
void joshu_ui_request_redraw(void);
void joshu_ui_set_status(const joshu_ui_status_t *status);

/* Safe snapshots for other components. */
bool joshu_ui_privacy_active(void);
bool joshu_ui_app_active(void);
bool joshu_ui_at_home_idle(void);
esp_err_t joshu_ui_get_settings_copy(joshu_settings_t *out);

/* Wall-clock time shared with apps. Returns false until SNTP has set it. */
bool joshu_ui_get_time(struct tm *out);

/* UI-task-only helpers used by the Settings app. */
const joshu_settings_t *joshu_ui_get_settings(void);
esp_err_t joshu_ui_update_settings(const joshu_settings_t *settings);

#ifdef __cplusplus
}
#endif
