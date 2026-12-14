#include "apps_internal.h"
#include "joshu_apps.h"

#include <stdio.h>
#include <string.h>

#include "joshu_events.h"
#include "joshu_ui.h"
#include "joshu_ui_draw.h"

#define ASSISTANT_TEXT_MAX 384

static char s_status[48] = "Say \"josh\" to start";
static char s_response[ASSISTANT_TEXT_MAX];
static size_t s_length;

void joshu_assistant_app_set_status(const char *status)
{
    if (status != NULL) {
        snprintf(s_status, sizeof(s_status), "%s", status);
    }
}

void joshu_assistant_app_append_text(const char *text)
{
    if (text == NULL) {
        return;
    }
    size_t len = strlen(text);
    if (s_length + len >= sizeof(s_response)) {
        len = sizeof(s_response) - s_length - 1;
    }
    memcpy(&s_response[s_length], text, len);
    s_length += len;
    s_response[s_length] = '\0';
}

void joshu_assistant_app_reset(void)
{
    s_response[0] = '\0';
    s_length = 0;
}

static void assistant_event(int32_t event_id, void *event_data)
{
    switch (event_id) {
    case JOSHU_EVT_WAKE_WORD_DETECTED:
        joshu_assistant_app_reset();
        joshu_assistant_app_set_status("Listening...");
        break;
    case JOSHU_EVT_VAD_SPEECH_STARTED:
        joshu_assistant_app_set_status("Listening...");
        break;
    case JOSHU_EVT_TRANSCRIPT_FINAL: {
        const joshu_ai_text_event_t *text = event_data;
        if (text != NULL) {
            joshu_assistant_app_set_status("Thinking...");
        }
        break;
    }
    case JOSHU_EVT_AI_STREAM_STARTED:
        joshu_assistant_app_reset();
        joshu_assistant_app_set_status("Responding...");
        break;
    case JOSHU_EVT_AI_TEXT_CHUNK: {
        const joshu_ai_text_event_t *text = event_data;
        if (text != NULL) {
            joshu_assistant_app_append_text(text->text);
        }
        break;
    }
    case JOSHU_EVT_AI_STREAM_FINISHED:
        joshu_assistant_app_set_status("Done");
        break;
    case JOSHU_EVT_TTS_PLAYBACK_STARTED:
        joshu_assistant_app_set_status("Speaking...");
        break;
    case JOSHU_EVT_TTS_PLAYBACK_FINISHED:
        joshu_assistant_app_set_status("Ready");
        break;
    case JOSHU_EVT_CLOUD_ERROR:
        joshu_assistant_app_set_status("Offline or service error");
        break;
    default:
        break;
    }
}

static void draw_wrapped(const char *text, int x, int y, int max_chars, int max_lines,
                         uint16_t color)
{
    size_t length = strlen(text);
    size_t offset = 0;
    for (int line = 0; line < max_lines && offset < length; ++line) {
        size_t take = length - offset;
        if (take > (size_t)max_chars) {
            take = (size_t)max_chars;
            while (take > 0 && text[offset + take] != ' ') {
                --take;
            }
            if (take == 0) {
                take = (size_t)max_chars;
            }
        }
        char buffer[72];
        if (take >= sizeof(buffer)) {
            take = sizeof(buffer) - 1;
        }
        memcpy(buffer, text + offset, take);
        buffer[take] = '\0';
        joshu_ui_draw_text(x, y + line * 13, buffer, color, 1);
        offset += take;
        while (text[offset] == ' ') {
            ++offset;
        }
    }
}

static void assistant_build_view(void *parent)
{
    (void)parent;
    joshu_ui_draw_text(24, 60, "Status", joshu_ui_color_muted(), 1);
    joshu_ui_draw_text(24, 74, s_status, joshu_ui_color_accent(), 2);

    joshu_ui_draw_hline(20, 104, joshu_ui_width() - 40, joshu_ui_color_panel());

    if (s_length == 0) {
        joshu_ui_draw_text(24, 122, "No response yet.", joshu_ui_color_muted(), 1);
        joshu_ui_draw_text(24, 138, "Conversation context is session-only and is",
                           joshu_ui_color_muted(), 1);
        joshu_ui_draw_text(24, 152, "never written to storage.",
                           joshu_ui_color_muted(), 1);
    } else {
        draw_wrapped(s_response, 24, 122, 64, 9, joshu_ui_color_fg());
    }
}

const joshu_app_t joshu_app_assistant = {
    .id = "assistant",
    .display_name = "AI Assistant",
    .on_event = assistant_event,
    .build_view = assistant_build_view,
};
