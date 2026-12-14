#include "joshu_cloud_client.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"

#include "joshu/app_config.h"
#include "joshu_diagnostics.h"
#include "joshu_events.h"

static const char *TAG = "joshu_cloud";

static joshu_cloud_state_t s_state = JOSHU_CLOUD_DISABLED;
static char s_last_error[96] = "Cloud backend not configured";
static bool s_reported;

esp_err_t joshu_cloud_client_init(void)
{
    s_state = JOSHU_CLOUD_DISABLED;
    snprintf(s_last_error, sizeof(s_last_error),
             "Device identity and backend URL are not provisioned");
    if (!s_reported) {
        s_reported = true;
        ESP_LOGW(TAG, "%s; cloud features stay offline", s_last_error);
        joshu_diagnostics_report("cloud", ESP_ERR_NOT_SUPPORTED, JOSHU_SEV_WARNING, true,
                                 "cloud transport not provisioned");
    }
    return ESP_OK;
}

esp_err_t joshu_cloud_client_start(void)
{
#if !JOSHU_CLOUD_ENABLE_TRANSPORT
    s_state = JOSHU_CLOUD_DISABLED;
    return ESP_ERR_NOT_SUPPORTED;
#else
    /* A real implementation must first obtain a device token, open a TLS
     * WebSocket, verify the server certificate and only then accept audio. */
    s_state = JOSHU_CLOUD_DISABLED;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t joshu_cloud_client_stop(void)
{
    s_state = JOSHU_CLOUD_DISABLED;
    return ESP_OK;
}

joshu_cloud_state_t joshu_cloud_client_state(void)
{
    return s_state;
}

bool joshu_cloud_client_connected(void)
{
    return s_state == JOSHU_CLOUD_CONNECTED;
}

const char *joshu_cloud_client_last_error(void)
{
    return s_last_error;
}

esp_err_t joshu_cloud_client_begin_voice_request(char *request_id, size_t request_id_size)
{
    if (request_id == NULL || request_id_size < 20) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_cloud_client_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    snprintf(request_id, request_id_size, "req-%08" PRIx32 "-%08" PRIx32,
             esp_random(), (uint32_t)(esp_timer_get_time() & 0xFFFFFFFFU));
    return ESP_OK;
}

esp_err_t joshu_cloud_client_send_audio(const char *request_id, const int16_t *samples,
                                        size_t sample_count)
{
    if (request_id == NULL || samples == NULL || sample_count == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_cloud_client_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t joshu_cloud_client_end_voice_request(const char *request_id)
{
    if (request_id == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_cloud_client_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_ERR_NOT_SUPPORTED;
}
