// =============================================================
//  latch  -  the door lock actuator
//  Feature 1: onboard LED (ON = unlocked) + Serial message.
//  Feature 3: same functions drive the servo (0 / 90 degrees).
// =============================================================
#pragma once

void latch_begin();
void latch_lock();
void latch_unlock();
bool latch_isLocked();
