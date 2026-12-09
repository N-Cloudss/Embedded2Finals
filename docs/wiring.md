# Wiring and test steps

Board: **ESP32-S3 DevKit** (Arduino board "ESP32S3 Dev Module", Flash Size 16MB, Partition Scheme "8M with spiffs").

## Full pin map

| Part | ESP32-S3 pins | Status |
|---|---|---|
| I2C bus (OLED 0x3C + PCF8574 0x20), 100 kHz | SDA 18, SCL 8 | wired (Feature 1) |
| PCF8574 INT (optional, see `KEYPAD_USE_INT`) | GPIO 47 | not used: keypad is polled |
| RC522 RFID (SPI, **3.3 V only**) | SS 1, SCK 2, MOSI 42, MISO 41, RST 40 | wired (Feature 2) |
| Passive buzzer | GPIO 20 (native USB D+, see note) | wired (Feature 5, buzzer part) |
| Servo SG90 (power from MB102 5 V, see Feature 3) | GPIO 4 | wired (Feature 3) |
| Door button (INPUT_PULLUP, other side to GND) | GPIO 21 | wired (Feature 3) |
| Master light white LED (220 ohm) | GPIO 16 | wired (Feature 6) |
| PIR HC-SR501 (VCC from MB102 5 V, OUT) | GPIO 17 | wired (Feature 6) |
| RGB LED (common cathode, 220 ohm each) | R 6, G 7, B 15 | planned (Feature 12, last) |
| Free | 5, 9, 10, 11, 12, 13, 14, 38, 39 | |

Every part shares a common GND with the ESP32.

**Buzzer on GPIO 20:** that is the native USB D+ line, so flash and use the Serial Monitor
through the **UART (CH343) USB port** with **USB CDC On Boot: Disabled**.

**S3 pins to avoid:** 0, 3, 45, 46 (strapping, affect boot); 19-20 (native USB, except the buzzer on 20);
26-37 (SPI flash / octal PSRAM); 43-44 (UART0 = Serial monitor); 48 (onboard RGB LED,
38 on some DevKit revisions).


## Feature 1: Keypad + OLED

| From | To |
|---|---|
| OLED VCC / GND | 3.3 V / GND |
| OLED SDA / SCL | GPIO 18 / GPIO 8 |
| PCF8574 VCC / GND | **3.3 V** / GND (keeps INT safe for the ESP32) |
| PCF8574 SDA / SCL | GPIO 18 / GPIO 8 (shared with OLED) |
| PCF8574 INT (optional) | GPIO 47, only if your module has INT; then set `KEYPAD_USE_INT = true` in config.h. Without it the keypad is polled. |
| PCF8574 A0, A1, A2 | GND (address 0x20) |
| Keypad pins 1-8 (left to right) | PCF8574 P0-P7 |

### Test
1. Serial shows `[I2C] devices found: 0x20 0x3C` and `[KEYPAD] ready (polling)`.
   Each key press prints `[KEYPAD] 'x'` once.
2. OLED: boot screen, then **LOCKED** / "Tap card or type PIN".
3. Type your master PIN + `#` -> **OPEN**, servo swings to 90 deg and stays open (Feature 3).
4. Wrong PIN -> **WRONG PIN** (see Feature 4 for the lockout steps).
5. Type one digit and keep typing slowly: entry stays open, but exactly 60 s after the
   FIRST digit it returns to LOCKED (later digits do not extend it). Serial: `PIN entry expired`.
6. `*` deletes a digit; `*` on an empty PIN cancels.

## Feature 2: RFID with roles

| RC522 pin | ESP32-S3 |
|---|---|
| 3.3V | 3.3 V (**never 5 V**) |
| GND | GND |
| SDA (= SS / chip select) | GPIO 1 |
| SCK | GPIO 2 |
| MOSI | GPIO 42 |
| MISO | GPIO 41 |
| RST | GPIO 40 |
| IRQ | not connected (the reader is polled) |

