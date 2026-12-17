#include "joshu_network.h"
#include "network_internal.h"

#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_wifi.h"

#include "joshu_secrets.h"

static const char *TAG = "joshu_prov";

static httpd_handle_t s_server;
static bool s_active;

static const char s_page[] =
    "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>Joshu Wi-Fi setup</title>"
    "<style>body{font-family:sans-serif;max-width:420px;margin:40px auto;padding:0 16px}"
    "input{width:100%;padding:10px;margin:8px 0;box-sizing:border-box}"
    "button{width:100%;padding:12px;background:#0a7;color:#fff;border:0;font-size:16px}"
    "h1{font-size:22px}</style></head><body>"
    "<h1>Joshu Wi-Fi setup</h1>"
    "<form method=\"POST\" action=\"/save\">"
    "<label>Network name (SSID)<input name=\"ssid\" maxlength=\"32\" required></label>"
    "<label>Password<input name=\"password\" type=\"password\" maxlength=\"64\"></label>"
    "<label>Laptop address (optional, e.g. 192.168.1.20:8000)"
    "<input name=\"broker\" maxlength=\"120\" placeholder=\"192.168.1.20:8000\"></label>"
    "<label>Pairing code from the laptop terminal (optional)"
    "<input name=\"pair\" maxlength=\"31\" placeholder=\"ABCD-EFGH\"></label>"
    "<button type=\"submit\">Save and connect</button>"
    "</form><p>This temporary network stops after setup. Enter the laptop address "
    "and pairing code once to fetch the AI key into this device's NVS.</p>"
    "</body></html>";

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void url_decode(char *text)
{
    char *write = text;
    for (char *read = text; *read != '\0'; ++read) {
        if (*read == '+') {
            *write++ = ' ';
        } else if (*read == '%' && read[1] != '\0' && read[2] != '\0') {
            int hi = hex_value(read[1]);
            int lo = hex_value(read[2]);
            if (hi >= 0 && lo >= 0) {
                *write++ = (char)((hi << 4) | lo);
                read += 2;
            } else {
                *write++ = *read;
            }
        } else {
            *write++ = *read;
        }
    }
    *write = '\0';
}

static bool form_value(const char *body, const char *key, char *out, size_t out_size)
{
    size_t key_len = strlen(key);
    const char *cursor = body;
    while (cursor != NULL && *cursor != '\0') {
        if (strncmp(cursor, key, key_len) == 0 && cursor[key_len] == '=') {
            const char *value = cursor + key_len + 1;
            const char *end = strchr(value, '&');
            size_t len = end != NULL ? (size_t)(end - value) : strlen(value);
            if (len >= out_size) {
                len = out_size - 1;
            }
            memcpy(out, value, len);
            out[len] = '\0';
            url_decode(out);
            return true;
        }
        cursor = strchr(cursor, '&');
        if (cursor != NULL) {
            ++cursor;
        }
    }
    return false;
}

