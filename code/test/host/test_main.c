#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "joshu/version.h"

#include "joshu_audio_convert.h"
#include "joshu_character.h"
#include "joshu_cloud_protocol.h"
#include "joshu_groq_codec.h"
#include "joshu_input_math.h"
#include "joshu_notifications.h"
#include "joshu_settings.h"
#include "joshu_state.h"
#include "joshu_ui_navigation.h"

static int s_failures;
static int s_checks;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        ++s_checks;                                                                    \
        if (!(cond)) {                                                                 \
            ++s_failures;                                                              \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                              \
    } while (0)

static void test_state_machine(void)
{
    joshu_state_t state;
    joshu_state_init(&state);
    CHECK(state.system == JOSHU_SYS_BOOTING);
    CHECK(state.character == JOSHU_CHAR_STARTUP);

    CHECK(joshu_state_set_system(&state, JOSHU_SYS_CONNECTING) == ESP_OK);
    CHECK(joshu_state_set_system(&state, JOSHU_SYS_READY) == ESP_OK);
    CHECK(joshu_state_set_system(&state, JOSHU_SYS_BOOTING) == ESP_ERR_INVALID_STATE);

    CHECK(joshu_state_set_character(&state, JOSHU_CHAR_IDLE) == ESP_OK);
    CHECK(joshu_state_set_character(&state, JOSHU_CHAR_SLEEP) == ESP_OK);
    CHECK(joshu_state_set_character(&state, JOSHU_CHAR_WAKE) == ESP_OK);
    CHECK(joshu_state_set_character(&state, JOSHU_CHAR_LISTENING) == ESP_OK);
    CHECK(joshu_state_set_character(&state, JOSHU_CHAR_STARTUP) == ESP_ERR_INVALID_STATE);

    CHECK(joshu_state_set_ui(&state, JOSHU_UI_APP) == ESP_OK);
    CHECK(joshu_state_set_ui(&state, JOSHU_UI_SETTINGS) == ESP_ERR_INVALID_STATE);
    CHECK(joshu_state_set_ui(&state, JOSHU_UI_HOME) == ESP_OK);

    CHECK(strcmp(joshu_character_state_name(JOSHU_CHAR_PRIVACY), "privacy") == 0);
    CHECK(strcmp(joshu_character_animation_name(JOSHU_CHAR_PRIVACY), "privacy") == 0);
    CHECK(strcmp(joshu_character_animation_name(JOSHU_CHAR_IDLE), "privacy") != 0);
    CHECK(strcmp(joshu_character_animation_name(JOSHU_CHAR_STARTUP), "privacy") != 0);
    CHECK(strcmp(joshu_character_animation_name(JOSHU_CHAR_SPEAKING), "privacy") != 0);
}

static void test_notification_queue(void)
{
    joshu_notification_queue_t queue;
    joshu_notification_queue_init(&queue);
    CHECK(queue.next_id == 1);

    joshu_notification_t low = {.priority = 1, .title = "low"};
    joshu_notification_t high = {.priority = 9, .title = "high"};
    CHECK(joshu_notification_queue_push(&queue, &low) == ESP_OK);
    CHECK(low.id == 1);
    CHECK(joshu_notification_queue_push(&queue, &high) == ESP_OK);
    CHECK(joshu_notification_queue_pending(&queue) == 2);

    joshu_notification_t out[2];
    CHECK(joshu_notification_queue_peek(&queue, out, 2) == 2);
    CHECK(strcmp(out[0].title, "high") == 0);

    CHECK(joshu_notification_queue_dismiss(&queue, 1) == ESP_OK);
    CHECK(joshu_notification_queue_pending(&queue) == 1);
    CHECK(joshu_notification_queue_dismiss(&queue, 99) == ESP_ERR_NOT_FOUND);
    CHECK(joshu_notification_should_present(false, false));
    CHECK(!joshu_notification_should_present(true, false));
    CHECK(!joshu_notification_should_present(false, true));
}

