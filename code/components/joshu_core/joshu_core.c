#include "joshu_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "config.h"
#include "joshu/app_config.h"
#include "joshu/version.h"
#include "joshu_apps.h"
#include "joshu_audio.h"
#include "joshu_board.h"
#include "joshu_character.h"
#include "joshu_cloud_client.h"
#include "joshu_diagnostics.h"
#include "joshu_display.h"
#include "joshu_events.h"
#include "joshu_groq.h"
#include "joshu_input.h"
#include "joshu_network.h"
#include "joshu_secrets.h"
#include "joshu_notifications.h"
#include "joshu_ota.h"
#include "joshu_storage.h"
#include "joshu_ui.h"
#include "joshu_voice.h"

static const char *TAG = "joshu_core";

#define CORE_TASK_STACK 4096
#define CORE_TASK_PRIORITY 4
#define CORE_TICK_MS 250
#define STARTUP_ANIMATION_MS 2500U
#define WAKE_ANIMATION_MS 1500U
#define CONFUSED_TIMEOUT_MS 4000U
#define SETTINGS_REFRESH_MS 60000U

typedef struct {
    joshu_state_t state;
    bool display_ok;
    bool storage_ok;
    bool input_ok;
    bool network_ok;
    bool voice_ok;
    bool cloud_ok;
    bool degraded;
    bool started;
    bool ever_connected;
    uint32_t boot_ms;
    uint32_t last_activity_ms;
    uint32_t ux_state_changed_ms;
    uint32_t sleep_after_ms;
    uint32_t settings_refreshed_ms;
} core_context_t;

static const char *const k_version = JOSHU_FIRMWARE_VERSION_STRING;

static core_context_t s_core;
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;
static volatile bool s_running;

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void lock(void)
{
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
}

static void unlock(void)
{
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
}

const char *joshu_core_version_string(void)
{
    return k_version;
}

joshu_state_t joshu_core_state(void)
{
    joshu_state_t copy;
    lock();
    copy = s_core.state;
    unlock();
    return copy;
}

joshu_system_state_t joshu_core_system_state(void)
{
    joshu_system_state_t copy;
    lock();
    copy = s_core.state.system;
    unlock();
    return copy;
}

bool joshu_core_degraded(void)
{
    bool degraded;
    lock();
    degraded = s_core.degraded;
    unlock();
    return degraded;
}

static void set_system_locked(joshu_system_state_t to)
{
    if (!joshu_state_system_transition_allowed(s_core.state.system, to)) {
        ESP_LOGW(TAG, "Refusing system transition %s -> %s",
                 joshu_system_state_name(s_core.state.system),
                 joshu_system_state_name(to));
        return;
    }
    s_core.state.system = to;
}

static void set_character_locked(joshu_char_state_t to)
{
    /* The physical privacy switch owns the character state: while engaged
     * only the privacy avatar may be shown, and it must not be shown while
     * the switch is released. */
    if (joshu_input_mic_privacy_engaged()) {
        to = JOSHU_CHAR_PRIVACY;
    } else if (to == JOSHU_CHAR_PRIVACY) {
        return;
    }

    if (!joshu_state_character_transition_allowed(s_core.state.character, to)) {
        ESP_LOGD(TAG, "Refusing character transition %s -> %s",
                 joshu_character_state_name(s_core.state.character),
                 joshu_character_state_name(to));
        return;
    }
    s_core.state.character = to;
    s_core.ux_state_changed_ms = now_ms();
    joshu_character_set_state(to);
}

/* Public helpers used inside and outside the core event handler. */
static void set_character(joshu_char_state_t to)
{
    lock();
    set_character_locked(to);
    unlock();
}

void joshu_core_note_activity(void)
{
    lock();
    s_core.last_activity_ms = now_ms();
    if (s_core.state.character == JOSHU_CHAR_SLEEP) {
        set_character_locked(JOSHU_CHAR_WAKE);
    }
    unlock();
}

