#include "joshu_input_math.h"

#include <stddef.h>

void joshu_encoder_state_init(joshu_encoder_state_t *state, uint8_t steps_per_detent)
{
    if (state == NULL) {
        return;
    }
    state->accumulator = 0;
    state->steps_per_detent = steps_per_detent == 0 ? 1 : steps_per_detent;
}

int32_t joshu_encoder_feed(joshu_encoder_state_t *state, int8_t transition)
{
    if (state == NULL || state->steps_per_detent == 0 || transition == 0) {
        return 0;
    }
    state->accumulator += transition;
    int32_t detents = state->accumulator / state->steps_per_detent;
    if (detents != 0) {
        state->accumulator -= detents * state->steps_per_detent;
    }
    return detents;
}

void joshu_button_state_init(joshu_button_state_t *state)
{
    if (state == NULL) {
        return;
    }
    state->pressed = false;
    state->pressed_at_ms = 0;
    state->long_sent = false;
}

joshu_button_event_t joshu_button_update(joshu_button_state_t *state, bool level_pressed,
                                         uint32_t now_ms, uint32_t long_press_ms)
{
    if (state == NULL) {
        return JOSHU_BTN_NONE;
    }

    if (level_pressed && !state->pressed) {
        state->pressed = true;
        state->pressed_at_ms = now_ms;
        state->long_sent = false;
        return JOSHU_BTN_NONE;
    }

    if (level_pressed && state->pressed) {
        if (!state->long_sent && long_press_ms > 0 &&
            (uint32_t)(now_ms - state->pressed_at_ms) >= long_press_ms) {
            state->long_sent = true;
            return JOSHU_BTN_LONG_PRESS;
        }
        return JOSHU_BTN_NONE;
    }

    if (!level_pressed && state->pressed) {
        state->pressed = false;
        if (!state->long_sent) {
            return JOSHU_BTN_SHORT_PRESS;
        }
        return JOSHU_BTN_NONE;
    }

    return JOSHU_BTN_NONE;
}
