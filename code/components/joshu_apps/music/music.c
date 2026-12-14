#include "apps_internal.h"

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

static void music_build_view(void *parent)
{
    (void)parent;
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 90, "Music not connected",
                                joshu_ui_color_fg(), 2);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 140,
                                "Playback metadata and transport controls require",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 156,
                                "a selected music provider adapter.",
                                joshu_ui_color_muted(), 1);
}

const joshu_app_t joshu_app_music = {
    .id = "music",
    .display_name = "Music",
    .build_view = music_build_view,
};
