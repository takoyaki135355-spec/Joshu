#include "joshu_storage.h"

#include <string.h>

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"

#include "joshu/app_config.h"
#include "joshu_board_pins.h"

static const char *TAG = "joshu_sdcard";

static sdmmc_card_t *s_card;
static bool s_ready;

static bool pins_configured(void)
{
    return JOSHU_PIN_SD_MOSI >= 0 && JOSHU_PIN_SD_MISO >= 0 &&
           JOSHU_PIN_SD_CLK >= 0 && JOSHU_PIN_SD_CS >= 0;
}

esp_err_t joshu_sdcard_mount(void)
{
#if !JOSHU_ENABLE_SD_CARD
    return ESP_ERR_NOT_SUPPORTED;
#else
    if (s_ready) {
        return ESP_OK;
    }
    if (!pins_configured()) {
        ESP_LOGW(TAG, "microSD pins are not assigned; skipping mount");
        return ESP_ERR_NOT_SUPPORTED;
    }

    /* The SD module shares SPI2 with the main display, using its own CS.
     * The round display owns SPI3 with no CS and cannot share a bus. */
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = (gpio_num_t)JOSHU_PIN_SD_CS;
    slot_config.host_id = (spi_host_device_t)host.slot;

    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 8,
        .allocation_unit_size = 16 * 1024,
        .disk_status_check_enable = false,
        .use_one_fat = false,
    };

    esp_err_t err = esp_vfs_fat_sdspi_mount(JOSHU_SD_MOUNT_POINT, &host, &slot_config,
                                            &mount_config, &s_card);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Mount failed: %s", esp_err_to_name(err));
        return err;
    }

    s_ready = true;
    ESP_LOGI(TAG, "microSD mounted at %s", JOSHU_SD_MOUNT_POINT);
    return ESP_OK;
#endif
}

bool joshu_sdcard_is_ready(void)
{
    return s_ready;
}
