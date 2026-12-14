"""Host tests for dependency-free backend modules."""

from __future__ import annotations

import unittest

from app.assistant import AssistantSession
from app.config_backup import BackupError, create_backup, validate_backup
from app.device_auth import AuthError, DeviceRegistry
from app.diagnostics import reject_non_error_batch
from app.ota_manifest import ManifestError, validate_manifest
from app.protocol import (
    ProtocolError,
    assistant_delta,
    parse_message,
    redact_for_telemetry,
    request_error,
    transcript_event,
)
from app.smart_home_bridge import BridgeError, CompanionRelay, build_command


class ProtocolTests(unittest.TestCase):
    def test_parse_known_message(self) -> None:
        envelope = parse_message(
            {"protocol_version": 1, "type": "transcript.final",
             "request_id": "req-1", "text": "hello"}
        )
        self.assertEqual(envelope.type, "transcript.final")
        self.assertEqual(envelope.fields["text"], "hello")

    def test_rejects_unknown_version_and_type(self) -> None:
        with self.assertRaises(ProtocolError):
            parse_message({"protocol_version": 2, "type": "assistant.done",
                           "request_id": "r"})
        with self.assertRaises(ProtocolError):
            parse_message({"type": "made.up", "request_id": "r"})

    def test_builders(self) -> None:
        self.assertEqual(transcript_event("transcript.partial", "r1", "turn")["type"],
                         "transcript.partial")
        self.assertEqual(assistant_delta("r1", "ok")["text"], "ok")
        self.assertEqual(request_error("r1", "provider_timeout", "slow")["code"],
                         "provider_timeout")

    def test_telemetry_redaction_drops_transcript(self) -> None:
        record = redact_for_telemetry(
            {"subsystem": "cloud", "code": 7, "severity": "error",
             "transcript": "secret words", "prompt": "secret"}
        )
        self.assertNotIn("transcript", record)
        self.assertNotIn("prompt", record)


class AuthTests(unittest.TestCase):
    def test_register_and_session(self) -> None:
        registry = DeviceRegistry()
        device_id, token = registry.register()
        issued = registry.issue_session(device_id, token)
        self.assertEqual(registry.validate_session(issued.token).device_id, device_id)

    def test_bad_token_and_revocation(self) -> None:
        registry = DeviceRegistry()
        device_id, token = registry.register()
        with self.assertRaises(AuthError):
            registry.issue_session(device_id, "wrong")
        issued = registry.issue_session(device_id, token)
        registry.revoke_device(device_id)
        with self.assertRaises(AuthError):
            registry.validate_session(issued.token)


class BackupTests(unittest.TestCase):
    def test_round_trip(self) -> None:
        document = create_backup("dev-1", {"volume_percent": 40, "theme_mode": 1})
        payload = validate_backup(document)
        self.assertEqual(payload["settings"]["volume_percent"], 40)

    def test_rejects_secrets_and_unknown_fields(self) -> None:
        with self.assertRaises(BackupError):
            create_backup("dev-1", {"wifi_password": "x"})
        with self.assertRaises(BackupError):
            create_backup("dev-1", {"made_up": 1})

    def test_checksum_mismatch(self) -> None:
        document = create_backup("dev-1", {"volume_percent": 40})
        document["settings"]["volume_percent"] = 10
        with self.assertRaises(BackupError):
            validate_backup(document)


class DiagnosticsTests(unittest.TestCase):
    def test_only_error_metadata_kept(self) -> None:
        records = reject_non_error_batch(
            [{"subsystem": "voice", "severity": "error", "code": 1,
              "message": "provider failed", "audio": "raw"}]
        )
        self.assertEqual(len(records), 1)
        self.assertNotIn("audio", records[0])

    def test_batch_shape(self) -> None:
        with self.assertRaises(ProtocolError):
            reject_non_error_batch("nope")


class OtaTests(unittest.TestCase):
    def test_valid_manifest(self) -> None:
        manifest = validate_manifest(
            {
                "version": "0.2.0",
                "url": "https://example.invalid/joshu.bin",
                "sha256": "a" * 64,
                "target": "esp32s3",
                "size": 1234,
            }
        )
        self.assertEqual(manifest["target"], "esp32s3")

    def test_rejects_http_and_wrong_target(self) -> None:
        base = {
            "version": "0.2.0",
            "url": "http://example.invalid/joshu.bin",
            "sha256": "a" * 64,
            "target": "esp32s3",
            "size": 1234,
        }
        with self.assertRaises(ManifestError):
            validate_manifest(base)
        base["url"] = "https://example.invalid/joshu.bin"
        base["target"] = "esp32"
        with self.assertRaises(ManifestError):
            validate_manifest(base)


class BridgeTests(unittest.TestCase):
    def test_lock_requires_confirmation(self) -> None:
        command = build_command("dev-1", "lock-1", "lock", "lock")
        self.assertTrue(command.requires_confirmation)
        relay = CompanionRelay()
        relay.enqueue(command)
        self.assertEqual(len(relay.pending_for("dev-1")), 1)
        relay.acknowledge(command.command_id)
        with self.assertRaises(BridgeError):
            relay.acknowledge(command.command_id)


class AssistantTests(unittest.TestCase):
    def test_context_is_bounded_and_cleared(self) -> None:
        session = AssistantSession("req-1", max_turns=2)
        session.add_turn("one")
        session.add_turn("two")
        session.add_turn("three")
        self.assertEqual(session.context, ["two", "three"])
        session.clear()
        self.assertEqual(session.context, [])


if __name__ == "__main__":
    unittest.main()
