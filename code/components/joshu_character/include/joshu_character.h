#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#include "joshu_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JOSHU_CHAR_MAX_ANIMATIONS 12
#define JOSHU_CHAR_NAME_MAX 24
#define JOSHU_CHAR_PATH_MAX 64
#define JOSHU_CHAR_PIXEL_FORMAT_MAX 12

typedef struct {
    char name[JOSHU_CHAR_NAME_MAX];
    char path[JOSHU_CHAR_PATH_MAX];
    uint16_t frames;
    uint8_t fps;
    bool loop;
} joshu_character_animation_t;

typedef struct {
    uint32_t version;
    uint16_t canvas_width;
    uint16_t canvas_height;
    char pixel_format[JOSHU_CHAR_PIXEL_FORMAT_MAX];
    uint8_t animation_count;
    joshu_character_animation_t animations[JOSHU_CHAR_MAX_ANIMATIONS];
} joshu_character_manifest_t;

/* Parse and validate manifest JSON. Rejects unsupported versions, non-RGB565
 * formats, non-240x240 canvases, path traversal and out-of-range timing. */
esp_err_t joshu_character_manifest_parse(const char *json, size_t length,
                                         joshu_character_manifest_t *out);

const joshu_character_animation_t *joshu_character_manifest_find(
    const joshu_character_manifest_t *manifest, const char *name);

/* Asset/renderer lifecycle. */
esp_err_t joshu_character_init(void);
esp_err_t joshu_character_start(void);
esp_err_t joshu_character_stop(void);

void joshu_character_set_state(joshu_char_state_t state);
joshu_char_state_t joshu_character_get_state(void);

bool joshu_character_assets_ready(void);

/* Render the first frame of a state into a caller-owned 240x240 RGB565
 * buffer. Uses the microSD asset when present and the generated fallback
 * otherwise. The caller must provide at least 240*240*sizeof(uint16_t)
 * bytes. */
esp_err_t joshu_character_render_frame(joshu_char_state_t state, uint16_t *buffer,
                                       size_t buffer_bytes);

/* State-to-animation mapping, also used by tests. Returns NULL when the
 * state has no asset name (never for the states in this enum). */
const char *joshu_character_animation_name(joshu_char_state_t state);

#ifdef __cplusplus
}
#endif
