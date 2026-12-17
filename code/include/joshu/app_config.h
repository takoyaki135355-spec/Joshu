#pragma once

/*
 * Build-time feature switches and defaults that are safe to publish.
 *
 * Hardware-dependent constants are PLACEHOLDERS until the exact panel,
 * microphone and microSD module are verified. See README.md "Open items".
 */

/* Feature switches. ESP-SR and local English TTS require separately
 * benchmarked components; both are disabled until Milestone 5/7 pass. */
#ifndef JOSHU_ENABLE_ESP_SR
#define JOSHU_ENABLE_ESP_SR 0
#endif

#ifndef JOSHU_ENABLE_LOCAL_TTS
#define JOSHU_ENABLE_LOCAL_TTS 0
#endif

#ifndef JOSHU_ENABLE_SD_CARD
#define JOSHU_ENABLE_SD_CARD 1
#endif

/* Defaults used only to seed NVS on first boot. They are not hidden
 * configuration; every value is user-editable in Settings. */
#define JOSHU_DEFAULT_TIMEZONE "MYT-8" /* PLACEHOLDER: POSIX TZ string */
#define JOSHU_DEFAULT_RETURN_HOME_TIMEOUT_MS (30000U)
#define JOSHU_DEFAULT_CHARACTER_SLEEP_MS (120000U)
#define JOSHU_DEFAULT_BRIGHTNESS_DAY (80U)
#define JOSHU_DEFAULT_BRIGHTNESS_NIGHT (20U)
#define JOSHU_DEFAULT_VOLUME (70U)
#define JOSHU_DEFAULT_SILENCE_TIMEOUT_MS (700U)
#define JOSHU_DEFAULT_MAX_UTTERANCE_MS (15000U)

/* Display panel PLACEHOLDERS, verified against the BOM items but not against
 * a specific module's init sequence. Override in the board layer after
 * hardware bring-up. */
#define JOSHU_MAIN_PANEL_WIDTH 480
#define JOSHU_MAIN_PANEL_HEIGHT 320
#define JOSHU_CHARACTER_PANEL_SIZE 240
#define JOSHU_MAIN_SPI_HZ (40 * 1000 * 1000)
#define JOSHU_CHARACTER_SPI_HZ (40 * 1000 * 1000)

/* Audio format. The AFE/model feed format must be confirmed in Milestone 5;
 * 16 kHz mono signed 16-bit is the documented starting point. */
#define JOSHU_AUDIO_SAMPLE_RATE 16000
#define JOSHU_AUDIO_CHANNELS 1
#define JOSHU_AUDIO_BLOCK_SAMPLES 256

/* microSD filesystem mount point. */
#define JOSHU_SD_MOUNT_POINT "/sdcard"

/* Cloud backend PLACEHOLDER endpoint. Do not hard-code provider endpoints. */
#define JOSHU_CLOUD_BASE_URL "https://api.example.invalid/joshu"
#define JOSHU_CLOUD_WS_URL "wss://api.example.invalid/v1/device/stream"

/* The WSS transport stays disabled until device registration and token
 * storage exist; connecting without device authentication would be a fake
 * integration. Protocol encoding/parsing is implemented and tested now. */
#ifndef JOSHU_CLOUD_ENABLE_TRANSPORT
#define JOSHU_CLOUD_ENABLE_TRANSPORT 0
#endif

/* Direct Groq API used after the device pairs with the owner's laptop and
 * stores the key in NVS (joshu_secrets). The key is never a compile-time
 * constant; only public endpoints, model names and voice are listed here. */
#ifndef JOSHU_GROQ_API_BASE_URL
#define JOSHU_GROQ_API_BASE_URL "https://api.groq.com/openai/v1"
#endif
#ifndef JOSHU_GROQ_STT_MODEL
#define JOSHU_GROQ_STT_MODEL "whisper-large-v3-turbo"
#endif
#ifndef JOSHU_GROQ_ASSISTANT_MODEL
#define JOSHU_GROQ_ASSISTANT_MODEL "openai/gpt-oss-120b"
#endif
#ifndef JOSHU_GROQ_TTS_MODEL
#define JOSHU_GROQ_TTS_MODEL "canopylabs/orpheus-v1-english"
#endif
#ifndef JOSHU_GROQ_TTS_VOICE
#define JOSHU_GROQ_TTS_VOICE "autumn"
#endif
