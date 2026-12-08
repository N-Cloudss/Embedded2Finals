#include "security.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../display/display_module.h"
#include "../auth/auth.h"
#include "../latch/latch.h"
#include "../feedback/feedback.h"
#include "../storage/storage.h"
#include "../light/light.h"
#include <ctype.h>
#include <string.h>

namespace {

// Locked = door shut and locked (servo at 0 deg). Open/Closing follow the servo.
enum class State : uint8_t { Locked, EnteringPin, Open, Closing, Message, Cooldown, Blocked };
enum class Method : uint8_t { Pin, Card };

constexpr const char* PREF_BLOCKED = "blocked";   // Preferences key: survives reboot

State    state        = State::Locked;
State    afterMessage = State::Locked;   // where a Message returns when it times out
bool     blocked      = false;           // BLOCKED stays true under a Message overlay too
uint8_t  failures     = 0;               // wrong PINs + unknown cards since the last success
char     pinBuf[PIN_MAX_LEN + 1] = {0};
uint8_t  pinLen       = 0;
uint32_t ticksLeft    = 0;               // countdown for the current state (0 = none)

// Text for the next screen (Open / Message / Cooldown)
char textTitle[16];
char textLine1[22];
char textLine2[22];

const char* stateName(State s) {
  switch (s) {
    case State::Locked:      return "LOCKED";
    case State::EnteringPin: return "ENTERING_PIN";
    case State::Open:        return "OPEN";
    case State::Closing:     return "CLOSING";
    case State::Message:     return "MESSAGE";
    case State::Cooldown:    return "COOLDOWN";
    case State::Blocked:     return "BLOCKED";
  }
  return "?";
}

uint8_t secondsLeft() {
  return (ticksLeft + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;   // round up
}

uint8_t triesLeft() {
  return failures >= FAILS_BEFORE_BLOCK ? 0 : FAILS_BEFORE_BLOCK - failures;
}

void clearPin() {
  memset(pinBuf, 0, sizeof(pinBuf));
  pinLen = 0;
}

void setText(const char* title, const char* line1, const char* line2) {
  strlcpy(textTitle, title, sizeof(textTitle));
  strlcpy(textLine1, line1, sizeof(textLine1));
  strlcpy(textLine2, line2, sizeof(textLine2));
}

// Translate the current state into "what the OLED should show"
void refreshDisplay() {
  DisplayModel m;
  strlcpy(m.title, textTitle, sizeof(m.title));
  strlcpy(m.line1, textLine1, sizeof(m.line1));
  strlcpy(m.line2, textLine2, sizeof(m.line2));
  m.triesLeft   = triesLeft();
  m.lightOn     = light_isOn();
  // Countdown only where it is shown: cooldown, and the last seconds before auto-close
  bool closeWarning = state == State::Open && ticksLeft <= DOOR_CLOSE_WARN_MS / TICK_PERIOD_MS;
  if (state == State::Cooldown || closeWarning) m.secondsLeft = secondsLeft();

  switch (state) {
    case State::Locked:      m.screen = Screen::Idle;     break;
    case State::EnteringPin: m.screen = Screen::PinEntry; m.pinLength = pinLen; break;
    case State::Open:        m.screen = Screen::Open;     break;
    case State::Closing:     m.screen = Screen::Closing;  break;
    case State::Message:     m.screen = Screen::Message;  break;
    case State::Cooldown:    m.screen = Screen::Cooldown; break;
    case State::Blocked:     m.screen = Screen::Blocked;  break;
  }
  display_show(m);
}

void enterState(State next, uint32_t durationMs) {
  Serial.printf("[SEC] %s -> %s\n", stateName(state), stateName(next));
  state     = next;
  ticksLeft = durationMs / TICK_PERIOD_MS;
  refreshDisplay();
}

void showMessage(const char* title, const char* line1, const char* line2, State after) {
  setText(title, line1, line2);
  afterMessage = after;
  enterState(State::Message, MESSAGE_MS);
}

// ---------------- door (Feature 3) ----------------
void openDoor(const char* who, const char* note) {
  latch_unlock();                          // servo sweeps open in the door task
  setText("", who, note);
  enterState(State::Open, DOOR_AUTO_CLOSE_MS);   // stays open until button or auto-close
}

void closeDoor() {
  latch_lock();                            // LOCKED only once the servo reports DoorClosed
  enterState(State::Closing, 0);
}

// ---------------- lockout (Feature 4) ----------------
void setBlocked(bool on) {
  blocked = on;
  storage_saveFlag(PREF_BLOCKED, on);   // a reboot must not clear the block
}

void registerFailure(const char* reason, const char* detail) {
  failures++;
  Serial.printf("[SEC] failure %u/%u: %s %s\n", failures, FAILS_BEFORE_BLOCK, reason, detail);

  if (failures >= FAILS_BEFORE_BLOCK) {
    setBlocked(true);
    feedback_play(Sound::Blocked);
    Serial.println("[SEC] ALERT: system BLOCKED");   // Feature 8 sends this to Telegram
    enterState(State::Blocked, 0);                     // no time limit
  } else if (failures >= FAILS_BEFORE_COOLDOWN) {
    feedback_play(Sound::Fail);
    setText(reason, detail, "");
    enterState(State::Cooldown, COOLDOWN_MS);
  } else {
    feedback_play(Sound::Fail);
    char tries[22];
    snprintf(tries, sizeof(tries), "%u tries left", triesLeft());
    showMessage(reason, detail[0] ? detail : tries, detail[0] ? tries : "", State::Locked);
  }
}

// ---------------- access decisions ----------------
void grantAccess(const AuthResult& user, Method how, bool wasBlocked) {
  failures = 0;                         // any success resets the counter
  feedback_play(Sound::Success);
  Serial.printf("[SEC] access granted: %s (%s, %s)\n", user.name,
                user.role == Role::Master ? "master" : "guest",
                how == Method::Card ? "card" : "PIN");

  char greet[22];
  snprintf(greet, sizeof(greet), wasBlocked ? "Unblocked: %s" : "Welcome, %s", user.name);
  openDoor(greet, "");
}

// One place decides for both PIN and card, so roles behave the same
void handleAccess(const AuthResult& user, Method how, const char* uid) {
  if (blocked) {
    // Only reachable with a card: the keypad is ignored while BLOCKED
    if (user.role == Role::Master) {
      setBlocked(false);
      Serial.println("[SEC] ALERT: system unblocked by master card");   // Feature 8: Telegram
      grantAccess(user, how, true);
    } else {
      feedback_play(Sound::Fail);
      char l1[22];
      if (user.role == Role::None) snprintf(l1, sizeof(l1), "UID %s", uid);
      else                         strlcpy(l1, "System is blocked", sizeof(l1));
      showMessage(user.role == Role::None ? "UNKNOWN CARD" : "MASTER ONLY", l1,
                  "Master card only", State::Blocked);
    }
    return;
  }

  if (user.role == Role::None) {
    if (how == Method::Card) {
      char l1[22];
      snprintf(l1, sizeof(l1), "UID %s", uid);
      Serial.printf("[SEC] unknown card UID: %s (add it to users.json)\n", uid);
      registerFailure("UNKNOWN CARD", l1);
    } else {
      registerFailure("WRONG PIN", "");
    }
    return;
  }

  if (!user.scheduleOk) {               // guest outside hours: refused, not a failure
    feedback_play(Sound::Fail);
    char l2[22];
    snprintf(l2, sizeof(l2), "Hours %s", user.hours);
    Serial.printf("[SEC] %s outside schedule (%s)\n", user.name, user.hours);
    showMessage("DENIED", "Outside schedule", l2, State::Locked);
    return;
  }

  grantAccess(user, how, false);
}

void submitPin() {
  if (pinLen < PIN_MIN_LEN) {
    Serial.println("[SEC] PIN too short, keep typing");
    return;
  }
  AuthResult user = auth_checkPin(pinBuf);
  clearPin();   // never keep the PIN in memory longer than needed
  handleAccess(user, Method::Pin, "");
}

void startPinEntry(char firstDigit) {
  clearPin();
  pinBuf[pinLen++] = firstDigit;
  enterState(State::EnteringPin, PIN_ENTRY_MAX_MS);   // fixed limit, later keys don't reset it
}

// ---------------- event handlers ----------------
void handleKey(char key) {
  Serial.printf("[SEC] key '%c'\n", key);
  feedback_play(Sound::KeyBeep);   // every press gets a click, even if ignored

  switch (state) {
    case State::Locked:
      if (isdigit((unsigned char)key)) startPinEntry(key);
      break;

    case State::Message:
      // After a 1st failure the user may retry at once: a digit skips the message
      if (afterMessage == State::Locked && isdigit((unsigned char)key)) startPinEntry(key);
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

    case State::Blocked:
      Serial.println("[SEC] keypad disabled while BLOCKED");
      break;

    case State::Open:
    case State::Closing:
    case State::Cooldown:
      break;   // keys ignored: door open or moving / waiting out the cooldown
  }
}

void handleCard(const char* uid) {
  feedback_play(Sound::CardBeep);  // every tap gets a chirp, even if ignored

  switch (state) {
    case State::Locked:
    case State::EnteringPin:
    case State::Message:           // a card may interrupt a message (also while BLOCKED)
    case State::Blocked:
      clearPin();
      handleAccess(auth_checkCard(uid), Method::Card, uid);
      break;

    case State::Cooldown:
      Serial.println("[SEC] cooldown active, card ignored");
      break;
    case State::Open:
    case State::Closing:
      break;                       // door open or moving
  }
}

void handleDoorButton() {
  switch (state) {
    case State::Open:
      Serial.println("[SEC] button: close door");
      closeDoor();
      break;

    case State::Closing:
      // Someone is in the doorway: reverse, like an automatic gate
      Serial.println("[SEC] button while closing: re-open");
      openDoor("Re-opened", "");
      break;

    default:
      // Exit from inside needs no PIN. Safety first: this works even when
      // BLOCKED, so nobody is ever locked in. The block itself stays.
      if (blocked) Serial.println("[SEC] WARNING: exit button used while BLOCKED (safety override)");
      else         Serial.println("[SEC] button: exit from inside");
      clearPin();
      feedback_play(Sound::KeyBeep);
      openDoor("Exit (button)", blocked ? "System still BLOCKED" : "");
      break;
  }
}

// ---------------- master light (Feature 6) ----------------
// Independent of door and lockout: motion is forwarded in every state.
void handleMotion(bool active) {
  light_onMotion(active);
  if (active) {
    Serial.println("[SEC] motion detected");
    // TODO (Feature 7 HOME/AWAY + Feature 8 Wi-Fi): if mode == AWAY and the
    //   last alert was more than 60 s ago -> Telegram "Motion detected".
  }
}

void handleLightChanged() {
  if (state == State::Locked) refreshDisplay();   // only the idle screen shows the bulb
}

void handleDoorClosed() {
  if (state != State::Closing) return;     // stale report: the door was re-opened meanwhile
  enterState(blocked ? State::Blocked : State::Locked, 0);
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
      case State::Open:
        Serial.printf("[SEC] door open %lu s: auto-close\n", (unsigned long)(DOOR_AUTO_CLOSE_MS / 1000));
        // TODO (Feature 8): Telegram "door was left open, closed automatically"
        closeDoor();
        break;
      case State::Message:
        enterState(afterMessage, 0);
        break;
      case State::Cooldown:
        enterState(State::Locked, 0);  // failures stays at 2: the next one blocks
        break;
      default:
        break;
    }
  } else if (ticksLeft % TICKS_PER_SECOND == 0) {
    bool closeWarning = state == State::Open && ticksLeft <= DOOR_CLOSE_WARN_MS / TICK_PERIOD_MS;
    if (closeWarning || state == State::Cooldown) refreshDisplay();   // countdown once per second
  }
}

void securityTask(void*) {
  // Restore the lockout first, so a power cycle cannot bypass it
  blocked = storage_loadFlag(PREF_BLOCKED, false);
  if (blocked) {
    failures = FAILS_BEFORE_BLOCK;
    state    = State::Blocked;
    Serial.println("[SEC] BLOCKED state restored from flash");
  }
  refreshDisplay();

  Event e;
  for (;;) {
    if (!eventBus_receive(e)) continue;
    switch (e.type) {
      case EventType::Key:          handleKey((char)e.data);   break;
      case EventType::Tick:         handleTick();              break;
      case EventType::Card:         handleCard(e.uid);         break;
      case EventType::DoorButton:   handleDoorButton();        break;
      case EventType::DoorClosed:   handleDoorClosed();        break;
      case EventType::Motion:       handleMotion(e.data != 0); break;
      case EventType::LightChanged: handleLightChanged();      break;
    }
  }
}

}  // namespace

void security_begin() {
  xTaskCreatePinnedToCore(securityTask, "security", TASK_STACK_SECURITY, nullptr,
                          TASK_PRIO_SECURITY, nullptr, APP_CORE);
}
