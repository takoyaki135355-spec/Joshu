#include "joshu_character.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "joshu_diagnostics.h"
#include "joshu_display.h"
#include "joshu_storage.h"

static const char *TAG = "joshu_character";

#define CHARACTER_TASK_STACK 4096
#define CHARACTER_TASK_PRIORITY 4
#define CHARACTER_TICK_MS 20
#define FRAME_BYTES (240U * 240U * sizeof(uint16_t))
#define MANIFEST_MAX_BYTES 8192

static joshu_character_manifest_t s_manifest;
static uint16_t *s_frame;
static bool s_manifest_ready;
static volatile bool s_running;
static volatile joshu_char_state_t s_state = JOSHU_CHAR_STARTUP;
static TaskHandle_t s_task;
static bool s_asset_error_reported;

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static void put_pixel(uint16_t *fb, int x, int y, uint16_t color)
{
    if (x < 0 || y < 0 || x >= 240 || y >= 240) {
        return;
    }
    fb[y * 240 + x] = color;
}

static void fill_circle(uint16_t *fb, int cx, int cy, int radius, uint16_t color)
{
    int r2 = radius * radius;
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            if (x * x + y * y <= r2) {
                put_pixel(fb, cx + x, cy + y, color);
            }
        }
    }
}

static void draw_line(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t color, int thickness)
{
    int dx = abs(x1 - x0);
    int dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        fill_circle(fb, x0, y0, thickness, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* Generated fallback art. Never depends on SD contents; keeps the device
 * usable when the card is missing or an asset is corrupt. */
static void render_fallback(joshu_char_state_t state, uint16_t *fb)
{
    uint16_t background = state == JOSHU_CHAR_PRIVACY ? rgb565(96, 0, 0) : rgb565(0, 0, 0);
    for (size_t i = 0; i < 240U * 240U; ++i) {
        fb[i] = background;
    }

    uint16_t face = state == JOSHU_CHAR_SLEEP ? rgb565(120, 130, 150) : rgb565(235, 225, 200);
    uint16_t accent = state == JOSHU_CHAR_PRIVACY ? rgb565(255, 80, 80) : rgb565(90, 220, 220);

    fill_circle(fb, 120, 120, 96, face);
    fill_circle(fb, 120, 118, 90, background == rgb565(0, 0, 0) ? rgb565(18, 18, 22)
                                                                 : rgb565(60, 0, 0));

    switch (state) {
    case JOSHU_CHAR_SLEEP:
        draw_line(fb, 84, 112, 108, 112, accent, 2);
        draw_line(fb, 132, 112, 156, 112, accent, 2);
        draw_line(fb, 104, 158, 136, 158, accent, 1);
        break;
    case JOSHU_CHAR_THINKING:
        fill_circle(fb, 92, 112, 8, accent);
        fill_circle(fb, 120, 112, 8, accent);
        fill_circle(fb, 148, 112, 8, accent);
        draw_line(fb, 104, 160, 136, 160, accent, 1);
        break;
    case JOSHU_CHAR_CONFUSED:
        draw_line(fb, 82, 106, 108, 118, accent, 2);
        draw_line(fb, 132, 118, 158, 106, accent, 2);
        draw_line(fb, 100, 162, 112, 152, accent, 1);
        draw_line(fb, 112, 152, 128, 164, accent, 1);
        draw_line(fb, 128, 164, 140, 154, accent, 1);
        break;
    case JOSHU_CHAR_LISTENING:
        fill_circle(fb, 92, 112, 11, accent);
        fill_circle(fb, 148, 112, 11, accent);
        fill_circle(fb, 120, 160, 14, rgb565(20, 20, 20));
        break;
    case JOSHU_CHAR_SPEAKING:
        fill_circle(fb, 92, 112, 8, accent);
        fill_circle(fb, 148, 112, 8, accent);
        fill_circle(fb, 120, 160, 18, rgb565(20, 20, 20));
        break;
    case JOSHU_CHAR_PRIVACY:
        draw_line(fb, 82, 100, 158, 140, accent, 3);
        draw_line(fb, 158, 100, 82, 140, accent, 3);
        draw_line(fb, 88, 162, 152, 162, accent, 1);
        break;
    case JOSHU_CHAR_WAKE:
        fill_circle(fb, 92, 108, 12, accent);
        fill_circle(fb, 148, 108, 12, accent);
        draw_line(fb, 108, 158, 132, 158, accent, 1);
        break;
    case JOSHU_CHAR_STARTUP:
    case JOSHU_CHAR_IDLE:
    default:
        fill_circle(fb, 92, 112, 9, accent);
        fill_circle(fb, 148, 112, 9, accent);
        draw_line(fb, 104, 158, 136, 158, accent, 1);
        break;
    }
}

static esp_err_t load_manifest(void)
{
    /* The main task stack is only 8 KB; keep the 8 KB manifest text in
     * PSRAM/internal heap instead of on the stack. */
    char *json = (char *)heap_caps_malloc(MANIFEST_MAX_BYTES,
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (json == NULL) {
        json = (char *)heap_caps_malloc(MANIFEST_MAX_BYTES, MALLOC_CAP_8BIT);
    }
    if (json == NULL) {
        return ESP_ERR_NO_MEM;
    }

    size_t bytes = 0;
    esp_err_t err = joshu_storage_read_character_asset("manifest.json", json,
                                                       MANIFEST_MAX_BYTES - 1, &bytes);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Character manifest unavailable: %s", esp_err_to_name(err));
        free(json);
        return err;
    }
    json[bytes] = '\0';

    err = joshu_character_manifest_parse(json, bytes, &s_manifest);
    free(json);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Character manifest invalid: %s", esp_err_to_name(err));
        joshu_diagnostics_report("character", err, JOSHU_SEV_WARNING, true,
                                 "manifest rejected");
        return err;
    }
    s_manifest_ready = true;
    ESP_LOGI(TAG, "Character manifest v%" PRIu32 " with %u animations loaded",
             s_manifest.version, s_manifest.animation_count);
    return ESP_OK;
}

esp_err_t joshu_character_init(void)
{
    s_frame = (uint16_t *)heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_frame == NULL) {
        s_frame = (uint16_t *)heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_8BIT);
    }
    if (s_frame == NULL) {
        return ESP_ERR_NO_MEM;
    }

    if (joshu_storage_sdcard_ready()) {
        load_manifest();
    } else {
        ESP_LOGW(TAG, "No microSD; generated fallback character art will be used");
    }

    (void)joshu_character_render_frame(s_state, s_frame, FRAME_BYTES);
    if (joshu_display_ready(JOSHU_DISPLAY_CHARACTER)) {
        joshu_display_character_blit_rgb565(0, 0, 240, 240, s_frame);
    }
    return ESP_OK;
}

