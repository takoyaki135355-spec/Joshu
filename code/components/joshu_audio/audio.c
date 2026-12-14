#include "joshu_audio.h"
#include "joshu_audio_convert.h"

#include <math.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"

#include "joshu/app_config.h"
#include "joshu_board_pins.h"
#include "joshu_diagnostics.h"
#include "joshu_input.h"

static const char *TAG = "joshu_audio";

#define CAPTURE_TASK_STACK 4096
#define CAPTURE_TASK_PRIORITY 10
#define CAPTURE_RING_SAMPLES (JOSHU_AUDIO_SAMPLE_RATE * 2)

static i2s_chan_handle_t s_rx;
static i2s_chan_handle_t s_tx;
static RingbufHandle_t s_ring;
static TaskHandle_t s_capture_task;
static volatile bool s_capture_running;
static volatile bool s_capture_enabled;
static uint8_t s_volume = 70;
static bool s_initialised;

static esp_err_t configure_rx(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = JOSHU_AUDIO_BLOCK_SAMPLES;
    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &s_rx);
    if (err != ESP_OK) {
        return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(JOSHU_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)JOSHU_PIN_MIC_SCK,
            .ws = (gpio_num_t)JOSHU_PIN_MIC_WS,
            .dout = I2S_GPIO_UNUSED,
            .din = (gpio_num_t)JOSHU_PIN_MIC_SD,
            .invert_flags = {false,
                             false,
                             false},
        },
    };
    err = i2s_channel_init_std_mode(s_rx, &std_cfg);
    if (err != ESP_OK) {
        return err;
    }
    return ESP_OK;
}

static esp_err_t configure_tx(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = JOSHU_AUDIO_BLOCK_SAMPLES;
    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, NULL);
    if (err != ESP_OK) {
        return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(JOSHU_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)JOSHU_PIN_SPK_BCLK,
            .ws = (gpio_num_t)JOSHU_PIN_SPK_LRC,
            .dout = (gpio_num_t)JOSHU_PIN_SPK_DIN,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {false,
                             false,
                             false},
        },
    };
    err = i2s_channel_init_std_mode(s_tx, &std_cfg);
    if (err != ESP_OK) {
        return err;
    }

    gpio_config_t amp = {
        .pin_bit_mask = 1ULL << JOSHU_PIN_SPK_SD,
        .mode = GPIO_MODE_OUTPUT,
    };
    err = gpio_config(&amp);
    if (err != ESP_OK) {
        return err;
    }
    gpio_set_level((gpio_num_t)JOSHU_PIN_SPK_SD, 0);
    return ESP_OK;
}

esp_err_t joshu_audio_init(void)
{
    if (s_initialised) {
        return ESP_OK;
    }

    s_ring = xRingbufferCreate(CAPTURE_RING_SAMPLES * sizeof(int16_t), RINGBUF_TYPE_BYTEBUF);
    if (s_ring == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = configure_rx();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S RX init failed: %s", esp_err_to_name(err));
        return err;
    }
    err = configure_tx();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S TX init failed: %s", esp_err_to_name(err));
        return err;
    }

    s_initialised = true;
    return ESP_OK;
}

esp_err_t joshu_audio_deinit(void)
{
    joshu_audio_capture_stop();
    if (s_rx != NULL) {
        i2s_del_channel(s_rx);
        s_rx = NULL;
    }
    if (s_tx != NULL) {
        i2s_del_channel(s_tx);
        s_tx = NULL;
    }
    if (s_ring != NULL) {
        vRingbufferDelete(s_ring);
        s_ring = NULL;
    }
    s_initialised = false;
    return ESP_OK;
}

