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
//  Mode:    HOME <-> AWAY (home_mode module, Feature 7)
//  Remote:  dashboard commands arrive as RemoteCommand events (Feature 8)
// =============================================================
#pragma once
#include <Arduino.h>

// Read-only snapshot for the dashboard (safe from any task)
struct SecurityStatus {
  const char* door;       // "LOCKED", "OPEN", "CLOSING"
  const char* security;   // "NORMAL", "COOLDOWN", "BLOCKED"
  uint8_t     triesLeft;  // before the system blocks
};

void           security_begin();
SecurityStatus security_getStatus();
