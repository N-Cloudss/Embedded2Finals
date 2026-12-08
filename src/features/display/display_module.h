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
  Idle,       // locked, waiting for input
  PinEntry,   // typing PIN
  Granted,    // unlocked
  Denied,     // wrong PIN
};

struct DisplayModel {
  Screen  screen         = Screen::Boot;
  uint8_t pinLength      = 0;   // digits typed so far
  uint8_t secondsLeft    = 0;   // countdown shown on screen
  uint8_t secondsTotal   = 0;   // for the progress bar
  uint8_t failedAttempts = 0;
};

bool display_begin();                       // false if the OLED is not found
void display_show(const DisplayModel& m);   // thread-safe, returns immediately