static esp_err_t index_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, s_page, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t save_handler(httpd_req_t *req)
{
    char body[512];
    int received = httpd_req_recv(req, body, sizeof(body) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing form body");
        return ESP_FAIL;
    }
    body[received] = '\0';

    char ssid[33];
    char password[65];
    if (!form_value(body, "ssid", ssid, sizeof(ssid))) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID required");
        return ESP_FAIL;
    }
    if (!form_value(body, "password", password, sizeof(password))) {
        password[0] = '\0';
    }

    esp_err_t err = joshu_wifi_save_credentials(ssid, password);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not save credentials");
        return ESP_FAIL;
    }

    char broker[JOSHU_SECRET_BROKER_URL_MAX];
    char pair_code[JOSHU_SECRET_PAIR_CODE_MAX];
    if (!form_value(body, "broker", broker, sizeof(broker))) {
        broker[0] = '\0';
    }
    if (!form_value(body, "pair", pair_code, sizeof(pair_code))) {
        pair_code[0] = '\0';
    }
    if (broker[0] != '\0') {
        if (strncmp(broker, "http://", 7) != 0 && strncmp(broker, "https://", 8) != 0) {
            static const char prefix[] = "http://";
            char with_scheme[JOSHU_SECRET_BROKER_URL_MAX];
            size_t prefix_len = sizeof(prefix) - 1;
            size_t body_len = strnlen(broker, sizeof(broker) - 1);
            size_t room = sizeof(with_scheme) - 1 - prefix_len;
            if (body_len > room) {
                body_len = room;
            }
            memcpy(with_scheme, prefix, prefix_len);
            memcpy(with_scheme + prefix_len, broker, body_len);
            with_scheme[prefix_len + body_len] = '\0';
            memcpy(broker, with_scheme, prefix_len + body_len + 1);
        }
        if (joshu_secrets_set_broker(broker, pair_code[0] != '\0' ? pair_code : NULL) !=
            ESP_OK) {
            ESP_LOGW(TAG, "Could not persist laptop pairing settings");
        }
    } else if (pair_code[0] != '\0') {
        if (joshu_secrets_set_broker(NULL, pair_code) != ESP_OK) {
            ESP_LOGW(TAG, "Could not persist pairing code");
        }
    }

    static const char done[] =
        "<!DOCTYPE html><html><body><h1>Saved</h1>"
        "<p>Joshu is connecting to your network. This access point will stop.</p>"
        "</body></html>";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, done, HTTPD_RESP_USE_STRLEN);

    ESP_LOGI(TAG, "Credentials saved for SSID '%s'", ssid);

    /* Do not call httpd_stop() from inside this handler: the network task
     * owns the transition out of provisioning mode. */
    joshu_wifi_request_connect();
    return ESP_OK;
}

esp_err_t joshu_network_start_provisioning(void)
{
    if (s_active) {
        return ESP_OK;
    }
    if (joshu_network_connected()) {
        return ESP_ERR_INVALID_STATE;
    }

    wifi_config_t ap = {0};
    const char *ssid = joshu_network_provisioning_ssid();
    const char *password = joshu_network_provisioning_password();

    size_t ssid_len = strnlen(ssid, sizeof(ap.ap.ssid) - 1);
    memcpy(ap.ap.ssid, ssid, ssid_len);
    ap.ap.ssid[ssid_len] = '\0';
    ap.ap.ssid_len = (uint8_t)ssid_len;

    size_t password_len = strnlen(password, sizeof(ap.ap.password) - 1);
    memcpy(ap.ap.password, password, password_len);
    ap.ap.password[password_len] = '\0';

    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.channel = 1;

    esp_err_t err = esp_wifi_stop();
    if (err != ESP_OK && err != ESP_ERR_WIFI_NOT_STARTED) {
        return err;
    }
    err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_wifi_start();
    if (err != ESP_OK) {
        return err;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 4;
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        esp_wifi_stop();
        return err;
    }

    httpd_uri_t index_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = index_handler,
        .user_ctx = NULL,
    };
    httpd_uri_t save_uri = {
        .uri = "/save",
        .method = HTTP_POST,
        .handler = save_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &index_uri);
    httpd_register_uri_handler(s_server, &save_uri);

    s_active = true;
    joshu_wifi_set_provisioning(true);
    ESP_LOGI(TAG, "Provisioning AP '%s' started", joshu_network_provisioning_ssid());
    return ESP_OK;
}

esp_err_t joshu_network_stop_provisioning(void)
{
    if (!s_active) {
        return ESP_OK;
    }
    s_active = false;
    if (s_server != NULL) {
        httpd_stop(s_server);
        s_server = NULL;
    }
    esp_wifi_stop();
    joshu_wifi_set_provisioning(false);
    ESP_LOGI(TAG, "Provisioning stopped");
    return ESP_OK;
}
