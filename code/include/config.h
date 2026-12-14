#pragma once

/*
 * Compile-time product constants only.
 *
 * Do not put API keys, Wi-Fi passwords, OAuth tokens, device credentials,
 * user preferences or private conversation content in this file. Runtime
 * settings are stored in NVS through the Settings app and joshu_storage.
 *
 * Board pin assignments live in
 * components/joshu_board/include/joshu_board_pins.h.
 */

#define JOSHU_DEVICE_NAME "Joshu"
#define JOSHU_WAKE_WORD_TEXT "josh"
#define JOSHU_WAKE_WORD_LABEL "josh"
#define JOSHU_CHARACTER_ROOT "/sdcard/joshu/character"
#define JOSHU_LOG_TAG "joshu"
