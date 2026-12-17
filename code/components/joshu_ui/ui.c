#include "joshu_ui.h"
#include "joshu_ui_draw.h"
#include "ui_internal.h"
#include "joshu_ui_navigation.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "joshu_events.h"
#include "joshu_app.h"
#include "joshu_diagnostics.h"
#include "joshu_display.h"
#include "joshu_input.h"
#include "joshu_notifications.h"
#include "joshu_storage.h"

static const char *TAG = "joshu_ui";

#define UI_TASK_STACK 6144
#define UI_TASK_PRIORITY 3
#define UI_QUEUE_DEPTH 8
#define UI_EVENT_PAYLOAD_MAX 96

typedef enum {
    UI_CMD_HOME = 0,
    UI_CMD_OPEN_APP,
    UI_CMD_SHOW_NOTIFICATION,
    UI_CMD_DIAGNOSTICS,
    UI_CMD_ACTIVITY,
    UI_CMD_REDRAW,
    UI_CMD_STATUS,
    UI_CMD_SETTINGS_CHANGED,
    UI_CMD_EVENT,
} ui_cmd_type_t;

typedef struct {
    ui_cmd_type_t type;
    char app_id[24];
    joshu_notification_t notification;
    joshu_ui_status_t status;
    int32_t event_id;
    size_t event_data_size;
    uint8_t event_data[UI_EVENT_PAYLOAD_MAX];
} ui_cmd_t;

static joshu_ui_context_t s_ui;
static SemaphoreHandle_t s_lock;
static QueueHandle_t s_queue;
static TaskHandle_t s_task;
static volatile bool s_running;
static bool s_dirty;
static bool s_started;

joshu_ui_context_t *joshu_ui_state(void)
{
    return &s_ui;
}

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

bool joshu_ui_get_time(struct tm *out)
{
    if (out == NULL) {
        return false;
    }
    time_t now = time(NULL);
    if (now < 1600000000) {
        return false;
    }
    return localtime_r(&now, out) != NULL;
}

void joshu_ui_format_clock(char *time_out, size_t time_size, char *date_out, size_t date_size)
{
    struct tm tm_now;
    if (!joshu_ui_get_time(&tm_now)) {
        snprintf(time_out, time_size, "--:--");
        snprintf(date_out, date_size, "Time not synchronised");
        return;
    }

    int hour12 = tm_now.tm_hour % 12;
    if (hour12 == 0) {
        hour12 = 12;
    }
    snprintf(time_out, time_size, "%d:%02d %s", hour12, tm_now.tm_min,
             tm_now.tm_hour < 12 ? "AM" : "PM");
    strftime(date_out, date_size, "%a, %d %b %Y", &tm_now);
}

void joshu_ui_apply_theme(void)
{
    bool light = false;
    struct tm tm_now;
    if (joshu_ui_get_time(&tm_now)) {
        light = tm_now.tm_hour >= 7 && tm_now.tm_hour < 19;
    }
    joshu_ui_draw_apply_palette(s_ui.settings.theme_mode, light);
}

void joshu_ui_apply_brightness(void)
{
    uint8_t hour = 12;
    struct tm tm_now;
    if (joshu_ui_get_time(&tm_now)) {
        hour = (uint8_t)tm_now.tm_hour;
    }
    uint8_t percent = joshu_settings_brightness_for_hour(&s_ui.settings, hour);
    esp_err_t err = joshu_display_set_backlight(percent);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Backlight update failed: %s", esp_err_to_name(err));
    }
}

static void close_current_app(void)
{
    if (s_ui.app != NULL &&
        (s_ui.view == JOSHU_VIEW_APP || s_ui.view == JOSHU_VIEW_SETTINGS)) {
        if (s_ui.app->on_close != NULL) {
            s_ui.app->on_close();
        }
    }
    s_ui.app = NULL;
}

