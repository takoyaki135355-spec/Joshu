#include "joshu_notifications.h"

#include <string.h>

void joshu_notification_queue_init(joshu_notification_queue_t *queue)
{
    if (queue == NULL) {
        return;
    }
    memset(queue, 0, sizeof(*queue));
    queue->next_id = 1;
}

static size_t find_index(const joshu_notification_queue_t *queue, uint32_t id)
{
    for (size_t i = 0; i < queue->count; ++i) {
        if (queue->entries[i].id == id) {
            return i;
        }
    }
    return queue->count;
}

static size_t pick_drop_slot(const joshu_notification_queue_t *queue)
{
    size_t slot = queue->count;

    /* Prefer replacing an already dismissed entry. */
    for (size_t i = 0; i < queue->count; ++i) {
        if (queue->entries[i].dismissed) {
            return i;
        }
    }

    /* Otherwise drop the lowest priority, oldest entry. */
    uint8_t lowest = UINT8_MAX;
    for (size_t i = 0; i < queue->count; ++i) {
        if (queue->entries[i].priority < lowest) {
            lowest = queue->entries[i].priority;
            slot = i;
        }
    }
    return slot;
}

esp_err_t joshu_notification_queue_push(joshu_notification_queue_t *queue,
                                        joshu_notification_t *notification)
{
    if (queue == NULL || notification == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t slot;
    if (queue->count < JOSHU_NOTIFY_QUEUE_DEPTH) {
        slot = queue->count++;
    } else {
        slot = pick_drop_slot(queue);
        if (slot >= queue->count) {
            return ESP_ERR_NO_MEM;
        }
    }

    queue->entries[slot] = *notification;
    queue->entries[slot].dismissed = false;
    if (queue->entries[slot].id == 0) {
        queue->entries[slot].id = queue->next_id++;
    }
    notification->id = queue->entries[slot].id;
    if (queue->next_id == 0) {
        queue->next_id = 1;
    }
    return ESP_OK;
}

size_t joshu_notification_queue_pending(const joshu_notification_queue_t *queue)
{
    if (queue == NULL) {
        return 0;
    }
    size_t pending = 0;
    for (size_t i = 0; i < queue->count; ++i) {
        if (!queue->entries[i].dismissed) {
            ++pending;
        }
    }
    return pending;
}

size_t joshu_notification_queue_peek(const joshu_notification_queue_t *queue,
                                     joshu_notification_t *out, size_t max)
{
    if (queue == NULL || out == NULL || max == 0) {
        return 0;
    }

    size_t written = 0;
    bool used[JOSHU_NOTIFY_QUEUE_DEPTH] = {false};

    while (written < max) {
        size_t best = queue->count;
        for (size_t i = 0; i < queue->count; ++i) {
            if (used[i] || queue->entries[i].dismissed) {
                continue;
            }
            if (best == queue->count) {
                best = i;
                continue;
            }
            const joshu_notification_t *candidate = &queue->entries[i];
            const joshu_notification_t *current = &queue->entries[best];
            if (candidate->priority > current->priority ||
                (candidate->priority == current->priority &&
                 candidate->created_at < current->created_at)) {
                best = i;
            }
        }
        if (best == queue->count) {
            break;
        }
        used[best] = true;
        out[written++] = queue->entries[best];
    }
    return written;
}

esp_err_t joshu_notification_queue_dismiss(joshu_notification_queue_t *queue, uint32_t id)
{
    if (queue == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    size_t index = find_index(queue, id);
    if (index == queue->count) {
        return ESP_ERR_NOT_FOUND;
    }
    queue->entries[index].dismissed = true;
    return ESP_OK;
}

void joshu_notification_queue_clear(joshu_notification_queue_t *queue)
{
    if (queue == NULL) {
        return;
    }
    size_t next_id = queue->next_id;
    memset(queue, 0, sizeof(*queue));
    queue->next_id = next_id;
}

bool joshu_notification_should_present(bool app_active, bool quiet_hours)
{
    return !app_active && !quiet_hours;
}
