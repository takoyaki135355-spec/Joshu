# Joshu firmware (`/code`)

PlatformIO project for the Joshu desk companion on the DFRobot FireBeetle 2
ESP32-S3 (DFR0975, N16R8: 16 MB flash, 8 MB octal PSRAM). The firmware is built
with the **ESP-IDF** framework; `src/main.cpp` is only a thin C++ entry point.

This tree implements the structure and code contracts from
`Joshu_Code_Implementation_Guide_v1.1.md`. It is **not** a release build. The
hardware-dependent and provider-dependent blockers listed below are real and
must stay visible until they are resolved with measurements, not guesses.

## Quick start

```bash
cd code
pio run                       # build
pio run -t menuconfig         # ESP-IDF configuration
pio run -t upload --upload-port PORT
pio device monitor --baud 115200 --port PORT
```

Run the host tests without hardware:

```bash
make -C code/test/host test
python3 -m unittest discover -s code/test/tools -v
cd code/services/joshu_backend && python3 -m unittest discover -s tests -v
```

Do not alternate between PlatformIO and a separately generated native ESP-IDF
project in this folder. PlatformIO owns build/upload/monitor.

## Pinned versions

| Component | Version | Note |
|---|---|---|
| PlatformIO Espressif32 platform | `espressif32@6.9.0` | Pinned in `platformio.ini`; verify the bundled ESP-IDF release before changing. |
| ESP-IDF | bundled with the pinned platform | Component APIs are written for the ESP-IDF 5.x `driver`/`esp_lcd` interfaces. |
| ESP-SR / WakeNet | **not integrated** | Custom "josh" model is a blocker (Milestone 5). |
| LVGL | **not used** | Q093 is unselected; the UI is a small native RGB565 renderer. Replaceable behind `joshu_ui_draw.h`. |
| cJSON | ESP-IDF `json` component | Used for manifests, backups and cloud protocol. |
| Local English TTS | **none selected** | Q100 blocker (Milestone 7); firmware local path stays unavailable. |
| STT / reasoning / TTS | Groq | `whisper-large-v3-turbo`, `openai/gpt-oss-120b`, `canopylabs/orpheus-v1-english` (voice `autumn`). Backend uses `GROQ_API_KEY`; device pairs once with the laptop broker, stores the key in NVS (`joshu_secrets`) and then calls Groq directly. |
| Weather/calendar/music providers | **none selected** | Provider adapters return "not configured". |
| Google Home companion | **no app yet** | Android/iOS Home SDK route is blocked pending approval. |

## Layout

```text
code/
├── platformio.ini              # project + environment
├── CMakeLists.txt              # ESP-IDF root project
├── sdkconfig.defaults          # PSRAM, TLS, rollback, coredump
├── partitions.csv              # 16 MB OTA layout
├── boards/                     # project-local N16R8 board manifest
├── include/
│   ├── config.h                # compile-time names only, no secrets
│   └── joshu/{app_config.h,version.h}
├── src/                        # thin app_main
├── components/                 # firmware components (compiled)
├── services/                   # separate backend + companion placeholder (not compiled)
├── tools/avatar_pack/          # PNG -> RGB565 microSD pack builder
├── docs/                       # wiring diagram (WIRING.md, wiring.svg/png)
├── test/                       # host C tests, avatar tool tests, fixtures
└── generated/                  # host artefacts; sdcard/ is ignored
```

PlatformIO compiles only `src/` and `components/`. `services/`, `tools/`,
`test/` and `generated/` are not firmware sources.

## Components

