#include "joshu_input.h"
#include "joshu_input_math.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "joshu_board.h"
#include "joshu_board_pins.h"
#include "joshu_events.h"

static const char *TAG = "joshu_input";

#define ENCODER_TASK_STACK 3072
#define ENCODER_TASK_PRIORITY 5
#define ENCODER_POLL_MS 5
#define ENCODER_STEPS_PER_DETENT 2
#define BUTTON_LONG_PRESS_MS 800
#define BUTTON_DEBOUNCE_MS 30

static TaskHandle_t s_task;
static volatile bool s_running;
static joshu_encoder_state_t s_encoder;
static joshu_button_state_t s_button;
static portMUX_TYPE s_isr_lock = portMUX_INITIALIZER_UNLOCKED;
static volatile int32_t s_isr_steps;
static volatile uint8_t s_last_ab;

static bool s_privacy_engaged;
static bool s_aux_pressed;

static const int8_t s_quadrature_table[16] = {
    0, -1, 1, 0,
    1, 0, 0, -1,
    -1, 0, 0, 1,
    0, 1, -1, 0,
};

static void IRAM_ATTR encoder_isr(void *arg)
{
    (void)arg;
    uint8_t a = (uint8_t)gpio_get_level((gpio_num_t)JOSHU_PIN_ENCODER_A);
    uint8_t b = (uint8_t)gpio_get_level((gpio_num_t)JOSHU_PIN_ENCODER_B);
    uint8_t state = (uint8_t)((a << 1) | b);
    uint8_t index = (uint8_t)((s_last_ab << 2) | state);

    portENTER_CRITICAL_ISR(&s_isr_lock);
    int8_t transition = s_quadrature_table[index & 0x0F];
    s_isr_steps += transition;
    s_last_ab = state;
    portEXIT_CRITICAL_ISR(&s_isr_lock);
}

esp_err_t joshu_input_init(void)
{
    if (JOSHU_PIN_ENCODER_A < 0 || JOSHU_PIN_ENCODER_B < 0 || JOSHU_PIN_ENCODER_BTN < 0) {
        ESP_LOGE(TAG, "Encoder pins are not assigned");
        return ESP_ERR_INVALID_STATE;
    }

    gpio_config_t encoder_cfg = {
        .pin_bit_mask = (1ULL << JOSHU_PIN_ENCODER_A) | (1ULL << JOSHU_PIN_ENCODER_B) |
                        (1ULL << JOSHU_PIN_ENCODER_BTN) | (1ULL << JOSHU_PIN_PRIVACY_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&encoder_cfg);
    if (err != ESP_OK) {
        return err;
    }

    err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    gpio_set_intr_type((gpio_num_t)JOSHU_PIN_ENCODER_A, GPIO_INTR_ANYEDGE);
    gpio_set_intr_type((gpio_num_t)JOSHU_PIN_ENCODER_B, GPIO_INTR_ANYEDGE);
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add((gpio_num_t)JOSHU_PIN_ENCODER_A, encoder_isr, NULL),
                        TAG, "Encoder A ISR add failed");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add((gpio_num_t)JOSHU_PIN_ENCODER_B, encoder_isr, NULL),
                        TAG, "Encoder B ISR add failed");

    uint8_t a = (uint8_t)gpio_get_level((gpio_num_t)JOSHU_PIN_ENCODER_A);
    uint8_t b = (uint8_t)gpio_get_level((gpio_num_t)JOSHU_PIN_ENCODER_B);
    s_last_ab = (uint8_t)((a << 1) | b);

    joshu_encoder_state_init(&s_encoder, ENCODER_STEPS_PER_DETENT);
    joshu_button_state_init(&s_button);

    s_privacy_engaged = joshu_board_privacy_button_pressed();
    s_aux_pressed = false;
    joshu_board_set_privacy_led(s_privacy_engaged);

    ESP_LOGI(TAG, "Input initialised; microphone privacy %s",
             s_privacy_engaged ? "ENGAGED (physical disconnect)" : "not engaged");
    return ESP_OK;
}

