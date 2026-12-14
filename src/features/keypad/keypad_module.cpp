// keypad_module - see keypad_module.h
#include "keypad_module.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../watchdog/watchdog.h"
#include "../../core/i2c_bus.h"

namespace {

const char KEYMAP[4][4] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'},
};

// Idle: rows (P0..P3) LOW, columns (P4..P7) HIGH as inputs, so any key
// pulls a column LOW and the PCF8574 raises its INT line.
constexpr uint8_t IDLE_PATTERN = 0xF0;

TaskHandle_t keypadTaskHandle = nullptr;

// [M1 Interfacing] external interrupt: only wake the task, no I2C inside an ISR
void IRAM_ATTR onKeypadInterrupt() {
  BaseType_t higherPrioWoken = pdFALSE;
  vTaskNotifyGiveFromISR(keypadTaskHandle, &higherPrioWoken);
  if (higherPrioWoken) portYIELD_FROM_ISR();
}

// Raw PCF8574 access (caller holds the I2C lock)
void pcfWrite(uint8_t value) {
  Wire.beginTransmission(PCF8574_ADDR);
  Wire.write(value);
  Wire.endTransmission();
}

uint8_t pcfRead() {
  Wire.requestFrom((int)PCF8574_ADDR, 1);
  return Wire.available() ? Wire.read() : 0xFF;
}

// Scan the matrix one row at a time. Returns the key, or 0 if none.
char scanMatrix() {
  char key = 0;
  i2cBus_lock();
  for (uint8_t row = 0; row < 4 && !key; row++) {
    pcfWrite(0xFF & ~(1 << row));                 // only this row LOW
    uint8_t cols = (~pcfRead() >> 4) & 0x0F;      // LOW column = pressed
    for (uint8_t col = 0; col < 4; col++) {
      if (cols & (1 << col)) { key = KEYMAP[row][col]; break; }
    }
  }
  pcfWrite(IDLE_PATTERN);
  pcfRead();               // reading clears the PCF8574 INT line
  i2cBus_unlock();
  return key;
}

void keypadTask(void*) {
  watchdog_register();   // [M2 Watchdog]
  char lastKey = 0;   // key currently held (0 = none), so one press = one event
  for (;;) {
    watchdog_feed();
    if (KEYPAD_USE_INT) {
      // Interrupt wakes us early; the timeout is a backup poll
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(KEYPAD_POLL_MS));
    } else {
      vTaskDelay(pdMS_TO_TICKS(KEYPAD_POLL_MS));
    }

    char key = scanMatrix();
    if (key && !lastKey) {
      // New press: wait out contact bounce, then confirm with a second scan
      vTaskDelay(pdMS_TO_TICKS(KEY_DEBOUNCE_MS));
      if (scanMatrix() == key) {
        lastKey = key;
        Serial.printf("[KEYPAD] '%c'\n", key);
        Event e{EventType::Key, key};
        eventBus_post(e);
      }
    } else if (!key && lastKey) {
      // Release must also be stable, or a bounce would look like a new press
      vTaskDelay(pdMS_TO_TICKS(KEY_DEBOUNCE_MS));
      if (scanMatrix() == 0) lastKey = 0;
    }

    // Our own scanning toggles INT; drop those extra notifications
    if (KEYPAD_USE_INT) ulTaskNotifyTake(pdTRUE, 0);
  }
}

}  // namespace

bool keypad_begin() {
  if (!i2cBus_probe(PCF8574_ADDR)) return false;

  i2cBus_lock();
  pcfWrite(IDLE_PATTERN);
  pcfRead();
  i2cBus_unlock();

  // [M3 Multitasking] the task must exist before the interrupt can notify it
  xTaskCreatePinnedToCore(keypadTask, "keypad", TASK_STACK_KEYPAD, nullptr,
                          TASK_PRIO_KEYPAD, &keypadTaskHandle, APP_CORE);

  if (KEYPAD_USE_INT) {
    pinMode(PIN_KEYPAD_INT, INPUT_PULLUP);   // PCF8574 INT is open-drain
    attachInterrupt(digitalPinToInterrupt(PIN_KEYPAD_INT), onKeypadInterrupt, FALLING);
  }
  Serial.println(KEYPAD_USE_INT ? "[KEYPAD] ready (interrupt)" : "[KEYPAD] ready (polling)");
  return true;
}
