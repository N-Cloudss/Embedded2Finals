// =============================================================
//  event_bus  -  one FreeRTOS queue that carries every event
//  ISRs and input tasks POST events, the security task RECEIVES.
//  New features only add new EventType values.
// =============================================================
#pragma once
#include <Arduino.h>

enum class EventType : uint8_t {
  Key,    // data = key character ('0'..'9', 'A'..'D', '*', '#')
  Tick,   // periodic timer, every TICK_PERIOD_MS
  // Later features add: CardScanned, DoorOpened, DoorClosed, Motion, ExitButton, WebCommand ...
};

struct Event {
  EventType type;
  int32_t   data;
};

void eventBus_begin();
bool eventBus_post(const Event& e, TickType_t wait = 0);   // from a task
bool eventBus_postFromISR(const Event& e);                 // from an ISR
bool eventBus_receive(Event& e, TickType_t wait = portMAX_DELAY);
