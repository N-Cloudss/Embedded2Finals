// =============================================================
//  display_module  -  SSD1306 OLED, owned by its own task
//
//  Other modules never draw directly. They fill a DisplayModel
//  ("what to show") and call display_show(). The display task
//  draws it. New features add new Screen values here.
// =============================================================
#pragma once
#include <Arduino.h>

enum class Screen : uint8_t {
  Boot,
  Idle,       // door closed + locked, waiting for a card or PIN
  PinEntry,   // typing PIN
  ConfirmAway,// 'A' pressed: only the master card sets AWAY (Feature 7)
  Open,       // door open; line1 = who, line2 = note; secondsLeft > 0 = auto-close countdown
  Closing,    // servo sweeping shut
  Message,    // title + 2 lines, e.g. WRONG PIN / UNKNOWN CARD / Outside schedule
  Cooldown,   // 2nd failure: title = reason, countdown + tries left
  Blocked,    // 3rd failure: only the master card helps
  Updating,   // OTA firmware upload: title + progress bar (Feature 10)
};

struct DisplayModel {
  Screen  screen      = Screen::Boot;
  uint8_t pinLength   = 0;    // digits typed so far
  uint8_t secondsLeft = 0;    // countdown shown on screen (0 = none)
  uint8_t triesLeft   = 0;    // before the system blocks
  uint8_t progress    = 0;    // OTA percent (Updating screen)
  bool    lightOn     = false;// master light state, shown on the idle screen
  bool    pirEnabled  = true; // false = PIR switched off on the dashboard (crossed bulb)
  bool    away        = false;// HOME/AWAY mode, shown on the idle screen
  bool    wifi        = false;// Wi-Fi connected, shown on the idle screen
  bool    demoUsers   = false;// users.json missing: built-in demo users in use
  char    clock[6]    = "--:--"; // NTP time "HH:MM" (Feature 8)
  char    title[16]   = "";   // big line (falls back to small text if too wide)
  char    line1[22]   = "";   // 21 characters fit one OLED line at text size 1
  char    line2[22]   = "";
};

bool display_begin();                       // false if the OLED is not found
void display_show(const DisplayModel& m);   // thread-safe, returns immediately
