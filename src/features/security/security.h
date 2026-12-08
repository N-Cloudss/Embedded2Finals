// =============================================================
//  security  -  the STATE MACHINE (the "brain")
//  Receives every event from the event bus, decides what to do,
//  and tells the other modules (display, latch, ...) to act.
//
//  Feature 1 states:  LOCKED -> ENTERING_PIN -> UNLOCKED / DENIED
//  Later features add LOCKOUT, ARMING, ARMED, ENTRY_DELAY, ALARM.
// =============================================================
#pragma once

void security_begin();