static void push_notification(const char *title, const char *message,
                              notification_category_t category, uint8_t priority)
{
    joshu_notification_t notification = {0};
    notification.id = 0;
    notification.category = category;
    notification.priority = priority;
    notification.dismissed = false;
    snprintf(notification.title, sizeof(notification.title), "%s", title);
    snprintf(notification.message, sizeof(notification.message), "%s", message);
    esp_err_t err = joshu_notifications_push(&notification);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Notification not queued: %s", esp_err_to_name(err));
    }
}

typedef struct {
    char url[JOSHU_SECRET_BROKER_URL_MAX];
    char code[JOSHU_SECRET_PAIR_CODE_MAX];
} pairing_job_t;

static volatile bool s_pairing_active;

static void copy_text(char *dest, size_t dest_size, const char *src)
{
    if (dest == NULL || dest_size == 0) {
        return;
    }
    if (src == NULL) {
        dest[0] = '\0';
        return;
    }
    size_t len = strnlen(src, dest_size - 1);
    memcpy(dest, src, len);
    dest[len] = '\0';
}

static void pairing_task(void *arg)
{
    pairing_job_t *job = (pairing_job_t *)arg;
    esp_err_t err = joshu_groq_pair(job->url, job->code);
    if (err != ESP_OK) {
        joshu_error_event_t event = {0};
        event.subsystem = "pairing";
        event.code = err;
        event.recoverable = true;
        copy_text(event.message, sizeof(event.message), joshu_groq_last_error());
        joshu_events_post(JOSHU_EVT_PAIRING_FAILED, &event, sizeof(event));
    }
    free(job);
    s_pairing_active = false;
    vTaskDelete(NULL);
}

static void maybe_pair_with_laptop(void)
{
    if (joshu_groq_ready() || s_pairing_active) {
        return;
    }
    pairing_job_t *job = calloc(1, sizeof(*job));
    if (job == NULL) {
        return;
    }
    if (joshu_secrets_get_broker(job->url, sizeof(job->url), job->code,
                                 sizeof(job->code)) != ESP_OK ||
        job->url[0] == '\0' || job->code[0] == '\0') {
        free(job);
        return;
    }
    s_pairing_active = true;
    if (xTaskCreate(pairing_task, "joshu_pair", 10240, job, 4, NULL) != pdPASS) {
        s_pairing_active = false;
        free(job);
        ESP_LOGW(TAG, "Pairing task could not start");
    }
}

static bool quiet_hours_active(const joshu_settings_t *settings)
{
    if (settings == NULL || !settings->quiet_hours_enabled) {
        return false;
    }
    time_t now = time(NULL);
    struct tm tm_now;
    if (now < 1600000000 || localtime_r(&now, &tm_now) == NULL) {
        return false;
    }
    return joshu_settings_quiet_hours_active(settings, (uint8_t)tm_now.tm_hour);
}

static void publish_status(void)
{
    joshu_ui_status_t status = {0};
    joshu_settings_t settings;

    joshu_state_t state = joshu_core_state();

    status.wifi_connected = joshu_network_connected();
    status.cloud_connected = joshu_groq_ready() || joshu_cloud_client_connected();
    status.storage_ready = joshu_storage_sdcard_ready();
    status.degraded = state.system == JOSHU_SYS_DEGRADED ||
                      state.system == JOSHU_SYS_ERROR;

    if (joshu_storage_load_settings(&settings) == ESP_OK) {
        if (joshu_input_mic_privacy_engaged()) {
            snprintf(status.status_text, sizeof(status.status_text),
                     "Microphone physically disconnected");
        } else if (!joshu_voice_wake_word_available()) {
            snprintf(status.status_text, sizeof(status.status_text),
                     "Voice unavailable: \"josh\" wake model not installed");
        } else if (!status.wifi_connected) {
            snprintf(status.status_text, sizeof(status.status_text),
                     "Offline: %s", joshu_cloud_client_last_error());
        } else if (!joshu_groq_ready()) {
            snprintf(status.status_text, sizeof(status.status_text),
                     "AI key missing: pair with laptop");
        } else if (!joshu_speech_output_available()) {
            snprintf(status.status_text, sizeof(status.status_text),
                     "Local English TTS engine not selected");
        } else {
            snprintf(status.status_text, sizeof(status.status_text),
                     "Online: Groq assistant ready");
        }
    } else {
        snprintf(status.status_text, sizeof(status.status_text),
                 "Settings unavailable");
    }

    joshu_ui_set_status(&status);
}

