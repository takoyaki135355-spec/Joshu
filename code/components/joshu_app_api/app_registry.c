#include "joshu_app.h"

#include <string.h>

#define JOSHU_APP_REGISTRY_MAX 12

static const joshu_app_t *s_apps[JOSHU_APP_REGISTRY_MAX];
static size_t s_app_count;

esp_err_t joshu_app_registry_register(const joshu_app_t *app)
{
    if (app == NULL || app->id == NULL || app->display_name == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_app_count >= JOSHU_APP_REGISTRY_MAX) {
        return ESP_ERR_NO_MEM;
    }
    if (joshu_app_registry_find(app->id) != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    s_apps[s_app_count++] = app;
    return ESP_OK;
}

const joshu_app_t *joshu_app_registry_find(const char *id)
{
    if (id == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < s_app_count; ++i) {
        if (strcmp(s_apps[i]->id, id) == 0) {
            return s_apps[i];
        }
    }
    return NULL;
}

const joshu_app_t *joshu_app_registry_at(size_t index)
{
    return index < s_app_count ? s_apps[index] : NULL;
}

size_t joshu_app_registry_count(void)
{
    return s_app_count;
}

const joshu_app_t *joshu_app_registry_move(const joshu_app_t *current, int delta)
{
    if (s_app_count == 0) {
        return NULL;
    }

    size_t index = 0;
    if (current != NULL) {
        for (size_t i = 0; i < s_app_count; ++i) {
            if (s_apps[i] == current) {
                index = i;
                break;
            }
        }
    }

    int next = (int)index + delta;
    while (next < 0) {
        next += (int)s_app_count;
    }
    next %= (int)s_app_count;
    return s_apps[next];
}
