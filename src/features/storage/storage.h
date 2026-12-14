// =========================================================
//  storage - nonvolatile storage: LittleFS files + Preferences (NVS) values
//  Feature: 2, 4, 7, 8, 10 (users, block state, mode, log, firmware version)
//  Module : M5 Nonvolatile storage
//  Flow   : LittleFS: files uploaded from data/ (users.json, dashboard) + access log.
//           Preferences: small values that must survive a reboot (blocked, away, pir_off, fw_ver).
// =========================================================
#pragma once
#include <Arduino.h>

bool storage_begin();                                   // mounts LittleFS; false if it failed
bool storage_loadFlag(const char* key, bool fallback);  // read a saved bool
void storage_saveFlag(const char* key, bool value);     // write it (survives reboot)
void storage_loadString(const char* key, char* out, size_t size);  // "" if missing
void storage_saveString(const char* key, const char* value);
