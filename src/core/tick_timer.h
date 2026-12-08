// =============================================================
//  tick_timer  -  PERIODIC INTERRUPT (hardware timer)
//  Fires every TICK_PERIOD_MS and posts EventType::Tick.
//  All countdowns (unlock time, later lockout cooldown and
//  door auto-close) are counted from these ticks.
// =============================================================
#pragma once

void tickTimer_begin();
