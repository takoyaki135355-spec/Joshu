#include "joshu_cloud_protocol.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

static void copy_string(cJSON *root, const char *key, char *out, size_t out_size)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (cJSON_IsString(item) && item->valuestring != NULL) {
        snprintf(out, out_size, "%s", item->valuestring);
    }
}

esp_err_t joshu_cloud_protocol_parse(const char *json, size_t length,
                                     joshu_cloud_message_t *out)
{
    if (json == NULL || out == NULL || length == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));

    cJSON *root = cJSON_ParseWithLength(json, length);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
    if (!cJSON_IsString(type) || type->valuestring == NULL) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    copy_string(root, "request_id", out->request_id, sizeof(out->request_id));

    if (strcmp(type->valuestring, "transcript.partial") == 0) {
        out->type = JOSHU_CLOUD_MSG_TRANSCRIPT_PARTIAL;
        copy_string(root, "text", out->text, sizeof(out->text));
    } else if (strcmp(type->valuestring, "transcript.final") == 0) {
        out->type = JOSHU_CLOUD_MSG_TRANSCRIPT_FINAL;
        copy_string(root, "text", out->text, sizeof(out->text));
    } else if (strcmp(type->valuestring, "assistant.delta") == 0) {
        out->type = JOSHU_CLOUD_MSG_ASSISTANT_DELTA;
        copy_string(root, "text", out->text, sizeof(out->text));
    } else if (strcmp(type->valuestring, "assistant.done") == 0) {
        out->type = JOSHU_CLOUD_MSG_ASSISTANT_DONE;
    } else if (strcmp(type->valuestring, "request.error") == 0) {
        out->type = JOSHU_CLOUD_MSG_REQUEST_ERROR;
        copy_string(root, "code", out->code, sizeof(out->code));
        copy_string(root, "message", out->text, sizeof(out->text));
    } else {
        out->type = JOSHU_CLOUD_MSG_UNKNOWN;
    }

    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t joshu_cloud_protocol_build_voice_start(char *out, size_t out_size,
                                                 const char *request_id,
                                                 const char *device_id)
{
    if (out == NULL || request_id == NULL || device_id == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    int written = snprintf(
        out, out_size,
        "{\"protocol_version\":1,\"type\":\"voice.start\",\"request_id\":\"%s\","
        "\"device_id\":\"%s\",\"audio\":{\"encoding\":\"pcm_s16le\","
        "\"sample_rate_hz\":16000,\"channels\":1}}",
        request_id, device_id);
    if (written < 0 || (size_t)written >= out_size) {
        return ESP_ERR_INVALID_SIZE;
    }
    return ESP_OK;
}

esp_err_t joshu_cloud_protocol_build_voice_end(char *out, size_t out_size,
                                               const char *request_id)
{
    if (out == NULL || request_id == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    int written = snprintf(out, out_size,
                           "{\"protocol_version\":1,\"type\":\"voice.end\","
                           "\"request_id\":\"%s\"}",
                           request_id);
    if (written < 0 || (size_t)written >= out_size) {
        return ESP_ERR_INVALID_SIZE;
    }
    return ESP_OK;
}
