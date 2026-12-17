"""Joshu backend ASGI application.

Run from ``code/services/joshu_backend``:

    python3 -m pip install -r requirements.txt
    export GROQ_API_KEY=...        # provider key stays in the backend only
    uvicorn app.main:app --reload

Provider credentials and deployment secrets belong in the deployment
environment, never in this repository or the firmware.
"""

from __future__ import annotations

import json
import logging
import uuid
from contextlib import asynccontextmanager
from typing import Any

try:
    from fastapi import FastAPI, Header, HTTPException, Request, WebSocket, WebSocketDisconnect
    from fastapi.responses import Response, StreamingResponse
    from pydantic import BaseModel, Field
except ImportError:  # pragma: no cover - optional at import time
    FastAPI = None  # type: ignore[assignment]
    WebSocket = None  # type: ignore[assignment]

from .assistant import AssistantSession
from .config_backup import BackupError, create_backup, validate_backup
from .device_auth import AuthError, DeviceRegistry
from .diagnostics import reject_non_error_batch
from .groq_providers import MAX_AUDIO_BYTES, build_providers, provider_status, wrap_pcm16_wav
from .ota_manifest import ManifestError, validate_manifest
from .pairing import (
    PairingError,
    PairingExpired,
    PairingNotConfigured,
    PairingRejected,
    pairing_broker,
)
from .protocol import (
    ProtocolError,
    assistant_delta,
    assistant_done,
    parse_message,
    request_error,
    transcript_event,
)
from .providers import (
    ProviderError,
    ProviderInvalidInput,
    ProviderNotConfigured,
    ProviderRateLimited,
    ProviderTimeout,
)
from .smart_home_bridge import BridgeError, CompanionRelay, build_command

LOGGER = logging.getLogger("joshu_backend")

registry = DeviceRegistry()
relay = CompanionRelay()


def new_request_id() -> str:
    return f"req_{uuid.uuid4().hex[:16]}"


def provider_http_error(exc: ProviderError) -> Any:
    """Map a provider failure to a user-safe HTTP error."""
    if isinstance(exc, ProviderNotConfigured):
        return HTTPException(status_code=503, detail=str(exc))
    if isinstance(exc, ProviderRateLimited):
        return HTTPException(status_code=429, detail=str(exc))
    if isinstance(exc, ProviderTimeout):
        return HTTPException(status_code=504, detail=str(exc))
    if isinstance(exc, ProviderInvalidInput):
        return HTTPException(status_code=400, detail=str(exc))
    # ProviderUnavailable and any future subclass.
    return HTTPException(status_code=502, detail=str(exc))


def protocol_error_code(exc: ProviderError, *, invalid_code: str = "internal_error") -> str:
    if isinstance(exc, ProviderTimeout):
        return "provider_timeout"
    if isinstance(exc, ProviderRateLimited):
        return "rate_limited"
    if isinstance(exc, ProviderInvalidInput):
        return invalid_code
    if isinstance(exc, ProviderNotConfigured):
        return "provider_unavailable"
    return "provider_unavailable"


