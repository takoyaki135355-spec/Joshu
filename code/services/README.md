# Joshu services

Deployable code that runs **outside** the ESP32 firmware lives here. Nothing in
this tree is compiled by PlatformIO.

| Directory | Status | Responsibility |
|---|---|---|
| `joshu_backend/` | Host-tested | Device auth, versioned protocol, session-only assistant context, Groq STT/reasoning/TTS adapters, one-time device key pairing broker, backups, error-only telemetry, OTA manifest validation, Smart Home command queue. |
| `google_home_companion/` | Placeholder only | Android companion app required to use Google's Home APIs. Not buildable yet; see its README. |

## Runtime boundaries

- The ESP32 can authenticate to `joshu_backend`, or pair with it once to fetch
  the owner's Groq key, store it in its own NVS and call Groq directly. The key
  is never in source control, firmware constants, SD card or settings backups;
  NVS is currently plaintext (see `code/README.md` blocker 11).
- Conversation text and audio are session-only. Diagnostics accept only error
  metadata.
- Google Home control is brokered through an authenticated Android companion.
  There is no public REST API for the ESP32 to call Google Home directly.
- STT, reasoning and TTS use Groq models from the backend when
  `GROQ_API_KEY` is set (see `joshu_backend/README.md`). Weather, calendar and
  music providers, OTA signing and deployment infrastructure remain **open
  items**; those adapters fail clearly.

## Tests

```bash
cd code/services/joshu_backend
python3 -m unittest discover -s tests -v
```

These tests use only the standard library; the web framework is optional at
test time.
