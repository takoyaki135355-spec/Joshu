#include "joshu_storage.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "cJSON.h"
#include "esp_log.h"

#include "joshu/app_config.h"
#include "joshu/version.h"

static const char *TAG = "joshu_backup";

#define BACKUP_DIR "/sdcard/joshu"
#define BACKUP_TMP BACKUP_DIR "/config_backup.json.tmp"
#define BACKUP_FILE BACKUP_DIR "/config_backup.json"
#define BACKUP_MAX_BYTES 4096

static bool json_string_into(cJSON *root, const char *key, char *out, size_t out_size)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }
    snprintf(out, out_size, "%s", item->valuestring);
    return true;
}

static void json_add_string(cJSON *root, const char *key, const char *value)
{
    cJSON_AddStringToObject(root, key, value != NULL ? value : "");
}

esp_err_t joshu_storage_backup_settings(const joshu_settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_storage_sdcard_ready()) {
        return ESP_ERR_INVALID_STATE;
    }

    mkdir(BACKUP_DIR, 0775);

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }

    cJSON_AddNumberToObject(root, "schema_version", JOSHU_CONFIG_VERSION);
    json_add_string(root, "timezone", settings->timezone);
    cJSON_AddNumberToObject(root, "units", settings->units);
    cJSON_AddNumberToObject(root, "theme_mode", settings->theme_mode);
    json_add_string(root, "active_layout_id", settings->active_layout_id);
    cJSON_AddNumberToObject(root, "return_home_timeout_ms", settings->return_home_timeout_ms);
    cJSON_AddNumberToObject(root, "character_sleep_ms", settings->character_sleep_ms);
    cJSON_AddNumberToObject(root, "brightness_day_percent", settings->brightness_day_percent);
    cJSON_AddNumberToObject(root, "brightness_night_percent", settings->brightness_night_percent);
    cJSON_AddBoolToObject(root, "brightness_override_enabled", settings->brightness_override_enabled);
    cJSON_AddNumberToObject(root, "brightness_override_percent", settings->brightness_override_percent);
    cJSON_AddNumberToObject(root, "volume_percent", settings->volume_percent);
    cJSON_AddNumberToObject(root, "silence_timeout_ms", settings->silence_timeout_ms);
    cJSON_AddNumberToObject(root, "max_utterance_ms", settings->max_utterance_ms);
    cJSON_AddBoolToObject(root, "quiet_hours_enabled", settings->quiet_hours_enabled);
    cJSON_AddNumberToObject(root, "quiet_start_hour", settings->quiet_start_hour);
    cJSON_AddNumberToObject(root, "quiet_end_hour", settings->quiet_end_hour);
    cJSON_AddNumberToObject(root, "enabled_app_mask", settings->enabled_app_mask);
    cJSON_AddBoolToObject(root, "notifications_persist", settings->notifications_persist);

    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (text == NULL) {
        return ESP_ERR_NO_MEM;
    }

    FILE *file = fopen(BACKUP_TMP, "wb");
    if (file == NULL) {
        ESP_LOGW(TAG, "Cannot open backup temp file: errno %d", errno);
        cJSON_free(text);
        return ESP_FAIL;
    }
    size_t len = strlen(text);
    bool ok = fwrite(text, 1, len, file) == len;
    ok = fflush(file) == 0 && ok;
    ok = fclose(file) == 0 && ok;
    cJSON_free(text);

    if (!ok) {
        remove(BACKUP_TMP);
        return ESP_FAIL;
    }
    remove(BACKUP_FILE);
    if (rename(BACKUP_TMP, BACKUP_FILE) != 0) {
        ESP_LOGW(TAG, "Backup rename failed: errno %d", errno);
        remove(BACKUP_TMP);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Settings backup written (%u bytes)", (unsigned)len);
    return ESP_OK;
}

