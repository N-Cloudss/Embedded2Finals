// =============================================================
//  tick_timer  -  PERIODIC INTERRUPT (hardware timer)
//  Fires every TICK_PERIOD_MS and posts EventType::Tick.
//  All countdowns (PIN timeout, unlock time, later lockout and
//  alarm delays) are counted from these ticks.
// =============================================================
#pragma once

void tickTimer_begin();
