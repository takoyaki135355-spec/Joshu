#include "joshu_notifications.h"

#include <inttypes.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "joshu_events.h"

static const char *TAG = "joshu_notify";

static joshu_notification_queue_t s_queue;
static SemaphoreHandle_t s_lock;
static uint32_t s_highest_delivered_id;

esp_err_t joshu_notifications_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }
    joshu_notification_queue_init(&s_queue);
    s_highest_delivered_id = 0;
    return ESP_OK;
}

esp_err_t joshu_notifications_push(const joshu_notification_t *notification)
{
    if (notification == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    joshu_notification_t copy = *notification;
    copy.created_at = notification->created_at != 0 ? notification->created_at
                                                    : esp_timer_get_time();

    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = joshu_notification_queue_push(&s_queue, &copy);
    xSemaphoreGive(s_lock);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "notification dropped: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "queued notification %" PRIu32 ": %s", copy.id, notification->title);
    joshu_notification_event_t evt = {.notification_id = copy.id};
    joshu_events_post(JOSHU_EVT_NOTIFICATION_READY, &evt, sizeof(evt));
    return ESP_OK;
}

size_t joshu_notifications_pending(void)
{
    if (s_lock == NULL) {
        return 0;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t pending = joshu_notification_queue_pending(&s_queue);
    xSemaphoreGive(s_lock);
    return pending;
}

size_t joshu_notifications_peek(joshu_notification_t *out, size_t max)
{
    if (s_lock == NULL || out == NULL) {
        return 0;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t count = joshu_notification_queue_peek(&s_queue, out, max);
    xSemaphoreGive(s_lock);
    return count;
}

esp_err_t joshu_notifications_dismiss(uint32_t id)
{
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = joshu_notification_queue_dismiss(&s_queue, id);
    if (err == ESP_OK) {
        s_highest_delivered_id = id;
    }
    xSemaphoreGive(s_lock);
    return err;
}

void joshu_notifications_clear(void)
{
    if (s_lock == NULL) {
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    joshu_notification_queue_clear(&s_queue);
    xSemaphoreGive(s_lock);
}

bool joshu_notifications_present_allowed(bool app_active, bool quiet_hours)
{
    return joshu_notification_should_present(app_active, quiet_hours);
}
