#include "joshu_groq_codec.h"

#include <math.h>
#include <string.h>

#define WAV_HEADER_BYTES 44U

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void write_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)((value >> 8) & 0xFFU);
}

static void write_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)((value >> 8) & 0xFFU);
    p[2] = (uint8_t)((value >> 16) & 0xFFU);
    p[3] = (uint8_t)((value >> 24) & 0xFFU);
}

esp_err_t joshu_groq_wav_header(uint8_t *out, size_t out_size, uint32_t sample_rate,
                                uint16_t channels, uint16_t bits_per_sample,
                                uint32_t data_bytes)
{
    if (out == NULL || out_size < WAV_HEADER_BYTES || sample_rate == 0 || channels == 0 ||
        bits_per_sample == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if ((bits_per_sample % 8U) != 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    uint16_t block_align = (uint16_t)(channels * (bits_per_sample / 8U));
    uint32_t byte_rate = sample_rate * block_align;

    memcpy(out + 0, "RIFF", 4);
    write_u32(out + 4, 36U + data_bytes);
    memcpy(out + 8, "WAVE", 4);
    memcpy(out + 12, "fmt ", 4);
    write_u32(out + 16, 16U);
    write_u16(out + 20, 1U); /* PCM */
    write_u16(out + 22, channels);
    write_u32(out + 24, sample_rate);
    write_u32(out + 28, byte_rate);
    write_u16(out + 32, block_align);
    write_u16(out + 34, bits_per_sample);
    memcpy(out + 36, "data", 4);
    write_u32(out + 40, data_bytes);
    return ESP_OK;
}

esp_err_t joshu_groq_wav_parse(const uint8_t *data, size_t length,
                               joshu_groq_wav_info_t *out)
{
    if (data == NULL || out == NULL || length < 12) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    if (memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) {
        return ESP_ERR_INVALID_ARG;
    }

    bool have_fmt = false;
    bool have_data = false;
    uint16_t audio_format = 0;
    size_t offset = 12;
    while (offset + 8 <= length) {
        const uint8_t *id = data + offset;
        uint32_t size = read_u32(data + offset + 4);
        size_t payload = offset + 8;
        if ((size_t)size > length - payload) {
            /* A trailing truncated chunk is invalid, not silently accepted. */
            return ESP_ERR_INVALID_ARG;
        }
        if (memcmp(id, "fmt ", 4) == 0 && size >= 16) {
            audio_format = read_u16(data + payload);
            out->channels = read_u16(data + payload + 2);
            out->sample_rate = read_u32(data + payload + 4);
            out->bits_per_sample = read_u16(data + payload + 14);
            have_fmt = true;
        } else if (memcmp(id, "data", 4) == 0) {
            out->data_offset = payload;
            out->data_length = size;
            have_data = true;
        }
        size_t next = payload + size + (size & 1U);
        if (next <= offset) {
            return ESP_ERR_INVALID_ARG;
        }
        offset = next;
        if (have_fmt && have_data) {
            break;
        }
    }

    if (!have_fmt || !have_data || audio_format != 1U || out->channels == 0 ||
        out->channels > 2 || out->bits_per_sample != 16U || out->sample_rate == 0) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return ESP_OK;
}

size_t joshu_groq_resample_mono(const int16_t *in, size_t in_samples, uint32_t in_rate,
                                int16_t *out, size_t out_capacity, uint32_t out_rate)
{
    if (in == NULL || out == NULL || in_samples == 0 || in_rate == 0 || out_rate == 0 ||
        out_capacity == 0) {
        return 0;
    }
    if (in_rate == out_rate) {
        size_t count = in_samples < out_capacity ? in_samples : out_capacity;
        memcpy(out, in, count * sizeof(int16_t));
        return count;
    }

    double ratio = (double)in_rate / (double)out_rate;
    size_t produced = (size_t)ceil((double)in_samples / ratio);
    if (produced > out_capacity) {
        produced = out_capacity;
    }
    for (size_t i = 0; i < produced; ++i) {
        double pos = (double)i * ratio;
        size_t idx = (size_t)pos;
        if (idx >= in_samples) {
            idx = in_samples - 1;
        }
        size_t next = idx + 1 < in_samples ? idx + 1 : idx;
        double frac = pos - (double)idx;
        double sample = (double)in[idx] + ((double)in[next] - (double)in[idx]) * frac;
        if (sample > 32767.0) {
            sample = 32767.0;
        } else if (sample < -32768.0) {
            sample = -32768.0;
        }
        out[i] = (int16_t)lrint(sample);
    }
    return produced;
}

esp_err_t joshu_groq_wav_decode_16k(const uint8_t *wav, size_t wav_len, int16_t *out,
                                    size_t out_capacity, size_t *out_samples)
{
    if (out == NULL || out_samples == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_samples = 0;
    joshu_groq_wav_info_t info;
    esp_err_t err = joshu_groq_wav_parse(wav, wav_len, &info);
    if (err != ESP_OK) {
        return err;
    }

    size_t frame_bytes = (size_t)info.channels * sizeof(int16_t);
    size_t frames = info.data_length / frame_bytes;
    if (frames == 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    if (info.sample_rate == 16000U && info.channels == 1U) {
        if (frames > out_capacity) {
            return ESP_ERR_INVALID_SIZE;
        }
        const uint8_t *src = wav + info.data_offset;
        for (size_t i = 0; i < frames; ++i) {
            out[i] = (int16_t)read_u16(src + i * 2);
        }
        *out_samples = frames;
        return ESP_OK;
    }

    double step = (double)info.sample_rate / 16000.0;
    size_t produced = (size_t)ceil((double)frames / step);
    if (produced == 0) {
        produced = 1;
    }
    if (produced > out_capacity) {
        return ESP_ERR_INVALID_SIZE;
    }

    const uint8_t *src = wav + info.data_offset;
    for (size_t i = 0; i < produced; ++i) {
        double pos = (double)i * step;
        size_t idx = (size_t)pos;
        if (idx >= frames) {
            idx = frames - 1;
        }
        size_t next = idx + 1 < frames ? idx + 1 : idx;
        double frac = pos - (double)idx;

        double a = (double)(int16_t)read_u16(src + idx * frame_bytes);
        double b = (double)(int16_t)read_u16(src + next * frame_bytes);
        if (info.channels == 2U) {
            double a_r = (double)(int16_t)read_u16(src + idx * frame_bytes + 2);
            double b_r = (double)(int16_t)read_u16(src + next * frame_bytes + 2);
            a = (a + a_r) * 0.5;
            b = (b + b_r) * 0.5;
        }
        double sample = a + (b - a) * frac;
        if (sample > 32767.0) {
            sample = 32767.0;
        } else if (sample < -32768.0) {
            sample = -32768.0;
        }
        out[i] = (int16_t)lrint(sample);
    }
    *out_samples = produced;
    return ESP_OK;
}

static bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool parse_hex4(const char *p, unsigned *value)
{
    unsigned out = 0;
    for (int i = 0; i < 4; ++i) {
        int d = hex_digit(p[i]);
        if (d < 0) {
            return false;
        }
        out = (out << 4) | (unsigned)d;
    }
    *value = out;
    return true;
}

static size_t encode_utf8(unsigned codepoint, char *out, size_t capacity)
{
    if (codepoint < 0x80U) {
        if (capacity < 1) return 0;
        out[0] = (char)codepoint;
        return 1;
    }
    if (codepoint < 0x800U) {
        if (capacity < 2) return 0;
        out[0] = (char)(0xC0U | (codepoint >> 6));
        out[1] = (char)(0x80U | (codepoint & 0x3FU));
        return 2;
    }
    if (codepoint < 0x10000U) {
        if (capacity < 3) return 0;
        out[0] = (char)(0xE0U | (codepoint >> 12));
        out[1] = (char)(0x80U | ((codepoint >> 6) & 0x3FU));
        out[2] = (char)(0x80U | (codepoint & 0x3FU));
        return 3;
    }
    if (capacity < 4) return 0;
    out[0] = (char)(0xF0U | (codepoint >> 18));
    out[1] = (char)(0x80U | ((codepoint >> 12) & 0x3FU));
    out[2] = (char)(0x80U | ((codepoint >> 6) & 0x3FU));
    out[3] = (char)(0x80U | (codepoint & 0x3FU));
    return 4;
}

esp_err_t joshu_groq_json_string(const char *json, size_t json_len, const char *key,
                                 char *out, size_t out_size)
{
    if (json == NULL || key == NULL || out == NULL || out_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    out[0] = '\0';
    size_t key_len = strlen(key);
    if (key_len == 0 || json_len < key_len + 4) {
        return ESP_ERR_NOT_FOUND;
    }

    size_t i = 0;
    bool found = false;
    while (i + key_len + 3 <= json_len) {
        if (json[i] == '"' && json[i + 1 + key_len] == '"' &&
            memcmp(json + i + 1, key, key_len) == 0) {
            size_t j = i + key_len + 2;
            while (j < json_len && is_space(json[j])) ++j;
            if (j < json_len && json[j] == ':') {
                ++j;
                while (j < json_len && is_space(json[j])) ++j;
                if (j < json_len && json[j] == '"') {
                    i = j + 1;
                    found = true;
                    break;
                }
            }
        }
        ++i;
    }
    if (!found) {
        return ESP_ERR_NOT_FOUND;
    }

    size_t written = 0;
    bool closed = false;
    while (i < json_len) {
        char c = json[i++];
        if (c == '"') {
            closed = true;
            break;
        }
        if (c != '\\') {
            if (written + 1 < out_size) {
                out[written++] = c;
            }
            continue;
        }
        if (i >= json_len) {
            return ESP_ERR_INVALID_ARG;
        }
        char esc = json[i++];
        char decoded = 0;
        switch (esc) {
        case '"': decoded = '"'; break;
        case '\\': decoded = '\\'; break;
        case '/': decoded = '/'; break;
        case 'b': decoded = '\b'; break;
        case 'f': decoded = '\f'; break;
        case 'n': decoded = '\n'; break;
        case 'r': decoded = '\r'; break;
        case 't': decoded = '\t'; break;
        case 'u': {
            if (i + 4 > json_len) {
                return ESP_ERR_INVALID_ARG;
            }
            unsigned codepoint = 0;
            if (!parse_hex4(json + i, &codepoint)) {
                return ESP_ERR_INVALID_ARG;
            }
            i += 4;
            if (codepoint >= 0xD800U && codepoint <= 0xDBFFU && i + 6 <= json_len &&
                json[i] == '\\' && json[i + 1] == 'u') {
                unsigned low = 0;
                if (parse_hex4(json + i + 2, &low) && low >= 0xDC00U && low <= 0xDFFFU) {
                    codepoint = 0x10000U + ((codepoint - 0xD800U) << 10) + (low - 0xDC00U);
                    i += 6;
                }
            }
            char utf8[4];
            size_t n = encode_utf8(codepoint, utf8, sizeof(utf8));
            for (size_t k = 0; k < n && written + 1 < out_size; ++k) {
                out[written++] = utf8[k];
            }
            continue;
        }
        default:
            decoded = esc;
            break;
        }
        if (written + 1 < out_size) {
            out[written++] = decoded;
        }
    }
    out[written] = '\0';
    return closed ? ESP_OK : ESP_ERR_INVALID_ARG;
}

joshu_groq_sse_kind_t joshu_groq_sse_line(const char *line, size_t line_len,
                                          char *payload, size_t payload_size)
{
    if (line == NULL || payload == NULL || payload_size == 0) {
        return JOSHU_GROQ_SSE_IGNORE;
    }
    payload[0] = '\0';
    size_t i = 0;
    while (i < line_len && (line[i] == ' ' || line[i] == '\t')) {
        ++i;
    }
    if (line_len - i < 5 || memcmp(line + i, "data:", 5) != 0) {
        return JOSHU_GROQ_SSE_IGNORE;
    }
    i += 5;
    if (i < line_len && line[i] == ' ') {
        ++i;
    }
    size_t end = line_len;
    while (end > i && (line[end - 1] == '\r' || line[end - 1] == '\n' ||
                       line[end - 1] == ' ' || line[end - 1] == '\t')) {
        --end;
    }
    if (end == i) {
        return JOSHU_GROQ_SSE_IGNORE;
    }
    size_t length = end - i;
    if (length == 6 && memcmp(line + i, "[DONE]", 6) == 0) {
        return JOSHU_GROQ_SSE_DONE;
    }
    if (length >= payload_size) {
        length = payload_size - 1;
    }
    memcpy(payload, line + i, length);
    payload[length] = '\0';
    return JOSHU_GROQ_SSE_DATA;
}

static bool append_bytes(uint8_t *out, size_t capacity, size_t *length, const void *data,
                         size_t count)
{
    if (*length + count > capacity) {
        return false;
    }
    memcpy(out + *length, data, count);
    *length += count;
    return true;
}

static bool append_text(uint8_t *out, size_t capacity, size_t *length, const char *text)
{
    return append_bytes(out, capacity, length, text, strlen(text));
}

esp_err_t joshu_groq_build_transcription_body(const char *boundary, const uint8_t *wav,
                                              size_t wav_len, const char *model,
                                              uint8_t *out, size_t out_capacity,
                                              size_t *out_length)
{
    if (boundary == NULL || boundary[0] == '\0' || wav == NULL || wav_len == 0 ||
        model == NULL || model[0] == '\0' || out == NULL || out_length == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_length = 0;
    size_t len = 0;

    if (!append_text(out, out_capacity, &len, "--") ||
        !append_text(out, out_capacity, &len, boundary) ||
        !append_text(out, out_capacity, &len,
                     "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n") ||
        !append_text(out, out_capacity, &len, model) ||
        !append_text(out, out_capacity, &len, "\r\n--") ||
        !append_text(out, out_capacity, &len, boundary) ||
        !append_text(out, out_capacity, &len,
                     "\r\nContent-Disposition: form-data; name=\"temperature\"\r\n\r\n0") ||
        !append_text(out, out_capacity, &len, "\r\n--") ||
        !append_text(out, out_capacity, &len, boundary) ||
        !append_text(out, out_capacity, &len,
                     "\r\nContent-Disposition: form-data; name=\"response_format\"\r\n"
                     "\r\nverbose_json") ||
        !append_text(out, out_capacity, &len, "\r\n--") ||
        !append_text(out, out_capacity, &len, boundary) ||
        !append_text(out, out_capacity, &len,
                     "\r\nContent-Disposition: form-data; name=\"file\"; "
                     "filename=\"audio.wav\"\r\nContent-Type: audio/wav\r\n\r\n") ||
        !append_bytes(out, out_capacity, &len, wav, wav_len) ||
        !append_text(out, out_capacity, &len, "\r\n--") ||
        !append_text(out, out_capacity, &len, boundary) ||
        !append_text(out, out_capacity, &len, "--\r\n")) {
        *out_length = 0;
        return ESP_ERR_INVALID_SIZE;
    }
    *out_length = len;
    return ESP_OK;
}
