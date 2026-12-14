"""Device registration and session tokens (scaffold).

Production deployment must replace the in-memory registry with a durable store
and a secret manager. No provider API keys belong here either: this service
brokers provider calls and holds its own credentials out of the firmware.
"""

from __future__ import annotations

import hashlib
import hmac
import secrets
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone


class AuthError(PermissionError):
    pass


@dataclass
class Device:
    device_id: str
    token_hash: str
    created_at: datetime
    revoked: bool = False


@dataclass
class Session:
    token: str
    device_id: str
    expires_at: datetime


@dataclass
class DeviceRegistry:
    devices: dict[str, Device] = field(default_factory=dict)
    sessions: dict[str, Session] = field(default_factory=dict)
    session_ttl: timedelta = timedelta(hours=12)

    @staticmethod
    def _hash(token: str) -> str:
        return hashlib.sha256(token.encode("utf-8")).hexdigest()

    def register(self, device_id: str | None = None) -> tuple[str, str]:
        """Return (device_id, one-time device token)."""
        device_id = device_id or f"dev_{secrets.token_hex(8)}"
        if device_id in self.devices:
            raise AuthError("device already registered")
        token = secrets.token_urlsafe(32)
        self.devices[device_id] = Device(
            device_id=device_id,
            token_hash=self._hash(token),
            created_at=datetime.now(timezone.utc),
        )
        return device_id, token

    def authenticate(self, device_id: str, token: str) -> Device:
        device = self.devices.get(device_id)
        if device is None or device.revoked:
            raise AuthError("unknown or revoked device")
        if not hmac.compare_digest(device.token_hash, self._hash(token)):
            raise AuthError("invalid device token")
        return device

    def issue_session(self, device_id: str, token: str) -> Session:
        self.authenticate(device_id, token)
        session = Session(
            token=secrets.token_urlsafe(32),
            device_id=device_id,
            expires_at=datetime.now(timezone.utc) + self.session_ttl,
        )
        self.sessions[session.token] = session
        return session

    def validate_session(self, session_token: str) -> Session:
        session = self.sessions.get(session_token)
        if session is None:
            raise AuthError("unknown session")
        if session.expires_at < datetime.now(timezone.utc):
            del self.sessions[session_token]
            raise AuthError("expired session")
        return session

    def revoke_device(self, device_id: str) -> None:
        device = self.devices.get(device_id)
        if device is None:
            raise AuthError("unknown device")
        device.revoked = True
        for token in [key for key, value in self.sessions.items()
                      if value.device_id == device_id]:
            del self.sessions[token]
