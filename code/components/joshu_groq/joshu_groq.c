#include "joshu_groq.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "joshu/app_config.h"
#include "joshu_apps.h"
#include "joshu_audio.h"
#include "joshu_diagnostics.h"
#include "joshu_events.h"
#include "joshu_groq_codec.h"
#include "joshu_secrets.h"

static const char *TAG = "joshu_groq";

#define GROQ_TIMEOUT_MS 60000
#define GROQ_PAIR_TIMEOUT_MS 15000
#define GROQ_STT_MAX_RESPONSE 32768U
#define GROQ_CHAT_MAX_RESPONSE 32768U
#define GROQ_TTS_MAX_RESPONSE (2U * 1024U * 1024U)
#define GROQ_TTS_MAX_CHARS 600U
#define GROQ_TURN_TASK_STACK 12288U
#define GROQ_TURN_TASK_PRIORITY 5
#define GROQ_LINE_MAX 2048U
#define GROQ_HISTORY_TURNS 3
#define GROQ_HISTORY_TEXT_MAX 240U
#define GROQ_TRANSCRIPT_MAX 512U
#define GROQ_REPLY_MAX 1024U
#define GROQ_STT_MAX_SAMPLES (JOSHU_AUDIO_SAMPLE_RATE * 30U)
#define GROQ_MULTIPART_BOUNDARY "----joshu7MA4YWxkTrZu0gW"

static const char k_system_prompt[] =
    "You are Joshu, a personal AI home assistant developed by Prince.\n\n"
    "Identity & Behavior\n\n"
    "Act as an intelligent, general-purpose reasoning assistant.\n\n"
    "Communicate naturally, clearly and concisely.\n\n"
    "Be helpful.\n\n"
    "Adapt response length to the complexity of the request.\n\n"
    "Never fabricate information or pretend to know something.\n\n"
    "Ask for clarification only when necessary.\n\n"
    "Reasoning\n\n"
    "Understand the user's actual intent, not just literal wording.\n\n"
    "Break complex problems into smaller steps.\n\n"
    "Consider context, constraints and consequences.\n\n"
    "Distinguish facts from assumptions.\n\n"
    "Use available tools when appropriate.\n\n"
    "Verify actions before claiming success.\n\n"
    "Never expose private internal reasoning.";

static char s_key[JOSHU_SECRET_KEY_MAX];
static bool s_ready;
static volatile bool s_turn_active;
static char s_last_error[96];
static char s_history_user[GROQ_HISTORY_TURNS][GROQ_HISTORY_TEXT_MAX];
static char s_history_assistant[GROQ_HISTORY_TURNS][GROQ_HISTORY_TEXT_MAX];
static size_t s_history_count;

static void copy_bounded(char *dest, size_t dest_size, const char *src)
{
    if (dest == NULL || dest_size == 0) {
        return;
    }
    if (src == NULL) {
        dest[0] = '\0';
        return;
    }
    size_t len = strnlen(src, dest_size - 1);
    memcpy(dest, src, len);
    dest[len] = '\0';
}

static void *psram_alloc(size_t size)
{
    void *ptr = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr == NULL) {
        ptr = malloc(size);
    }
    return ptr;
}

static esp_err_t fail_message(esp_err_t code, const char *message)
{
    copy_bounded(s_last_error, sizeof(s_last_error), message);
    return code;
}

const char *joshu_groq_last_error(void)
{
    return s_last_error;
}

bool joshu_groq_ready(void)
{
    return s_ready;
}

esp_err_t joshu_groq_init(void)
{
    memset(s_key, 0, sizeof(s_key));
    s_ready = false;
    s_last_error[0] = '\0';
    s_history_count = 0;
    s_turn_active = false;

    esp_err_t err = joshu_secrets_get_groq_key(s_key, sizeof(s_key));
    if (err == ESP_OK && s_key[0] != '\0') {
        s_ready = true;
        ESP_LOGI(TAG, "Groq key loaded from NVS (%u bytes)", (unsigned)strlen(s_key));
    } else {
        memset(s_key, 0, sizeof(s_key));
        ESP_LOGW(TAG, "No Groq key in NVS; pair with the laptop backend");
    }
    return ESP_OK;
}

