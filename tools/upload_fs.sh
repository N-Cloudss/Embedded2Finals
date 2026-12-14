#!/bin/bash
# Upload data/ (users.json + web/) to the ESP32-S3's LittleFS partition.
# If data/users.local.json exists (your real cards/PINs, git-ignored), it is
# uploaded as /users.json instead of the example data/users.json.
#
#   tools/upload_fs.sh [partition-scheme] [port]
#     partition-scheme : must match the scheme the SKETCH was flashed with
#                        (Arduino IDE: Tools > Partition Scheme). Default: default_8MB
#                        default_8MB  = "8M with spiffs (3MB APP/1.5MB SPIFFS)"  <- this project
#                        default      = "Default 4MB with spiffs"
#     port             : default = first /dev/cu.usbmodem* / cu.wchusbserial*
#
# WARNING: replaces the WHOLE LittleFS, so access_log.csv on the board is erased.
# Close the Arduino Serial Monitor first (it holds the port).
set -euo pipefail

SCHEME="${1:-default_8MB}"
PORT="${2:-}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ESP32="$HOME/Library/Arduino15/packages/esp32"

CORE_DIR="$(ls -d "$ESP32"/hardware/esp32/* | sort -V | tail -1)"
CSV="$CORE_DIR/tools/partitions/$SCHEME.csv"
MKLITTLEFS="$(ls "$ESP32"/tools/mklittlefs/*/mklittlefs | sort -V | tail -1)"
ESPTOOL="$(ls "$ESP32"/tools/esptool_py/*/esptool | sort -V | tail -1)"

[ -f "$CSV" ] || { echo "Unknown partition scheme '$SCHEME' ($CSV not found)"; exit 1; }

# LittleFS uses the partition named "spiffs" (subtype spiffs)
LINE="$(grep -E '^[[:space:]]*spiffs[[:space:]]*,' "$CSV" | head -1)"
[ -n "$LINE" ] || { echo "Scheme '$SCHEME' has no spiffs/LittleFS partition"; exit 1; }
OFFSET="$(echo "$LINE" | cut -d, -f4 | tr -d ' ')"
SIZE="$(echo "$LINE" | cut -d, -f5 | tr -d ' ')"

if [ -z "$PORT" ]; then
  PORT="$(ls /dev/cu.usbmodem* /dev/cu.wchusbserial* 2>/dev/null | head -1 || true)"
fi
[ -n "$PORT" ] || { echo "No board found. Plug in the UART (CH343) USB port."; exit 1; }
if lsof "$PORT" >/dev/null 2>&1; then
  echo "$PORT is busy: close the Arduino Serial Monitor and try again."; exit 1
fi

IMG="$(mktemp -t littlefs).bin"
STAGE="$(mktemp -d -t littlefs_data)"
trap 'rm -rf "$IMG" "$STAGE"' EXIT

# Stage data/: the private users file replaces the example, and is never uploaded twice
cp -R "$ROOT/data/." "$STAGE/"
rm -f "$STAGE/users.local.json"
if [ -f "$ROOT/data/users.local.json" ]; then
  cp "$ROOT/data/users.local.json" "$STAGE/users.json"
  echo "Using data/users.local.json as /users.json (real users)"
else
  echo "Using the EXAMPLE data/users.json (fake UIDs). Put real users in data/users.local.json"
fi

echo "Scheme $SCHEME: LittleFS at $OFFSET, size $SIZE"
echo "Files:"; (cd "$STAGE" && find . -type f | sed 's|^\./|  |')
"$MKLITTLEFS" -c "$STAGE" -p 256 -b 4096 -s "$((SIZE))" "$IMG" >/dev/null
"$ESPTOOL" --chip esp32s3 --port "$PORT" --baud 921600 write-flash "$OFFSET" "$IMG"
echo "Done. The board resets; Serial should print: [AUTH] users loaded from LittleFS: N users"
