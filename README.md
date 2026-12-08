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
│   └── users.json               (users: card UID, name, role, PIN, guest hours)
├── docs/
│   └── wiring.md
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
        └── light/               Feature 6 (PIR task + master light fade task)
```

Folders added by later features: `network/` (Wi-Fi, Telegram, dashboard, NTP), `watchdog/`, `ota/`.

### Rules
- **Only `SmartAccessHub.ino` lives in the root.** It just includes modules and calls their `*_begin()` functions.
- Each feature folder has `name.h` (public API) and `name.cpp` (internals).
- Pins and timings only in `src/config/config.h`.
- Includes use relative paths, e.g. `#include "../../core/event_bus.h"`.
- Arduino requires the sketch folder name to match the `.ino` name, so keep the root folder called `SmartAccessHub`.

## Build and flash
1. Arduino IDE -> Boards Manager -> **esp32 by Espressif** (core 2.x or 3.x).
2. Library Manager -> **Adafruit SSD1306** (installs Adafruit GFX too), **MFRC522** (by GithubCommunity), **ArduinoJson** (v7), **ESP32Servo** (v6).
3. Open `SmartAccessHub.ino`, board **ESP32S3 Dev Module**, upload through the **UART (CH343) USB port** with **USB CDC On Boot: Disabled** (GPIO 20, the native USB D+, drives the buzzer).
4. Upload `data/` to LittleFS (see [docs/wiring.md](docs/wiring.md), Feature 2).
5. Serial Monitor at **115200**.

## Current status
- [x] Feature 1: PIN unlock (keypad + OLED). Test steps in [docs/wiring.md](docs/wiring.md).
- [x] Feature 2: RFID with Master/Guest roles + users.json
- [x] Feature 3: Servo door (automatic door motor) + door button
- [x] Feature 4: Staged lockout
- [ ] Feature 5: Buzzer feedback (code done, hardware test pending)
- [x] Feature 6: PIR master light
- [ ] Feature 7: HOME/AWAY mode
- [ ] Feature 8: Wi-Fi (Telegram, dashboard, NTP, log)
- [ ] Feature 9: Watchdog
- [ ] Feature 10: OTA
- [ ] Feature 11: (optional) Bluetooth admin console
- [ ] Feature 12: RGB LED status (moved to the end)
