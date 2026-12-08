# Wiring and test steps

Board: **ESP32-S3 DevKit** (Arduino board "ESP32S3 Dev Module").
Flash and open the Serial Monitor through the **UART (CH343) USB port**, and keep
**USB CDC On Boot: Disabled**. The native USB pins (GPIO 19/20) are used by the project.

## Full pin map

Pins avoided on the S3: 26-32 (SPI flash), 33-37 (octal PSRAM on N8R8/N16R8 modules),
0/3/45/46 (boot strapping), 43/44 (UART0 = Serial), 48/38 (onboard RGB LED).

| Part | ESP32-S3 pins | Status |
|---|---|---|
| I2C bus (OLED 0x3C + PCF8574 0x20), 100 kHz | SDA 18, SCL 8 | wired (Feature 1) |
| PCF8574 INT (optional, see `KEYPAD_USE_INT`) | GPIO 21 | not used: keypad is polled |
| Latch LED (temporary, until the servo) | GPIO 2 | wired (Feature 1) |
| Passive buzzer | GPIO 20 | wired (Feature 5, buzzer part) |
| RC522 RFID (SPI, 3.3 V) | SS 10, SCK 12, MOSI 11, MISO 13, RST 9 | planned (Feature 2) |
| Servo (separate 5 V rail, common GND, 1000 uF cap across 5 V/GND) | GPIO 14 | planned (Feature 3) |
| Door button (INPUT_PULLUP, other side to GND) | GPIO 17 | planned (Feature 3) |
| RGB LED (common cathode, 220 ohm each) | R 4, G 5, B 6 | planned (Feature 5) |
| Master light white LED (220 ohm) | GPIO 7 | planned (Feature 6) |
| PIR HC-SR501 (OUT) | GPIO 16 | planned (Feature 6) |
| Free | 1, 15, 38*, 39, 40, 41, 42, 47 | *38 is the RGB LED on some DevKit revisions |

Every part shares a common GND with the ESP32.

## Feature 1: Keypad + OLED

| From | To |
|---|---|
| OLED VCC / GND | 3.3 V / GND |
| OLED SDA / SCL | GPIO 18 / GPIO 8 |
| PCF8574 VCC / GND | **3.3 V** / GND (keeps INT safe for the ESP32) |
| PCF8574 SDA / SCL | GPIO 18 / GPIO 8 (shared with OLED) |
| PCF8574 INT (optional) | GPIO 21, only if your module has INT; then set `KEYPAD_USE_INT = true` in config.h. Without it the keypad is polled. |
| Latch LED (temporary) | GPIO 2 -> 220 ohm -> LED -> GND |
| PCF8574 A0, A1, A2 | GND (address 0x20) |
| Keypad pins 1-8 (left to right) | PCF8574 P0-P7 |

### Test
1. Serial shows `[I2C] devices found: 0x20 0x3C` and `[KEYPAD] ready (polling)`.
   Each key press prints `[KEYPAD] 'x'` once.
2. OLED: boot screen, then **LOCKED**.
3. Type `1 2 3 4 #` -> **UNLOCKED**, latch LED on, relocks after 5 s.
4. Wrong PIN -> **WRONG PIN**, failed-attempt count goes up.
5. Type one digit and keep typing slowly: entry stays open, but exactly 60 s after the
   FIRST digit it returns to LOCKED (later digits do not extend it). Serial: `PIN entry expired`.
6. `*` deletes a digit; `*` on an empty PIN cancels.

## Feature 5 (part 1): Buzzer

A passive buzzer needs a square wave (LEDC PWM) to make sound; an active buzzer
would only beep at one fixed pitch, so make sure the part is **passive**.

| Buzzer type | Wiring |
|---|---|
| 3-pin module (has its own transistor) | VCC -> 3.3 V, GND -> GND, I/O (or S) -> GPIO 20 |
| Bare 2-pin buzzer | GPIO 20 -> 1 kohm -> NPN base (S8050 / 2N2222); emitter -> GND; collector -> buzzer (-); buzzer (+) -> 3.3 V. The GPIO alone cannot supply a magnetic buzzer's current. |

### Test
1. Press any key -> one short click per press (also while a message is showing).
2. `1 2 3 4 #` -> click, then three rising tones, OLED **UNLOCKED**.
3. `9 9 9 9 #` -> click, then two low falling tones, OLED **WRONG PIN**.
4. Type fast: the clicks never slow the OLED or the keypad (the buzzer has its own task).
5. No sound at all: check passive vs active, and that "USB CDC On Boot" is Disabled
   (when enabled, the native USB keeps GPIO 20).
