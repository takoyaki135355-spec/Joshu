#include "joshu_apps.h"
#include "apps_internal.h"

#include "esp_log.h"

static const char *TAG = "joshu_apps";

esp_err_t joshu_apps_init(void)
{
    const joshu_app_t *apps[] = {
        &joshu_app_clock,
        &joshu_app_weather,
        &joshu_app_assistant,
        &joshu_app_timers,
        &joshu_app_calendar,
        &joshu_app_smart_home,
        &joshu_app_music,
        &joshu_app_diagnostics,
        &joshu_app_settings,
    };

    for (size_t i = 0; i < sizeof(apps) / sizeof(apps[0]); ++i) {
        esp_err_t err = joshu_app_registry_register(apps[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Registering app %s failed: %s", apps[i]->id,
                     esp_err_to_name(err));
            return err;
        }
    }
    ESP_LOGI(TAG, "%u apps registered", (unsigned)joshu_app_registry_count());
    return ESP_OK;
}
