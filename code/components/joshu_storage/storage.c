#include "joshu_storage.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs_flash.h"

#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "esp_vfs_fat.h"

#include "config.h"
#include "joshu/app_config.h"
#include "joshu_board_pins.h"
#include "joshu_events.h"

static const char *TAG = "joshu_storage";

static SemaphoreHandle_t s_fs_lock;
static bool s_sd_ready;

esp_err_t joshu_settings_nvs_load(joshu_settings_t *out);
esp_err_t joshu_settings_nvs_save(const joshu_settings_t *settings);
esp_err_t joshu_settings_nvs_reset(void);
esp_err_t joshu_settings_nvs_get_cached(joshu_settings_t *out);
bool joshu_settings_nvs_is_loaded(void);

esp_err_t joshu_sdcard_mount(void);
bool joshu_sdcard_is_ready(void);

static esp_err_t nvs_init_once(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS needs reinitialisation (%s); erasing NVS partition",
                 esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

esp_err_t joshu_storage_init(void)
{
    s_fs_lock = xSemaphoreCreateMutex();
    if (s_fs_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = nvs_init_once();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(err));
        return err;
    }

    joshu_settings_t settings;
    err = joshu_settings_nvs_load(&settings);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Settings load failed: %s", esp_err_to_name(err));
        return err;
    }

    err = joshu_sdcard_mount();
    if (err != ESP_OK) {
        /* Character assets are unavailable, but the clock, settings and
         * diagnostics must keep working. Report the condition; do not abort
         * boot. */
        ESP_LOGW(TAG, "microSD unavailable (%s); using fallback character art",
                 esp_err_to_name(err));
        joshu_events_post_simple(JOSHU_EVT_STORAGE_FAILED);
    } else {
        s_sd_ready = true;
        joshu_events_post_simple(JOSHU_EVT_STORAGE_READY);
    }
    return ESP_OK;
}

esp_err_t joshu_storage_load_settings(joshu_settings_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = joshu_settings_nvs_get_cached(out);
    if (err == ESP_OK) {
        return ESP_OK;
    }
    return joshu_settings_nvs_load(out);
}

esp_err_t joshu_storage_save_settings(const joshu_settings_t *settings)
{
    /* The SD backup is a separate, explicit operation so a settings change
     * never blocks the caller on filesystem I/O. */
    return joshu_settings_nvs_save(settings);
}

esp_err_t joshu_storage_reset_settings(void)
{
    return joshu_settings_nvs_reset();
}

bool joshu_storage_sdcard_ready(void)
{
    return s_sd_ready && joshu_sdcard_is_ready();
}

static esp_err_t read_file_locked(const char *path, void *buffer, size_t max_bytes,
                                  size_t *out_bytes)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        ESP_LOGW(TAG, "open %s failed: errno %d", path, errno);
        return ESP_ERR_NOT_FOUND;
    }

    size_t read = fread(buffer, 1, max_bytes, file);
    bool truncated = !feof(file);
    fclose(file);

    if (truncated) {
        ESP_LOGW(TAG, "%s exceeds %u bytes", path, (unsigned)max_bytes);
        return ESP_ERR_INVALID_SIZE;
    }
    if (out_bytes != NULL) {
        *out_bytes = read;
    }
    return ESP_OK;
}

esp_err_t joshu_storage_read_file(const char *path, void *buffer, size_t max_bytes,
                                  size_t *out_bytes)
{
    if (path == NULL || buffer == NULL || max_bytes == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_storage_sdcard_ready() || s_fs_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_fs_lock, portMAX_DELAY);
    esp_err_t err = read_file_locked(path, buffer, max_bytes, out_bytes);
    xSemaphoreGive(s_fs_lock);
    return err;
}

esp_err_t joshu_storage_read_character_asset(const char *relative_path, void *buffer,
                                             size_t max_bytes, size_t *out_bytes)
{
    if (relative_path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char path[192];
    int written = snprintf(path, sizeof(path), "%s/%s", JOSHU_CHARACTER_ROOT, relative_path);
    if (written < 0 || written >= (int)sizeof(path)) {
        return ESP_ERR_INVALID_ARG;
    }
    return joshu_storage_read_file(path, buffer, max_bytes, out_bytes);
}

esp_err_t joshu_storage_character_asset_exists(const char *relative_path)
{
    if (relative_path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!joshu_storage_sdcard_ready()) {
        return ESP_ERR_INVALID_STATE;
    }
    char path[192];
    int written = snprintf(path, sizeof(path), "%s/%s", JOSHU_CHARACTER_ROOT, relative_path);
    if (written < 0 || written >= (int)sizeof(path)) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_fs_lock, portMAX_DELAY);
    struct stat st;
    int rc = stat(path, &st);
    xSemaphoreGive(s_fs_lock);
    return rc == 0 ? ESP_OK : ESP_ERR_NOT_FOUND;
}
