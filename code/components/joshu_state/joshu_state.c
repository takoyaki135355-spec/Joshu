#include "joshu_state.h"

#include <stddef.h>

void joshu_state_init(joshu_state_t *state)
{
    if (state == NULL) {
        return;
    }
    state->system = JOSHU_SYS_BOOTING;
    state->ui = JOSHU_UI_HOME;
    state->character = JOSHU_CHAR_STARTUP;
}

bool joshu_state_system_transition_allowed(joshu_system_state_t from, joshu_system_state_t to)
{
    if (from == to) {
        return true;
    }
    switch (from) {
    case JOSHU_SYS_BOOTING:
        return to == JOSHU_SYS_PROVISIONING || to == JOSHU_SYS_CONNECTING ||
               to == JOSHU_SYS_READY || to == JOSHU_SYS_DEGRADED || to == JOSHU_SYS_ERROR;
    case JOSHU_SYS_PROVISIONING:
        return to == JOSHU_SYS_CONNECTING || to == JOSHU_SYS_READY ||
               to == JOSHU_SYS_DEGRADED || to == JOSHU_SYS_ERROR;
    case JOSHU_SYS_CONNECTING:
        return to == JOSHU_SYS_READY || to == JOSHU_SYS_DEGRADED || to == JOSHU_SYS_ERROR;
    case JOSHU_SYS_READY:
        return to == JOSHU_SYS_DEGRADED || to == JOSHU_SYS_CONNECTING || to == JOSHU_SYS_ERROR;
    case JOSHU_SYS_DEGRADED:
        return to == JOSHU_SYS_READY || to == JOSHU_SYS_CONNECTING || to == JOSHU_SYS_ERROR;
    case JOSHU_SYS_ERROR:
        /* Recovery is an explicit restart from the diagnostics screen. */
        return to == JOSHU_SYS_BOOTING;
    default:
        return false;
    }
}

bool joshu_state_ui_transition_allowed(joshu_ui_state_t from, joshu_ui_state_t to)
{
    if (from == to) {
        return true;
    }
    switch (from) {
    case JOSHU_UI_HOME:
        return to == JOSHU_UI_APP || to == JOSHU_UI_SETTINGS ||
               to == JOSHU_UI_NOTIFICATION || to == JOSHU_UI_DIAGNOSTICS;
    case JOSHU_UI_APP:
        /* Apps return home; settings changes are opened from home so they
         * never silently discard active app state. */
        return to == JOSHU_UI_HOME;
    case JOSHU_UI_SETTINGS:
        return to == JOSHU_UI_HOME;
    case JOSHU_UI_NOTIFICATION:
        return to == JOSHU_UI_HOME;
    case JOSHU_UI_DIAGNOSTICS:
        return to == JOSHU_UI_HOME;
    default:
        return false;
    }
}

