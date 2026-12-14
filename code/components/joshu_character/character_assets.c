#include "joshu_character.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

static bool path_is_safe(const char *path)
{
    if (path == NULL || path[0] == '\0' || path[0] == '/') {
        return false;
    }
    return strstr(path, "..") == NULL;
}

esp_err_t joshu_character_manifest_parse(const char *json, size_t length,
                                         joshu_character_manifest_t *out)
{
    if (json == NULL || out == NULL || length == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));

    cJSON *root = cJSON_ParseWithLength(json, length);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_OK;
    cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    cJSON *canvas = cJSON_GetObjectItemCaseSensitive(root, "canvas");
    cJSON *format = cJSON_GetObjectItemCaseSensitive(root, "pixel_format");
    cJSON *animations = cJSON_GetObjectItemCaseSensitive(root, "animations");

    if (!cJSON_IsNumber(version) || version->valueint != 1) {
        err = ESP_ERR_NOT_SUPPORTED;
        goto done;
    }
    if (!cJSON_IsObject(canvas) || !cJSON_IsString(format) || !cJSON_IsObject(animations)) {
        err = ESP_ERR_INVALID_ARG;
        goto done;
    }

    cJSON *width = cJSON_GetObjectItemCaseSensitive(canvas, "width");
    cJSON *height = cJSON_GetObjectItemCaseSensitive(canvas, "height");
    if (!cJSON_IsNumber(width) || !cJSON_IsNumber(height) ||
        width->valueint != 240 || height->valueint != 240) {
        err = ESP_ERR_INVALID_SIZE;
        goto done;
    }
    if (strcmp(format->valuestring, "rgb565") != 0) {
        err = ESP_ERR_NOT_SUPPORTED;
        goto done;
    }

    out->version = 1;
    out->canvas_width = 240;
    out->canvas_height = 240;
    snprintf(out->pixel_format, sizeof(out->pixel_format), "%s", format->valuestring);

    cJSON *entry = NULL;
    cJSON_ArrayForEach(entry, animations) {
        if (out->animation_count >= JOSHU_CHAR_MAX_ANIMATIONS) {
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }
        if (!cJSON_IsObject(entry) || entry->string == NULL || !path_is_safe(entry->string)) {
            err = ESP_ERR_INVALID_ARG;
            goto done;
        }

        cJSON *path = cJSON_GetObjectItemCaseSensitive(entry, "path");
        cJSON *frames = cJSON_GetObjectItemCaseSensitive(entry, "frames");
        cJSON *fps = cJSON_GetObjectItemCaseSensitive(entry, "fps");
        cJSON *loop = cJSON_GetObjectItemCaseSensitive(entry, "loop");

        if (!cJSON_IsString(path) || !path_is_safe(path->valuestring) ||
            !cJSON_IsNumber(frames) || frames->valueint < 1 || frames->valueint > 600 ||
            !cJSON_IsNumber(fps) || fps->valueint < 1 || fps->valueint > 60 ||
            !cJSON_IsBool(loop)) {
            err = ESP_ERR_INVALID_ARG;
            goto done;
        }
        if (strlen(entry->string) >= JOSHU_CHAR_NAME_MAX ||
            strlen(path->valuestring) >= JOSHU_CHAR_PATH_MAX) {
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }

        joshu_character_animation_t *animation = &out->animations[out->animation_count++];
        snprintf(animation->name, sizeof(animation->name), "%s", entry->string);
        snprintf(animation->path, sizeof(animation->path), "%s", path->valuestring);
        animation->frames = (uint16_t)frames->valueint;
        animation->fps = (uint8_t)fps->valueint;
        animation->loop = cJSON_IsTrue(loop);
    }

    if (out->animation_count == 0) {
        err = ESP_ERR_NOT_FOUND;
    }

done:
    cJSON_Delete(root);
    return err;
}

const joshu_character_animation_t *joshu_character_manifest_find(
    const joshu_character_manifest_t *manifest, const char *name)
{
    if (manifest == NULL || name == NULL) {
        return NULL;
    }
    for (uint8_t i = 0; i < manifest->animation_count; ++i) {
        if (strcmp(manifest->animations[i].name, name) == 0) {
            return &manifest->animations[i];
        }
    }
    return NULL;
}
