#include "joshu_diagnostics.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "joshu_diag";

#define DIAG_RING_SIZE 16

static joshu_diagnostic_record_t s_ring[DIAG_RING_SIZE];
static size_t s_head;
static size_t s_count;
static uint32_t s_sequence;
static uint32_t s_error_count;
static uint32_t s_warning_count;
static uint32_t s_overflow_count;
static uint32_t s_pending_telemetry;
static SemaphoreHandle_t s_lock;
static const char *s_reset_reason = "unknown";

static const char *reset_reason_text(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    default: return "unknown";
    }
}

esp_err_t joshu_diagnostics_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    memset(s_ring, 0, sizeof(s_ring));
    s_head = 0;
    s_count = 0;
    s_sequence = 0;
    s_error_count = 0;
    s_warning_count = 0;
    s_overflow_count = 0;
    s_pending_telemetry = 0;
    s_reset_reason = reset_reason_text(esp_reset_reason());
    ESP_LOGI(TAG, "Diagnostics initialised; reset reason: %s", s_reset_reason);
    return ESP_OK;
}

esp_err_t joshu_diagnostics_report(const char *subsystem, int32_t code,
                                   joshu_severity_t severity, bool recoverable,
                                   const char *fmt, ...)
{
    if (subsystem == NULL || fmt == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char message[JOSHU_DIAGNOSTIC_DETAIL_MAX];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }

    joshu_diagnostic_record_t *slot = &s_ring[s_head];
    memset(slot, 0, sizeof(*slot));
    slot->sequence = ++s_sequence;
    slot->timestamp_us = esp_timer_get_time();
    slot->severity = severity;
    slot->recoverable = recoverable;
    slot->code = code;
    snprintf(slot->subsystem, sizeof(slot->subsystem), "%s", subsystem);
    snprintf(slot->message, sizeof(slot->message), "%s", message);

    s_head = (s_head + 1) % DIAG_RING_SIZE;
    if (s_count < DIAG_RING_SIZE) {
        s_count++;
    }

    if (severity >= JOSHU_SEV_ERROR) {
        s_error_count++;
        if (s_pending_telemetry < DIAG_RING_SIZE) {
            s_pending_telemetry++;
        }
    } else if (severity == JOSHU_SEV_WARNING) {
        s_warning_count++;
    }

    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }

    if (severity >= JOSHU_SEV_ERROR) {
        ESP_LOGE(TAG, "%s: %s (code %" PRId32 ")", subsystem, message, code);
    } else if (severity == JOSHU_SEV_WARNING) {
        ESP_LOGW(TAG, "%s: %s (code %" PRId32 ")", subsystem, message, code);
    } else {
        ESP_LOGI(TAG, "%s: %s", subsystem, message);
    }
    return ESP_OK;
}

void joshu_diagnostics_note_queue_overflow(const char *queue_name)
{
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    s_overflow_count++;
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
    ESP_LOGW(TAG, "%s overflow (total %" PRIu32 ")", queue_name != NULL ? queue_name : "queue",
             s_overflow_count);
}

size_t joshu_diagnostics_snapshot(joshu_diagnostic_record_t *out, size_t max)
{
    if (out == NULL || max == 0 || s_lock == NULL) {
        return 0;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t to_copy = s_count < max ? s_count : max;
    for (size_t i = 0; i < to_copy; ++i) {
        size_t index = (s_head + DIAG_RING_SIZE - 1 - i) % DIAG_RING_SIZE;
        out[i] = s_ring[index];
    }
    xSemaphoreGive(s_lock);
    return to_copy;
}

void joshu_diagnostics_stats(joshu_diagnostic_stats_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->free_heap_bytes = (uint32_t)esp_get_free_heap_size();
    out->min_free_heap_bytes = (uint32_t)esp_get_minimum_free_heap_size();
    out->free_psram_bytes = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    out->uptime_seconds = (uint32_t)(esp_timer_get_time() / 1000000);
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    out->error_count = s_error_count;
    out->warning_count = s_warning_count;
    out->queue_overflow_count = s_overflow_count;
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
}

const char *joshu_diagnostics_reset_reason_text(void)
{
    return s_reset_reason;
}

size_t joshu_diagnostics_pending_telemetry(void)
{
    return s_pending_telemetry;
}

void joshu_diagnostics_mark_telemetry_sent(void)
{
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    s_pending_telemetry = 0;
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
}