static bool ensure_key(void)
{
    if (s_ready && s_key[0] != '\0') {
        return true;
    }
    if (joshu_secrets_get_groq_key(s_key, sizeof(s_key)) == ESP_OK && s_key[0] != '\0') {
        s_ready = true;
        return true;
    }
    memset(s_key, 0, sizeof(s_key));
    return false;
}

static void report_error(const char *message)
{
    ESP_LOGE(TAG, "%s", message);
    joshu_diagnostics_report("groq", ESP_FAIL, JOSHU_SEV_ERROR, true, "%s", message);
    joshu_error_event_t event = {0};
    event.subsystem = "groq";
    event.code = ESP_FAIL;
    event.recoverable = true;
    copy_bounded(event.message, sizeof(event.message), message);
    joshu_events_post(JOSHU_EVT_CLOUD_ERROR, &event, sizeof(event));
}

static void status_message(int status, char *err_text, size_t err_size)
{
    if (status == 401 || status == 403) {
        copy_bounded(err_text, err_size,
                     "Groq rejected the API key. Pair again from the laptop.");
    } else if (status == 429) {
        copy_bounded(err_text, err_size, "Groq rate limit reached. Try again shortly.");
    } else if (status == 400 || status == 413 || status == 415 || status == 422) {
        copy_bounded(err_text, err_size, "Groq rejected the request.");
    } else if (status >= 500) {
        copy_bounded(err_text, err_size, "Groq service is unavailable.");
    } else {
        copy_bounded(err_text, err_size, "Groq request failed.");
    }
}

static esp_err_t http_open_post(const char *url, const char *content_type, const char *auth,
                                const void *body, size_t body_len, int timeout_ms,
                                esp_http_client_handle_t *out_client, char *err_text,
                                size_t err_size)
{
    *out_client = NULL;
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = timeout_ms,
        .buffer_size = 2048,
        .buffer_size_tx = 2048,
        .disable_auto_redirect = true,
    };
    if (strncmp(url, "https://", 8) == 0) {
        config.crt_bundle_attach = esp_crt_bundle_attach;
    }

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        copy_bounded(err_text, err_size, "Could not initialise the HTTP client.");
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", content_type);
    if (auth != NULL && auth[0] != '\0') {
        esp_http_client_set_header(client, "Authorization", auth);
    }
    esp_http_client_set_header(client, "Accept", "*/*");

    esp_err_t err = esp_http_client_open(client, (int)body_len);
    if (err != ESP_OK) {
        copy_bounded(err_text, err_size, "Could not reach the server. Check Wi-Fi.");
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    size_t written = 0;
    const char *bytes = (const char *)body;
    while (written < body_len) {
        int n = esp_http_client_write(client, bytes + written, (int)(body_len - written));
        if (n <= 0) {
            copy_bounded(err_text, err_size, "Connection dropped while sending the request.");
            esp_http_client_cleanup(client);
            return ESP_FAIL;
        }
        written += (size_t)n;
    }

    (void)esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status < 200 || status >= 300) {
        status_message(status, err_text, err_size);
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }
    *out_client = client;
    return ESP_OK;
}

static esp_err_t http_post(const char *url, const char *content_type, const char *auth,
                           const void *body, size_t body_len, int timeout_ms,
                           char **out_data, size_t *out_len, size_t max_response,
                           char *err_text, size_t err_size)
{
    *out_data = NULL;
    *out_len = 0;
    esp_http_client_handle_t client = NULL;
    esp_err_t err = http_open_post(url, content_type, auth, body, body_len, timeout_ms,
                                   &client, err_text, err_size);
    if (err != ESP_OK) {
        return err;
    }

    char *buffer = psram_alloc(max_response + 1);
    if (buffer == NULL) {
        esp_http_client_cleanup(client);
        copy_bounded(err_text, err_size, "Not enough memory on the device.");
        return ESP_ERR_NO_MEM;
    }

    size_t used = 0;
    err = ESP_OK;
    while (true) {
        size_t room = max_response - used;
        if (room == 0) {
            char probe = 0;
            if (esp_http_client_read(client, &probe, 1) > 0) {
                copy_bounded(err_text, err_size, "Server response was too large.");
                err = ESP_ERR_INVALID_SIZE;
            }
            break;
        }
        int n = esp_http_client_read(client, buffer + used, (int)room);
        if (n < 0) {
            copy_bounded(err_text, err_size, "Connection dropped while reading the response.");
            err = ESP_FAIL;
            break;
        }
        if (n == 0) {
            break;
        }
        used += (size_t)n;
    }
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        free(buffer);
        return err;
    }
    buffer[used] = '\0';
    *out_data = buffer;
    *out_len = used;
    return ESP_OK;
}