### Upload users.json (once, and after every change to data/)
- Terminal: close the Serial Monitor, run `tools/upload_data.sh` (see README; default scheme `default_8MB`).
  Or the Arduino IDE 2 "arduino-littlefs-upload" plugin: Ctrl/Cmd+Shift+P -> **Upload LittleFS to Pico/ESP8266/ESP32**.
- Check on Serial at boot: `[AUTH] users loaded from LittleFS: 2 users (/users.json)`.
- Without the file the system still runs with built-in **demo** users (fake UIDs, PINs 1234 / 5678):
  Serial prints a `!! WARNING: users.json NOT loaded` banner, the OLED shows **NO USERS FILE** for 5 s
  and the idle screen reads `! DEMO USERS: no file`. Your real cards do not work in that mode.
- Boot also lists the partition table (`[STORAGE] spiffs 0x290000 ...`): LittleFS lives in `spiffs`.

### Enrol your own cards
1. Tap a new card: OLED shows **UNKNOWN CARD** + `UID xxxxxxxx`, Serial prints
   `[SEC] unknown card UID: xxxxxxxx`. (This counts as one failure; a valid card/PIN resets it.)
2. Put that UID into `data/users.json` (one master, one guest) and upload the data again.
3. Press RST. Serial lists every user: `[AUTH] user Owner master uid=...`.

### Test
1. Serial: `[RFID] RC522 ready (version 0x92)` (0x91/0x88/0xB2 are fine too).
   `[ERR] RC522 not answering` = check wiring and 3.3 V.
2. Master card -> **OPEN**, "Welcome, Owner", success tone. Press the door button to close.
3. Guest card -> **OPEN**, "Welcome, Guest". Serial also prints
   `time unknown, guest schedule not checked` (no NTP clock until Feature 8).
4. Master PIN `1234 #` and guest PIN `5678 #` -> **OPEN** with the owner's name.
5. Hold a card on the reader -> only one beep / one access (repeat filter 1.5 s).
6. Unknown card -> **UNKNOWN CARD** + UID, fail tone.

## Feature 3: Servo door + door button

**Concept:** the servo is an **automatic door motor**, not a latch. Its angle is the
door position, so no door sensor is needed: **0 deg = door shut and locked**, 90 deg = open.
The system only shows LOCKED after the servo has actually reached 0 deg.

**Limitation:** there is no obstacle sensor (IR beam) yet, so the door can close on
someone. The only protection is the button: pressing it while CLOSING re-opens the door.

