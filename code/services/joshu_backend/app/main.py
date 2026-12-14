"""Joshu backend ASGI application (scaffold).

Run from ``code/services/joshu_backend``:

    python3 -m pip install -r requirements.txt
    uvicorn app.main:app --reload

Provider credentials and deployment secrets belong in the deployment
environment, never in this repository or the firmware.
"""

from __future__ import annotations

from typing import Any

try:
    from fastapi import FastAPI, Header, HTTPException, WebSocket, WebSocketDisconnect
    from pydantic import BaseModel
except ImportError:  # pragma: no cover - optional at import time
    FastAPI = None  # type: ignore[assignment]
    WebSocket = None  # type: ignore[assignment]

from .config_backup import BackupError, create_backup, validate_backup
from .device_auth import AuthError, DeviceRegistry
from .diagnostics import reject_non_error_batch
from .ota_manifest import ManifestError, validate_manifest
from .protocol import ProtocolError, parse_message, request_error
from .smart_home_bridge import BridgeError, CompanionRelay, build_command

registry = DeviceRegistry()
relay = CompanionRelay()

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

    app = FastAPI(title="Joshu backend", version="0.1.0-scaffold")

    def require_session(authorization: str | None) -> str:
        if not authorization or not authorization.startswith("Bearer "):
            raise HTTPException(status_code=401, detail="missing session token")
        try:
            session = registry.validate_session(authorization[7:])
        except AuthError as exc:
            raise HTTPException(status_code=401, detail=str(exc)) from exc
        return session.device_id

    @app.get("/health")
    def health() -> dict[str, str]:
        return {"status": "ok", "providers": "unconfigured"}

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
    def config(authorization: str | None = Header(default=None)) -> dict[str, str]:
        device_id = require_session(authorization)
        return {
            "device_id": device_id,
            "note": "Provider selection and configuration contract are unresolved.",
        }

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
        try:
            while True:
                text = await websocket.receive_text()
                try:
                    message = parse_message(__import__("json").loads(text))
                except (ProtocolError, ValueError):
                    await websocket.send_json(
                        request_error("unknown", "internal_error", "Malformed control frame")
                    )
                    continue
                # No STT/AI provider has been selected.
                await websocket.send_json(
                    request_error(
                        message.request_id,
                        "provider_unavailable",
                        "Speech and AI providers are not configured.",
                    )
                )
        except WebSocketDisconnect:
            return

else:  # pragma: no cover
    app = None
