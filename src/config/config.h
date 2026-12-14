// =========================================================
//  config - every pin, address, timing and task setting in one place
//  Feature: all (modules never hard-code these values)
//  Module : M1 (pin map), M3 (task stacks/priorities), M6 (LEDC layout)
//  Flow   : 1 board + demo flag, 2 pins, 3 timings, 4 rules,
//           5 network, 6 storage, 7 PWM, 8 FreeRTOS tasks
// =========================================================
#pragma once
#include <Arduino.h>

// ================= 1. Board, version, demo =================
// Board: ESP32-S3 DevKit ("ESP32S3 Dev Module", 16 MB flash, "8M with spiffs").
// S3 pins never to use: 0, 3, 45, 46 (strapping), 19 (native USB D-),
// 26-37 (flash/PSRAM), 43-44 (Serial), 48 (onboard RGB LED).

// Shown on the OLED boot screen, the dashboard and Telegram /status.
// tools/build_bin.sh can override it for an OTA test build.
#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "1.0.0"
#endif

// true = shorter times for a live demo (auto-close, master light, PIR warm-up).
// false = normal values.
constexpr bool     DEMO_MODE = false;

// ================= 2. Pins (ESP32-S3) =================
// I2C bus shared by the OLED and the PCF8574 keypad expander
constexpr int      PIN_I2C_SDA      = 18;
constexpr int      PIN_I2C_SCL      = 8;
constexpr uint32_t I2C_FREQ_HZ      = 100000;  // PCF8574 is a 100 kHz chip
constexpr uint8_t  OLED_I2C_ADDR    = 0x3C;    // SSD1306 128x64
constexpr int16_t  OLED_WIDTH       = 128;
constexpr int16_t  OLED_HEIGHT      = 64;
constexpr uint8_t  PCF8574_ADDR     = 0x20;    // A0..A2 to GND (a PCF8574A would be 0x38)
constexpr bool     KEYPAD_USE_INT   = false;   // true only if the PCF8574 INT pin is wired
constexpr int      PIN_KEYPAD_INT   = 47;      // optional; the keypad is polled otherwise

// RC522 RFID reader (SPI, 3.3 V only)
constexpr int      PIN_RFID_SS      = 1;
constexpr int      PIN_RFID_SCK     = 2;
constexpr int      PIN_RFID_MOSI    = 42;
constexpr int      PIN_RFID_MISO    = 41;
constexpr int      PIN_RFID_RST     = 40;

// Door: the servo is the door motor, its angle IS the door position
constexpr int      PIN_SERVO        = 4;       // SG90 on the MB102 5 V rail, common GND
constexpr int      PIN_DOOR_BUTTON  = 21;      // INPUT_PULLUP, button to GND

// Master light + PIR
constexpr int      PIN_PIR          = 17;      // HC-SR501 OUT (3.3 V logic even on a 5 V supply)
constexpr int      PIN_MASTER_LIGHT = 16;      // white LED via 220 ohm

// Feedback: RGB status LED + passive buzzer
constexpr int      PIN_RGB_R        = 5;       // common cathode (longest leg to GND), 220 ohm each
constexpr int      PIN_RGB_G        = 6;
constexpr int      PIN_RGB_B        = 7;
// GPIO 20 is also native USB D+: keep "USB CDC On Boot" Disabled and
// flash/monitor through the UART (CH343) port.
constexpr int      PIN_BUZZER       = 20;

// ================= 3. Timings =================
constexpr uint32_t TICK_PERIOD_MS       = 100;    // hardware timer interrupt period
constexpr uint32_t TICKS_PER_SECOND     = 1000 / TICK_PERIOD_MS;
constexpr uint32_t MESSAGE_MS           = 2000;   // denial / notice messages on the OLED
constexpr uint32_t USERS_WARN_MS        = 5000;   // "NO USERS FILE" at boot when users.json is missing

constexpr uint32_t KEYPAD_POLL_MS       = 30;     // scan period (backup poll when INT is used)
constexpr uint32_t KEY_DEBOUNCE_MS      = 20;
constexpr uint32_t RFID_POLL_MS         = 100;    // RC522 IRQ is not wired, so the task polls
constexpr uint32_t RFID_REPEAT_MS       = 1500;   // same card again within this time = ignored
constexpr uint32_t BUTTON_DEBOUNCE_MS   = 30;

constexpr uint32_t PIN_ENTRY_MAX_MS     = 60000;  // closes 60 s after the FIRST digit (keys don't extend it)
constexpr uint32_t DOOR_AUTO_CLOSE_MS   = DEMO_MODE ? 15000 : 60000;  // open door closes by itself
constexpr uint32_t DOOR_CLOSE_WARN_MS   = 10000;  // OLED countdown + tick sound in the last 10 s
constexpr uint32_t SERVO_OPEN_STEP_MS   = 6;      // per degree: 90 deg in ~0.5 s
constexpr uint32_t SERVO_CLOSE_STEP_MS  = 17;     // per degree: 90 deg in ~1.5 s (slow = safer)

