#include "apps_internal.h"

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

static void timers_build_view(void *parent)
{
    (void)parent;
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 90, "No active timers",
                                joshu_ui_color_fg(), 3);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 150,
                                "Timer creation is not wired to a provider yet.",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 166,
                                "Persistence across reboot is an open decision.",
                                joshu_ui_color_muted(), 1);
}

const joshu_app_t joshu_app_timers = {
    .id = "timers",
    .display_name = "Timers",
    .build_view = timers_build_view,
};
