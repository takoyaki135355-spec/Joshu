"""Dependency-free tests for the Groq provider adapters."""

from __future__ import annotations

import io
import os
import unittest
import wave
from types import SimpleNamespace
from unittest.mock import patch

from app.groq_providers import (
    DEFAULT_ASSISTANT_MODEL,
    DEFAULT_STT_MODEL,
    DEFAULT_TTS_MODEL,
    DEFAULT_TTS_VOICE,
    JOSHU_SYSTEM_PROMPT,
    GroqAssistant,
    GroqSpeechToText,
    GroqTextToSpeech,
    build_providers,
    provider_status,
    wrap_pcm16_wav,
)
from app.providers import (
    ProviderInvalidInput,
    ProviderNotConfigured,
    ProviderRateLimited,
    UnconfiguredAssistant,
    UnconfiguredSTT,
    UnconfiguredTextToSpeech,
)


class FakeTranscriptions:
    def __init__(self, text: str = "hello"):
        self.calls: list[dict] = []
        self.text = text
        self.error: Exception | None = None

    async def create(self, **kwargs):
        self.calls.append(kwargs)
        if self.error is not None:
            raise self.error
        return SimpleNamespace(text=self.text)


class FakeStream:
    def __init__(self, chunks):
        self._chunks = list(chunks)
        self.closed = False

    def __aiter__(self):
        self._iterator = iter(self._chunks)
        return self

    async def __anext__(self):
        try:
            return next(self._iterator)
        except StopIteration as exc:
            raise StopAsyncIteration from exc

    async def close(self):
        self.closed = True


def chunk(content):
    return SimpleNamespace(
        choices=[SimpleNamespace(delta=SimpleNamespace(content=content))]
    )


class FakeChatCompletions:
    def __init__(self, chunks):
        self.calls: list[dict] = []
        self.stream = FakeStream(chunks)

    async def create(self, **kwargs):
        self.calls.append(kwargs)
        return self.stream


class FakeSpeechResponse:
    def __init__(self, data: bytes):
        self._data = data

    async def read(self) -> bytes:
        return self._data


class FakeSpeech:
    def __init__(self, data: bytes):
        self.calls: list[dict] = []
        self.data = data

    async def create(self, **kwargs):
        self.calls.append(kwargs)
        return FakeSpeechResponse(self.data)


class FakeGroqClient:
    def __init__(self, transcript="hello world", chunks=None, speech=b"RIFFdata"):
        self.transcriptions = FakeTranscriptions(transcript)
        self.chat_completions = FakeChatCompletions(chunks or [])
        self.speech = FakeSpeech(speech)
        self.audio = SimpleNamespace(transcriptions=self.transcriptions, speech=self.speech)
        self.chat = SimpleNamespace(completions=self.chat_completions)


class STTTests(unittest.IsolatedAsyncioTestCase):
    async def test_transcribe_uses_whisper_request_shape(self) -> None:
        client = FakeGroqClient(transcript=" turn on the lights ")
        stt = GroqSpeechToText(client=client)

        text = await stt.transcribe(b"audio-bytes", filename="clip.m4a")

        self.assertEqual(text, "turn on the lights")
        self.assertEqual(len(client.transcriptions.calls), 1)
        kwargs = client.transcriptions.calls[0]
        self.assertEqual(kwargs["file"], ("clip.m4a", b"audio-bytes"))
        self.assertEqual(kwargs["model"], DEFAULT_STT_MODEL)
        self.assertEqual(kwargs["model"], "whisper-large-v3-turbo")
        self.assertEqual(kwargs["temperature"], 0)
        self.assertEqual(kwargs["response_format"], "verbose_json")
        self.assertNotIn("language", kwargs)

    async def test_optional_language_and_prompt(self) -> None:
        client = FakeGroqClient()
        stt = GroqSpeechToText(client=client)
        await stt.transcribe(b"abc", filename="dir/clip.wav", language="en", prompt="Joshu")
        kwargs = client.transcriptions.calls[0]
        self.assertEqual(kwargs["file"][0], "clip.wav")
        self.assertEqual(kwargs["language"], "en")
        self.assertEqual(kwargs["prompt"], "Joshu")

    async def test_rejects_empty_audio_and_maps_rate_limit(self) -> None:
        stt = GroqSpeechToText(client=FakeGroqClient())
        with self.assertRaises(ProviderInvalidInput):
            await stt.transcribe(b"")
        client = FakeGroqClient()
        error = Exception("slow down")
        error.status_code = 429  # type: ignore[attr-defined]
        client.transcriptions.error = error
        with self.assertRaises(ProviderRateLimited):
            await GroqSpeechToText(client=client).transcribe(b"abc")

    async def test_missing_key_is_not_configured(self) -> None:
        with patch.dict(os.environ, {}, clear=True):
            stt = GroqSpeechToText()
            with self.assertRaises(ProviderNotConfigured):
                await stt.transcribe(b"abc")


