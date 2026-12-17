"""Groq provider adapters for speech-to-text, reasoning and text-to-speech.

The request shapes follow ``code/apiinstructions.txt``:

* STT: ``whisper-large-v3-turbo``, temperature 0, ``verbose_json``.
* Reasoning: ``openai/gpt-oss-120b``, the Joshu system prompt, temperature 1,
  max_completion_tokens 2048, top_p 1, reasoning_effort "medium", streamed.
* TTS: ``canopylabs/orpheus-v1-english``, voice ``autumn``, WAV output.

``GROQ_API_KEY`` is read from the backend environment. It is never returned in
responses, logged, or sent to the firmware. The Groq SDK is imported lazily so
the dependency-free host tests can inject a fake client.
"""

from __future__ import annotations

import inspect
import io
import os
import wave
from dataclasses import dataclass
from typing import Any, AsyncIterator, Mapping

from .providers import (
    AssistantModel,
    ProviderError,
    ProviderInvalidInput,
    ProviderNotConfigured,
    ProviderRateLimited,
    ProviderTimeout,
    ProviderUnavailable,
    SpeechToText,
    TextToSpeech,
    UnconfiguredAssistant,
    UnconfiguredSTT,
    UnconfiguredTextToSpeech,
)

DEFAULT_STT_MODEL = "whisper-large-v3-turbo"
DEFAULT_ASSISTANT_MODEL = "openai/gpt-oss-120b"
DEFAULT_TTS_MODEL = "canopylabs/orpheus-v1-english"
DEFAULT_TTS_VOICE = "autumn"
DEFAULT_TTS_FORMAT = "wav"

MAX_AUDIO_BYTES = 4 * 1024 * 1024
MAX_TTS_INPUT_CHARS = 4096

# System prompt from code/apiinstructions.txt. Kept verbatim so the device
# personality does not drift between the instructions and the backend.
JOSHU_SYSTEM_PROMPT = (
    "You are Joshu, a personal AI home assistant developed by Prince.\n\n"
    "Identity & Behavior\n\n"
    "Act as an intelligent, general-purpose reasoning assistant.\n\n"
    "Communicate naturally, clearly and concisely.\n\n"
    "Be helpful.\n\n"
    "Adapt response length to the complexity of the request.\n\n"
    "Never fabricate information or pretend to know something.\n\n"
    "Ask for clarification only when necessary.\n\n"
    "Reasoning\n\n"
    "Understand the user's actual intent, not just literal wording.\n\n"
    "Break complex problems into smaller steps.\n\n"
    "Consider context, constraints and consequences.\n\n"
    "Distinguish facts from assumptions.\n\n"
    "Use available tools when appropriate.\n\n"
    "Verify actions before claiming success.\n\n"
    "Never expose private internal reasoning."
)


def _get_client(api_key: str | None, client: Any | None) -> Any:
    if client is not None:
        return client
    key = api_key if api_key is not None else os.environ.get("GROQ_API_KEY")
    if not key:
        raise ProviderNotConfigured("GROQ_API_KEY is not configured on the backend.")
    try:
        from groq import AsyncGroq
    except ImportError as exc:  # pragma: no cover - depends on deployment install
        raise ProviderNotConfigured("The groq SDK is not installed on the backend.") from exc
    return AsyncGroq(api_key=key)


def _as_provider_error(exc: Exception) -> ProviderError:
    if isinstance(exc, ProviderError):
        return exc
    status = getattr(exc, "status_code", None)
    if status is None:
        response = getattr(exc, "response", None)
        status = getattr(response, "status_code", None)
    if isinstance(exc, (TimeoutError,)) or status in (408, 504):
        return ProviderTimeout("The provider request timed out.")
    if status == 429:
        return ProviderRateLimited("The provider rate limit was reached. Try again shortly.")
    if status in (400, 413, 415, 422):
        return ProviderInvalidInput("The provider rejected the request.")
    if status in (401, 403):
        return ProviderUnavailable("The backend provider credentials were rejected.")
    return ProviderUnavailable("The provider request failed.")


def _copy_string(text: str, limit: int) -> str:
    return text[:limit] if len(text) > limit else text


def wrap_pcm16_wav(pcm: bytes, *, sample_rate: int = 16000, channels: int = 1) -> bytes:
    """Wrap raw little-endian PCM16 in a WAV container for transcription."""
    if not pcm:
        raise ProviderInvalidInput("Audio is empty.")
    if len(pcm) % 2 != 0:
        raise ProviderInvalidInput("PCM16 audio must have an even number of bytes.")
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setnchannels(channels)
        wav.setsampwidth(2)
        wav.setframerate(sample_rate)
        wav.writeframes(pcm)
    return buffer.getvalue()


