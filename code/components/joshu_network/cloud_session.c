#include "joshu_cloud_client.h"

#include <string.h>

#include "esp_log.h"

#include "joshu_network.h"
#include "network_internal.h"

static const char *TAG = "joshu_cloud_session";
static bool s_started;

esp_err_t joshu_cloud_session_start(void)
{
    if (!joshu_network_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_started) {
        return ESP_OK;
    }

    esp_err_t err = joshu_cloud_client_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Cloud session unavailable: %s", esp_err_to_name(err));
        return err;
    }
    s_started = true;
    return ESP_OK;
}

esp_err_t joshu_cloud_session_stop(void)
{
    if (!s_started) {
        return ESP_OK;
    }
    s_started = false;
    return joshu_cloud_client_stop();
}
