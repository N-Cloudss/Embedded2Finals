// =============================================================
//  config.h  -  ALL pins, addresses, timings and task settings
//  Change hardware or timing here only; modules never hard-code.
//
//  Board: ESP32-S3 DevKit ("ESP32S3 Dev Module").
//  Never use: 0, 3, 45, 46 (strapping), 19 (USB; 20 = buzzer, see below), 26-37
//  (flash/PSRAM), 43-44 (Serial), 48 (onboard RGB LED).
// =============================================================
#pragma once
#include <Arduino.h>

// ---------- I2C bus (shared by OLED + PCF8574 keypad) ----------
constexpr int      PIN_I2C_SDA   = 18;
constexpr int      PIN_I2C_SCL   = 8;
constexpr uint32_t I2C_FREQ_HZ   = 100000;  // PCF8574 is a 100 kHz chip, keep it here

// ---------- OLED (SSD1306 128x64) ----------
constexpr uint8_t  OLED_I2C_ADDR = 0x3C;
constexpr int16_t  OLED_WIDTH    = 128;
constexpr int16_t  OLED_HEIGHT   = 64;

// ---------- Keypad via PCF8574 ----------
// PCF8574  -> 0x20 (A0..A2 to GND)
// PCF8574A -> 0x38 (check the chip marking if 0x20 is not found)
constexpr uint8_t  PCF8574_ADDR    = 0x20;
constexpr bool     KEYPAD_USE_INT  = false; // true only if the PCF8574 INT pin is wired
constexpr int      PIN_KEYPAD_INT  = 47;   // PCF8574 INT -> GPIO 47 (used only if KEYPAD_USE_INT)
constexpr uint32_t KEYPAD_POLL_MS  = 30;   // scan period (backup poll when INT is used)
constexpr uint32_t KEY_DEBOUNCE_MS = 20;

// ---------- RC522 RFID reader (SPI, 3.3 V only) ----------
constexpr int      PIN_RFID_SS     = 1;
constexpr int      PIN_RFID_SCK    = 2;
constexpr int      PIN_RFID_MOSI   = 42;
constexpr int      PIN_RFID_MISO   = 41;
constexpr int      PIN_RFID_RST    = 40;
constexpr uint32_t RFID_POLL_MS    = 100;   // RC522 IRQ is not wired, so the task polls
constexpr uint32_t RFID_REPEAT_MS  = 1500;  // same card again within this time = ignored

// ---------- Outputs / inputs of later features ----------
constexpr int      PIN_SERVO        = 4;    // Feature 3 (separate 5 V rail, common GND)
constexpr int      PIN_DOOR_BUTTON  = 21;   // Feature 3 (INPUT_PULLUP, button to GND)
constexpr int      PIN_RGB_R        = 6;    // Feature 5 (common cathode, 220 ohm each)
constexpr int      PIN_RGB_G        = 7;
constexpr int      PIN_RGB_B        = 15;
constexpr int      PIN_MASTER_LIGHT = 16;   // Feature 6 (white LED, 220 ohm)
constexpr int      PIN_PIR          = 17;   // Feature 6 (HC-SR501 OUT)

// ---------- Buzzer (passive, driven by LEDC PWM) ----------
// GPIO 20 is also native USB D+: keep "USB CDC On Boot" Disabled and
// flash/monitor through the UART (CH343) port.
constexpr int      PIN_BUZZER           = 20;
constexpr uint8_t  BUZZER_LEDC_CHANNEL  = 0;     // core 2.x only (3.x picks a channel itself)
constexpr uint8_t  BUZZER_LEDC_RES_BITS = 10;
constexpr uint32_t BUZZER_BASE_FREQ_HZ  = 2000;  // initial LEDC frequency; each note changes it
constexpr uint8_t  FEEDBACK_QUEUE_LENGTH = 8;

// ---------- Users (users.json in LittleFS) ----------
constexpr const char* USERS_FILE   = "/users.json";
constexpr uint8_t  MAX_USERS       = 16;
constexpr uint8_t  USER_NAME_LEN   = 15;    // characters, without the terminating NUL
constexpr uint8_t  UID_STR_LEN     = 14;    // 7-byte UID as hex; 4-byte cards use 8

// ---------- PIN rules ----------
constexpr uint8_t  PIN_MIN_LEN  = 4;
constexpr uint8_t  PIN_MAX_LEN  = 6;

// ---------- Staged lockout (Feature 4) ----------
constexpr uint8_t  FAILS_BEFORE_COOLDOWN = 2;      // 2nd failure -> cooldown
constexpr uint8_t  FAILS_BEFORE_BLOCK    = 3;      // 3rd failure -> BLOCKED until master card
constexpr uint32_t COOLDOWN_MS           = 10000;

// ---------- Timing (periodic timer interrupt) ----------
constexpr uint32_t TICK_PERIOD_MS     = 100;   // hardware timer fires every 100 ms
constexpr uint32_t TICKS_PER_SECOND   = 1000 / TICK_PERIOD_MS;
constexpr uint32_t PIN_ENTRY_MAX_MS   = 60000;  // PIN entry closes 60 s after the FIRST digit (keys don't extend it)
constexpr uint32_t UNLOCK_DURATION_MS = 5000;  // stays unlocked 5 s (servo + door button come in Feature 3)
constexpr uint32_t MESSAGE_MS         = 2000;  // denial / notice messages stay 2 s

// ---------- FreeRTOS ----------
constexpr int      APP_CORE            = 1;
constexpr uint8_t  EVENT_QUEUE_LENGTH  = 16;

constexpr uint32_t TASK_STACK_SECURITY = 6144;   // Preferences (NVS) writes + printf need room
constexpr uint32_t TASK_STACK_KEYPAD   = 3072;
constexpr uint32_t TASK_STACK_DISPLAY  = 4096;
constexpr uint32_t TASK_STACK_FEEDBACK = 2048;
constexpr uint32_t TASK_STACK_RFID     = 4096;

constexpr UBaseType_t TASK_PRIO_SECURITY = 3;
constexpr UBaseType_t TASK_PRIO_KEYPAD   = 3;
constexpr UBaseType_t TASK_PRIO_RFID     = 2;
constexpr UBaseType_t TASK_PRIO_DISPLAY  = 1;
constexpr UBaseType_t TASK_PRIO_FEEDBACK = 2;   // below security: sound must never delay decisions
