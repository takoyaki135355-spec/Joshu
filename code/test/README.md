# Tests

| Path | Layer | Run |
|---|---|---|
| `host/` | Pure C modules on the development machine | `make -C code/test/host test` |
| `tools/` | Avatar pack builder (requires Pillow) | `python3 -m unittest discover -s code/test/tools -v` |
| `fixtures/` | Manifest/protocol examples used by tests and reviews | — |

Device/component tests (display, I2S, NVS, SD, Wi-Fi, wake word, TTS, OTA
rollback) require the physical board and the unresolved selections. They are
listed in `code/README.md` under "Testing" and are not claimed as automated.

The host C build compiles the same pure source files as the firmware
(`joshu_state.c`, `notification_queue.c`, `settings_model.c`,
`encoder_math.c`, `audio_convert.c`, `ui_navigation.c`,
`character_assets.c`, `cloud_protocol.c`). A minimal `esp_err.h` stub and a
vendored cJSON copy are used only for host tests; the firmware uses ESP-IDF's
`json` component.
