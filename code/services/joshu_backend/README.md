# Joshu backend

This directory is a **separate deployment**, not part of the ESP32 firmware
build. It owns provider API keys, proxies model calls, and acts as the one-time
pairing broker that hands the owner's key to their device.

## What exists

| Module | Purpose |
|---|---|
| `app/device_auth.py` | Registration, device tokens, short-lived sessions, revocation. In-memory by default. |
| `app/protocol.py` | Versioned WSS message envelope and error-only telemetry redaction. |
| `app/voice_gateway.py` | Session lifecycle; audio is bounded and never stored. |
| `app/assistant.py` | Session-only conversation context, cleared on exit. |
| `app/retry.py` | Bounded retry with jitter for idempotent operations only. |
| `app/providers.py` | Provider interfaces, error types and explicit "unconfigured" adapters for weather/calendar/music. |
| `app/groq_providers.py` | Groq adapters for STT (`whisper-large-v3-turbo`), reasoning (`openai/gpt-oss-120b`) and TTS (`canopylabs/orpheus-v1-english`, voice `autumn`). |
| `app/pairing.py` | One-time pairing broker: prints a code at startup and hands the key to a device that presents it. |
| `app/smart_home_bridge.py` | Capability-checked command queue for the Android companion. |
| `app/config_backup.py` | Settings-only backup schema and checksum. |
| `app/diagnostics.py` | Error-only ingestion with redaction. |
| `app/ota_manifest.py` | Manifest validation (HTTPS, target, SHA-256, size). |
| `app/main.py` | FastAPI endpoints, including `/v1/voice/transcribe`, `/v1/assistant/reply`, `/v1/voice/speak` and the voice flow on `/v1/device/stream`. |

## Run locally

```bash
cd code/services/joshu_backend
python3 -m pip install -r requirements.txt
export GROQ_API_KEY=...        # stays in the backend environment; never in firmware
uvicorn app.main:app --reload
```

The adapters read `GROQ_API_KEY` at request time. The repository's root `.env`
exports it for local shells (`set -a; source ../../../.env; set +a`), and
`.env` is git-ignored. If the key is absent, model endpoints return `503` with
a clear message and `/health` reports the providers as `unconfigured`; nothing
is faked.

On startup the backend logs a pairing code (or uses `JOSHU_PAIRING_CODE` if
you set one) valid for `JOSHU_PAIRING_TTL_SECONDS` (default 600):

```
Joshu pairing code: ABCD-EFGH (valid 600 s). Enter it on the device setup page
together with this laptop's LAN address.
```

## Pairing the device (device stores the key in NVS)

The owner chose to let the device hold the key so it keeps working after the
laptop sleeps or leaves the network:

1. Start the backend on the laptop (`uvicorn app.main:app --host 0.0.0.0 --port 8000`)
   and note the printed pairing code and the laptop's LAN IP.
2. From a phone/laptop joined to the device's `Joshu-XXXX` setup AP, open the
   setup page, fill in Wi-Fi plus **Laptop address** (e.g. `192.168.1.20:8000`)
   and **Pairing code**, then save.
3. After Wi-Fi connects, the device calls `POST /v1/pair/key` with its device
   id and the code, stores the returned key in NVS namespace `joshu_secrets`,
   clears the pairing code and starts calling Groq directly. A notification
   confirms "AI ready".

Pairing endpoints:

| Endpoint | Auth | Body | Response |
|---|---|---|---|
| `GET /v1/pair/status` | none | — | `{"available": bool, "open": bool, "expires_at": ...}` (never the code or key) |
| `POST /v1/pair/key` | pairing code | `{"device_id": "...", "pairing_code": "ABCD-EFGH"}` | `{"api_key": "...", "expires_at": ..., "models": {...}}` |

Wrong codes are rejected and lock out after a bounded number of attempts; an
expired code returns `403`. Restart the backend for a fresh code. The device
clears the stored pairing code after success, so a reboot uses the key already
in NVS. To re-pair (new key), clear the key from NVS and enter a new code.

