# Smart Access & Security Hub (ESP32-S3)

A smart door lock built on an ESP32-S3 for the Embedded Systems course. A door opens with an RFID card
or a keypad PIN (master and guest roles); a servo acts as the automatic door motor and an OLED shows
every state. The system blocks itself after repeated failures, knows when the house is empty (AWAY),
switches a motion light, and can be watched and controlled from a phone through a web dashboard and a
Telegram bot, with a task watchdog and over-the-air updates keeping it running.

## Main features
1. **PIN unlock** with a 4x4 keypad (PCF8574) and OLED feedback
2. **RFID unlock with roles**: master (any time) and guest (within its hours), users in `users.json`
3. **Servo door motor** + inside door button, 60 s auto-close
4. **Staged lockout**: retry, 10 s cooldown, then BLOCKED (survives a reboot)
5. **Buzzer + RGB status LED** (PWM): tones and colours for every state
6. **Master light** switched by a PIR motion sensor with smooth fades
7. **HOME / AWAY mode**: master card only, motion and guest alerts while AWAY
8. **Wi-Fi**: NTP clock, access log (CSV), web dashboard and Telegram bot
9. **Task watchdog**: reboots when a task hangs; Telegram `/hang` demo
10. **OTA update** at `/update` with password and automatic rollback

## Course modules
| Code | Module | Feature | Code (search `[M1 ...]` .. `[M8 ...]` tags) |
|---|---|---|---|
| M1 | External interfacing | keypad (I2C), RFID (SPI), PIR, door button (interrupt), OLED, timer interrupt | `src/core/i2c_bus`, `src/core/tick_timer`, `keypad/`, `rfid/`, `door_button/`, `light/`, `display/` |
| M2 | Watchdog | 9 | `watchdog/`, `watchdog_feed()` in every watched task |
| M3 | Multitasking | 12 FreeRTOS tasks, event queue, mutexes | `src/core/event_bus`, `security/`, every `*_begin()` |
| M4 | Webserver / external API | 8: dashboard + REST API, Telegram Bot API (HTTPS), NTP | `network/`, `telegram/`, `ota/` |
| M5 | Nonvolatile storage | 2, 4, 7, 8, 10: LittleFS (users, log, dashboard), Preferences (block, mode, PIR, firmware version) | `storage/`, `auth/`, `access_log/`, `home_mode/` |
| M6 | PWM | 3, 5, 6: servo, buzzer tones, RGB colours, light fade | `latch/`, `feedback/`, `light/` |
| M7 | Wi-Fi + mobile interaction | 8: phone dashboard and Telegram commands | `network/`, `telegram/`, `data/web/` |
| M8 | OTA | 10 | `ota/`, `tools/build_bin.sh` |
| M9 | Flutter app | **not used** (the phone uses the web dashboard and Telegram) | - |

## Architecture
Every input becomes an event on one FreeRTOS queue; only the security task decides. Output modules run
in their own tasks, so a slow network request, a melody or a servo sweep never delays the lock.

```mermaid
flowchart LR
  subgraph Inputs
    K[Keypad task<br/>PCF8574 I2C]
    R[RFID task<br/>RC522 SPI]
    B[Door button<br/>ISR + task]
    P[PIR task]
    T[Timer ISR<br/>100 ms tick]
    D[Door task<br/>servo reached 0 deg]
    N[Network task<br/>dashboard + OTA]
    G[Telegram task]
  end
  Q[(Event bus<br/>FreeRTOS queue)]
  S{{Security task<br/>state machines}}
  subgraph Outputs
    O[Display task<br/>OLED]
    L[Door task<br/>servo]
    F[Feedback task<br/>buzzer + RGB]
    M[Light task<br/>white LED]
    A[Log task<br/>access_log.csv]
    TG[Telegram queue<br/>alerts]
  end
  K & R & B & P & T & D & N & G --> Q --> S
  S --> O & L & F & M & A & TG
```

```mermaid
stateDiagram-v2
  direction LR
  state "Door" as Door {
    LOCKED --> OPEN: valid card / PIN, button, web, Telegram
    OPEN --> CLOSING: button, auto-close, web, Telegram
    CLOSING --> OPEN: button (re-open)
    CLOSING --> LOCKED: servo at 0 deg
  }
  state "Security" as Sec {
    NORMAL --> NORMAL: 1st failure (retry)
    NORMAL --> COOLDOWN: 2nd failure
    COOLDOWN --> NORMAL: after 10 s
    NORMAL --> BLOCKED: 3rd failure
    BLOCKED --> NORMAL: master card / dashboard unblock
  }
  state "Mode" as Mode {
    HOME --> AWAY: A + master card, web, Telegram
    AWAY --> HOME: master unlock, web, Telegram
  }
```

