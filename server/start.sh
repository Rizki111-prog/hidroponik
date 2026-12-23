#!/usr/bin/env bash
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$DIR"

if [ ! -d ".venv" ]; then
  echo "[!] Virtualenv .venv belum ada. Membuat virtualenv dan memasang dependency..."
  python3 -m venv .venv
  .venv/bin/pip install --upgrade pip
  .venv/bin/pip install -r requirements.txt
fi

HOST="${HOST:-0.0.0.0}"
PORT="${PORT:-8000}"
export SERIAL_PORT="${SERIAL_PORT:-auto}"
export SERIAL_BAUD="${SERIAL_BAUD:-115200}"

echo "Menjalankan Hidroponik Linux Web Server di http://${HOST}:${PORT} (SERIAL_PORT=${SERIAL_PORT}, BAUD=${SERIAL_BAUD})"
exec .venv/bin/uvicorn app:app --host "$HOST" --port "$PORT"
