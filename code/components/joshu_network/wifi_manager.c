#include "joshu_network.h"
#include "network_internal.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "nvs.h"

#include "joshu_events.h"
#include "joshu_storage.h"
#include "joshu/app_config.h"

static const char *TAG = "joshu_wifi";

/* Bounded copy into fixed-width Wi-Fi fields. snprintf() triggers
 * -Wformat-truncation because the destination is smaller than the source
 * bound; an explicit truncation is unambiguous and intentional. */
static void copy_wifi_field(uint8_t *dest, size_t dest_size, const char *src)
{
    if (dest_size == 0) {
        return;
    }
    size_t len = strnlen(src, dest_size - 1);
    memcpy(dest, src, len);
    dest[len] = '\0';
}

#define WIFI_NVS_NAMESPACE "wifi"
#define WIFI_NVS_SSID "ssid"
#define WIFI_NVS_PASSWORD "password"

#define BIT_CONNECTED BIT0
#define BIT_DISCONNECTED BIT1
#define BIT_STOP BIT2
#define BIT_PROVISION BIT3
#define BIT_RETRY BIT4
#define BIT_CONNECT_REQUEST BIT5

static EventGroupHandle_t s_events;
static TaskHandle_t s_task;
static esp_netif_t *s_sta_netif;
static volatile bool s_running;
static volatile bool s_provisioning;
static volatile joshu_network_state_t s_state = JOSHU_NET_OFF;
static uint32_t s_backoff_ms = 1000;
static char s_ap_ssid[32];
static char s_ap_password[16];
static bool s_sntp_started;

static void set_state(joshu_network_state_t state)
{
    s_state = state;
}

esp_err_t joshu_wifi_save_credentials(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL || ssid[0] == '\0' ||
        strlen(ssid) > 32 || strlen(password) > 64) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(handle, WIFI_NVS_SSID, ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(handle, WIFI_NVS_PASSWORD, password);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

static esp_err_t load_credentials(char *ssid, size_t ssid_size, char *password,
                                  size_t password_size)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }

    size_t ssid_len = ssid_size;
    size_t pass_len = password_size;
    err = nvs_get_str(handle, WIFI_NVS_SSID, ssid, &ssid_len);
    if (err == ESP_OK) {
        err = nvs_get_str(handle, WIFI_NVS_PASSWORD, password, &pass_len);
    }
    nvs_close(handle);
    return err;
}

bool joshu_wifi_has_credentials(void)
{
    char ssid[33];
    char password[65];
    return load_credentials(ssid, sizeof(ssid), password, sizeof(password)) == ESP_OK &&
           ssid[0] != '\0';
}

esp_err_t joshu_wifi_erase_credentials(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    nvs_erase_key(handle, WIFI_NVS_SSID);
    nvs_erase_key(handle, WIFI_NVS_PASSWORD);
    err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

void joshu_wifi_apply_timezone(void)
{
    joshu_settings_t settings;
    if (joshu_storage_load_settings(&settings) == ESP_OK) {
        setenv("TZ", settings.timezone, 1);
        tzset();
        ESP_LOGI(TAG, "Timezone applied: %s", settings.timezone);
    }
}

static void start_sntp(void)
{
    if (s_sntp_started) {
        return;
    }
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
    s_sntp_started = true;
    joshu_wifi_apply_timezone();
}

esp_err_t joshu_wifi_connect_saved(void)
{
    char ssid[33];
    char password[65];
    esp_err_t err = load_credentials(ssid, sizeof(ssid), password, sizeof(password));
    if (err != ESP_OK) {
        return err;
    }

    wifi_config_t config = {0};
    copy_wifi_field(config.sta.ssid, sizeof(config.sta.ssid), ssid);
    copy_wifi_field(config.sta.password, sizeof(config.sta.password), password);
    config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    config.sta.pmf_cfg.capable = true;
    config.sta.pmf_cfg.required = false;

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_wifi_start();
    if (err != ESP_OK && err != ESP_ERR_WIFI_CONN) {
        return err;
    }

    set_state(JOSHU_NET_CONNECTING);
    return esp_wifi_connect();
}

void joshu_wifi_set_provisioning(bool provisioning)
{
    s_provisioning = provisioning;
    if (s_events != NULL) {
        xEventGroupSetBits(s_events, BIT_PROVISION);
    }
}

bool joshu_wifi_is_provisioning(void)
{
    return s_provisioning;
}

void joshu_wifi_request_connect(void)
{
    if (s_events != NULL) {
        xEventGroupSetBits(s_events, BIT_CONNECT_REQUEST);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_STA_START:
            ESP_LOGI(TAG, "Station started");
            break;
        case WIFI_EVENT_STA_CONNECTED:
            ESP_LOGI(TAG, "Associated with access point");
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)data;
            ESP_LOGW(TAG, "Disconnected (reason %d)", event != NULL ? event->reason : -1);
            set_state(JOSHU_NET_CONNECTING);
            if (s_events != NULL) {
                xEventGroupSetBits(s_events, BIT_DISCONNECTED);
            }
            break;
        }
        default:
            break;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "Got IP " IPSTR, IP2STR(&event->ip_info.ip));
        s_backoff_ms = 1000;
        set_state(JOSHU_NET_CONNECTED);
        start_sntp();
        if (s_events != NULL) {
            xEventGroupSetBits(s_events, BIT_CONNECTED);
        }
        joshu_events_post_simple(JOSHU_EVT_WIFI_CONNECTED);
    }
}

