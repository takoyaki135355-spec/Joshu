#include "joshu_ui_navigation.h"

int joshu_ui_nav_step(int index, int count, int delta)
{
    if (count <= 0) {
        return 0;
    }
    int next = (index + delta) % count;
    if (next < 0) {
        next += count;
    }
    return next;
}
