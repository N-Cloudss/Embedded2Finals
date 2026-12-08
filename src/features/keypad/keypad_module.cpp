#include "keypad_module.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../../core/i2c_bus.h"

namespace {

const char KEYMAP[4][4] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'},
};

// Idle pattern: rows (P0..P3) driven LOW, columns (P4..P7) HIGH as inputs.
// Pressing any key pulls a column LOW -> the PCF8574 raises its INT line.
constexpr uint8_t IDLE_PATTERN = 0xF0;

TaskHandle_t keypadTaskHandle = nullptr;

// ---- External interrupt: only wake the task, no I2C inside an ISR ----
void IRAM_ATTR onKeypadInterrupt() {
  BaseType_t higherPrioWoken = pdFALSE;
  vTaskNotifyGiveFromISR(keypadTaskHandle, &higherPrioWoken);
  if (higherPrioWoken) portYIELD_FROM_ISR();
}

// ---- Raw PCF8574 access (caller must hold the I2C lock) ----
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
  pcfWrite(IDLE_PATTERN);  // back to idle
  pcfRead();               // reading clears the PCF8574 INT line
  i2cBus_unlock();
  return key;
}

void keypadTask(void*) {
  for (;;) {
    // Sleep until the external interrupt fires
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(KEY_DEBOUNCE_MS));   // debounce press

    char key = scanMatrix();
    if (key) {
      Event e{EventType::Key, key};
      eventBus_post(e);

      // Wait for release so a held key only counts once
      while (scanMatrix() != 0) vTaskDelay(pdMS_TO_TICKS(20));
      vTaskDelay(pdMS_TO_TICKS(KEY_DEBOUNCE_MS)); // debounce release
    }
    // Our own scanning toggles INT; drop those extra notifications
    ulTaskNotifyTake(pdTRUE, 0);
  }
}

}  // namespace

bool keypad_begin() {
  if (!i2cBus_probe(PCF8574_ADDR)) return false;

  i2cBus_lock();
  pcfWrite(IDLE_PATTERN);
  pcfRead();
  i2cBus_unlock();

  // Task must exist before the interrupt can notify it
  xTaskCreatePinnedToCore(keypadTask, "keypad", TASK_STACK_KEYPAD, nullptr,
                          TASK_PRIO_KEYPAD, &keypadTaskHandle, APP_CORE);

  pinMode(PIN_KEYPAD_INT, INPUT_PULLUP);   // PCF8574 INT is open-drain
  attachInterrupt(digitalPinToInterrupt(PIN_KEYPAD_INT), onKeypadInterrupt, FALLING);
  return true;
}
