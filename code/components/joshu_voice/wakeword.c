#include "joshu_wakeword.h"

#include <stddef.h>

#include "esp_log.h"

#include "joshu_diagnostics.h"

static const char *TAG = "joshu_wakeword";
static bool s_initialised;

esp_err_t joshu_wakeword_init(void)
{
    /* The ESP-SR AFE/WakeNet candidate and the custom "josh" model are not
     * integrated yet. Milestone 5 requires a measured proof of concept before
     * this is enabled. Returning a clear error keeps the rest of the system
     * honest: no wake word means no local microphone processing claim. */
    s_initialised = true;
    ESP_LOGW(TAG, "Wake-word engine unavailable: custom \"josh\" model not integrated");
    joshu_diagnostics_report("voice", ESP_ERR_NOT_SUPPORTED, JOSHU_SEV_WARNING, true,
                             "wake-word model not integrated");
    return ESP_ERR_NOT_SUPPORTED;
}

bool joshu_wakeword_available(void)
{
    return false;
}

esp_err_t joshu_wakeword_feed(const int16_t *samples, size_t count, bool *detected)
{
    (void)samples;
    (void)count;
    if (detected != NULL) {
        *detected = false;
    }
    if (!s_initialised) {
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_ERR_NOT_SUPPORTED;
}
