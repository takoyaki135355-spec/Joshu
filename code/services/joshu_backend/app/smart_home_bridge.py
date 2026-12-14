"""Bridge between the Joshu backend and the Android Google Home companion.

Google's Home APIs are Android/iOS SDKs, not a REST API for the ESP32. This
module only queues capability-checked commands for an authenticated companion
app. It does not contact Google directly.
"""

from __future__ import annotations

import uuid
from dataclasses import dataclass, field
from datetime import datetime, timezone
from typing import Any


class BridgeError(RuntimeError):
    pass


@dataclass
class CompanionCommand:
    command_id: str
    device_id: str
    target_id: str
    trait: str
    action: str
    value: Any
    requires_confirmation: bool
    created_at: datetime = field(default_factory=lambda: datetime.now(timezone.utc))


SENSITIVE_TRAITS = {"lock", "camera", "security"}


def build_command(device_id: str, target_id: str, trait: str, action: str,
                  value: Any = None) -> CompanionCommand:
    if not device_id or not target_id or not trait or not action:
        raise BridgeError("device, target, trait and action are required")
    return CompanionCommand(
        command_id=f"cmd_{uuid.uuid4().hex}",
        device_id=device_id,
        target_id=target_id,
        trait=trait,
        action=action,
        value=value,
        requires_confirmation=trait in SENSITIVE_TRAITS,
    )


class CompanionRelay:
    """In-memory queue. Production needs durable delivery and acknowledgements."""

    def __init__(self) -> None:
        self._pending: list[CompanionCommand] = []

    def enqueue(self, command: CompanionCommand) -> None:
        if not command.device_id:
            raise BridgeError("command has no device")
        self._pending.append(command)

    def pending_for(self, device_id: str) -> list[CompanionCommand]:
        return [cmd for cmd in self._pending if cmd.device_id == device_id]

    def acknowledge(self, command_id: str) -> None:
        before = len(self._pending)
        self._pending = [cmd for cmd in self._pending if cmd.command_id != command_id]
        if len(self._pending) == before:
            raise BridgeError("unknown command")