**Tradeoff you accepted:** the key sits in plaintext NVS on the device because
NVS encryption is off in this prototype (blocker 11). The pairing code only
stops arbitrary LAN hosts from claiming the key; it does not protect flash
readout. Keep the device physically trusted or enable NVS/flash encryption.

### Model calls (from `code/apiinstructions.txt`)

- **STT:** `whisper-large-v3-turbo`, `temperature=0`, `response_format="verbose_json"`.
- **Reasoning:** `openai/gpt-oss-120b`, Joshu system prompt, `temperature=1`,
  `max_completion_tokens=2048`, `top_p=1`, `reasoning_effort="medium"`,
  `stream=True`, `stop=None`.
- **TTS:** `canopylabs/orpheus-v1-english`, `voice="autumn"`, `response_format="wav"`.

Models can be overridden with `JOSHU_STT_MODEL`, `JOSHU_ASSISTANT_MODEL`,
`JOSHU_TTS_MODEL` and `JOSHU_TTS_VOICE` without code changes.

### API endpoints

All model endpoints require a device session token from
`/v1/device/register` → `/v1/device/session`
(`Authorization: Bearer <session_token>`).

| Endpoint | Body | Response |
|---|---|---|
| `POST /v1/voice/transcribe?filename=audio.wav&language=en` | raw audio bytes (`audio/wav`, `audio/m4a`, `audio/mpeg`, …) | `{"text": "..."}` |
| `POST /v1/assistant/reply` | `{"transcript": "...", "context": ["..."], "stream": false}` | `{"request_id": "...", "text": "..."}`; with `"stream": true` an SSE stream of `assistant.delta` / `assistant.done` envelopes |
| `POST /v1/voice/speak` | `{"text": "..."}` | `audio/wav` bytes |
| `GET /v1/pair/status` | none | pairing availability without secrets |
| `POST /v1/pair/key` | pairing code | hands the owner's Groq key to the device for NVS storage |
| `WS /v1/device/stream?token=...` | `voice.start`, binary PCM16LE 16 kHz mono frames, `voice.end` | `transcript.final`, `assistant.delta`, `assistant.done` (audio is never stored) |

Example:

```bash
TOKEN=... # session token
curl -X POST "http://127.0.0.1:8000/v1/voice/transcribe?filename=clip.wav" \
  -H "Authorization: Bearer $TOKEN" --data-binary @clip.wav
curl -X POST http://127.0.0.1:8000/v1/assistant/reply \
  -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"transcript":"What time is it?","stream":false}'
curl -X POST http://127.0.0.1:8000/v1/voice/speak \
  -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"text":"Hello"}' -o speech.wav
```

## Tests

```bash
cd code/services/joshu_backend
python3 -m unittest discover -s tests -v
```

Provider tests inject a fake Groq client so they run without network access;
endpoint tests use FastAPI's test client and are skipped if FastAPI/httpx are
not installed.

## Honest limitations

- Device registry is in memory; restart loses devices and sessions.
- No database, encryption-at-rest, rate limiting or audit log is implemented.
- Weather, calendar and music providers are still unselected; their adapters
  raise `ProviderNotConfigured`.
- The backend's WSS `/v1/device/stream` path still depends on device
  registration/token provisioning; the firmware's current AI path is the
  pairing claim plus direct Groq calls from `components/joshu_groq`.
- The device stores the paired key in plaintext NVS (NVS encryption off) and
  the pairing endpoint is gated only by the printed code, by owner decision.
- OTA manifest publication and image signing are not deployed.
- Google Home control requires the separate companion app in
  `../google_home_companion/`; there is no unofficial REST shortcut.
- TLS termination and secret management belong to the deployment platform.

Do not commit `.env`, provider keys, certificates or device tokens. The
repository's `.gitignore` covers common local secret files, but CI should also
scan for accidental secrets.
