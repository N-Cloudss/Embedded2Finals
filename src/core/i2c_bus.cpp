// i2c_bus - see i2c_bus.h
#include "i2c_bus.h"
#include "../config/config.h"

static SemaphoreHandle_t s_mutex = nullptr;

void i2cBus_begin() {
  s_mutex = xSemaphoreCreateMutex();   // [M3 Multitasking]
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);   // [M1 Interfacing] I2C
  Wire.setClock(I2C_FREQ_HZ);
}

bool i2cBus_lock(TickType_t wait) {
  return xSemaphoreTake(s_mutex, wait) == pdTRUE;
}

void i2cBus_unlock() {
  xSemaphoreGive(s_mutex);
}

bool i2cBus_probe(uint8_t addr) {
  i2cBus_lock();
  Wire.beginTransmission(addr);
  bool found = (Wire.endTransmission() == 0);
  i2cBus_unlock();
  return found;
}

void i2cBus_scan() {
  Serial.print("[I2C] devices found:");
  int count = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    if (i2cBus_probe(addr)) {
      Serial.printf(" 0x%02X", addr);
      count++;
    }
  }
  Serial.println(count ? "" : " none (check wiring!)");
}
