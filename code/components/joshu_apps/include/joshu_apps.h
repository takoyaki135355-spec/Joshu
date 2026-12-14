#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Register every statically linked first-release app in display order. */
esp_err_t joshu_apps_init(void);

/* Hooks used by the voice/cloud layer to feed the AI Assistant app without
 * taking a dependency on UI internals. */
void joshu_assistant_app_set_status(const char *status);
void joshu_assistant_app_append_text(const char *text);
void joshu_assistant_app_reset(void);

/* Weather data is provider-driven; the provider is not selected yet, so the
 * app currently shows an explicit "not configured" state. */
void joshu_weather_app_set_data(const char *summary, bool valid);

#ifdef __cplusplus
}
#endif
