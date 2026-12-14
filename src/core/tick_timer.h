// =========================================================
//  tick_timer - hardware timer interrupt that posts a Tick event every 100 ms
//  Feature: 1, 3, 4, 7 (PIN entry limit, auto-close, cooldown, AWAY prompt)
//  Module : M1 External interfacing (interrupt), M3 Multitasking
//  Flow   : timer ISR -> EventType::Tick -> security counts its countdowns
// =========================================================
#pragma once

void tickTimer_begin();