constexpr uint32_t PIR_WARMUP_MS        = DEMO_MODE ? 10000 : 30000;  // HC-SR501 false triggers while settling
constexpr uint32_t PIR_POLL_MS          = 100;    // OUT stays HIGH during motion: poll the level
constexpr uint32_t MASTER_LIGHT_ON_MS   = DEMO_MODE ? 10000 : 30000;  // on after the LAST motion
constexpr uint32_t LIGHT_FADE_IN_MS     = 500;
constexpr uint32_t LIGHT_FADE_OUT_MS    = 2000;
constexpr uint32_t LIGHT_FADE_STEP_MS   = 10;

constexpr uint32_t RGB_FADE_MS          = 400;    // colour change (e.g. red -> green on open)
constexpr uint32_t RGB_BREATH_MS        = 1200;   // one blue "breath" while the door closes
constexpr uint32_t RGB_BLINK_MS         = 400;    // BLOCKED: 400 ms on, 400 ms off
constexpr uint32_t RGB_DENIED_STEP_MS   = 120;    // denied: off/red/off/red, 120 ms each
constexpr uint32_t RGB_SELFTEST_STEP_MS = 250;    // boot: red, green, blue
constexpr uint32_t FEEDBACK_STEP_MS     = 10;     // feedback task: one sound + LED step

// ================= 4. Rules =================
constexpr uint8_t  PIN_MIN_LEN           = 4;
constexpr uint8_t  PIN_MAX_LEN           = 6;
constexpr int      SERVO_MIN_US          = 500;    // SG90 pulse range (0 .. 180 deg)
constexpr int      SERVO_MAX_US          = 2400;
constexpr int      SERVO_CLOSED_DEG      = 0;      // door shut and locked
constexpr int      SERVO_OPEN_DEG        = 90;

// Staged lockout
constexpr uint8_t  FAILS_BEFORE_COOLDOWN = 2;      // 2nd failure -> cooldown
constexpr uint8_t  FAILS_BEFORE_BLOCK    = 3;      // 3rd failure -> BLOCKED (master card / dashboard unblock)
constexpr uint32_t COOLDOWN_MS           = 10000;

// HOME / AWAY
constexpr char     KEY_AWAY              = 'A';    // A, then the master card -> AWAY
constexpr uint32_t AWAY_CONFIRM_MS       = 10000;  // fixed time to confirm after A
constexpr uint32_t AWAY_MOTION_ALERT_MS  = 60000;  // at most one "motion while AWAY" alert per minute

constexpr bool     BUZZER_ENABLED        = true;   // false = silent (the RGB LED still works)

// ================= 5. Network =================
constexpr const char* NET_HOSTNAME     = "smartaccess";   // http://smartaccess.local
constexpr uint32_t WIFI_RETRY_MS       = 10000;  // reconnect attempt interval while offline
constexpr uint32_t WIFI_MSG_MS         = 3000;   // ONLINE + IP on the OLED
constexpr const char* NTP_TZ           = "WIB-7";        // POSIX TZ: WIB = UTC+7, no DST
constexpr const char* NTP_SERVER_1     = "pool.ntp.org";
constexpr const char* NTP_SERVER_2     = "time.google.com";
constexpr uint16_t WEB_PORT            = 80;
constexpr const char* WEB_ROOT         = "/web";         // dashboard files in LittleFS (data/web/)
constexpr uint32_t WEB_POLL_MS         = 5;      // network task loop period (handleClient)

constexpr const char* TG_HOST          = "api.telegram.org";
constexpr uint8_t  TG_POLL_TIMEOUT_S   = 2;      // getUpdates long-poll: alerts wait at most ~2 s
constexpr uint32_t TG_ERROR_RETRY_MS   = 5000;   // pause after a failed request
constexpr uint8_t  TG_OUT_QUEUE_LENGTH = 10;     // queued alerts while offline; oldest dropped when full
constexpr size_t   TG_TEXT_LEN         = 320;    // one queued message
constexpr uint8_t  TG_LOG_ENTRIES      = 10;     // /log shows the newest 10
constexpr uint32_t TG_BUTTON_MAX_AGE_S = 120;    // a confirm button older than this is refused
// Each HTTPS step stays well under WDT_TIMEOUT_S (the task feeds between them)
constexpr uint32_t TG_CONNECT_MS       = 3000;   // TCP connect
constexpr uint32_t TG_HANDSHAKE_S      = 4;      // TLS handshake
constexpr uint32_t TG_READ_MS          = 4000;   // reply (long-poll holds it up to TG_POLL_TIMEOUT_S)

constexpr uint32_t OTA_CONFIRM_MS      = 30000;  // new firmware must run this long before it is kept
constexpr uint32_t OTA_REBOOT_DELAY_MS = 1500;   // after success: let the page and log finish

