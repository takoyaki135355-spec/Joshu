#include "joshu_ota.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

#include "joshu/version.h"

static const char *TAG = "joshu_ota";
static joshu_ota_manifest_t s_pending;
static bool s_available;

static bool is_sha256_hex(const char *text)
{
    if (text == NULL || strlen(text) != 64) {
        return false;
    }
    for (size_t i = 0; i < 64; ++i) {
        if (!isxdigit((unsigned char)text[i])) {
            return false;
        }
    }
    return true;
}

esp_err_t joshu_ota_init(void)
{
    s_available = false;
    memset(&s_pending, 0, sizeof(s_pending));
    return ESP_OK;
}

esp_err_t joshu_ota_manifest_parse(const char *json, size_t length,
                                   joshu_ota_manifest_t *out)
{
    if (json == NULL || out == NULL || length == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));

    cJSON *root = cJSON_ParseWithLength(json, length);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    cJSON *url = cJSON_GetObjectItemCaseSensitive(root, "url");
    cJSON *sha = cJSON_GetObjectItemCaseSensitive(root, "sha256");
    cJSON *target = cJSON_GetObjectItemCaseSensitive(root, "target");
    cJSON *size = cJSON_GetObjectItemCaseSensitive(root, "size");

    esp_err_t err = ESP_OK;
    if (!cJSON_IsString(version) || version->valuestring == NULL ||
        strlen(version->valuestring) >= JOSHU_OTA_VERSION_MAX ||
        !cJSON_IsString(url) || url->valuestring == NULL ||
        strncmp(url->valuestring, "https://", 8) != 0 ||
        strlen(url->valuestring) >= JOSHU_OTA_URL_MAX ||
        !cJSON_IsString(sha) || !is_sha256_hex(sha->valuestring) ||
        !cJSON_IsString(target) || strcmp(target->valuestring, "esp32s3") != 0 ||
        !cJSON_IsNumber(size) || size->valuedouble <= 0) {
        err = ESP_ERR_INVALID_ARG;
        goto done;
    }

    snprintf(out->version, sizeof(out->version), "%s", version->valuestring);
    snprintf(out->url, sizeof(out->url), "%s", url->valuestring);
    snprintf(out->sha256, sizeof(out->sha256), "%s", sha->valuestring);
    snprintf(out->target, sizeof(out->target), "%s", target->valuestring);
    out->size_bytes = (uint32_t)size->valuedouble;

done:
    cJSON_Delete(root);
    return err;
}

esp_err_t joshu_ota_check(void)
{
    /* No authenticated manifest endpoint is deployed, so no OTA download is
     * attempted. Resource files and the partition table are already sized for
     * the rollback flow. */
    ESP_LOGI(TAG, "OTA manifest endpoint not configured; skipping update check");
    return ESP_ERR_NOT_SUPPORTED;
}

bool joshu_ota_update_available(void)
{
    return s_available;
}

esp_err_t joshu_ota_mark_app_valid(void)
{
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Marking app valid failed: %s", esp_err_to_name(err));
    }
    return err;
}
