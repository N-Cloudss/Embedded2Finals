#include "security.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../display/display_module.h"
#include "../auth/auth.h"
#include "../latch/latch.h"
#include "../feedback/feedback.h"
#include <ctype.h>
#include <string.h>

namespace {

enum class State : uint8_t { Locked, EnteringPin, Unlocked, Denied };

State    state          = State::Locked;
char     pinBuf[PIN_MAX_LEN + 1] = {0};
uint8_t  pinLen         = 0;
uint32_t ticksLeft      = 0;    // countdown for the current state (0 = none)
uint8_t  failedAttempts = 0;

const char* stateName(State s) {
  switch (s) {
    case State::Locked:      return "LOCKED";
    case State::EnteringPin: return "ENTERING_PIN";
    case State::Unlocked:    return "UNLOCKED";
    case State::Denied:      return "DENIED";
  }
  return "?";
}

uint8_t secondsLeft() {
  return (ticksLeft + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;   // round up
}

void clearPin() {
  memset(pinBuf, 0, sizeof(pinBuf));
  pinLen = 0;
}

// Translate the current state into "what the OLED should show"
void refreshDisplay() {
  DisplayModel m;
  switch (state) {
    case State::Locked:
      m.screen = Screen::Idle;
      break;
    case State::EnteringPin:
      m.screen    = Screen::PinEntry;
      m.pinLength = pinLen;
      break;
    case State::Unlocked:
      m.screen      = Screen::Granted;
      m.secondsLeft = secondsLeft();
      break;
    case State::Denied:
      m.screen         = Screen::Denied;
      m.failedAttempts = failedAttempts;
      break;
  }
  display_show(m);
}

void enterState(State next, uint32_t durationMs) {
  Serial.printf("[SEC] %s -> %s\n", stateName(state), stateName(next));
  state     = next;
  ticksLeft = durationMs / TICK_PERIOD_MS;
  refreshDisplay();
}

void submitPin() {
  if (pinLen < PIN_MIN_LEN) {
    Serial.println("[SEC] PIN too short, keep typing");
    return;
  }
  bool ok = auth_checkPin(pinBuf);
  clearPin();   // never keep the PIN in memory longer than needed

  if (ok) {
    failedAttempts = 0;
    feedback_play(Sound::Success);
    latch_unlock();
    enterState(State::Unlocked, UNLOCK_DURATION_MS);
  } else {
    failedAttempts++;
    feedback_play(Sound::Fail);
    // TODO (lockout feature): if failedAttempts >= MAX_ATTEMPTS -> State::Lockout
    enterState(State::Denied, DENIED_MESSAGE_MS);
  }
}

void handleKey(char key) {
  Serial.printf("[SEC] key '%c'\n", key);
  feedback_play(Sound::KeyBeep);   // every press gets a click, even if ignored

  switch (state) {
    case State::Locked:
      if (isdigit((unsigned char)key)) {          // first digit starts PIN entry
        clearPin();
        pinBuf[pinLen++] = key;
        enterState(State::EnteringPin, PIN_ENTRY_MAX_MS);   // fixed limit, later keys don't reset it
      }
      break;

    case State::EnteringPin:
      if (isdigit((unsigned char)key)) {
        if (pinLen < PIN_MAX_LEN) pinBuf[pinLen++] = key;
        refreshDisplay();
      } else if (key == '*') {                      // backspace, or cancel if empty
        if (pinLen > 0) {
          pinBuf[--pinLen] = '\0';
          refreshDisplay();
        } else {
          enterState(State::Locked, 0);
        }
      } else if (key == '#') {
        submitPin();
      }
      break;

    case State::Unlocked:
    case State::Denied:
      break;   // keys ignored while a message is showing
  }
}

void handleTick() {
  if (ticksLeft == 0) return;
  ticksLeft--;

  if (ticksLeft == 0) {          // countdown finished
    switch (state) {
      case State::EnteringPin:
        Serial.printf("[SEC] PIN entry expired (%lu s limit)\n", (unsigned long)(PIN_ENTRY_MAX_MS / 1000));
        clearPin();                    // not a failed attempt: nothing was submitted
        enterState(State::Locked, 0);
        break;
      case State::Unlocked:
        latch_lock();
        enterState(State::Locked, 0);
        break;
      case State::Denied:
        enterState(State::Locked, 0);
        break;
      default:
        break;
    }
  } else if (ticksLeft % TICKS_PER_SECOND == 0 &&
             state == State::Unlocked) {
    refreshDisplay();            // update the countdown once per second
  }
}

void securityTask(void*) {
  refreshDisplay();              // show the idle screen
  Event e;
  for (;;) {
    if (!eventBus_receive(e)) continue;
    switch (e.type) {
      case EventType::Key:  handleKey((char)e.data); break;
      case EventType::Tick: handleTick();            break;
    }
  }
}

}  // namespace

void security_begin() {
  xTaskCreatePinnedToCore(securityTask, "security", TASK_STACK_SECURITY, nullptr,
                          TASK_PRIO_SECURITY, nullptr, APP_CORE);
}
