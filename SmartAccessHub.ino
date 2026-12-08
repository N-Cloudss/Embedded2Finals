// =============================================================
//  Smart Access & Security Hub
//  Feature 1: Keypad PIN entry + OLED state display
//  Feature 5 (part): buzzer feedback
//
//  Board : ESP32S3 Dev Module (Arduino-ESP32 core 2.x or 3.x)
//  Libs  : Adafruit SSD1306, Adafruit GFX (Library Manager)
//
//  setup() only starts the modules. All the work happens in
//  FreeRTOS tasks:  keypad -> event bus -> security -> display
// =============================================================
#include "src/config/config.h"
#include "src/core/event_bus.h"
#include "src/core/i2c_bus.h"
#include "src/core/tick_timer.h"
#include "src/features/display/display_module.h"
#include "src/features/feedback/feedback.h"
#include "src/features/keypad/keypad_module.h"
#include "src/features/latch/latch.h"
#include "src/features/security/security.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Smart Access Hub - Feature 1: Keypad PIN + OLED ===");

  eventBus_begin();
  i2cBus_begin();
  i2cBus_scan();   // expect 0x20 (keypad) and 0x3C (OLED)

  if (!display_begin()) Serial.println("[ERR] OLED not found at 0x3C");
  if (!keypad_begin())  Serial.println("[ERR] PCF8574 not found at 0x20 (PCF8574A uses 0x38)");
  latch_begin();
  feedback_begin(); // buzzer task, before security so sounds can be queued

  delay(1000);       // let the boot screen show for a moment
  security_begin();  // state machine task, shows the idle screen
  tickTimer_begin(); // start the periodic interrupt last

  Serial.println("[OK] Ready. Default PIN is 1234");
}

void loop() {
  vTaskDelete(nullptr);   // everything runs in tasks; free the Arduino loop task
}
