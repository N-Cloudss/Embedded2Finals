# Wiring

Board: **ESP32-S3 DevKit** (Arduino board "ESP32S3 Dev Module", Flash Size 16MB,
Partition Scheme "8M with spiffs"). All pins are set in `src/config/config.h`.
Test steps for every feature: [test_checklist.md](test_checklist.md).

## Final wiring table

| Component | Component pin | Connect to | Notes |
|---|---|---|---|
| **OLED SSD1306 128x64** (I2C 0x3C) | VCC / GND | 3.3 V / GND | |
| | SDA / SCL | GPIO 18 / GPIO 8 | shared I2C bus, 100 kHz |
| **PCF8574 keypad expander** (I2C 0x20) | VCC / GND | **3.3 V** / GND | 3.3 V keeps INT safe for the ESP32 |
| | SDA / SCL | GPIO 18 / GPIO 8 | same bus as the OLED |
| | A0, A1, A2 | GND | address 0x20 (a PCF8574**A** would be 0x38) |
| | INT | GPIO 47 (optional) | only with `KEYPAD_USE_INT = true`; otherwise the keypad is polled |
| **4x4 membrane keypad** | pins 1-8 (left to right) | PCF8574 P0-P7 | 1-4 rows, 5-8 columns |
| **RC522 RFID** (SPI) | 3.3V / GND | 3.3 V / GND | **never 5 V** |
| | SDA (SS) / SCK | GPIO 1 / GPIO 2 | |
| | MOSI / MISO | GPIO 42 / GPIO 41 | |
| | RST | GPIO 40 | |
| | IRQ | not connected | the reader is polled |
| **Servo SG90** (door motor) | red (VCC) | **MB102 5 V rail** | never from the ESP32: current spikes reset it |
| | brown (GND) | MB102 GND | |
| | orange (signal) | GPIO 4 | |
| **1000 uF capacitor** | + / - (stripe) | MB102 5 V / GND, close to the servo | smooths the servo's current spikes |
| **MB102 GND** | | **ESP32 GND** | mandatory common ground |
| **Door button** (inside) | leg 1 / leg 2 | GPIO 21 / GND | internal pull-up, no resistor |
| **PIR HC-SR501** | VCC / GND | **MB102 5 V** / GND | needs 4.5-20 V |
| | OUT | GPIO 17 | OUT is 3.3 V logic: safe for the ESP32 |
| **White LED** (master light) | anode (long leg) | GPIO 16 via 220 ohm | cathode (short leg) to GND |
| **RGB LED** (common cathode) | longest leg (cathode) | GND | |
| | red / green / blue | GPIO 5 / 6 / 7, each via 220 ohm | typical leg order R, cathode, G, B |
| **Passive buzzer**, 3-pin module | I/O (S) / GND / VCC | GPIO 20 / GND / 3.3 V | must be **passive** (plays tones) |
| Passive buzzer, bare 2-pin | | GPIO 20 -> 1 kohm -> NPN base (S8050 / 2N2222); emitter GND; collector -> buzzer (-); buzzer (+) -> 3.3 V | the GPIO alone is too weak |

Free pins: 9, 10, 11, 12, 13, 14, 15, 38, 39.

## Notes
- **GPIO 20 = native USB D+.** The buzzer uses it, so flash and open the Serial Monitor through the
  **UART (CH343) USB port** with **USB CDC On Boot: Disabled**.
- **S3 pins to avoid:** 0, 3, 45, 46 (strapping, affect boot); 19-20 (native USB, except the buzzer on 20);
  26-37 (SPI flash / octal PSRAM); 43-44 (UART0 = Serial Monitor); 48 (onboard RGB LED, 38 on some boards).
- **Servo = door motor.** Its angle is the door position (0 deg = shut and locked, 90 deg = open), so no
  door sensor is needed. There is no obstacle sensor: the inside button reverses a closing door.
- **HC-SR501 settings** (lens removed): trigger jumper **H** (repeat trigger: OUT stays HIGH while there is
  motion), time pot **fully counter-clockwise** (~3 s; the firmware owns the light timer), sensitivity pot
  in the middle to start.
- **RGB LED type:** if it only lights when a pin is LOW, it is common-**anode** (longest leg to 3.3 V);
  the firmware expects common-cathode.
- **Active buzzer** (sealed bottom, beeps on plain DC): cannot play the tones; use a passive one.
- Servo jitters or the ESP32 resets when the door moves: check the MB102 5 V supply, the capacitor and the
  common GND.
