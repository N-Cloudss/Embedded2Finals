// =============================================================
//  config.h  -  ALL pins, addresses, timings and task settings
//  Change hardware or timing here only; modules never hard-code.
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
constexpr int      PIN_KEYPAD_INT  = 21;   // PCF8574 INT -> GPIO 21 (used only if KEYPAD_USE_INT)
constexpr uint32_t KEYPAD_POLL_MS  = 30;   // scan period (backup poll when INT is used)
constexpr uint32_t KEY_DEBOUNCE_MS = 20;

// ---------- Temporary latch indicator ----------
// External LED (220 ohm) stands in for the servo until Feature 3.
constexpr int      PIN_LATCH_LED = 2;      // S3 DevKit has no plain LED on GPIO 2

// ---------- Buzzer (passive, driven by LEDC PWM) ----------
// GPIO 20 is also native USB D+: keep "USB CDC On Boot" Disabled and
// flash/monitor through the UART (CH343) port.
constexpr int      PIN_BUZZER           = 20;
constexpr uint8_t  BUZZER_LEDC_CHANNEL  = 0;     // core 2.x only (3.x picks a channel itself)
constexpr uint8_t  BUZZER_LEDC_RES_BITS = 10;
constexpr uint32_t BUZZER_BASE_FREQ_HZ  = 2000;  // initial LEDC frequency; each note changes it
constexpr uint8_t  FEEDBACK_QUEUE_LENGTH = 8;

// ---------- PIN rules ----------
constexpr uint8_t  PIN_MIN_LEN  = 4;
constexpr uint8_t  PIN_MAX_LEN  = 6;
constexpr uint8_t  MAX_ATTEMPTS = 3;       // used by lockout in a later feature
constexpr const char* MASTER_PIN = "1234"; // Feature 2 replaces this with users.json in LittleFS

// ---------- Timing (periodic timer interrupt) ----------
constexpr uint32_t TICK_PERIOD_MS     = 100;   // hardware timer fires every 100 ms
constexpr uint32_t TICKS_PER_SECOND   = 1000 / TICK_PERIOD_MS;
constexpr uint32_t PIN_ENTRY_MAX_MS   = 60000;  // PIN entry closes 60 s after the FIRST digit (keys don't extend it)
constexpr uint32_t UNLOCK_DURATION_MS = 5000;  // stays unlocked 5 s (auto-relock comes in Feature 3)
constexpr uint32_t DENIED_MESSAGE_MS  = 2000;  // "WRONG PIN" shown for 2 s

// ---------- FreeRTOS ----------
constexpr int      APP_CORE            = 1;
constexpr uint8_t  EVENT_QUEUE_LENGTH  = 16;

constexpr uint32_t TASK_STACK_SECURITY = 4096;
constexpr uint32_t TASK_STACK_KEYPAD   = 3072;
constexpr uint32_t TASK_STACK_DISPLAY  = 4096;
constexpr uint32_t TASK_STACK_FEEDBACK = 2048;

constexpr UBaseType_t TASK_PRIO_SECURITY = 3;
constexpr UBaseType_t TASK_PRIO_KEYPAD   = 3;
constexpr UBaseType_t TASK_PRIO_DISPLAY  = 1;
constexpr UBaseType_t TASK_PRIO_FEEDBACK = 2;   // below security: sound must never delay decisions
