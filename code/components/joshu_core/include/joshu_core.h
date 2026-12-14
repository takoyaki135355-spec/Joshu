#pragma once

#include <stdbool.h>

#include "esp_err.h"

#include "joshu_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Firmware version string, e.g. "0.1.0-dev". */
const char *joshu_core_version_string(void);

/* Ordered initialisation of every subsystem. Local subsystems that can fail
 * independently (display, SD, network) put the device into a degraded state
 * instead of aborting boot; NVS failure is fatal. */
esp_err_t joshu_core_init(void);

/* Complete the boot sequence: start tasks, register the core event handlers
 * and enter the home/idle state. Safe to call once after joshu_core_init(). */
esp_err_t joshu_core_start(void);
esp_err_t joshu_core_stop(void);

/* Snapshot of the three state domains. */
joshu_state_t joshu_core_state(void);
joshu_system_state_t joshu_core_system_state(void);
bool joshu_core_degraded(void);

/* Record user activity so the character sleep timer restarts. */
void joshu_core_note_activity(void);

#ifdef __cplusplus
}
#endif