static void test_settings(void)
{
    joshu_settings_t settings;
    joshu_settings_defaults(&settings);
    CHECK(settings.config_version == JOSHU_CONFIG_VERSION);
    CHECK(settings.brightness_day_percent >= 5);

    CHECK(!joshu_settings_validate(&settings));

    settings.brightness_day_percent = 1;
    settings.volume_percent = 200;
    settings.return_home_timeout_ms = 1;
    CHECK(joshu_settings_validate(&settings));
    CHECK(settings.brightness_day_percent == 5);
    CHECK(settings.volume_percent == 100);
    CHECK(settings.return_home_timeout_ms == 5000);

    settings.quiet_hours_enabled = true;
    settings.quiet_start_hour = 22;
    settings.quiet_end_hour = 7;
    CHECK(joshu_settings_quiet_hours_active(&settings, 23));
    CHECK(joshu_settings_quiet_hours_active(&settings, 3));
    CHECK(!joshu_settings_quiet_hours_active(&settings, 12));

    settings.brightness_override_enabled = true;
    settings.brightness_override_percent = 42;
    CHECK(joshu_settings_brightness_for_hour(&settings, 12) == 42);

    settings.config_version = JOSHU_CONFIG_VERSION + 1;
    CHECK(joshu_settings_migrate(&settings, settings.config_version) ==
          ESP_ERR_INVALID_VERSION);
}

static void test_encoder(void)
{
    joshu_encoder_state_t encoder;
    joshu_encoder_state_init(&encoder, 2);
    CHECK(joshu_encoder_feed(&encoder, 1) == 0);
    CHECK(joshu_encoder_feed(&encoder, 1) == 1);
    CHECK(joshu_encoder_feed(&encoder, -1) == 0);
    CHECK(joshu_encoder_feed(&encoder, -1) == -1);

    joshu_button_state_t button;
    joshu_button_state_init(&button);
    CHECK(joshu_button_update(&button, true, 100, 800) == JOSHU_BTN_NONE);
    CHECK(joshu_button_update(&button, true, 900, 800) == JOSHU_BTN_LONG_PRESS);
    CHECK(joshu_button_update(&button, true, 1200, 800) == JOSHU_BTN_NONE);
    CHECK(joshu_button_update(&button, false, 1300, 800) == JOSHU_BTN_NONE);
}

static void test_audio_convert(void)
{
    const int16_t mono[3] = {1000, -1000, 32767};
    int16_t stereo[6] = {0};
    joshu_audio_mono_to_stereo_scaled(mono, 3, stereo, 50);
    CHECK(stereo[0] == 500 && stereo[1] == 500);
    CHECK(stereo[2] == -500 && stereo[3] == -500);
    CHECK(stereo[4] == 16383 && stereo[5] == 16383);

    const int16_t block[4] = {100, -100, 200, -200};
    CHECK(joshu_audio_mean_amplitude(block, 4) == 150.0f);
}

static void test_navigation(void)
{
    CHECK(joshu_ui_nav_step(0, 5, 1) == 1);
    CHECK(joshu_ui_nav_step(4, 5, 1) == 0);
    CHECK(joshu_ui_nav_step(0, 5, -1) == 4);
    CHECK(joshu_ui_nav_step(3, 0, 1) == 0);
}

static void test_character_manifest(void)
{
    const char *valid =
        "{\"version\":1,\"canvas\":{\"width\":240,\"height\":240},"
        "\"pixel_format\":\"rgb565\","
        "\"animations\":{"
        "\"idle\":{\"path\":\"idle\",\"frames\":2,\"fps\":4,\"loop\":true},"
        "\"thinking\":{\"path\":\"thinking\",\"frames\":1,\"fps\":1,\"loop\":true}}}";

    joshu_character_manifest_t manifest;
    CHECK(joshu_character_manifest_parse(valid, strlen(valid), &manifest) == ESP_OK);
    CHECK(manifest.animation_count == 2);
    const joshu_character_animation_t *idle = joshu_character_manifest_find(&manifest, "idle");
    CHECK(idle != NULL && idle->frames == 2 && idle->loop);

    const char *bad_format =
        "{\"version\":1,\"canvas\":{\"width\":240,\"height\":240},"
        "\"pixel_format\":\"png\",\"animations\":{}}";
    CHECK(joshu_character_manifest_parse(bad_format, strlen(bad_format), &manifest) != ESP_OK);

    const char *traversal =
        "{\"version\":1,\"canvas\":{\"width\":240,\"height\":240},"
        "\"pixel_format\":\"rgb565\","
        "\"animations\":{\"idle\":{\"path\":\"../secret\",\"frames\":1,"
        "\"fps\":1,\"loop\":true}}}";
    CHECK(joshu_character_manifest_parse(traversal, strlen(traversal), &manifest) != ESP_OK);
}

