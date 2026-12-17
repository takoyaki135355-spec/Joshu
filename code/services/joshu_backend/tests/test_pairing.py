"""Tests for the laptop-side pairing broker and its HTTP endpoint."""

from __future__ import annotations

import os
import unittest
from unittest.mock import patch

from app.pairing import (
    MAX_ATTEMPTS,
    PairingBroker,
    PairingExpired,
    PairingNotConfigured,
    PairingRejected,
    generate_code,
    normalize_code,
)

try:
    from fastapi.testclient import TestClient
    from app import main as backend_main
    from app.pairing import reset_pairing_broker

    HAS_API = backend_main.app is not None
except Exception:  # pragma: no cover - optional dependencies
    TestClient = None  # type: ignore[assignment]
    backend_main = None  # type: ignore[assignment]
    reset_pairing_broker = None  # type: ignore[assignment]
    HAS_API = False


class FakeClock:
    def __init__(self, start: float = 1000.0) -> None:
        self.now = start

    def __call__(self) -> float:
        return self.now


class CodeTests(unittest.TestCase):
    def test_generated_code_shape_and_normalisation(self) -> None:
        for _ in range(20):
            code = generate_code()
            self.assertEqual(len(code), 9)
            self.assertEqual(code[4], "-")
            self.assertEqual(normalize_code(code.lower().replace("-", " ")), code)
        self.assertEqual(normalize_code(" abcd-efgh "), "ABCD-EFGH")
        self.assertEqual(normalize_code("ABCDEFGH"), "ABCD-EFGH")


class BrokerTests(unittest.TestCase):
    def test_claim_returns_key_and_models(self) -> None:
        clock = FakeClock()
        broker = PairingBroker(
            code="abcd-efgh", api_key="gsk_test", ttl_seconds=60, clock=clock
        )
        grant = broker.claim("joshu-aabbccddeeff", "ABCD-EFGH")
        self.assertEqual(grant.api_key, "gsk_test")
        self.assertEqual(grant.device_id, "joshu-aabbccddeeff")
        self.assertEqual(grant.stt_model, "whisper-large-v3-turbo")
        self.assertEqual(grant.assistant_model, "openai/gpt-oss-120b")
        self.assertEqual(grant.tts_model, "canopylabs/orpheus-v1-english")
        self.assertEqual(grant.tts_voice, "autumn")
        self.assertEqual(grant.expires_at, 1060.0)

        # Device ids are capped so the key cannot be used as an open oracle.
        with self.assertRaises(PairingRejected):
            broker.claim("", "ABCD-EFGH")
        with self.assertRaises(PairingRejected):
            broker.claim("x" * 65, "ABCD-EFGH")

    def test_missing_key_not_configured(self) -> None:
        broker = PairingBroker(code="ABCD-EFGH", api_key="")
        with self.assertRaises(PairingNotConfigured):
            broker.claim("dev", "ABCD-EFGH")
        self.assertFalse(broker.public_status()["available"])

    def test_wrong_code_and_lockout(self) -> None:
        broker = PairingBroker(code="ABCD-EFGH", api_key="gsk_test")
        for _ in range(MAX_ATTEMPTS):
            with self.assertRaises(PairingRejected):
                broker.claim("dev", "WRONG-CODE")
        with self.assertRaises(PairingRejected):
            broker.claim("dev", "ABCD-EFGH")

    def test_expired_code(self) -> None:
        clock = FakeClock()
        broker = PairingBroker(
            code="ABCD-EFGH", api_key="gsk_test", ttl_seconds=60, clock=clock
        )
        self.assertTrue(broker.public_status()["open"])
        clock.now += 61
        self.assertFalse(broker.public_status()["open"])
        with self.assertRaises(PairingExpired):
            broker.claim("dev", "ABCD-EFGH")

    def test_rotate_issues_new_code_and_ttl(self) -> None:
        clock = FakeClock()
        broker = PairingBroker(
            code="ABCD-EFGH", api_key="gsk_test", ttl_seconds=30, clock=clock
        )
        clock.now += 20
        rotated = broker.rotate()
        self.assertEqual(len(rotated), 9)
        self.assertNotEqual(rotated, "ABCD-EFGH")
        self.assertTrue(broker.public_status()["open"])
        grant = broker.claim("dev", rotated)
        self.assertEqual(grant.api_key, "gsk_test")

    def test_env_code_and_ttl(self) -> None:
        env = {
            "GROQ_API_KEY": "gsk_env",
            "JOSHU_PAIRING_CODE": "wxyz-2345",
            "JOSHU_PAIRING_TTL_SECONDS": "120",
        }
        with patch.dict(os.environ, env, clear=True):
            broker = PairingBroker()
        self.assertEqual(broker.code, "WXYZ-2345")
        self.assertFalse(broker.code_was_generated)
        self.assertEqual(broker.ttl_seconds, 120)
        self.assertEqual(broker.claim("dev", "wxyz2345").api_key, "gsk_env")


@unittest.skipUnless(HAS_API, "FastAPI/httpx not installed")
class PairingApiTests(unittest.TestCase):
    def setUp(self) -> None:
        reset_pairing_broker()
        self.client = TestClient(backend_main.app)

    def tearDown(self) -> None:
        reset_pairing_broker()

    def test_status_never_leaks_code_or_key(self) -> None:
        env = {"GROQ_API_KEY": "gsk_secret_value", "JOSHU_PAIRING_CODE": "ABCD-EFGH"}
        with patch.dict(os.environ, env, clear=True):
            reset_pairing_broker()
            response = self.client.get("/v1/pair/status")
        self.assertEqual(response.status_code, 200)
        payload = response.json()
        self.assertTrue(payload["available"])
        self.assertNotIn("gsk_secret_value", response.text)
        self.assertNotIn("ABCD-EFGH", response.text)
        self.assertNotIn("ABCDEFGH", response.text)

    def test_claim_returns_key_once_code_matches(self) -> None:
        env = {"GROQ_API_KEY": "gsk_secret_value", "JOSHU_PAIRING_CODE": "ABCD-EFGH"}
        with patch.dict(os.environ, env, clear=True):
            reset_pairing_broker()
            bad = self.client.post(
                "/v1/pair/key",
                json={"device_id": "joshu-test", "pairing_code": "WRONG-CODE"},
            )
            self.assertEqual(bad.status_code, 403)
            self.assertNotIn("gsk_secret_value", bad.text)

            good = self.client.post(
                "/v1/pair/key",
                json={"device_id": "joshu-test", "pairing_code": "abcd-efgh"},
            )
        self.assertEqual(good.status_code, 200, good.text)
        payload = good.json()
        self.assertEqual(payload["api_key"], "gsk_secret_value")
        self.assertEqual(payload["models"]["stt"], "whisper-large-v3-turbo")
        self.assertEqual(payload["models"]["assistant"], "openai/gpt-oss-120b")
        self.assertEqual(payload["models"]["tts"], "canopylabs/orpheus-v1-english")
        self.assertEqual(payload["models"]["tts_voice"], "autumn")

    def test_claim_without_backend_key_is_503(self) -> None:
        with patch.dict(os.environ, {}, clear=True):
            reset_pairing_broker()
            response = self.client.post(
                "/v1/pair/key",
                json={"device_id": "joshu-test", "pairing_code": "ABCD-EFGH"},
            )
        self.assertEqual(response.status_code, 503)
        self.assertIn("GROQ_API_KEY", response.json()["detail"])


if __name__ == "__main__":
    unittest.main()
