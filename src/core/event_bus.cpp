// event_bus - see event_bus.h
#include "event_bus.h"
#include "../config/config.h"

static QueueHandle_t s_queue = nullptr;

void eventBus_begin() {
  s_queue = xQueueCreate(EVENT_QUEUE_LENGTH, sizeof(Event));   // [M3 Multitasking]
}

bool eventBus_post(const Event& e, TickType_t wait) {
  if (!s_queue) return false;
  return xQueueSend(s_queue, &e, wait) == pdTRUE;
}

// ISR-safe variant: wakes the security task at once if it has higher priority
bool IRAM_ATTR eventBus_postFromISR(const Event& e) {
  if (!s_queue) return false;
  BaseType_t higherPrioWoken = pdFALSE;
  bool ok = xQueueSendFromISR(s_queue, &e, &higherPrioWoken) == pdTRUE;
  if (higherPrioWoken) portYIELD_FROM_ISR();
  return ok;
}

bool eventBus_receive(Event& e, TickType_t wait) {
  if (!s_queue) return false;
  return xQueueReceive(s_queue, &e, wait) == pdTRUE;
}
