#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JOSHU_NOTIFY_TITLE_MAX 64
#define JOSHU_NOTIFY_MESSAGE_MAX 192

typedef enum {
    NOTIFY_REMINDER = 0,
    NOTIFY_SYSTEM_ERROR,
    NOTIFY_NETWORK_STATUS,
} notification_category_t;

typedef struct {
    uint32_t id;
    notification_category_t category;
    uint8_t priority;
    int64_t created_at;
    bool dismissed;
    char title[JOSHU_NOTIFY_TITLE_MAX];
    char message[JOSHU_NOTIFY_MESSAGE_MAX];
} joshu_notification_t;

/* Pure, allocation-free queue used by the ESP wrapper and host tests.
 * When full, the oldest dismissed entry is replaced first; otherwise the
 * lowest-priority oldest entry is dropped and the caller is told. */
#define JOSHU_NOTIFY_QUEUE_DEPTH 16

typedef struct {
    joshu_notification_t entries[JOSHU_NOTIFY_QUEUE_DEPTH];
    size_t count;
    uint32_t next_id;
} joshu_notification_queue_t;

void joshu_notification_queue_init(joshu_notification_queue_t *queue);

/* Push a notification. If id is zero the queue assigns one and writes it back
 * through the same pointer. Returns ESP_ERR_NO_MEM when no entry could be
 * retained. */
esp_err_t joshu_notification_queue_push(joshu_notification_queue_t *queue,
                                        joshu_notification_t *notification);

/* Number of entries that are not dismissed. */
size_t joshu_notification_queue_pending(const joshu_notification_queue_t *queue);

/* Copy pending entries ordered by priority (higher first), then age. */
size_t joshu_notification_queue_peek(const joshu_notification_queue_t *queue,
                                     joshu_notification_t *out, size_t max);

esp_err_t joshu_notification_queue_dismiss(joshu_notification_queue_t *queue, uint32_t id);
void joshu_notification_queue_clear(joshu_notification_queue_t *queue);

/* Presentation rule: never interrupt an active app; quiet hours suppress
 * visible delivery without erasing the event. */
bool joshu_notification_should_present(bool app_active, bool quiet_hours);

/* ESP-side wrapper. Thread-safe; posts JOSHU_EVT_NOTIFICATION_READY. */
esp_err_t joshu_notifications_init(void);
esp_err_t joshu_notifications_push(const joshu_notification_t *notification);
size_t joshu_notifications_pending(void);
size_t joshu_notifications_peek(joshu_notification_t *out, size_t max);
esp_err_t joshu_notifications_dismiss(uint32_t id);
void joshu_notifications_clear(void);
bool joshu_notifications_present_allowed(bool app_active, bool quiet_hours);

#ifdef __cplusplus
}
#endif
