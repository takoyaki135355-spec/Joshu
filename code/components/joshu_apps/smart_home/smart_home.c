#include "apps_internal.h"

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

static void smart_home_build_view(void *parent)
{
    (void)parent;
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 76, "Google Home bridge absent",
                                joshu_ui_color_fg(), 2);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 120,
                                "Google's current Home APIs are Android/iOS SDKs,",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 136,
                                "not a REST API for the ESP32.",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 166,
                                "A companion app relay must be approved and built",
                                joshu_ui_color_muted(), 1);
    joshu_ui_draw_text_centered(joshu_ui_width() / 2, 182,
                                "before device controls can be shown.",
                                joshu_ui_color_muted(), 1);
}

const joshu_app_t joshu_app_smart_home = {
    .id = "smart_home",
    .display_name = "Smart Home",
    .build_view = smart_home_build_view,
};
