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

static const char *TAG = "joshu_main_display";

typedef struct {
    uint8_t cmd;
    uint8_t data[16];
    uint8_t len;
    uint16_t delay_ms;
} lcd_init_cmd_t;

/* ILI9488-class 3.5" SPI panel. The exact module, colour order and inversion
 * remain PLACEHOLDERS from the BOM; verify against the physical panel. */
static const lcd_init_cmd_t s_init_cmds[] = {
    {0xE0, {0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F}, 15, 0},
    {0xE1, {0x00, 0x1C, 0x1E, 0x22, 0x0F, 0x12, 0x24, 0x24, 0x27, 0x06, 0x12, 0x12, 0x1A, 0x1B, 0x0F}, 15, 0},
    {0xC0, {0x17, 0x15}, 2, 0},
    {0xC1, {0x41}, 1, 0},
    {0xC5, {0x00, 0x12, 0x80}, 3, 0},
    {0x36, {0x28}, 1, 0}, /* landscape, BGR */
    {0x3A, {0x55}, 1, 0}, /* 16 bits/pixel */
    {0xB0, {0x00}, 1, 0},
    {0xB1, {0xA0}, 1, 0},
    {0xB4, {0x02}, 1, 0},
    {0xB6, {0x02, 0x02}, 2, 0},
    {0xE9, {0x00}, 1, 0},
    {0xF7, {0xA9, 0x51, 0x2C, 0x82}, 4, 0},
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

esp_err_t joshu_panel_main_init(joshu_panel_t *panel)
{
    if (panel == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(panel, 0, sizeof(*panel));
    panel->id = JOSHU_DISPLAY_MAIN;

    spi_bus_config_t buscfg = {
        .mosi_io_num = JOSHU_PIN_MAIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = JOSHU_PIN_MAIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = JOSHU_MAIN_PANEL_WIDTH * 80 * sizeof(uint16_t),
    };
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "SPI2 init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = JOSHU_PIN_MAIN_CS,
        .dc_gpio_num = JOSHU_PIN_MAIN_DC,
        .spi_mode = 0,
        .pclk_hz = JOSHU_MAIN_SPI_HZ,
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
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_config, &panel->io);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Panel IO creation failed: %s", esp_err_to_name(err));
        return err;
    }

    /* Reset must complete before the init table is sent. */
    if (JOSHU_PIN_MAIN_RST >= 0) {
        gpio_config_t rst = {
            .pin_bit_mask = 1ULL << JOSHU_PIN_MAIN_RST,
            .mode = GPIO_MODE_OUTPUT,
        };
        ESP_RETURN_ON_ERROR(gpio_config(&rst), TAG, "RST config failed");
        gpio_set_level(JOSHU_PIN_MAIN_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(JOSHU_PIN_MAIN_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(120));
    }

    err = send_init_cmds(panel->io, s_init_cmds, sizeof(s_init_cmds) / sizeof(s_init_cmds[0]));
    if (err != ESP_OK) {
        return err;
    }

    panel->width = JOSHU_MAIN_PANEL_WIDTH;
    panel->height = JOSHU_MAIN_PANEL_HEIGHT;
    panel->rotation = 1;
    panel->inverted = false;
    panel->ready = true;

    ESP_LOGI(TAG, "Main display ready (%ux%u)", panel->width, panel->height);
    return ESP_OK;
}