esp_err_t joshu_storage_restore_settings(joshu_settings_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_storage_sdcard_ready()) {
        return ESP_ERR_INVALID_STATE;
    }

    char *buffer = (char *)cJSON_malloc(BACKUP_MAX_BYTES);
    if (buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    size_t bytes = 0;
    esp_err_t err = joshu_storage_read_file(BACKUP_FILE, buffer, BACKUP_MAX_BYTES - 1, &bytes);
    if (err != ESP_OK) {
        cJSON_free(buffer);
        return err;
    }
    buffer[bytes] = '\0';

    cJSON *root = cJSON_Parse(buffer);
    cJSON_free(buffer);
    if (root == NULL) {
        ESP_LOGW(TAG, "Backup JSON is invalid");
        return ESP_ERR_INVALID_ARG;
    }

    joshu_settings_t restored;
    joshu_settings_defaults(&restored);

    cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema_version");
    if (!cJSON_IsNumber(schema) || schema->valueint <= 0 ||
        schema->valueint > JOSHU_CONFIG_VERSION) {
        cJSON_Delete(root);
        ESP_LOGW(TAG, "Backup schema version is missing or newer than firmware");
        return ESP_ERR_INVALID_VERSION;
    }
    restored.config_version = (uint32_t)schema->valueint;

    json_string_into(root, "timezone", restored.timezone, sizeof(restored.timezone));
    json_string_into(root, "active_layout_id", restored.active_layout_id,
                     sizeof(restored.active_layout_id));

    cJSON *units = cJSON_GetObjectItemCaseSensitive(root, "units");
    cJSON *theme = cJSON_GetObjectItemCaseSensitive(root, "theme_mode");
    cJSON *home = cJSON_GetObjectItemCaseSensitive(root, "return_home_timeout_ms");
    cJSON *sleep = cJSON_GetObjectItemCaseSensitive(root, "character_sleep_ms");
    cJSON *day = cJSON_GetObjectItemCaseSensitive(root, "brightness_day_percent");
    cJSON *night = cJSON_GetObjectItemCaseSensitive(root, "brightness_night_percent");
    cJSON *override_on = cJSON_GetObjectItemCaseSensitive(root, "brightness_override_enabled");
    cJSON *override = cJSON_GetObjectItemCaseSensitive(root, "brightness_override_percent");
    cJSON *volume = cJSON_GetObjectItemCaseSensitive(root, "volume_percent");
    cJSON *silence = cJSON_GetObjectItemCaseSensitive(root, "silence_timeout_ms");
    cJSON *utterance = cJSON_GetObjectItemCaseSensitive(root, "max_utterance_ms");
    cJSON *quiet_on = cJSON_GetObjectItemCaseSensitive(root, "quiet_hours_enabled");
    cJSON *quiet_start = cJSON_GetObjectItemCaseSensitive(root, "quiet_start_hour");
    cJSON *quiet_end = cJSON_GetObjectItemCaseSensitive(root, "quiet_end_hour");
    cJSON *mask = cJSON_GetObjectItemCaseSensitive(root, "enabled_app_mask");
    cJSON *persist = cJSON_GetObjectItemCaseSensitive(root, "notifications_persist");

    if (cJSON_IsNumber(units)) restored.units = (joshu_units_t)units->valueint;
    if (cJSON_IsNumber(theme)) restored.theme_mode = (joshu_theme_mode_t)theme->valueint;
    if (cJSON_IsNumber(home)) restored.return_home_timeout_ms = (uint32_t)home->valuedouble;
    if (cJSON_IsNumber(sleep)) restored.character_sleep_ms = (uint32_t)sleep->valuedouble;
    if (cJSON_IsNumber(day)) restored.brightness_day_percent = (uint8_t)day->valueint;
    if (cJSON_IsNumber(night)) restored.brightness_night_percent = (uint8_t)night->valueint;
    if (cJSON_IsBool(override_on)) restored.brightness_override_enabled = cJSON_IsTrue(override_on);
    if (cJSON_IsNumber(override)) restored.brightness_override_percent = (uint8_t)override->valueint;
    if (cJSON_IsNumber(volume)) restored.volume_percent = (uint8_t)volume->valueint;
    if (cJSON_IsNumber(silence)) restored.silence_timeout_ms = (uint16_t)silence->valueint;
    if (cJSON_IsNumber(utterance)) restored.max_utterance_ms = (uint16_t)utterance->valueint;
    if (cJSON_IsBool(quiet_on)) restored.quiet_hours_enabled = cJSON_IsTrue(quiet_on);
    if (cJSON_IsNumber(quiet_start)) restored.quiet_start_hour = (uint8_t)quiet_start->valueint;
    if (cJSON_IsNumber(quiet_end)) restored.quiet_end_hour = (uint8_t)quiet_end->valueint;
    if (cJSON_IsNumber(mask)) restored.enabled_app_mask = (uint32_t)mask->valuedouble;
    if (cJSON_IsBool(persist)) restored.notifications_persist = cJSON_IsTrue(persist);

    cJSON_Delete(root);

    joshu_settings_validate(&restored);
    *out = restored;
    ESP_LOGI(TAG, "Settings backup validated; caller must apply explicitly");
    return ESP_OK;
}