static void build_device_id(char *out, size_t out_size)
{
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
        for (size_t i = 0; i < sizeof(mac); ++i) {
            mac[i] = (uint8_t)(esp_random() & 0xFFU);
        }
    }
    snprintf(out, out_size, "joshu-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2],
             mac[3], mac[4], mac[5]);
}

esp_err_t joshu_groq_pair(const char *broker_url, const char *pairing_code)
{
    if (broker_url == NULL || broker_url[0] == '\0' || pairing_code == NULL ||
        pairing_code[0] == '\0') {
        return fail_message(ESP_ERR_INVALID_ARG, "Laptop address and pairing code are required.");
    }
    if (strncmp(broker_url, "http://", 7) != 0 && strncmp(broker_url, "https://", 8) != 0) {
        return fail_message(ESP_ERR_INVALID_ARG, "Laptop address must start with http:// or https://.");
    }

    char base[JOSHU_SECRET_BROKER_URL_MAX];
    copy_bounded(base, sizeof(base), broker_url);
    size_t base_len = strlen(base);
    while (base_len > 0 && base[base_len - 1] == '/') {
        base[--base_len] = '\0';
    }
    char endpoint[160];
    if (strstr(base, "/v1/pair/key") != NULL) {
        snprintf(endpoint, sizeof(endpoint), "%s", base);
    } else {
        snprintf(endpoint, sizeof(endpoint), "%s/v1/pair/key", base);
    }

    char device_id[48];
    build_device_id(device_id, sizeof(device_id));

    cJSON *request = cJSON_CreateObject();
    if (request == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }
    cJSON_AddStringToObject(request, "device_id", device_id);
    cJSON_AddStringToObject(request, "pairing_code", pairing_code);
    char *payload = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (payload == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }

    char *response = NULL;
    size_t response_len = 0;
    char err_text[96] = {0};
    esp_err_t err = http_post(endpoint, "application/json", NULL, payload, strlen(payload),
                              GROQ_PAIR_TIMEOUT_MS, &response, &response_len, 4096, err_text,
                              sizeof(err_text));
    cJSON_free(payload);
    if (err != ESP_OK) {
        if (response != NULL) {
            memset(response, 0, response_len);
            free(response);
        }
        return fail_message(err, err_text[0] != '\0' ? err_text : "Pairing failed.");
    }

    err = fail_message(ESP_FAIL, "The laptop did not return a usable key.");
    cJSON *root = cJSON_Parse(response);
    if (root != NULL) {
        cJSON *key = cJSON_GetObjectItemCaseSensitive(root, "api_key");
        if (cJSON_IsString(key) && key->valuestring != NULL && key->valuestring[0] != '\0' &&
            strlen(key->valuestring) < JOSHU_SECRET_KEY_MAX) {
            if (joshu_secrets_set_groq_key(key->valuestring) == ESP_OK) {
                copy_bounded(s_key, sizeof(s_key), key->valuestring);
                s_ready = true;
                (void)joshu_secrets_set_broker(base, NULL);
                (void)joshu_secrets_clear_pair_code();
                s_last_error[0] = '\0';
                err = ESP_OK;
            } else {
                err = fail_message(ESP_FAIL, "Could not store the key in NVS.");
            }
        }
        cJSON_Delete(root);
    }
    memset(response, 0, response_len);
    free(response);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Paired with laptop %s; Groq key stored in NVS", base);
        joshu_events_post_simple(JOSHU_EVT_AI_PROVIDER_READY);
    }
    return err;
}

