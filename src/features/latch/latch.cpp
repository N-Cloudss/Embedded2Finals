#include "latch.h"
#include <Arduino.h>

// No actuator until Feature 3: GPIO 2 is now the RFID SCK, so the
// latch only reports its state on Serial. The servo replaces this.
static bool s_locked = true;

void latch_begin() {
  latch_lock();
}

void latch_lock() {
  s_locked = true;
  Serial.println("[LATCH] locked");
}

void latch_unlock() {
  s_locked = false;
  Serial.println("[LATCH] unlocked");
}

bool latch_isLocked() {
  return s_locked;
}
