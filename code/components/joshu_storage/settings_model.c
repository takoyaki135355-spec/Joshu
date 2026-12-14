#include "joshu_settings.h"

#include <stdio.h>
#include <string.h>

#include "joshu/app_config.h"
#include "joshu/version.h"

static uint8_t clamp_u8(uint8_t value, uint8_t min, uint8_t max)
{
    if (value < min) {
        return min;
    }
    if (value > max) {
        return max;
    }
    return value;
}

void joshu_settings_defaults(joshu_settings_t *settings)
{
    if (settings == NULL) {
        return;
    }
    memset(settings, 0, sizeof(*settings));
    settings->config_version = JOSHU_CONFIG_VERSION;

    snprintf(settings->timezone, sizeof(settings->timezone), "%s", JOSHU_DEFAULT_TIMEZONE);
    settings->units = JOSHU_UNITS_METRIC;

    settings->theme_mode = JOSHU_THEME_DARK;
    snprintf(settings->active_layout_id, sizeof(settings->active_layout_id), "%s", "clock-minimal");
    settings->return_home_timeout_ms = JOSHU_DEFAULT_RETURN_HOME_TIMEOUT_MS;
    settings->character_sleep_ms = JOSHU_DEFAULT_CHARACTER_SLEEP_MS;
    settings->brightness_day_percent = JOSHU_DEFAULT_BRIGHTNESS_DAY;
    settings->brightness_night_percent = JOSHU_DEFAULT_BRIGHTNESS_NIGHT;
    settings->brightness_override_enabled = false;
    settings->brightness_override_percent = JOSHU_DEFAULT_BRIGHTNESS_DAY;

    settings->volume_percent = JOSHU_DEFAULT_VOLUME;
    settings->silence_timeout_ms = JOSHU_DEFAULT_SILENCE_TIMEOUT_MS;
    settings->max_utterance_ms = JOSHU_DEFAULT_MAX_UTTERANCE_MS;
    settings->quiet_hours_enabled = false;
    settings->quiet_start_hour = 22;
    settings->quiet_end_hour = 7;

    settings->enabled_app_mask = 0x1FFU; /* all nine first-release apps */
    settings->notifications_persist = true;
}