static void on_privacy_changed(bool engaged)
{
    joshu_voice_handle_privacy(engaged);
    joshu_board_set_privacy_led(engaged);
    if (engaged) {
        set_character(JOSHU_CHAR_PRIVACY);
    } else {
        set_character(JOSHU_CHAR_IDLE);
    }
    publish_status();
}

static void maybe_present_notification(void)
{
    if (joshu_ui_privacy_active() || joshu_ui_app_active()) {
        return;
    }

    joshu_settings_t settings;
    if (joshu_storage_load_settings(&settings) != ESP_OK) {
        joshu_settings_defaults(&settings);
    }
    if (quiet_hours_active(&settings)) {
        return;
    }

    joshu_notification_t notification;
    if (joshu_notifications_peek(&notification, 1) == 1) {
        esp_err_t err = joshu_ui_show_notification(&notification);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Notification presentation failed: %s", esp_err_to_name(err));
        }
    }
}

static void handle_event(int32_t id, void *data)
{
    switch (id) {
    case JOSHU_EVT_ENCODER_ROTATED:
    case JOSHU_EVT_ENCODER_PRESSED:
    case JOSHU_EVT_ENCODER_LONG_PRESSED:
        joshu_core_note_activity();
        break;

    case JOSHU_EVT_WAKE_WORD_DETECTED:
        if (joshu_input_mic_privacy_engaged()) {
            ESP_LOGW(TAG, "Ignoring wake event: microphone physically disconnected");
            break;
        }
        joshu_core_note_activity();
        set_character(JOSHU_CHAR_WAKE);
        break;

    case JOSHU_EVT_VAD_SPEECH_STARTED:
        set_character(JOSHU_CHAR_LISTENING);
        break;

    case JOSHU_EVT_VAD_SILENCE_TIMEOUT:
        set_character(JOSHU_CHAR_THINKING);
        break;

    case JOSHU_EVT_AI_STREAM_STARTED:
        set_character(JOSHU_CHAR_THINKING);
        break;

    case JOSHU_EVT_TTS_PLAYBACK_STARTED:
        set_character(JOSHU_CHAR_SPEAKING);
        break;

    case JOSHU_EVT_TTS_PLAYBACK_FINISHED:
    case JOSHU_EVT_AI_STREAM_FINISHED:
        joshu_core_note_activity();
        set_character(JOSHU_CHAR_IDLE);
        break;

    case JOSHU_EVT_MIC_PRIVACY_CHANGED: {
        bool engaged = joshu_input_mic_privacy_engaged();
        if (data != NULL) {
            engaged = ((const joshu_privacy_event_t *)data)->muted;
        }
        on_privacy_changed(engaged);
        break;
    }

    case JOSHU_EVT_WIFI_CONNECTED: {
        bool was_degraded;
        lock();
        s_core.network_ok = true;
        s_core.ever_connected = true;
        if (s_core.state.system == JOSHU_SYS_PROVISIONING ||
            s_core.state.system == JOSHU_SYS_CONNECTING) {
            set_system_locked(s_core.degraded ? JOSHU_SYS_DEGRADED : JOSHU_SYS_READY);
        }
        was_degraded = s_core.degraded;
        unlock();

        esp_err_t err = joshu_cloud_session_start();
        lock();
        s_core.cloud_ok = (err == ESP_OK);
        unlock();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Cloud session not available: %s", esp_err_to_name(err));
        }
        maybe_pair_with_laptop();
        if (was_degraded) {
            ESP_LOGI(TAG, "Network restored; device remains in degraded mode");
        }
        publish_status();
        break;
    }

    case JOSHU_EVT_WIFI_DISCONNECTED:
        lock();
        s_core.network_ok = false;
        s_core.cloud_ok = false;
        bool was_connected = s_core.ever_connected;
        unlock();
        (void)joshu_cloud_session_stop();
        if (was_connected) {
            push_notification("Wi-Fi disconnected",
                              "Joshu is offline. Local clock, settings and diagnostics remain available.",
                              NOTIFY_NETWORK_STATUS, 2);
        }
        publish_status();
        break;

    case JOSHU_EVT_CLOUD_ERROR: {
        const joshu_error_event_t *error = (const joshu_error_event_t *)data;
        set_character(JOSHU_CHAR_CONFUSED);
        if (error != NULL) {
            push_notification("Service error", error->message, NOTIFY_SYSTEM_ERROR, 5);
        } else {
            push_notification("Service error",
                              "The cloud service is unavailable. Try again later.",
                              NOTIFY_SYSTEM_ERROR, 5);
        }
        publish_status();
        break;
    }

    case JOSHU_EVT_AI_PROVIDER_READY:
        lock();
        s_core.cloud_ok = true;
        unlock();
        push_notification("AI ready", "Groq key paired and stored in NVS.",
                          NOTIFY_NETWORK_STATUS, 1);
        publish_status();
        break;

    case JOSHU_EVT_PAIRING_FAILED: {
        const joshu_error_event_t *error = (const joshu_error_event_t *)data;
        push_notification("Pairing failed",
                          error != NULL ? error->message
                                        : "Could not pair with the laptop.",
                          NOTIFY_SYSTEM_ERROR, 4);
        publish_status();
        break;
    }

    case JOSHU_EVT_NOTIFICATION_READY:
        maybe_present_notification();
        break;

    case JOSHU_EVT_STORAGE_READY:
        lock();
        s_core.storage_ok = true;
        unlock();
        publish_status();
        break;

    case JOSHU_EVT_STORAGE_FAILED:
        lock();
        s_core.storage_ok = false;
        s_core.degraded = true;
        if (s_core.state.system != JOSHU_SYS_BOOTING) {
            set_system_locked(JOSHU_SYS_DEGRADED);
        }
        unlock();
        publish_status();
        break;

    case JOSHU_EVT_SYSTEM_DEGRADED:
        lock();
        s_core.degraded = true;
        if (s_core.state.system != JOSHU_SYS_BOOTING &&
            s_core.state.system != JOSHU_SYS_ERROR) {
            set_system_locked(JOSHU_SYS_DEGRADED);
        }
        unlock();
        publish_status();
        break;

    default:
        break;
    }
}

