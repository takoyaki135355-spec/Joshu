#include "apps_internal.h"

#include <stdio.h>
#include <string.h>

#include "joshu_events.h"
#include "joshu_storage.h"
#include "joshu_ui.h"
#include "joshu_ui_draw.h"
#include "joshu_ui_navigation.h"

#define SETTINGS_VISIBLE_ROWS 7

typedef enum {
    ITEM_THEME = 0,
    ITEM_BRIGHTNESS_DAY,
    ITEM_BRIGHTNESS_NIGHT,
    ITEM_BRIGHTNESS_OVERRIDE,
    ITEM_OVERRIDE_LEVEL,
    ITEM_VOLUME,
    ITEM_RETURN_HOME,
    ITEM_CHARACTER_SLEEP,
    ITEM_QUIET_ENABLED,
    ITEM_QUIET_START,
    ITEM_QUIET_END,
    ITEM_UNITS,
    ITEM_RESET_OVERRIDE,
    ITEM_BACKUP,
    ITEM_RESTORE,
    ITEM_RESET_ALL,
    ITEM_BACK,
    ITEM_COUNT,
} settings_item_t;

static joshu_settings_t s_settings;
static int s_selected;
static bool s_editing;
static bool s_reset_confirm;
static bool s_opened;
static char s_message[40];

static const char *theme_label(joshu_theme_mode_t mode)
{
    switch (mode) {
    case JOSHU_THEME_DARK: return "Dark";
    case JOSHU_THEME_LIGHT: return "Light";
    case JOSHU_THEME_AUTO: return "Automatic";
    default: return "Dark";
    }
}

static const char *units_label(joshu_units_t units)
{
    return units == JOSHU_UNITS_IMPERIAL ? "Imperial" : "Metric";
}

static const char *item_name(settings_item_t item)
{
    switch (item) {
    case ITEM_THEME: return "Theme";
    case ITEM_BRIGHTNESS_DAY: return "Day brightness";
    case ITEM_BRIGHTNESS_NIGHT: return "Night brightness";
    case ITEM_BRIGHTNESS_OVERRIDE: return "Brightness override";
    case ITEM_OVERRIDE_LEVEL: return "Override level";
    case ITEM_VOLUME: return "Volume";
    case ITEM_RETURN_HOME: return "Return home";
    case ITEM_CHARACTER_SLEEP: return "Character sleep";
    case ITEM_QUIET_ENABLED: return "Quiet hours";
    case ITEM_QUIET_START: return "Quiet start";
    case ITEM_QUIET_END: return "Quiet end";
    case ITEM_UNITS: return "Units";
    case ITEM_RESET_OVERRIDE: return "Reset brightness override";
    case ITEM_BACKUP: return "Back up settings to SD";
    case ITEM_RESTORE: return "Restore settings from SD";
    case ITEM_RESET_ALL: return "Reset all settings";
    case ITEM_BACK: return "Back";
    default: return "";
    }
}

static void item_value(settings_item_t item, char *out, size_t size)
{
    switch (item) {
    case ITEM_THEME:
        snprintf(out, size, "%s", theme_label(s_settings.theme_mode));
        break;
    case ITEM_BRIGHTNESS_DAY:
        snprintf(out, size, "%u%%", s_settings.brightness_day_percent);
        break;
    case ITEM_BRIGHTNESS_NIGHT:
        snprintf(out, size, "%u%%", s_settings.brightness_night_percent);
        break;
    case ITEM_BRIGHTNESS_OVERRIDE:
        snprintf(out, size, "%s", s_settings.brightness_override_enabled ? "On" : "Off");
        break;
    case ITEM_OVERRIDE_LEVEL:
        snprintf(out, size, "%u%%", s_settings.brightness_override_percent);
        break;
    case ITEM_VOLUME:
        snprintf(out, size, "%u%%", s_settings.volume_percent);
        break;
    case ITEM_RETURN_HOME:
        snprintf(out, size, "%u s", (unsigned)(s_settings.return_home_timeout_ms / 1000));
        break;
    case ITEM_CHARACTER_SLEEP:
        snprintf(out, size, "%u s", (unsigned)(s_settings.character_sleep_ms / 1000));
        break;
    case ITEM_QUIET_ENABLED:
        snprintf(out, size, "%s", s_settings.quiet_hours_enabled ? "On" : "Off");
        break;
    case ITEM_QUIET_START:
        snprintf(out, size, "%02u:00", s_settings.quiet_start_hour);
        break;
    case ITEM_QUIET_END:
        snprintf(out, size, "%02u:00", s_settings.quiet_end_hour);
        break;
    case ITEM_UNITS:
        snprintf(out, size, "%s", units_label(s_settings.units));
        break;
    case ITEM_RESET_OVERRIDE:
        snprintf(out, size, "%s", s_settings.brightness_override_enabled ? "Active" : "None");
        break;
    case ITEM_BACKUP:
        snprintf(out, size, "%s", "Press to save");
        break;
    case ITEM_RESTORE:
        snprintf(out, size, "%s", "Press to restore");
        break;
    case ITEM_RESET_ALL:
        snprintf(out, size, "%s", s_reset_confirm ? "Press again" : "Press twice");
        break;
    case ITEM_BACK:
        out[0] = '\0';
        break;
    default:
        out[0] = '\0';
        break;
    }
}

