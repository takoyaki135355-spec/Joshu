#include "joshu_storage.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "joshu_events.h"
#include "joshu/version.h"

static const char *TAG = "joshu_nvs";
static const char *NVS_NAMESPACE = "device";
static const char *NVS_KEY = "settings";

#define SETTINGS_MAGIC 0x4A534855U /* "JSHU" */
#define SETTINGS_RECORD_VERSION 1

typedef struct {
    uint32_t magic;
    uint16_t record_version;
    uint16_t payload_size;
    uint32_t payload_crc;
    joshu_settings_t settings;
} settings_record_t;

static joshu_settings_t s_cached;
static bool s_loaded;

static uint32_t crc32_simple(const void *data, size_t len)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320U & (uint32_t)(-(int32_t)(crc & 1)));
        }
    }
    return ~crc;
}

esp_err_t joshu_settings_nvs_load(joshu_settings_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        joshu_settings_defaults(out);
        joshu_settings_validate(out);
        s_cached = *out;
        s_loaded = true;
        ESP_LOGI(TAG, "No stored settings; defaults applied");
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return err;
    }

    settings_record_t record;
    size_t size = sizeof(record);
    err = nvs_get_blob(handle, NVS_KEY, &record, &size);
    nvs_close(handle);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        joshu_settings_defaults(out);
        joshu_settings_validate(out);
        s_cached = *out;
        s_loaded = true;
        ESP_LOGI(TAG, "Settings record missing; defaults applied");
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Reading settings failed: %s", esp_err_to_name(err));
        return err;
    }
    if (size != sizeof(record) || record.magic != SETTINGS_MAGIC ||
        record.payload_size != sizeof(joshu_settings_t) ||
        record.payload_crc != crc32_simple(&record.settings, sizeof(record.settings))) {
        ESP_LOGE(TAG, "Stored settings corrupt (version=%u size=%u); defaults applied",
                 record.record_version, record.payload_size);
        joshu_settings_defaults(out);
        joshu_settings_validate(out);
        s_cached = *out;
        s_loaded = true;
        return ESP_OK;
    }

    *out = record.settings;

    if (record.settings.config_version != JOSHU_CONFIG_VERSION) {
        err = joshu_settings_migrate(out, record.settings.config_version);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Settings migration from v%" PRIu32 " failed: %s",
                     record.settings.config_version, esp_err_to_name(err));
            joshu_settings_defaults(out);
        } else {
            ESP_LOGI(TAG, "Migrated settings to v%d", JOSHU_CONFIG_VERSION);
        }
    }

    if (joshu_settings_validate(out)) {
        ESP_LOGW(TAG, "Invalid settings fields were reset to defaults");
    }

    s_cached = *out;
    s_loaded = true;
    return ESP_OK;
}

esp_err_t joshu_settings_nvs_save(const joshu_settings_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    joshu_settings_t validated = *settings;
    joshu_settings_validate(&validated);
    validated.config_version = JOSHU_CONFIG_VERSION;

    settings_record_t record = {
        .magic = SETTINGS_MAGIC,
        .record_version = SETTINGS_RECORD_VERSION,
        .payload_size = sizeof(joshu_settings_t),
        .payload_crc = crc32_simple(&validated, sizeof(validated)),
        .settings = validated,
    };

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(handle, NVS_KEY, &record, sizeof(record));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        s_cached = validated;
        s_loaded = true;
    } else {
        ESP_LOGE(TAG, "Saving settings failed: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t joshu_settings_nvs_reset(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_erase_key(handle, NVS_KEY);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = ESP_OK;
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        joshu_settings_defaults(&s_cached);
        s_loaded = true;
    }
    return err;
}

esp_err_t joshu_settings_nvs_get_cached(joshu_settings_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_loaded) {
        return ESP_ERR_INVALID_STATE;
    }
    *out = s_cached;
    return ESP_OK;
}

bool joshu_settings_nvs_is_loaded(void)
{
    return s_loaded;
}