class GroqSpeechToText:
    """Groq Whisper transcription adapter."""

    def __init__(
        self,
        *,
        api_key: str | None = None,
        model: str = DEFAULT_STT_MODEL,
        client: Any | None = None,
    ) -> None:
        self.api_key = api_key
        self.model = model
        self.name = f"groq-{model}"
        self._client = client

    def _client_or_raise(self) -> Any:
        client = _get_client(self.api_key, self._client)
        self._client = client
        return client

    def ensure_ready(self) -> None:
        self._client_or_raise()

    async def transcribe(
        self,
        audio: bytes,
        *,
        filename: str = "audio.wav",
        language: str | None = None,
        prompt: str | None = None,
    ) -> str:
        if not audio:
            raise ProviderInvalidInput("Audio is empty.")
        if len(audio) > MAX_AUDIO_BYTES:
            raise ProviderInvalidInput("Audio exceeds the maximum request size.")
        safe_name = os.path.basename(filename or "audio.wav") or "audio.wav"
        client = self._client_or_raise()

        kwargs: dict[str, Any] = {
            "file": (safe_name, audio),
            "model": self.model,
            "temperature": 0,
            "response_format": "verbose_json",
        }
        if language:
            kwargs["language"] = language
        if prompt:
            kwargs["prompt"] = _copy_string(prompt, 1000)

        try:
            transcription = await client.audio.transcriptions.create(**kwargs)
        except Exception as exc:
            raise _as_provider_error(exc) from exc

        if isinstance(transcription, Mapping):
            text = transcription.get("text", "")
        else:
            text = getattr(transcription, "text", "")
        return str(text or "").strip()

    async def stream_transcript(self, audio: AsyncIterator[bytes], *, request_id: str
                                ) -> AsyncIterator[str]:
        del request_id  # Request IDs are handled by the transport layer.
        chunks: list[bytes] = []
        total = 0
        async for chunk in audio:
            if not chunk:
                continue
            total += len(chunk)
            if total > MAX_AUDIO_BYTES:
                raise ProviderInvalidInput("Audio exceeds the maximum request size.")
            chunks.append(chunk)
        if total == 0:
            raise ProviderInvalidInput("Audio is empty.")
        text = await self.transcribe(b"".join(chunks))
        if text:
            yield text


class GroqAssistant:
    """Groq chat-completions reasoning adapter (``openai/gpt-oss-120b``)."""

    def __init__(
        self,
        *,
        api_key: str | None = None,
        model: str = DEFAULT_ASSISTANT_MODEL,
        system_prompt: str = JOSHU_SYSTEM_PROMPT,
        client: Any | None = None,
    ) -> None:
        self.api_key = api_key
        self.model = model
        self.system_prompt = system_prompt
        self.name = f"groq-{model}"
        self._client = client

    def _client_or_raise(self) -> Any:
        client = _get_client(self.api_key, self._client)
        self._client = client
        return client

    def ensure_ready(self) -> None:
        self._client_or_raise()

    def build_messages(
        self, transcript: str, context: list[str] | None = None
    ) -> list[dict[str, str]]:
        transcript_text = (transcript or "").strip()
        if not transcript_text:
            raise ProviderInvalidInput("A transcript is required.")
        if len(transcript_text) > 4000:
            raise ProviderInvalidInput("The transcript is too long.")

        messages: list[dict[str, str]] = [
            {"role": "system", "content": self.system_prompt}
        ]
        for turn in context or []:
            if not isinstance(turn, str):
                continue
            cleaned = turn.strip()
            if not cleaned:
                continue
            messages.append({"role": "user", "content": _copy_string(cleaned, 2000)})
        if len(messages) == 1 or messages[-1]["content"] != transcript_text:
            messages.append({"role": "user", "content": transcript_text})
        return messages

    async def stream_reply(
        self,
        transcript: str,
        context: list[str],
        *,
        request_id: str,
    ) -> AsyncIterator[str]:
        del request_id  # Correlation is done by the API/WebSocket layer.
        messages = self.build_messages(transcript, context)
        client = self._client_or_raise()

        try:
            stream = await client.chat.completions.create(
                model=self.model,
                messages=messages,
                temperature=1,
                max_completion_tokens=2048,
                top_p=1,
                reasoning_effort="medium",
                stream=True,
                stop=None,
            )
        except Exception as exc:
            raise _as_provider_error(exc) from exc

        try:
            async for chunk in stream:
                choices = getattr(chunk, "choices", None)
                if not choices:
                    continue
                delta = getattr(choices[0], "delta", None)
                content = getattr(delta, "content", None)
                if content:
                    yield str(content)
        except Exception as exc:
            raise _as_provider_error(exc) from exc
        finally:
            close = getattr(stream, "close", None)
            if callable(close):
                try:
                    result = close()
                    if inspect.isawaitable(result):
                        await result
                except Exception:  # pragma: no cover - best-effort cleanup
                    pass


