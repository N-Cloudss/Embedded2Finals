#!/bin/bash
# Build the firmware file for an OTA update (Feature 10, module M8).
#   tools/build_bin.sh            -> version from config.h
#   tools/build_bin.sh 1.0.1      -> test build that reports version 1.0.1
# Output: build/esp32.esp32.esp32s3/SmartAccessHub.ino.bin  (upload THIS file at /update;
# not *.merged.bin / bootloader / partitions: those are for USB flashing only)
set -e
cd "$(dirname "$0")/.."
CLI="${ARDUINO_CLI:-$(command -v arduino-cli || echo "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")}"
[ -x "$CLI" ] || { echo "arduino-cli not found (set ARDUINO_CLI=/path/to/arduino-cli)"; exit 1; }

EXTRA=()
if [ -n "$1" ]; then
  [[ "$1" =~ ^[0-9A-Za-z.\-]+$ ]] || { echo "version may only contain letters, digits, . and -"; exit 1; }
  EXTRA=(--build-property "compiler.cpp.extra_flags=-DFIRMWARE_VERSION=\"$1\"")
  echo "Building test version $1 (config.h is not changed)"
fi

# sketch.yaml pins the board: ESP32S3, Flash 16MB, "8M with spiffs" (two OTA app slots)
"$CLI" compile --export-binaries "${EXTRA[@]}" .
BIN=build/esp32.esp32.esp32s3/SmartAccessHub.ino.bin
ls -l "$BIN"
echo "Upload this at http://smartaccess.local/update : $(pwd)/$BIN"
