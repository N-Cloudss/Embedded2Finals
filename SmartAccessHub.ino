// =========================================================
//  Smart Access & Security Hub - ESP32-S3 smart door lock with keypad, RFID,
//  servo door, PIR light, HOME/AWAY mode, web dashboard and Telegram bot
//  Feature: 1-10 and 12 (see README.md)
//  Module : M1-M8 (tags like [M3 Multitasking] mark where each is used)
//  Flow   : setup() only starts the modules; all work runs in FreeRTOS tasks:
//           inputs (keypad, rfid, button, pir, timer ISR) -> event bus
//           -> security task -> outputs (OLED, servo, buzzer/RGB, light, network)
// =========================================================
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
  watchdog_begin();  // [M2 Watchdog] first: before any task starts

  eventBus_begin();
  i2cBus_begin();
  i2cBus_scan();   // expect 0x20 (keypad) and 0x3C (OLED)

  if (!display_begin()) Serial.println("[OLED] ERROR: not found at 0x3C");
  if (!keypad_begin())  Serial.println("[KEYPAD] ERROR: PCF8574 not found at 0x20 (PCF8574A uses 0x38)");
  if (!rfid_begin())    Serial.println("[RFID] ERROR: RC522 not answering (check SPI wiring and 3.3 V)");
  storage_begin();   // LittleFS before auth reads users.json
  ota_begin();       // which app slot runs; a brand-new firmware is still on probation
  accessLog_begin(); // log task + newest entries reloaded from access_log.csv
  auth_begin();
  latch_begin();     // servo to closed before anything can open it
  door_button_begin();
  light_begin();     // PIR warm-up starts counting here
  homeMode_begin();  // HOME/AWAY restored from Preferences
  feedback_begin();  // buzzer + RGB LED task, before security so it can queue

  delay(1000);       // let the boot screen show for a moment
  security_begin();  // state machine task, shows the idle screen
  tickTimer_begin(); // start the periodic interrupt last
  network_begin();   // Wi-Fi/NTP/dashboard on core 0; the door never waits for it
  telegram_begin();  // bot task (core 0), starts once Wi-Fi + clock are up
  watchdog_reportBoot(); // after a watchdog reset: log + Telegram

  Serial.println("[MAIN] ready: tap a card or type a PIN");
}

void loop() {
  vTaskDelete(nullptr);   // everything runs in tasks; free the Arduino loop task
}