static void capture_task(void *arg)
{
    (void)arg;
    int16_t block[JOSHU_AUDIO_BLOCK_SAMPLES];

    while (s_capture_running) {
        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(s_rx, block, sizeof(block), &bytes_read,
                                         pdMS_TO_TICKS(100));
        if (err != ESP_OK || bytes_read == 0) {
            continue;
        }

        /* Defence in depth: never place samples in the ring when the physical
         * privacy switch is engaged. */
        if (joshu_input_mic_privacy_engaged()) {
            memset(block, 0, sizeof(block));
            continue;
        }

        if (xRingbufferSend(s_ring, block, bytes_read, 0) != pdTRUE) {
            /* Drop the oldest block and retry once. */
            size_t dropped = 0;
            void *old = xRingbufferReceiveUpTo(s_ring, &dropped, 0, bytes_read);
            if (old != NULL) {
                vRingbufferReturnItem(s_ring, old);
            }
            if (xRingbufferSend(s_ring, block, bytes_read, 0) != pdTRUE) {
                joshu_diagnostics_note_queue_overflow("audio_rx");
            }
        }
    }

    s_capture_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t joshu_audio_capture_start(void)
{
    if (!s_initialised || s_rx == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (joshu_input_mic_privacy_engaged()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_capture_enabled) {
        return ESP_OK;
    }

    esp_err_t err = i2s_channel_enable(s_rx);
    if (err != ESP_OK) {
        return err;
    }
    joshu_audio_flush();

    s_capture_running = true;
    if (s_capture_task == NULL) {
        BaseType_t ok = xTaskCreate(capture_task, "joshu_audio_rx", CAPTURE_TASK_STACK, NULL,
                                    CAPTURE_TASK_PRIORITY, &s_capture_task);
        if (ok != pdPASS) {
            s_capture_running = false;
            i2s_channel_disable(s_rx);
            return ESP_ERR_NO_MEM;
        }
    }
    s_capture_enabled = true;
    return ESP_OK;
}

esp_err_t joshu_audio_capture_stop(void)
{
    if (!s_initialised || s_rx == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    s_capture_enabled = false;
    s_capture_running = false;

    /* Disable before waiting for the task so a blocked read returns. */
    i2s_channel_disable(s_rx);
    while (s_capture_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return ESP_OK;
}

bool joshu_audio_capture_active(void)
{
    return s_capture_enabled;
}

void joshu_audio_flush(void)
{
    if (s_ring == NULL) {
        return;
    }
    size_t size = 0;
    void *item = NULL;
    while ((item = xRingbufferReceiveUpTo(s_ring, &size, 0, 4096)) != NULL) {
        vRingbufferReturnItem(s_ring, item);
    }
}

esp_err_t joshu_audio_read(int16_t *samples, size_t max_samples, size_t *out_samples,
                           uint32_t timeout_ms)
{
    if (samples == NULL || max_samples == 0 || out_samples == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_samples = 0;
    if (!s_initialised || s_ring == NULL || !s_capture_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    if (joshu_input_mic_privacy_engaged()) {
        joshu_audio_flush();
        return ESP_ERR_INVALID_STATE;
    }

    size_t wanted_bytes = max_samples * sizeof(int16_t);
    size_t received = 0;
    void *item = xRingbufferReceiveUpTo(s_ring, &received, pdMS_TO_TICKS(timeout_ms),
                                        wanted_bytes);
    if (item == NULL) {
        return ESP_ERR_TIMEOUT;
    }

    size_t copy_bytes = received < wanted_bytes ? received : wanted_bytes;
    memcpy(samples, item, copy_bytes);
    vRingbufferReturnItem(s_ring, item);
    *out_samples = copy_bytes / sizeof(int16_t);
    return ESP_OK;
}

esp_err_t joshu_audio_play_pcm(const int16_t *pcm, size_t samples, uint32_t timeout_ms)
{
    if (pcm == NULL || samples == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialised || s_tx == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    bool restart_capture = s_capture_enabled;
    if (restart_capture) {
        joshu_audio_capture_stop();
    }

    gpio_set_level((gpio_num_t)JOSHU_PIN_SPK_SD, 1);
    esp_err_t err = i2s_channel_enable(s_tx);

    int16_t block[JOSHU_AUDIO_BLOCK_SAMPLES * 2];
    size_t offset = 0;
    while (err == ESP_OK && offset < samples) {
        size_t chunk = samples - offset;
        if (chunk > JOSHU_AUDIO_BLOCK_SAMPLES) {
            chunk = JOSHU_AUDIO_BLOCK_SAMPLES;
        }
        joshu_audio_mono_to_stereo_scaled(&pcm[offset], chunk, block, s_volume);
        size_t written = 0;
        err = i2s_channel_write(s_tx, block, chunk * 2 * sizeof(int16_t), &written,
                                pdMS_TO_TICKS(timeout_ms));
        offset += chunk;
    }

    i2s_channel_disable(s_tx);
    gpio_set_level((gpio_num_t)JOSHU_PIN_SPK_SD, 0);
    vTaskDelay(pdMS_TO_TICKS(60));

    if (restart_capture && !joshu_input_mic_privacy_engaged()) {
        joshu_audio_capture_start();
    }
    return err;
}

esp_err_t joshu_audio_play_tone(uint16_t frequency_hz, uint16_t duration_ms)
{
    if (frequency_hz == 0 || duration_ms == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t total = (size_t)((uint32_t)JOSHU_AUDIO_SAMPLE_RATE * duration_ms / 1000U);
    int16_t pcm[512];
    size_t generated = 0;
    esp_err_t err = ESP_OK;

    while (generated < total && err == ESP_OK) {
        size_t chunk = total - generated;
        if (chunk > 512) {
            chunk = 512;
        }
        for (size_t i = 0; i < chunk; ++i) {
            float phase = 2.0f * (float)M_PI * frequency_hz *
                          (float)(generated + i) / (float)JOSHU_AUDIO_SAMPLE_RATE;
            pcm[i] = (int16_t)(sinf(phase) * 6000.0f);
        }
        err = joshu_audio_play_pcm(pcm, chunk, 2000);
        generated += chunk;
    }
    return err;
}

esp_err_t joshu_audio_set_volume(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    s_volume = percent;
    return ESP_OK;
}

uint8_t joshu_audio_volume(void)
{
    return s_volume;
}
