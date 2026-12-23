"""Web Server eksternal (FastAPI) untuk sistem IoT Hidroponik ESP32 via USB Serial."""

from __future__ import annotations

from contextlib import asynccontextmanager
import os
from pathlib import Path
import time
from typing import Any

from fastapi import FastAPI, Query, Request
from fastapi.responses import FileResponse, JSONResponse
from pydantic import BaseModel

from serial_bridge import Esp32SerialBridge

BASE_DIR = Path(__file__).resolve().parent
STATIC_INDEX = BASE_DIR / "static" / "index.html"

SERVER_START_TS = time.time()
SERIAL_PORT = os.getenv("SERIAL_PORT", "auto")
SERIAL_BAUD = int(os.getenv("SERIAL_BAUD", "115200"))
DISABLE_SERIAL = os.getenv("DISABLE_SERIAL", "0").lower() in ("1", "true", "yes")

bridge = Esp32SerialBridge(port_config=SERIAL_PORT, baudrate=SERIAL_BAUD)


@asynccontextmanager
async def lifespan(_app: FastAPI):
    if not DISABLE_SERIAL:
        bridge.start()
    try:
        yield
    finally:
        bridge.stop()


app = FastAPI(
    title="Hidroponik Linux Web Server",
    version="0.5.0",
    lifespan=lifespan,
)


class CommandPayload(BaseModel):
    cmd: str
    arg: str = ""


class ReconnectPayload(BaseModel):
    port: str | None = None


@app.get("/")
def serve_dashboard() -> FileResponse:
    return FileResponse(STATIC_INDEX)


@app.get("/api/health")
def api_health() -> dict[str, Any]:
    st = bridge.get_status()
    return {
        "ok": True,
        "server_uptime_sec": int(time.time() - SERVER_START_TS),
        "serial_connected": st["connected"],
        "port": st["active_port"],
        "serial_disabled": DISABLE_SERIAL,
    }


@app.get("/api/status")
def api_status() -> dict[str, Any]:
    st = bridge.get_status()
    return {
        "server": {
            "name": "Hidroponik-Linux-Server",
            "version": "0.5.0",
            "uptime_sec": int(time.time() - SERVER_START_TS),
            "serial_connected": st["connected"],
            "serial_disabled": DISABLE_SERIAL,
            "port_config": st["port_config"],
            "active_port": st["active_port"],
            "baudrate": st["baudrate"],
            "last_error": st["last_error"],
            "last_rx_sec_ago": st["last_rx_sec_ago"],
            "last_telemetry_sec_ago": st["last_telemetry_sec_ago"],
            "history_count": st["history_count"],
        },
        "esp32": st["telemetry"],
    }


@app.get("/api/ports")
def api_ports() -> dict[str, Any]:
    st = bridge.get_status()
    return {
        "ok": True,
        "active_port": st["active_port"],
        "port_config": st["port_config"],
        "ports": bridge.list_ports(),
    }


@app.post("/api/reconnect")
def api_reconnect(payload: ReconnectPayload | None = None) -> JSONResponse:
    if DISABLE_SERIAL:
        return JSONResponse(
            status_code=503,
            content={"ok": False, "error": "Serial dinonaktifkan (DISABLE_SERIAL=1)."},
        )
    port = payload.port if payload is not None else None
    result = bridge.reconnect(port=port)
    return JSONResponse(status_code=200 if result.get("ok") else 503, content=result)


@app.get("/api/logs")
def api_logs(limit: int = Query(default=50, ge=1, le=120)) -> dict[str, Any]:
    return {
        "ok": True,
        "logs": bridge.get_logs(limit=limit),
    }


def _dispatch_command(cmd: str, arg: str) -> JSONResponse:
    res = bridge.send_command(cmd=cmd, arg=arg)
    if res.get("ok"):
        return JSONResponse(status_code=200, content=res)
    if res.get("disconnected") or res.get("timeout"):
        return JSONResponse(status_code=503, content=res)
    return JSONResponse(status_code=400, content=res)


@app.post("/api/command")
async def api_command_post(request: Request) -> JSONResponse:
    try:
        body = await request.json()
    except Exception:
        return JSONResponse(
            status_code=400,
            content={"ok": False, "error": "Body request harus JSON valid."},
        )
    if not isinstance(body, dict):
        return JSONResponse(
            status_code=400,
            content={"ok": False, "error": "Body JSON harus berupa objek."},
        )
    cmd = str(body.get("cmd", "")).strip()
    arg = str(body.get("arg", "")).strip()
    return _dispatch_command(cmd, arg)


@app.get("/api/command")
def api_command_get(cmd: str = Query(default=""), arg: str = Query(default="")) -> JSONResponse:
    return _dispatch_command(cmd, arg)