static void open_app_internal(const char *app_id)
{
    const joshu_app_t *app = joshu_app_registry_find(app_id);
    if (app == NULL) {
        ESP_LOGW(TAG, "Unknown app '%s'", app_id != NULL ? app_id : "(null)");
        return;
    }

    close_current_app();
    s_ui.app = app;
    s_ui.view = (strcmp(app->id, "settings") == 0) ? JOSHU_VIEW_SETTINGS : JOSHU_VIEW_APP;
    if (app->on_open != NULL) {
        esp_err_t err = app->on_open();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "App %s failed to open: %s", app->id, esp_err_to_name(err));
            joshu_diagnostics_report("ui", err, JOSHU_SEV_WARNING, true,
                                     "app %s failed to open", app->id);
            s_ui.app = NULL;
            s_ui.view = JOSHU_VIEW_NAV;
        }
    }
    s_dirty = true;
}

static void open_selected_app(void)
{
    size_t count = joshu_app_registry_count();
    if (count == 0) {
        return;
    }
    const joshu_app_t *app = joshu_app_registry_at(s_ui.nav_index % count);
    if (app != NULL) {
        open_app_internal(app->id);
    }
}

static void show_home_internal(void)
{
    close_current_app();
    s_ui.view = JOSHU_VIEW_CLOCK;
    s_ui.last_activity_ms = now_ms();
    s_dirty = true;
}

static void show_next_notification(void)
{
    joshu_notification_t pending[1];
    size_t count = joshu_notifications_peek(pending, 1);
    if (count == 0) {
        show_home_internal();
        return;
    }
    s_ui.notification = pending[0];
    s_ui.view = JOSHU_VIEW_NOTIFICATION;
    s_dirty = true;
}

static void dismiss_notification(void)
{
    joshu_notifications_dismiss(s_ui.notification.id);
    show_next_notification();
}

static void handle_app_event(int32_t id, void *data)
{
    if (s_ui.app != NULL &&
        (s_ui.view == JOSHU_VIEW_APP || s_ui.view == JOSHU_VIEW_SETTINGS) &&
        s_ui.app->on_event != NULL) {
        s_ui.app->on_event(id, data);
    }
}

static void set_privacy_engaged(bool engaged)
{
    if (engaged == s_ui.privacy_engaged) {
        return;
    }
    s_ui.privacy_engaged = engaged;
    if (engaged) {
        /* Drop any foreground app and never return to it after release. */
        close_current_app();
        s_dirty = true;
    } else {
        show_home_internal();
    }
}

static void handle_event(int32_t id, const uint8_t *data, size_t size)
{
    if (id == JOSHU_EVT_MIC_PRIVACY_CHANGED) {
        bool engaged = s_ui.privacy_engaged;
        if (data != NULL && size >= sizeof(joshu_privacy_event_t)) {
            engaged = ((const joshu_privacy_event_t *)data)->muted;
        }
        set_privacy_engaged(engaged);
        return;
    }
    if (s_ui.privacy_engaged) {
        return;
    }
    (void)size;
    switch (id) {
    case JOSHU_EVT_ENCODER_ROTATED: {
        int32_t delta = 1;
        if (data != NULL && size >= sizeof(joshu_encoder_event_t)) {
            delta = ((const joshu_encoder_event_t *)data)->delta;
        }
        s_ui.last_activity_ms = now_ms();
        if (delta == 0) {
            break;
        }
        switch (s_ui.view) {
        case JOSHU_VIEW_CLOCK:
            s_ui.view = JOSHU_VIEW_NAV;
            s_dirty = true;
            break;
        case JOSHU_VIEW_NAV: {
            int count = (int)joshu_app_registry_count();
            s_ui.nav_index = (size_t)joshu_ui_nav_step((int)s_ui.nav_index, count, delta);
            s_dirty = true;
            break;
        }
        case JOSHU_VIEW_APP:
        case JOSHU_VIEW_SETTINGS:
            handle_app_event(id, (void *)data);
            s_dirty = true;
            break;
        default:
            break;
        }
        break;
    }
    case JOSHU_EVT_ENCODER_PRESSED: {
        s_ui.last_activity_ms = now_ms();
        switch (s_ui.view) {
        case JOSHU_VIEW_CLOCK:
            s_ui.view = JOSHU_VIEW_NAV;
            s_dirty = true;
            break;
        case JOSHU_VIEW_NAV:
            open_selected_app();
            break;
        case JOSHU_VIEW_APP:
        case JOSHU_VIEW_SETTINGS:
            handle_app_event(id, NULL);
            s_dirty = true;
            break;
        case JOSHU_VIEW_NOTIFICATION:
            dismiss_notification();
            break;
        case JOSHU_VIEW_DIAGNOSTICS:
            show_home_internal();
            break;
        default:
            break;
        }
        break;
    }
    case JOSHU_EVT_ENCODER_LONG_PRESSED:
        s_ui.last_activity_ms = now_ms();
        if (s_ui.view != JOSHU_VIEW_CLOCK) {
            show_home_internal();
        }
        break;
    case JOSHU_EVT_USER_ACTIVITY:
        s_ui.last_activity_ms = now_ms();
        break;
    default:
        handle_app_event(id, (void *)data);
        s_dirty = true;
        break;
    }
}

