/*
 * Joshu firmware entry point.
 *
 * This file is intentionally thin: board bring-up, then the Joshu core
 * startup orchestrator. Display drawing, audio, cloud parsing, animation and
 * app logic belong in /code/components.
 */

#include "esp_err.h"
#include "esp_log.h"

#include "config.h"
#include "joshu_board.h"
#include "joshu_core.h"

extern "C" void app_main(void)
{
    ESP_LOGI(JOSHU_LOG_TAG, "Starting %s firmware", JOSHU_DEVICE_NAME);
    ESP_LOGI(JOSHU_LOG_TAG, "Firmware version %s", joshu_core_version_string());

    esp_err_t err = joshu_board_init();
    if (err != ESP_OK) {
        ESP_LOGE(JOSHU_LOG_TAG, "Board initialisation failed: %s", esp_err_to_name(err));
        return;
    }

    /* Capacity is logged and checked early. A mismatch is a development
     * blocker, not something to hide: the firmware still boots so the
     * diagnostics screen can show the real detected values. */
    esp_err_t capacity = joshu_board_validate_capacity();
    if (capacity != ESP_OK) {
        ESP_LOGE(JOSHU_LOG_TAG,
                 "Board capacity mismatch (%s); OTA and PSRAM assumptions are unsafe",
                 esp_err_to_name(capacity));
    }

    err = joshu_core_init();
    if (err != ESP_OK) {
        ESP_LOGE(JOSHU_LOG_TAG, "Core initialisation failed: %s", esp_err_to_name(err));
        return;
    }

    err = joshu_core_start();
    if (err != ESP_OK) {
        /* Startup failures are reported on the diagnostics screen when the
         * display is usable. The firmware stays alive so local diagnostics
         * can still be inspected instead of silently rebooting. */
        ESP_LOGE(JOSHU_LOG_TAG, "Startup sequence failed: %s", esp_err_to_name(err));
    }
}