bool joshu_character_assets_ready(void)
{
    return s_manifest_ready;
}

esp_err_t joshu_character_render_frame(joshu_char_state_t state, uint16_t *buffer,
                                       size_t buffer_bytes)
{
    if (buffer == NULL || buffer_bytes < FRAME_BYTES) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *name = joshu_character_animation_name(state);
    const joshu_character_animation_t *animation =
        s_manifest_ready ? joshu_character_manifest_find(&s_manifest, name) : NULL;

    if (animation != NULL && animation->frames > 0) {
        char path[128];
        snprintf(path, sizeof(path), "%s/frame_000.rgb565", animation->path);
        size_t bytes = 0;
        esp_err_t err = joshu_storage_read_character_asset(path, buffer, FRAME_BYTES,
                                                            &bytes);
        if (err == ESP_OK && bytes == FRAME_BYTES) {
            return ESP_OK;
        }
    }

    render_fallback(state, buffer);
    return ESP_OK;
}

static void character_task(void *arg)
{
    (void)arg;
    joshu_char_state_t last_state = (joshu_char_state_t)-1;
    uint32_t last_frame_ms = 0;
    uint16_t frame_index = 0;

    while (s_running) {
        uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        joshu_char_state_t state = s_state;

        if (state != last_state) {
            last_state = state;
            frame_index = 0;
            last_frame_ms = 0;
            s_asset_error_reported = false;
        }

        const char *name = joshu_character_animation_name(state);
        const joshu_character_animation_t *animation =
            s_manifest_ready ? joshu_character_manifest_find(&s_manifest, name) : NULL;

        uint32_t frame_interval = animation != NULL && animation->fps > 0
                                      ? 1000U / animation->fps
                                      : 125U;

        if (last_frame_ms == 0 || (uint32_t)(now - last_frame_ms) >= frame_interval) {
            last_frame_ms = now;

            if (animation != NULL && animation->frames > 0) {
                char path[128];
                snprintf(path, sizeof(path), "%s/frame_%03u.rgb565", animation->path,
                         (unsigned)frame_index);
                size_t bytes = 0;
                esp_err_t err = joshu_storage_read_character_asset(path, s_frame, FRAME_BYTES,
                                                                   &bytes);
                if (err == ESP_OK && bytes == FRAME_BYTES) {
                    if (joshu_display_ready(JOSHU_DISPLAY_CHARACTER)) {
                        joshu_display_character_blit_rgb565(0, 0, 240, 240, s_frame);
                    }
                } else {
                    render_fallback(state, s_frame);
                    if (joshu_display_ready(JOSHU_DISPLAY_CHARACTER)) {
                        joshu_display_character_blit_rgb565(0, 0, 240, 240, s_frame);
                    }
                    if (!s_asset_error_reported) {
                        s_asset_error_reported = true;
                        joshu_diagnostics_report("character", err, JOSHU_SEV_WARNING, true,
                                                 "frame read failed; fallback art in use");
                    }
                }

                frame_index++;
                if (frame_index >= animation->frames) {
                    if (animation->loop) {
                        frame_index = 0;
                    } else {
                        frame_index = animation->frames - 1;
                    }
                }
            } else {
                render_fallback(state, s_frame);
                if (joshu_display_ready(JOSHU_DISPLAY_CHARACTER)) {
                    joshu_display_character_blit_rgb565(0, 0, 240, 240, s_frame);
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(CHARACTER_TICK_MS));
    }

    s_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t joshu_character_start(void)
{
    if (s_frame == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_task != NULL) {
        return ESP_OK;
    }
    s_running = true;
    BaseType_t ok = xTaskCreate(character_task, "joshu_character", CHARACTER_TASK_STACK, NULL,
                                CHARACTER_TASK_PRIORITY, &s_task);
    if (ok != pdPASS) {
        s_running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t joshu_character_stop(void)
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

void joshu_character_set_state(joshu_char_state_t state)
{
    s_state = state;
}

joshu_char_state_t joshu_character_get_state(void)
{
    return s_state;
}