class AssistantTests(unittest.IsolatedAsyncioTestCase):
    async def test_stream_reply_matches_instructions(self) -> None:
        stream_chunks = [
            SimpleNamespace(choices=[]),
            chunk("Hel"),
            chunk(None),
            chunk("lo"),
        ]
        client = FakeGroqClient(chunks=stream_chunks)
        assistant = GroqAssistant(client=client)

        deltas = [
            delta
            async for delta in assistant.stream_reply(
                "hello", ["earlier turn", "hello"], request_id="req-1"
            )
        ]

        self.assertEqual("".join(deltas), "Hello")
        self.assertTrue(client.chat_completions.stream.closed)
        self.assertEqual(len(client.chat_completions.calls), 1)
        kwargs = client.chat_completions.calls[0]
        self.assertEqual(kwargs["model"], DEFAULT_ASSISTANT_MODEL)
        self.assertEqual(kwargs["model"], "openai/gpt-oss-120b")
        self.assertEqual(kwargs["temperature"], 1)
        self.assertEqual(kwargs["max_completion_tokens"], 2048)
        self.assertEqual(kwargs["top_p"], 1)
        self.assertEqual(kwargs["reasoning_effort"], "medium")
        self.assertTrue(kwargs["stream"])
        self.assertIsNone(kwargs["stop"])
        messages = kwargs["messages"]
        self.assertEqual(messages[0], {"role": "system", "content": JOSHU_SYSTEM_PROMPT})
        self.assertEqual(messages[1], {"role": "user", "content": "earlier turn"})
        # Context already contains the transcript, so it must not be duplicated.
        self.assertEqual(messages[2], {"role": "user", "content": "hello"})
        self.assertEqual(len(messages), 3)

        self.assertTrue(JOSHU_SYSTEM_PROMPT.startswith(
            "You are Joshu, a personal AI home assistant developed by Prince."
        ))
        self.assertIn("Never expose private internal reasoning.", JOSHU_SYSTEM_PROMPT)

    async def test_empty_transcript_rejected(self) -> None:
        assistant = GroqAssistant(client=FakeGroqClient())
        with self.assertRaises(ProviderInvalidInput):
            async for _ in assistant.stream_reply("   ", [], request_id="r"):
                pass

    async def test_missing_key_is_not_configured(self) -> None:
        with patch.dict(os.environ, {}, clear=True):
            assistant = GroqAssistant()
            with self.assertRaises(ProviderNotConfigured):
                assistant.ensure_ready()


class TTSTests(unittest.IsolatedAsyncioTestCase):
    async def test_synthesize_uses_orpheus_request_shape(self) -> None:
        client = FakeGroqClient(speech=b"RIFF....WAVEfmt ")
        tts = GroqTextToSpeech(client=client)

        audio = await tts.synthesize("  Hello from Joshu  ")

        self.assertEqual(audio, b"RIFF....WAVEfmt ")
        self.assertEqual(len(client.speech.calls), 1)
        kwargs = client.speech.calls[0]
        self.assertEqual(kwargs["model"], DEFAULT_TTS_MODEL)
        self.assertEqual(kwargs["model"], "canopylabs/orpheus-v1-english")
        self.assertEqual(kwargs["voice"], DEFAULT_TTS_VOICE)
        self.assertEqual(kwargs["voice"], "autumn")
        self.assertEqual(kwargs["response_format"], "wav")
        self.assertEqual(kwargs["input"], "Hello from Joshu")

    async def test_empty_text_rejected_and_missing_key(self) -> None:
        with self.assertRaises(ProviderInvalidInput):
            await GroqTextToSpeech(client=FakeGroqClient()).synthesize("  ")
        with patch.dict(os.environ, {}, clear=True):
            with self.assertRaises(ProviderNotConfigured):
                await GroqTextToSpeech().synthesize("hello")


class WiringTests(unittest.TestCase):
    def test_unconfigured_without_key(self) -> None:
        bundle = build_providers({})
        self.assertIsInstance(bundle.stt, UnconfiguredSTT)
        self.assertIsInstance(bundle.assistant, UnconfiguredAssistant)
        self.assertIsInstance(bundle.tts, UnconfiguredTextToSpeech)
        self.assertEqual(provider_status({}), {
            "stt": "unconfigured",
            "assistant": "unconfigured",
            "tts": "unconfigured",
            "weather": "unconfigured",
            "calendar": "unconfigured",
            "music": "unconfigured",
        })

    def test_configured_models_and_overrides(self) -> None:
        env = {"GROQ_API_KEY": "test-key"}
        bundle = build_providers(env)
        self.assertIsInstance(bundle.stt, GroqSpeechToText)
        self.assertIsInstance(bundle.assistant, GroqAssistant)
        self.assertIsInstance(bundle.tts, GroqTextToSpeech)
        self.assertEqual(bundle.stt.model, "whisper-large-v3-turbo")
        self.assertEqual(bundle.assistant.model, "openai/gpt-oss-120b")
        self.assertEqual(bundle.tts.model, "canopylabs/orpheus-v1-english")
        status = provider_status(env)
        self.assertEqual(status["stt"], "groq:whisper-large-v3-turbo")
        self.assertEqual(status["assistant"], "groq:openai/gpt-oss-120b")
        self.assertEqual(status["tts"], "groq:canopylabs/orpheus-v1-english/autumn")

        override = {
            "GROQ_API_KEY": "test-key",
            "JOSHU_STT_MODEL": "whisper-large-v3",
            "JOSHU_TTS_VOICE": "daniel",
        }
        self.assertEqual(provider_status(override)["stt"], "groq:whisper-large-v3")
        self.assertTrue(provider_status(override)["tts"].endswith("/daniel"))

    def test_wrap_pcm16_wav(self) -> None:
        pcm = b"\x01\x00" * 1600
        wav_bytes = wrap_pcm16_wav(pcm, sample_rate=16000, channels=1)
        self.assertTrue(wav_bytes.startswith(b"RIFF"))
        with wave.open(io.BytesIO(wav_bytes), "rb") as wav:
            self.assertEqual(wav.getnchannels(), 1)
            self.assertEqual(wav.getsampwidth(), 2)
            self.assertEqual(wav.getframerate(), 16000)
            self.assertEqual(wav.getnframes(), 1600)
            self.assertEqual(wav.readframes(1600), pcm)
        with self.assertRaises(ProviderInvalidInput):
            wrap_pcm16_wav(b"")
        with self.assertRaises(ProviderInvalidInput):
            wrap_pcm16_wav(b"\x00")


if __name__ == "__main__":
    unittest.main()
