# Wiring and test steps

## Feature 1: Keypad + OLED

| From | To |
|---|---|
| OLED VCC / GND | 3.3 V / GND |
| OLED SDA / SCL | GPIO 21 / GPIO 22 |
| PCF8574 VCC / GND | **3.3 V** / GND (keeps INT safe for the ESP32) |
| PCF8574 SDA / SCL | GPIO 21 / GPIO 22 (shared with OLED) |
| PCF8574 INT | GPIO 32 |
| PCF8574 A0, A1, A2 | GND (address 0x20) |
| Keypad pins 1-8 (left to right) | PCF8574 P0-P7 |

### Test
1. Serial shows `[I2C] devices found: 0x20 0x3C`.
2. OLED: boot screen, then **LOCKED**.
3. Type `1 2 3 4 #` -> **UNLOCKED**, onboard LED on, relocks after 5 s.
4. Wrong PIN -> **WRONG PIN**, failed-attempt count goes up.
5. Type one digit and wait 10 s -> back to LOCKED (timeout).
6. `*` deletes a digit; `*` on an empty PIN cancels.