static void emit_encoder_rotation(void)
{
    int32_t steps;
    portENTER_CRITICAL(&s_isr_lock);
    steps = s_isr_steps;
    s_isr_steps = 0;
    portEXIT_CRITICAL(&s_isr_lock);

    while (steps > 0) {
        int32_t detents = joshu_encoder_feed(&s_encoder, 1);
        for (int32_t i = 0; i < detents; ++i) {
            joshu_encoder_event_t evt = {.delta = 1};
            joshu_events_post(JOSHU_EVT_ENCODER_ROTATED, &evt, sizeof(evt));
        }
        steps--;
    }
    while (steps < 0) {
        int32_t detents = joshu_encoder_feed(&s_encoder, -1);
        for (int32_t i = 0; i < detents; ++i) {
            joshu_encoder_event_t evt = {.delta = -1};
            joshu_events_post(JOSHU_EVT_ENCODER_ROTATED, &evt, sizeof(evt));
        }
        steps++;
    }
}

static void update_privacy(void)
{
    bool engaged = joshu_board_privacy_button_pressed();
    if (engaged == s_privacy_engaged) {
        return;
    }
    s_privacy_engaged = engaged;
    joshu_board_set_privacy_led(engaged);
    joshu_privacy_event_t evt = {.muted = engaged};
    joshu_events_post(JOSHU_EVT_MIC_PRIVACY_CHANGED, &evt, sizeof(evt));
    ESP_LOGW(TAG, "Microphone privacy %s", engaged ? "ENGAGED" : "released");
}

static void input_task(void *arg)
{
    (void)arg;
    uint32_t last_raw_ms = 0;
    bool last_raw = gpio_get_level((gpio_num_t)JOSHU_PIN_ENCODER_BTN) == 0;
    bool stable = last_raw;

    while (s_running) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);

        emit_encoder_rotation();
        update_privacy();

        bool raw = gpio_get_level((gpio_num_t)JOSHU_PIN_ENCODER_BTN) == 0;
        if (raw != last_raw) {
            last_raw = raw;
            last_raw_ms = now;
        }
        if ((uint32_t)(now - last_raw_ms) >= BUTTON_DEBOUNCE_MS && raw != stable) {
            stable = raw;
            joshu_button_event_t event = joshu_button_update(&s_button, stable, now,
                                                             BUTTON_LONG_PRESS_MS);
            if (event == JOSHU_BTN_SHORT_PRESS) {
                joshu_events_post_simple(JOSHU_EVT_ENCODER_PRESSED);
            } else if (event == JOSHU_BTN_LONG_PRESS) {
                joshu_events_post_simple(JOSHU_EVT_ENCODER_LONG_PRESSED);
            }
            if (event != JOSHU_BTN_NONE) {
                joshu_events_post_simple(JOSHU_EVT_USER_ACTIVITY);
            }
        }

        s_aux_pressed = joshu_input_aux_button_pressed();
        vTaskDelay(pdMS_TO_TICKS(ENCODER_POLL_MS));
    }

    s_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t joshu_input_start(void)
{
    if (s_task != NULL) {
        return ESP_OK;
    }
    s_running = true;
    BaseType_t ok = xTaskCreate(input_task, "joshu_input", ENCODER_TASK_STACK, NULL,
                                ENCODER_TASK_PRIORITY, &s_task);
    if (ok != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t joshu_input_stop(void)
{
    if (s_task == NULL) {
        return ESP_OK;
    }
    s_running = false;
    while (s_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return ESP_OK;
}

bool joshu_input_mic_privacy_engaged(void)
{
    /* Always read the physical switch: a cached flag must never be the
     * privacy boundary. */
    return joshu_board_privacy_button_pressed();
}

bool joshu_input_aux_button_pressed(void)
{
    return gpio_get_level((gpio_num_t)JOSHU_PIN_PRIVACY_BTN) == 0;
}