// ================= 6. Storage =================
constexpr const char* USERS_FILE   = "/users.json";
constexpr uint8_t  MAX_USERS       = 16;
constexpr uint8_t  USER_NAME_LEN   = 15;    // characters, without the terminating NUL
constexpr uint8_t  UID_STR_LEN     = 14;    // 7-byte UID as hex; 4-byte cards use 8
constexpr const char* LOG_FILE     = "/access_log.csv";
constexpr const char* LOG_OLD_FILE = "/access_log.old.csv";  // previous file after rotation
constexpr size_t   LOG_MAX_BYTES   = 50 * 1024;  // rotate at 50 KB (at most ~100 KB in total)
constexpr uint8_t  LOG_RECENT      = 20;         // newest entries kept in RAM for the dashboard

// ================= 7. PWM (LEDC) =================
// The buzzer changes its frequency for every note, so it needs a timer of
// its own. Light and RGB run at a fixed 5 kHz and may share one.
//   buzzer ch 0 | light ch 2 | RGB ch 4/5/6   (the servo uses MCPWM)
constexpr uint8_t  BUZZER_LEDC_CHANNEL  = 0;
constexpr uint8_t  BUZZER_LEDC_RES_BITS = 10;
constexpr uint32_t BUZZER_BASE_FREQ_HZ  = 2000;  // initial frequency; each note changes it
constexpr uint32_t BUZZER_QUIET_DUTY    = 40;    // of 1023: soft auto-close tick (normal = 50 %)
constexpr uint8_t  LIGHT_LEDC_CHANNEL   = 2;
constexpr uint32_t LIGHT_LEDC_FREQ_HZ   = 5000;  // never the buzzer's frequency: never its timer
constexpr uint8_t  LIGHT_LEDC_RES_BITS  = 10;
constexpr uint8_t  RGB_LEDC_CH_R        = 4;
constexpr uint8_t  RGB_LEDC_CH_G        = 5;
constexpr uint8_t  RGB_LEDC_CH_B        = 6;
constexpr uint32_t RGB_LEDC_FREQ_HZ     = 5000;
constexpr uint8_t  RGB_LEDC_RES_BITS    = 10;

// ================= 8. FreeRTOS tasks and queues =================
constexpr int      APP_CORE              = 1;   // door logic and I/O
constexpr int      NET_CORE              = 0;   // network tasks beside the Wi-Fi stack
constexpr uint32_t WDT_TIMEOUT_S         = 10;  // a watched task silent this long -> reboot
constexpr uint32_t WDT_WAIT_MS           = 1000;// watched tasks never block longer than this
constexpr uint32_t WDT_MSG_MS            = 3000;// "WATCHDOG RESET" on the OLED after such a reboot

constexpr uint8_t  EVENT_QUEUE_LENGTH    = 16;
constexpr uint8_t  DOOR_QUEUE_LENGTH     = 4;
constexpr uint8_t  LIGHT_QUEUE_LENGTH    = 4;
constexpr uint8_t  FEEDBACK_QUEUE_LENGTH = 12;
constexpr uint8_t  FEEDBACK_SOUND_FIFO   = 6;   // sounds waiting behind the one playing
constexpr uint8_t  LOG_QUEUE_LENGTH      = 16;

constexpr uint32_t TASK_STACK_SECURITY = 6144;   // Preferences (NVS) writes + printf
constexpr uint32_t TASK_STACK_KEYPAD   = 3072;
constexpr uint32_t TASK_STACK_DISPLAY  = 4096;
constexpr uint32_t TASK_STACK_FEEDBACK = 3072;
constexpr uint32_t TASK_STACK_RFID     = 4096;
constexpr uint32_t TASK_STACK_DOOR     = 3072;
constexpr uint32_t TASK_STACK_BUTTON   = 2048;
constexpr uint32_t TASK_STACK_LIGHT    = 2048;
constexpr uint32_t TASK_STACK_PIR      = 2048;
constexpr uint32_t TASK_STACK_NETWORK  = 8192;   // WebServer + ArduinoJson + LittleFS file serving
constexpr uint32_t TASK_STACK_LOG      = 4096;   // LittleFS writes
constexpr uint32_t TASK_STACK_TELEGRAM = 12288;  // TLS handshake + JSON

// Door logic first; sound, light and network never delay a decision
constexpr UBaseType_t TASK_PRIO_SECURITY = 3;
constexpr UBaseType_t TASK_PRIO_KEYPAD   = 3;
constexpr UBaseType_t TASK_PRIO_BUTTON   = 3;
constexpr UBaseType_t TASK_PRIO_RFID     = 2;
constexpr UBaseType_t TASK_PRIO_DOOR     = 2;   // servo steps are timed by vTaskDelay
constexpr UBaseType_t TASK_PRIO_LIGHT    = 2;
constexpr UBaseType_t TASK_PRIO_PIR      = 2;
constexpr UBaseType_t TASK_PRIO_FEEDBACK = 2;
constexpr UBaseType_t TASK_PRIO_DISPLAY  = 1;
constexpr UBaseType_t TASK_PRIO_NETWORK  = 1;
constexpr UBaseType_t TASK_PRIO_LOG      = 1;
constexpr UBaseType_t TASK_PRIO_TELEGRAM = 1;