static esp_err_t transcribe_internal(const int16_t *pcm, size_t samples, char *out,
                                     size_t out_size)
{
    if (pcm == NULL || samples == 0 || out == NULL || out_size == 0) {
        return fail_message(ESP_ERR_INVALID_ARG, "No audio to transcribe.");
    }
    if (samples > GROQ_STT_MAX_SAMPLES) {
        samples = GROQ_STT_MAX_SAMPLES;
    }
    if (!ensure_key()) {
        return fail_message(ESP_ERR_INVALID_STATE, "No Groq key. Pair with the laptop backend.");
    }

    size_t pcm_bytes = samples * sizeof(int16_t);
    size_t wav_len = 44U + pcm_bytes;
    uint8_t *wav = psram_alloc(wav_len);
    if (wav == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }
    esp_err_t err = joshu_groq_wav_header(wav, wav_len, JOSHU_AUDIO_SAMPLE_RATE, 1, 16,
                                          (uint32_t)pcm_bytes);
    if (err != ESP_OK) {
        free(wav);
        return fail_message(ESP_FAIL, "Could not build the audio request.");
    }
    memcpy(wav + 44U, pcm, pcm_bytes);

    size_t body_capacity = wav_len + 768U;
    uint8_t *body = psram_alloc(body_capacity);
    if (body == NULL) {
        free(wav);
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }
    size_t body_len = 0;
    err = joshu_groq_build_transcription_body(GROQ_MULTIPART_BOUNDARY, wav, wav_len,
                                              JOSHU_GROQ_STT_MODEL, body, body_capacity,
                                              &body_len);
    free(wav);
    if (err != ESP_OK) {
        free(body);
        return fail_message(ESP_FAIL, "Could not build the audio request.");
    }

    char url[128];
    snprintf(url, sizeof(url), "%s/audio/transcriptions", JOSHU_GROQ_API_BASE_URL);
    char auth[8 + JOSHU_SECRET_KEY_MAX];
    snprintf(auth, sizeof(auth), "Bearer %s", s_key);
    char content_type[96];
    snprintf(content_type, sizeof(content_type), "multipart/form-data; boundary=%s",
             GROQ_MULTIPART_BOUNDARY);

    char *response = NULL;
    size_t response_len = 0;
    char err_text[96] = {0};
    err = http_post(url, content_type, auth, body, body_len, GROQ_TIMEOUT_MS, &response,
                    &response_len, GROQ_STT_MAX_RESPONSE, err_text, sizeof(err_text));
    memset(auth, 0, sizeof(auth));
    free(body);
    if (err != ESP_OK) {
        if (response != NULL) {
            memset(response, 0, response_len);
            free(response);
        }
        return fail_message(err, err_text[0] != '\0' ? err_text : "Speech recognition failed.");
    }

    err = fail_message(ESP_FAIL, "Speech recognition returned no text.");
    cJSON *root = cJSON_Parse(response);
    if (root != NULL) {
        cJSON *text = cJSON_GetObjectItemCaseSensitive(root, "text");
        if (cJSON_IsString(text) && text->valuestring != NULL) {
            const char *start = text->valuestring;
            while (*start == ' ' || *start == '\n' || *start == '\r' || *start == '\t') {
                ++start;
            }
            if (start[0] != '\0') {
                copy_bounded(out, out_size, start);
                err = ESP_OK;
            }
        }
        cJSON_Delete(root);
    }
    memset(response, 0, response_len);
    free(response);
    return err;
}

esp_err_t joshu_groq_transcribe(const int16_t *pcm, size_t samples, char *out,
                                size_t out_size)
{
    return transcribe_internal(pcm, samples, out, out_size);
}

static void history_add(const char *user_text, const char *assistant_text)
{
    if (s_history_count == GROQ_HISTORY_TURNS) {
        for (size_t i = 1; i < GROQ_HISTORY_TURNS; ++i) {
            memcpy(s_history_user[i - 1], s_history_user[i], GROQ_HISTORY_TEXT_MAX);
            memcpy(s_history_assistant[i - 1], s_history_assistant[i],
                   GROQ_HISTORY_TEXT_MAX);
        }
        s_history_count = GROQ_HISTORY_TURNS - 1;
    }
    copy_bounded(s_history_user[s_history_count], GROQ_HISTORY_TEXT_MAX, user_text);
    copy_bounded(s_history_assistant[s_history_count], GROQ_HISTORY_TEXT_MAX,
                 assistant_text);
    ++s_history_count;
}

