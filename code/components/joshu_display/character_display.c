#include "joshu_panel.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "joshu/app_config.h"
#include "joshu_board_pins.h"

static const char *TAG = "joshu_char_display";

typedef struct {
    uint8_t cmd;
    uint8_t data[16];
    uint8_t len;
    uint16_t delay_ms;
} lcd_init_cmd_t;

static const lcd_init_cmd_t s_init_cmds[] = {
    {0xEF, {0}, 0, 0},
    {0xEB, {0x14}, 1, 0},
    {0xFE, {0}, 0, 0},
    {0xEF, {0}, 0, 0},
    {0xEB, {0x14}, 1, 0},
    {0x84, {0x40}, 1, 0},
    {0x85, {0xFF}, 1, 0},
    {0x86, {0xFF}, 1, 0},
    {0x87, {0xFF}, 1, 0},
    {0x88, {0x0A}, 1, 0},
    {0x89, {0x21}, 1, 0},
    {0x8A, {0x00}, 1, 0},
    {0x8B, {0x80}, 1, 0},
    {0x8C, {0x01}, 1, 0},
    {0x8D, {0x01}, 1, 0},
    {0x8E, {0xFF}, 1, 0},
    {0x8F, {0xFF}, 1, 0},
    {0xB6, {0x00, 0x00}, 2, 0},
    {0x36, {0x48}, 1, 0},
    {0x3A, {0x55}, 1, 0},
    {0x90, {0x08, 0x08, 0x08, 0x08}, 4, 0},
    {0xBD, {0x06}, 1, 0},
    {0xBC, {0x00}, 1, 0},
    {0xFF, {0x60, 0x01, 0x04}, 3, 0},
    {0xC3, {0x13}, 1, 0},
    {0xC4, {0x13}, 1, 0},
    {0xC9, {0x22}, 1, 0},
    {0xBE, {0x11}, 1, 0},
    {0xE1, {0x10, 0x0E}, 2, 0},
    {0xDF, {0x21, 0x0C, 0x02}, 3, 0},
    {0xF0, {0x45, 0x09, 0x08, 0x08, 0x26, 0x2A}, 6, 0},
    {0xF1, {0x43, 0x70, 0x72, 0x36, 0x37, 0x6F}, 6, 0},
    {0xF2, {0x45, 0x09, 0x08, 0x08, 0x26, 0x2A}, 6, 0},
    {0xF3, {0x43, 0x70, 0x72, 0x36, 0x37, 0x6F}, 6, 0},
    {0xED, {0x1B, 0x0B}, 2, 0},
    {0xAE, {0x77}, 1, 0},
    {0xCD, {0x63}, 1, 0},
    {0x70, {0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03}, 9, 0},
    {0xE8, {0x34}, 1, 0},
    {0x62, {0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x07, 0x3C, 0x3E, 0x09}, 10, 0},
    {0x63, {0x3C}, 1, 0},
    {0x64, {0x3E}, 1, 0},
    {0x65, {0x78}, 1, 0},
    {0x66, {0x3E}, 1, 0},
    {0x67, {0x78}, 1, 0},
    {0x68, {0x3C}, 1, 0},
    {0x69, {0x3E}, 1, 0},
    {0x6A, {0x78}, 1, 0},
    {0x6B, {0x3E}, 1, 0},
    {0x6C, {0x78}, 1, 0},
    {0x6D, {0x3C}, 1, 0},
    {0x6E, {0x3E}, 1, 0},
    {0x6F, {0x78}, 1, 0},
    {0xBE, {0x00}, 1, 0},
    {0xE8, {0x00}, 1, 0},
    {0xE9, {0x00}, 1, 0},
    {0xEA, {0x00}, 1, 0},
    {0xEB, {0x00}, 1, 0},
    {0xEC, {0x00}, 1, 0},
    {0xED, {0x44}, 1, 0},
    {0xE3, {0x00}, 1, 0},
    {0xE4, {0x00}, 1, 0},
    {0xE5, {0x00}, 1, 0},
    {0xE6, {0x00}, 1, 0},
    {0xE7, {0x00}, 1, 0},
    {0x11, {0}, 0, 120},
    {0x29, {0}, 0, 20},
};

static esp_err_t send_init_cmds(esp_lcd_panel_io_handle_t io,
                                const lcd_init_cmd_t *cmds, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        esp_err_t err = esp_lcd_panel_io_tx_param(io, cmds[i].cmd,
                                                  cmds[i].len ? cmds[i].data : NULL,
                                                  cmds[i].len);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Command 0x%02X failed: %s", cmds[i].cmd, esp_err_to_name(err));
            return err;
        }
        if (cmds[i].delay_ms > 0) {
            vTaskDelay(pdMS_TO_TICKS(cmds[i].delay_ms));
        }
    }
    return ESP_OK;
}

esp_err_t joshu_panel_character_init(joshu_panel_t *panel)
{
    if (panel == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(panel, 0, sizeof(*panel));
    panel->id = JOSHU_DISPLAY_CHARACTER;

    spi_bus_config_t buscfg = {
        .mosi_io_num = JOSHU_PIN_ROUND_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = JOSHU_PIN_ROUND_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = JOSHU_CHARACTER_PANEL_SIZE * 80 * sizeof(uint16_t),
    };
    esp_err_t err = spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "SPI3 init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = JOSHU_PIN_ROUND_CS,
        .dc_gpio_num = JOSHU_PIN_ROUND_DC,
        .spi_mode = 0,
        .pclk_hz = JOSHU_CHARACTER_SPI_HZ,
        .trans_queue_depth = 10,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .on_color_trans_done = NULL,
        .user_ctx = NULL,
        .flags = {
            .dc_low_on_data = 0,
            .octal_mode = 0,
            .lsb_first = 0,
        },
    };
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI3_HOST, &io_config, &panel->io);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Character panel IO creation failed: %s", esp_err_to_name(err));
        return err;
    }

    if (JOSHU_PIN_ROUND_RST >= 0) {
        gpio_config_t rst = {
            .pin_bit_mask = 1ULL << JOSHU_PIN_ROUND_RST,
            .mode = GPIO_MODE_OUTPUT,
        };
        ESP_RETURN_ON_ERROR(gpio_config(&rst), TAG, "RST config failed");
        gpio_set_level(JOSHU_PIN_ROUND_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(JOSHU_PIN_ROUND_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(120));
    }

    err = send_init_cmds(panel->io, s_init_cmds, sizeof(s_init_cmds) / sizeof(s_init_cmds[0]));
    if (err != ESP_OK) {
        return err;
    }

    /* GC9A01 modules commonly require colour inversion. */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(panel->io, 0x21, NULL, 0), TAG,
                        "Inversion command failed");

    panel->width = JOSHU_CHARACTER_PANEL_SIZE;
    panel->height = JOSHU_CHARACTER_PANEL_SIZE;
    panel->rotation = 0;
    panel->inverted = true;
    panel->ready = true;

    ESP_LOGI(TAG, "Character display ready (%ux%u)", panel->width, panel->height);
    return ESP_OK;
}
