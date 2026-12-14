"""Provider adapter interfaces.

The owner has not selected STT, AI, weather, calendar or music providers yet.
Adapters must therefore be explicit about being unconfigured instead of
pretending to call an unselected API.
"""

from __future__ import annotations

from typing import AsyncIterator, Protocol


class ProviderNotConfigured(RuntimeError):
    """Raised when a provider has not been selected or credentials are absent."""


class SpeechToText(Protocol):
    async def stream_transcript(self, audio: AsyncIterator[bytes], *, request_id: str
                                ) -> AsyncIterator[str]: ...


class AssistantModel(Protocol):
    async def stream_reply(self, transcript: str, context: list[str], *, request_id: str
                           ) -> AsyncIterator[str]: ...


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
            "No provider has been selected for this feature. "
            "See the open items in code/README.md."
        )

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


class UnconfiguredWeather(UnconfiguredProvider):
    name = "weather-unconfigured"


class UnconfiguredCalendar(UnconfiguredProvider):
    name = "calendar-unconfigured"


class UnconfiguredMusic(UnconfiguredProvider):
    name = "music-unconfigured"
