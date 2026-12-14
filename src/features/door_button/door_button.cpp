// door_button - see door_button.h
#include "door_button.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"

namespace {

TaskHandle_t buttonTaskHandle = nullptr;

// [M1 Interfacing] external interrupt: only wake the task
void IRAM_ATTR onButtonInterrupt() {
  BaseType_t higherPrioWoken = pdFALSE;
  vTaskNotifyGiveFromISR(buttonTaskHandle, &higherPrioWoken);
  if (higherPrioWoken) portYIELD_FROM_ISR();
}

bool pressed() {
  return digitalRead(PIN_DOOR_BUTTON) == LOW;   // INPUT_PULLUP: pressed = LOW
}

void buttonTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS));   // let the contacts settle
    if (pressed()) {
      Serial.println("[BUTTON] pressed");
      Event e{EventType::DoorButton, 0, ""};
      eventBus_post(e);
      while (pressed()) vTaskDelay(pdMS_TO_TICKS(20));   // one press = one event
      vTaskDelay(pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS));     // debounce release
    }
    ulTaskNotifyTake(pdTRUE, 0);   // drop interrupts caused by contact bounce
  }
}

}  // namespace

void door_button_begin() {
  pinMode(PIN_DOOR_BUTTON, INPUT_PULLUP);
  // [M3 Multitasking] the task must exist before the interrupt can notify it
  xTaskCreatePinnedToCore(buttonTask, "button", TASK_STACK_BUTTON, nullptr,
                          TASK_PRIO_BUTTON, &buttonTaskHandle, APP_CORE);
  attachInterrupt(digitalPinToInterrupt(PIN_DOOR_BUTTON), onButtonInterrupt, FALLING);
  Serial.printf("[BUTTON] ready on GPIO %d\n", PIN_DOOR_BUTTON);
}