bool joshu_settings_validate(joshu_settings_t *settings)
{
    if (settings == NULL) {
        return false;
    }

    bool changed = false;
    joshu_settings_t defaults;
    joshu_settings_defaults(&defaults);

    if (settings->config_version != JOSHU_CONFIG_VERSION) {
        settings->config_version = JOSHU_CONFIG_VERSION;
        changed = true;
    }

    if (settings->timezone[0] == '\0' || settings->timezone[sizeof(settings->timezone) - 1] != '\0') {
        snprintf(settings->timezone, sizeof(settings->timezone), "%s", defaults.timezone);
        changed = true;
    }

    if (settings->units != JOSHU_UNITS_METRIC && settings->units != JOSHU_UNITS_IMPERIAL) {
        settings->units = defaults.units;
        changed = true;
    }

    if (settings->theme_mode != JOSHU_THEME_DARK &&
        settings->theme_mode != JOSHU_THEME_LIGHT &&
        settings->theme_mode != JOSHU_THEME_AUTO) {
        settings->theme_mode = defaults.theme_mode;
        changed = true;
    }

    if (settings->active_layout_id[0] == '\0' ||
        settings->active_layout_id[sizeof(settings->active_layout_id) - 1] != '\0') {
        snprintf(settings->active_layout_id, sizeof(settings->active_layout_id), "%s",
                 defaults.active_layout_id);
        changed = true;
    }

    uint8_t day = clamp_u8(settings->brightness_day_percent, 5, 100);
    uint8_t night = clamp_u8(settings->brightness_night_percent, 1, 100);
    uint8_t override = clamp_u8(settings->brightness_override_percent, 1, 100);
    uint8_t volume = clamp_u8(settings->volume_percent, 0, 100);
    uint8_t start = settings->quiet_start_hour > 23 ? 22 : settings->quiet_start_hour;
    uint8_t end = settings->quiet_end_hour > 23 ? 7 : settings->quiet_end_hour;
    if (day != settings->brightness_day_percent || night != settings->brightness_night_percent ||
        override != settings->brightness_override_percent || volume != settings->volume_percent ||
        start != settings->quiet_start_hour || end != settings->quiet_end_hour) {
        changed = true;
    }
    settings->brightness_day_percent = day;
    settings->brightness_night_percent = night;
    settings->brightness_override_percent = override;
    settings->volume_percent = volume;
    settings->quiet_start_hour = start;
    settings->quiet_end_hour = end;

    if (settings->return_home_timeout_ms < 5000U) {
        settings->return_home_timeout_ms = 5000U;
        changed = true;
    } else if (settings->return_home_timeout_ms > 10U * 60U * 1000U) {
        settings->return_home_timeout_ms = 10U * 60U * 1000U;
        changed = true;
    }

    if (settings->character_sleep_ms < 30000U) {
        settings->character_sleep_ms = 30000U;
        changed = true;
    } else if (settings->character_sleep_ms > 60U * 60U * 1000U) {
        settings->character_sleep_ms = 60U * 60U * 1000U;
        changed = true;
    }

    if (settings->silence_timeout_ms < 200U) {
        settings->silence_timeout_ms = 200U;
        changed = true;
    } else if (settings->silence_timeout_ms > 5000U) {
        settings->silence_timeout_ms = 5000U;
        changed = true;
    }

    if (settings->max_utterance_ms < 3000U) {
        settings->max_utterance_ms = 3000U;
        changed = true;
    } else if (settings->max_utterance_ms > 60000U) {
        settings->max_utterance_ms = 60000U;
        changed = true;
    }

    if (settings->enabled_app_mask == 0 || settings->enabled_app_mask > 0x1FFU) {
        settings->enabled_app_mask = defaults.enabled_app_mask;
        changed = true;
    }

    return changed;
}

esp_err_t joshu_settings_migrate(joshu_settings_t *settings, uint32_t from_version)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (from_version > JOSHU_CONFIG_VERSION) {
        return ESP_ERR_INVALID_VERSION;
    }

    uint32_t version = from_version;
    while (version < JOSHU_CONFIG_VERSION) {
        switch (version) {
        case 0:
            /* Version 0 is the implicit "no stored schema" state. Defaults
             * seeded by the read path are already valid; nothing else to do. */
            version = 1;
            break;
        default:
            /* A migration step is missing. Do not silently reinterpret old
             * keys: fail so the caller can replace values with defaults and
             * record a diagnostic error. */
            return ESP_ERR_INVALID_VERSION;
        }
    }
    settings->config_version = JOSHU_CONFIG_VERSION;
    return ESP_OK;
}

bool joshu_settings_quiet_hours_active(const joshu_settings_t *settings, uint8_t hour)
{
    if (settings == NULL || !settings->quiet_hours_enabled || hour > 23) {
        return false;
    }
    uint8_t start = settings->quiet_start_hour;
    uint8_t end = settings->quiet_end_hour;
    if (start == end) {
        return false;
    }
    if (start < end) {
        return hour >= start && hour < end;
    }
    return hour >= start || hour < end;
}

uint8_t joshu_settings_brightness_for_hour(const joshu_settings_t *settings, uint8_t hour)
{
    if (settings == NULL) {
        return JOSHU_DEFAULT_BRIGHTNESS_DAY;
    }
    if (settings->brightness_override_enabled) {
        return settings->brightness_override_percent;
    }
    /* Daytime window is a simple placeholder until the owner selects the
     * exact brightness schedule transition times. */
    bool daytime = hour >= 7 && hour < 21;
    return daytime ? settings->brightness_day_percent : settings->brightness_night_percent;
}
