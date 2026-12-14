#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_SEV_INFO = 0,
    JOSHU_SEV_WARNING,
    JOSHU_SEV_ERROR,
    JOSHU_SEV_CRITICAL,
} joshu_severity_t;

#define JOSHU_DIAGNOSTIC_DETAIL_MAX 96

typedef struct {
    uint32_t sequence;
    int64_t timestamp_us;
    joshu_severity_t severity;
    bool recoverable;
    int32_t code;
    char subsystem[24];
    char message[JOSHU_DIAGNOSTIC_DETAIL_MAX];
} joshu_diagnostic_record_t;

typedef struct {
    uint32_t free_heap_bytes;
    uint32_t min_free_heap_bytes;
    uint32_t free_psram_bytes;
    uint32_t uptime_seconds;
    uint32_t error_count;
    uint32_t warning_count;
    uint32_t queue_overflow_count;
} joshu_diagnostic_stats_t;

esp_err_t joshu_diagnostics_init(void);

/* Record a subsystem error/warning for the diagnostics screen and the
 * error-only telemetry queue. Never pass secrets, transcripts or prompts. */
esp_err_t joshu_diagnostics_report(const char *subsystem, int32_t code,
                                   joshu_severity_t severity, bool recoverable,
                                   const char *fmt, ...) __attribute__((format(printf, 5, 6)));

void joshu_diagnostics_note_queue_overflow(const char *queue_name);

size_t joshu_diagnostics_snapshot(joshu_diagnostic_record_t *out, size_t max);
void joshu_diagnostics_stats(joshu_diagnostic_stats_t *out);
const char *joshu_diagnostics_reset_reason_text(void);

/* Bounded error-only records waiting for authenticated connectivity. */
size_t joshu_diagnostics_pending_telemetry(void);
void joshu_diagnostics_mark_telemetry_sent(void);

#ifdef __cplusplus
}
#endif