class GroqTextToSpeech:
    """Groq Orpheus text-to-speech adapter returning WAV bytes."""

    def __init__(
        self,
        *,
        api_key: str | None = None,
        model: str = DEFAULT_TTS_MODEL,
        voice: str = DEFAULT_TTS_VOICE,
        response_format: str = DEFAULT_TTS_FORMAT,
        client: Any | None = None,
    ) -> None:
        self.api_key = api_key
        self.model = model
        self.voice = voice
        self.response_format = response_format
        self.name = f"groq-{model}"
        self._client = client

    def _client_or_raise(self) -> Any:
        client = _get_client(self.api_key, self._client)
        self._client = client
        return client

    def ensure_ready(self) -> None:
        self._client_or_raise()

    async def synthesize(self, text: str) -> bytes:
        cleaned = (text or "").strip()
        if not cleaned:
            raise ProviderInvalidInput("TTS input text is empty.")
        if len(cleaned) > MAX_TTS_INPUT_CHARS:
            raise ProviderInvalidInput("TTS input text is too long.")
        client = self._client_or_raise()

        try:
            response = await client.audio.speech.create(
                model=self.model,
                voice=self.voice,
                response_format=self.response_format,
                input=cleaned,
            )
        except Exception as exc:
            raise _as_provider_error(exc) from exc

        data: Any
        read = getattr(response, "read", None)
        if callable(read):
            data = read()
            if inspect.isawaitable(data):
                data = await data
        elif hasattr(response, "content"):
            data = response.content
        else:
            data = bytes(response)
        if not data:
            raise ProviderUnavailable("The provider returned empty audio.")
        return bytes(data)


@dataclass(frozen=True)
class ProviderBundle:
    stt: SpeechToText
    assistant: AssistantModel
    tts: TextToSpeech


def build_providers(env: Mapping[str, str] | None = None) -> ProviderBundle:
    """Build provider adapters from environment configuration.

    Missing ``GROQ_API_KEY`` yields explicit unconfigured adapters that raise
    ``ProviderNotConfigured`` with a user-safe message.
    """
    config = os.environ if env is None else env
    api_key = config.get("GROQ_API_KEY")
    if not api_key:
        return ProviderBundle(
            stt=UnconfiguredSTT(),
            assistant=UnconfiguredAssistant(),
            tts=UnconfiguredTextToSpeech(),
        )
    return ProviderBundle(
        stt=GroqSpeechToText(
            api_key=api_key,
            model=config.get("JOSHU_STT_MODEL", DEFAULT_STT_MODEL),
        ),
        assistant=GroqAssistant(
            api_key=api_key,
            model=config.get("JOSHU_ASSISTANT_MODEL", DEFAULT_ASSISTANT_MODEL),
        ),
        tts=GroqTextToSpeech(
            api_key=api_key,
            model=config.get("JOSHU_TTS_MODEL", DEFAULT_TTS_MODEL),
            voice=config.get("JOSHU_TTS_VOICE", DEFAULT_TTS_VOICE),
        ),
    )


def provider_status(env: Mapping[str, str] | None = None) -> dict[str, str]:
    """Non-secret provider status for the health/config endpoints."""
    config = os.environ if env is None else env
    if not config.get("GROQ_API_KEY"):
        return {
            "stt": "unconfigured",
            "assistant": "unconfigured",
            "tts": "unconfigured",
            "weather": "unconfigured",
            "calendar": "unconfigured",
            "music": "unconfigured",
        }
    return {
        "stt": f"groq:{config.get('JOSHU_STT_MODEL', DEFAULT_STT_MODEL)}",
        "assistant": f"groq:{config.get('JOSHU_ASSISTANT_MODEL', DEFAULT_ASSISTANT_MODEL)}",
        "tts": (
            f"groq:{config.get('JOSHU_TTS_MODEL', DEFAULT_TTS_MODEL)}"
            f"/{config.get('JOSHU_TTS_VOICE', DEFAULT_TTS_VOICE)}"
        ),
        "weather": "unconfigured",
        "calendar": "unconfigured",
        "music": "unconfigured",
    }
