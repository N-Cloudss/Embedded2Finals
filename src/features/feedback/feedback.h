// =============================================================
//  feedback  -  sound (and later RGB LED) feedback, Feature 5
//
//  Passive buzzer on a LEDC PWM channel. Other modules call
//  feedback_play(); it only queues the request and returns, so
//  the security task never waits for a melody to finish. The
//  feedback task plays the notes one after another.
// =============================================================
#pragma once
#include <Arduino.h>

enum class Sound : uint8_t {
  KeyBeep,   // short click on every key press
  Success,   // rising tones: access granted
  Fail,      // low falling tones: wrong PIN
};

void feedback_begin();
void feedback_play(Sound s);   // non-blocking; dropped if the queue is full
