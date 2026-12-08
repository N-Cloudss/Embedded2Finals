// =============================================================
//  Smart Access & Security Hub
//  Done: 1 PIN unlock, 2 RFID + roles, 4 staged lockout,
//        5 (part) buzzer feedback
//
//  Board : ESP32S3 Dev Module (Arduino-ESP32 core 2.x or 3.x)
//  Libs  : Adafruit SSD1306, Adafruit GFX, MFRC522, ArduinoJson
//
//  setup() only starts the modules. All the work happens in
//  FreeRTOS tasks:  keypad / rfid -> event bus -> security -> display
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
#include "src/features/security/security.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Smart Access Hub ===");

  eventBus_begin();
  i2cBus_begin();
  i2cBus_scan();   // expect 0x20 (keypad) and 0x3C (OLED)

  if (!display_begin()) Serial.println("[ERR] OLED not found at 0x3C");
  if (!keypad_begin())  Serial.println("[ERR] PCF8574 not found at 0x20 (PCF8574A uses 0x38)");
  if (!rfid_begin())    Serial.println("[ERR] RC522 not answering (check SPI wiring and 3.3 V)");
  storage_begin();   // LittleFS before auth reads users.json
  auth_begin();
  latch_begin();
  feedback_begin(); // buzzer task, before security so sounds can be queued

  delay(1000);       // let the boot screen show for a moment
  security_begin();  // state machine task, shows the idle screen
  tickTimer_begin(); // start the periodic interrupt last

  Serial.println("[OK] Ready. Tap a card or type a PIN");
}

void loop() {
  vTaskDelete(nullptr);   // everything runs in tasks; free the Arduino loop task
}
