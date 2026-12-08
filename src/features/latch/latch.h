// =============================================================
//  latch  -  the door motor (SG90 servo, Feature 3)
//
//  The servo stands for an automatic door motor: its angle IS
//  the door position, so no door sensor is needed.
//    SERVO_CLOSED_DEG = door shut and locked
//    SERVO_OPEN_DEG   = door open
//
//  Calls return at once; a door task sweeps the servo step by
//  step. When the servo reaches the closed angle it posts
//  EventType::DoorClosed, and only then is the door "locked".
//  A new command interrupts a sweep (e.g. re-open while closing).
// =============================================================
#pragma once

void latch_begin();      // servo straight to closed (position unknown at power-up)
void latch_unlock();     // sweep open (fast)
void latch_lock();       // sweep closed (slow), then post DoorClosed
bool latch_isLocked();   // true only while the servo rests at the closed angle
