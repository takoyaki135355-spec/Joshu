"""Error-only diagnostics ingestion."""

from __future__ import annotations

from typing import Any

from .protocol import ProtocolError, redact_for_telemetry

ALLOWED_SEVERITIES = {"info", "warning", "error", "critical"}


def validate_error_record(raw: dict[str, Any]) -> dict[str, Any]:
    if not isinstance(raw, dict):
        raise ProtocolError("error record must be an object")
    severity = raw.get("severity", "error")
    if severity not in ALLOWED_SEVERITIES:
        raise ProtocolError("invalid severity")
    if "subsystem" not in raw:
        raise ProtocolError("subsystem is required")
    record = redact_for_telemetry(raw)
    record["severity"] = severity
    record["subsystem"] = str(record["subsystem"])[:24]
    return record


def reject_non_error_batch(batch: Any) -> list[dict[str, Any]]:
    if not isinstance(batch, list):
        raise ProtocolError("batch must be a list")
    if len(batch) > 32:
        raise ProtocolError("batch too large")
    return [validate_error_record(item) for item in batch]
