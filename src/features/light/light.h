// =========================================================
//  light - master light (white LED, PWM fade) switched by a PIR motion sensor
//  Feature: 6 Master light (PIR)
//  Module : M1 External interfacing (PIR), M6 PWM, M3 Multitasking, M5 NVS
//  Flow   : pir task polls OUT (ignored during warm-up) -> Motion event on each edge
//           -> security -> light_onMotion() -> light task fades in, keeps it on, fades out
//           MASTER_LIGHT_ON_MS after the motion stopped. Works in every door/lockout state.
//           The PIR can be switched off from the dashboard (saved in Preferences).
// =========================================================
#pragma once

void light_begin();                    // after storage_begin (reads the saved PIR setting)
void light_onMotion(bool active);      // non-blocking; from the security task
bool light_isOn();                     // true from fade-in start until fully faded out
void light_setPirEnabled(bool on);     // off = ignore motion + fade the light out
bool light_pirEnabled();