bool joshu_state_character_transition_allowed(joshu_char_state_t from, joshu_char_state_t to)
{
    if (from == to) {
        return true;
    }
    switch (from) {
    case JOSHU_CHAR_STARTUP:
        return to == JOSHU_CHAR_IDLE || to == JOSHU_CHAR_PRIVACY || to == JOSHU_CHAR_CONFUSED;
    case JOSHU_CHAR_IDLE:
        return to == JOSHU_CHAR_SLEEP || to == JOSHU_CHAR_WAKE || to == JOSHU_CHAR_LISTENING ||
               to == JOSHU_CHAR_THINKING || to == JOSHU_CHAR_CONFUSED ||
               to == JOSHU_CHAR_PRIVACY || to == JOSHU_CHAR_SPEAKING;
    case JOSHU_CHAR_SLEEP:
        return to == JOSHU_CHAR_WAKE || to == JOSHU_CHAR_IDLE ||
               to == JOSHU_CHAR_PRIVACY || to == JOSHU_CHAR_CONFUSED;
    case JOSHU_CHAR_WAKE:
        return to == JOSHU_CHAR_LISTENING || to == JOSHU_CHAR_IDLE ||
               to == JOSHU_CHAR_THINKING || to == JOSHU_CHAR_CONFUSED ||
               to == JOSHU_CHAR_PRIVACY;
    case JOSHU_CHAR_LISTENING:
        return to == JOSHU_CHAR_THINKING || to == JOSHU_CHAR_IDLE ||
               to == JOSHU_CHAR_CONFUSED || to == JOSHU_CHAR_PRIVACY;
    case JOSHU_CHAR_THINKING:
        return to == JOSHU_CHAR_SPEAKING || to == JOSHU_CHAR_IDLE ||
               to == JOSHU_CHAR_LISTENING || to == JOSHU_CHAR_CONFUSED ||
               to == JOSHU_CHAR_PRIVACY;
    case JOSHU_CHAR_CONFUSED:
        return to == JOSHU_CHAR_IDLE || to == JOSHU_CHAR_LISTENING ||
               to == JOSHU_CHAR_SLEEP || to == JOSHU_CHAR_PRIVACY;
    case JOSHU_CHAR_PRIVACY:
        return to == JOSHU_CHAR_IDLE || to == JOSHU_CHAR_SLEEP ||
               to == JOSHU_CHAR_STARTUP;
    case JOSHU_CHAR_SPEAKING:
        return to == JOSHU_CHAR_LISTENING || to == JOSHU_CHAR_IDLE ||
               to == JOSHU_CHAR_CONFUSED || to == JOSHU_CHAR_PRIVACY;
    default:
        return false;
    }
}

esp_err_t joshu_state_set_system(joshu_state_t *state, joshu_system_state_t to)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_state_system_transition_allowed(state->system, to)) {
        return ESP_ERR_INVALID_STATE;
    }
    state->system = to;
    return ESP_OK;
}

esp_err_t joshu_state_set_ui(joshu_state_t *state, joshu_ui_state_t to)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_state_ui_transition_allowed(state->ui, to)) {
        return ESP_ERR_INVALID_STATE;
    }
    state->ui = to;
    return ESP_OK;
}

esp_err_t joshu_state_set_character(joshu_state_t *state, joshu_char_state_t to)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_state_character_transition_allowed(state->character, to)) {
        return ESP_ERR_INVALID_STATE;
    }
    state->character = to;
    return ESP_OK;
}

const char *joshu_system_state_name(joshu_system_state_t state)
{
    switch (state) {
    case JOSHU_SYS_BOOTING: return "booting";
    case JOSHU_SYS_PROVISIONING: return "provisioning";
    case JOSHU_SYS_CONNECTING: return "connecting";
    case JOSHU_SYS_READY: return "ready";
    case JOSHU_SYS_DEGRADED: return "degraded";
    case JOSHU_SYS_ERROR: return "error";
    default: return "unknown";
    }
}

const char *joshu_ui_state_name(joshu_ui_state_t state)
{
    switch (state) {
    case JOSHU_UI_HOME: return "home";
    case JOSHU_UI_APP: return "app";
    case JOSHU_UI_SETTINGS: return "settings";
    case JOSHU_UI_NOTIFICATION: return "notification";
    case JOSHU_UI_DIAGNOSTICS: return "diagnostics";
    default: return "unknown";
    }
}

const char *joshu_character_state_name(joshu_char_state_t state)
{
    switch (state) {
    case JOSHU_CHAR_STARTUP: return "startup";
    case JOSHU_CHAR_IDLE: return "idle";
    case JOSHU_CHAR_SLEEP: return "sleep";
    case JOSHU_CHAR_WAKE: return "wake";
    case JOSHU_CHAR_LISTENING: return "listening";
    case JOSHU_CHAR_THINKING: return "thinking";
    case JOSHU_CHAR_CONFUSED: return "confused";
    case JOSHU_CHAR_PRIVACY: return "privacy";
    case JOSHU_CHAR_SPEAKING: return "speaking";
    default: return "unknown";
    }
}
