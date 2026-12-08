// =============================================================
//  security  -  the STATE MACHINE (the "brain")
//  Receives every event from the event bus, decides what to do,
//  and tells the other modules (display, latch, ...) to act.
//
//  Door:    LOCKED -> OPEN -> CLOSING -> LOCKED
//           (open: valid PIN/card or inside button; close: button
//            or 60 s auto-close; button while CLOSING re-opens)
//  Input:   LOCKED -> ENTERING_PIN -> OPEN | MESSAGE
//  Lockout: 1st failure -> retry, 2nd -> COOLDOWN (10 s),
//           3rd -> BLOCKED (saved in flash) until the master card.
//  Later features add HOME/AWAY mode.
// =============================================================
#pragma once

void security_begin();
