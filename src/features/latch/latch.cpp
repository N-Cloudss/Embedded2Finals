#include "latch.h"
#include "../../config/config.h"

static bool s_locked = true;

void latch_begin() {
  pinMode(PIN_LATCH_LED, OUTPUT);
  latch_lock();
}

void latch_lock() {
  s_locked = true;
  digitalWrite(PIN_LATCH_LED, LOW);
  Serial.println("[LATCH] locked");
}

void latch_unlock() {
  s_locked = false;
  digitalWrite(PIN_LATCH_LED, HIGH);
  Serial.println("[LATCH] unlocked");
}

bool latch_isLocked() {
  return s_locked;
}
