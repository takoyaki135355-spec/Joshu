# Joshu services

Deployable code that runs **outside** the ESP32 firmware lives here. Nothing in
this tree is compiled by PlatformIO.

| Directory | Status | Responsibility |
|---|---|---|
| `joshu_backend/` | Scaffold, host-tested | Device auth, versioned protocol, session-only assistant context, provider adapter interfaces, backups, error-only telemetry, OTA manifest validation, Smart Home command queue. |
| `google_home_companion/` | Placeholder only | Android companion app required to use Google's Home APIs. Not buildable yet; see its README. |

## Runtime boundaries

- The ESP32 authenticates to `joshu_backend`; it never holds AI/STT provider
  keys.
- Conversation text and audio are session-only. Diagnostics accept only error
  metadata.
- Google Home control is brokered through an authenticated Android companion.
  There is no public REST API for the ESP32 to call Google Home directly.
- Provider selections (STT, AI, weather, calendar, music), OTA signing and
  deployment infrastructure remain **open items**. Adapters fail clearly until
  they are selected.

## Tests

```bash
cd code/services/joshu_backend
python3 -m unittest discover -s tests -v
```

These tests use only the standard library; the web framework is optional at
test time.
