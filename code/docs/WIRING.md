# Joshu prototype wiring

![Joshu prototype wiring diagram](wiring.png)

[SVG source](wiring.svg)

This diagram is derived from the firmware pin map in
`components/joshu_board/include/joshu_board_pins.h`. The implementation guide
does **not** specify wiring, and the pin numbers are prototype placeholders.
Verify every GPIO and every module silkscreen against the physical build before
soldering.

## Pin map

### 3.5" main TFT (ILI9488-class, SPI2)

| TFT pin | ESP32-S3 | Firmware constant | Notes |
|---|---|---|---|
| VCC | 3V3 | — | Check the module's regulator/level-shifter requirements |
| GND | GND | — | Common ground |
| CS | GPIO10 | `JOSHU_PIN_MAIN_CS` | SPI2 chip select |
| RESET | GPIO8 | `JOSHU_PIN_MAIN_RST` | Panel reset |
| DC / RS | GPIO9 | `JOSHU_PIN_MAIN_DC` | Data/command |
| MOSI / SDI | GPIO11 | `JOSHU_PIN_MAIN_MOSI` | SPI2 MOSI, shared with microSD later |
| SCK / SCL | GPIO12 | `JOSHU_PIN_MAIN_SCLK` | SPI2 clock, shared with microSD later |
| LED / BL | GPIO48 | `JOSHU_PIN_MAIN_BL` | PWM backlight |
| MISO / SDO | — | — | Not used by firmware |
| Touch pins | — | — | No-touch module; leave unconnected |

If the module's backlight pin does not have an onboard driver, switch it with a
transistor/MOSFET instead of loading GPIO48 directly.

### 1.28" round GC9A01 (SPI3)

| Display pin | ESP32-S3 | Firmware constant | Notes |
|---|---|---|---|
| VCC | 3V3 | — | Check module requirements |
| GND | GND | — | Common ground |
| SCL / SCK | GPIO14 | `JOSHU_PIN_ROUND_SCLK` | SPI3 clock |
| SDA / MOSI | GPIO13 | `JOSHU_PIN_ROUND_MOSI` | SPI3 MOSI |
| RES | GPIO21 | `JOSHU_PIN_ROUND_RST` | Panel reset |
| DC | GPIO47 | `JOSHU_PIN_ROUND_DC` | Data/command |
| CS | GND | `JOSHU_PIN_ROUND_CS` = `-1` | Firmware expects no CS pin; tie low if the module has one |
| BLK | 3V3 | — | No round-backlight GPIO is defined; backlight stays on |

### EC11 rotary encoder (SEN0235 module)

| Encoder pin | ESP32-S3 | Firmware constant | Notes |
|---|---|---|---|
| VCC | 3V3 | — | Module supply |
| GND | GND | — | Common ground |
| A / CLK | GPIO4 | `JOSHU_PIN_ENCODER_A` | Internal pull-up enabled |
| B / DT | GPIO5 | `JOSHU_PIN_ENCODER_B` | Internal pull-up enabled |
| SW / BTN | GPIO6 | `JOSHU_PIN_ENCODER_BTN` | Internal pull-up enabled |

For a bare EC11 instead of a module, connect the encoder common and push-switch
common to GND and wire A/B/SW to GPIO4/5/6.

### INMP441 I2S microphone

| Microphone pin | Connection | Firmware constant | Notes |
|---|---|---|---|
| VDD | Switched 3V3 from privacy switch NC | — | **3.3 V only**; this is the physical privacy disconnect |
| GND | GND | — | Common ground |
| SCK | GPIO16 | `JOSHU_PIN_MIC_SCK` | I2S0 bit clock |
| WS | GPIO17 | `JOSHU_PIN_MIC_WS` | I2S0 word select |
| SD | GPIO18 | `JOSHU_PIN_MIC_SD` | Microphone data |
| L / R | GND | — | Selects left channel, matching the mono I2S RX configuration |

Keep the microphone away from the speaker/amplifier and its power wiring.

### DFR0954 I2S class-D amplifier and speaker

