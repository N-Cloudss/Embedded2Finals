// =========================================================
//  latch - SG90 servo used as the automatic door motor
//  Feature: 3 Servo door + door button
//  Module : M6 PWM (servo), M3 Multitasking
//  Flow   : the servo angle IS the door position (0 deg = shut and locked, 90 = open).
//           Calls return at once; the door task sweeps step by step and posts
//           DoorClosed at 0 deg. A new command interrupts a sweep (re-open while closing).
// =========================================================
#pragma once

void latch_begin();      // servo straight to closed (position unknown at power-up)
void latch_unlock();     // sweep open (fast)
void latch_lock();       // sweep closed (slow), then post DoorClosed
