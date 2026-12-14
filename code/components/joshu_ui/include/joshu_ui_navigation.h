#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Move a horizontal selection index by delta with wraparound. */
int joshu_ui_nav_step(int index, int count, int delta);

#ifdef __cplusplus
}
#endif