| From | To |
|---|---|
| Servo red (VCC) | **MB102 5 V rail** (never the ESP32 3.3 V / 5 V pin: the servo's current spikes reset the ESP32) |
| Servo brown (GND) | MB102 GND rail |
| Servo orange (signal) | GPIO 4 |
| 1000 uF electrolytic capacitor | across MB102 5 V and GND, close to the servo; **stripe (-) to GND** |
| MB102 GND | **ESP32 GND** (mandatory: the signal needs a common ground) |
| Door button leg 1 | GPIO 21 |
| Door button leg 2 | GND (internal pull-up, no resistor needed) |

GPIO 18 is not used for the button: it is the I2C SDA line of the OLED and keypad.

### Test
1. Boot: servo moves to 0 deg, Serial `[DOOR] servo on GPIO 4, closed` and
   `[BUTTON] ready on GPIO 21`. OLED **LOCKED**.
2. Valid card or PIN -> servo sweeps quickly to 90 deg, OLED **OPEN** "Welcome, ...".
   It stays open (no automatic relock after 5 s).
3. Press the button -> OLED **CLOSING...**, servo sweeps slowly (~1.5 s) to 0 deg,
   then **LOCKED** (Serial `[DOOR] closed and locked`).
4. Door locked, press the button -> **OPEN** "Exit (button)" without a PIN.
5. Press the button during CLOSING -> door turns around and re-opens ("Re-opened").
6. Leave the door open: after 50 s the OLED shows "Auto-close in 10s" counting down;
   at 0 it closes by itself (Serial `door open 60 s: auto-close`).
7. While BLOCKED, press the button -> door opens ("System still BLOCKED"), Serial
   `WARNING: exit button used while BLOCKED`. After it closes, the OLED shows BLOCKED again.
8. Keys and cards do nothing while the door is OPEN or CLOSING.
9. Buzzer tones while the servo moves must not make it twitch.
10. Servo jitters or the ESP32 resets when it moves: check the MB102 5 V supply,
    the 1000 uF capacitor and the common GND.

## Feature 4: Staged lockout

Failures = wrong PIN or unknown card. Any successful access resets the count.

### Test
1. Wrong PIN once -> **WRONG PIN**, "2 tries left". Type a digit at once: entry starts
   again immediately (retry allowed).
2. Wrong PIN again -> **COOLDOWN** screen "Wait 10s - 1 try left", counting down.
   Keys and cards are ignored until it ends.
3. Wrong PIN a third time -> **BLOCKED**, long warning tone,
   Serial `[SEC] ALERT: system BLOCKED`.
4. While BLOCKED: keypad does nothing (Serial `keypad disabled while BLOCKED`);
   guest card -> **MASTER ONLY**, back to BLOCKED; unknown card -> UID shown, back to BLOCKED.
5. Press RST while BLOCKED -> boots straight back into **BLOCKED**
   (Serial `BLOCKED state restored from flash`).
6. Master card -> **OPEN** "Unblocked: Owner", Serial `system unblocked by master card`.
7. After unblocking, a single wrong PIN shows "2 tries left" again (counter reset).
8. Mix: wrong PIN, then valid card -> counter resets; next wrong PIN shows "2 tries left".

## Feature 6: Master light (PIR)

| From | To |
|---|---|
| PIR VCC | **MB102 5 V rail** (the HC-SR501 needs 4.5-20 V) |
| PIR GND | MB102 GND (tied to ESP32 GND) |
| PIR OUT | GPIO 17 (OUT is 3.3 V logic even on a 5 V supply: safe for the ESP32) |
| White LED | GPIO 16 -> 220 ohm -> LED anode (long leg); cathode (short leg) -> GND |

### HC-SR501 settings (lens removed to see them)
| Part | Setting | Why |
|---|---|---|
| Trigger jumper | **H** (repeat trigger) | OUT stays HIGH as long as there is motion; the firmware's 30 s count starts when OUT goes LOW |
| Time pot (Tx) | **fully counter-clockwise** (minimum, ~3 s) | the firmware owns the 30 s timer; a long sensor delay would add to it |
| Sensitivity pot (Sx) | middle to start | clockwise = longer range (up to ~7 m) |

### Test
1. Boot: Serial `[PIR] warming up (30 s), motion ignored`. Waving in the first 30 s does nothing.
2. After `[PIR] ready`: wave -> Serial `[PIR] motion`, LED fades on in ~0.5 s,
   idle OLED shows a filled bulb + **ON**.
3. Keep moving: the LED stays on (OUT stays HIGH, the 30 s do not start).
4. Stand still / leave: `[PIR] motion stopped` (~3 s later, sensor delay), then 30 s
   later `no motion for 30 s, fading out`; LED fades off in ~2 s, OLED **OFF**.
5. Move again during the 30 s or during the fade-out -> light goes back to full, timer restarts.
6. Works the same while the door is OPEN and while the system is BLOCKED.
7. Play a buzzer tone (press a key) while the LED is half-faded: brightness must not jump.
8. LED never turns on: check its polarity; it is always on: check the time pot / jumper.

## Feature 7: HOME / AWAY mode

No new wiring: uses the keypad (`A`), the RC522, the PIR and the OLED.

- HOME = someone is home, AWAY = master and guest both left. Saved in Preferences (`away`).
- Set AWAY: on the LOCKED screen press `A`, then within 10 s tap the **master card**.
  Card only: a PIN is not accepted. Guest cards are refused; unknown cards count as lockout failures.
- Back to HOME: the master opens the door (card or PIN, also the master card that unblocks).
- A guest opening the door during AWAY does not change the mode.
- Code for Feature 8: `homeMode_setAway(source)` / `homeMode_setHome(source)` in `src/features/home_mode/`.

### Test
1. Idle OLED bottom line: `HOME   A = set AWAY`.
2. Press `A` -> "SET AWAY / Tap master card / (card only, no PIN)".
   Tap the master card -> success tone, "AWAY MODE", Serial `[MODE] AWAY (by keypad + master)`.
   Idle now shows an inverted **AWAY** box + `master = HOME`.
3. Press `A` again while AWAY -> "ALREADY AWAY".
4. Reboot (RST): Serial `[MODE] restored: AWAY`, OLED still AWAY.
5. Master unlocks (card or PIN) -> door opens with "Welcome home", Serial `[MODE] HOME (by master unlock)`.
   Close the door: idle shows HOME.
6. Press `A`, then type digits / `#`: nothing happens (PIN not accepted); tap the master card -> AWAY.
7. Guest card while AWAY -> door opens, OPEN screen "Mode stays AWAY",
   Serial `Guest entered while AWAY: Guest`. After closing, idle still shows AWAY.
8. Press `A`, tap the guest card -> "MASTER ONLY", mode unchanged, not a failure.
9. Press `A`, tap an unknown card -> "UNKNOWN CARD / 2 tries left" (counts toward the lockout).
10. Press `A` and wait 10 s -> back to LOCKED, Serial `AWAY confirm timed out`. Not a failure.
11. Press `A`, then `*` -> back to LOCKED (cancelled).
12. While AWAY, wave at the PIR: the light works as usual and Serial prints
    `ALERT: Motion detected while AWAY` once; more motion within 60 s prints only `motion detected`.
13. While AWAY, press the inside door button: the door opens (exit), the mode stays AWAY.

## Feature 8A: Wi-Fi, NTP, access log, web dashboard

No new wiring. Needs `src/config/secrets.h` with `WIFI_SSID`, `WIFI_PASSWORD`, `WEB_USER`,
`WEB_PASSWORD`, and `data/web/` uploaded to LittleFS (README: "Uploading data/").
Use a 2.4 GHz network: the ESP32-S3 has no 5 GHz radio.

- The network task runs on core 0 at the lowest priority; the door system (core 1) never waits for it.
- Clock: NTP in WIB (UTC+7). Guest hours are checked once the clock is synced; before that guests
  are allowed and Serial warns `clock not synced`.
- Log: `/access_log.csv` (`time,name,method,result,note`), rotated to `access_log.old.csv` at 50 KB.
  Before NTP sync the time column reads `T+<seconds since boot>s`.
- Dashboard commands go through the event bus; the security task decides
  (Open is refused while BLOCKED, Close only works while the door is OPEN, a web Open does not set HOME).

### Test
1. Boot: Serial `[WIFI] connecting...`, then `[WIFI] connected, IP 192.168.x.x`,
   `dashboard: http://smartaccess.local`. On the LOCKED screen the OLED shows **ONLINE** + IP for 3 s.
2. A few seconds later: `[NTP] time synced: ... WIB`. Idle OLED bottom row: `HOME  WiFi  14:05`;
   the clock follows the minute.
3. Browser: `http://smartaccess.local` (or the IP) -> login prompt. Wrong password -> asked again;
   `WEB_USER`/`WEB_PASSWORD` -> dashboard. (Some Android phones lack mDNS: use the IP.)
4. Status tiles match the hardware: open the door with a card -> Door **OPEN** within 3 s; light ON/OFF follows the PIR.
5. **Open door** button -> servo opens, OLED "Opened from web", log `web | OPEN | remote open`.
   **Close door** -> CLOSING..., then LOCKED. Close while already LOCKED -> nothing happens.
6. **Set AWAY** / **Set HOME** -> OLED idle mode changes, log `web | AWAY | dashboard`.
   A web Open while AWAY leaves the mode on AWAY.
7. Get BLOCKED (3 wrong PINs), then **Open door** on the web -> refused, log `DENIED open refused: BLOCKED`.
   Unblock with the master card.
8. Recent activity table shows the newest 20 entries (granted, denied, BLOCKED, UNBLOCKED, OPEN, CLOSE,
   AWAY/HOME, MOTION while AWAY). **download CSV** gives the whole file.
9. Guest hours: set the guest's `hours` in users.json to a window that excludes now, upload data,
   tap the guest card -> "DENIED / Outside schedule", log `outside schedule`.
10. Wi-Fi off (switch off the router / hotspot): Serial `connection lost, door keeps working offline`,
    OLED shows `offline`. PIN, cards, button, PIR all still work, and the log keeps recording.
    Wi-Fi back on: reconnects by itself within ~10 s, OLED `WiFi`, dashboard works again.
11. Reboot: the dashboard's table still shows the last entries (reloaded from the file).
12. Rotation (optional): temporarily set `LOG_MAX_BYTES` to 2048, generate entries, Serial
    `rotated to /access_log.old.csv`.
13. **Turn PIR off** -> light fades out at once, Master light tile **PIR OFF**, idle OLED shows a
    crossed bulb + `PIR-`, waving does nothing (also no AWAY motion alert). Reboot: still off.
    **Turn PIR on** -> waving lights it again (someone already in front counts as motion).
14. Type 3 wrong PINs -> BLOCKED. Dashboard button **Unblock (BLOCKED)** -> confirm -> OLED
    "UNBLOCKED / by dashboard", then LOCKED; the door stays closed; PIN and cards work again.
    Log `web | UNBLOCKED | remote unblock`. After 1-2 wrong PINs the same button reads
    **Reset failed attempts** and clears the count (also ends a cooldown).

## Feature 8B: Telegram bot

No new wiring. HTTPS to `api.telegram.org`, certificate checked against the Go Daddy Root G2
(`src/features/telegram/telegram_cert.h`), so the ESP32 needs Wi-Fi **and** the NTP clock before the bot starts.

### Bot setup (once)
1. In Telegram open **@BotFather** -> `/newbot` -> choose a name and a username ending in `bot`.
   BotFather replies with the **token** (`123456789:ABC...`) -> `TELEGRAM_BOT_TOKEN` in `secrets.h`.
2. Open your new bot's chat and press **Start** (a bot can never write to you first).
3. Chat ID: send any message to the bot, then open
   `https://api.telegram.org/bot<TOKEN>/getUpdates` in a browser and copy `"chat":{"id":123456789}`
   (or ask **@userinfobot**) -> `TELEGRAM_CHAT_ID` in `secrets.h` (as a string, digits only).
4. Rebuild and upload the sketch (secrets are compiled in). Never commit `secrets.h`.

### Behaviour
- Alerts: system online (boot), motion while AWAY (max 1/min, buttons [View status] [Set HOME]),
  guest entered while AWAY, system BLOCKED, unblocked (master card / dashboard), door auto-closed.
- Commands (typed or via the inline buttons): `/status`, `/log` (10 newest), `/open` (asks
  "Open the door?" -> [Yes, open] [Cancel]; a confirmation older than 2 min is refused),
  `/close`, `/away`, `/home`, `/menu`. They go through the event bus like the dashboard; the
  security task decides and replies with the real result.
- Only `TELEGRAM_CHAT_ID` is obeyed; other chats are ignored and logged (`telegram | DENIED | chat ... ignored`).
- Up to 10 messages wait while Wi-Fi is down (oldest dropped when full) and are sent after
  reconnecting, each stamped with the time of the event, e.g. `[22:31]`.
- Commands sent while the board was off are discarded at boot (an old `/open` never runs later).

### Test
1. Boot: Serial `[NTP] time synced`, then `[TG] bot ready`; the phone gets **System online** with
   status, dashboard address and the menu buttons. The `/` menu in the chat lists the commands.
2. Tap **Status**: door, mode, security, light, time (matches the OLED).
3. Tap **Open door** -> "Open the door?" -> **Yes, open**: servo opens, reply "Door opening",
   log `telegram | CMD | open_yes` and `telegram | OPEN | remote open`. **Cancel** -> nothing happens.
4. **Close door** -> "Door closing" -> LOCKED. Close again -> "The door is not open."
5. **Set AWAY** -> "Mode set to AWAY", OLED idle shows AWAY. **Set HOME** -> back.
6. While AWAY wave at the PIR -> "Motion detected at home while AWAY!" with [View status] [Set HOME];
   more motion within 60 s -> no second message. Tap **Set HOME** -> mode HOME.
7. While AWAY open with the guest card -> "Guest Guest entered while AWAY".
8. 3 wrong PINs -> "System BLOCKED". Telegram **Open** -> "Refused: the system is BLOCKED".
   Master card -> "System unblocked by Owner (master card)".
9. Leave the door open 60 s -> "The door was left open: closed automatically after 60 s".
10. `/log` -> the 10 newest entries.
11. Message the bot from another Telegram account -> no reply; Serial `message from unknown chat ... ignored`,
    log `DENIED`.
12. Hotspot off, trigger an alert (e.g. auto-close), hotspot on -> the alert arrives after reconnecting,
    with the original time in brackets.

## Feature 9: Watchdog
No wiring. The ESP-IDF **Task Watchdog** reboots the chip when a watched task stops checking in
for **10 s** (`WDT_TIMEOUT_S`). Watched: `security`, `keypad`, `rfid`, `display`, `network`,
`telegram`, plus the idle task of both cores (catches a task stuck in a busy loop).
Each watched task feeds the watchdog on every loop and never waits longer than 1 s.
Telegram feeds between the HTTPS steps (connect 3 s, TLS handshake 4 s, reply 4 s).
Not watched: `door`, `light`, `pir`, `feedback`, `log`, `button` (they sleep on their queues
until there is work, which is normal for them).

After a watchdog reset: Serial `[WDT] !! restarted by the watchdog`, OLED **WATCHDOG RESET**
for 3 s, log `system | WDT RESET`, Telegram "System restarted automatically by the watchdog".
BLOCKED, HOME/AWAY and PIR off are in Preferences and come back unchanged.
Not kept: an open door closes (the servo goes to 0 deg at boot) and 1-2 failed attempts are
forgotten (that count is only in RAM; a power cut resets it the same way).

### Test
1. Boot: Serial `[WDT] task watchdog 10 s` and `[WDT] watching task '...'` for the 6 tasks.
   Leave it running a few minutes: no unexpected reboots (also while Telegram is polling).
2. Set **AWAY** and type 3 wrong PINs (**BLOCKED**).
3. Telegram `/hang` -> "stop the security task on purpose?" -> **Yes, hang**. Reply "Security task
   stopped...", OLED **WDT DEMO / Security task hung**; keypad and cards do nothing.
4. About 10 s later the board reboots by itself (Serial shows `task_wdt: ... security`).
5. After boot: OLED **WATCHDOG RESET / (demo /hang)**, then **BLOCKED**; idle mode still AWAY.
   Telegram: "System restarted automatically by the watchdog. Cause: task security (demo /hang)".
   Log: `telegram | HANG | watchdog demo`, then `system | WDT RESET`.
6. `/hang` -> **Cancel** -> "Cancelled.", nothing happens. A `/hang` button older than 2 min is refused.

## Feature 10: OTA firmware update
No wiring. The partition scheme already has two app slots (`default_8MB`: app0 + app1,
3.2 MB each); a new firmware is written to the slot that is **not** running.

### Make the .bin (Mac)
1. Bump `FIRMWARE_VERSION` in `src/config/config.h` (e.g. `"1.0.1"`).
2. `tools/build_bin.sh` (uses `arduino-cli compile --export-binaries`; board settings come from
   `sketch.yaml`). For a test without editing config.h: `tools/build_bin.sh 1.0.1`.
3. File to upload: `build/esp32.esp32.esp32s3/SmartAccessHub.ino.bin`.
   **Not** `*.merged.bin`, `*.bootloader.bin` or `*.partitions.bin` (USB flashing only).
   Arduino IDE alternative: **Sketch > Export Compiled Binary** (same folder).

### Update
1. Dashboard -> **Firmware update (OTA)** (or `http://smartaccess.local/update`), login as usual.
2. Choose the `.bin`, type the **OTA_PASSWORD** from secrets.h, **Upload and install**.
3. Page and OLED show the progress (**UPDATING x%**). The door closes first if it is open;
   keypad, cards, web/Telegram Open are ignored. The exit button still opens the door (safety).
4. Success: OLED **UPDATE OK / Rebooting...**, the board restarts into the new version.
5. Do **not** press reset during the first 30 s after the update: the new firmware is on probation
   and a reset then counts as a failed start (rollback).

### Why a failed update cannot brick the board
- The image goes into the other app slot; the running one is never touched. Only a complete image
  that passes the checks (magic byte, chip type, SHA-256) is marked for boot.
- Rollback: the new firmware is kept only after it has run **30 s** (`OTA_CONFIRM_MS`). If it
  crashes or the watchdog resets it before that, the bootloader goes back to the old firmware.
- If USB flashing is ever needed again, it still works as before.

### Test
1. Boot screen shows `firmware v1.0.0`; dashboard meta line `Firmware v1.0.0`; Telegram `/status`
   `Firmware: 1.0.0`.
2. `tools/build_bin.sh 1.0.1`, upload it at /update with the right OTA password: progress bar on the
   page and the OLED, then reboot. Boot screen `firmware v1.0.1`.
   About 30 s after boot: Serial `[OTA] new firmware confirmed`, Telegram
   "Firmware updated: 1.0.0 -> 1.0.1 (over Wi-Fi)", log `system | FIRMWARE | 1.0.0 -> 1.0.1`.
3. Wrong OTA password -> page "Failed: wrong OTA password", nothing written, log `DENIED`.
4. Wrong file (e.g. `users.json` renamed to `.bin`) -> "Failed: ..." (magic byte), OLED
   **UPDATE FAILED / Old firmware kept**, Telegram "Firmware update failed", still 1.0.0.
5. Pull the Wi-Fi (hotspot off) halfway through an upload -> upload interrupted, OLED UPDATE FAILED,
   old firmware keeps running.
6. Open the door, then start an upload -> the door closes first; keypad ignored until it finishes.
7. Rollback (optional): upload a new version and press **RST** within 30 s of its first boot -> the
   board comes back on the old version; Telegram "The new firmware failed to start and was rolled back".

## Feature 5: Buzzer

A passive buzzer needs a square wave (LEDC PWM) to make sound; an active buzzer
would only beep at one fixed pitch, so make sure the part is **passive**.

| Buzzer type | Wiring |
|---|---|
| 3-pin module (has its own transistor) | VCC -> 3.3 V, GND -> GND, I/O (or S) -> GPIO 20 |
| Bare 2-pin buzzer | GPIO 20 -> 1 kohm -> NPN base (S8050 / 2N2222); emitter -> GND; collector -> buzzer (-); buzzer (+) -> 3.3 V. The GPIO alone cannot supply a magnetic buzzer's current. |

### Test
0. At every boot: Serial `[BUZZER] ready on GPIO 20, self-test beep` and three rising tones.
   No sound here = wiring or buzzer type (see below), not the program.
1. Press any key -> one short click. Tap a card -> two-tone "bip-bip".
2. Access granted -> three rising tones.
3. Wrong PIN / unknown card / rejected guest -> two low falling tones.
4. System BLOCKED -> long alternating high/low warning.
5. Type fast: the clicks never slow the OLED or the keypad (the buzzer has its own task).

### No sound?
- Signal wire must be on **GPIO 20**, and "USB CDC On Boot" must be Disabled
  (when enabled, the native USB keeps GPIO 20 and the buzzer stays silent).
- **Active** buzzer (sealed bottom, beeps by itself on 3.3 V DC): it cannot play tones;
  use a passive one (open bottom with a visible PCB, silent on DC).
- 3-pin module: check the labels; some print `-`/`+`/`S` in a different order.
- Bare buzzer straight on the GPIO: often far too quiet; use the transistor circuit above.
