// =============================================================
//  light  -  master light (white LED, PWM) + PIR motion sensor
//
//  PIR task : polls HC-SR501 OUT every PIR_POLL_MS (ignored for
//             PIR_WARMUP_MS after boot). Posts EventType::Motion
//             only when the level changes (1 = start, 0 = stop),
//             because OUT stays HIGH as long as motion continues.
//  Light task: security calls light_onMotion(); the task fades the
//             LED in, keeps it on while there is motion, and fades
//             it out MASTER_LIGHT_ON_MS after the motion stopped.
//             Posts EventType::LightChanged on ON / fully OFF.
//  Works the same in every door / lockout state.
//  The PIR can be switched off (dashboard): no motion is reported,
//  the light fades out and stays off. Saved in Preferences.
// =============================================================
#pragma once

void light_begin();                    // after storage_begin (reads the saved PIR setting)
void light_onMotion(bool active);      // non-blocking; from the security task
bool light_isOn();                     // true from fade-in start until fully faded out
void light_setPirEnabled(bool on);     // off = ignore motion + fade the light out
bool light_pirEnabled();
