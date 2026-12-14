# Joshu backend (scaffold)

This directory is a **separate deployment**, not part of the ESP32 firmware
build. It owns provider API keys and device authentication so the firmware
never contains them.

## What exists

| Module | Purpose |
|---|---|
| `app/device_auth.py` | Registration, device tokens, short-lived sessions, revocation. In-memory by default. |
| `app/protocol.py` | Versioned WSS message envelope and error-only telemetry redaction. |
| `app/voice_gateway.py` | Session lifecycle; audio is bounded and never stored. |
| `app/assistant.py` | Session-only conversation context, cleared on exit. |
| `app/retry.py` | Bounded retry with jitter for idempotent operations only. |
| `app/providers.py` | Explicit "unconfigured" adapters for STT/AI/weather/calendar/music. |
| `app/smart_home_bridge.py` | Capability-checked command queue for the Android companion. |
| `app/config_backup.py` | Settings-only backup schema and checksum. |
| `app/diagnostics.py` | Error-only ingestion with redaction. |
| `app/ota_manifest.py` | Manifest validation (HTTPS, target, SHA-256, size). |
| `app/main.py` | FastAPI endpoints from guide §13.3. Provider endpoints return 501 until selected. |

## Run locally

```bash
cd code/services/joshu_backend
python3 -m pip install -r requirements.txt
uvicorn app.main:app --reload
```

Host-only tests do not need FastAPI installed:

```bash
cd code/services/joshu_backend
python3 -m unittest discover -s tests -v
```

## Honest limitations

- Device registry is in memory; restart loses devices and sessions.
- No database, encryption-at-rest, rate limiting or audit log is implemented.
- No STT, AI, weather, calendar or music provider is selected. Adapters raise
  `ProviderNotConfigured`; the WSS endpoint replies with `provider_unavailable`.
- OTA manifest publication and image signing are not deployed.
- Google Home control requires the separate companion app in
  `../google_home_companion/`; there is no unofficial REST shortcut.
- TLS termination and secret management belong to the deployment platform.

Do not commit `.env`, provider keys, certificates or device tokens. The
repository's `.gitignore` covers common local secret files, but CI should also
scan for accidental secrets.
