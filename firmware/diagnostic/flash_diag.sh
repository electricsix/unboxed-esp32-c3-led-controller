#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

MONITOR=0
PORT=""
for arg in "$@"; do
  case "$arg" in
    --monitor|-m) MONITOR=1 ;;
    /dev/*) PORT="$arg" ;;
    *) echo "Usage: $0 [--monitor|-m] [/dev/cu.usbmodem...]"; exit 2 ;;
  esac
done

cleanup() {
  pkill -P $$ 2>/dev/null || true
}
trap cleanup EXIT INT TERM

if [[ -z "$PORT" ]]; then
  shopt -s nullglob
  ports=(/dev/cu.usbmodem*)
  shopt -u nullglob
  if (( ${#ports[@]} == 0 )); then
    echo "[ERROR] No ESP32-C3 USB CDC port found (/dev/cu.usbmodem*)."
    echo "Plug the board into USB-C. If blank silicon hasn't enumerated, hold BOOT (SW1), tap RST (SW2), then release BOOT."
    exit 1
  fi
  PORT="${ports[0]}"
fi

echo "[INFO] Target port: $PORT"
uvx platformio run -t upload --upload-port "$PORT"

if (( MONITOR == 1 )); then
  echo "[INFO] Opening 115200 serial monitor on $PORT (Ctrl+C to exit)..."
  sleep 1.2
  uvx platformio device monitor -p "$PORT" -b 115200
fi
