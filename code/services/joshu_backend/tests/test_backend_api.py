"""HTTP/WebSocket endpoint tests (skipped when FastAPI/httpx are absent)."""

from __future__ import annotations

import json
import os
import unittest
from types import SimpleNamespace
from unittest.mock import patch

try:
    from fastapi.testclient import TestClient
    from app import main as backend_main
    HAS_API = backend_main.app is not None
except Exception:  # pragma: no cover - optional dependencies
    TestClient = None  # type: ignore[assignment]
    backend_main = None  # type: ignore[assignment]
    HAS_API = False


class FakeSTT:
    def ensure_ready(self) -> None:
        pass

    async def transcribe(self, audio, *, filename="audio.wav", language=None, prompt=None):
        self.audio = audio
        self.filename = filename
        self.language = language
        self.prompt = prompt
        return "turn on the lights"


class FakeAssistant:
    def ensure_ready(self) -> None:
        pass

    async def stream_reply(self, transcript, context, *, request_id):
        self.transcript = transcript
        self.context = list(context)
        self.request_id = request_id
        for piece in ("Hello", ", ", "world"):
            yield piece


class FakeTTS:
    def ensure_ready(self) -> None:
        pass

    async def synthesize(self, text: str) -> bytes:
        self.text = text
        return b"RIFF....WAVEfmt "


@unittest.skipUnless(HAS_API, "FastAPI/httpx not installed")
class BackendApiTests(unittest.TestCase):
    def setUp(self) -> None:
        self.client = TestClient(backend_main.app)
        self.stt = FakeSTT()
        self.assistant = FakeAssistant()
        self.tts = FakeTTS()
        self.bundle = SimpleNamespace(
            stt=self.stt, assistant=self.assistant, tts=self.tts
        )

    def _session_headers(self) -> dict[str, str]:
        registered = self.client.post("/v1/device/register", json={})
        self.assertEqual(registered.status_code, 200, registered.text)
        body = registered.json()
        session = self.client.post("/v1/device/session", json={
            "device_id": body["device_id"],
            "device_token": body["device_token"],
        })
        self.assertEqual(session.status_code, 200, session.text)
        return {"Authorization": f"Bearer {session.json()['session_token']}"}

    def test_health_reports_provider_status_without_secrets(self) -> None:
        with patch.dict(os.environ, {}, clear=True):
            response = self.client.get("/health")
            self.assertEqual(response.status_code, 200)
            self.assertEqual(response.json()["providers"]["stt"], "unconfigured")
        with patch.dict(os.environ, {"GROQ_API_KEY": "secret-value"}, clear=True):
            response = self.client.get("/health")
            self.assertEqual(response.status_code, 200)
            payload = response.json()
            self.assertEqual(payload["providers"]["stt"], "groq:whisper-large-v3-turbo")
            self.assertEqual(payload["providers"]["assistant"], "groq:openai/gpt-oss-120b")
            self.assertEqual(
                payload["providers"]["tts"],
                "groq:canopylabs/orpheus-v1-english/autumn",
            )
            self.assertNotIn("secret-value", json.dumps(payload))

    def test_transcribe_requires_session_and_returns_text(self) -> None:
        headers = self._session_headers()
        unauthorized = self.client.post("/v1/voice/transcribe", content=b"abc")
        self.assertEqual(unauthorized.status_code, 401)
        empty = self.client.post("/v1/voice/transcribe", content=b"", headers=headers)
        self.assertEqual(empty.status_code, 400)
        with patch.object(backend_main, "build_providers", return_value=self.bundle):
            response = self.client.post(
                "/v1/voice/transcribe",
                params={"filename": "clip.m4a", "language": "en"},
                content=b"audio-data",
                headers=headers,
            )
        self.assertEqual(response.status_code, 200, response.text)
        self.assertEqual(response.json(), {"text": "turn on the lights"})
        self.assertEqual(self.stt.audio, b"audio-data")
        self.assertEqual(self.stt.filename, "clip.m4a")
        self.assertEqual(self.stt.language, "en")

    def test_reply_json_and_sse_stream(self) -> None:
        headers = self._session_headers()
        with patch.object(backend_main, "build_providers", return_value=self.bundle):
            plain = self.client.post(
                "/v1/assistant/reply",
                json={"transcript": "hi", "context": ["earlier"]},
                headers=headers,
            )
            self.assertEqual(plain.status_code, 200, plain.text)
            body = plain.json()
            self.assertEqual(body["text"], "Hello, world")
            self.assertTrue(body["request_id"].startswith("req_"))
            self.assertEqual(self.assistant.transcript, "hi")
            self.assertEqual(self.assistant.context, ["earlier"])

            streamed = self.client.post(
                "/v1/assistant/reply",
                json={"transcript": "hi", "stream": True},
                headers=headers,
            )
            self.assertEqual(streamed.status_code, 200, streamed.text)
            self.assertIn("text/event-stream", streamed.headers["content-type"])
            lines = [line for line in streamed.text.splitlines() if line.startswith("data: ")]
            self.assertEqual(lines[-1], "data: [DONE]")
            events = [json.loads(line[6:]) for line in lines[:-1]]
            deltas = [event["text"] for event in events if event["type"] == "assistant.delta"]
            self.assertEqual("".join(deltas), "Hello, world")
            self.assertEqual(events[-1]["type"], "assistant.done")
            self.assertEqual(events[-1]["request_id"], events[0]["request_id"])

    def test_speak_returns_wav(self) -> None:
        headers = self._session_headers()
        with patch.object(backend_main, "build_providers", return_value=self.bundle):
            response = self.client.post(
                "/v1/voice/speak",
                json={"text": "Hello"},
                headers=headers,
            )
        self.assertEqual(response.status_code, 200, response.text)
        self.assertTrue(response.headers["content-type"].startswith("audio/wav"))
        self.assertEqual(response.content, b"RIFF....WAVEfmt ")
        self.assertEqual(self.tts.text, "Hello")

    def test_missing_key_returns_503(self) -> None:
        headers = self._session_headers()
        with patch.dict(os.environ, {"GROQ_API_KEY": ""}, clear=False):
            response = self.client.post(
                "/v1/assistant/reply",
                json={"transcript": "hi"},
                headers=headers,
            )
        self.assertEqual(response.status_code, 503)
        self.assertIn("GROQ_API_KEY", response.json()["detail"])

    def test_websocket_voice_flow(self) -> None:
        headers = self._session_headers()
        token = headers["Authorization"][7:]
        with patch.object(backend_main, "build_providers", return_value=self.bundle):
            with self.client.websocket_connect(f"/v1/device/stream?token={token}") as ws:
                ws.send_json({
                    "protocol_version": 1,
                    "type": "voice.start",
                    "request_id": "req-ws-1",
                })
                # Two samples of silence (valid PCM16LE).
                ws.send_bytes(b"\x00\x00" * 16)
                ws.send_json({
                    "protocol_version": 1,
                    "type": "voice.end",
                    "request_id": "req-ws-1",
                })
                transcript = ws.receive_json()
                self.assertEqual(transcript["type"], "transcript.final")
                self.assertEqual(transcript["text"], "turn on the lights")
                deltas = []
                while True:
                    message = ws.receive_json()
                    if message["type"] == "assistant.delta":
                        deltas.append(message["text"])
                        continue
                    self.assertEqual(message["type"], "assistant.done")
                    break
        self.assertEqual("".join(deltas), "Hello, world")
        self.assertTrue(self.stt.audio.startswith(b"RIFF"))


if __name__ == "__main__":
    unittest.main()
