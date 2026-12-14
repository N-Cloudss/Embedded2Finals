// =========================================================
//  feedback - RGB status LED + passive buzzer, both on LEDC PWM, driven by one task
//  Feature: 5 Buzzer + RGB status LED (includes 12)
//  Module : M6 PWM, M3 Multitasking, M2 Watchdog
//  Flow   : security calls feedback_setDoor / feedback_play / feedback_denied -> queue
//           -> feedback task (10 ms step): next note when its time is up + next LED
//           brightness (fade, breathing, blink). Sound and light never pause each other.
// =========================================================
#pragma once
#include <Arduino.h>

enum class Sound : uint8_t {
  KeyBeep,    // short click on every key press
  CardBeep,   // quick two-tone chirp when a card is read
  Success,    // rising tones: access granted / door opened
  Fail,       // low falling tones: wrong PIN / unknown card / rejected
  Blocked,    // long two-tone warning: system BLOCKED
  Tick,       // soft beep, once per second before auto-close
  DoorClose,  // short low two-tone: the door starts closing
};

// What the RGB LED shows. security decides; feedback only draws it.
enum class DoorLed : uint8_t {
  Locked,   // steady red
  Open,     // steady green (fades in from red)
  Closing,  // blue "breathing" while the servo closes
  Blocked,  // red blinking until unblocked
};

void feedback_begin();              // LED self-test (R, G, B) + buzzer self-test
void feedback_play(Sound s);        // non-blocking; dropped if the queue is full
void feedback_setDoor(DoorLed d);   // non-blocking; fades smoothly to the new colour
void feedback_denied();             // Fail tone + two quick red blinks, then back to the door colour
