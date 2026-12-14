#include "apps_internal.h"

#include "joshu_ui.h"
#include "joshu_ui_draw.h"

/* The diagnostics screen is shared with the core error path. */
void joshu_ui_screen_diagnostics(void);

static void diagnostics_build_view(void *parent)
{
    (void)parent;
    joshu_ui_screen_diagnostics();
}

const joshu_app_t joshu_app_diagnostics = {
    .id = "diagnostics",
    .display_name = "Diagnostics",
    .build_view = diagnostics_build_view,
};