typedef struct {
    char *out;
    size_t out_size;
    size_t out_len;
    bool done;
} reply_sink_t;

static void handle_sse_payload(const char *payload, reply_sink_t *sink)
{
    cJSON *root = cJSON_Parse(payload);
    if (root == NULL) {
        return;
    }
    cJSON *choices = cJSON_GetObjectItemCaseSensitive(root, "choices");
    if (cJSON_IsArray(choices) && cJSON_GetArraySize(choices) > 0) {
        cJSON *first = cJSON_GetArrayItem(choices, 0);
        cJSON *delta = cJSON_GetObjectItemCaseSensitive(first, "delta");
        cJSON *content = cJSON_GetObjectItemCaseSensitive(delta, "content");
        if (cJSON_IsString(content) && content->valuestring != NULL &&
            content->valuestring[0] != '\0') {
            const char *chunk = content->valuestring;
            size_t chunk_len = strlen(chunk);
            if (sink->out_len + 1 < sink->out_size) {
                size_t room = sink->out_size - sink->out_len - 1;
                size_t take = chunk_len < room ? chunk_len : room;
                memcpy(sink->out + sink->out_len, chunk, take);
                sink->out_len += take;
                sink->out[sink->out_len] = '\0';
            }
            joshu_assistant_app_append_text(chunk);
            joshu_ai_text_event_t event = {0};
            copy_bounded(event.text, sizeof(event.text), chunk);
            joshu_events_post(JOSHU_EVT_AI_TEXT_CHUNK, &event, sizeof(event));
        }
    }
    cJSON_Delete(root);
}

