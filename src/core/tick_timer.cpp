#include "tick_timer.h"
#include "../config/config.h"
#include "event_bus.h"
#include <esp_arduino_version.h>

static hw_timer_t* s_timer = nullptr;

// ISR: keep it tiny - just post an event.
static void IRAM_ATTR onTimerTick() {
  Event e{EventType::Tick, 0};
  eventBus_postFromISR(e);
}

void tickTimer_begin() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  // Arduino-ESP32 core 3.x API
  s_timer = timerBegin(1000000);                        // 1 MHz -> 1 tick = 1 us
  timerAttachInterrupt(s_timer, &onTimerTick);
  timerAlarm(s_timer, TICK_PERIOD_MS * 1000, true, 0);  // auto-reload, run forever
#else
  // Arduino-ESP32 core 2.x API
  s_timer = timerBegin(0, 80, true);                    // 80 MHz / 80 = 1 MHz
  timerAttachInterrupt(s_timer, &onTimerTick, true);
  timerAlarmWrite(s_timer, TICK_PERIOD_MS * 1000, true);
  timerAlarmEnable(s_timer);
#endif
}
