// latch - see latch.h
#include "latch.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include <ESP32Servo.h>

namespace {

struct DoorCommand {
  int16_t  targetDeg;
  uint32_t stepMs;    // time per degree = sweep speed
};

Servo         servo;
QueueHandle_t doorQueue = nullptr;

void postDoorClosed() {
  Event e{EventType::DoorClosed, 0, ""};
  eventBus_post(e, pdMS_TO_TICKS(50));   // must not be lost: security waits for it
}

void doorTask(void*) {
  int16_t     current = SERVO_CLOSED_DEG;
  DoorCommand cmd;
  for (;;) {
    xQueueReceive(doorQueue, &cmd, portMAX_DELAY);

    while (current != cmd.targetDeg) {
      // A newer command (e.g. re-open while closing) takes over mid-sweep
      xQueueReceive(doorQueue, &cmd, 0);
      if (current == cmd.targetDeg) break;
      current += (cmd.targetDeg > current) ? 1 : -1;
      servo.write(current);   // [M6 PWM] 50 Hz servo pulse
      vTaskDelay(pdMS_TO_TICKS(cmd.stepMs));   // smooth sweep without blocking others
    }

    if (current == SERVO_CLOSED_DEG) {
      Serial.println("[DOOR] closed and locked");
      postDoorClosed();
    } else {
      Serial.printf("[DOOR] open (%d deg)\n", current);
    }
  }
}

void sendCommand(int16_t target, uint32_t stepMs) {
  DoorCommand cmd{target, stepMs};
  xQueueSend(doorQueue, &cmd, 0);
}

}  // namespace

void latch_begin() {
  doorQueue = xQueueCreate(DOOR_QUEUE_LENGTH, sizeof(DoorCommand));   // [M3 Multitasking]
  // [M6 PWM] on the S3, ESP32Servo uses MCPWM, a different peripheral
  // from the buzzer's LEDC, so tones never disturb the 50 Hz signal.
  servo.setPeriodHertz(50);
  servo.attach(PIN_SERVO, SERVO_MIN_US, SERVO_MAX_US);
  servo.write(SERVO_CLOSED_DEG);   // start closed: no sweep, the old position is unknown
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(doorTask, "door", TASK_STACK_DOOR, nullptr,
                          TASK_PRIO_DOOR, nullptr, APP_CORE);
  Serial.printf("[DOOR] servo on GPIO %d, closed\n", PIN_SERVO);
}

void latch_unlock() {
  Serial.println("[DOOR] opening");
  sendCommand(SERVO_OPEN_DEG, SERVO_OPEN_STEP_MS);
}

void latch_lock() {
  Serial.println("[DOOR] closing");
  sendCommand(SERVO_CLOSED_DEG, SERVO_CLOSE_STEP_MS);
}

