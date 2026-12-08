// =============================================================
//  auth  -  "is this PIN correct?"
//  Feature 1: compares with MASTER_PIN from config.h.
//  Feature 2: same function, but looks up users.json in LittleFS
//             and checks the PIN of the scanned RFID card.
// =============================================================
#pragma once

bool auth_checkPin(const char* pin);
