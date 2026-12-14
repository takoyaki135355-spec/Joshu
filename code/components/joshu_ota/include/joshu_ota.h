#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JOSHU_OTA_VERSION_MAX 24
#define JOSHU_OTA_URL_MAX 192
#define JOSHU_OTA_SHA256_MAX 65
#define JOSHU_OTA_TARGET_MAX 16

typedef struct {
    char version[JOSHU_OTA_VERSION_MAX];
    char url[JOSHU_OTA_URL_MAX];
    char sha256[JOSHU_OTA_SHA256_MAX];
    char target[JOSHU_OTA_TARGET_MAX];
    uint32_t size_bytes;
} joshu_ota_manifest_t;

esp_err_t joshu_ota_init(void);

/* Parse and validate a signed-manifest JSON payload. The firmware only
 * accepts newer semantic versions for the esp32s3 target and an HTTPS URL
 * with a 64-character SHA-256 digest. */
esp_err_t joshu_ota_manifest_parse(const char *json, size_t length,
                                   joshu_ota_manifest_t *out);

/* Returns ESP_ERR_NOT_SUPPORTED until an authenticated OTA manifest endpoint
 * exists. Download/verification will use esp_https_ota with rollback. */
esp_err_t joshu_ota_check(void);

bool joshu_ota_update_available(void);

/* Post-boot self-test hook: marks the running image valid so a watchdog or
 * panic before this point triggers the bootloader rollback. */
esp_err_t joshu_ota_mark_app_valid(void);

#ifdef __cplusplus
}
#endif
