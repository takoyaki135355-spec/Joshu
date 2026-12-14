#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_BTN_NONE = 0,
    JOSHU_BTN_SHORT_PRESS,
    JOSHU_BTN_LONG_PRESS,
} joshu_button_event_t;

typedef struct {
    bool pressed;
    uint32_t pressed_at_ms;
    bool long_sent;
} joshu_button_state_t;

typedef struct {
    int32_t accumulator;
    uint8_t steps_per_detent;
} joshu_encoder_state_t;

void joshu_encoder_state_init(joshu_encoder_state_t *state, uint8_t steps_per_detent);

/* Feed one quadrature transition (-1, 0 or +1). Returns the whole number of
 * detents completed since the last call, consuming those substeps. */
int32_t joshu_encoder_feed(joshu_encoder_state_t *state, int8_t transition);

void joshu_button_state_init(joshu_button_state_t *state);

/* Debounced by the caller. Emits a short press on release and one long press
 * while held. Double-click remains deliberately unimplemented until the
 * owner confirms dial mapping (Q007). */
joshu_button_event_t joshu_button_update(joshu_button_state_t *state, bool level_pressed,
                                         uint32_t now_ms, uint32_t long_press_ms);

#ifdef __cplusplus
}
#endif
