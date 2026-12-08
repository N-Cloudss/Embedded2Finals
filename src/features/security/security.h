// =============================================================
//  security  -  the STATE MACHINE (the "brain")
//  Receives every event from the event bus, decides what to do,
//  and tells the other modules (display, latch, ...) to act.
//
//  States:  LOCKED -> ENTERING_PIN -> UNLOCKED | MESSAGE
//  Lockout: 1st failure -> retry, 2nd -> COOLDOWN (10 s),
//           3rd -> BLOCKED (saved in flash) until the master card.
//  Later features add the door (servo/button) and HOME/AWAY mode.
// =============================================================
#pragma once

void security_begin();
