#include "apps_internal.h"

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

static void calendar_build_view(void *parent)
{
    (void)parent;
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 90, "Calendar not connected",
                                joshu_ui_color_fg(), 2);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 140,
                                "A calendar provider and OAuth contract must be",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 156,
                                "selected before event summaries can be fetched.",
                                joshu_ui_color_muted(), 1);
}

const joshu_app_t joshu_app_calendar = {
    .id = "calendar",
    .display_name = "Calendar",
    .build_view = calendar_build_view,
};