## Hardware
| Component | ESP32-S3 pins |
|---|---|
| ESP32-S3 DevKit (16 MB flash, 8 MB PSRAM) | - |
| OLED SSD1306 128x64 (I2C 0x3C) | SDA 18, SCL 8 |
| PCF8574 I2C expander (0x20) + 4x4 membrane keypad | SDA 18, SCL 8 (shared), INT 47 optional |
| RC522 RFID reader + master and guest cards (SPI, 3.3 V) | SS 1, SCK 2, MOSI 42, MISO 41, RST 40 |
| SG90 servo (door motor, 5 V from the MB102) + 1000 uF capacitor | GPIO 4 |
| Push button (inside door) | GPIO 21 |
| HC-SR501 PIR (5 V from the MB102) | GPIO 17 |
| White LED + 220 ohm (master light) | GPIO 16 |
| RGB LED common cathode + 3 x 220 ohm | R 5, G 6, B 7 |
| Passive buzzer | GPIO 20 |
| MB102 breadboard power supply (5 V rail, GND tied to the ESP32) | - |

Full wiring with every pin of every part: [docs/wiring.md](docs/wiring.md).

## Repository structure
```
SmartAccessHub.ino          includes the modules and starts them (setup only)
sketch.yaml                 board settings for arduino-cli (ESP32-S3, 16MB, "8M with spiffs")
src/config/config.h         all pins, timings, task settings, DEMO_MODE, FIRMWARE_VERSION
src/config/secrets_example.h  template for secrets.h (Wi-Fi, dashboard, OTA, Telegram)
src/core/                   event_bus (queue), i2c_bus (mutex), tick_timer (interrupt)
src/features/
  keypad/  display/         Feature 1
  rfid/  auth/  storage/    Feature 2 (+ storage for 4, 7, 8, 10)
  latch/  door_button/      Feature 3 (servo door motor, inside button)
  security/                 state machines: Features 1-7 decisions, remote commands
  feedback/                 Feature 5 (buzzer + RGB LED)
  light/                    Feature 6 (PIR + master light)
  home_mode/                Feature 7
  access_log/  network/  telegram/   Feature 8
  watchdog/                 Feature 9
  ota/                      Feature 10
data/users.json             EXAMPLE users (fake UIDs); real ones go in data/users.local.json
data/web/                   dashboard (index.html, style.css, app.js)
docs/wiring.md              final wiring table
docs/test_checklist.md      test steps for every feature
tools/upload_fs.sh          upload data/ to LittleFS
tools/build_bin.sh          build the .bin for an OTA update
```

## Setup on a Mac
1. **arduino-cli**: `brew install arduino-cli` (or use the one inside the Arduino IDE 2 app:
   `/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli`).
2. **ESP32 core** (tested with 3.3.12; 2.x also compiles):
   ```sh
   arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
   arduino-cli core update-index
   arduino-cli core install esp32:esp32
   ```
3. **Libraries**:
   ```sh
   arduino-cli lib install "Adafruit SSD1306" "Adafruit GFX Library" MFRC522 ArduinoJson ESP32Servo
   ```
4. **Board / partitions**: `sketch.yaml` already selects `esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=default_8MB`
   (two 3.2 MB app slots for OTA + 1.5 MB LittleFS). In the Arduino IDE choose **ESP32S3 Dev Module**,
   **Flash Size 16MB**, **Partition Scheme "8M with spiffs"**, **USB CDC On Boot: Disabled**.
5. **Secrets**: `cp src/config/secrets_example.h src/config/secrets.h` and fill in Wi-Fi (2.4 GHz),
   `WEB_USER` / `WEB_PASSWORD`, `OTA_PASSWORD`, `TELEGRAM_BOT_TOKEN`, `TELEGRAM_CHAT_ID`.
   `secrets.h` is git-ignored. The build stops with a clear `#error` if something is missing.
