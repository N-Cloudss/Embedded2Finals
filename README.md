# Smart Access & Security Hub (ESP32)

Smart door lock and home security hub: PIN or RFID unlock (Master/Guest roles), servo door, staged lockout, PIR master light, HOME/AWAY mode, Telegram + web dashboard, watchdog and OTA. Full design and feature list: [CLAUDE.md](CLAUDE.md).

## Repository structure

```
SmartAccessHub/                  <- repo root = Arduino sketch folder
├── SmartAccessHub.ino           <- the ONE file you open and flash
├── CLAUDE.md                    <- full design (also read by Claude Code)
├── README.md
├── .gitignore
├── data/                        <- files uploaded to LittleFS
│   ├── users.json               (users: card UID, name, role, PIN, guest hours)
│   └── web/                     (dashboard: index.html, style.css, app.js)
├── docs/
│   └── wiring.md
├── sketch.yaml                  (board settings: 16 MB flash, "8M with spiffs")
├── tools/
│   ├── upload_data.sh           (upload data/ to LittleFS from the terminal)
│   └── build_bin.sh             (build the .bin for OTA, optional test version)
└── src/                         <- Arduino compiles everything in src/ automatically
    ├── config/
    │   ├── config.h             <- ALL pins, timings, task settings
    │   └── secrets_example.h    <- copy to secrets.h (git-ignored)
    ├── core/                    <- shared infrastructure, used by every feature
    │   ├── event_bus.h/.cpp     (FreeRTOS event queue)
    │   ├── i2c_bus.h/.cpp       (shared I2C + mutex)
    │   └── tick_timer.h/.cpp    (periodic hardware timer)
    └── features/                <- one folder per feature
        ├── keypad/              Feature 1
        ├── display/             Feature 1 (OLED task)
        ├── feedback/            Feature 5 (buzzer task; RGB LED later)
        ├── security/            state machine (grows with each feature)
        ├── rfid/                Feature 2 (RC522 task)
        ├── auth/                Feature 2 (users.json: roles, PINs, guest hours)
        ├── storage/             Feature 2/4 (LittleFS + Preferences)
        ├── latch/               Feature 3 (servo = door motor, door task)
        ├── door_button/         Feature 3 (inside button, interrupt + debounce)
        ├── light/               Feature 6 (PIR task + master light fade task)
        ├── home_mode/           Feature 7 (HOME/AWAY, saved in Preferences)
        ├── access_log/          Feature 8 (access_log.csv in LittleFS, log task)
        ├── network/             Feature 8 (Wi-Fi, mDNS, NTP, web dashboard)
        ├── telegram/            Feature 8 (Telegram bot over HTTPS, alerts + commands)
        ├── watchdog/            Feature 9 (task watchdog, reset reason)
        └── ota/                 Feature 10 (firmware upload at /update, rollback)
```

### Rules
- **Only `SmartAccessHub.ino` lives in the root.** It just includes modules and calls their `*_begin()` functions.
- Each feature folder has `name.h` (public API) and `name.cpp` (internals).
- Pins and timings only in `src/config/config.h`.
- Includes use relative paths, e.g. `#include "../../core/event_bus.h"`.
- Arduino requires the sketch folder name to match the `.ino` name, so keep the root folder called `SmartAccessHub`.

## Build and flash
1. Arduino IDE -> Boards Manager -> **esp32 by Espressif** (core 2.x or 3.x).
2. Library Manager -> **Adafruit SSD1306** (installs Adafruit GFX too), **MFRC522** (by GithubCommunity), **ArduinoJson** (v7), **ESP32Servo** (v6).
3. Open `SmartAccessHub.ino`, board **ESP32S3 Dev Module**, **Tools > Flash Size: 16MB (128Mb)**,
   **Tools > Partition Scheme: 8M with spiffs (3MB APP/1.5MB SPIFFS)** (2 x 3.2 MB app slots for OTA,
   1.5 MB LittleFS; the sketch no longer fits the 4 MB default). Upload through the **UART (CH343) USB port** with **USB CDC On Boot: Disabled** (GPIO 20, the native USB D+, drives the buzzer).
4. Copy `src/config/secrets_example.h` to `src/config/secrets.h` and fill in Wi-Fi, the dashboard login
   (`WEB_USER`, `WEB_PASSWORD`), the firmware update password (`OTA_PASSWORD`) and the Telegram bot (`TELEGRAM_BOT_TOKEN`, `TELEGRAM_CHAT_ID`, see docs/wiring.md). The build stops with a clear `#error` if something is missing.
5. Upload `data/` to LittleFS (below).
6. Serial Monitor at **115200**. Dashboard: `http://smartaccess.local` (or the IP printed on Serial / shown on the OLED).

## Firmware update over Wi-Fi (OTA)
After the first USB flash, new firmware can be installed from the browser:
1. Bump `FIRMWARE_VERSION` in `src/config/config.h`.
2. `tools/build_bin.sh` -> `build/esp32.esp32.esp32s3/SmartAccessHub.ino.bin`
   (Arduino IDE: **Sketch > Export Compiled Binary**). Use this file, not `*.merged.bin`.
3. Dashboard -> **Firmware update (OTA)** -> choose the file, type `OTA_PASSWORD`, upload.
The new firmware goes into the second app slot and is kept only after it runs 30 s;
a failed upload or a crash at start leaves the old firmware running. Details in docs/wiring.md.
OTA updates the program only: `data/` (users.json, dashboard) still goes over USB.

## Uploading data/ (users.json + web/) to LittleFS
The sketch upload does **not** touch LittleFS. After changing `data/users.json` or anything in `data/web/`:

**Option A: terminal script (no plugin needed)**
```
tools/upload_data.sh               # this project: "8M with spiffs" (LittleFS at 0x670000)
tools/upload_data.sh default       # only if a sketch was flashed with "Default 4MB with spiffs"
```
It builds a LittleFS image from `data/` with the core's `mklittlefs` and writes it with `esptool`
at the offset of the `spiffs` partition. The scheme must match the one used for the sketch.

**Option B: Arduino IDE plugin**
1. Install the **arduino-littlefs-upload** plugin once (Arduino IDE 2: put the `.vsix` in `~/.arduinoIDE/plugins/`, restart).
2. Close the Serial Monitor (it holds the port).
3. Ctrl/Cmd+Shift+P -> **Upload LittleFS to Pico/ESP8266/ESP32**. The whole `data/` folder becomes one image.
4. The board restarts and reads the new files.

**Warning:** the image replaces the *entire* LittleFS, so `access_log.csv` on the board is erased.
Download it first from the dashboard (**download CSV**, `/log.csv`) if you need it.
Block state and HOME/AWAY are in Preferences (NVS), so they survive a data upload.

## Current status
- [x] Feature 1: PIN unlock (keypad + OLED). Test steps in [docs/wiring.md](docs/wiring.md).
- [x] Feature 2: RFID with Master/Guest roles + users.json
- [x] Feature 3: Servo door (automatic door motor) + door button
- [x] Feature 4: Staged lockout
- [ ] Feature 5: Buzzer feedback (code done, hardware test pending)
- [x] Feature 6: PIR master light
- [x] Feature 7: HOME/AWAY mode
- [x] Feature 8: Wi-Fi (mDNS, NTP clock, access log, web dashboard) + Telegram bot
- [x] Feature 9: Task watchdog (10 s) + Telegram `/hang` demo
- [x] Feature 10: OTA firmware update at `/update` (password, progress, rollback)
- [ ] Feature 11: (optional) Bluetooth admin console
- [ ] Feature 12: RGB LED status (moved to the end)