static void network_task(void *arg)
{
    (void)arg;
    TickType_t retry_tick = 0;
    bool retry_pending = false;

    while (s_running) {
        EventBits_t bits = xEventGroupWaitBits(
            s_events,
            BIT_CONNECTED | BIT_DISCONNECTED | BIT_STOP | BIT_PROVISION | BIT_RETRY |
                BIT_CONNECT_REQUEST,
            pdTRUE, pdFALSE, pdMS_TO_TICKS(1000));

        if ((bits & BIT_STOP) != 0) {
            break;
        }

        if ((bits & BIT_CONNECT_REQUEST) != 0) {
            retry_pending = false;
            esp_err_t stop_err = joshu_network_stop_provisioning();
            if (stop_err != ESP_OK) {
                ESP_LOGW(TAG, "Stopping provisioning failed: %s", esp_err_to_name(stop_err));
            }
            esp_err_t connect_err = joshu_wifi_connect_saved();
            if (connect_err != ESP_OK) {
                ESP_LOGW(TAG, "Connect after provisioning failed: %s",
                         esp_err_to_name(connect_err));
                xEventGroupSetBits(s_events, BIT_DISCONNECTED);
            }
            continue;
        }

        if ((bits & BIT_PROVISION) != 0) {
            retry_pending = false;
            continue;
        }

        if ((bits & BIT_CONNECTED) != 0) {
            retry_pending = false;
            continue;
        }

        if ((bits & BIT_DISCONNECTED) != 0) {
            if (s_provisioning) {
                continue;
            }
            joshu_events_post_simple(JOSHU_EVT_WIFI_DISCONNECTED);

            /* Bounded exponential backoff with jitter. */
            uint32_t jitter = esp_random() % 500;
            uint32_t delay = s_backoff_ms + jitter;
            if (s_backoff_ms < 60000) {
                s_backoff_ms *= 2;
            }
            ESP_LOGI(TAG, "Reconnect in %u ms", (unsigned)delay);
            retry_tick = xTaskGetTickCount() + pdMS_TO_TICKS(delay);
            retry_pending = true;
        }

        if (retry_pending && (int32_t)(xTaskGetTickCount() - retry_tick) >= 0) {
            retry_pending = false;
            if (!s_provisioning && joshu_wifi_has_credentials()) {
                esp_err_t err = joshu_wifi_connect_saved();
                if (err != ESP_OK) {
                    ESP_LOGW(TAG, "Reconnect attempt failed: %s", esp_err_to_name(err));
                    xEventGroupSetBits(s_events, BIT_DISCONNECTED);
                }
            }
        }
    }

    s_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t joshu_network_init(void)
{
    if (s_events != NULL) {
        return ESP_OK;
    }

    s_events = xEventGroupCreate();
    if (s_events == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (s_sta_netif == NULL) {
        return ESP_FAIL;
    }

    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&config);
    if (err != ESP_OK) {
        return err;
    }

    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                   wifi_event_handler, NULL),
                        TAG, "WIFI event handler registration failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                   wifi_event_handler, NULL),
                        TAG, "IP event handler registration failed");

    s_state = JOSHU_NET_OFF;
    return ESP_OK;
}

static void build_ap_credentials(void)
{
    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "Joshu-%02X%02X", mac[4], mac[5]);

    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for (size_t i = 0; i < sizeof(s_ap_password) - 1; ++i) {
        s_ap_password[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
    }
    s_ap_password[sizeof(s_ap_password) - 1] = '\0';
}

esp_err_t joshu_network_start(void)
{
    if (s_events == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_task != NULL) {
        return ESP_OK;
    }

    build_ap_credentials();
    s_running = true;
    BaseType_t ok = xTaskCreate(network_task, "joshu_net", 4096, NULL, 5, &s_task);
    if (ok != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }

    if (!joshu_wifi_has_credentials()) {
        ESP_LOGI(TAG, "No Wi-Fi credentials; entering provisioning mode");
        return joshu_network_start_provisioning();
    }

    esp_err_t err = joshu_wifi_connect_saved();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Initial connect failed: %s", esp_err_to_name(err));
        xEventGroupSetBits(s_events, BIT_DISCONNECTED);
    }
    return ESP_OK;
}

esp_err_t joshu_network_stop(void)
{
    if (s_task == NULL) {
        return ESP_OK;
    }
    s_running = false;
    xEventGroupSetBits(s_events, BIT_STOP);
    while (s_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    esp_wifi_stop();
    s_state = JOSHU_NET_OFF;
    return ESP_OK;
}

joshu_network_state_t joshu_network_state(void)
{
    return s_provisioning ? JOSHU_NET_PROVISIONING : s_state;
}

bool joshu_network_connected(void)
{
    return s_state == JOSHU_NET_CONNECTED;
}

bool joshu_network_has_credentials(void)
{
    return joshu_wifi_has_credentials();
}

const char *joshu_network_provisioning_ssid(void)
{
    return s_ap_ssid;
}

const char *joshu_network_provisioning_password(void)
{
    return s_ap_password;
}
