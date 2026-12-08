# Wiring and test steps

Board: **ESP32-S3 DevKit** (Arduino board "ESP32S3 Dev Module").

## Full pin map

| Part | ESP32-S3 pins | Status |
|---|---|---|
| I2C bus (OLED 0x3C + PCF8574 0x20), 100 kHz | SDA 18, SCL 8 | wired (Feature 1) |
| PCF8574 INT (optional, see `KEYPAD_USE_INT`) | GPIO 47 | not used: keypad is polled |
| RC522 RFID (SPI, **3.3 V only**) | SS 1, SCK 2, MOSI 42, MISO 41, RST 40 | wired (Feature 2) |
| Passive buzzer | GPIO 20 (native USB D+, see note) | wired (Feature 5, buzzer part) |
| Servo (separate 5 V rail, common GND, 1000 uF cap across 5 V/GND) | GPIO 4 | planned (Feature 3) |
| Door button (INPUT_PULLUP, other side to GND) | GPIO 21 | planned (Feature 3) |
| RGB LED (common cathode, 220 ohm each) | R 6, G 7, B 15 | planned (Feature 5) |
| Master light white LED (220 ohm) | GPIO 16 | planned (Feature 6) |
| PIR HC-SR501 (OUT) | GPIO 17 | planned (Feature 6) |
| Free | 5, 9, 10, 11, 12, 13, 14, 38, 39 | |

Every part shares a common GND with the ESP32.

**Buzzer on GPIO 20:** that is the native USB D+ line, so flash and use the Serial Monitor
through the **UART (CH343) USB port** with **USB CDC On Boot: Disabled**.

**S3 pins to avoid:** 0, 3, 45, 46 (strapping, affect boot); 19-20 (native USB, except the buzzer on 20);
26-37 (SPI flash / octal PSRAM); 43-44 (UART0 = Serial monitor); 48 (onboard RGB LED,
38 on some DevKit revisions).

The latch has no indicator LED any more (GPIO 2 is the RFID SCK). Until the servo
arrives in Feature 3 it prints `[LATCH] locked` / `[LATCH] unlocked` on Serial.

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
3. Type `1 2 3 4 #` -> **UNLOCKED**, Serial `[LATCH] unlocked`, relocks after 5 s.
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
- Arduino IDE 2: install the "arduino-littlefs-upload" plugin, close the Serial Monitor,
  then Ctrl/Cmd+Shift+P -> **Upload LittleFS to Pico/ESP8266/ESP32**.
- Without the file, Serial prints `WARNING: using built-in default users` and the same
  two example users from `data/users.json` are used.

### Enrol your own cards
1. Tap a new card: OLED shows **UNKNOWN CARD** + `UID xxxxxxxx`, Serial prints
   `[SEC] unknown card UID: xxxxxxxx`. (This counts as one failure; a valid card/PIN resets it.)
2. Put that UID into `data/users.json` (one master, one guest) and upload the data again.
3. Press RST. Serial lists every user: `[AUTH] user Owner master uid=...`.

### Test
1. Serial: `[RFID] RC522 ready (version 0x92)` (0x91/0x88/0xB2 are fine too).
   `[ERR] RC522 not answering` = check wiring and 3.3 V.
2. Master card -> **UNLOCKED**, "Welcome, Owner", success tone.
3. Guest card -> **UNLOCKED**, "Welcome, Guest". Serial also prints
   `time unknown, guest schedule not checked` (no NTP clock until Feature 8).
4. Master PIN `1234 #` and guest PIN `5678 #` -> **UNLOCKED** with the owner's name.
5. Hold a card on the reader -> only one beep / one access (repeat filter 1.5 s).
6. Unknown card -> **UNKNOWN CARD** + UID, fail tone.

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
6. Master card -> **UNLOCKED** "Unblocked: Owner", Serial `system unblocked by master card`.
7. After unblocking, a single wrong PIN shows "2 tries left" again (counter reset).
8. Mix: wrong PIN, then valid card -> counter resets; next wrong PIN shows "2 tries left".

## Feature 5 (part 1): Buzzer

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
