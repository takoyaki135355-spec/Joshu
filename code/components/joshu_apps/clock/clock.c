#include "apps_internal.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

static void clock_build_view(void *parent)
{
    (void)parent;
    char clock[16];
    char date[32];
    struct tm tm_now;
    if (joshu_ui_get_time(&tm_now)) {
        int hour12 = tm_now.tm_hour % 12;
        if (hour12 == 0) {
            hour12 = 12;
        }
        snprintf(clock, sizeof(clock), "%d:%02d %s", hour12, tm_now.tm_min,
                 tm_now.tm_hour < 12 ? "AM" : "PM");
        strftime(date, sizeof(date), "%A, %d %B %Y", &tm_now);
    } else {
        snprintf(clock, sizeof(clock), "--:--");
        snprintf(date, sizeof(date), "Time not synchronised");
    }

    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 76, clock, joshu_ui_color_fg(), 5);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 136, date, joshu_ui_color_muted(), 2);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 166, "12-hour clock",
                                joshu_ui_color_muted(), 1);
}

const joshu_app_t joshu_app_clock = {
    .id = "clock",
    .display_name = "Clock",
    .on_open = NULL,
    .on_close = NULL,
    .on_event = NULL,
    .build_view = clock_build_view,
};
