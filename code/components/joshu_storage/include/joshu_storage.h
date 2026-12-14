#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"
#include "joshu_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise NVS, load/migrate settings and mount the microSD card.
 *
 * A missing SD card or unassigned SD pins is not fatal: the device continues
 * in degraded mode with generated fallback character art. NVS failure is
 * fatal because settings cannot be persisted or validated. */
esp_err_t joshu_storage_init(void);

esp_err_t joshu_storage_load_settings(joshu_settings_t *out);
esp_err_t joshu_storage_save_settings(const joshu_settings_t *settings);
esp_err_t joshu_storage_reset_settings(void);

bool joshu_storage_sdcard_ready(void);

/* Serialised SD access for arbitrary files. path is an absolute VFS path. */
esp_err_t joshu_storage_read_file(const char *path, void *buffer, size_t max_bytes,
                                  size_t *out_bytes);

/* Read a character asset relative to JOSHU_CHARACTER_ROOT. */
esp_err_t joshu_storage_read_character_asset(const char *relative_path, void *buffer,
                                             size_t max_bytes, size_t *out_bytes);

esp_err_t joshu_storage_character_asset_exists(const char *relative_path);

/* Back up or restore the user-approved configuration fields on microSD.
 * Secrets and provider credentials are never included. Restore is explicit:
 * it returns the restored settings and lets the caller apply them. */
esp_err_t joshu_storage_backup_settings(const joshu_settings_t *settings);
esp_err_t joshu_storage_restore_settings(joshu_settings_t *out);

#ifdef __cplusplus
}
#endif