static void core_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base != JOSHU_EVENT) {
        return;
    }
    handle_event(id, data);
}

static void core_task(void *arg)
{
    (void)arg;

    while (s_running) {
        uint32_t now = now_ms();

        lock();
        joshu_char_state_t character = s_core.state.character;
        uint32_t changed = s_core.ux_state_changed_ms;
        uint32_t last_activity = s_core.last_activity_ms;
        uint32_t sleep_after = s_core.sleep_after_ms;
        uint32_t settings_refreshed = s_core.settings_refreshed_ms;
        bool ui_home = joshu_ui_at_home_idle();
        unlock();

        if (joshu_input_mic_privacy_engaged()) {
            if (character != JOSHU_CHAR_PRIVACY) {
                set_character(JOSHU_CHAR_PRIVACY);
            }
        } else if (character == JOSHU_CHAR_PRIVACY) {
            /* Privacy avatar must never outlive the physical switch. */
            set_character(JOSHU_CHAR_IDLE);
        } else if (character == JOSHU_CHAR_STARTUP &&
                   (uint32_t)(now - changed) >= STARTUP_ANIMATION_MS) {
            set_character(JOSHU_CHAR_IDLE);
        } else if (character == JOSHU_CHAR_WAKE &&
                   (uint32_t)(now - changed) >= WAKE_ANIMATION_MS &&
                   !joshu_voice_listening()) {
            set_character(JOSHU_CHAR_IDLE);
        } else if (character == JOSHU_CHAR_CONFUSED &&
                   (uint32_t)(now - changed) >= CONFUSED_TIMEOUT_MS) {
            set_character(JOSHU_CHAR_IDLE);
        } else if (character == JOSHU_CHAR_IDLE && ui_home &&
                   sleep_after > 0 &&
                   (uint32_t)(now - last_activity) >= sleep_after) {
            set_character(JOSHU_CHAR_SLEEP);
        }

        if ((uint32_t)(now - settings_refreshed) >= SETTINGS_REFRESH_MS) {
            joshu_settings_t settings;
            if (joshu_storage_load_settings(&settings) == ESP_OK) {
                lock();
                s_core.sleep_after_ms = settings.character_sleep_ms;
                s_core.settings_refreshed_ms = now;
                unlock();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(CORE_TICK_MS));
    }

    s_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t joshu_core_init(void)
{
    if (s_lock != NULL) {
        return ESP_OK;
    }

    memset(&s_core, 0, sizeof(s_core));
    joshu_state_init(&s_core.state);
    s_core.boot_ms = now_ms();
    s_core.last_activity_ms = s_core.boot_ms;
    s_core.ux_state_changed_ms = s_core.boot_ms;

    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Initialising %s firmware %s", JOSHU_DEVICE_NAME, k_version);

    esp_err_t err = joshu_diagnostics_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Diagnostics init failed: %s", esp_err_to_name(err));
    }

    /* NVS and settings are required: without them every screen would lie
     * about persistence. Everything else degrades. */
    err = joshu_storage_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Storage init failed: %s", esp_err_to_name(err));
        return err;
    }
    s_core.storage_ok = joshu_storage_sdcard_ready();

    (void)joshu_groq_init();

    joshu_settings_t settings;
    if (joshu_storage_load_settings(&settings) != ESP_OK) {
        joshu_settings_defaults(&settings);
    }
    s_core.sleep_after_ms = settings.character_sleep_ms;
    s_core.settings_refreshed_ms = s_core.boot_ms;

    /* Default event loop and network interfaces come before the UI so that
     * Wi-Fi state changes can be observed during boot. No station connection
     * is attempted here; joshu_network_start() owns that later step. */
    err = joshu_network_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Network unavailable: %s", esp_err_to_name(err));
        s_core.degraded = true;
    }

    err = joshu_display_init();
    if (err == ESP_OK) {
        s_core.display_ok = joshu_display_ready(JOSHU_DISPLAY_MAIN);
    } else {
        ESP_LOGW(TAG, "Main display unavailable: %s", esp_err_to_name(err));
    }
    if (!s_core.display_ok && s_core.storage_ok) {
        s_core.degraded = true;
    }

    err = joshu_input_init();
    s_core.input_ok = (err == ESP_OK);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Input unavailable: %s", esp_err_to_name(err));
        s_core.degraded = true;
    }

    err = joshu_audio_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Audio unavailable: %s", esp_err_to_name(err));
        s_core.degraded = true;
    } else {
        joshu_audio_set_volume(settings.volume_percent);
    }

    /* If privacy is already engaged at boot, never flash the startup avatar:
     * the round panel must show only the privacy avatar from the first frame. */
    if (joshu_input_mic_privacy_engaged()) {
        s_core.state.character = JOSHU_CHAR_PRIVACY;
        s_core.ux_state_changed_ms = now_ms();
        joshu_character_set_state(JOSHU_CHAR_PRIVACY);
    }

    err = joshu_character_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Character renderer unavailable: %s", esp_err_to_name(err));
        s_core.degraded = true;
    }

    err = joshu_apps_init();
    if (err != ESP_OK) {
        return err;
    }

    err = joshu_notifications_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Notifications unavailable: %s", esp_err_to_name(err));
    }

    if (s_core.display_ok) {
        err = joshu_ui_init();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "UI unavailable: %s", esp_err_to_name(err));
            s_core.display_ok = false;
            s_core.degraded = true;
        }
    }

    err = joshu_voice_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Voice init failed: %s", esp_err_to_name(err));
    }
    s_core.voice_ok = joshu_voice_wake_word_available();

    err = joshu_cloud_client_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Cloud client init failed: %s", esp_err_to_name(err));
    }
    s_core.cloud_ok = joshu_cloud_client_connected();

    err = joshu_ota_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "OTA init failed: %s", esp_err_to_name(err));
    }

    /* The device is usable locally even when every optional subsystem is
     * absent; only a display failure is reported as a degraded local UI. */
    if (!s_core.display_ok || !s_core.storage_ok) {
        s_core.degraded = true;
    }
    if (s_core.degraded) {
        ESP_LOGW(TAG, "Local startup completed in degraded mode");
        joshu_diagnostics_report("core", ESP_ERR_INVALID_STATE, JOSHU_SEV_WARNING, true,
                                 "degraded local startup");
    }

    return ESP_OK;
}

