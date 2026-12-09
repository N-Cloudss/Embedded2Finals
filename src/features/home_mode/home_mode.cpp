#include "home_mode.h"
#include "../../core/event_bus.h"
#include "../storage/storage.h"
#include "../access_log/access_log.h"

namespace {

constexpr const char* PREF_AWAY = "away";   // Preferences key

// One byte: reads and writes are atomic, so no mutex is needed between tasks
volatile Mode mode = Mode::Home;

void setMode(Mode next, ModeSource source) {
  if (mode == next) return;                  // nothing changes, no flash write
  mode = next;
  storage_saveFlag(PREF_AWAY, next == Mode::Away);
  Serial.printf("[MODE] %s (by %s)\n", next == Mode::Away ? "AWAY" : "HOME",
                homeMode_sourceName(source));

  LogMethod lm = source == ModeSource::Keypad    ? LogMethod::Card
               : source == ModeSource::Dashboard ? LogMethod::Web
               : source == ModeSource::Telegram  ? LogMethod::Telegram
               : LogMethod::System;
  accessLog_add(lm, "-", next == Mode::Away ? "AWAY" : "HOME", homeMode_sourceName(source));

  Event e{};
  e.type = EventType::ModeChanged;
  e.data = next == Mode::Away ? 1 : 0;
  eventBus_post(e, pdMS_TO_TICKS(20));       // security redraws the idle screen
}

}  // namespace

void homeMode_begin() {
  mode = storage_loadFlag(PREF_AWAY, false) ? Mode::Away : Mode::Home;
  Serial.printf("[MODE] restored: %s\n", mode == Mode::Away ? "AWAY" : "HOME");
}

Mode homeMode_get()                      { return mode; }
bool homeMode_isAway()                   { return mode == Mode::Away; }
void homeMode_setAway(ModeSource source) { setMode(Mode::Away, source); }
void homeMode_setHome(ModeSource source) { setMode(Mode::Home, source); }

const char* homeMode_sourceName(ModeSource source) {
  switch (source) {
    case ModeSource::Keypad:       return "keypad + master";
    case ModeSource::MasterUnlock: return "master unlock";
    case ModeSource::Telegram:     return "Telegram";
    case ModeSource::Dashboard:    return "dashboard";
  }
  return "?";
}