esp_err_t joshu_groq_reply(const char *transcript, char *out, size_t out_size)
{
    if (transcript == NULL || transcript[0] == '\0' || out == NULL || out_size == 0) {
        return fail_message(ESP_ERR_INVALID_ARG, "A transcript is required.");
    }
    if (!ensure_key()) {
        return fail_message(ESP_ERR_INVALID_STATE, "No Groq key. Pair with the laptop backend.");
    }
    out[0] = '\0';

    cJSON *request = cJSON_CreateObject();
    if (request == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }
    cJSON_AddStringToObject(request, "model", JOSHU_GROQ_ASSISTANT_MODEL);
    cJSON *messages = cJSON_AddArrayToObject(request, "messages");
    cJSON *system = cJSON_CreateObject();
    cJSON_AddStringToObject(system, "role", "system");
    cJSON_AddStringToObject(system, "content", k_system_prompt);
    cJSON_AddItemToArray(messages, system);
    for (size_t i = 0; i < s_history_count; ++i) {
        cJSON *user = cJSON_CreateObject();
        cJSON_AddStringToObject(user, "role", "user");
        cJSON_AddStringToObject(user, "content", s_history_user[i]);
        cJSON_AddItemToArray(messages, user);
        cJSON *assistant = cJSON_CreateObject();
        cJSON_AddStringToObject(assistant, "role", "assistant");
        cJSON_AddStringToObject(assistant, "content", s_history_assistant[i]);
        cJSON_AddItemToArray(messages, assistant);
    }
    cJSON *user = cJSON_CreateObject();
    cJSON_AddStringToObject(user, "role", "user");
    cJSON_AddStringToObject(user, "content", transcript);
    cJSON_AddItemToArray(messages, user);

    cJSON_AddNumberToObject(request, "temperature", 1);
    cJSON_AddNumberToObject(request, "max_completion_tokens", 2048);
    cJSON_AddNumberToObject(request, "top_p", 1);
    cJSON_AddStringToObject(request, "reasoning_effort", "medium");
    cJSON_AddBoolToObject(request, "stream", true);
    cJSON_AddNullToObject(request, "stop");

    char *payload = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (payload == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }

    char url[128];
    snprintf(url, sizeof(url), "%s/chat/completions", JOSHU_GROQ_API_BASE_URL);
    char auth[8 + JOSHU_SECRET_KEY_MAX];
    snprintf(auth, sizeof(auth), "Bearer %s", s_key);

    char err_text[96] = {0};
    esp_http_client_handle_t client = NULL;
    esp_err_t err = http_open_post(url, "application/json", auth, payload, strlen(payload),
                                   GROQ_TIMEOUT_MS, &client, err_text, sizeof(err_text));
    cJSON_free(payload);
    memset(auth, 0, sizeof(auth));
    if (err != ESP_OK) {
        return fail_message(err, err_text[0] != '\0' ? err_text : "Reasoning request failed.");
    }

    joshu_events_post_simple(JOSHU_EVT_AI_STREAM_STARTED);

    reply_sink_t sink = {.out = out, .out_size = out_size, .out_len = 0, .done = false};
    char line[GROQ_LINE_MAX];
    size_t line_len = 0;
    char read_buf[512];
    bool stream_error = false;
    while (!sink.done && !stream_error) {
        int n = esp_http_client_read(client, read_buf, sizeof(read_buf));
        if (n < 0) {
            stream_error = true;
            break;
        }
        if (n == 0) {
            break;
        }
        for (int i = 0; i < n; ++i) {
            char c = read_buf[i];
            if (c == '\n') {
                char payload_line[GROQ_LINE_MAX];
                joshu_groq_sse_kind_t kind =
                    joshu_groq_sse_line(line, line_len, payload_line, sizeof(payload_line));
                line_len = 0;
                if (kind == JOSHU_GROQ_SSE_DONE) {
                    sink.done = true;
                    break;
                }
                if (kind == JOSHU_GROQ_SSE_DATA) {
                    handle_sse_payload(payload_line, &sink);
                }
            } else if (line_len + 1 < sizeof(line)) {
                line[line_len++] = c;
            } else {
                line_len = 0;
            }
        }
    }
    esp_http_client_cleanup(client);

    if (!stream_error && line_len > 0) {
        char payload_line[GROQ_LINE_MAX];
        joshu_groq_sse_kind_t kind =
            joshu_groq_sse_line(line, line_len, payload_line, sizeof(payload_line));
        if (kind == JOSHU_GROQ_SSE_DATA) {
            handle_sse_payload(payload_line, &sink);
        }
    }

    if (stream_error) {
        return fail_message(ESP_FAIL, "Connection dropped while receiving the reply.");
    }
    if (sink.out_len == 0) {
        joshu_events_post_simple(JOSHU_EVT_AI_STREAM_FINISHED);
        return fail_message(ESP_FAIL, "The assistant returned an empty reply.");
    }
    history_add(transcript, out);
    joshu_events_post_simple(JOSHU_EVT_AI_STREAM_FINISHED);
    return ESP_OK;
}

