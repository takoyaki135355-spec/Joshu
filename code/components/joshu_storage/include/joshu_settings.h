#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_THEME_DARK = 0,
    JOSHU_THEME_LIGHT,
    JOSHU_THEME_AUTO,
} joshu_theme_mode_t;

typedef enum {
    JOSHU_UNITS_METRIC = 0,
    JOSHU_UNITS_IMPERIAL,
} joshu_units_t;

typedef struct {
    uint32_t config_version;

    /* device */
    char timezone[48];
    joshu_units_t units;

    /* ui */
    joshu_theme_mode_t theme_mode;
    char active_layout_id[24];
    uint32_t return_home_timeout_ms;
    uint32_t character_sleep_ms;
    uint8_t brightness_day_percent;
    uint8_t brightness_night_percent;
    bool brightness_override_enabled;
    uint8_t brightness_override_percent;

    /* audio */
    uint8_t volume_percent;
    uint16_t silence_timeout_ms;
    uint16_t max_utterance_ms;
    bool quiet_hours_enabled;
    uint8_t quiet_start_hour;
    uint8_t quiet_end_hour;

    /* apps */
    uint32_t enabled_app_mask;
    bool notifications_persist;
} joshu_settings_t;

/* Populate every field with safe defaults and JOSHU_CONFIG_VERSION. */
void joshu_settings_defaults(joshu_settings_t *settings);

/* Clamp/replace invalid values. Returns true when anything changed. */
bool joshu_settings_validate(joshu_settings_t *settings);

/* Migrate a settings structure forward. Returns ESP_ERR_INVALID_VERSION when
 * the stored version is newer than this firmware understands. */
esp_err_t joshu_settings_migrate(joshu_settings_t *settings, uint32_t from_version);

/* Quiet-hours check for a 24-hour wall clock. Handles ranges that cross
 * midnight. */
bool joshu_settings_quiet_hours_active(const joshu_settings_t *settings, uint8_t hour);

/* Effective backlight percentage for the current hour, honouring a manual
 * override (Q005). A manual change stays in force until reset. */
uint8_t joshu_settings_brightness_for_hour(const joshu_settings_t *settings, uint8_t hour);

#ifdef __cplusplus
}
#endif
