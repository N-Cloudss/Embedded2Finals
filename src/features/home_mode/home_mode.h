// =============================================================
//  home_mode  -  HOME / AWAY mode (Feature 7)
//
//  HOME = someone is home. AWAY = master and guest both left.
//  The mode is saved in Preferences, so it survives a reboot.
//
//  Any task may call the setters (keypad flow in security now,
//  Telegram / dashboard in Feature 8). They save the mode and
//  post a ModeChanged event, so the security task redraws the
//  OLED: the core logic never needs to know who changed it.
// =============================================================
#pragma once
#include <Arduino.h>

enum class Mode : uint8_t { Home, Away };

// Who changed the mode: printed on Serial, later written to the access log
enum class ModeSource : uint8_t { Keypad, MasterUnlock, Telegram, Dashboard };

void        homeMode_begin();                     // restore the saved mode (after storage_begin)
Mode        homeMode_get();
bool        homeMode_isAway();
void        homeMode_setAway(ModeSource source);  // no-op if already AWAY
void        homeMode_setHome(ModeSource source);  // no-op if already HOME
const char* homeMode_sourceName(ModeSource source);
