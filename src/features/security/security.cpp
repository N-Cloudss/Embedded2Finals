// security - see security.h
#include "security.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../display/display_module.h"
#include "../auth/auth.h"
#include "../latch/latch.h"
#include "../feedback/feedback.h"
#include "../storage/storage.h"
#include "../light/light.h"
#include "../home_mode/home_mode.h"
#include "../access_log/access_log.h"
#include "../network/network.h"
#include "../telegram/telegram.h"
#include "../watchdog/watchdog.h"
#include "../ota/ota.h"
#include <time.h>
#include <ctype.h>
#include <string.h>

namespace {

// Locked = door shut and locked (servo at 0 deg). Open/Closing follow the servo.
// ConfirmAway = 'A' pressed, waiting for the master card (Feature 7).
enum class State : uint8_t { Locked, EnteringPin, ConfirmAway, Open, Closing, Message, Cooldown, Blocked };
enum class Method : uint8_t { Pin, Card };

constexpr const char* PREF_BLOCKED = "blocked";   // Preferences key: survives reboot

// state/blocked/failures are single bytes: the dashboard task may read them at any time
volatile State state  = State::Locked;
State    afterMessage = State::Locked;   // where a Message returns when it times out
volatile bool    blocked  = false;      // BLOCKED stays true under a Message overlay too
volatile uint8_t failures = 0;          // wrong PINs + unknown cards since the last success
char     pinBuf[PIN_MAX_LEN + 1] = {0};
uint8_t  pinLen       = 0;
uint32_t ticksLeft    = 0;               // countdown for the current state (0 = none)
bool     awayMotionAlerted = false;      // "motion while AWAY" sent at least once this AWAY period
uint32_t lastAwayMotionMs  = 0;          // when it was last sent (rate limit)
int      shownMinute       = -1;         // idle clock: redraw when the minute changes
uint8_t  clockTicks        = 0;
// Firmware update (Feature 10): an overlay on top of the door state, so the
// door can still close / the exit button still works while it runs
volatile bool updating = false;
uint8_t  otaPercent        = 0;
const char* otaTitle       = "UPDATING";
const char* otaLine        = "Do not power off";

// Text for the next screen (Open / Message / Cooldown)
char textTitle[16];
char textLine1[22];
char textLine2[22];

const char* stateName(State s) {
  switch (s) {
    case State::Locked:      return "LOCKED";
    case State::EnteringPin: return "ENTERING_PIN";
    case State::ConfirmAway: return "CONFIRM_AWAY";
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

// RGB LED (Feature 5): what the door does wins; otherwise BLOCKED blinks red.
// Called from refreshDisplay, so keypad, card, button, web and Telegram
// all reach the LED through the same path.
DoorLed lastLed = DoorLed::Locked;
void updateLed() {
  DoorLed d = state == State::Open    ? DoorLed::Open
            : state == State::Closing ? DoorLed::Closing
            : blocked                 ? DoorLed::Blocked
                                      : DoorLed::Locked;
  if (d == lastLed) return;            // only changes go to the feedback queue
  lastLed = d;
  feedback_setDoor(d);
}

// Translate the current state into "what the OLED should show"
void refreshDisplay() {
  updateLed();
  DisplayModel m;
  strlcpy(m.title, textTitle, sizeof(m.title));
  strlcpy(m.line1, textLine1, sizeof(m.line1));
  strlcpy(m.line2, textLine2, sizeof(m.line2));
  m.triesLeft   = triesLeft();
  m.lightOn     = light_isOn();
  m.pirEnabled  = light_pirEnabled();
  m.away        = homeMode_isAway();
  m.wifi        = network_isConnected();
  m.demoUsers   = !auth_usersFromFile();
  struct tm t;
  if (getLocalTime(&t, 0)) {
    snprintf(m.clock, sizeof(m.clock), "%02d:%02d", t.tm_hour, t.tm_min);
    shownMinute = t.tm_min;
  }
  // Countdown only where it is shown: cooldown, and the last seconds before auto-close
  bool closeWarning = state == State::Open && ticksLeft <= DOOR_CLOSE_WARN_MS / TICK_PERIOD_MS;
  if (state == State::Cooldown || closeWarning) m.secondsLeft = secondsLeft();

  if (updating) {                      // the update screen covers every state
    m.screen   = Screen::Updating;
    m.progress = otaPercent;
    strlcpy(m.title, otaTitle, sizeof(m.title));
    strlcpy(m.line1, otaLine, sizeof(m.line1));
    display_show(m);
    return;
  }

  switch (state) {
    case State::Locked:      m.screen = Screen::Idle;     break;
    case State::EnteringPin: m.screen = Screen::PinEntry; m.pinLength = pinLen; break;
    case State::ConfirmAway: m.screen = Screen::ConfirmAway; break;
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

void showMessage(const char* title, const char* line1, const char* line2, State after,
                 uint32_t durationMs = MESSAGE_MS) {
  setText(title, line1, line2);
  afterMessage = after;
  enterState(State::Message, durationMs);
}

LogMethod logMethod(Method how) { return how == Method::Card ? LogMethod::Card : LogMethod::Pin; }

// ---------------- door (Feature 3) ----------------
void openDoor(const char* who, const char* note) {
  latch_unlock();                          // servo sweeps open in the door task
  setText("", who, note);
  enterState(State::Open, DOOR_AUTO_CLOSE_MS);   // stays open until button or auto-close
}

void closeDoor(LogMethod cause, const char* note) {
  accessLog_add(cause, "-", "CLOSE", note);
  feedback_play(Sound::DoorClose);
  latch_lock();                            // LOCKED only once the servo reports DoorClosed
  enterState(State::Closing, 0);
}

// ---------------- lockout (Feature 4) ----------------
void setBlocked(bool on) {
  blocked = on;
  storage_saveFlag(PREF_BLOCKED, on);   // [M5 NVS] a reboot must not clear the block
}

void registerFailure(Method how, const char* reason, const char* detail) {
  failures = failures + 1;   // (volatile: no ++)
  Serial.printf("[SEC] failure %u/%u: %s %s\n", failures, FAILS_BEFORE_BLOCK, reason, detail);
  char note[40];
  snprintf(note, sizeof(note), "%s %s", reason, detail);
  accessLog_add(logMethod(how), "-", "DENIED", note);

  if (failures >= FAILS_BEFORE_BLOCK) {
    setBlocked(true);
    feedback_play(Sound::Blocked);
    Serial.println("[SEC] ALERT: system BLOCKED");
    accessLog_add(LogMethod::System, "-", "BLOCKED", "3 failures");
    telegram_send("\xF0\x9F\x94\x92 System BLOCKED: 3 failed attempts.\n"
                  "Keypad and guest cards are disabled. Unblock with the master card or the dashboard.",
                  TgButtons::StatusOnly);
    enterState(State::Blocked, 0);                     // no time limit
  } else if (failures >= FAILS_BEFORE_COOLDOWN) {
    feedback_denied();
    setText(reason, detail, "");
    enterState(State::Cooldown, COOLDOWN_MS);
  } else {
    feedback_denied();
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

  // HOME/AWAY: master coming home ends AWAY, a guest does not
  const char* note = "";
  const char* logNote = wasBlocked ? "unblocked by master card" : "";
  if (homeMode_isAway()) {
    if (user.role == Role::Master) {
      homeMode_setHome(ModeSource::MasterUnlock);
      note = "Welcome home";
    } else {
      Serial.printf("[SEC] Guest entered while AWAY: %s\n", user.name);
      logNote = "guest entered while AWAY";
      char msg[80];
      snprintf(msg, sizeof(msg), "\xF0\x9F\x9A\xAA Guest %s entered while AWAY (mode stays AWAY).", user.name);
      telegram_send(msg, TgButtons::StatusOnly);
      note = "Mode stays AWAY";
    }
  }

  accessLog_add(logMethod(how), user.name, wasBlocked ? "UNBLOCKED" : "GRANTED", logNote);

  char greet[22];
  snprintf(greet, sizeof(greet), wasBlocked ? "Unblocked: %s" : "Welcome, %s", user.name);
  openDoor(greet, note);
}

// 'A' then a card: only the master CARD may switch the house to AWAY.
// A PIN is not accepted (it can be watched or guessed; the card proves the
// owner is physically there). An unknown card counts as a lockout failure.
void handleAwayConfirm(const AuthResult& user, const char* uid) {
  if (user.role == Role::None) {
    char l1[22];
    snprintf(l1, sizeof(l1), "UID %s", uid);
    registerFailure(Method::Card, "UNKNOWN CARD", l1);
    return;
  }

  if (user.role != Role::Master) {        // guest: refused, not a failure
    feedback_denied();
    Serial.printf("[SEC] %s tried to set AWAY: master only\n", user.name);
    accessLog_add(LogMethod::Card, user.name, "DENIED", "AWAY needs the master card");
    showMessage("MASTER ONLY", "Guests cannot", "set AWAY mode", State::Locked);
    return;
  }

  failures = 0;                           // a valid master credential is a success
  feedback_play(Sound::Success);
  homeMode_setAway(ModeSource::Keypad);
  showMessage("AWAY MODE", "House is now AWAY", "Master unlock = HOME", State::Locked);
}

// One place decides for both PIN and card, so roles behave the same
void handleAccess(const AuthResult& user, Method how, const char* uid) {
  if (blocked) {
    // Only reachable with a card: the keypad is ignored while BLOCKED
    if (user.role == Role::Master) {
      setBlocked(false);
      Serial.println("[SEC] ALERT: system unblocked by master card");
      char msg[80];
      snprintf(msg, sizeof(msg), "\xF0\x9F\x94\x93 System unblocked by %s (master card).", user.name);
      telegram_send(msg, TgButtons::None);
      grantAccess(user, how, true);
    } else {
      feedback_denied();
      accessLog_add(logMethod(how), user.role == Role::None ? "-" : user.name, "DENIED",
                    user.role == Role::None ? "unknown card while BLOCKED" : "system BLOCKED");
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
      registerFailure(how, "UNKNOWN CARD", l1);
    } else {
      registerFailure(how, "WRONG PIN", "");
    }
    return;
  }

  if (!user.scheduleOk) {               // guest outside hours: refused, not a failure
    feedback_denied();
    char l2[22];
    snprintf(l2, sizeof(l2), "Hours %s", user.hours);
    Serial.printf("[SEC] %s outside schedule (%s)\n", user.name, user.hours);
    accessLog_add(logMethod(how), user.name, "DENIED", "outside schedule");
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

void startAwayConfirm() {
  clearPin();
  Serial.println("[SEC] A pressed: waiting for the master card to set AWAY");
  enterState(State::ConfirmAway, AWAY_CONFIRM_MS);    // fixed 10 s, keys don't extend it
}

// PIN entry keys: digits, '*' backspace/cancel, '#' submit
void editPin(char key) {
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
}

// ---------------- event handlers ----------------
void handleKey(char key) {
  if (updating) { Serial.println("[SEC] key ignored: firmware update running"); return; }
  feedback_play(Sound::KeyBeep);   // every press gets a click, even if ignored

  switch (state) {
    case State::Locked:
      if (isdigit((unsigned char)key)) {
        startPinEntry(key);
      } else if (key == KEY_AWAY) {
        if (homeMode_isAway()) showMessage("ALREADY AWAY", "Master unlock", "switches to HOME", State::Locked);
        else                   startAwayConfirm();
      }
      break;

    case State::Message:
      // After a 1st failure the user may retry at once: a digit skips the message
      if (afterMessage == State::Locked && isdigit((unsigned char)key)) startPinEntry(key);
      break;

    case State::EnteringPin:
      editPin(key);
      break;

    case State::ConfirmAway:          // card only: digits are ignored, '*' cancels
      if (key == '*') {
        Serial.println("[SEC] AWAY cancelled");
        enterState(State::Locked, 0);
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
  if (updating) { Serial.println("[SEC] card ignored: firmware update running"); return; }
  feedback_play(Sound::CardBeep);  // every tap gets a chirp, even if ignored

  switch (state) {
    case State::Locked:
    case State::EnteringPin:
    case State::Message:           // a card may interrupt a message (also while BLOCKED)
    case State::Blocked:
      clearPin();
      handleAccess(auth_checkCard(uid), Method::Card, uid);
      break;

    case State::ConfirmAway:
      handleAwayConfirm(auth_checkCard(uid), uid);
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
      closeDoor(LogMethod::Button, "button");
      break;

    case State::Closing:
      // Someone is in the doorway: reverse, like an automatic gate
      Serial.println("[SEC] button while closing: re-open");
      accessLog_add(LogMethod::Button, "-", "OPEN", "re-opened while closing");
      openDoor("Re-opened", "");
      break;

    default:
      // Exit from inside needs no PIN. Safety first: this works even when
      // BLOCKED, so nobody is ever locked in. The block itself stays.
      if (blocked) Serial.println("[SEC] WARNING: exit button used while BLOCKED (safety override)");
      else         Serial.println("[SEC] button: exit from inside");
      clearPin();
      feedback_play(Sound::KeyBeep);
      accessLog_add(LogMethod::Button, "-", "OPEN", blocked ? "exit while BLOCKED" : "exit from inside");
      openDoor("Exit (button)", blocked ? "System still BLOCKED" : "");
      break;
  }
}

// ---------------- master light (Feature 6) ----------------
// Independent of door and lockout: motion is forwarded in every state.
void handleMotion(bool active) {
  if (!light_pirEnabled()) return;       // PIR switched off on the dashboard: no light, no alerts
  light_onMotion(active);
  if (!active) return;
  Serial.println("[SEC] motion detected");

  // Nobody should be home: report it, but at most once per minute so a
  // person walking around does not flood the alerts
  if (homeMode_isAway()) {
    uint32_t now = millis();
    if (!awayMotionAlerted || now - lastAwayMotionMs >= AWAY_MOTION_ALERT_MS) {
      awayMotionAlerted = true;
      lastAwayMotionMs  = now;
      Serial.println("[SEC] ALERT: Motion detected while AWAY");
      accessLog_add(LogMethod::System, "PIR", "MOTION", "motion while AWAY");
      telegram_send("\xF0\x9F\x9A\xB6 Motion detected at home while AWAY!", TgButtons::MotionAlert);
    }
  }
}

void handleLightChanged() {
  if (state == State::Locked) refreshDisplay();   // only the idle screen shows the bulb
}

// The mode may change from another task (Telegram, dashboard)
void handleModeChanged(bool away) {
  if (away) awayMotionAlerted = false;   // a new AWAY period: the first motion alerts at once
  if (state == State::Locked) refreshDisplay();   // the idle screen shows HOME/AWAY
}

// Dashboard and Telegram: same rules as the physical inputs
void handleRemoteCommand(int32_t data) {
  RemoteCmd    cmd = remoteCmd_cmd(data);
  RemoteSource src = remoteCmd_source(data);
  LogMethod    lm  = src == RemoteSource::Web ? LogMethod::Web : LogMethod::Telegram;
  const char*  who = src == RemoteSource::Web ? "Dashboard" : "Telegram";
  // Telegram gets the real outcome back (the dashboard sees it in the status poll)
  auto reply = [src](const char* text) { if (src == RemoteSource::Telegram) telegram_send(text, TgButtons::StatusOnly); };

  switch (cmd) {
    case RemoteCmd::Open:
      if (updating) {
        Serial.printf("[SEC] %s open refused: firmware update running\n", who);
        reply("Refused: a firmware update is running.");
      } else if (blocked) {                     // only the master card at the door unblocks
        Serial.printf("[SEC] %s open refused: system BLOCKED\n", who);
        accessLog_add(lm, who, "DENIED", "open refused: BLOCKED");
        reply("\xE2\x9B\x94 Refused: the system is BLOCKED. Unblock with the master card or the dashboard.");
      } else if (state == State::Open || state == State::Closing) {
        Serial.printf("[SEC] %s open ignored: door already open/moving\n", who);
        reply("The door is already open.");
      } else {
        // A remote open does not switch AWAY -> HOME: nobody is known to be home
        clearPin();
        feedback_play(Sound::Success);
        accessLog_add(lm, who, "OPEN", "remote open");
        openDoor(src == RemoteSource::Web ? "Opened from web" : "Opened by Telegram", "");
        char msg[64];
        snprintf(msg, sizeof(msg), "\xF0\x9F\x9A\xAA Door opening. It closes by itself after %lu s.",
                 (unsigned long)(DOOR_AUTO_CLOSE_MS / 1000));
        reply(msg);
      }
      break;

    case RemoteCmd::Close:
      if (state == State::Open) {
        closeDoor(lm, "remote close");
        reply("Door closing.");
      } else {
        Serial.printf("[SEC] %s close ignored: door is not open\n", who);
        reply("The door is not open.");
      }
      break;

    case RemoteCmd::SetAway:
      reply(homeMode_isAway() ? "Already AWAY." : "\xF0\x9F\x8F\xA0 Mode set to AWAY.");
      homeMode_setAway(src == RemoteSource::Web ? ModeSource::Dashboard : ModeSource::Telegram);
      break;

    // The owner, logged in remotely, lifts the lockout. The door stays closed:
    // unblocking only lets PIN/cards work again.
    case RemoteCmd::Unblock:
      if (!blocked && failures == 0) {
        Serial.printf("[SEC] %s unblock ignored: not blocked\n", who);
        break;
      }
      Serial.printf("[SEC] ALERT: lockout cleared by %s (%s)\n", who, blocked ? "was BLOCKED" : "failures reset");
      accessLog_add(lm, who, "UNBLOCKED", blocked ? "remote unblock" : "failure count reset");
      telegram_send(src == RemoteSource::Web ? "\xF0\x9F\x94\x93 System unblocked from the dashboard."
                                             : "\xF0\x9F\x94\x93 System unblocked from Telegram.", TgButtons::None);
      failures = 0;
      if (blocked) setBlocked(false);
      if (state == State::Blocked || state == State::Cooldown ||
          (state == State::Message && afterMessage == State::Blocked)) {
        feedback_play(Sound::Success);
        showMessage("UNBLOCKED", src == RemoteSource::Web ? "by dashboard" : "by Telegram",
                    "PIN / card work again", State::Locked);
      }
      // Open / Closing: the door closes normally and handleDoorClosed sees blocked == false
      break;

    case RemoteCmd::PirOn:
    case RemoteCmd::PirOff: {
      bool on = cmd == RemoteCmd::PirOn;
      if (light_pirEnabled() == on) break;
      light_setPirEnabled(on);
      accessLog_add(lm, who, on ? "PIR ON" : "PIR OFF", on ? "motion light enabled" : "light disabled");
      if (state == State::Locked) refreshDisplay();   // idle screen shows the PIR state
      break;
    }
    case RemoteCmd::SetHome:
      reply(homeMode_isAway() ? "\xF0\x9F\x8F\xA0 Mode set to HOME." : "Already HOME.");
      homeMode_setHome(src == RemoteSource::Web ? ModeSource::Dashboard : ModeSource::Telegram);
      break;

    // Watchdog demo (Feature 9): this task stops checking in on purpose.
    // It keeps sleeping (a realistic deadlock), so only the watchdog can
    // notice; after WDT_TIMEOUT_S the chip reboots. Blocked state and
    // HOME/AWAY are in Preferences and come back unchanged.
    case RemoteCmd::Hang:
      if (src != RemoteSource::Telegram) break;
      if (updating) { reply("Not now: a firmware update is running."); break; }
      Serial.println("[SEC] !! WATCHDOG DEMO: security task hangs now");
      accessLog_add(lm, who, "HANG", "watchdog demo");
      reply("\xF0\x9F\x92\xA4 Security task stopped. The watchdog restarts the board in about 10 s.");
      watchdog_noteHang("security");
      setText("WDT DEMO", "Security task hung", "Reboot in ~10 s");
      afterMessage = state;
      state = State::Message;
      refreshDisplay();
      for (;;) vTaskDelay(pdMS_TO_TICKS(1000));   // [M2 Watchdog] never feeds again -> reboot
  }
}

// Show the address once, only on the idle screen (never interrupts PIN entry / an open door)
void handleNetConnected(uint32_t ip) {
  if (state != State::Locked) return;
  char l1[22];
  snprintf(l1, sizeof(l1), "%u.%u.%u.%u", (unsigned)(ip & 0xFF), (unsigned)((ip >> 8) & 0xFF),
           (unsigned)((ip >> 16) & 0xFF), (unsigned)(ip >> 24));
  char l2[22];
  snprintf(l2, sizeof(l2), "%s.local", NET_HOSTNAME);
  showMessage("ONLINE", l1, l2, State::Locked, WIFI_MSG_MS);
}

// Once per second: redraw the idle clock when the minute changes
void updateIdleClock() {
  if (++clockTicks < TICKS_PER_SECOND) return;
  clockTicks = 0;
  if (state != State::Locked) return;
  struct tm t;
  if (getLocalTime(&t, 0) && t.tm_min != shownMinute) refreshDisplay();
}

void handleDoorClosed() {
  if (state != State::Closing) return;     // stale report: the door was re-opened meanwhile
  enterState(blocked ? State::Blocked : State::Locked, 0);
}

// ---------------- firmware update (Feature 10) ----------------
void handleOtaStarted() {
  Serial.println("[SEC] firmware update started: keypad/RFID ignored");
  updating   = true;
  otaPercent = 0;
  otaTitle   = "UPDATING";
  otaLine    = "Do not power off";
  clearPin();
  if (state == State::Open) {
    closeDoor(LogMethod::System, "closed for firmware update");
  } else if (state == State::EnteringPin || state == State::ConfirmAway || state == State::Message) {
    enterState(blocked ? State::Blocked : State::Locked, 0);
  }
  refreshDisplay();
}

void handleOtaProgress(uint8_t pct) {
  if (!updating) return;
  otaPercent = pct;
  refreshDisplay();
}

void handleOtaFinished(bool ok) {
  if (ok) {                            // reboot follows from the ota module
    otaPercent = 100;
    otaTitle   = "UPDATE OK";
    otaLine    = "Rebooting...";
    feedback_play(Sound::Success);
    refreshDisplay();
    return;
  }
  updating = false;
  feedback_denied();
  char l1[22];
  strlcpy(l1, ota_lastError(), sizeof(l1));
  State base = (state == State::Open || state == State::Closing || state == State::Cooldown) ? state
             : blocked ? State::Blocked : State::Locked;
  if (base == State::Open || base == State::Closing) refreshDisplay();   // door screen stays
  else showMessage("UPDATE FAILED", l1, "Old firmware kept", base, 4000);
}

void handleTick() {
  updateIdleClock();
  if (ticksLeft == 0) return;
  ticksLeft--;

  if (ticksLeft == 0) {          // countdown finished
    switch (state) {
      case State::EnteringPin:
        Serial.printf("[SEC] PIN entry expired (%lu s limit)\n", (unsigned long)(PIN_ENTRY_MAX_MS / 1000));
        clearPin();                    // not a failed attempt: nothing was submitted
        enterState(State::Locked, 0);
        break;
      case State::ConfirmAway:
        Serial.println("[SEC] AWAY confirm timed out, mode unchanged");
        enterState(State::Locked, 0);
        break;
      case State::Open: {
        Serial.printf("[SEC] door open %lu s: auto-close\n", (unsigned long)(DOOR_AUTO_CLOSE_MS / 1000));
        char msg[80], note[32];
        snprintf(msg, sizeof(msg), "\xF0\x9F\x9A\xAA The door was left open: closed automatically after %lu s.",
                 (unsigned long)(DOOR_AUTO_CLOSE_MS / 1000));
        snprintf(note, sizeof(note), "auto-close after %lu s", (unsigned long)(DOOR_AUTO_CLOSE_MS / 1000));
        telegram_send(msg, TgButtons::None);
        closeDoor(LogMethod::System, note);
        break;
      }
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
    if (closeWarning) feedback_play(Sound::Tick);                     // soft beep: door closes soon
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
  watchdog_register();   // [M2 Watchdog]
  if (watchdog_wasReset()) {               // show why the board restarted
    const char* n = watchdog_resetNote();
    showMessage("WATCHDOG RESET", "Restarted itself", n[0] ? "(demo /hang)" : "a task was stuck",
                state, WDT_MSG_MS);
  } else if (!auth_usersFromFile()) {      // make a missing users.json impossible to overlook
    showMessage("NO USERS FILE", "Demo users only", "Upload data/ folder", state, USERS_WARN_MS);
  } else {
    refreshDisplay();
  }

  Event e;
  for (;;) {
    watchdog_feed();
    // [M3 Multitasking] sleep until an event arrives (ticks come every 100 ms;
    // the limit only guarantees a watchdog check-in)
    if (!eventBus_receive(e, pdMS_TO_TICKS(WDT_WAIT_MS))) continue;
    switch (e.type) {
      case EventType::Key:          handleKey((char)e.data);   break;
      case EventType::Tick:         handleTick();              break;
      case EventType::Card:         handleCard(e.uid);         break;
      case EventType::DoorButton:   handleDoorButton();        break;
      case EventType::DoorClosed:   handleDoorClosed();        break;
      case EventType::Motion:       handleMotion(e.data != 0); break;
      case EventType::LightChanged: handleLightChanged();      break;
      case EventType::ModeChanged:  handleModeChanged(e.data != 0); break;
      case EventType::RemoteCommand:handleRemoteCommand(e.data);    break;
      case EventType::NetConnected: handleNetConnected((uint32_t)e.data); break;
      case EventType::OtaStarted:   handleOtaStarted();             break;
      case EventType::OtaProgress:  handleOtaProgress((uint8_t)e.data); break;
      case EventType::OtaFinished:  handleOtaFinished(e.data != 0); break;
    }
  }
}

}  // namespace

SecurityStatus security_getStatus() {
  SecurityStatus s;
  State st = state;
  s.door      = st == State::Open ? "OPEN" : st == State::Closing ? "CLOSING" : "LOCKED";
  s.security  = updating ? "UPDATING" : blocked ? "BLOCKED" : st == State::Cooldown ? "COOLDOWN" : "NORMAL";
  s.triesLeft = triesLeft();
  return s;
}

void security_begin() {
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(securityTask, "security", TASK_STACK_SECURITY, nullptr,
                          TASK_PRIO_SECURITY, nullptr, APP_CORE);
}
