#include "joshu_board.h"
#include "joshu_board_pins.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_system.h"
#include "sdkconfig.h"

#if CONFIG_SPIRAM
#include "esp_psram.h"
#endif

static const char *TAG = "joshu_board";
static joshu_board_info_t s_info;

esp_err_t joshu_board_init(void)
{
    memset(&s_info, 0, sizeof(s_info));

    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);
    s_info.chip_cores = chip.cores;
    s_info.chip_revision = chip.revision;
    snprintf(s_info.model, sizeof(s_info.model), "%s", CONFIG_IDF_TARGET);

    uint32_t flash_size = 0;
    esp_err_t err = esp_flash_get_size(NULL, &flash_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Unable to read flash size: %s", esp_err_to_name(err));
        return err;
    }
    s_info.flash_size_bytes = flash_size;

#if CONFIG_SPIRAM
    s_info.psram_size_bytes = (uint32_t)esp_psram_get_size();
#else
    s_info.psram_size_bytes = 0;
#endif

    /* LED default: off. The privacy state owns it afterwards. */
    gpio_config_t led_cfg = {
        .pin_bit_mask = 1ULL << JOSHU_PIN_PRIVACY_LED,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    err = gpio_config(&led_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Privacy LED GPIO config failed: %s", esp_err_to_name(err));
        return err;
    }
    gpio_set_level(JOSHU_PIN_PRIVACY_LED, 0);

    gpio_config_t btn_cfg = {
        .pin_bit_mask = 1ULL << JOSHU_PIN_PRIVACY_BTN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    err = gpio_config(&btn_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Privacy button GPIO config failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Board %s, %u core(s), flash %" PRIu32 " bytes, PSRAM %" PRIu32 " bytes",
             s_info.model, s_info.chip_cores, s_info.flash_size_bytes, s_info.psram_size_bytes);
    return ESP_OK;
}

esp_err_t joshu_board_get_info(joshu_board_info_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_info.flash_size_bytes == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    *out = s_info;
    return ESP_OK;
}

esp_err_t joshu_board_validate_capacity(void)
{
    if (s_info.flash_size_bytes == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    const uint32_t required_flash = 16U * 1024U * 1024U;
    const uint32_t required_psram = 8U * 1024U * 1024U;

    if (s_info.flash_size_bytes < required_flash) {
        ESP_LOGE(TAG, "Detected flash %" PRIu32 " bytes, expected at least %" PRIu32
                      ". Check the board manifest and partition table.",
                 s_info.flash_size_bytes, required_flash);
        return ESP_ERR_INVALID_SIZE;
    }
    if (s_info.psram_size_bytes < required_psram) {
        ESP_LOGE(TAG, "Detected PSRAM %" PRIu32 " bytes, expected at least %" PRIu32
                      ". Check octal PSRAM configuration.",
                 s_info.psram_size_bytes, required_psram);
        return ESP_ERR_INVALID_SIZE;
    }
    return ESP_OK;
}

bool joshu_board_privacy_button_pressed(void)
{
    return gpio_get_level(JOSHU_PIN_PRIVACY_BTN) == 0;
}

esp_err_t joshu_board_set_privacy_led(bool on)
{
    return gpio_set_level(JOSHU_PIN_PRIVACY_LED, on ? 1 : 0);
}