| Component | Responsibility |
|---|---|
| `joshu_config` | Header-only component exposing `include/joshu/app_config.h` and `version.h` to every component. |
| `joshu_events` | Single event base, typed event IDs and payloads. |
| `joshu_state` | Pure three-domain state machine (system/UI/character) and transition rules. Host-tested. |
| `joshu_board` | Pin map, flash/PSRAM validation, privacy button/LED. |
| `joshu_diagnostics` | Bounded error ring, stats, reset reason, error-only telemetry counter. |
| `joshu_storage` | NVS settings (CRC + version + migration), microSD mount, JSON backup/restore. |
| `joshu_display` | ILI9488 main panel and GC9A01 round panel on separate SPI hosts; backlight PWM. |
| `joshu_input` | EC11 quadrature ISR + debounce/classification, physical privacy polling. Host-tested math. |
| `joshu_audio` | I2S std RX/TX, bounded ring buffer, half-duplex playback, PCM/tone helpers. Host-tested conversion. |
| `joshu_character` | Manifest parser, state mapping, frame loader, generated fallback art. |
| `joshu_ui` | Native framebuffer, 5x7 font, clock/nav/app/notification/diagnostics screens. |
| `joshu_app_api` | Static app descriptor and registry. Host-testable. |
| `joshu_apps` | Nine first-release apps; unavailable providers say so explicitly. |
| `joshu_notifications` | Priority notification queue + ESP wrapper. Host-tested queue. |
| `joshu_network` | SoftAP browser provisioning (Wi-Fi + optional laptop address/pairing code), station reconnect with backoff, SNTP. |
| `joshu_secrets` | Dedicated NVS namespace for the paired Groq key and laptop pairing config. |
| `joshu_groq` | Laptop pairing claim plus direct Groq STT, streamed reasoning and Orpheus TTS (HTTPS + cert bundle, SSE, WAV decode/resample). Host-tested codec. |
| `joshu_cloud_client` | Versioned protocol codec; transport disabled until device auth exists. Host-tested parser. |
| `joshu_voice` | VAD, wake-word boundary, utterance capture, voice session, TTS boundary. Wake model still unavailable; TTS uses Groq when paired. |
| `joshu_ota` | Manifest validation, rollback-safe app-valid call; no update endpoint yet. |
| `joshu_core` | Ordered boot sequence, event routing, sleep timer, status publishing, graceful degradation. |

## Boot sequence

`joshu_core_init()` performs: diagnostics → NVS/settings → Groq key load → SD
mount → displays → input → character → apps → notifications → UI → network →
voice → cloud → OTA. NVS failure is fatal. Display, SD, network, cloud,
wake-word and TTS failures degrade the device instead of faking success.

On Wi-Fi connect, if no Groq key is stored and the provisioning page supplied a
laptop address and pairing code, a background task claims the key from the
laptop broker (`POST /v1/pair/key`) and stores it in NVS. From then on the
device calls Groq directly; voice turns run STT → reasoning → TTS in a task.

`joshu_core_start()` then registers events, starts input/UI/character/network
tasks, starts voice only when a wake model exists, enters
provisioning/connecting/ready/degraded, marks the OTA image valid after local
startup, and enters the clock/idle state.

## Privacy model

- The **physical microphone disconnect** is the privacy boundary. A software
  flag is never treated as equivalent.
- The GPIO only reports switch position; `joshu_input_mic_privacy_engaged()`
  reads the physical state.
- On privacy engagement, capture stops, buffered audio is flushed, wake/TTS
  session state is dropped, and both displays show only the privacy avatar—
  the main screen suppresses the clock, apps, notifications and diagnostics
  until the switch is released.
- The privacy avatar is never shown while the switch is released.
- No audio is uploaded before local wake-word detection. When the wake model is
  missing, voice capture does not start at all.
- Conversation text and audio are RAM-only. Diagnostics never include
  transcripts, prompts, raw audio, Wi-Fi credentials or provider keys.

## Character assets

Runtime path: `/sdcard/joshu/character/` (mount point `/sdcard`).
Format: 240 × 240 little-endian RGB565 raw frames plus `manifest.json`.
Generate a pack from exported PNGs:

```bash
cd code
python3 -m pip install Pillow
python3 tools/avatar_pack/build_avatar_pack.py
```

The output goes to `generated/sdcard/joshu/character/`; copy it to the card.
Missing/corrupt assets or an unconfigured SD bus are non-fatal: the renderer
draws generated fallback expressions and records a diagnostic warning. The SD
pins are deliberately `-1` until the module is verified.

## Settings and storage

- NVS namespace `device`, key `settings`: one CRC-validated, versioned blob.
- `JOSHU_CONFIG_VERSION` lives in `include/joshu/version.h`; bump it with a
  migration in `joshu_storage`.
- Backups contain settings only; restore is explicit and checks schema/CRC.
- On-device SD backups are plaintext settings snapshots. The encrypted network
  backup in guide §10.4 (TLS in transit, encrypted at rest on the backend) is a
  deployment-layer responsibility and is not implemented.
- Wi-Fi credentials live in a separate `wifi` NVS namespace managed by the
  network component, not in the settings blob.
- No provider keys, OAuth tokens or `.env` values are ever compiled in.

## Notifications

Bounded 16-entry priority queue. Full-screen notifications are presented only
when no app is active and quiet hours permit; otherwise they stay queued.
Dismiss removes one; clear removes all. Notification persistence remains an
open decision and is not claimed.

## Testing

- **Host C tests** (`code/test/host`): state transitions, notification queue,
  settings validation/migration, encoder math, audio conversion, navigation,
  character manifest validation (vendored cJSON for host only) and cloud
  protocol.
