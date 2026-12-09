// =============================================================
//  auth  -  "who is this PIN / card, and may they enter now?"
//
//  Users come from users.json in LittleFS (loaded once at boot):
//    { "uid": "A1B2C3D4", "name": "Owner", "role": "master", "pin": "1234" }
//    { ..., "role": "guest", "hours": "08:00-17:00" }
//  A PIN carries the same role as its owner's card.
//  auth only answers questions; security decides what happens.
// =============================================================
#pragma once
#include <Arduino.h>
#include "../../config/config.h"

enum class Role : uint8_t { None, Master, Guest };   // None = unknown PIN/card

struct AuthResult {
  Role role       = Role::None;
  bool scheduleOk = true;                // false only for a guest outside its hours
  char name[USER_NAME_LEN + 1] = "";
  char hours[16]  = "";                  // "08:00-17:00" for guests, "" otherwise
};

bool       auth_begin();                       // false if users.json is missing/invalid (built-in defaults used)
bool       auth_usersFromFile();               // true = users.json from LittleFS, false = built-in demo users
uint8_t    auth_userCount();
AuthResult auth_checkPin(const char* pin);
AuthResult auth_checkCard(const char* uid);    // uid as hex, any letter case
