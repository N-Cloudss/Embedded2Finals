// =============================================================
//  keypad_module  -  4x4 membrane keypad through a PCF8574
//
//  Flow:  keypad task scans the matrix over I2C every KEYPAD_POLL_MS
//         -> new press is debounced and confirmed by a second scan
//         -> posts EventType::Key to the event bus (one per press)
//
//  INT pin is optional (KEYPAD_USE_INT in config.h). If wired, the
//  PCF8574 INT -> GPIO 21 interrupt wakes the task early and the
//  poll timeout only acts as a backup.
//
//  Wiring: keypad pins 1-4 (rows) -> P0..P3
//          keypad pins 5-8 (cols) -> P4..P7
// =============================================================
#pragma once

bool keypad_begin();   // false if the PCF8574 is not found
