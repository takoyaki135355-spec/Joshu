#include "ui_internal.h"

#include <stdio.h>

#include "joshu_diagnostics.h"
#include "joshu_ui_draw.h"

void joshu_ui_screen_diagnostics(void)
{
    joshu_diagnostic_stats_t stats;
    joshu_diagnostics_stats(&stats);

    joshu_ui_draw_clear();
    joshu_ui_draw_text(16, 10, "System Diagnostics", joshu_ui_color_fg(), 2);
    joshu_ui_draw_hline(16, 38, joshu_ui_width() - 32, joshu_ui_color_panel());

    char line[96];
    int y = 56;
    snprintf(line, sizeof(line), "Uptime: %u s", (unsigned)stats.uptime_seconds);
    joshu_ui_draw_text(20, y, line, joshu_ui_color_fg(), 1);
    y += 16;
    snprintf(line, sizeof(line), "Heap: %u free / %u min",
             (unsigned)stats.free_heap_bytes, (unsigned)stats.min_free_heap_bytes);
    joshu_ui_draw_text(20, y, line, joshu_ui_color_fg(), 1);
    y += 16;
    snprintf(line, sizeof(line), "PSRAM: %u free", (unsigned)stats.free_psram_bytes);
    joshu_ui_draw_text(20, y, line, joshu_ui_color_fg(), 1);
    y += 16;
    snprintf(line, sizeof(line), "Errors: %u  Warnings: %u  Overflow: %u",
             (unsigned)stats.error_count, (unsigned)stats.warning_count,
             (unsigned)stats.queue_overflow_count);
    joshu_ui_draw_text(20, y, line, joshu_ui_color_muted(), 1);
    y += 16;
    snprintf(line, sizeof(line), "Reset cause: %s", joshu_diagnostics_reset_reason_text());
    joshu_ui_draw_text(20, y, line, joshu_ui_color_muted(), 1);
    y += 16;
    snprintf(line, sizeof(line), "Pending error reports: %u",
             (unsigned)joshu_diagnostics_pending_telemetry());
    joshu_ui_draw_text(20, y, line, joshu_ui_color_muted(), 1);

    y += 24;
    joshu_ui_draw_hline(16, y, joshu_ui_width() - 32, joshu_ui_color_panel());
    y += 8;

    joshu_diagnostic_record_t records[6];
    size_t count = joshu_diagnostics_snapshot(records, 6);
    if (count == 0) {
        joshu_ui_draw_text(20, y, "No recorded faults", joshu_ui_color_muted(), 1);
    } else {
        for (size_t i = 0; i < count; ++i) {
            snprintf(line, sizeof(line), "%s: %.64s",
                     records[i].subsystem[0] ? records[i].subsystem : "system",
                     records[i].message);
            joshu_ui_draw_text(20, y, line, joshu_ui_color_muted(), 1);
            y += 14;
        }
    }

    joshu_ui_draw_text_centered(joshu_ui_width() / 2, (int)joshu_ui_height() - 18,
                                "Long press returns home", joshu_ui_color_muted(), 1);
}