static void process_command(const ui_cmd_t *cmd)
{
    if (s_ui.privacy_engaged && cmd->type != UI_CMD_EVENT &&
        cmd->type != UI_CMD_STATUS && cmd->type != UI_CMD_REDRAW) {
        return;
    }
    switch (cmd->type) {
    case UI_CMD_HOME:
        show_home_internal();
        break;
    case UI_CMD_OPEN_APP:
        open_app_internal(cmd->app_id);
        break;
    case UI_CMD_SHOW_NOTIFICATION:
        if (!s_ui.privacy_engaged && !joshu_ui_app_active()) {
            s_ui.notification = cmd->notification;
            s_ui.view = JOSHU_VIEW_NOTIFICATION;
            s_dirty = true;
        }
        break;
    case UI_CMD_DIAGNOSTICS:
        close_current_app();
        s_ui.view = JOSHU_VIEW_DIAGNOSTICS;
        s_dirty = true;
        break;
    case UI_CMD_ACTIVITY:
        s_ui.last_activity_ms = now_ms();
        break;
    case UI_CMD_REDRAW:
        s_dirty = true;
        break;
    case UI_CMD_STATUS:
        s_ui.status = cmd->status;
        s_dirty = true;
        break;
    case UI_CMD_SETTINGS_CHANGED: {
        joshu_settings_t updated;
        if (joshu_storage_load_settings(&updated) == ESP_OK) {
            s_ui.settings = updated;
            s_ui.settings_valid = true;
            joshu_ui_apply_theme();
            joshu_ui_apply_brightness();
        }
        s_dirty = true;
        break;
    }
    case UI_CMD_EVENT:
        handle_event(cmd->event_id, cmd->event_data, cmd->event_data_size);
        break;
    default:
        break;
    }
}

static void render(void)
{
    if (s_ui.privacy_engaged) {
        joshu_ui_screen_privacy();
    } else {
        joshu_ui_apply_theme();
        switch (s_ui.view) {
        case JOSHU_VIEW_CLOCK:
            joshu_ui_screen_clock();
            break;
        case JOSHU_VIEW_NAV:
            joshu_ui_screen_nav();
            break;
        case JOSHU_VIEW_APP:
        case JOSHU_VIEW_SETTINGS:
            joshu_ui_screen_app();
            break;
        case JOSHU_VIEW_NOTIFICATION:
            joshu_ui_screen_notification();
            break;
        case JOSHU_VIEW_DIAGNOSTICS:
            joshu_ui_screen_diagnostics();
            break;
        default:
            joshu_ui_screen_clock();
            break;
        }
    }

    esp_err_t err = joshu_ui_draw_flush();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Display flush failed: %s", esp_err_to_name(err));
    }
    s_dirty = false;
}

static void maybe_auto_home(uint32_t now)
{
    if (!s_ui.settings_valid || s_ui.privacy_engaged) {
        return;
    }
    if (s_ui.view == JOSHU_VIEW_CLOCK) {
        return;
    }
    uint32_t timeout = s_ui.settings.return_home_timeout_ms;
    if (timeout == 0) {
        return;
    }
    if ((uint32_t)(now - s_ui.last_activity_ms) >= timeout) {
        if (s_ui.view == JOSHU_VIEW_APP || s_ui.view == JOSHU_VIEW_SETTINGS) {
            close_current_app();
        }
        s_ui.view = JOSHU_VIEW_CLOCK;
        s_ui.last_activity_ms = now;
        s_dirty = true;
    }
}

