// =============================================================
//  storage  -  NONVOLATILE STORAGE
//  LittleFS : files uploaded from data/ (users.json, later the
//             access log and dashboard files).
//  Preferences (NVS): small flags that must survive a reboot,
//             e.g. "blocked" so a power cycle cannot bypass the
//             lockout.
// =============================================================
#pragma once
#include <Arduino.h>

bool storage_begin();                                   // mounts LittleFS; false if it failed
bool storage_loadFlag(const char* key, bool fallback);  // read a saved bool
void storage_saveFlag(const char* key, bool value);     // write it (survives reboot)
void storage_loadString(const char* key, char* out, size_t size);  // "" if missing
void storage_saveString(const char* key, const char* value);
