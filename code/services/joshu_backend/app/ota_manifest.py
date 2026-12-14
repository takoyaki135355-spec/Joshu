"""OTA manifest validation.

Publication of signed images is not configured yet. This module validates the
manifest the firmware expects: HTTPS URL, esp32s3 target, 64-char SHA-256 and
a positive size. Signing keys remain server-side.
"""

from __future__ import annotations

import re
from typing import Any

SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")
SEMVER_RE = re.compile(r"^\d+\.\d+\.\d+(?:[-+][0-9A-Za-z.-]+)?$")


class ManifestError(ValueError):
    pass


def validate_manifest(raw: dict[str, Any]) -> dict[str, Any]:
    if not isinstance(raw, dict):
        raise ManifestError("manifest must be an object")
    version = raw.get("version")
    url = raw.get("url")
    sha256 = raw.get("sha256")
    target = raw.get("target")
    size = raw.get("size")

    if not isinstance(version, str) or not SEMVER_RE.match(version):
        raise ManifestError("invalid semantic version")
    if not isinstance(url, str) or not url.startswith("https://"):
        raise ManifestError("url must be HTTPS")
    if not isinstance(sha256, str) or not SHA256_RE.match(sha256):
        raise ManifestError("sha256 must be 64 hex characters")
    if target != "esp32s3":
        raise ManifestError("target must be esp32s3")
    if not isinstance(size, int) or size <= 0:
        raise ManifestError("size must be a positive integer")

    return {
        "version": version,
        "url": url,
        "sha256": sha256.lower(),
        "target": target,
        "size": size,
    }
