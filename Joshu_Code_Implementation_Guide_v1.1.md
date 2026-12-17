# Joshu Code Implementation Guide v1.1

**Prepared:** 14 December 2026  
**Revision:** Repository-layout alignment and wake-word update  
**Scope:** Software and code only. This guide follows the existing repository tree supplied by the project owner. The existing root-level files and `images/` tree remain in place. All new firmware structure, build files, source code, tests, tools and service code must live under `/code`. The guide does not give wiring, soldering, enclosure, power-supply assembly or GPIO pin-assignment instructions.

**Project:** [takoyaki135355-spec/Joshu](https://github.com/takoyaki135355-spec/Joshu)  
**Target controller:** DFRobot FireBeetle 2 ESP32-S3, BOM item DFR0975 / N16R8  
**Build system:** PlatformIO project rooted at `/code`, using the ESP-IDF framework.  
**Firmware language:** C for most ESP-IDF components, with the existing `src/main.cpp` as the C++ entry point. The `app_main` symbol must use C linkage. Cloud services and any companion application are separate programs stored under `/code/services/`, not compiled into the ESP32 firmware.

---

## 0. How to read this guide

Every instruction is labelled as one of the following:

- **CONFIRMED** — directly selected by the project owner in the questionnaire.
- **RECOMMENDED** — a code architecture recommendation to make implementation coherent. It is not a user-confirmed decision.
- **BLOCKER** — a requirement cannot be implemented reliably until a dependency, provider, API route or conflicting decision is resolved.
- **PLACEHOLDER** — must be filled with the exact component, API, model or value selected later.

This document does not pretend that the firmware is already written or tested. Code blocks are starter patterns and interface contracts; they must be integrated with the exact versions of ESP-IDF and components pinned in the project.

## 1. Software requirements derived from the decisions

### 1.1 Device behaviour

- Main display: 3.5-inch standard TFT over SPI, no touchscreen.
- Character display: 1.28-inch GC9A01, 240 × 240.
- The displays use separate SPI buses.
- Navigation is horizontal and is operated using an EC11 rotary encoder with a push switch.
- The user can select preset home-screen layouts, not build arbitrary layouts in v1.
- The idle home screen is a minimal 12-hour clock.
- Returning to the home screen is automatic. The inactivity duration is adjustable in Settings.
- Brightness is adjusted by time-of-day. A manual brightness change overrides the schedule until it is reset.
- Interface themes are Dark, Light and Automatic.
- Measurement units can be configured individually.
- No local ambient-light or other additional sensors are planned for v1.

### 1.2 Character behaviour

- Character artwork and animation frames are drawn by the project owner.
- Character assets are stored on the microSD card, not exclusively in internal flash. This is the later, explicit Q103 decision and supersedes the earlier flash-assets answer.
- Play idle animations while Joshu is idle.
- Wake when the local wake-word detector recognises “josh”.
- Show a thinking state while processing AI requests.
- Show a confused state when there is no internet or an error occurs.
- Character animation must prioritise low memory use and efficiency.
- Exact art style, character type, expression inventory, sleep appearance and timing remain unresolved.

### 1.3 Voice and AI

**Wake-word revision:** The current implementation guide uses **“josh”** as the canonical wake word (capitalisation is only a display convention). This explicitly supersedes the earlier questionnaire answer “Joshu”. The product/device name remains **Joshu**; only the spoken wake phrase changes. Use the word “josh” consistently in the model requirements, event labels, test utterances and user-facing documentation; capitalise it only when sentence grammar requires it.


- Wake-word detection is local to the ESP32-S3.
- Do not upload microphone audio to the cloud before the wake word is recognised.
- After wake-word detection, stream audio to one fixed cloud speech-recognition provider.
- Stop recording automatically after silence is detected.
- Use one fixed cloud AI provider and model.
- Stream AI output as it is generated.
- Speech responses are intended to use local lightweight English TTS.
- The requested spoken style is natural and conversational.
- Memory is session-only; do not persist conversation history in v1.
- English only.
- The physical microphone disconnect is authoritative. Firmware must never claim the microphone is muted merely because a software flag is set.

### 1.4 Smart home and apps

The first-release app list is Clock, Weather, AI Assistant, Timers, Calendar, Smart Home, Music, System Diagnostics and Settings. The chosen smart-home ecosystem is Google Home only. Smart-home categories include lights/RGB, plugs/switches, climate, fans, sensors, locks, cameras, speakers/TVs and other supported devices. The UI groups devices by room. The selected commands include on/off, brightness/colour, temperature, fan speed, sensor readings, media controls and device status.

The first release can activate existing scenes, view existing automations, schedule actions and trigger actions based on supported sensor events. It is not required to create or edit scenes/automations. Sensitive actions require confirmation. Device status refresh is manual. When the integration is offline, show an offline indicator and disable unavailable controls.

### 1.5 Notifications and system

- Notification sources selected: user-created reminders, system errors/warnings and internet/Wi-Fi disconnection.
- Notification presentation: full-screen.
- Notifications must never interrupt an active application. Queue them and show them only at a safe navigation point.
- Notification history/retention is configurable.
- Actions selected: dismiss one notification and clear all notifications.
- Quiet hours support both a manual toggle and a schedule.
- Quick settings: brightness, volume, Wi-Fi status, restart and Settings.
- First-time Wi-Fi setup uses a temporary access point and browser-based provisioning.
- Reconnect automatically after Wi-Fi loss.
- Cloud services are used for external integrations; the local wake-word detector and local TTS are deliberate local-processing exceptions.
- Remote access is through a cloud service.
- Persistent settings use NVS, with a microSD backup. Character assets are on microSD.
- Firmware OTA downloads automatically, but installation approval is unresolved because Q070 says manual approval and Q121 says install directly after download.
- Firmware SDK: ESP-IDF. IDE: VS Code with Espressif ESP-IDF extension.
- The user has not chosen Q092–Q095: task model, GUI library, app structure and inter-component communication. The recommendations below provide a coherent default, not a confirmed choice.

## 2. Recommended overall architecture

### 2.1 Separation of responsibilities

Do not put display drawing, audio capture, cloud networking, settings and app logic into `src/main.cpp`. Keep `main.cpp` as a thin startup orchestrator and put subsystem code in separate ESP-IDF components under `/code/components/`.

Recommended layers:

1. **Board support and drivers:** SPI displays, I2S RX/TX, GPIO input, SD card, backlight control.
2. **Platform services:** Wi-Fi, provisioning, time sync, NVS, filesystem, TLS/HTTP/WebSocket, OTA.
3. **Joshu core:** state machine, event types, settings model, app registry, notification queue.
4. **User interface:** main display shell, horizontal navigation, settings screens and app screens.
5. **Character renderer:** loads owner-authored frames from microSD and renders the current character state.
6. **Voice subsystem:** microphone acquisition, local wake word, voice activity/silence detection, upload stream, response text and local TTS.
7. **Cloud backend:** device identity, speech provider, AI provider, remote device session, config backup and error-only telemetry.
8. **Companion integration:** a separate Android app is the currently documented way to use Google's Home APIs. It is not ESP-IDF firmware.

### 2.2 Recommended code architecture for Q092–Q095

These choices are recommendations to unblock the codebase:

| Open question | Recommended default | Why |
|---|---|---|
| Q092: concurrency | FreeRTOS tasks with bounded queues | Audio capture, UI, storage and networking have different timing needs. |
| Q093: GUI | LVGL 9 for the main screen; a small custom renderer for the round character screen | The rectangular display has widgets/pages; the round screen mostly renders supplied frames. |
| Q094: apps | Statically linked, modular applications registered in an app registry | Each app stays separate without adding dynamic plugin loading complexity. |
| Q095: communication | Hybrid: ESP event loop for subsystem events, queues for audio/data, direct calls for local synchronous APIs | Prevents tight coupling without turning every function call into an asynchronous event. |

LVGL can be integrated as an ESP-IDF component. Espressif's `esp_lvgl_port` supports LVGL 8/9 and includes input support such as rotary encoders. Pin its version rather than allowing dependencies to drift. See the LVGL ESP-IDF integration guide: <https://lvgl.io/docs/open/integration/chip_vendors/espressif/add_lvgl_to_esp32_idf_project>.

### 2.3 High-level data flow

```text
EC11 / mute switch ──> input service ───────────┐
                                                │
I2S microphone ──> local AFE + WakeNet ──wake──> voice session
                                                │
Main SPI TFT <── UI/app registry <── core event bus
Round SPI LCD <── character state <── core event bus
                                                │
voice session ──WSS/TLS audio stream──> Joshu backend
                                                │
                                      cloud speech recognition
                                                │ transcript
                                      fixed cloud AI provider
                                                │ streaming text
                                      device receives text chunks
                                                │
                                      local English TTS engine
                                                │ PCM samples
                                      I2S speaker output

Joshu backend <── authenticated cloud session ──> ESP32-S3
Android companion app <── authenticated relay ──> backend
       │
       └── Google Home Android APIs + user-granted OAuth permissions
```

## 3. Repository and project layout

### 3.1 Repository layout to preserve

The repository root is fixed by the project owner. Do not move, rename or replace the existing root-level project files or artwork as part of the firmware refactor:

```text
Joshu/
├── BOM.csv
├── JOURNAL.md
├── LICENSE
├── README.md
├── code/
│   ├── include/
│   │   └── config.h
│   ├── platformio.ini
│   └── src/
│       └── main.cpp
├── gitignoretemplate.txt
└── images/
    ├── avatar/
    │   ├── bootimage.kra
    │   ├── bootimage.kra~
    │   └── idle/
    ├── bannerimg2.png
    └── joshubanner.png
```

**`/code` is the PlatformIO project root.** Run PlatformIO commands from that directory, not from the repository root. Everything added or reorganised for the implementation belongs inside `/code`; the root `BOM.csv`, `JOURNAL.md`, `LICENSE`, `README.md`, `gitignoretemplate.txt` and `images/` assets remain where they are.

### 3.2 Target layout inside `/code`

The following is the recommended expanded layout. It preserves the existing `include/config.h`, `platformio.ini` and `src/main.cpp` paths, while adding only folders/files under `/code`:

```text
Joshu/code/
├── platformio.ini
├── .gitignore
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions.csv
├── boards/
│   └── joshu_firebeetle2_n16r8.json
├── include/
│   ├── config.h
│   └── joshu/
│       ├── app_config.h
│       └── version.h
├── src/
│   ├── CMakeLists.txt
│   └── main.cpp
├── components/
│   ├── joshu_core/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_core.h
│   │   └── joshu_core.c
│   ├── joshu_board/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_board.h
│   │   └── joshu_board.c
│   ├── joshu_display/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_display.h
│   │   ├── main_display.c
│   │   └── character_display.c
│   ├── joshu_ui/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_ui.h
│   │   ├── ui_shell.c
│   │   ├── ui_navigation.c
│   │   └── screens/
│   ├── joshu_character/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_character.h
│   │   ├── character_state.c
│   │   ├── character_assets.c
│   │   └── character_renderer.c
│   ├── joshu_input/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_input.h
│   │   ├── encoder.c
│   │   └── microphone_privacy.c
│   ├── joshu_audio/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_audio.h
│   │   ├── audio_capture.c
│   │   ├── audio_playback.c
│   │   └── audio_convert.c
│   ├── joshu_voice/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_voice.h
│   │   ├── wakeword.c
│   │   ├── vad.c
│   │   ├── voice_session.c
│   │   └── speech_output.c
│   ├── joshu_network/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_network.h
│   │   ├── wifi_manager.c
│   │   ├── provisioning.c
│   │   └── cloud_session.c
│   ├── joshu_storage/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_storage.h
│   │   ├── settings_nvs.c
│   │   ├── sdcard.c
│   │   └── backup.c
│   ├── joshu_apps/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_app.h
│   │   ├── app_registry.c
│   │   ├── clock/
│   │   ├── weather/
│   │   ├── assistant/
│   │   ├── timers/
│   │   ├── calendar/
│   │   ├── smart_home/
│   │   ├── music/
│   │   ├── diagnostics/
│   │   └── settings/
│   ├── joshu_notifications/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_notifications.h
│   │   └── notifications.c
│   ├── joshu_cloud_client/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_cloud_client.h
│   │   ├── cloud_api.c
│   │   └── cloud_protocol.c
│   ├── joshu_ota/
│   │   ├── CMakeLists.txt
│   │   ├── include/joshu_ota.h
│   │   └── ota_manager.c
│   └── joshu_diagnostics/
│       ├── CMakeLists.txt
│       ├── include/joshu_diagnostics.h
│       └── diagnostics.c
├── services/
│   ├── README.md
│   ├── joshu_backend/
│   └── google_home_companion/
├── tools/
│   └── avatar_pack/
│       ├── README.md
│       └── build_avatar_pack.py
├── test/
│   ├── test_core/
│   ├── test_character_manifest/
│   ├── test_protocol/
│   └── fixtures/
└── generated/
    └── sdcard/
        └── joshu/character/
```

Folders such as `services/`, `tools/`, `test/` and `generated/` are not part of the ESP32 firmware build unless explicitly registered. `services/joshu_backend` is separately deployed backend code. `services/google_home_companion` is a placeholder for the separately built companion application if that route is approved. The PlatformIO build must compile firmware from `src/` and the local ESP-IDF components in `components/` only.

The PlatformIO/ESP-IDF integration uses the ESP-IDF CMake project structure: a project-level `CMakeLists.txt` in `/code`, plus a component `CMakeLists.txt` in the configured source directory `/code/src`. PlatformIO automatically scans a project-level `components/` folder for ESP-IDF components. References: [PlatformIO ESP-IDF project structure](https://docs.platformio.org/en/latest/frameworks/espidf.html) and [ESP-IDF components](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/build-system.html).

### 3.3 Responsibilities of the existing files

| Existing path | Responsibility after the refactor |
|---|---|
| `/code/platformio.ini` | PlatformIO environment, ESP-IDF framework, board definition, monitor speed, partition table and build options. |
| `/code/.gitignore` | Ignore PlatformIO build products, local SDK configuration, generated SD-card packs and local secrets without changing the repository-root template. |
| `/code/include/config.h` | Compile-time product constants and feature defaults. Keep secrets and runtime user preferences out of this file. |
| `/code/src/main.cpp` | Thin C++ entry point. Initialise the app in order and delegate work to components. |
| `/code/src/CMakeLists.txt` | Register `main.cpp` as the ESP-IDF main component and declare dependencies. |
| `/code/CMakeLists.txt` | ESP-IDF root CMake project required by PlatformIO's ESP-IDF framework integration. |
| `/code/sdkconfig.defaults` | Default ESP-IDF build configuration, including verified PSRAM and security options. |
| `/code/partitions.csv` | Firmware OTA slots, NVS, NVS keys if used, and other internal flash partitions. It does not describe the microSD card. |
| `/code/boards/` | Project-local PlatformIO board manifest for the exact FireBeetle N16R8 variant. |
| `/code/components/` | Modular ESP-IDF components. |
| `/code/test/` | Automated tests and host/device test fixtures. |
| `/code/tools/avatar_pack/` | Host-side artwork conversion and validation utilities. |
| `/code/generated/sdcard/` | Generated microSD file tree for copying to the removable card. Do not treat this as an ESP-IDF flash filesystem image. |

`config.h` should contain constants such as the display name `Joshu` and wake-word text `josh`, but it must not contain API credentials, Wi-Fi passwords or user-editable preferences. Use NVS for runtime settings.

### 3.4 Keep artwork source files separate from runtime assets

The project owner's original art remains under repository-root `images/avatar/`. The `.kra` file is a Krita source project, and `.kra~` is a Krita backup; neither is a runtime image format that the ESP32 firmware should attempt to decode.

The host-side tool `/code/tools/avatar_pack/build_avatar_pack.py` should accept exported PNG frames from `../images/avatar/`, validate dimensions and colour format, convert them to the chosen runtime format, and write a manifest plus frame files into `/code/generated/sdcard/joshu/character/`. Copy that generated tree to the microSD card as `/joshu/character/`. Keep the source drawings untouched. The generated output should not be placed in PlatformIO's default `data/` directory or uploaded as SPIFFS/LittleFS, because Q103 selected microSD storage rather than an internal flash filesystem.
### 3.5 Component ownership rule

Each component must own its internal state. Other components use its public header under `include/`. Do not include another component's private `.c` file or reach into its global variables.

For example, only `joshu_storage` should call NVS or mount the SD filesystem. The character renderer requests an asset through `joshu_storage`; it should not independently mount/unmount the card.

## 4. Development environment and PlatformIO bootstrap

### 4.1 Project root and tooling

**CONFIRMED:** VS Code is the editor, ESP-IDF is the firmware framework, and the repository already has `/code/platformio.ini`.

**RECOMMENDED for this repository:** Use the PlatformIO extension/CLI to configure, build, upload and monitor this PlatformIO project, with `framework = espidf`. The ESP-IDF framework remains the firmware framework; PlatformIO is the project/build front-end. Do not alternate between PlatformIO and a separately generated native ESP-IDF project in the same `/code` folder. The ESP-IDF extension can remain installed for navigation or tools, but PlatformIO should own the build commands for this project.

Open the repository in VS Code, then open `/code` as the PlatformIO project root. All commands below are run from `/code`.

### 4.2 PlatformIO configuration

Use the following as a starting point for `/code/platformio.ini`. The exact PlatformIO Espressif32 platform release must be pinned after checking compatibility with the chosen ESP-IDF and ESP-SR versions; do not use an unbounded floating update for release builds.

```ini
[platformio]
default_envs = joshu_firebeetle2_n16r8
src_dir = src
include_dir = include
test_dir = test
boards_dir = boards

[env:joshu_firebeetle2_n16r8]
platform = platformio/espressif32
board = joshu_firebeetle2_n16r8
framework = espidf
monitor_speed = 115200
board_build.partitions = partitions.csv
```

The board name above refers to a **project-local custom board manifest** in `/code/boards/joshu_firebeetle2_n16r8.json`, not the generic upstream N4 board profile. PlatformIO's published `dfrobot_firebeetle2_esp32s3` manifest is documented as a 4 MB board, while DFRobot identifies SKU DFR0975 as ESP32-S3-WROOM-1-N16R8 with 16 MB flash and 8 MB PSRAM. Do not silently build the N16R8 board with a 4 MB flash layout. Create the custom manifest by copying the upstream board manifest and updating the flash size/capacity fields for the actual N16R8 module; configure octal PSRAM in ESP-IDF defaults and verify the runtime-reported flash/PSRAM sizes on the actual board. References: [PlatformIO board profile](https://docs.platformio.org/en/latest/boards/espressif32/dfrobot_firebeetle2_esp32s3.html), [PlatformIO custom boards](https://docs.platformio.org/en/latest/platforms/creating_board.html), [DFRobot DFR0975 specification](https://wiki.dfrobot.com/dfr0975).

Do not copy a custom board JSON from an unrelated ESP32-S3 board. Start with the current PlatformIO FireBeetle board manifest, then alter only fields verified against the DFR0975 N16R8 datasheet/wiki and the module installed on your board. Keep the custom manifest inside `/code/boards/` so no root-level file is added.

### 4.3 ESP-IDF CMake files required by PlatformIO

Create `/code/CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.16.0)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(joshu_firmware)
```

Create `/code/src/CMakeLists.txt`:

```cmake
idf_component_register(
    SRCS "main.cpp"
    INCLUDE_DIRS "../include"
    REQUIRES
        joshu_core
        joshu_board
        joshu_display
        joshu_input
        joshu_storage
        joshu_network
        joshu_voice
        joshu_ui
)
```

The `REQUIRES` list must match component names that actually exist under `/code/components`. Add each dependency as its component is created; do not leave a dependency name in the list if the component does not exist yet. Each component needs its own `CMakeLists.txt` with `idf_component_register(...)`. PlatformIO's ESP-IDF integration requires both the root CMake file and a CMake file inside the configured source directory. It also documents that C++ sources must be explicitly listed in `idf_component_register` for CMake's project model.

### 4.4 Keep `config.h` boring and safe

`/code/include/config.h` is a compile-time header, not a secret store or a runtime settings database. Use it for build-time constants and names shared by modules. Example:

```c
#pragma once

#define JOSHU_DEVICE_NAME       "Joshu"
#define JOSHU_WAKE_WORD_TEXT    "josh"
#define JOSHU_WAKE_WORD_LABEL   "josh"
#define JOSHU_CHARACTER_ROOT    "/sdcard/joshu/character"
#define JOSHU_LOG_TAG           "joshu"

/* Do not put API keys, Wi-Fi passwords, OAuth tokens,
 * user settings, or private conversation content here. */
```

Do not hard-code unresolved display resolution, controller IDs, GPIO assignments, TTS model paths or cloud-provider endpoints in this header. Put verified board-specific compile settings in the board/configuration layer, and user-editable values in the Settings app backed by NVS.

### 4.5 `main.cpp` and C linkage

The ESP-IDF application entry point is still named `app_main`, even though its source file is C++. It must be declared with C linkage so the ESP-IDF startup code can find the expected symbol. Keep it short:

```cpp
#include "esp_err.h"
#include "esp_log.h"
#include "joshu_core.h"
#include "joshu_board.h"

extern "C" void app_main(void)
{
    ESP_LOGI("joshu", "Starting Joshu firmware");

    ESP_ERROR_CHECK(joshu_board_init());
    ESP_ERROR_CHECK(joshu_core_init());
    ESP_ERROR_CHECK(joshu_core_start());
}
```

This is an entry-point skeleton, not a complete implementation. Add the real initialisation order from Section 5 as the required components exist. Public headers included from C++ should wrap C declarations with `#ifdef __cplusplus extern "C" { ... } #endif` guards.

### 4.6 Build, configure, upload and monitor

Run the following commands from `/code`:

```bash
# Build the default environment
pio run

# Run ESP-IDF menuconfig through PlatformIO
pio run -t menuconfig

# Clean generated build output
pio run -t clean

# Upload firmware through the selected serial port
pio run -e joshu_firebeetle2_n16r8 -t upload --upload-port PORT

# Open the serial monitor
pio device monitor --baud 115200 --port PORT
```

Replace `PORT` with the serial device path discovered on the development computer. Do not invent a port name or put a machine-specific port path into committed configuration. Use the PlatformIO project tasks from VS Code or the CLI, not `idf.py create-project` or `idf.py build` against this same PlatformIO project.

### 4.7 Dependency and version management

- Pin the PlatformIO Espressif32 platform version after choosing a mutually compatible ESP-IDF and ESP-SR release.
- Keep third-party ESP-IDF components under `/code/components/` or reference a version-pinned source using the ESP-IDF component dependency mechanism supported by the selected PlatformIO platform release.
- Do not use Arduino `lib_deps` for an ESP-IDF-only component unless that library explicitly supports ESP-IDF and the dependency is configured correctly.
- Record the chosen ESP-IDF, ESP-SR, LVGL (if accepted), audio codec and provider protocol versions in `/code/README.md` or `/code/services/README.md`.
- Keep build output, temporary generated binaries, local secrets and machine-specific files out of Git. Add `/code/.gitignore` with at least `.pio/`, `sdkconfig`, `sdkconfig.old`, `generated/sdcard/`, `*.pem`, local token files and any temporary build products. Do not add provider keys or Wi-Fi passwords to `config.h`, `platformio.ini`, `sdkconfig.defaults` or source control.

### 4.8 N16R8 capacity and PSRAM validation

This is a required early check. PlatformIO's generic FireBeetle 2 ESP32-S3 entry is shown as 4 MB flash, while the DFRobot DFR0975 SKU selected in the BOM is N16R8. The local board manifest, partition table, image header and ESP-IDF PSRAM configuration must agree with the actual board. At first boot, log the detected flash capacity and available PSRAM. Stop release work if the runtime does not detect the expected capacity; do not work around a mismatch by merely changing a C macro.
## 5. Boot sequence and application entry point

### 5.1 Required boot order

Implement startup as explicit stages. Return an error state from each stage instead of allowing half-initialized subsystems to continue silently.

1. Start logging and collect reset reason / firmware version.
2. Initialise NVS and load a versioned configuration structure.
3. Initialise the default event loop and network interfaces.
4. Initialise the SD card and mount its filesystem. Character assets are unavailable until this succeeds.
5. Initialise both displays and the input service.
6. Run the selected basic startup checks: display initialisation, Wi-Fi state and storage availability.
7. Start the UI and show the character startup animation.
8. Initialise Wi-Fi provisioning if no credentials exist; otherwise connect as a station.
9. Start cloud session after connectivity and device authentication are available.
10. Start wake-word detection only if the physical microphone privacy state permits it.
11. Enter the clock/home idle state.

The device must remain usable for local clock/settings/diagnostics even if the cloud is unavailable, but do not invent offline functionality that was not selected. AI requests should produce a clear error as specified.

### 5.2 `src/main.cpp` should orchestrate, not contain business logic

Use the short `main.cpp` entry point from Section 4.5. The full boot sequence should be implemented in a core function such as `joshu_core_startup()` so it can be tested independently. `main.cpp` should call the bootstrap functions and then return control to FreeRTOS tasks; it should not contain display drawing, API parsing, animation scheduling or application logic.

The `joshu_*` interfaces in the examples are contracts to implement under `/code/components/`. They are not pre-existing functions. `joshu_voice_init()` prepares local microphone/wake-word processing only. It must not start cloud audio streaming until the local wake-word detector recognises “josh” and the physical microphone privacy switch confirms that capture is allowed.

## 6. State machine and event model

### 6.1 Keep three state domains separate

Do not make one giant enum attempt to describe the whole device. Use separate state domains:

- **System state:** booting, provisioning, connecting, ready, degraded, error.
- **UI state:** home, app active, settings, notification pending, diagnostics.
- **Character state:** startup, idle animation, sleeping, waking, listening, thinking, confused, privacy-muted. A speaking state may be added if the owner chooses the corresponding animation.

This prevents combinations such as `SMART_HOME_THINKING_OFFLINE_MUTED` from turning into an unmaintainable enum.

### 6.2 State transition outline

```text
BOOTING
  ├─ required local startup failed ─> ERROR / DIAGNOSTICS
  └─ local startup passed ──────────> PROVISIONING or CONNECTING
                                        │
                                        └─> HOME_IDLE
                                              │
                         dial input ──────────┼─> APP_ACTIVE
                         idle timeout ───────┘      │
                                                   └─ app timeout -> HOME_IDLE

HOME_IDLE + idle animation timer -> CHARACTER_IDLE_ANIMATION
HOME_IDLE + sleep timer          -> CHARACTER_SLEEPING
CHARACTER_SLEEPING + wake word    -> CHARACTER_WAKING -> LISTENING
LISTENING + speech frames        -> VOICE_STREAMING
VOICE_STREAMING + final transcript -> AI_THINKING
AI_THINKING + streamed text      -> LOCAL_TTS_PLAYBACK
LOCAL_TTS_PLAYBACK + done        -> HOME_IDLE or prior UI state
Any cloud/network error          -> CHARACTER_CONFUSED + error notification
Physical mic disconnect          -> PRIVACY_MUTED; no mic capture or upload
```

The exact timeout separating idle animation from sleeping has not been decided. Keep it configurable internally until the user selects a value. Q005 controls return-home timeout; it must not automatically be reused as the character sleep timeout.

### 6.3 Events

Use typed events for state changes. Example event IDs:

```c
ESP_EVENT_DECLARE_BASE(JOSHU_EVENT);

/* Define this exactly once in joshu_events.c: */
/* ESP_EVENT_DEFINE_BASE(JOSHU_EVENT); */

typedef enum {
    JOSHU_EVT_BOOT_COMPLETE = 1,
    JOSHU_EVT_WIFI_CONNECTED,
    JOSHU_EVT_WIFI_DISCONNECTED,
    JOSHU_EVT_STORAGE_READY,
    JOSHU_EVT_STORAGE_FAILED,
    JOSHU_EVT_ENCODER_ROTATED,
    JOSHU_EVT_ENCODER_PRESSED,
    JOSHU_EVT_ENCODER_LONG_PRESSED,
    JOSHU_EVT_MIC_PRIVACY_CHANGED,
    JOSHU_EVT_WAKE_WORD_DETECTED,
    JOSHU_EVT_VAD_SPEECH_STARTED,
    JOSHU_EVT_VAD_SILENCE_TIMEOUT,
    JOSHU_EVT_TRANSCRIPT_FINAL,
    JOSHU_EVT_AI_STREAM_STARTED,
    JOSHU_EVT_AI_TEXT_CHUNK,
    JOSHU_EVT_AI_STREAM_FINISHED,
    JOSHU_EVT_TTS_PLAYBACK_STARTED,
    JOSHU_EVT_TTS_PLAYBACK_FINISHED,
    JOSHU_EVT_CLOUD_ERROR,
    JOSHU_EVT_TIMER_FINISHED,
    JOSHU_EVT_NOTIFICATION_READY,
    JOSHU_EVT_OTA_AVAILABLE,
    JOSHU_EVT_OTA_FAILED,
} joshu_event_id_t;
```

Use the ESP-IDF event loop for cross-component events. Use FreeRTOS queues or stream buffers for high-volume audio. Do not post every audio sample as a system event.

## 7. Task model (recommended resolution of Q092)

### 7.1 Start with a small number of tasks

Recommended tasks:

| Task | Responsibility | Rules |
|---|---|---|
| UI/LVGL task | Render UI and process UI events | All LVGL mutations must occur under the LVGL port's locking rules. |
| Audio capture task | Read I2S microphone DMA blocks | Must not block on network, SD or UI operations. |
| Wake/voice task | Run wake detector, VAD and voice session state | Consume bounded audio blocks; report events. |
| Network task | Maintain authenticated cloud connection and stream messages | Never block the UI or audio capture task. |
| Storage worker | Read character frames and write settings/backups | Serialize access to the SD card. |
| Core/system task | State machine, timers, health status and notifications | Keep callbacks short. |

Do not create a task for every application. Apps are stateful modules called by the UI/core framework. Add tasks only after profiling shows a genuine need.

### 7.2 Queue policy

- Use a bounded audio ring buffer. Define what happens when it fills: drop stale pre-roll frames and raise a diagnostic counter; never allocate unbounded buffers.
- Use a short UI event queue. Coalesce repeated rotary encoder events if the UI is behind.
- Use a separate network receive queue for response text/audio metadata.
- Use a storage request queue so two modules never read the SD filesystem concurrently without coordination.
- Define queue depths and stack sizes through measured high-water marks, not guesses.

### 7.3 Concurrency rules

- No blocking network call from the UI thread.
- No filesystem read from an I2S callback.
- No LVGL API calls from arbitrary background tasks.
- Do not hold a mutex while waiting for cloud data.
- All cross-task payloads must have explicit ownership and cleanup.
- Log stack high-water marks and queue overflow counters in diagnostics.

## 8. Display and GUI code

### 8.1 Recommended approach (Q093)

Use LVGL for the 3.5-inch main screen. Keep the 240 × 240 character screen on a smaller custom renderer that loads one frame at a time from microSD. This avoids forcing every character animation through a heavyweight page/widget hierarchy.

The exact 3.5-inch controller, resolution, colour order and init sequence are PLACEHOLDERS. Keep these behind a `main_display_driver` interface so changing the panel does not rewrite app code.

### 8.2 Display driver interfaces

Create a public display API such as:

```c
typedef enum {
    JOSHU_DISPLAY_MAIN,
    JOSHU_DISPLAY_CHARACTER,
} joshu_display_id_t;

esp_err_t joshu_display_init(void);
esp_err_t joshu_display_set_backlight(uint8_t percent);
esp_err_t joshu_display_main_flush(const void *pixels, size_t bytes);
esp_err_t joshu_display_character_blit_rgb565(
    uint16_t x, uint16_t y,
    uint16_t width, uint16_t height,
    const uint16_t *pixels);
```

Use ESP-IDF LCD/SPI drivers below this interface. Keep the main and round display SPI bus handles separate. Do not put SPI host IDs or GPIO numbers in app code.

### 8.3 Main screen layout

Implement these screens:

- Clock home screen: large 12-hour time, date/day if desired, no extra widgets by default.
- Horizontal app navigator: rotate EC11 to move between app entries; press to enter.
- Settings navigator: horizontal category/pages with consistent back/home behaviour.
- App screens: one root view per selected app.
- Full-screen notification screen: only shown at a safe point when no active app would be interrupted.
- System diagnostics screen: exact fields selected in Q071.

Preset layouts are a list of named layout definitions compiled into firmware or stored in the UI config. Do not implement arbitrary widget drag/drop in v1.

### 8.4 Input mapping

Implement raw encoder reading in `joshu_input`, then map it to semantic events in a separate layer:

- Clockwise: `NAV_NEXT`.
- Counter-clockwise: `NAV_PREVIOUS`.
- Short press: `SELECT`.
- Long press/back and double-click behaviour remain configurable because Q007 says custom dial actions.

Debounce the physical switch. Use a state machine with timestamps to distinguish short press, long press and double press. Avoid doing navigation directly inside a GPIO ISR.

### 8.5 Time-based brightness

Store a schedule in NVS, such as daytime brightness and nighttime brightness with user-editable transition times. Use the ESP-IDF LEDC driver if the selected display board exposes a PWM-compatible backlight input. Manual brightness changes set an override flag; reset clears it and re-enables the schedule.

Time zone selection is unresolved. Do not hard-code a time zone. Add a timezone setting before release and use network time sync when available. If time is invalid after boot, use a safe default brightness and show that clock time is not yet synchronised.

## 9. Character asset and animation system

### 9.1 Asset format recommendation

The user draws the expressions and frames. To make the renderer predictable, define one export format before drawing many frames:

- Canvas: 240 × 240 pixels to match the round display's native resolution.
- Recommended pixel format: RGB565 raw frames for simple, predictable decoding.
- Keep one animation as a numbered frame sequence plus a manifest entry.
- Keep static expressions as one frame.
- Do not store decoded full-size frames for every animation in RAM.
- Load frames from microSD on demand and use a small bounded frame cache.

One uncompressed 240 × 240 RGB565 frame is 115,200 bytes. This is a useful baseline for estimating microSD space and frame-cache memory.

Example directory:

```text
/sdcard/joshu/character/
├── manifest.json
├── startup/
│   ├── frame_000.rgb565
│   └── frame_001.rgb565
├── idle/
│   ├── frame_000.rgb565
│   └── frame_001.rgb565
├── sleep/
├── wake/
├── listening/
├── thinking/
├── confused/
├── privacy/
└── speaking/      # optional until the owner selects a speaking expression
```

### 9.2 Manifest example

```json
{
  "version": 1,
  "canvas": { "width": 240, "height": 240 },
  "pixel_format": "rgb565",
  "animations": {
    "startup": { "path": "startup", "frames": 2, "fps": 8, "loop": false },
    "idle": { "path": "idle", "frames": 2, "fps": 2, "loop": true },
    "sleep": { "path": "sleep", "frames": 1, "fps": 1, "loop": true },
    "wake": { "path": "wake", "frames": 2, "fps": 8, "loop": false },
    "listening": { "path": "listening", "frames": 1, "fps": 1, "loop": true },
    "thinking": { "path": "thinking", "frames": 2, "fps": 3, "loop": true },
    "confused": { "path": "confused", "frames": 1, "fps": 1, "loop": true },
    "privacy": { "path": "privacy", "frames": 1, "fps": 1, "loop": true }
  }
}
```

This example is a format proposal, not a confirmed art/animation design. Validate the manifest at boot. If a frame is missing or corrupt, show a generated fallback expression and report an asset error; do not crash the entire firmware.

### 9.3 Renderer behaviour

Implement a small finite state machine:

```c
typedef enum {
    CHAR_STARTUP,
    CHAR_IDLE,
    CHAR_SLEEP,
    CHAR_WAKE,
    CHAR_LISTENING,
    CHAR_THINKING,
    CHAR_CONFUSED,
    CHAR_PRIVACY,
    CHAR_SPEAKING
} character_state_t;

void character_set_state(character_state_t state);
void character_tick(uint32_t elapsed_ms);
```

The display task requests the next frame based on `character_state_t`. Keep the rendering loop deterministic and independent from AI/network callbacks. Use `CHAR_SPEAKING` only if a matching asset is later created/approved.

## 10. Storage and configuration code

### 10.1 Storage ownership

- **NVS:** Wi-Fi provisioning credentials, app settings, interface settings, audio preferences, brightness/theme preferences and versioned configuration metadata.
- **microSD:** character artwork/animation assets and a backup copy of configuration.
- **RAM only:** current AI conversation/session context and temporary streaming buffers.
- **Remote backend:** provider API keys, user account tokens where needed, network configuration backup and error/crash telemetry.

Do not put the AI provider key or speech provider key in firmware, source control or the SD card. The device should authenticate to Joshu's backend; the backend talks to providers.

### 10.2 NVS schema

Use namespaced, versioned keys. Example:

```text
namespace: device
  config_version
  timezone
  preferred_units

namespace: ui
  theme_mode
  active_layout_id
  return_home_timeout_ms
  brightness_day_percent
  brightness_night_percent
  brightness_override_enabled
  brightness_override_percent

namespace: audio
  output_volume_percent
  response_style
  silence_timeout_ms

namespace: apps
  enabled_app_mask
  app_order

namespace: wifi
  credentials (managed by provisioning component)
```

The names shown are a suggested schema. Add validation bounds for every numeric value and define defaults for missing/old keys.

### 10.3 Configuration migration

Store `config_version`. On boot:

1. Read current version.
2. If absent, write defaults.
3. If older, run one migration function per version.
4. Validate every field.
5. If a value is invalid, replace it with a default and record an error.
6. Save the migrated structure atomically as far as the NVS API allows.

Never reinterpret old keys silently. Keep migration tests with sample NVS structures.

### 10.4 Encrypted settings and backup

Enable NVS encryption using the ESP-IDF-supported key-protection configuration. Test the exact selected IDF version and board's provisioning/reflash workflow before enabling it on the only working prototype. NVS encryption is supported by ESP-IDF, but key management and flash-encryption choices must be configured deliberately: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_encryption.html>.

For network backup:

- Serialize only the user-approved configuration fields.
- Include schema version and device ID, but no raw API provider credentials.
- Encrypt the backup payload in transit with TLS and at rest on the backend.
- Require authenticated device ownership.
- Verify checksum and schema before restore.
- Make restore explicit; never overwrite live settings silently.

## 11. Wi-Fi and cloud connection

### 11.1 Provisioning

Implement first-run provisioning through a temporary SoftAP and a browser-based setup page. ESP-IDF provides Wi-Fi provisioning services and Protocomm transports, but do not assume the provisioning manager automatically supplies the exact browser UI Joshu needs. Implement the browser page and its local endpoint, or use a compatible provisioning client/protocol. The page should collect SSID/password, submit them through the protected provisioning session, then stop the temporary AP after successful configuration.

Store credentials using the provisioning/NVS path. Require the user to explicitly start provisioning again from Settings or after a factory reset; do not silently expose an open access point on every boot. Use a unique temporary setup credential or equivalent per-device setup protection rather than an open, permanent AP.

Official reference: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/provisioning/wifi_provisioning.html>.

### 11.2 Wi-Fi reconnect policy

Register for Wi-Fi and IP events. On station disconnect:

1. Mark network state disconnected.
2. Update the Wi-Fi indicator.
3. Keep the local UI and local wake-word detector running.
4. Retry with bounded exponential backoff and jitter.
5. Recreate authenticated cloud session after an IP address is obtained.
6. Do not replay old AI commands automatically.

ESP-IDF documents that `esp_wifi_connect()` makes a connection attempt and recommends application-level reconnection handling for disconnect/retry scenarios: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_wifi.html>.

### 11.3 Cloud session

Use TLS for all cloud traffic. The ESP HTTP client supports HTTPS and server certificate verification; do not disable certificate validation to “fix” certificate errors. Use the ESP x509 certificate bundle or configured root certificates: <https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/protocols/esp_http_client.html>.

Recommended device connection pattern:

- Device opens an outbound authenticated WSS connection to Joshu backend.
- Backend verifies device identity and issues a short-lived session token.
- Device sends heartbeat/status events.
- Backend sends control/configuration events over the existing connection.
- Device reconnects with backoff after disconnect.

Do not expose an inbound ESP32 web server to the public internet. Remote control should be brokered by the authenticated cloud service.

## 12. Voice capture, wake word and speech pipeline

### 12.1 Local wake-word detection

Use ESP-SR's Audio Front End and WakeNet as the first implementation candidate. Its AFE includes noise suppression, VAD and wake-word processing. The ESP32-S3 is a supported target. References:

- <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/audio_front_end/README.html>
- <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/getting_started/readme.html>

The exact wake word “josh” requires a model that actually recognizes that phrase. Do not assume the stock “Hi ESP” example model recognizes it. Espressif documents a custom wake-word process, including custom training options: <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html>.

Create a “josh” wake-word proof of concept before building the rest of the voice stack. Measure false accepts, missed wake words, CPU use and memory use in the intended room environment.

### 12.2 Audio capture

Use the ESP-IDF I2S driver to read microphone data into fixed-size DMA buffers. The ESP32-S3 has two I2S peripherals; the driver uses DMA for receive/transmit: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/i2s.html>.

The audio path should be:

1. I2S RX obtains raw microphone samples.
2. Convert the microphone's packed sample width/sign format into the format required by the selected AFE/model.
3. Feed local wake-word detection continuously while the physical mute switch is not active.
4. Keep any pre-wake audio in a short RAM ring buffer only; do not upload it.
5. On confirmed wake word, show the wake/listening character state and open a cloud voice session.
6. Stream only post-wake utterance audio to the backend.
7. Use VAD/silence detection to send end-of-utterance.

ESP-SR AFE documentation describes a channel-interleaved, 16-bit signed, 16 kHz feed format for its documented path. Confirm the exact format expected by the selected model and convert from the microphone output accordingly.

### 12.3 Silence detection

Implement an explicit VAD state machine:

- `IDLE`: no user utterance is being captured.
- `SPEECH_START`: VAD indicates speech; start/continue upload.
- `SPEECH_ACTIVE`: stream frames while speech continues.
- `SILENCE_HANGOVER`: keep a short configurable trailing window to avoid chopping natural pauses.
- `UTTERANCE_END`: stop capture and send end-of-utterance to backend.

The silence threshold, trailing duration and maximum utterance duration are not selected. Start with model/provider defaults, then tune through recordings and tests. Do not invent a single fixed threshold before evaluating the microphone signal.

### 12.4 Physical privacy state

When the physical microphone disconnect is active:

- Stop or disable microphone capture.
- Stop the wake-word engine from receiving audio.
- Clear any buffered microphone samples.
- Do not open an audio upload session.
- Update the UI/character privacy state if that indicator is implemented.

The GPIO readout may report the switch position, but it is not the privacy boundary. The actual physical disconnect is the boundary. When unmuted, reinitialise or re-enable the input path safely before resuming detection.

### 12.5 Local English TTS is a blocker

Do not use ESP-SR's built-in speech synthesis for English. The current ESP-SR getting-started documentation explicitly describes its speech synthesis as Chinese-only: <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/getting_started/readme.html>.

Create a provider-independent local TTS interface:

```c
typedef esp_err_t (*joshu_tts_pcm_cb_t)(
    const int16_t *pcm, size_t sample_count, void *user_ctx);

typedef struct {
    esp_err_t (*init)(void);
    esp_err_t (*synthesize_stream)(
        const char *utf8_text,
        joshu_tts_pcm_cb_t on_pcm,
        void *user_ctx);
} joshu_tts_engine_t;
```

Then build a small standalone TTS benchmark application. Test candidate offline engines for:

- English pronunciation quality.
- Flash/PSRAM consumption.
- Peak and sustained CPU use.
- RAM required per sentence/chunk.
- Synthesis latency.
- PCM sample format compatibility with the speaker output path.

Do not select or claim a working engine until a real ESP32-S3 build passes this benchmark. If no local English engine fits, the owner must explicitly revise Q100 or move TTS to a separate local service. Do not silently switch to cloud TTS because Q100 selected local synthesis.

### 12.6 Wake word while speaking / interruption semantics

Q113 requires speech playback to stop immediately when “josh” is detected. Q115 says long responses should be spoken in chunks and allow interruption. Q112 says the AI request itself cannot be cancelled.

Recommended interpretation, pending confirmation:

- Stop local speaker playback immediately.
- Start listening for the new utterance.
- Do not send an upstream cancellation command for the existing AI request.
- Mark the old playback generation as stale and discard its later TTS chunks.
- Let the old cloud request finish in the background, or ignore its result once it completes.
- Associate every response chunk with a request ID so old chunks cannot be played as part of the new response.

This preserves “no request cancellation” while allowing speech playback to be interrupted.

## 13. Cloud backend code

### 13.1 Why a backend is required

Do not embed cloud AI or speech API keys in ESP32 firmware. A firmware binary can be extracted from a physical device. The ESP32 should authenticate to a Joshu backend; the backend stores provider secrets and calls the selected fixed providers.

### 13.2 Recommended backend services

Create these backend modules:

- `device_auth`: provision device identity, validate device tokens and revoke devices.
- `voice_gateway`: accept streaming audio, call the fixed STT provider and return transcript events.
- `assistant`: call the fixed AI model with session-only context and stream response text.
- `smart_home_bridge`: communicate with the separately authorized Google Home companion integration.
- `weather_provider`: fetch weather data from the selected provider.
- `calendar_provider`: fetch/create calendar events only when the chosen calendar integration supports it.
- `music_provider`: provide media controls/status through the selected music provider.
- `config_backup`: receive and restore versioned configuration backups.
- `diagnostics`: accept only system errors and crash reports.
- `ota_manifest`: publish signed firmware metadata and update image locations.

The selected provider names, API versions and authentication contracts are not in the decisions yet. Use provider adapter interfaces and do not hard-code an unselected API.

### 13.3 Device API contract

Use versioned endpoints. Example HTTP endpoints:

```text
POST /v1/device/register
POST /v1/device/session
GET  /v1/device/config
POST /v1/device/backup
GET  /v1/ota/manifest
POST /v1/diagnostics/errors
```

Use a persistent WSS endpoint for streaming voice sessions and remote commands:

```text
WSS /v1/device/stream
```

Illustrative message envelope:

```json
{
  "type": "voice.start",
  "request_id": "unique-request-id",
  "device_id": "registered-device-id",
  "audio": {
    "encoding": "pcm_s16le",
    "sample_rate_hz": 16000,
    "channels": 1
  }
}
```

Binary WebSocket frames carry audio blocks. Control messages should include sequence numbers and request IDs. The backend returns messages such as:

```json
{ "type": "transcript.partial", "request_id": "...", "text": "turn on" }
{ "type": "transcript.final", "request_id": "...", "text": "turn on the bedroom light" }
{ "type": "assistant.delta", "request_id": "...", "text": "Turning on" }
{ "type": "assistant.done", "request_id": "..." }
{ "type": "request.error", "request_id": "...", "code": "provider_timeout", "message": "The service did not respond." }
```

The exact payloads are a proposed API contract, not an existing provider API. Document and version them in an OpenAPI schema or JSON Schema. Reject unknown protocol versions cleanly.

### 13.4 Timeouts and retries

Q111 selects automatic retries. Implement bounded retry policy with backoff and jitter. Retry only operations that are safe to repeat. Do not blindly retry a device-control action or event creation if it may have succeeded already. Use idempotency keys for commands that create or change state. On exhaustion, report a comprehensible user-facing error and set the character to confused.

### 13.5 AI session memory

Keep conversation context in RAM for the lifetime of the current session. Clear it when the session ends or the device reboots. Do not write prompt text, transcriptions or assistant responses into diagnostics or persistent storage. Send only the minimal context needed to the selected AI provider.

## 14. Google Home integration: separate application requirement

This is a major architecture constraint.

Google's current Home APIs are exposed as Android/iOS app SDKs. The Android Home APIs use Kotlin and require OAuth and user-granted structure/device permissions. They are not a generic ESP32 cloud REST endpoint. Official references:

- <https://developers.home.google.com/apis/android/overview>
- <https://developers.home.google.com/apis/android/get-started>
- <https://developers.home.google.com/apis/android/permissions>

Google's Cloud-to-cloud API serves a different purpose: it lets a device/service provider expose its cloud-connected products to Google Home and Google Assistant. It is not a general API for Joshu's server to control the user's existing Google Home ecosystem. Reference: <https://developers.home.google.com/cloud-to-cloud>.

**Required architecture decision:** If Joshu must control the user's existing Google Home devices, the documented Home APIs route requires a separate Android or iOS companion app with user permission. The ESP32 can send a command to the Joshu backend; the companion app executes it through the Home APIs and returns the result. This introduces phone-app availability/background-execution concerns that must be tested. If no companion app is acceptable, the Google Home-only requirement is blocked and must be revisited. Do not invent an unofficial Google Home REST API.

Recommended Android project modules:

```text
android-home-bridge/
├── app/
├── home_auth/       # Google OAuth and Home permission flow
├── home_devices/    # device/room/trait discovery and commands
├── home_automation/ # viewing supported existing automations
├── joshu_relay/     # authenticated connection to Joshu backend
└── tests/
```

Only advertise controls that the discovered device traits actually support. A “lock”, “camera”, thermostat or speaker may not expose the same command set as another device. Use capability-driven UI and handle every Home API exception. Do not expose an unsupported control merely because it appears in the broad feature wish list.

## 15. Application framework

### 15.1 Recommended app interface (Q094)

Use statically linked modular apps. Every app implements the same interface:

```c
typedef struct {
    const char *id;
    const char *display_name;
    esp_err_t (*on_open)(void);
    void (*on_close)(void);
    void (*on_event)(int32_t event_id, void *event_data);
    void (*build_view)(void *parent_container);
} joshu_app_t;
```

Register app descriptors at compile time. Do not implement runtime dynamic shared-library loading on the ESP32.

### 15.2 App responsibilities

| App | Code responsibilities |
|---|---|
| Clock | Render 12-hour time and date; use time-sync service; show unsynchronised state if time is unavailable. |
| Weather | Fetch via backend provider adapter; cache last response in RAM; show clear stale/offline status. |
| AI Assistant | Start voice sessions, display streamed text and reflect listening/thinking/speaking state. |
| Timers | Maintain monotonic deadlines; use system timer events; define reboot behaviour before persistence is added. |
| Calendar | Fetch event summaries from selected calendar service; handle OAuth/backend errors. |
| Smart Home | Render rooms and device capabilities; support manual refresh, selected actions and sensitive-action confirmation. |
| Music | Display playback metadata and send supported commands through a provider adapter. |
| System Diagnostics | Display Q071 fields and latest error/crash summaries; do not expose credentials. |
| Settings | Edit NVS-backed user settings, preset layouts, quiet hours, brightness, volume, themes, units, timeout and reset. |

The user-created reminder notification source is selected, but there is no separate Reminders app in the first-release list. Implement reminder creation through the AI/calendar flow only if the user approves that scope. Persistence after reboot is also unresolved because reminders were not selected in Q066.

### 15.3 Horizontal navigation

Maintain a stable list of enabled apps. Encoder rotation changes the selected index; press opens the selected app. Keep selection index in UI state. Instant screen changes are required; do not add animated slide/fade transitions. When inactivity timeout expires, close the active app and return home. Reset the inactivity timer on meaningful user interaction.

## 16. Notifications and quiet hours

Implement a notification queue with priority and category metadata:

```c
typedef enum {
    NOTIFY_REMINDER,
    NOTIFY_SYSTEM_ERROR,
    NOTIFY_NETWORK_STATUS
} notification_category_t;

typedef struct {
    uint32_t id;
    notification_category_t category;
    uint8_t priority;
    int64_t created_at;
    bool dismissed;
    char title[64];
    char message[192];
} joshu_notification_t;
```

Rules:

1. Never cover an active application.
2. Keep notifications queued while an app is active.
3. When the user returns home, evaluate quiet hours and show eligible notifications as full-screen.
4. A notification can be dismissed; Clear All removes all currently queued/history entries according to the selected retention setting.
5. Quiet hours suppress visible/audio notification delivery but should not erase the event.
6. Retention is configurable. The actual persistence medium for notification history remains unresolved.

## 17. Diagnostics, error handling and health monitoring

### 17.1 Error structure

Every subsystem error should include:

- subsystem name;
- stable error code;
- severity;
- timestamp if valid;
- short user-facing message;
- internal diagnostic detail;
- recoverable/non-recoverable flag.

Do not expose provider API keys, OAuth tokens, Wi-Fi passwords, audio samples, transcripts or full AI prompts in logs.

### 17.2 Remote logging policy

Q118 narrows remote telemetry to system errors and crash reports only. Do not upload general usage analytics or conversation content. Queue a small bounded number of error records in RAM while offline; upload when authenticated connectivity returns. If an error record is lost during reboot, do not silently add full debug logging as a workaround.

### 17.3 Q109 manual restart limitation

A recoverable subsystem fault can be rendered as a detailed error screen and wait for manual restart. A completely deadlocked CPU cannot reliably draw a screen or process the restart control. The implementation must distinguish:

- **Recoverable software fault:** system monitor detects a stale task/timeout; UI remains alive; show error and wait for manual restart.
- **Total CPU/interrupt lockup:** no software can guarantee a displayed error; a watchdog may reset the chip depending on ESP-IDF configuration.

This is a physical/firmware limitation, not something extra code can eliminate. Decide how hard watchdog resets should behave before release. Keep logs for detected faults and crash reports only.

## 18. OTA update implementation

### 18.1 Partition requirements

The partition table must include at least two OTA application slots (`ota_0`, `ota_1`) and an OTA data partition. Size the slots based on actual firmware binary size and leave room for growth. Add NVS/key and coredump partitions as required by the final security and diagnostics settings.

ESP-IDF OTA uses the inactive app slot for the new image and updates OTA metadata after image verification. Rollback requires the new image to pass a post-boot self-test and call the app-valid API. Official guide: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html>.

### 18.2 Update flow

Recommended flow, pending Q070/Q121 confirmation:

1. Poll authenticated OTA manifest.
2. Compare semantic version and hardware target.
3. Download image to inactive OTA slot.
4. Verify image/signature/checksum and compatibility.
5. Show update available; wait for manual approval if Q070 remains in force.
6. Set next boot partition and restart.
7. On first boot, run the basic startup self-test quickly.
8. If self-test passes, mark app valid.
9. If critical self-test fails, mark invalid and roll back.

Q121 says to install directly when downloaded; Q070 says require manual installation approval. A possible reconciliation is auto-download, then install immediately after manual approval, without a separate staging test, while still performing image integrity validation and post-boot self-test. This is an interpretation, not a confirmed rule. Confirm whether Q121 was intended to replace Q070. Never skip image validation.

## 19. Automated tests and code quality

### 19.1 Test layers

- **Unit tests:** state transitions, timeout calculations, app registry, configuration validation/migrations, encoder mapping, notification queue, protocol parser, character manifest parser.
- **Component tests:** SD mount/read failures, display driver flush, NVS read/write, Wi-Fi reconnect state, I2S frame conversion, wake/VAD event translation, OTA manifest validation.
- **Backend tests:** device authentication, WSS protocol, provider adapter errors, timeout/retry/idempotency, session-only context deletion, telemetry redaction, backup restore validation.
- **Android bridge tests:** Google OAuth/permissions, room/device discovery, trait capability checks, command results and relay reconnect.
- **End-to-end tests:** boot, Wi-Fi provisioning, home screen, app navigation, wake word, cloud STT, AI stream, local TTS, speaker interruption, smart-home request, offline state and OTA rollback.

### 19.2 Automated CI pipeline

Every pull request should:

1. Run formatting/lint checks.
2. Build firmware for `esp32s3` with the pinned toolchain.
3. Run host-executable unit tests where possible.
4. Run static analysis or compiler warnings-as-errors for project code.
5. Validate JSON manifests and cloud API schemas.
6. Run backend tests.
7. Build Android bridge and run its unit tests if that module exists.
8. Publish firmware build artifacts only from trusted branches/tags.

### 19.3 Coding standards

- Use `esp_err_t` for ESP-IDF-facing functions.
- Validate pointers, array lengths and allocation results.
- Use fixed-size buffers for audio hot paths.
- Avoid unbounded heap allocation in recurring audio/animation loops.
- Give every task a documented owner, priority, stack size and queue contract.
- Use `ESP_LOGE/W/I/D` consistently with subsystem tags.
- Never log secrets or user conversation contents.
- Check all return values from network, storage, display, I2S and OTA APIs.
- Pin dependency versions and review updates.
- Keep hardware pin constants in one board header, not distributed throughout source files.

## 20. Recommended build order

Do not implement all features in parallel. Complete each milestone before depending on it.

### Milestone 1 — Firmware skeleton

- Use the existing `/code` PlatformIO project with `framework = espidf`.
- Add the root and `src/` CMake files plus modular component directories under `/code/components/`.
- Build empty ESP32-S3 firmware.
- Add logging, NVS init, event loop, configuration schema and version.
- Add CI build.

**Done when:** clean clone builds reproducibly with pinned dependencies.

### Milestone 2 — Storage and UI shell

- Mount microSD.
- Parse/validate character manifest.
- Initialise both displays through separate driver abstractions.
- Render a test pattern and main clock.
- Add LVGL only if Q093 recommendation is accepted.
- Add encoder semantic events and horizontal app navigation.

**Done when:** clock and app menu work without cloud access.

### Milestone 3 — Character renderer

- Finalise asset export format.
- Implement manifest parser, frame loader, small frame cache and fallback art.
- Implement startup, idle, sleep, wake, listening, thinking, confused and privacy states under `/code/components/joshu_character/`.
- Add animation timing and SD read error handling.

**Done when:** all selected character states render without large recurring allocations.

### Milestone 4 — Wi-Fi and cloud session

- Implement SoftAP browser provisioning.
- Save credentials through secure NVS configuration.
- Implement station reconnect and network status.
- Authenticate to backend and maintain WSS connection.
- Add versioned message parser and request IDs.

**Done when:** device can connect, disconnect, reconnect and display clear network errors.

### Milestone 5 — Local wake word and audio upload

- Build an ESP-SR AFE/WakeNet experiment.
- Obtain/train a “josh” wake-word model and evaluate it.
- Read I2S mic frames and convert them to the model's format.
- Add VAD/silence detection.
- Verify that physical mute prevents capture and upload.
- Stream audio only after wake-word detection.

**Done when:** wake detection and upload work with measured false-trigger/missed-trigger rates.

### Milestone 6 — Cloud STT and AI

- Select one fixed STT provider and one fixed AI provider/model.
- Implement backend provider adapters.
- Stream transcript and AI response chunks.
- Implement bounded retry/idempotency and clear errors.
- Keep conversation context in RAM only and clear it at session end.

**Done when:** a spoken request becomes a streamed AI response on the main display.

### Milestone 7 — Local English TTS

- Prototype candidate local English synthesis engines independently.
- Measure memory, CPU, latency and intelligibility.
- Build streaming/chunked PCM playback to I2S.
- Implement wake-word-during-speech interruption semantics.

**Done when:** real English output runs locally within the actual board budget. Until this passes, Q100 is not complete.

### Milestone 8 — Applications and cloud providers

- Implement Clock, Weather, AI Assistant, Timers, Calendar, Smart Home, Music, Diagnostics and Settings.
- Select weather/calendar/music data providers.
- Implement room and device capability models.
- Build the Android Home API companion bridge if using the Google Home APIs route.

**Done when:** each core app completes its core task and shows meaningful provider errors.

### Milestone 9 — Persistence, notifications and OTA

- Complete NVS settings and migrations.
- Complete encrypted network backup/restore.
- Implement notifications/quiet hours.
- Implement OTA manifest, inactive slot download, validation, approval policy and rollback.

**Done when:** settings survive reboot, backup/restore validates, and failed OTA returns to working firmware.

### Milestone 10 — Release validation

- Run automated tests and full-device tests.
- Test network loss, SD removal, invalid assets, provider timeout, false wake, mute switch, TTS interruption, remote bridge loss and OTA power interruption.
- Verify no secrets/transcripts are included in remote logs.
- Confirm each first-release app and every selected interaction.

**Done when:** all core applications and core hardware work, as selected in Q122, and critical safety/privacy/recovery tests pass.

## 21. Conflicts, blockers and unresolved choices

### 21.1 Hard blockers

| Item | Why it blocks implementation | Required decision/work |
|---|---|---|
| English local TTS (Q100) | ESP-SR documented synthesis is Chinese-only. | Select and benchmark a separate local English TTS engine on ESP32-S3. |
| Google Home control (Q022–Q023) | Current Home APIs are Android/iOS SDKs; Cloud-to-cloud is a different integration direction. | Approve a companion app/relay design or revisit Google-only/cloud-only constraints. |
| Custom “josh” wake word (Q012/Q096) | Stock WakeNet examples do not prove this custom phrase. | Obtain/train a custom model and verify accuracy on the target. |
| PlatformIO board profile vs DFR0975 N16R8 | PlatformIO's generic FireBeetle S3 entry says 4 MB, while DFRobot DFR0975 is N16R8 with 16 MB flash and 8 MB PSRAM. | Add a custom board manifest under `/code/boards/`, configure PSRAM/partition table, and verify detected capacity before using OTA. |
| Exact main TFT module | Driver, resolution, colour order and init sequence are unknown. | Choose exact display controller and driver before final display code. |
| Q092–Q095 | Task, GUI, app and event architecture not selected. | Accept or change the recommendations in section 2.2. |
| Cloud provider selection | STT, AI, weather, calendar, music, logs and backup providers are unnamed. | Select providers and API contracts. |

### 21.2 Conflicts requiring confirmation

1. **Q091 vs the existing PlatformIO project:** Q091 selected VS Code with the ESP-IDF extension, while the repository contains `/code/platformio.ini`. Recommended interpretation: keep VS Code and ESP-IDF as the framework, but let PlatformIO own build/upload/monitor for this project. Do not use two separate build systems on the same project tree. If the owner specifically wants the native ESP-IDF extension to own builds, the project should be deliberately migrated away from PlatformIO rather than maintaining both.

1. **Q070 vs Q121:** Q070 says auto-download and manual installation approval. Q121 says install directly when downloaded. Recommended interpretation: download automatically, ask for approval, then install immediately with integrity validation and post-boot self-test. Confirm whether manual approval still applies.
2. **Q112 vs Q115/Q113:** Q112 forbids cancelling an AI request; Q113 and Q115 allow speech interruption. Recommended interpretation: stop playback and listen, but do not cancel the upstream AI request; discard stale chunks by request ID. Confirm.
3. **Q051 vs Q052:** Full-screen notifications must never interrupt an active app. Recommended interpretation: queue until the user returns home, then display full-screen if quiet hours allow.
4. **Q006 and character clarification:** idle animations happen while idle, and character sleeps after inactivity. Define two independent timers: return-home timeout and character sleep delay.
5. **Q066 and reminders:** reminder notifications are selected, but persistent reminders were not selected in Q066. Decide whether reminders survive power loss.
6. **Q109 and a total firmware hang:** a fully deadlocked MCU cannot render an error screen or receive manual input. Define whether a watchdog reset is acceptable for total CPU lockup while recoverable subsystem errors wait for manual restart.
7. **Q120:** the user prefers testing the complete device. Still use code-level mocks and component tests during development; do not wait until all code exists to discover interface bugs.

### 21.3 Important code-level decisions still needed

- Task priorities, stack budgets, core affinity and queue sizes.
- LVGL/custom renderer selection.
- Main TFT driver and panel resolution.
- MicroSD driver choice and filesystem layout.
- WakeNet custom model and exact ESP-SR version.
- English TTS engine.
- STT and AI provider names, model identifiers and streaming protocols.
- Google Home bridge approval and Android app ownership/authentication lifecycle.
- Weather, calendar and music provider selection.
- API endpoint hostnames, device identity and backend deployment.
- Time zone, time-sync strategy and offline clock behaviour.
- Notification retention storage and backup retention frequency.
- Exact dial mapping and double/long press behaviour.
- Character sleep delay and frame timings.
- Whether timers/reminders persist after reboot.
- OTA manual approval interpretation.

## 22. Release acceptance checklist

### Firmware
- [ ] The PlatformIO project opens and builds with `/code` as the project root.
- [ ] `/code/platformio.ini`, `/code/CMakeLists.txt` and `/code/src/CMakeLists.txt` agree on the ESP-IDF build structure.
- [ ] The custom N16R8 board manifest detects the expected 16 MB flash and 8 MB PSRAM.
- [ ] Pinned ESP-IDF build succeeds from a clean checkout.
- [ ] NVS settings load, validate and migrate correctly.
- [ ] Main TFT and GC9A01 render independently on their separate SPI buses.
- [ ] Horizontal navigation and customisable encoder mapping work.
- [ ] Home timeout and time-based brightness work.
- [ ] microSD manifest and asset failures are handled without crashing.
- [ ] Character states and idle/sleep timers work.
- [ ] Physical microphone mute prevents local capture and network upload.
- [ ] “josh” wake-word model works at acceptable measured accuracy.
- [ ] Audio streams only after the wake word.
- [ ] Silence detection closes utterances correctly.
- [ ] English TTS is actually local and meets measured resource requirements.
- [ ] Streaming AI text and spoken chunk playback work.
- [ ] Wake word during playback stops playback and listens immediately.
- [ ] Wi-Fi reconnects and error states are clear.
- [ ] Apps, notifications, settings, OTA and diagnostics work as specified.

### Backend and companion integration
- [ ] Device auth and token refresh work.
- [ ] Provider keys never appear in firmware or logs.
- [ ] STT and AI streams use request IDs and bounded retry rules.
- [ ] Session memory is cleared at session end.
- [ ] Remote telemetry contains only system errors/crash reports.
- [ ] Backups are encrypted, authenticated and schema-validated.
- [ ] Google Home bridge only offers commands supported by each discovered device.
- [ ] Companion app permission revocation and disconnect are handled.

### Release
- [ ] OTA image integrity is verified.
- [ ] Failed new firmware rolls back to a known-good slot.
- [ ] Full-device and automated tests pass.
- [ ] No secrets, raw audio, transcripts or AI prompts appear in diagnostics.
- [ ] Documentation describes known limitations and recovery procedure.

## 23. Official technical references

- PlatformIO ESP-IDF framework and project structure: <https://docs.platformio.org/en/latest/frameworks/espidf.html>
- PlatformIO FireBeetle 2 ESP32-S3 board profile: <https://docs.platformio.org/en/latest/boards/espressif32/dfrobot_firebeetle2_esp32s3.html>
- PlatformIO custom board definitions: <https://docs.platformio.org/en/latest/platforms/creating_board.html>
- DFRobot DFR0975 N16R8 hardware specification: <https://wiki.dfrobot.com/dfr0975>
- ESP-SR custom wake-word process for “josh”: <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html>

1. ESP-IDF programming guide for ESP32-S3: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/>
2. ESP-IDF SPI master: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/spi_master.html>
3. ESP-IDF I2S: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/i2s.html>
4. ESP-IDF SD/FAT filesystem: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/fatfs.html>
5. ESP-IDF NVS: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_flash.html>
6. ESP-IDF encrypted NVS: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_encryption.html>
7. ESP-IDF Wi-Fi: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_wifi.html>
8. ESP-IDF HTTPS client: <https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/protocols/esp_http_client.html>
9. ESP-IDF OTA: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html>
10. ESP-SR ESP32-S3 getting started: <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/getting_started/readme.html>
11. ESP-SR audio front end: <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/audio_front_end/README.html>
12. ESP-SR custom wake-word process: <https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html>
13. LVGL ESP-IDF integration: <https://lvgl.io/docs/open/integration/chip_vendors/espressif/add_lvgl_to_esp32_idf_project>
14. Google Home Android APIs overview: <https://developers.home.google.com/apis/android/overview>
15. Google Home Android API permissions: <https://developers.home.google.com/apis/android/permissions>
16. Google Home Cloud-to-cloud: <https://developers.home.google.com/cloud-to-cloud>

---

**End of guide.** This is the code implementation plan for Joshu v1.1. It is intentionally not a wiring guide or a claim that unverified providers, display drivers, wake-word models or TTS engines have already been selected or proven.
