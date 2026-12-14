#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JOSHU_CLOUD_REQUEST_ID_MAX 40
#define JOSHU_CLOUD_TEXT_MAX 192
#define JOSHU_CLOUD_CODE_MAX 40

typedef enum {
    JOSHU_CLOUD_MSG_UNKNOWN = 0,
    JOSHU_CLOUD_MSG_TRANSCRIPT_PARTIAL,
    JOSHU_CLOUD_MSG_TRANSCRIPT_FINAL,
    JOSHU_CLOUD_MSG_ASSISTANT_DELTA,
    JOSHU_CLOUD_MSG_ASSISTANT_DONE,
    JOSHU_CLOUD_MSG_REQUEST_ERROR,
} joshu_cloud_msg_type_t;

typedef struct {
    joshu_cloud_msg_type_t type;
    char request_id[JOSHU_CLOUD_REQUEST_ID_MAX];
    char text[JOSHU_CLOUD_TEXT_MAX];
    char code[JOSHU_CLOUD_CODE_MAX];
} joshu_cloud_message_t;

/* Parse a backend control message. Unknown types return
 * JOSHU_CLOUD_MSG_UNKNOWN, malformed JSON returns ESP_ERR_INVALID_ARG. */
esp_err_t joshu_cloud_protocol_parse(const char *json, size_t length,
                                     joshu_cloud_message_t *out);

/* Build the voice.start control frame. Returns ESP_ERR_INVALID_SIZE when the
 * output buffer is too small. */
esp_err_t joshu_cloud_protocol_build_voice_start(char *out, size_t out_size,
                                                 const char *request_id,
                                                 const char *device_id);

esp_err_t joshu_cloud_protocol_build_voice_end(char *out, size_t out_size,
                                               const char *request_id);

#ifdef __cplusplus
}
#endif