static bool item_is_enum(settings_item_t item)
{
    return item == ITEM_THEME || item == ITEM_BRIGHTNESS_OVERRIDE ||
           item == ITEM_QUIET_ENABLED || item == ITEM_UNITS || item == ITEM_RESET_OVERRIDE ||
           item == ITEM_RESET_ALL;
}

static void cycle_item(settings_item_t item, int direction)
{
    switch (item) {
    case ITEM_THEME:
        s_settings.theme_mode = (joshu_theme_mode_t)joshu_ui_nav_step(
            (int)s_settings.theme_mode, 3, direction);
        break;
    case ITEM_BRIGHTNESS_OVERRIDE:
        s_settings.brightness_override_enabled = !s_settings.brightness_override_enabled;
        break;
    case ITEM_QUIET_ENABLED:
        s_settings.quiet_hours_enabled = !s_settings.quiet_hours_enabled;
        break;
    case ITEM_UNITS:
        s_settings.units = (joshu_units_t)joshu_ui_nav_step((int)s_settings.units, 2, direction);
        break;
    case ITEM_RESET_OVERRIDE:
        s_settings.brightness_override_enabled = false;
        break;
    default:
        break;
    }
}

static void adjust_value(settings_item_t item, int direction)
{
    int step = direction > 0 ? 1 : -1;
    switch (item) {
    case ITEM_BRIGHTNESS_DAY: {
        int value = (int)s_settings.brightness_day_percent + step * 5;
        if (value < 5) value = 5;
        if (value > 100) value = 100;
        s_settings.brightness_day_percent = (uint8_t)value;
        break;
    }
    case ITEM_BRIGHTNESS_NIGHT: {
        int value = (int)s_settings.brightness_night_percent + step * 5;
        if (value < 1) value = 1;
        if (value > 100) value = 100;
        s_settings.brightness_night_percent = (uint8_t)value;
        break;
    }
    case ITEM_OVERRIDE_LEVEL: {
        int value = (int)s_settings.brightness_override_percent + step * 5;
        if (value < 5) value = 5;
        if (value > 100) value = 100;
        s_settings.brightness_override_percent = (uint8_t)value;
        s_settings.brightness_override_enabled = true;
        break;
    }
    case ITEM_VOLUME: {
        int value = (int)s_settings.volume_percent + step * 10;
        if (value < 0) value = 0;
        if (value > 100) value = 100;
        s_settings.volume_percent = (uint8_t)value;
        break;
    }
    case ITEM_RETURN_HOME: {
        int value = (int)(s_settings.return_home_timeout_ms / 1000) + step * 5;
        if (value < 5) value = 5;
        if (value > 300) value = 300;
        s_settings.return_home_timeout_ms = (uint32_t)value * 1000U;
        break;
    }
    case ITEM_CHARACTER_SLEEP: {
        int value = (int)(s_settings.character_sleep_ms / 1000) + step * 30;
        if (value < 30) value = 30;
        if (value > 3600) value = 3600;
        s_settings.character_sleep_ms = (uint32_t)value * 1000U;
        break;
    }
    case ITEM_QUIET_START:
        s_settings.quiet_start_hour = (uint8_t)joshu_ui_nav_step(
            s_settings.quiet_start_hour, 24, step);
        break;
    case ITEM_QUIET_END:
        s_settings.quiet_end_hour = (uint8_t)joshu_ui_nav_step(
            s_settings.quiet_end_hour, 24, step);
        break;
    default:
        break;
    }
}

static void commit_settings(void)
{
    joshu_ui_update_settings(&s_settings);
}

