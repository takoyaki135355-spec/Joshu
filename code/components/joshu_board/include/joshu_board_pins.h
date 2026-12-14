#pragma once

/*
 * Board pin map for the current Joshu prototype.
 *
 * These values are PLACEHOLDERS derived from the existing prototype sketch.
 * They belong in exactly one board header. Do not duplicate GPIO numbers in
 * application code. Verify every pin against the physical build before
 * relying on it; the implementation guide intentionally does not specify
 * wiring.
 */

/* Main TFT (SPI2). Controller/resolution are PLACEHOLDERS. */
#define JOSHU_PIN_MAIN_MOSI 11
#define JOSHU_PIN_MAIN_SCLK 12
#define JOSHU_PIN_MAIN_CS 10
#define JOSHU_PIN_MAIN_DC 9
#define JOSHU_PIN_MAIN_RST 8
#define JOSHU_PIN_MAIN_BL 48

/* Round GC9A01 240x240 (SPI3). -1 when the module has no CS pin. */
#define JOSHU_PIN_ROUND_MOSI 13
#define JOSHU_PIN_ROUND_SCLK 14
#define JOSHU_PIN_ROUND_DC 47
#define JOSHU_PIN_ROUND_RST 21
#define JOSHU_PIN_ROUND_CS (-1)

/* EC11 rotary encoder with push switch. */
#define JOSHU_PIN_ENCODER_A 4
#define JOSHU_PIN_ENCODER_B 5
#define JOSHU_PIN_ENCODER_BTN 6

/* Physical privacy button and its indicator LED. */
#define JOSHU_PIN_PRIVACY_BTN 7
#define JOSHU_PIN_PRIVACY_LED 15

/* I2S microphone (INMP441). */
#define JOSHU_PIN_MIC_SCK 16
#define JOSHU_PIN_MIC_WS 17
#define JOSHU_PIN_MIC_SD 18

/* I2S speaker amplifier. JOSHU_PIN_SPK_SD is the amplifier shutdown pin. */
#define JOSHU_PIN_SPK_BCLK 38
#define JOSHU_PIN_SPK_LRC 39
#define JOSHU_PIN_SPK_DIN 40
#define JOSHU_PIN_SPK_SD 41

/*
 * microSD (SPI) pins are UNASSIGNED in the current prototype definition.
 * Set all three to a valid GPIO only after the module is wired and verified;
 * joshu_storage treats -1 as "SD card not configured" and continues in
 * degraded mode instead of guessing a bus.
 */
#define JOSHU_PIN_SD_MOSI (-1)
#define JOSHU_PIN_SD_MISO (-1)
#define JOSHU_PIN_SD_CLK (-1)
#define JOSHU_PIN_SD_CS (-1)

/* Backlight PWM. */
#define JOSHU_MAIN_BACKLIGHT_LEDC_CHANNEL 0
#define JOSHU_ROUND_BACKLIGHT_LEDC_CHANNEL 1
