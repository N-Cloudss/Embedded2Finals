// =============================================================
//  Smart Access & Security Hub
//  Done: 1 PIN unlock, 2 RFID + roles, 3 servo door + button,
//        4 staged lockout, 5 buzzer feedback (code), 6 PIR master light,
//        7 HOME/AWAY mode, 8 Wi-Fi + NTP + access log + web dashboard + Telegram,
//        9 task watchdog, 10 OTA firmware update (/update, with rollback)
//
//  Board : ESP32S3 Dev Module, Flash Size 16MB, Partition Scheme "8M with spiffs"
//          (Arduino-ESP32 core 2.x or 3.x)
//  Libs  : Adafruit SSD1306, Adafruit GFX, MFRC522, ArduinoJson, ESP32Servo
//          (WiFi, WebServer, ESPmDNS, LittleFS come with the ESP32 core)
//
//  setup() only starts the modules. All the work happens in
//  FreeRTOS tasks:  keypad / rfid / button / door / pir -> event bus
//                   -> security -> display, door (servo), buzzer, light
// =============================================================
#include "src/config/config.h"
#include "src/core/event_bus.h"
#include "src/core/i2c_bus.h"
#include "src/core/tick_timer.h"
#include "src/features/display/display_module.h"
#include "src/features/feedback/feedback.h"
#include "src/features/keypad/keypad_module.h"
#include "src/features/rfid/rfid.h"
#include "src/features/auth/auth.h"
#include "src/features/storage/storage.h"
#include "src/features/latch/latch.h"
#include "src/features/door_button/door_button.h"
#include "src/features/light/light.h"
#include "src/features/home_mode/home_mode.h"
#include "src/features/access_log/access_log.h"
#include "src/features/network/network.h"
#include "src/features/telegram/telegram.h"
#include "src/features/security/security.h"
#include "src/features/watchdog/watchdog.h"
#include "src/features/ota/ota.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Smart Access Hub v" FIRMWARE_VERSION " ===");
  watchdog_begin();  // first: reset reason + 10 s task watchdog before any task starts

  eventBus_begin();
  i2cBus_begin();
  i2cBus_scan();   // expect 0x20 (keypad) and 0x3C (OLED)

  if (!display_begin()) Serial.println("[ERR] OLED not found at 0x3C");
  if (!keypad_begin())  Serial.println("[ERR] PCF8574 not found at 0x20 (PCF8574A uses 0x38)");
  if (!rfid_begin())    Serial.println("[ERR] RC522 not answering (check SPI wiring and 3.3 V)");
  storage_begin();   // LittleFS before auth reads users.json
  ota_begin();       // which app slot runs; a brand-new firmware is still on probation
  accessLog_begin(); // log task + newest entries reloaded from access_log.csv
  auth_begin();
  latch_begin();       // servo to closed before anything can open it
  door_button_begin();
  light_begin();     // PIR warm-up (30 s) starts counting here
  homeMode_begin();  // HOME/AWAY restored from Preferences
  feedback_begin(); // buzzer task, before security so sounds can be queued

  delay(1000);       // let the boot screen show for a moment
  security_begin();  // state machine task, shows the idle screen
  tickTimer_begin(); // start the periodic interrupt last
  network_begin();   // Wi-Fi/NTP/dashboard on core 0; the door never waits for it
  telegram_begin();  // Telegram bot task (core 0), starts once Wi-Fi + clock are up
  watchdog_reportBoot(); // after a watchdog reset: log + Telegram

  Serial.println("[OK] Ready. Tap a card or type a PIN");
}

void loop() {
  vTaskDelete(nullptr);   // everything runs in tasks; free the Arduino loop task
}
