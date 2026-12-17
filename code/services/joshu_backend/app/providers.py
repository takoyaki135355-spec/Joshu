"""Provider adapter interfaces.

STT, reasoning and TTS are implemented by ``groq_providers.py`` when
``GROQ_API_KEY`` is configured. Weather, calendar and music remain
unconfigured because no provider has been selected for them yet. Adapters must
be explicit about being unconfigured instead of pretending to call an API.
"""

from __future__ import annotations

from typing import AsyncIterator, Protocol


class ProviderError(RuntimeError):
    """Base error for user-safe provider failures (never contains secrets)."""


class ProviderNotConfigured(ProviderError):
    """Raised when a provider has not been selected or credentials are absent."""


class ProviderUnavailable(ProviderError):
    """Raised when the upstream provider fails or rejects authentication."""


class ProviderTimeout(ProviderError):
    """Raised when the upstream provider takes too long."""


class ProviderRateLimited(ProviderError):
    """Raised when the upstream provider rate-limits the request."""


class ProviderInvalidInput(ProviderError):
    """Raised when the request is empty or cannot be accepted by the provider."""


class SpeechToText(Protocol):
    async def transcribe(
        self,
        audio: bytes,
        *,
        filename: str = "audio.wav",
        language: str | None = None,
        prompt: str | None = None,
    ) -> str: ...

    async def stream_transcript(self, audio: AsyncIterator[bytes], *, request_id: str
                                ) -> AsyncIterator[str]: ...


class AssistantModel(Protocol):
    async def stream_reply(self, transcript: str, context: list[str], *, request_id: str
                           ) -> AsyncIterator[str]: ...


class TextToSpeech(Protocol):
    async def synthesize(self, text: str) -> bytes: ...


class WeatherProvider(Protocol):
    async def current(self, *, units: str) -> dict: ...


class CalendarProvider(Protocol):
    async def summaries(self, *, limit: int = 5) -> list[dict]: ...


class MusicProvider(Protocol):
    async def playback(self) -> dict: ...

    async def command(self, action: str, value: str | None = None) -> dict: ...


class UnconfiguredProvider:
    """Base class that fails with a clear, user-safe error."""

    name = "unconfigured"

    def _fail(self) -> None:
        raise ProviderNotConfigured(
            "This provider is not configured on the backend. "
            "Set GROQ_API_KEY or see the open items in code/README.md."
        )

    def ensure_ready(self) -> None:
        self._fail()

    async def transcribe(self, audio, *, filename="audio.wav", language=None,
                         prompt=None):  # pragma: no cover
        self._fail()

    async def synthesize(self, text):  # pragma: no cover
        self._fail()

    async def stream_transcript(self, audio, *, request_id):  # pragma: no cover
        self._fail()

    async def stream_reply(self, transcript, context, *, request_id):  # pragma: no cover
        self._fail()

    async def current(self, *, units):  # pragma: no cover
        self._fail()

    async def summaries(self, *, limit=5):  # pragma: no cover
        self._fail()

    async def playback(self):  # pragma: no cover
        self._fail()

    async def command(self, action, value=None):  # pragma: no cover
        self._fail()


class UnconfiguredSTT(UnconfiguredProvider):
    name = "stt-unconfigured"


class UnconfiguredAssistant(UnconfiguredProvider):
    name = "assistant-unconfigured"


class UnconfiguredTextToSpeech(UnconfiguredProvider):
    name = "tts-unconfigured"


class UnconfiguredWeather(UnconfiguredProvider):
    name = "weather-unconfigured"


class UnconfiguredCalendar(UnconfiguredProvider):
    name = "calendar-unconfigured"


class UnconfiguredMusic(UnconfiguredProvider):
    name = "music-unconfigured"
