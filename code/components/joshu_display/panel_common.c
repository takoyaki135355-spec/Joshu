#include "joshu_panel.h"

#include <string.h>

#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "joshu_panel";

/* Keep each SPI transaction below the bus max_transfer_sz (set to 80 rows at
 * the panel width). A full 480x320 frame is ~300 KB, far beyond one DMA
 * transaction, so blits are streamed in row bands. */
#define BLIT_BAND_ROWS 32

esp_err_t joshu_panel_set_window(joshu_panel_t *panel, uint16_t x0, uint16_t y0,
                                 uint16_t x1, uint16_t y1)
{
    if (panel == NULL || panel->io == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t caset[4] = {
        (uint8_t)(x0 >> 8), (uint8_t)(x0 & 0xFF),
        (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF),
    };
    uint8_t raset[4] = {
        (uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFF),
        (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF),
    };
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(panel->io, 0x2A, caset, sizeof(caset)),
                        TAG, "CASET failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(panel->io, 0x2B, raset, sizeof(raset)),
                        TAG, "RASET failed");
    return ESP_OK;
}

esp_err_t joshu_panel_flush(joshu_panel_t *panel, const void *pixels, size_t bytes)
{
    if (panel == NULL || panel->io == NULL || pixels == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return esp_lcd_panel_io_tx_color(panel->io, 0x2C, (void *)pixels, bytes);
}

esp_err_t joshu_panel_blit(joshu_panel_t *panel, uint16_t x, uint16_t y, uint16_t width,
                           uint16_t height, const uint16_t *pixels)
{
    if (panel == NULL || pixels == NULL || width == 0 || height == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if ((uint32_t)x + width > panel->width || (uint32_t)y + height > panel->height) {
        return ESP_ERR_INVALID_ARG;
    }

    for (uint16_t row = 0; row < height; row += BLIT_BAND_ROWS) {
        uint16_t rows = (uint16_t)(height - row);
        if (rows > BLIT_BAND_ROWS) {
            rows = BLIT_BAND_ROWS;
        }
        esp_err_t err = joshu_panel_set_window(panel, x, (uint16_t)(y + row),
                                               (uint16_t)(x + width - 1),
                                               (uint16_t)(y + row + rows - 1));
        if (err != ESP_OK) {
            return err;
        }
        const uint16_t *band = pixels + (size_t)row * width;
        err = joshu_panel_flush(panel, band, (size_t)rows * width * sizeof(uint16_t));
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}

esp_err_t joshu_panel_fill(joshu_panel_t *panel, uint16_t color)
{
    if (panel == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* One RAMWR command per window: the controller restarts at the window's
     * origin for every tx_color call, so split the fill into single rows and
     * set a fresh window each time. */
    uint16_t row[480];
    if (panel->width > (uint16_t)(sizeof(row) / sizeof(row[0]))) {
        return ESP_ERR_INVALID_SIZE;
    }
    for (uint16_t i = 0; i < panel->width; ++i) {
        row[i] = color;
    }

    for (uint16_t y = 0; y < panel->height; ++y) {
        esp_err_t err = joshu_panel_set_window(panel, 0, y,
                                               (uint16_t)(panel->width - 1), y);
        if (err != ESP_OK) {
            return err;
        }
        err = joshu_panel_flush(panel, row, (size_t)panel->width * sizeof(uint16_t));
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}
