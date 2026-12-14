#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_CLOUD_DISABLED = 0,
    JOSHU_CLOUD_CONNECTING,
    JOSHU_CLOUD_CONNECTED,
    JOSHU_CLOUD_ERROR,
} joshu_cloud_state_t;

/* Cloud transport is intentional about its preconditions: device identity
 * and a short-lived session token must exist before any WSS connection is
 * opened. Until the backend is deployed, start returns ESP_ERR_NOT_SUPPORTED
 * and the UI reports a clear offline state. */
esp_err_t joshu_cloud_client_init(void);
esp_err_t joshu_cloud_client_start(void);
esp_err_t joshu_cloud_client_stop(void);

joshu_cloud_state_t joshu_cloud_client_state(void);
bool joshu_cloud_client_connected(void);
const char *joshu_cloud_client_last_error(void);

/* Begin a voice request and stream post-wake audio. The client refuses audio
 * when no authenticated session exists. */
esp_err_t joshu_cloud_client_begin_voice_request(char *request_id, size_t request_id_size);
esp_err_t joshu_cloud_client_send_audio(const char *request_id, const int16_t *samples,
                                        size_t sample_count);
esp_err_t joshu_cloud_client_end_voice_request(const char *request_id);

#ifdef __cplusplus
}
#endif
