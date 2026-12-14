#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Internal Wi-Fi manager API shared with the provisioning server. */
esp_err_t joshu_network_stop_provisioning(void);

/* Defer leaving provisioning mode to the network task. The HTTP handler must
 * not stop its own server, so it only requests the transition. */
void joshu_wifi_request_connect(void);

esp_err_t joshu_cloud_session_start(void);
esp_err_t joshu_cloud_session_stop(void);

esp_err_t joshu_wifi_save_credentials(const char *ssid, const char *password);
esp_err_t joshu_wifi_erase_credentials(void);
bool joshu_wifi_has_credentials(void);
esp_err_t joshu_wifi_connect_saved(void);
void joshu_wifi_set_provisioning(bool provisioning);
bool joshu_wifi_is_provisioning(void);
void joshu_wifi_apply_timezone(void);

#ifdef __cplusplus
}
#endif
