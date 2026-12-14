#pragma once

#define JOSHU_FIRMWARE_NAME "joshu"
#define JOSHU_FIRMWARE_VERSION_MAJOR 0
#define JOSHU_FIRMWARE_VERSION_MINOR 1
#define JOSHU_FIRMWARE_VERSION_PATCH 0
#define JOSHU_FIRMWARE_VERSION_STRING "0.1.0-dev"

/* Version of the persisted settings schema. Bump together with a migration
 * function in components/joshu_storage/settings_nvs.c. */
#define JOSHU_CONFIG_VERSION 1
