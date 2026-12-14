#include "joshu_character.h"

const char *joshu_character_animation_name(joshu_char_state_t state)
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
    default: return "idle";
    }
}