static void test_cloud_protocol(void)
{
    const char *json =
        "{\"type\":\"transcript.final\",\"request_id\":\"req-1\","
        "\"text\":\"turn on the light\"}";
    joshu_cloud_message_t message;
    CHECK(joshu_cloud_protocol_parse(json, strlen(json), &message) == ESP_OK);
    CHECK(message.type == JOSHU_CLOUD_MSG_TRANSCRIPT_FINAL);
    CHECK(strcmp(message.request_id, "req-1") == 0);
    CHECK(strcmp(message.text, "turn on the light") == 0);

    char frame[256];
    CHECK(joshu_cloud_protocol_build_voice_start(frame, sizeof(frame), "req-1", "dev-1") ==
          ESP_OK);
    CHECK(strstr(frame, "\"voice.start\"") != NULL);
    CHECK(joshu_cloud_protocol_build_voice_start(frame, 8, "req-1", "dev-1") ==
          ESP_ERR_INVALID_SIZE);

    CHECK(joshu_cloud_protocol_parse("{", 1, &message) == ESP_ERR_INVALID_ARG);
}

static void test_groq_wav_and_resample(void)
{
    int16_t pcm[4] = {100, -200, 300, -400};
    uint8_t wav[44 + sizeof(pcm)];
    CHECK(joshu_groq_wav_header(wav, sizeof(wav), 16000, 1, 16, sizeof(pcm)) == ESP_OK);
    CHECK(memcmp(wav, "RIFF", 4) == 0);
    memcpy(wav + 44, pcm, sizeof(pcm));
    CHECK(joshu_groq_wav_header(wav, 43, 16000, 1, 16, sizeof(pcm)) == ESP_ERR_INVALID_ARG);

    joshu_groq_wav_info_t info;
    CHECK(joshu_groq_wav_parse(wav, sizeof(wav), &info) == ESP_OK);
    CHECK(info.sample_rate == 16000);
    CHECK(info.channels == 1);
    CHECK(info.bits_per_sample == 16);
    CHECK(info.data_offset == 44);
    CHECK(info.data_length == sizeof(pcm));

    int16_t decoded[8];
    size_t decoded_count = 0;
    CHECK(joshu_groq_wav_decode_16k(wav, sizeof(wav), decoded, 8, &decoded_count) == ESP_OK);
    CHECK(decoded_count == 4);
    CHECK(decoded[0] == 100 && decoded[1] == -200 && decoded[2] == 300 &&
          decoded[3] == -400);

    /* 24 kHz stereo -> 16 kHz mono. */
    const size_t frames = 240;
    const size_t stereo_bytes = frames * 2 * 2;
    uint8_t stereo_wav[44 + stereo_bytes];
    CHECK(joshu_groq_wav_header(stereo_wav, sizeof(stereo_wav), 24000, 2, 16,
                                (uint32_t)stereo_bytes) == ESP_OK);
    for (size_t i = 0; i < frames; ++i) {
        int16_t left = 1000;
        int16_t right = 3000;
        memcpy(stereo_wav + 44 + i * 4, &left, 2);
        memcpy(stereo_wav + 44 + i * 4 + 2, &right, 2);
    }
    CHECK(joshu_groq_wav_decode_16k(stereo_wav, sizeof(stereo_wav), decoded, 8,
                                    &decoded_count) == ESP_ERR_INVALID_SIZE);
    int16_t decoded_big[200];
    CHECK(joshu_groq_wav_decode_16k(stereo_wav, sizeof(stereo_wav), decoded_big,
                                    sizeof(decoded_big) / sizeof(decoded_big[0]),
                                    &decoded_count) == ESP_OK);
    CHECK(decoded_count == 160);
    CHECK(decoded_big[0] >= 1998 && decoded_big[0] <= 2002);

    int16_t mono_in[2400];
    int16_t mono_out[2000];
    for (size_t i = 0; i < 2400; ++i) {
        mono_in[i] = (int16_t)(i - 1200);
    }
    size_t produced = joshu_groq_resample_mono(mono_in, 2400, 24000, mono_out, 2000, 16000);
    CHECK(produced == 1600);
    CHECK(mono_out[0] == mono_in[0]);

    CHECK(joshu_groq_wav_parse((const uint8_t *)"not a wav", 9, &info) != ESP_OK);
}

