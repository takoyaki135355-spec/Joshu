#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    JOSHU_NET_OFF = 0,
    JOSHU_NET_PROVISIONING,
    JOSHU_NET_CONNECTING,
    JOSHU_NET_CONNECTED,
    JOSHU_NET_ERROR,
} joshu_network_state_t;

esp_err_t joshu_network_init(void);
esp_err_t joshu_network_start(void);
esp_err_t joshu_network_stop(void);

/* Explicit user-initiated setup. Never expose an open access point on every
 * boot. The temporary AP uses a per-device WPA2 password. */
esp_err_t joshu_network_start_provisioning(void);
esp_err_t joshu_network_forget_credentials(void);

joshu_network_state_t joshu_network_state(void);
bool joshu_network_connected(void);
bool joshu_network_has_credentials(void);

/* Credentials for the temporary setup AP. Only valid while provisioning. */
const char *joshu_network_provisioning_ssid(void);
const char *joshu_network_provisioning_password(void);

/* Start/stop the authenticated cloud session. Starting without a selected,
 * deployed backend returns ESP_ERR_NOT_SUPPORTED; callers must keep the
 * device functional offline. */
esp_err_t joshu_cloud_session_start(void);
esp_err_t joshu_cloud_session_stop(void);

#ifdef __cplusplus
}
#endif
