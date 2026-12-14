#include "apps_internal.h"

#include <stdio.h>
#include <string.h>

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

static char s_summary[96] = "Weather provider not configured";
static bool s_valid;

void joshu_weather_app_set_data(const char *summary, bool valid)
{
    if (summary != NULL) {
        snprintf(s_summary, sizeof(s_summary), "%s", summary);
    }
    s_valid = valid;
}

static void weather_build_view(void *parent)
{
    (void)parent;
    joshu_ui_draw_text(24, 70, "Current conditions", joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 110, s_summary,
                                s_valid ? joshu_ui_color_fg() : joshu_ui_color_accent(), 2);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 170,
                                "Weather data requires a selected backend provider.",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 186,
                                "No unofficial API is contacted by the firmware.",
                                joshu_ui_color_muted(), 1);
}

const joshu_app_t joshu_app_weather = {
    .id = "weather",
    .display_name = "Weather",
    .build_view = weather_build_view,
};
