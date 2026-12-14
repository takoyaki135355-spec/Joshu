"""Configuration backup validation and checksums.

Backups contain only user-approved settings. Wi-Fi credentials, device tokens
and provider keys must never be included. Encryption at rest and in transit is
the deployment layer's responsibility; this module enforces shape and integrity.
"""

from __future__ import annotations

import hashlib
import json
from typing import Any

BACKUP_VERSION = 1
ALLOWED_SETTING_KEYS = {
    "timezone",
    "units",
    "theme_mode",
    "active_layout_id",
    "return_home_timeout_ms",
    "character_sleep_ms",
    "brightness_day_percent",
    "brightness_night_percent",
    "brightness_override_enabled",
    "brightness_override_percent",
    "volume_percent",
    "silence_timeout_ms",
    "max_utterance_ms",
    "quiet_hours_enabled",
    "quiet_start_hour",
    "quiet_end_hour",
    "enabled_app_mask",
    "notifications_persist",
}

FORBIDDEN_KEY_FRAGMENTS = ("password", "token", "secret", "key", "credential")


class BackupError(ValueError):
    pass


def _checksum(payload: dict[str, Any]) -> str:
    canonical = json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()
    return hashlib.sha256(canonical).hexdigest()


def create_backup(device_id: str, settings: dict[str, Any]) -> dict[str, Any]:
    unknown = set(settings) - ALLOWED_SETTING_KEYS
    if unknown:
        raise BackupError(f"unsupported settings fields: {sorted(unknown)}")
    for key in settings:
        if any(part in key.lower() for part in FORBIDDEN_KEY_FRAGMENTS):
            raise BackupError(f"secret-like field rejected: {key}")

    payload = {
        "schema_version": BACKUP_VERSION,
        "device_id": device_id[:64],
        "settings": settings,
    }
    return {**payload, "sha256": _checksum(payload)}


def validate_backup(document: dict[str, Any]) -> dict[str, Any]:
    if not isinstance(document, dict):
        raise BackupError("backup must be an object")
    if document.get("schema_version") != BACKUP_VERSION:
        raise BackupError("unsupported backup schema version")
    checksum = document.get("sha256")
    payload = {
        "schema_version": document.get("schema_version"),
        "device_id": document.get("device_id"),
        "settings": document.get("settings"),
    }
    if checksum != _checksum(payload):
        raise BackupError("checksum mismatch")
    return payload
