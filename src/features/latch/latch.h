// =============================================================
//  latch  -  the door lock actuator
//  Now: Serial message only (GPIO 2 became the RFID SCK).
//  Feature 3: same functions drive the servo (0 / 90 degrees).
// =============================================================
#pragma once

void latch_begin();
void latch_lock();
void latch_unlock();
bool latch_isLocked();