static void ui_task(void *arg)
{
    (void)arg;
    uint32_t last_clock_key = 0;
    uint32_t last_brightness_ms = 0;

    while (s_running) {
        ui_cmd_t cmd;
        if (xQueueReceive(s_queue, &cmd, pdMS_TO_TICKS(50)) == pdTRUE) {
            process_command(&cmd);
        }

        uint32_t now = now_ms();
        /* The physical switch is authoritative even if an event is lost. */
        set_privacy_engaged(joshu_input_mic_privacy_engaged());
        maybe_auto_home(now);

        struct tm tm_now;
        bool time_valid = joshu_ui_get_time(&tm_now);
        uint32_t clock_key = 0;
        if (time_valid) {
            clock_key = (uint32_t)(tm_now.tm_year * 1000000 + tm_now.tm_yday * 1000 +
                                   tm_now.tm_hour * 60 + tm_now.tm_min);
        }
        if (clock_key != last_clock_key) {
            last_clock_key = clock_key;
            if (!s_ui.privacy_engaged && s_ui.view == JOSHU_VIEW_CLOCK) {
                s_dirty = true;
            }
        }

        if ((uint32_t)(now - last_brightness_ms) >= 60000U) {
            last_brightness_ms = now;
            if (!s_ui.privacy_engaged) {
                joshu_ui_apply_theme();
            }
            joshu_ui_apply_brightness();
            if (!s_ui.privacy_engaged && s_ui.view == JOSHU_VIEW_CLOCK) {
                s_dirty = true;
            }
        }

        if (s_dirty) {
            render();
        }
    }

    s_task = NULL;
    vTaskDelete(NULL);
}

static esp_err_t post_command(const ui_cmd_t *cmd)
{
    if (s_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xQueueSend(s_queue, cmd, pdMS_TO_TICKS(10)) != pdTRUE) {
        joshu_diagnostics_note_queue_overflow("ui_cmd");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static size_t event_payload_size(int32_t id)
{
    switch (id) {
    case JOSHU_EVT_ENCODER_ROTATED:
        return sizeof(joshu_encoder_event_t);
    case JOSHU_EVT_MIC_PRIVACY_CHANGED:
        return sizeof(joshu_privacy_event_t);
    case JOSHU_EVT_NOTIFICATION_READY:
        return sizeof(joshu_notification_event_t);
    case JOSHU_EVT_AI_TEXT_CHUNK:
        return sizeof(joshu_ai_text_event_t);
    case JOSHU_EVT_CLOUD_ERROR:
        return sizeof(joshu_error_event_t);
    default:
        return 0;
    }
}

static void ui_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base != JOSHU_EVENT) {
        return;
    }
    ui_cmd_t cmd = {0};
    cmd.type = UI_CMD_EVENT;
    cmd.event_id = id;
    size_t size = event_payload_size(id);
    if (data != NULL && size > 0) {
        if (size > UI_EVENT_PAYLOAD_MAX) {
            size = UI_EVENT_PAYLOAD_MAX;
        }
        memcpy(cmd.event_data, data, size);
        cmd.event_data_size = size;
    }
    (void)post_command(&cmd);
}

esp_err_t joshu_ui_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    if (s_queue == NULL) {
        s_queue = xQueueCreate(UI_QUEUE_DEPTH, sizeof(ui_cmd_t));
        if (s_queue == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    memset(&s_ui, 0, sizeof(s_ui));
    s_ui.view = JOSHU_VIEW_CLOCK;
    s_ui.privacy_engaged = joshu_input_mic_privacy_engaged();
    s_ui.last_activity_ms = now_ms();

    esp_err_t err = joshu_storage_load_settings(&s_ui.settings);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Using default UI settings: %s", esp_err_to_name(err));
        joshu_settings_defaults(&s_ui.settings);
        joshu_settings_validate(&s_ui.settings);
    }
    s_ui.settings_valid = true;

    err = joshu_ui_draw_init();
    if (err != ESP_OK) {
        return err;
    }

    joshu_ui_apply_theme();
    joshu_ui_apply_brightness();
    return ESP_OK;
}

