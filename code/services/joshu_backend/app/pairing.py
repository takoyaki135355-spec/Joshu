"""First-run pairing broker: lets an owner's Joshu device fetch the Groq key.

The device has no key at first boot. The owner starts the backend on the
laptop, which prints a short pairing code. The device posts its device id and
that code to ``/v1/pair/key`` and receives the key once, storing it in NVS.

This is deliberately owner-controlled rather than multi-tenant: the key is the
owner's own and is stored in plaintext NVS on the device (see README). The
pairing code exists so an arbitrary host on the same LAN cannot claim the key
just by reaching the port. The code is never returned by status endpoints.
"""

from __future__ import annotations

import hmac
import os
import secrets
import time
from dataclasses import dataclass

PAIRING_CODE_ENV = "JOSHU_PAIRING_CODE"
PAIRING_TTL_ENV = "JOSHU_PAIRING_TTL_SECONDS"

DEFAULT_TTL_SECONDS = 600
MAX_ATTEMPTS = 12

_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"

_STT_MODEL = "whisper-large-v3-turbo"
_ASSISTANT_MODEL = "openai/gpt-oss-120b"
_TTS_MODEL = "canopylabs/orpheus-v1-english"
_TTS_VOICE = "autumn"


class PairingError(RuntimeError):
    """Base pairing failure with a user-safe message."""


class PairingNotConfigured(PairingError):
    """The backend has no GROQ_API_KEY to hand out."""


class PairingExpired(PairingError):
    """The pairing code is no longer valid."""


class PairingRejected(PairingError):
    """The pairing code was wrong or attempts were exhausted."""


def normalize_code(raw: str) -> str:
    cleaned = "".join(ch for ch in (raw or "").upper() if ch.isalnum())
    if len(cleaned) == 8:
        return f"{cleaned[:4]}-{cleaned[4:]}"
    return cleaned


def generate_code() -> str:
    return (
        "".join(secrets.choice(_ALPHABET) for _ in range(4))
        + "-"
        + "".join(secrets.choice(_ALPHABET) for _ in range(4))
    )


@dataclass(frozen=True)
class PairingGrant:
    api_key: str
    expires_at: float
    device_id: str
    stt_model: str
    assistant_model: str
    tts_model: str
    tts_voice: str


class PairingBroker:
    def __init__(
        self,
        *,
        code: str | None = None,
        api_key: str | None = None,
        ttl_seconds: int | None = None,
        clock=time.monotonic,
        models: dict[str, str] | None = None,
    ) -> None:
        env = os.environ
        env_code = env.get(PAIRING_CODE_ENV)
        env_key = env.get("GROQ_API_KEY")
        if ttl_seconds is None:
            try:
                ttl_seconds = max(30, int(env.get(PAIRING_TTL_ENV, DEFAULT_TTL_SECONDS)))
            except ValueError:
                ttl_seconds = DEFAULT_TTL_SECONDS
        raw_code = code if code is not None else (env_code or generate_code())
        self.code = normalize_code(raw_code)
        self._source_was_generated = code is None and not env_code
        self.api_key = api_key if api_key is not None else env_key
        self.ttl_seconds = ttl_seconds
        self._clock = clock
        self._expires_at = clock() + ttl_seconds
        self._attempts = 0
        self._claims = 0
        self._models = {
            "stt_model": _STT_MODEL,
            "assistant_model": _ASSISTANT_MODEL,
            "tts_model": _TTS_MODEL,
            "tts_voice": _TTS_VOICE,
        }
        if models:
            self._models.update(models)

    @property
    def available(self) -> bool:
        return bool(self.api_key)

    @property
    def expires_at(self) -> float:
        return self._expires_at

    @property
    def code_was_generated(self) -> bool:
        return self._source_was_generated

    def rotate(self) -> str:
        """Issue a fresh code (new boot or explicit owner action)."""
        self.code = generate_code()
        self._source_was_generated = True
        self._expires_at = self._clock() + self.ttl_seconds
        self._attempts = 0
        return self.code

    def public_status(self) -> dict:
        return {
            "available": self.available,
            "open": self.available and self._clock() < self._expires_at,
            "expires_at": self._expires_at,
        }

    def claim(self, device_id: str, pairing_code: str) -> PairingGrant:
        if not self.api_key:
            raise PairingNotConfigured("GROQ_API_KEY is not configured on the backend.")
        if not device_id or len(device_id) > 64:
            raise PairingRejected("A valid device_id is required.")
        if self._clock() >= self._expires_at:
            raise PairingExpired("The pairing code has expired. Restart the backend for a new code.")
        if self._attempts >= MAX_ATTEMPTS:
            raise PairingRejected(
                "Too many pairing attempts. Restart the backend for a new code."
            )
        if not hmac.compare_digest(normalize_code(pairing_code), self.code):
            self._attempts += 1
            raise PairingRejected("The pairing code does not match the one on the laptop.")
        self._claims += 1
        return PairingGrant(
            api_key=self.api_key,
            expires_at=self._expires_at,
            device_id=device_id,
            **self._models,
        )


_broker: PairingBroker | None = None


def pairing_broker() -> PairingBroker:
    """Lazily create the process-wide broker from the environment."""
    global _broker
    if _broker is None:
        _broker = PairingBroker()
    return _broker


def reset_pairing_broker() -> None:
    """Test hook: drop the cached broker so env changes take effect."""
    global _broker
    _broker = None
