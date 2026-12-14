"""Versioned device protocol helpers.

This module is dependency-free so it can be unit tested without installing the
backend's web framework. The firmware's cloud_protocol.c mirrors these shapes.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any

PROTOCOL_VERSION = 1

MESSAGE_TYPES = {
    "voice.start",
    "voice.end",
    "transcript.partial",
    "transcript.final",
    "assistant.delta",
    "assistant.done",
    "request.error",
}

ERROR_CODES = {
    "provider_timeout",
    "provider_unavailable",
    "invalid_audio",
    "unauthorised",
    "rate_limited",
    "internal_error",
}


class ProtocolError(ValueError):
    """Raised for malformed or unsupported protocol messages."""


@dataclass
class Envelope:
    type: str
    request_id: str
    protocol_version: int = PROTOCOL_VERSION
    fields: dict[str, Any] = field(default_factory=dict)

    def to_dict(self) -> dict[str, Any]:
        payload = {
            "protocol_version": self.protocol_version,
            "type": self.type,
            "request_id": self.request_id,
        }
        payload.update(self.fields)
        return payload


def validate_request_id(value: Any) -> str:
    if not isinstance(value, str) or not value:
        raise ProtocolError("request_id is required")
    if len(value) > 40:
        raise ProtocolError("request_id is too long")
    if not all(ch.isalnum() or ch in "-_.:" for ch in value):
        raise ProtocolError("request_id contains unsupported characters")
    return value


def parse_message(raw: Any) -> Envelope:
    if not isinstance(raw, dict):
        raise ProtocolError("message must be an object")

    version = raw.get("protocol_version", PROTOCOL_VERSION)
    if version != PROTOCOL_VERSION:
        raise ProtocolError(f"unsupported protocol_version: {version!r}")

    message_type = raw.get("type")
    if message_type not in MESSAGE_TYPES:
        raise ProtocolError(f"unknown message type: {message_type!r}")

    request_id = validate_request_id(raw.get("request_id"))
    fields = {
        key: value
        for key, value in raw.items()
        if key not in {"protocol_version", "type", "request_id"}
    }
    return Envelope(message_type, request_id, version, fields)


def transcript_event(kind: str, request_id: str, text: str) -> dict[str, Any]:
    if kind not in {"transcript.partial", "transcript.final"}:
        raise ProtocolError("invalid transcript kind")
    return Envelope(kind, validate_request_id(request_id), fields={"text": text}).to_dict()


def assistant_delta(request_id: str, text: str) -> dict[str, Any]:
    return Envelope(
        "assistant.delta", validate_request_id(request_id), fields={"text": text}
    ).to_dict()


def assistant_done(request_id: str) -> dict[str, Any]:
    return Envelope("assistant.done", validate_request_id(request_id)).to_dict()


def request_error(request_id: str, code: str, message: str) -> dict[str, Any]:
    if code not in ERROR_CODES:
        raise ProtocolError(f"unknown error code: {code!r}")
    return Envelope(
        "request.error",
        validate_request_id(request_id),
        fields={"code": code, "message": message},
    ).to_dict()


def redact_for_telemetry(record: dict[str, Any]) -> dict[str, Any]:
    """Keep only error metadata. Never forward prompts or transcripts."""
    allowed = {"subsystem", "code", "severity", "recoverable", "timestamp", "message"}
    redacted = {key: record[key] for key in allowed if key in record}
    # Error messages may echo user text; bound them and strip line breaks.
    if "message" in redacted:
        text = str(redacted["message"]).replace("\n", " ").replace("\r", " ")
        redacted["message"] = text[:96]
    return redacted