esp_err_t joshu_ui_start(void)
{
    if (s_started) {
        return ESP_OK;
    }
    if (s_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = esp_event_handler_register(JOSHU_EVENT, ESP_EVENT_ANY_ID,
                                               ui_event_handler, NULL);
    if (err != ESP_OK) {
        return err;
    }

    s_running = true;
    BaseType_t ok = xTaskCreate(ui_task, "joshu_ui", UI_TASK_STACK, NULL, UI_TASK_PRIORITY,
                                &s_task);
    if (ok != pdPASS) {
        s_running = false;
        esp_event_handler_unregister(JOSHU_EVENT, ESP_EVENT_ANY_ID, ui_event_handler);
        return ESP_ERR_NO_MEM;
    }
    s_started = true;
    joshu_ui_request_redraw();
    return ESP_OK;
}

esp_err_t joshu_ui_stop(void)
{
    if (!s_started) {
        return ESP_OK;
    }
    s_running = false;
    while (s_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    esp_event_handler_unregister(JOSHU_EVENT, ESP_EVENT_ANY_ID, ui_event_handler);
    s_started = false;
    return ESP_OK;
}

esp_err_t joshu_ui_show_home(void)
{
    ui_cmd_t cmd = {.type = UI_CMD_HOME};
    return post_command(&cmd);
}

esp_err_t joshu_ui_open_app(const char *app_id)
{
    if (app_id == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ui_cmd_t cmd = {.type = UI_CMD_OPEN_APP};
    snprintf(cmd.app_id, sizeof(cmd.app_id), "%s", app_id);
    return post_command(&cmd);
}

esp_err_t joshu_ui_open_settings(void)
{
    return joshu_ui_open_app("settings");
}

esp_err_t joshu_ui_show_notification(const joshu_notification_t *notification)
{
    if (notification == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ui_cmd_t cmd = {.type = UI_CMD_SHOW_NOTIFICATION, .notification = *notification};
    return post_command(&cmd);
}

esp_err_t joshu_ui_show_diagnostics(void)
{
    ui_cmd_t cmd = {.type = UI_CMD_DIAGNOSTICS};
    return post_command(&cmd);
}

void joshu_ui_note_activity(void)
{
    ui_cmd_t cmd = {.type = UI_CMD_ACTIVITY};
    (void)post_command(&cmd);
}

void joshu_ui_request_redraw(void)
{
    ui_cmd_t cmd = {.type = UI_CMD_REDRAW};
    (void)post_command(&cmd);
}

void joshu_ui_set_status(const joshu_ui_status_t *status)
{
    if (status == NULL) {
        return;
    }
    ui_cmd_t cmd = {.type = UI_CMD_STATUS, .status = *status};
    if (post_command(&cmd) != ESP_OK) {
        /* Status is cosmetic; a dropped update is acceptable. */
    }
}

bool joshu_ui_privacy_active(void)
{
    if (s_lock == NULL) {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool active = s_ui.privacy_engaged;
    xSemaphoreGive(s_lock);
    return active;
}

bool joshu_ui_app_active(void)
{
    if (s_lock == NULL) {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool active = s_ui.view == JOSHU_VIEW_APP || s_ui.view == JOSHU_VIEW_SETTINGS;
    xSemaphoreGive(s_lock);
    return active;
}

bool joshu_ui_at_home_idle(void)
{
    if (s_lock == NULL) {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool idle = !s_ui.privacy_engaged && s_ui.view == JOSHU_VIEW_CLOCK;
    xSemaphoreGive(s_lock);
    return idle;
}

esp_err_t joshu_ui_get_settings_copy(joshu_settings_t *out)
{
    if (out == NULL || s_lock == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_ui.settings;
    bool valid = s_ui.settings_valid;
    xSemaphoreGive(s_lock);
    return valid ? ESP_OK : ESP_ERR_INVALID_STATE;
}

const joshu_settings_t *joshu_ui_get_settings(void)
{
    return &s_ui.settings;
}

esp_err_t joshu_ui_update_settings(const joshu_settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    joshu_settings_t validated = *settings;
    joshu_settings_validate(&validated);

    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    s_ui.settings = validated;
    s_ui.settings_valid = true;
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }

    esp_err_t err = joshu_storage_save_settings(&validated);
    if (err != ESP_OK) {
        joshu_diagnostics_report("settings", err, JOSHU_SEV_ERROR, true,
                                 "settings save failed");
    }

    joshu_ui_apply_theme();
    joshu_ui_apply_brightness();
    s_dirty = true;
    return err;
}
