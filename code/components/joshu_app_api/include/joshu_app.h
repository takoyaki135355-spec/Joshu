#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Statically linked application module. Apps are registered at compile time;
 * there is no dynamic shared-library loading on the ESP32. */
typedef struct {
    const char *id;
    const char *display_name;
    esp_err_t (*on_open)(void);
    void (*on_close)(void);
    void (*on_event)(int32_t event_id, void *event_data);
    void (*build_view)(void *parent_container);
} joshu_app_t;

esp_err_t joshu_app_registry_register(const joshu_app_t *app);
const joshu_app_t *joshu_app_registry_find(const char *id);
const joshu_app_t *joshu_app_registry_at(size_t index);
size_t joshu_app_registry_count(void);

/* Move by delta entries with wraparound. Returns NULL for an empty registry. */
const joshu_app_t *joshu_app_registry_move(const joshu_app_t *current, int delta);

#ifdef __cplusplus
}
#endif