static void settings_build_view(void *parent)
{
    (void)parent;

    const char *hint = s_message[0] != '\0'
                           ? s_message
                           : (s_editing ? "Rotate to adjust, press to save"
                                        : "Rotate to move, press to edit");
    joshu_ui_draw_text(20, 52, hint, joshu_ui_color_muted(), 1);

    int first = s_selected - SETTINGS_VISIBLE_ROWS / 2;
    if (first < 0) {
        first = 0;
    }
    if (first > ITEM_COUNT - SETTINGS_VISIBLE_ROWS) {
        first = ITEM_COUNT - SETTINGS_VISIBLE_ROWS;
    }

    for (int row = 0; row < SETTINGS_VISIBLE_ROWS; ++row) {
        int index = first + row;
        if (index >= ITEM_COUNT) {
            break;
        }
        settings_item_t item = (settings_item_t)index;
        bool selected = index == s_selected;
        int y = 70 + row * 30;

        uint16_t bg = selected ? joshu_ui_color_panel() : joshu_ui_color_bg();
        uint16_t fg = selected ? joshu_ui_color_accent() : joshu_ui_color_fg();
        joshu_ui_draw_fill_rect(16, y, (int)joshu_ui_width() - 32, 26, bg);
        if (selected) {
            joshu_ui_draw_rect(16, y, (int)joshu_ui_width() - 32, 26,
                               s_editing ? joshu_ui_color_fg() : joshu_ui_color_accent());
        }

        joshu_ui_draw_text(26, y + 7, item_name(item), fg, 1);

        char value[24];
        item_value(item, value, sizeof(value));
        int width = joshu_ui_draw_text_width(value, 1);
        joshu_ui_draw_text((int)joshu_ui_width() - 26 - width, y + 7, value,
                           selected ? joshu_ui_color_accent() : joshu_ui_color_muted(), 1);
    }
}

static void settings_open(void)
{
    joshu_settings_t copy;
    if (joshu_ui_get_settings_copy(&copy) == ESP_OK) {
        s_settings = copy;
    } else {
        joshu_settings_defaults(&s_settings);
    }
    s_selected = 0;
    s_editing = false;
    s_reset_confirm = false;
    s_message[0] = '\0';
    s_opened = true;
}

static void settings_close(void)
{
    s_opened = false;
    s_editing = false;
}

static void settings_event(int32_t event_id, void *event_data)
{
    if (!s_opened) {
        return;
    }

    if (event_id == JOSHU_EVT_ENCODER_ROTATED) {
        s_message[0] = '\0';
        int delta = 1;
        if (event_data != NULL) {
            delta = ((const joshu_encoder_event_t *)event_data)->delta;
        }
        if (delta == 0) {
            return;
        }
        if (s_editing) {
            adjust_value((settings_item_t)s_selected, delta);
            commit_settings();
        } else {
            s_selected = joshu_ui_nav_step(s_selected, ITEM_COUNT, delta);
            s_reset_confirm = false;
        }
        return;
    }

    if (event_id != JOSHU_EVT_ENCODER_PRESSED) {
        return;
    }

    settings_item_t item = (settings_item_t)s_selected;
    if (s_editing) {
        s_editing = false;
        commit_settings();
        return;
    }

    switch (item) {
    case ITEM_BACK:
        joshu_ui_show_home();
        break;
    case ITEM_BACKUP:
        if (joshu_storage_backup_settings(&s_settings) == ESP_OK) {
            snprintf(s_message, sizeof(s_message), "Backed up to microSD");
        } else {
            snprintf(s_message, sizeof(s_message), "Backup failed: SD unavailable");
        }
        break;
    case ITEM_RESTORE: {
        joshu_settings_t restored;
        if (joshu_storage_restore_settings(&restored) == ESP_OK) {
            s_settings = restored;
            commit_settings();
            snprintf(s_message, sizeof(s_message), "Restored from microSD");
        } else {
            snprintf(s_message, sizeof(s_message), "Restore failed: no valid backup");
        }
        break;
    }
    case ITEM_RESET_ALL:
        if (!s_reset_confirm) {
            s_reset_confirm = true;
        } else {
            joshu_settings_defaults(&s_settings);
            commit_settings();
            s_reset_confirm = false;
        }
        break;
    case ITEM_BRIGHTNESS_DAY:
    case ITEM_BRIGHTNESS_NIGHT:
    case ITEM_OVERRIDE_LEVEL:
    case ITEM_VOLUME:
    case ITEM_RETURN_HOME:
    case ITEM_CHARACTER_SLEEP:
    case ITEM_QUIET_START:
    case ITEM_QUIET_END:
        s_editing = true;
        break;
    default:
        cycle_item(item, 1);
        commit_settings();
        break;
    }
}

const joshu_app_t joshu_app_settings = {
    .id = "settings",
    .display_name = "Settings",
    .on_open = settings_open,
    .on_close = settings_close,
    .on_event = settings_event,
    .build_view = settings_build_view,
};