esp_err_t joshu_groq_speak(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        return fail_message(ESP_ERR_INVALID_ARG, "No text to speak.");
    }
    if (!ensure_key()) {
        return fail_message(ESP_ERR_INVALID_STATE, "No Groq key. Pair with the laptop backend.");
    }

    char input[GROQ_TTS_MAX_CHARS + 1];
    copy_bounded(input, sizeof(input), text);

    cJSON *request = cJSON_CreateObject();
    if (request == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }
    cJSON_AddStringToObject(request, "model", JOSHU_GROQ_TTS_MODEL);
    cJSON_AddStringToObject(request, "voice", JOSHU_GROQ_TTS_VOICE);
    cJSON_AddStringToObject(request, "response_format", "wav");
    cJSON_AddStringToObject(request, "input", input);
    char *payload = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (payload == NULL) {
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }

    char url[128];
    snprintf(url, sizeof(url), "%s/audio/speech", JOSHU_GROQ_API_BASE_URL);
    char auth[8 + JOSHU_SECRET_KEY_MAX];
    snprintf(auth, sizeof(auth), "Bearer %s", s_key);

    char *response = NULL;
    size_t response_len = 0;
    char err_text[96] = {0};
    esp_err_t err = http_post(url, "application/json", auth, payload, strlen(payload),
                              GROQ_TIMEOUT_MS, &response, &response_len,
                              GROQ_TTS_MAX_RESPONSE, err_text, sizeof(err_text));
    cJSON_free(payload);
    memset(auth, 0, sizeof(auth));
    if (err != ESP_OK) {
        if (response != NULL) {
            memset(response, 0, response_len);
            free(response);
        }
        return fail_message(err, err_text[0] != '\0' ? err_text : "Speech synthesis failed.");
    }

    joshu_groq_wav_info_t info;
    err = joshu_groq_wav_parse((const uint8_t *)response, response_len, &info);
    if (err != ESP_OK) {
        memset(response, 0, response_len);
        free(response);
        return fail_message(ESP_FAIL, "Speech synthesis returned invalid audio.");
    }

    size_t frame_bytes = (size_t)info.channels * sizeof(int16_t);
    size_t frames = info.data_length / frame_bytes;
    size_t capacity = (size_t)(((double)frames * 16000.0) / (double)info.sample_rate) + 4U;
    int16_t *pcm = psram_alloc(capacity * sizeof(int16_t));
    if (pcm == NULL) {
        memset(response, 0, response_len);
        free(response);
        return fail_message(ESP_ERR_NO_MEM, "Not enough memory on the device.");
    }
    size_t pcm_samples = 0;
    err = joshu_groq_wav_decode_16k((const uint8_t *)response, response_len, pcm, capacity,
                                    &pcm_samples);
    memset(response, 0, response_len);
    free(response);
    if (err != ESP_OK || pcm_samples == 0) {
        free(pcm);
        return fail_message(ESP_FAIL, "Speech synthesis audio could not be decoded.");
    }

    joshu_events_post_simple(JOSHU_EVT_TTS_PLAYBACK_STARTED);
    err = joshu_audio_play_pcm(pcm, pcm_samples, 30000);
    free(pcm);
    joshu_events_post_simple(JOSHU_EVT_TTS_PLAYBACK_FINISHED);
    if (err != ESP_OK) {
        return fail_message(ESP_FAIL, "Audio playback failed.");
    }
    return ESP_OK;
}

typedef struct {
    int16_t *pcm;
    size_t samples;
} turn_context_t;

static void turn_task(void *arg)
{
    turn_context_t *turn = (turn_context_t *)arg;
    char transcript[GROQ_TRANSCRIPT_MAX];
    char reply[GROQ_REPLY_MAX];

    esp_err_t err = transcribe_internal(turn->pcm, turn->samples, transcript,
                                        sizeof(transcript));
    if (err == ESP_OK) {
        joshu_ai_text_event_t event = {0};
        copy_bounded(event.text, sizeof(event.text), transcript);
        joshu_events_post(JOSHU_EVT_TRANSCRIPT_FINAL, &event, sizeof(event));
        err = joshu_groq_reply(transcript, reply, sizeof(reply));
    }
    if (err == ESP_OK) {
        err = joshu_groq_speak(reply);
    }
    if (err != ESP_OK) {
        report_error(s_last_error[0] != '\0' ? s_last_error : "AI request failed.");
    }

    free(turn->pcm);
    free(turn);
    s_turn_active = false;
    vTaskDelete(NULL);
}

esp_err_t joshu_groq_submit_turn(const int16_t *pcm, size_t samples)
{
    if (pcm == NULL || samples == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ready || s_key[0] == '\0') {
        return fail_message(ESP_ERR_INVALID_STATE, "No Groq key. Pair with the laptop backend.");
    }
    if (s_turn_active) {
        return ESP_ERR_INVALID_STATE;
    }
    if (samples > GROQ_STT_MAX_SAMPLES) {
        samples = GROQ_STT_MAX_SAMPLES;
    }

    turn_context_t *turn = calloc(1, sizeof(turn_context_t));
    int16_t *copy = psram_alloc(samples * sizeof(int16_t));
    if (turn == NULL || copy == NULL) {
        free(turn);
        free(copy);
        return ESP_ERR_NO_MEM;
    }
    memcpy(copy, pcm, samples * sizeof(int16_t));
    turn->pcm = copy;
    turn->samples = samples;

    s_turn_active = true;
    BaseType_t ok = xTaskCreate(turn_task, "joshu_groq_turn", GROQ_TURN_TASK_STACK, turn,
                                GROQ_TURN_TASK_PRIORITY, NULL);
    if (ok != pdPASS) {
        s_turn_active = false;
        free(copy);
        free(turn);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
