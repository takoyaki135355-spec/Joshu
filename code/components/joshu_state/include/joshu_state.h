#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Three independent state domains. Never collapse these into one enum. */

typedef enum {
    JOSHU_SYS_BOOTING = 0,
    JOSHU_SYS_PROVISIONING,
    JOSHU_SYS_CONNECTING,
    JOSHU_SYS_READY,
    JOSHU_SYS_DEGRADED,
    JOSHU_SYS_ERROR,
} joshu_system_state_t;

typedef enum {
    JOSHU_UI_HOME = 0,
    JOSHU_UI_APP,
    JOSHU_UI_SETTINGS,
    JOSHU_UI_NOTIFICATION,
    JOSHU_UI_DIAGNOSTICS,
} joshu_ui_state_t;

typedef enum {
    JOSHU_CHAR_STARTUP = 0,
    JOSHU_CHAR_IDLE,
    JOSHU_CHAR_SLEEP,
    JOSHU_CHAR_WAKE,
    JOSHU_CHAR_LISTENING,
    JOSHU_CHAR_THINKING,
    JOSHU_CHAR_CONFUSED,
    JOSHU_CHAR_PRIVACY,
    JOSHU_CHAR_SPEAKING,
} joshu_char_state_t;

typedef struct {
    joshu_system_state_t system;
    joshu_ui_state_t ui;
    joshu_char_state_t character;
} joshu_state_t;

/* Pure transition rules. Kept free of ESP-IDF calls so they are unit-tested
 * on the host. */
void joshu_state_init(joshu_state_t *state);

bool joshu_state_system_transition_allowed(joshu_system_state_t from, joshu_system_state_t to);
bool joshu_state_ui_transition_allowed(joshu_ui_state_t from, joshu_ui_state_t to);
bool joshu_state_character_transition_allowed(joshu_char_state_t from, joshu_char_state_t to);

/* Apply a transition. Returns ESP_ERR_INVALID_STATE for a disallowed move. */
esp_err_t joshu_state_set_system(joshu_state_t *state, joshu_system_state_t to);
esp_err_t joshu_state_set_ui(joshu_state_t *state, joshu_ui_state_t to);
esp_err_t joshu_state_set_character(joshu_state_t *state, joshu_char_state_t to);

const char *joshu_system_state_name(joshu_system_state_t state);
const char *joshu_ui_state_name(joshu_ui_state_t state);
const char *joshu_character_state_name(joshu_char_state_t state);

#ifdef __cplusplus
}
#endif
