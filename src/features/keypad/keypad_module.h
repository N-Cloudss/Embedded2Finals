// =============================================================
//  keypad_module  -  4x4 membrane keypad through a PCF8574
//
//  Flow:  key pressed -> PCF8574 INT goes LOW
//         -> EXTERNAL INTERRUPT on GPIO 32 wakes the keypad task
//         -> task scans the matrix over I2C (debounced)
//         -> posts EventType::Key to the event bus
//
//  Wiring: keypad pins 1-4 (rows) -> P0..P3
//          keypad pins 5-8 (cols) -> P4..P7
// =============================================================
#pragma once

bool keypad_begin();   // false if the PCF8574 is not found
