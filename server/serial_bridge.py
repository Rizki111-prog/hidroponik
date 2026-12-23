"""Jembatan komunikasi USB Serial (NDJSON) antara server Linux dan ESP32."""

from __future__ import annotations

from collections import deque
import json
import threading
import time
from typing import Any

import serial
from serial.tools import list_ports


class Esp32SerialBridge:
    """Mengelola koneksi USB Serial otomatis, pembacaan telemetri, dan perintah sinkron."""

    def __init__(
        self,
        port_config: str = "auto",
        baudrate: int = 115200,
        reconnect_interval: float = 2.0,
        heartbeat_interval: float = 8.0,
    ) -> None:
        self.port_config = port_config or "auto"
        self.baudrate = baudrate
        self.reconnect_interval = reconnect_interval
        self.heartbeat_interval = heartbeat_interval

        self._lock = threading.Lock()
        self._write_lock = threading.Lock()
        self._stop_event = threading.Event()
        self._thread: threading.Thread | None = None

        self._ser: serial.Serial | None = None
        self._active_port: str | None = None
        self._connected = False
        self._last_error: str | None = None
        self._last_rx_ts: float | None = None
        self._last_tx_ts: float = 0.0
        self._last_telemetry_ts: float | None = None
        self._latest_telemetry: dict[str, Any] | None = None
        self._history: deque[dict[str, Any]] = deque(maxlen=100)
        self._logs: deque[dict[str, Any]] = deque(maxlen=120)

        self._req_counter = 0
        self._pending: dict[str, tuple[threading.Event, dict[str, Any]]] = {}

    def start(self) -> None:
        if self._thread is not None and self._thread.is_alive():
            return
        self._stop_event.clear()
        self._thread = threading.Thread(target=self._run_loop, name="esp32-serial", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop_event.set()
        self._close_serial()
        if self._thread is not None and self._thread.is_alive():
            self._thread.join(timeout=2.0)

    def list_ports(self) -> list[dict[str, str]]:
        ports = []
        for p in list_ports.comports():
            ports.append(
                {
                    "device": p.device,
                    "description": p.description or "",
                    "hwid": p.hwid or "",
                }
            )
        return ports

    def _detect_port(self) -> str | None:
        if self.port_config and self.port_config.lower() != "auto":
            return self.port_config

        available = list(list_ports.comports())
        preferred: list[str] = []
        fallback: list[str] = []

        usb_keywords = ("cp210", "ch340", "ch341", "ftdi", "usb", "uart", "esp")
        for p in available:
            dev = p.device
            desc = (p.description or "").lower()
            hwid = (p.hwid or "").lower()
            if dev.startswith("/dev/ttyUSB") or dev.startswith("/dev/ttyACM"):
                preferred.append(dev)
            elif any(k in desc or k in hwid for k in usb_keywords):
                fallback.append(dev)

        if preferred:
            return sorted(preferred)[0]
        if fallback:
            return sorted(fallback)[0]
        return None

    def _add_log(self, event: str, message: str, payload: dict[str, Any] | None = None) -> None:
        entry: dict[str, Any] = {
            "ts": time.time(),
            "event": event,
            "message": message,
        }
        if payload is not None:
            entry["data"] = payload
        with self._lock:
            self._logs.append(entry)

    def _open_serial(self, port: str) -> bool:
        try:
            ser = serial.Serial(port=None, baudrate=self.baudrate, timeout=0.2, write_timeout=1.0)
            ser.port = port
            # Hindari auto-reset DTR/RTS saat Linux membuka port serial
            ser.dtr = False
            ser.rts = False
            ser.open()

            with self._lock:
                self._ser = ser
                self._active_port = port
                self._connected = True
                self._last_error = None
                self._last_tx_ts = time.time()

            self._add_log("serial", f"Terhubung ke {port} ({self.baudrate} bps)")
            return True
        except Exception as exc:  # pragma: no cover - hardware/OS dependent
            with self._lock:
                self._ser = None
                self._active_port = port
                self._connected = False
                self._last_error = str(exc)
            return False

    def _close_serial(self) -> None:
        with self._lock:
            ser = self._ser
            prev_port = self._active_port
            was_connected = self._connected
            self._ser = None
            self._connected = False
            # Batalkan semua request yang masih menunggu
            for req_id, (evt, holder) in list(self._pending.items()):
                holder["response"] = {
                    "ok": False,
                    "disconnected": True,
                    "error": "Koneksi USB Serial terputus.",
                }
                evt.set()
            self._pending.clear()

        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass
        if was_connected:
            self._add_log("serial", f"Koneksi {prev_port or ''} terputus")

    def reconnect(self, port: str | None = None) -> dict[str, Any]:
        if port is not None:
            cleaned = port.strip()
            self.port_config = cleaned if cleaned else "auto"
        self._close_serial()
        target = self._detect_port()
        if not target:
            with self._lock:
                self._last_error = "Port USB ESP32 tidak ditemukan."
            return {
                "ok": False,
                "connected": False,
                "port": None,
                "error": "Port USB ESP32 tidak ditemukan.",
            }
        ok = self._open_serial(target)
        return {
            "ok": ok,
            "connected": ok,
            "port": target,
            "error": None if ok else self._last_error,
        }

    def _run_loop(self) -> None:
        while not self._stop_event.is_set():
            with self._lock:
                ser = self._ser
                connected = self._connected

            if not connected or ser is None:
                port = self._detect_port()
                if port:
                    self._open_serial(port)
                else:
                    with self._lock:
                        self._active_port = None
                        self._last_error = "Menunggu ESP32 terhubung via USB..."
                self._stop_event.wait(self.reconnect_interval)
                continue

            try:
                raw = ser.readline()
                if raw:
                    line = raw.decode("utf-8", errors="replace").strip()
                    if line:
                        self._handle_line(line)

                # Heartbeat ping ringan agar LCD ESP32 menampilkan "Server Linux OK"
                now = time.time()
                with self._lock:
                    idle = (now - self._last_tx_ts) >= self.heartbeat_interval
                if idle:
                    self._send_raw_json({"id": "hb", "cmd": "ping", "arg": ""})
            except (serial.SerialException, OSError) as exc:
                with self._lock:
                    self._last_error = str(exc)
                self._close_serial()
                self._stop_event.wait(self.reconnect_interval)

    def _handle_line(self, line: str) -> None:
        now = time.time()
        with self._lock:
            self._last_rx_ts = now

        if not line.startswith("{"):
            self._add_log("raw", line)
            return

        try:
            data = json.loads(line)
        except json.JSONDecodeError:
            self._add_log("raw", line)
            return

        if not isinstance(data, dict):
            self._add_log("raw", line)
            return

        event = data.get("event")
        if event == "telemetry":
            with self._lock:
                self._latest_telemetry = data
                self._last_telemetry_ts = now
                self._history.append({"ts": now, "modules": data.get("modules", [])})
            return

        if event == "boot":
            self._add_log(
                "boot",
                f"ESP32 boot: {data.get('device')} v{data.get('firmware')} ({data.get('baud')} bps)",
                data,
            )
            return

        if event == "response":
            req_id = str(data.get("id", ""))
            # Jangan banjiri log dengan balasan heartbeat ping otomatis
            if req_id != "hb":
                msg = data.get("message") or data.get("error") or f"cmd={data.get('cmd')} ok={data.get('ok')}"
                self._add_log("response", str(msg), data)

            with self._lock:
                pending = self._pending.pop(req_id, None)
            if pending is not None:
                evt, holder = pending
                holder["response"] = data
                evt.set()
            return

        self._add_log("event", line, data)

    def _send_raw_json(self, payload: dict[str, Any]) -> bool:
        encoded = (json.dumps(payload, separators=(",", ":")) + "\n").encode("utf-8")
        with self._write_lock:
            with self._lock:
                ser = self._ser
                connected = self._connected
            if not connected or ser is None:
                return False
            try:
                ser.write(encoded)
                ser.flush()
                with self._lock:
                    self._last_tx_ts = time.time()
                return True
            except (serial.SerialException, OSError) as exc:
                with self._lock:
                    self._last_error = str(exc)
                self._close_serial()
                return False

    def send_command(self, cmd: str, arg: str = "", timeout: float = 5.0) -> dict[str, Any]:
        cmd_clean = cmd.strip().lower()
        arg_clean = arg.strip()
        if not cmd_clean:
            return {"ok": False, "error": "Parameter 'cmd' wajib diisi."}

        with self._lock:
            if not self._connected or self._ser is None:
                return {
                    "ok": False,
                    "disconnected": True,
                    "error": self._last_error or "ESP32 belum terhubung melalui USB Serial.",
                }
            self._req_counter += 1
            req_id = f"req-{self._req_counter}"
            evt = threading.Event()
            holder: dict[str, Any] = {}
            self._pending[req_id] = (evt, holder)

        payload = {"id": req_id, "cmd": cmd_clean, "arg": arg_clean}
        self._add_log("tx", f"-> {cmd_clean}" + (f" {arg_clean}" if arg_clean else ""), payload)

        if not self._send_raw_json(payload):
            with self._lock:
                self._pending.pop(req_id, None)
            return {
                "ok": False,
                "disconnected": True,
                "error": "Gagal mengirim perintah ke USB Serial ESP32.",
            }

        if not evt.wait(timeout=timeout):
            with self._lock:
                self._pending.pop(req_id, None)
            return {
                "ok": False,
                "timeout": True,
                "error": f"Timeout ({timeout:.1f} dtk) menunggu respons ESP32 untuk perintah '{cmd_clean}'.",
            }

        return holder.get("response", {"ok": False, "error": "Respons ESP32 kosong."})

    def get_status(self) -> dict[str, Any]:
        now = time.time()
        with self._lock:
            age_rx = round(now - self._last_rx_ts, 1) if self._last_rx_ts is not None else None
            age_tel = round(now - self._last_telemetry_ts, 1) if self._last_telemetry_ts is not None else None
            return {
                "connected": self._connected,
                "port_config": self.port_config,
                "active_port": self._active_port,
                "baudrate": self.baudrate,
                "last_error": self._last_error,
                "last_rx_sec_ago": age_rx,
                "last_telemetry_sec_ago": age_tel,
                "telemetry": self._latest_telemetry,
                "history_count": len(self._history),
            }

    def get_logs(self, limit: int = 50) -> list[dict[str, Any]]:
        safe_limit = max(1, min(limit, 120))
        with self._lock:
            items = list(self._logs)[-safe_limit:]
        return items