static void test_groq_codec(void)
{
    char out[64];
    const char *json = "{\"text\":\"Hello \\\"Joshu\\\"\\n\\u0041\"}";
    CHECK(joshu_groq_json_string(json, strlen(json), "text", out, sizeof(out)) == ESP_OK);
    CHECK(strcmp(out, "Hello \"Joshu\"\nA") == 0);
    CHECK(joshu_groq_json_string(json, strlen(json), "missing", out, sizeof(out)) ==
          ESP_ERR_NOT_FOUND);
    CHECK(joshu_groq_json_string("{\"text\":\"truncate me\"}", 21, "text", out, 6) ==
          ESP_OK);
    CHECK(strcmp(out, "trunc") == 0);

    const char *line = "data: {\"choices\":[]}\r\n";
    CHECK(joshu_groq_sse_line(line, strlen(line), out, sizeof(out)) == JOSHU_GROQ_SSE_DATA);
    CHECK(strcmp(out, "{\"choices\":[]}") == 0);
    const char *done = "data: [DONE]\r\n";
    CHECK(joshu_groq_sse_line(done, strlen(done), out, sizeof(out)) == JOSHU_GROQ_SSE_DONE);
    const char *comment = ": keep-alive\n";
    CHECK(joshu_groq_sse_line(comment, strlen(comment), out, sizeof(out)) ==
          JOSHU_GROQ_SSE_IGNORE);
    const char *event = "event: message\n";
    CHECK(joshu_groq_sse_line(event, strlen(event), out, sizeof(out)) ==
          JOSHU_GROQ_SSE_IGNORE);

    uint8_t wav[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t body[1024];
    size_t body_len = 0;
    CHECK(joshu_groq_build_transcription_body("BOUND", wav, sizeof(wav),
                                              "whisper-large-v3-turbo", body,
                                              sizeof(body) - 1, &body_len) == ESP_OK);
    body[body_len] = '\0';
    CHECK(strstr((char *)body, "name=\"model\"") != NULL);
    CHECK(strstr((char *)body, "whisper-large-v3-turbo") != NULL);
    CHECK(strstr((char *)body, "name=\"temperature\"") != NULL);
    CHECK(strstr((char *)body, "name=\"response_format\"") != NULL);
    CHECK(strstr((char *)body, "verbose_json") != NULL);
    CHECK(strstr((char *)body, "filename=\"audio.wav\"") != NULL);
    CHECK(memcmp(body + body_len - strlen("--BOUND--\r\n"), "--BOUND--\r\n",
                 strlen("--BOUND--\r\n")) == 0);
    CHECK(joshu_groq_build_transcription_body("BOUND", wav, sizeof(wav),
                                              "whisper-large-v3-turbo", body, 16,
                                              &body_len) == ESP_ERR_INVALID_SIZE);
    CHECK(body_len == 0);
}

int main(void)
{
    test_state_machine();
    test_notification_queue();
    test_settings();
    test_encoder();
    test_audio_convert();
    test_navigation();
    test_character_manifest();
    test_cloud_protocol();
    test_groq_wav_and_resample();
    test_groq_codec();

    printf("%d checks, %d failures\n", s_checks, s_failures);
    return s_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
