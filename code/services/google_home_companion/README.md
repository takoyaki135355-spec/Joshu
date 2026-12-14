# Google Home companion (placeholder)

**Status: blocked, no buildable app yet.**

Google's current Home APIs are Android/iOS SDKs that require OAuth and
user-granted structure/device permissions. They are not a REST API the ESP32
can call. The documented route for controlling a user's existing Google Home
devices is:

```text
ESP32 ──command──> Joshu backend ──relay──> Android companion ──Home APIs──> Google Home
```

Until the owner approves a companion app and supplies the Android signing,
OAuth client and distribution plan, this folder intentionally contains no
pretend implementation. Do not add an unofficial Google Home REST client.

## Required Android modules (when approved)

```text
android-home-bridge/
├── app/                 # UI, foreground service, notification for relay state
├── home_auth/           # Google OAuth and Home permission flow
├── home_devices/        # structure/room/device discovery and traits
├── home_automation/     # view existing scenes and automations
├── joshu_relay/         # authenticated connection to the Joshu backend
└── tests/               # permission, trait-capability and relay tests
```

## Design constraints

- Only expose controls supported by the discovered device traits.
- Sensitive actions (locks, cameras, security) require explicit confirmation.
- Handle OAuth revocation, background restrictions and relay disconnects.
- The app must never receive provider API keys; it uses the user's own OAuth
  grant and the Joshu device session.
- Backend command queue already marks sensitive traits and returns a
  `requires_confirmation` flag (`joshu_backend/app/smart_home_bridge.py`).

## Decisions needed before implementation

1. Approve the companion-app route (or revisit the Google Home-only and
   cloud-only constraints).
2. Choose the Android owner, signing/distribution path and minimum SDK.
3. Define the OAuth client IDs and the relay authentication handshake.
4. Define which Home API capabilities are in scope for v1 and how manual
   refresh is surfaced in the ESP32 UI.
