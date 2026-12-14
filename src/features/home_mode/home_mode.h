// =========================================================
//  home_mode - HOME / AWAY mode, saved in Preferences
//  Feature: 7 HOME/AWAY mode
//  Module : M5 Nonvolatile storage, M3 Multitasking
//  Flow   : any task (security, dashboard, Telegram) calls setAway/setHome -> saved
//           -> ModeChanged event -> security redraws. HOME = someone is home,
//           AWAY = master and guest both left.
// =========================================================
#pragma once
#include <Arduino.h>

enum class Mode : uint8_t { Home, Away };

// Who changed the mode: printed on Serial and written to the access log
enum class ModeSource : uint8_t { Keypad, MasterUnlock, Telegram, Dashboard };

void        homeMode_begin();                     // restore the saved mode (after storage_begin)
bool        homeMode_isAway();
void        homeMode_setAway(ModeSource source);  // no-op if already AWAY
void        homeMode_setHome(ModeSource source);  // no-op if already HOME
const char* homeMode_sourceName(ModeSource source);
