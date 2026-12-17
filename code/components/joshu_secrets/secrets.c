#include "joshu_secrets.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "joshu_secrets";

#define SECRETS_NAMESPACE "joshu_secrets"
#define KEY_GROQ "groq_key"
#define KEY_BROKER_URL "broker_url"
#define KEY_PAIR_CODE "pair_code"

static esp_err_t ensure_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* Only reach this fallback if storage did not already initialise NVS;
         * erasing here is intentional because the partition is unusable. */
        ESP_LOGW(TAG, "NVS unusable (%s); erasing", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

static esp_err_t open_ns(nvs_open_mode_t mode, nvs_handle_t *handle)
{
    esp_err_t err = ensure_nvs();
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_open(SECRETS_NAMESPACE, mode, handle);
    if (err != ESP_OK && mode == NVS_READONLY) {
        /* Namespace only exists after the first write. */
        ESP_LOGD(TAG, "secrets namespace not created yet");
    }
    return err;
}

esp_err_t joshu_secrets_set_groq_key(const char *key)
{
    if (key == NULL || key[0] == '\0' || strlen(key) >= JOSHU_SECRET_KEY_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle;
    esp_err_t err = open_ns(NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(handle, KEY_GROQ, key);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Stored Groq key in NVS (%u bytes)", (unsigned)strlen(key));
    }
    return err;
}

esp_err_t joshu_secrets_get_groq_key(char *out, size_t out_size)
{
    if (out == NULL || out_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    out[0] = '\0';
    nvs_handle_t handle;
    esp_err_t err = open_ns(NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }
    size_t length = out_size;
    err = nvs_get_str(handle, KEY_GROQ, out, &length);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }
    return err;
}

bool joshu_secrets_has_groq_key(void)
{
    char key[JOSHU_SECRET_KEY_MAX];
    if (joshu_secrets_get_groq_key(key, sizeof(key)) != ESP_OK) {
        return false;
    }
    bool present = key[0] != '\0';
    memset(key, 0, sizeof(key));
    return present;
}

esp_err_t joshu_secrets_clear_groq_key(void)
{
    nvs_handle_t handle;
    esp_err_t err = open_ns(NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_erase_key(handle, KEY_GROQ);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = ESP_OK;
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t joshu_secrets_set_broker(const char *url, const char *pairing_code)
{
    bool has_url = url != NULL && url[0] != '\0';
    bool has_code = pairing_code != NULL && pairing_code[0] != '\0';
    if (!has_url && !has_code) {
        return ESP_ERR_INVALID_ARG;
    }
    if (has_url && strlen(url) >= JOSHU_SECRET_BROKER_URL_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    if (has_code && strlen(pairing_code) >= JOSHU_SECRET_PAIR_CODE_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = open_ns(NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    if (has_url) {
        err = nvs_set_str(handle, KEY_BROKER_URL, url);
    }
    if (err == ESP_OK && has_code) {
        err = nvs_set_str(handle, KEY_PAIR_CODE, pairing_code);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t joshu_secrets_get_broker(char *url, size_t url_size, char *code,
                                   size_t code_size)
{
    if (url == NULL || url_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    url[0] = '\0';
    if (code != NULL && code_size > 0) {
        code[0] = '\0';
    }
    nvs_handle_t handle;
    esp_err_t err = open_ns(NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }
    size_t url_len = url_size;
    err = nvs_get_str(handle, KEY_BROKER_URL, url, &url_len);
    if (err == ESP_OK && code != NULL && code_size > 0) {
        size_t code_len = code_size;
        esp_err_t code_err = nvs_get_str(handle, KEY_PAIR_CODE, code, &code_len);
        if (code_err != ESP_OK) {
            code[0] = '\0';
        }
    }
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }
    return err;
}

esp_err_t joshu_secrets_clear_pair_code(void)
{
    nvs_handle_t handle;
    esp_err_t err = open_ns(NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_erase_key(handle, KEY_PAIR_CODE);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = ESP_OK;
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}