- **Avatar tool tests**: frame conversion, manifest shape, size/traversal
  rejection.
- **Backend tests**: protocol, auth, backups, redaction, OTA manifest, bridge
  confirmation, session context.
- **Not yet automated**: display/I2S/NVS/SD on target, wake word accuracy, TTS
  quality, reconnect timing, OTA rollback and end-to-end voice. These require
  hardware and the unresolved selections.

CI builds firmware and runs the host suites; see `.github/workflows/ci.yml`.

## Known blockers (do not fake)

1. **Local English TTS (Q100).** ESP-SR synthesis is documented as Chinese-only
   and no separate local English engine has been benchmarked. The owner opted
   into Groq cloud TTS via the paired key; `speech_output.c` uses it when
   paired and reports unavailable otherwise. Local synthesis remains unselected.
2. **Google Home control (Q022–Q023).** Home APIs are Android/iOS SDKs. A
   companion app relay is required; `services/google_home_companion/` is a
   placeholder with the required module design, not an app.
3. **Custom "josh" wake word (Q012/Q096).** Stock WakeNet models do not prove
   this phrase. `wakeword.c` reports not supported until a custom model is
   trained, benchmarked and measured on the target.
4. **Exact main TFT.** Controller, resolution, colour order and init sequence
   are placeholders. The ILI9488 path must be verified or replaced behind
   `joshu_panel.h`.
5. **N16R8 board profile.** The custom manifest declares 16 MB flash / 8 MB
   octal PSRAM and boot validates the detected capacity. Verify on the actual
   DFR0975 module before trusting OTA slot sizes.
6. **Cloud providers.** STT, reasoning and TTS are Groq: the backend uses
   `GROQ_API_KEY` and also brokers a one-time pairing claim so the device can
   store the key in NVS and call Groq directly while the laptop is off. The
   backend WSS transport remains disabled (device registration/token storage
   not provisioned), and the device pairing flow is implemented but not yet
   exercised on hardware. Weather, calendar, music, diagnostics sink and OTA
   publishing remain unselected.
7. **Q092–Q095 architecture.** Recommendations are implemented (FreeRTOS +
   queues, native renderer instead of LVGL, static apps, hybrid event/direct
   calls) but not user-confirmed. Replace LVGL behind the UI API if accepted.
8. **microSD pins and card.** SD SPI pins are unassigned (`-1`); the firmware
   degrades to fallback art until the wiring is verified.
9. **OTA approval conflict (Q070 vs Q121).** Auto-download is not enabled and
   no manifest endpoint exists. Image integrity validation and rollback-safe
   app-valid marking are in place.
10. **Watchdog policy (Q109).** Recoverable faults are surfaced; a total CPU
    lockup cannot render a recovery screen. Watchdog reset policy needs an
    explicit decision.
11. **NVS encryption (guide §10.4).** Not enabled. The `nvs_keys` partition is
    present, but with flash encryption off the Kconfig key-protection choice
    falls back to the HMAC scheme, which burns an eFuse block on first boot.
    Flash encryption plus the provisioning/reflash workflow must be chosen and
    tested on the prototype before enabling `CONFIG_NVS_ENCRYPTION`. The owner
    explicitly accepted that the paired Groq key is stored in plaintext NVS in
    the meantime (see "Secrets policy").

## Other open items

Task stacks/priorities/affinity, exact encoder double-click mapping (Q007),
time-zone selection, notification retention, reminder persistence, timer
persistence, character sleep timing, audio format expected by the eventual
wake model, and OTA manual-approval semantics.

## Secrets policy

Never commit `.env`, provider keys, OAuth tokens, Wi-Fi passwords,
certificates, device tokens or local `sdkconfig`. `.gitignore` covers the
common paths, but review every diff. `include/config.h` is intentionally
boring: names and product constants only. The paired Groq key lives in NVS
namespace `joshu_secrets`, never in firmware constants, SD card or settings
backups; the backend prints a pairing code at startup so an arbitrary LAN host
cannot claim it. Because NVS encryption is off, flash readout exposes the key:
treat the prototype as owner-controlled hardware.

## Recovery

- Settings: reset from the Settings app (two presses on "Reset all settings")
  or `joshu_storage_reset_settings()`.
- SD/character: remove the card or fix the manifest; fallback art keeps the
  device usable.
- OTA: a new image that fails its post-boot self-test rolls back because
  `joshu_ota_mark_app_valid()` runs only after local startup completes.
- Network: provisioning starts only when no credentials exist or the user
  explicitly requests it; the temporary AP uses a per-device WPA2 password and
  stops after saving.
