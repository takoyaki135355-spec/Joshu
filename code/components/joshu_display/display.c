#include "joshu_display.h"
#include "joshu_panel.h"

#include <string.h>

#include "driver/ledc.h"
#include "esp_log.h"

#include "joshu_board_pins.h"

static const char *TAG = "joshu_display";

static joshu_panel_t s_main;
static joshu_panel_t s_character;
static bool s_backlight_ready;

static esp_err_t backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer);
    if (err != ESP_OK) {
        return err;
    }

    ledc_channel_config_t channel = {
        .gpio_num = JOSHU_PIN_MAIN_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = (ledc_channel_t)JOSHU_MAIN_BACKLIGHT_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&channel);
    if (err == ESP_OK) {
        s_backlight_ready = true;
    }
    return err;
}

esp_err_t joshu_display_init(void)
{
    esp_err_t main_err = joshu_panel_main_init(&s_main);
    if (main_err != ESP_OK) {
        ESP_LOGE(TAG, "Main display init failed: %s", esp_err_to_name(main_err));
        return main_err;
    }

    esp_err_t backlight_err = backlight_init();
    if (backlight_err != ESP_OK) {
        ESP_LOGW(TAG, "Backlight init failed: %s", esp_err_to_name(backlight_err));
    } else {
        joshu_display_set_backlight(60);
    }

    esp_err_t char_err = joshu_panel_character_init(&s_character);
    if (char_err != ESP_OK) {
        /* The character panel is optional for local clock/settings use. */
        ESP_LOGW(TAG, "Character display init failed: %s", esp_err_to_name(char_err));
    }

    return ESP_OK;
}

bool joshu_display_ready(joshu_display_id_t id)
{
    const joshu_panel_t *panel = (id == JOSHU_DISPLAY_MAIN) ? &s_main : &s_character;
    return panel->ready;
}

uint16_t joshu_display_width(joshu_display_id_t id)
{
    const joshu_panel_t *panel = (id == JOSHU_DISPLAY_MAIN) ? &s_main : &s_character;
    return panel->width;
}

uint16_t joshu_display_height(joshu_display_id_t id)
{
    const joshu_panel_t *panel = (id == JOSHU_DISPLAY_MAIN) ? &s_main : &s_character;
    return panel->height;
}

esp_err_t joshu_display_set_backlight(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    if (!s_backlight_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    uint32_t duty = ((uint32_t)percent * 255U) / 100U;
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE,
                                  (ledc_channel_t)JOSHU_MAIN_BACKLIGHT_LEDC_CHANNEL, duty);
    if (err != ESP_OK) {
        return err;
    }
    return ledc_update_duty(LEDC_LOW_SPEED_MODE,
                            (ledc_channel_t)JOSHU_MAIN_BACKLIGHT_LEDC_CHANNEL);
}

esp_err_t joshu_display_set_backlight_for(joshu_display_id_t id, uint8_t percent)
{
    if (id == JOSHU_DISPLAY_MAIN) {
        return joshu_display_set_backlight(percent);
    }
    /* The round module's backlight, if any, is not wired in the current BOM
     * definition. Report rather than pretend. */
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t joshu_display_main_flush(const void *pixels, size_t bytes)
{
    if (!s_main.ready) {
        return ESP_ERR_INVALID_STATE;
    }
    size_t expected = (size_t)s_main.width * s_main.height * sizeof(uint16_t);
    if (bytes != expected) {
        return ESP_ERR_INVALID_SIZE;
    }
    return joshu_panel_blit(&s_main, 0, 0, s_main.width, s_main.height,
                            (const uint16_t *)pixels);
}

esp_err_t joshu_display_character_blit_rgb565(uint16_t x, uint16_t y,
                                              uint16_t width, uint16_t height,
                                              const uint16_t *pixels)
{
    if (!s_character.ready) {
        return ESP_ERR_INVALID_STATE;
    }
    return joshu_panel_blit(&s_character, x, y, width, height, pixels);
}

esp_err_t joshu_display_fill(joshu_display_id_t id, uint16_t color)
{
    joshu_panel_t *panel = (id == JOSHU_DISPLAY_MAIN) ? &s_main : &s_character;
    if (!panel->ready) {
        return ESP_ERR_INVALID_STATE;
    }
    return joshu_panel_fill(panel, color);
}