esp_err_t joshu_core_start(void)
{
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_core.started) {
        return ESP_OK;
    }

    esp_err_t err = esp_event_handler_register(JOSHU_EVENT, ESP_EVENT_ANY_ID,
                                               core_event_handler, NULL);
    if (err != ESP_OK) {
        return err;
    }
    (void)joshu_events_register_logging();

    if (s_core.input_ok) {
        err = joshu_input_start();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Input task not started: %s", esp_err_to_name(err));
        }
    }

    if (s_core.display_ok) {
        err = joshu_ui_start();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "UI task not started: %s", esp_err_to_name(err));
        }
    }

    err = joshu_character_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Character task not started: %s", esp_err_to_name(err));
    }

    /* Provisioning or station connection is handled by the network manager.
     * A backend that is not deployed leaves the device offline by design. */
    err = joshu_network_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Network start failed: %s", esp_err_to_name(err));
    }

    if (s_core.voice_ok) {
        err = joshu_voice_start();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Voice capture not started: %s", esp_err_to_name(err));
        }
    } else {
        ESP_LOGW(TAG, "Voice capture disabled: \"josh\" wake-word model unavailable");
    }

    lock();
    if (!s_core.storage_ok || !s_core.display_ok) {
        s_core.degraded = true;
        set_system_locked(JOSHU_SYS_DEGRADED);
    } else if (joshu_network_connected()) {
        set_system_locked(JOSHU_SYS_READY);
    } else if (joshu_network_has_credentials()) {
        set_system_locked(JOSHU_SYS_CONNECTING);
    } else {
        set_system_locked(JOSHU_SYS_PROVISIONING);
    }
    unlock();

    /* The image works well enough to keep. Marking it valid cancels the
     * bootloader rollback the next time the device boots an OTA slot. */
    (void)joshu_ota_mark_app_valid();

    s_running = true;
    BaseType_t ok = xTaskCreate(core_task, "joshu_core", CORE_TASK_STACK, NULL,
                                CORE_TASK_PRIORITY, &s_task);
    if (ok != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }

    s_core.started = true;
    publish_status();
    (void)joshu_events_post_simple(JOSHU_EVT_BOOT_COMPLETE);
    ESP_LOGI(TAG, "Boot complete: system=%s, degraded=%s",
             joshu_system_state_name(joshu_core_system_state()),
             s_core.degraded ? "yes" : "no");
    return ESP_OK;
}

esp_err_t joshu_core_stop(void)
{
    if (!s_core.started) {
        return ESP_OK;
    }

    s_running = false;
    while (s_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    (void)joshu_voice_stop();
    (void)joshu_cloud_session_stop();
    (void)joshu_network_stop();
    (void)joshu_ui_stop();
    (void)joshu_character_stop();
    (void)joshu_input_stop();
    (void)joshu_audio_deinit();

    esp_event_handler_unregister(JOSHU_EVENT, ESP_EVENT_ANY_ID, core_event_handler);
    s_core.started = false;
    return ESP_OK;
}