| Amplifier pin | Connection | Firmware constant | Notes |
|---|---|---|---|
| VIN | 5 V | — | Do not power the amplifier from 3V3 |
| GND | GND | — | Common ground |
| BCLK | GPIO38 | `JOSHU_PIN_SPK_BCLK` | I2S1 bit clock |
| LRC / LRCLK | GPIO39 | `JOSHU_PIN_SPK_LRC` | I2S1 word select |
| DIN | GPIO40 | `JOSHU_PIN_SPK_DIN` | Audio data |
| SD / EN | GPIO41 | `JOSHU_PIN_SPK_SD` | Amplifier shutdown/enable; firmware drives it high during playback |
| SPK+ | Speaker + | — | 4 Ω, 3 W speaker |
| SPK− | Speaker − | — | 4 Ω, 3 W speaker |

Verify the exact pin labels on the DFR0954 module. Add bulk capacitance near
the amplifier (about 470 µF across 5 V and GND) plus local decoupling.

### Privacy switch and LED ring

The physical switch must cut microphone power, not just signal a GPIO. The
firmware reads GPIO7 low as "privacy engaged" because GPIO7 has an internal
pull-up.

Recommended wiring for the latching 16 mm switch:

- **COM** → 3.3 V.
- **NC** → INMP441 VDD (the switched microphone power rail).
- **SENSE** → switched microphone VDD through a 1 kΩ series resistor to GPIO7,
  with a 4.7 kΩ pulldown from GPIO7 to GND. Add 100 nF from GPIO7 to GND for
  debounce if desired.
- When the switch is released, NC is closed: the INMP441 is powered and GPIO7
  reads high.
- When the switch is latched/pressed, NC opens: the INMP441 loses power and the
  4.7 kΩ pulldown holds GPIO7 low. That low is the privacy indication.
- **LED ring**: drive it through an NPN transistor or small N-MOSFET, not
  directly from GPIO15. For a common-anode ring, connect the ring anode to
  3.3 V (or its rated supply), the cathode to the transistor collector, the
  emitter to GND, and GPIO15 through a 1 kΩ resistor to the base. Firmware
  drives GPIO15 high while privacy is engaged.

If the switch has only one contact pair, the same series arrangement works:
put the switch in series with INMP441 VDD and sense the switched rail. If the
module only exposes a normally-open contact, use that contact in series with
INMP441 VDD and add an external pull-up/sense arrangement, or use a DPST
switch so one pole cuts microphone power and the other reports position.

### microSD card (SPI2) — not assigned

Firmware defines all microSD pins as `-1`, so SD mounting is disabled. Do not
wire the SD module until CS and MISO are assigned free GPIOs and
`joshu_board_pins.h` is updated.

When assigned, the microSD module shares SPI2 with the main TFT:

| SD pin | Connection | Notes |
|---|---|---|
| VCC | 3V3 or module-rated supply | Check module regulator |
| GND | GND | Common ground |
| MOSI | GPIO11 | Shared SPI2 MOSI |
| SCLK | GPIO12 | Shared SPI2 SCLK |
| CS | TBD | Needs a free GPIO |
| MISO | TBD | Needs a free GPIO; main TFT does not use MISO |

## Power tree

- USB-C 5 V / 2 A adapter → power switch → 5 V rail.
- 5 V rail → FireBeetle 2 VIN and DFR0954 VIN.
- FireBeetle 3V3 output → 3.3 V rail for both displays, encoder, INMP441 (via
  the privacy switch), and the LED-ring driver.
- All grounds must be common.
- Add about 100 µF at the 5 V inlet and 470 µF near the amplifier.
- The BOM buck converter can be used if the final supply is higher than 5 V;
  set its output to 5.0 V before connecting the board or amplifier.

## Firmware notes

- The main TFT and round TFT must remain on separate SPI buses.
- The main TFT's `BL` is controlled by LEDC PWM on GPIO48.
- The round TFT has no CS in firmware and no separate backlight GPIO.
- `joshu_speech_output_available()` only becomes true once a Groq key is paired;
  the amplifier is still enabled/disabled by the audio driver around playback.
- Privacy is owned by the physical switch. The firmware polls GPIO7 as a safety
  net, but the wiring must actually remove microphone power when engaged.
