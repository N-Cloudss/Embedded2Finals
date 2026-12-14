// =========================================================
//  security - the state machine ("brain"): every event goes through here
//  Feature: 1-7 decisions, 8 remote commands, 9 /hang demo, 10 update overlay, 5 feedback
//  Module : M3 Multitasking (event-driven task), M5 NVS (block state)
//  Flow   : event bus -> securityTask -> display / latch / feedback / light / log / Telegram
//           Door   : LOCKED -> OPEN -> CLOSING -> LOCKED (button while CLOSING re-opens)
//           Lockout: 1st failure retry, 2nd COOLDOWN 10 s, 3rd BLOCKED (saved) until
//                    the master card or the dashboard. Mode: HOME <-> AWAY (home_mode)
// =========================================================
#pragma once
#include <Arduino.h>

// Read-only snapshot for the dashboard and Telegram (safe from any task)
struct SecurityStatus {
  const char* door;       // "LOCKED", "OPEN", "CLOSING"
  const char* security;   // "NORMAL", "COOLDOWN", "BLOCKED"
  uint8_t     triesLeft;  // before the system blocks
};

void           security_begin();
SecurityStatus security_getStatus();
