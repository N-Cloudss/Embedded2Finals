// =============================================================
//  event_bus  -  one FreeRTOS queue that carries every event
//  ISRs and input tasks POST events, the security task RECEIVES.
//  New features only add new EventType values.
// =============================================================
#pragma once
#include <Arduino.h>
#include "../config/config.h"

enum class EventType : uint8_t {
  Key,    // data = key character ('0'..'9', 'A'..'D', '*', '#')
  Tick,   // periodic timer, every TICK_PERIOD_MS
  Card,        // uid = card UID as upper-case hex, e.g. "A1B2C3D4"
  DoorButton,  // inside button pressed (debounced)
  DoorClosed,  // servo reached the closed angle: door is shut and locked
  Motion,      // data = 1 motion started (PIR OUT high), 0 = motion stopped
  LightChanged,// master light switched on or finished fading off
  ModeChanged, // HOME/AWAY changed (data = 1 AWAY, 0 HOME), from any task
  RemoteCommand,// dashboard (later Telegram) button, data = remoteCmd_pack(cmd, source)
  NetConnected,// Wi-Fi up, data = IPv4 address (network task)
  OtaStarted,  // firmware upload accepted (network task, Feature 10)
  OtaProgress, // data = percent written
  OtaFinished, // data = 1 success (reboot follows), 0 failed (old firmware kept)
};

// Remote commands (Feature 8): the dashboard and later Telegram only ASK;
// the security task decides, exactly like for a key press or a card.
// Hang = Telegram watchdog demo (Feature 9): the security task stops on purpose
enum class RemoteCmd    : uint8_t { Open, Close, SetAway, SetHome, Unblock, PirOn, PirOff, Hang };
enum class RemoteSource : uint8_t { Web, Telegram };
inline int32_t      remoteCmd_pack(RemoteCmd c, RemoteSource s) { return (int32_t)c | ((int32_t)s << 8); }
inline RemoteCmd    remoteCmd_cmd(int32_t data)    { return (RemoteCmd)(data & 0xFF); }
inline RemoteSource remoteCmd_source(int32_t data) { return (RemoteSource)((data >> 8) & 0xFF); }

struct Event {
  EventType type;
  int32_t   data;
  char      uid[UID_STR_LEN + 1];   // only for Card events
};

void eventBus_begin();
bool eventBus_post(const Event& e, TickType_t wait = 0);   // from a task
bool eventBus_postFromISR(const Event& e);                 // from an ISR
bool eventBus_receive(Event& e, TickType_t wait = portMAX_DELAY);
