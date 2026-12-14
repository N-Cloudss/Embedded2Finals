// =========================================================
//  rfid - RC522 card reader over SPI
//  Feature: 2 RFID unlock with roles
//  Module : M1 External interfacing (SPI), M3 Multitasking
//  Flow   : rfid task polls every RFID_POLL_MS -> UID as hex -> EventType::Card.
//           The same card again within RFID_REPEAT_MS is ignored (holding = one tap).
// =========================================================
#pragma once

bool rfid_begin();   // false if the RC522 does not answer on SPI
