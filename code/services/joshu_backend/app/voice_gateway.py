"""Voice session lifecycle.

Audio is accepted only after wake-word detection on the device and a valid
device session. The gateway keeps no recordings; audio is forwarded to the
configured STT adapter and discarded.
"""

from __future__ import annotations

import uuid
from dataclasses import dataclass, field

from .assistant import AssistantSession
from .providers import AssistantModel, ProviderNotConfigured, SpeechToText


class VoiceError(RuntimeError):
    pass


@dataclass
class VoiceSession:
    device_id: str
    stt: SpeechToText
    assistant: AssistantModel
    request_id: str = field(default_factory=lambda: f"req_{uuid.uuid4().hex[:16]}")
    audio_frames: int = 0
    closed: bool = False

    def accept_audio(self, frame: bytes) -> None:
        if self.closed:
            raise VoiceError("session closed")
        if not frame:
            raise VoiceError("empty audio frame")
        # Placeholder: a real adapter consumes bounded frames asynchronously.
        # Audio is never written to disk.
        self.audio_frames += 1

    async def run_reply(self, transcript: str) -> list[str]:
        if self.closed:
            raise VoiceError("session closed")
        with AssistantSession(self.request_id) as context:
            context.add_turn(transcript)
            chunks: list[str] = []
            try:
                async for delta in self.assistant.stream_reply(
                    transcript, context.context, request_id=self.request_id
                ):
                    chunks.append(delta)
            except ProviderNotConfigured:
                raise
            return chunks

    def close(self) -> None:
        self.closed = True
        self.audio_frames = 0
