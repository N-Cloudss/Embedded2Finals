// =========================================================
//  keypad_module - 4x4 membrane keypad read through a PCF8574 I2C expander
//  Feature: 1 PIN unlock
//  Module : M1 External interfacing, M3 Multitasking
//  Flow   : keypad task scans the matrix every KEYPAD_POLL_MS -> debounce + second scan
//           -> EventType::Key (one per press). Optional INT pin wakes the task early.
//           Wiring: keypad pins 1-4 (rows) -> P0..P3, pins 5-8 (cols) -> P4..P7
// =========================================================
#pragma once

bool keypad_begin();   // false if the PCF8574 is not found