6. **Upload the sketch** through the board's UART (CH343) USB port:
   ```sh
   arduino-cli compile --upload -p /dev/cu.usbmodem* .
   ```
7. **Users**: copy `data/users.json` to `data/users.local.json` (git-ignored) and put your real card UIDs
   and PINs there. Tap an unknown card to see its UID on the OLED.
8. **Upload LittleFS** (users + dashboard; close the Serial Monitor first):
   ```sh
   tools/upload_fs.sh
   ```
   It uploads `data/users.local.json` as `/users.json` when it exists. This replaces the whole LittleFS,
   so the access log on the board is erased. Serial then shows `[AUTH] users loaded from LittleFS`.
9. **Telegram bot**: in Telegram open **@BotFather** -> `/newbot` -> copy the token. Open your bot and press
   **Start**, send it any message, then open `https://api.telegram.org/bot<TOKEN>/getUpdates` and copy
   `"chat":{"id":...}` as `TELEGRAM_CHAT_ID`. Upload the sketch again (secrets are compiled in).

## Usage
**Keypad**: digits = PIN, `#` = submit, `*` = delete (on an empty PIN: cancel), `A` = set AWAY (then tap the
master card within 10 s).

**Cards**: master card opens at any time, unblocks a BLOCKED system and ends AWAY. Guest card opens only
within its hours and never while BLOCKED. An unknown card shows its UID (to enrol it).

**Door button** (inside): open door -> closes; closed door -> opens (exit, also while BLOCKED for safety);
closing door -> re-opens.

**Dashboard**: `http://smartaccess.local` (or the IP shown on the OLED), login from `secrets.h`. Shows
door, mode, security, light, clock, firmware and the newest 20 log entries; buttons Open, Close, Set AWAY,
Set HOME, Unblock, PIR on/off; **download CSV** for the whole log.

**Telegram**: `/status`, `/log`, `/open` (asks to confirm), `/close`, `/away`, `/home`, `/menu`, `/hang`
(watchdog demo). Inline buttons under every message. Only `TELEGRAM_CHAT_ID` is obeyed.

**OTA update**: `tools/build_bin.sh` -> dashboard **Firmware update (OTA)** -> choose
`build/esp32.esp32.esp32s3/SmartAccessHub.ino.bin`, enter `OTA_PASSWORD`, upload. A failed upload keeps
the old firmware; a new firmware that crashes within 30 s is rolled back automatically.

**Demo timing**: `DEMO_MODE = true` in `config.h` shortens the auto-close to 15 s, the master light to 10 s
and the PIR warm-up to 10 s.

## Demo guide (~5 minutes)
1. **Boot** (30 s): OLED boot screen with the version, RGB self-test, tones; phone gets "System online".
2. **Access** (1 min): master card -> OPEN (green), button -> CLOSING (blue) -> LOCKED (red). Guest PIN -> OPEN.
   Unknown card -> UID shown.
3. **Lockout** (1 min): three wrong PINs -> retry, cooldown, BLOCKED (blinking red, Telegram alert).
   Press RST -> still BLOCKED. Master card unblocks.
4. **AWAY + light** (1 min): `A` + master card -> AWAY. Wave at the PIR -> light fades on, Telegram motion
   alert. Tap **Set HOME** in Telegram.
5. **Phone control** (1 min): dashboard Open/Close; Telegram `/open` -> **Yes, open**; `/log`.
6. **Reliability** (30 s): Telegram `/hang` -> board reboots by itself ~10 s later and comes back with the
   same block/mode state. Optionally show an OTA upload (version changes on the boot screen).

Step-by-step checks: [docs/test_checklist.md](docs/test_checklist.md).

## Limitations and future work
- The servo stands for an automatic door motor; there is **no obstacle sensor** (IR beam), so the door can
  close on someone. Only the inside button reverses it.
- **No Flutter app** (M9): the phone uses the web dashboard and Telegram.
- Single-factor access (card **or** PIN); no card + PIN two-factor mode.
- Users are edited in `users.local.json` and uploaded over USB; there is no enrolment screen yet
  (planned: optional Bluetooth admin console, Feature 11).
- The dashboard uses HTTP basic auth over plain HTTP: fine on a home network, not for the internet.
- The partial failure count (1-2 wrong PINs) is kept in RAM only; the BLOCKED state itself is saved.
- Breadboard build, USB powered: no battery backup and no enclosure.
