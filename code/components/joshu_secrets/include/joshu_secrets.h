#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Device-local secrets and pairing configuration in a dedicated NVS namespace.
 *
 * The owner explicitly chose to store the Groq key on the device (kept out of
 * source control, SD card, settings backups and logs). NVS encryption is off
 * in this prototype, so treat flash readout as key disclosure.
 */
#define JOSHU_SECRET_KEY_MAX 192
#define JOSHU_SECRET_BROKER_URL_MAX 128
#define JOSHU_SECRET_PAIR_CODE_MAX 32

esp_err_t joshu_secrets_set_groq_key(const char *key);
esp_err_t joshu_secrets_get_groq_key(char *out, size_t out_size);
bool joshu_secrets_has_groq_key(void);
esp_err_t joshu_secrets_clear_groq_key(void);

/* Laptop pairing broker URL (e.g. http://192.168.1.20:8000) and the one-time
 * code printed by the backend. The code is erased after a successful claim. */
esp_err_t joshu_secrets_set_broker(const char *url, const char *pairing_code);
esp_err_t joshu_secrets_get_broker(char *url, size_t url_size, char *code,
                                   size_t code_size);
esp_err_t joshu_secrets_clear_pair_code(void);

#ifdef __cplusplus
}
#endif