if FastAPI is not None:

    class RegisterRequest(BaseModel):
        device_id: str | None = None

    class SessionRequest(BaseModel):
        device_id: str
        device_token: str

    class BackupRequest(BaseModel):
        document: dict[str, Any]

    class DiagnosticsRequest(BaseModel):
        errors: list[dict[str, Any]]

    class CommandRequest(BaseModel):
        target_id: str
        trait: str
        action: str
        value: Any = None

    class ReplyRequest(BaseModel):
        transcript: str
        context: list[str] = Field(default_factory=list)
        stream: bool = False

    class SpeakRequest(BaseModel):
        text: str

    class PairRequest(BaseModel):
        device_id: str
        pairing_code: str

    @asynccontextmanager
    async def lifespan(_app: Any):
        broker = pairing_broker()
        if broker.available:
            LOGGER.warning(
                "Joshu pairing code: %s (valid %d s). Enter it on the device "
                "setup page together with this laptop's LAN address.",
                broker.code,
                broker.ttl_seconds,
            )
        else:
            LOGGER.warning(
                "GROQ_API_KEY is not set; pairing and model endpoints will "
                "return 503 until it is exported."
            )
        yield

    app = FastAPI(title="Joshu backend", version="0.3.0", lifespan=lifespan)

    def require_session(authorization: str | None) -> str:
        if not authorization or not authorization.startswith("Bearer "):
            raise HTTPException(status_code=401, detail="missing session token")
        try:
            session = registry.validate_session(authorization[7:])
        except AuthError as exc:
            raise HTTPException(status_code=401, detail=str(exc)) from exc
        return session.device_id

    @app.get("/health")
    def health() -> dict[str, Any]:
        return {
            "status": "ok",
            "providers": provider_status(),
            "pairing": pairing_broker().public_status(),
        }

    @app.get("/v1/pair/status")
    def pair_status() -> dict[str, Any]:
        """Non-secret pairing availability (never returns the code or key)."""
        return pairing_broker().public_status()

    @app.post("/v1/pair/key")
    def pair_key(body: PairRequest) -> dict[str, Any]:
        """Hand the owner's Groq key to a device that presents the pairing code.

        The device stores it in its own NVS and then calls Groq directly. This
        endpoint is intentionally unauthenticated (the device has no key yet);
        the pairing code is the only gate.
        """
        try:
            grant = pairing_broker().claim(body.device_id, body.pairing_code)
        except PairingNotConfigured as exc:
            raise HTTPException(status_code=503, detail=str(exc)) from exc
        except (PairingExpired, PairingRejected) as exc:
            raise HTTPException(status_code=403, detail=str(exc)) from exc
        except PairingError as exc:  # pragma: no cover - future subclasses
            raise HTTPException(status_code=400, detail=str(exc)) from exc
        return {
            "api_key": grant.api_key,
            "expires_at": grant.expires_at,
            "models": {
                "stt": grant.stt_model,
                "assistant": grant.assistant_model,
                "tts": grant.tts_model,
                "tts_voice": grant.tts_voice,
            },
        }

    @app.post("/v1/device/register")
    def register(body: RegisterRequest) -> dict[str, str]:
        try:
            device_id, token = registry.register(body.device_id)
        except AuthError as exc:
            raise HTTPException(status_code=409, detail=str(exc)) from exc
        return {"device_id": device_id, "device_token": token}

    @app.post("/v1/device/session")
    def session(body: SessionRequest) -> dict[str, Any]:
        try:
            issued = registry.issue_session(body.device_id, body.device_token)
        except AuthError as exc:
            raise HTTPException(status_code=401, detail=str(exc)) from exc
        return {"session_token": issued.token, "expires_at": issued.expires_at.isoformat()}

    @app.get("/v1/device/config")
    def config(authorization: str | None = Header(default=None)) -> dict[str, Any]:
        device_id = require_session(authorization)
        return {
            "device_id": device_id,
            "providers": provider_status(),
            "note": "Provider keys stay on the backend; device auth/token storage is not provisioned yet.",
        }

    @app.post("/v1/voice/transcribe")
    async def voice_transcribe(
        request: Request,
        filename: str = "audio.wav",
        language: str | None = None,
        prompt: str | None = None,
        authorization: str | None = Header(default=None),
    ) -> dict[str, Any]:
        """Speech-to-text (Groq whisper-large-v3-turbo).

        Send the raw audio bytes as the request body (WAV, M4A, MP3, etc.).
        """
        require_session(authorization)
        audio = await request.body()
        if not audio:
            raise HTTPException(status_code=400, detail="audio body is empty")
        if len(audio) > MAX_AUDIO_BYTES:
            raise HTTPException(status_code=413, detail="audio exceeds size limit")

        providers = build_providers()
        try:
            providers.stt.ensure_ready()
            text = await providers.stt.transcribe(
                audio, filename=filename, language=language, prompt=prompt
            )
        except ProviderError as exc:
            raise provider_http_error(exc) from exc
        return {"text": text}

    @app.post("/v1/assistant/reply")
    async def assistant_reply(
        body: ReplyRequest,
        authorization: str | None = Header(default=None),
    ) -> Any:
        """Reasoning reply (Groq openai/gpt-oss-120b).

        Returns JSON by default, or Server-Sent Events carrying protocol
        envelopes when ``stream`` is true.
        """
        require_session(authorization)
        if not body.transcript.strip():
            raise HTTPException(status_code=400, detail="transcript is required")

        providers = build_providers()
        try:
            providers.assistant.ensure_ready()
        except ProviderError as exc:
            raise provider_http_error(exc) from exc
        request_id = new_request_id()

        if not body.stream:
            chunks: list[str] = []
            try:
                async for delta in providers.assistant.stream_reply(
                    body.transcript, body.context, request_id=request_id
                ):
                    chunks.append(delta)
            except ProviderError as exc:
                raise provider_http_error(exc) from exc
            return {"request_id": request_id, "text": "".join(chunks)}

        async def event_stream():
            try:
                async for delta in providers.assistant.stream_reply(
                    body.transcript, body.context, request_id=request_id
                ):
                    payload = assistant_delta(request_id, delta)
                    yield f"data: {json.dumps(payload, separators=(',', ':'))}\n\n"
            except ProviderError as exc:
                payload = request_error(
                    request_id,
                    protocol_error_code(exc),
                    str(exc),
                )
                yield f"data: {json.dumps(payload, separators=(',', ':'))}\n\n"
                return
            except Exception:
                payload = request_error(request_id, "internal_error", "Assistant request failed.")
                yield f"data: {json.dumps(payload, separators=(',', ':'))}\n\n"
                return
            payload = assistant_done(request_id)
            yield f"data: {json.dumps(payload, separators=(',', ':'))}\n\n"
            yield "data: [DONE]\n\n"

        return StreamingResponse(
            event_stream(),
            media_type="text/event-stream",
            headers={"Cache-Control": "no-cache", "X-Accel-Buffering": "no"},
        )

    @app.post("/v1/voice/speak")
    async def voice_speak(
        body: SpeakRequest,
        authorization: str | None = Header(default=None),
    ) -> Any:
        """Text-to-speech (Groq canopylabs/orpheus-v1-english, WAV)."""
        require_session(authorization)
        providers = build_providers()
        try:
            providers.tts.ensure_ready()
            audio = await providers.tts.synthesize(body.text)
        except ProviderError as exc:
            raise provider_http_error(exc) from exc
        return Response(
            content=audio,
            media_type="audio/wav",
            headers={"Content-Disposition": 'inline; filename="speech.wav"'},
        )

    @app.post("/v1/device/backup")
    def backup(body: BackupRequest,
               authorization: str | None = Header(default=None)) -> dict[str, Any]:
        require_session(authorization)
        try:
            validate_backup(body.document)
        except BackupError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc
        return {"accepted": True}

    @app.get("/v1/ota/manifest")
    def ota_manifest() -> dict[str, Any]:
        raise HTTPException(
            status_code=501,
            detail="No OTA signing/publishing pipeline is configured.",
        )

    @app.post("/v1/diagnostics/errors")
    def diagnostics(body: DiagnosticsRequest,
                    authorization: str | None = Header(default=None)) -> dict[str, int]:
        require_session(authorization)
        try:
            records = reject_non_error_batch(body.errors)
        except ProtocolError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc
        # Production would persist redacted records in an error-only sink.
        return {"accepted": len(records)}

    @app.post("/v1/smart-home/command")
    def smart_home_command(body: CommandRequest,
                           authorization: str | None = Header(default=None)
                           ) -> dict[str, Any]:
        device_id = require_session(authorization)
        try:
            command = build_command(device_id, body.target_id, body.trait, body.action,
                                    body.value)
            relay.enqueue(command)
        except BridgeError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc
        return {
            "command_id": command.command_id,
            "requires_confirmation": command.requires_confirmation,
            "note": "Awaiting an approved Google Home companion app.",
        }

    @app.websocket("/v1/device/stream")
    async def device_stream(websocket: WebSocket, token: str = "") -> None:
        try:
            registry.validate_session(token)
        except AuthError:
            await websocket.close(code=4401)
            return

        await websocket.accept()
        audio_buffer = bytearray()
        active_request_id: str | None = None
        try:
            while True:
                message = await websocket.receive()
                if message.get("type") == "websocket.disconnect":
                    break

                if message.get("bytes") is not None:
                    if active_request_id is None:
                        await websocket.send_json(
                            request_error("unknown", "invalid_audio",
                                          "Audio arrived before voice.start")
                        )
                        continue
                    audio_buffer.extend(message["bytes"])
                    if len(audio_buffer) > MAX_AUDIO_BYTES:
                        request_id = active_request_id
                        active_request_id = None
                        audio_buffer.clear()
                        await websocket.send_json(
                            request_error(request_id, "invalid_audio",
                                          "Audio exceeds maximum request size.")
                        )
                    continue

                text = message.get("text")
                if text is None:
                    continue
                try:
                    envelope = parse_message(json.loads(text))
                except (ProtocolError, ValueError):
                    await websocket.send_json(
                        request_error("unknown", "internal_error", "Malformed control frame")
                    )
                    continue

                if envelope.type == "voice.start":
                    active_request_id = envelope.request_id
                    audio_buffer.clear()
                    continue

                if envelope.type == "voice.end":
                    request_id = envelope.request_id
                    if active_request_id != request_id:
                        await websocket.send_json(
                            request_error(request_id, "invalid_audio",
                                          "No matching voice.start for this request.")
                        )
                        continue
                    active_request_id = None
                    pcm = bytes(audio_buffer)
                    audio_buffer.clear()
                    if not pcm:
                        await websocket.send_json(
                            request_error(request_id, "invalid_audio", "No audio received.")
                        )
                        continue

                    providers = build_providers()
                    try:
                        providers.stt.ensure_ready()
                        wav = wrap_pcm16_wav(pcm, sample_rate=16000, channels=1)
                        transcript = await providers.stt.transcribe(
                            wav, filename="audio.wav"
                        )
                    except ProviderError as exc:
                        await websocket.send_json(
                            request_error(request_id,
                                          protocol_error_code(exc, invalid_code="invalid_audio"),
                                          str(exc))
                        )
                        continue

                    await websocket.send_json(
                        transcript_event("transcript.final", request_id, transcript)
                    )
                    with AssistantSession(request_id) as context:
                        context.add_turn(transcript)
                        try:
                            async for delta in providers.assistant.stream_reply(
                                transcript, context.context, request_id=request_id
                            ):
                                await websocket.send_json(assistant_delta(request_id, delta))
                        except ProviderError as exc:
                            await websocket.send_json(
                                request_error(request_id, protocol_error_code(exc), str(exc))
                            )
                            continue
                    await websocket.send_json(assistant_done(request_id))
                    continue

                await websocket.send_json(
                    request_error(envelope.request_id, "internal_error",
                                  "Unsupported message type")
                )
        except WebSocketDisconnect:
            return
        finally:
            audio_buffer.clear()

else:  # pragma: no cover
    app = None
