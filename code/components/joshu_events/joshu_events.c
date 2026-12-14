#include "joshu_events.h"

#include <inttypes.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"

ESP_EVENT_DEFINE_BASE(JOSHU_EVENT);

static const char *TAG = "joshu_events";

esp_err_t joshu_events_post(joshu_event_id_t id, const void *data, size_t data_size)
{
    return esp_event_post(JOSHU_EVENT, (int32_t)id, (void *)data, data_size, pdMS_TO_TICKS(10));
}

esp_err_t joshu_events_post_simple(joshu_event_id_t id)
{
    return esp_event_post(JOSHU_EVENT, (int32_t)id, NULL, 0, pdMS_TO_TICKS(10));
}

/* A single registration point keeps event logging in one place. Components
 * may register their own handlers; this one only records errors at debug
 * level so it never becomes a dependency of application logic. */
static void joshu_events_log_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if (base != JOSHU_EVENT) {
        return;
    }
    if (id == JOSHU_EVT_CLOUD_ERROR || id == JOSHU_EVT_STORAGE_FAILED ||
        id == JOSHU_EVT_OTA_FAILED || id == JOSHU_EVT_SYSTEM_DEGRADED) {
        ESP_LOGW(TAG, "event %" PRId32, id);
    }
}

esp_err_t joshu_events_register_logging(void)
{
    return esp_event_handler_register(JOSHU_EVENT, ESP_EVENT_ANY_ID,
                                      joshu_events_log_handler, NULL);
}
