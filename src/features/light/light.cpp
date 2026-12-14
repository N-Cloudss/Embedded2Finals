// light - see light.h
#include "light.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../storage/storage.h"
#include <esp_arduino_version.h>

namespace {

constexpr uint32_t LEVEL_MAX = 1000;   // brightness in per mille (before gamma)
constexpr uint32_t DUTY_MAX  = (1u << LIGHT_LEDC_RES_BITS) - 1;
constexpr uint32_t STEP_IN   = LEVEL_MAX * LIGHT_FADE_STEP_MS / LIGHT_FADE_IN_MS;
constexpr uint32_t STEP_OUT  = LEVEL_MAX * LIGHT_FADE_STEP_MS / LIGHT_FADE_OUT_MS;

// Messages to the light task
enum class LightMsg : uint8_t { MotionStop, MotionStart, ForceOff };
constexpr const char* PREF_PIR_OFF = "pir_off";   // Preferences key

QueueHandle_t lightQueue = nullptr;
volatile bool lightOn    = false;
volatile bool pirEnabled = true;
volatile bool pirRearm   = false;   // PIR switched back on: re-read OUT as a fresh start

// [M6 PWM] LEDC setup; the API changed between core 2.x and 3.x
bool ledAttach() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  return ledcAttachChannel(PIN_MASTER_LIGHT, LIGHT_LEDC_FREQ_HZ, LIGHT_LEDC_RES_BITS, LIGHT_LEDC_CHANNEL);
#else
  if (ledcSetup(LIGHT_LEDC_CHANNEL, LIGHT_LEDC_FREQ_HZ, LIGHT_LEDC_RES_BITS) == 0) return false;
  ledcAttachPin(PIN_MASTER_LIGHT, LIGHT_LEDC_CHANNEL);
  return true;
#endif
}

// The eye sees brightness roughly as the square root of the duty cycle,
// so squaring the level makes the fade look even instead of jumpy at the start
void ledWrite(uint32_t level) {
  uint32_t duty = level * level * DUTY_MAX / (LEVEL_MAX * LEVEL_MAX);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_MASTER_LIGHT, duty);
#else
  ledcWrite(LIGHT_LEDC_CHANNEL, duty);
#endif
}

void postEvent(EventType type, int32_t data) {
  Event e{type, data, ""};
  eventBus_post(e, pdMS_TO_TICKS(20));
}

void lightTask(void*) {
  uint32_t level   = 0;          // current brightness
  uint32_t target  = 0;          // brightness we are fading towards
  bool     motion  = false;      // PIR OUT currently high
  uint32_t offAtMs = 0;          // when to start fading out (valid while !motion)

  for (;;) {
    // Sleep exactly as long as needed: one fade step, until the off time, or forever
    TickType_t wait = portMAX_DELAY;
    if (level != target) {
      wait = pdMS_TO_TICKS(LIGHT_FADE_STEP_MS);
    } else if (lightOn && !motion && target == LEVEL_MAX) {
      int32_t remaining = (int32_t)(offAtMs - millis());
      wait = remaining > 0 ? pdMS_TO_TICKS(remaining) : 0;
    }

    LightMsg msg;
    if (xQueueReceive(lightQueue, &msg, wait) == pdTRUE) {
      motion = msg == LightMsg::MotionStart;
      if (msg == LightMsg::ForceOff) {
        if (lightOn) Serial.println("[LIGHT] PIR switched off, fading out");
        target = 0;                               // fade out now, no waiting
      } else if (motion) {
        target = LEVEL_MAX;                       // also cancels a fade-out in progress
        if (!lightOn) {
          lightOn = true;
          Serial.println("[LIGHT] on");
          postEvent(EventType::LightChanged, 1);
        }
      } else {
        offAtMs = millis() + MASTER_LIGHT_ON_MS;  // counted from the LAST motion
      }
    }

    if (lightOn && !motion && target == LEVEL_MAX && (int32_t)(millis() - offAtMs) >= 0) {
      Serial.printf("[LIGHT] no motion for %lu s, fading out\n", (unsigned long)(MASTER_LIGHT_ON_MS / 1000));
      target = 0;
    }

    if (level < target)      level = (target - level > STEP_IN)  ? level + STEP_IN  : target;
    else if (level > target) level = (level - target > STEP_OUT) ? level - STEP_OUT : target;
    ledWrite(level);

    if (lightOn && level == 0 && target == 0) {
      lightOn = false;
      Serial.println("[LIGHT] off");
      postEvent(EventType::LightChanged, 0);
    }
  }
}

void pirTask(void*) {
  Serial.printf("[PIR] warming up (%lu s), motion ignored\n", (unsigned long)(PIR_WARMUP_MS / 1000));
  vTaskDelay(pdMS_TO_TICKS(PIR_WARMUP_MS));
  Serial.println("[PIR] ready");

  bool last = false;   // treat "already HIGH after warm-up" as a new motion
  for (;;) {
    if (!pirEnabled) {                 // switched off from the dashboard: report nothing
      last = false;
      vTaskDelay(pdMS_TO_TICKS(PIR_POLL_MS));
      continue;
    }
    if (pirRearm) { pirRearm = false; last = false; }
    bool now = digitalRead(PIN_PIR) == HIGH;   // [M1 Interfacing] PIR digital input
    if (now != last) {
      last = now;
      Serial.println(now ? "[PIR] motion" : "[PIR] motion stopped");
      postEvent(EventType::Motion, now ? 1 : 0);   // only edges: no flooding the bus
    }
    vTaskDelay(pdMS_TO_TICKS(PIR_POLL_MS));
  }
}

}  // namespace

void light_begin() {
  lightQueue = xQueueCreate(LIGHT_QUEUE_LENGTH, sizeof(LightMsg));   // [M3 Multitasking]
  pirEnabled = !storage_loadFlag(PREF_PIR_OFF, false);
  if (!pirEnabled) Serial.println("[PIR] disabled (saved setting), light stays off");
  pinMode(PIN_PIR, INPUT);   // HC-SR501 drives OUT actively, no pull resistor needed

  if (!ledAttach()) {
    Serial.printf("[LIGHT] LEDC setup FAILED on GPIO %d\n", PIN_MASTER_LIGHT);
  } else {
    ledWrite(0);
    // [M3 Multitasking] own FreeRTOS task
    xTaskCreatePinnedToCore(lightTask, "light", TASK_STACK_LIGHT, nullptr,
                            TASK_PRIO_LIGHT, nullptr, APP_CORE);
  }
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(pirTask, "pir", TASK_STACK_PIR, nullptr,
                          TASK_PRIO_PIR, nullptr, APP_CORE);
}

void light_onMotion(bool active) {
  if (!lightQueue || !pirEnabled) return;     // late events after switching off are dropped
  LightMsg m = active ? LightMsg::MotionStart : LightMsg::MotionStop;
  xQueueSend(lightQueue, &m, 0);
}

void light_setPirEnabled(bool on) {
  if (pirEnabled == on) return;
  pirEnabled = on;
  storage_saveFlag(PREF_PIR_OFF, !on);   // [M5 NVS]
  Serial.printf("[PIR] %s\n", on ? "enabled" : "disabled, light off");
  if (on) {
    pirRearm = true;                           // someone already there counts as motion
  } else if (lightQueue) {
    LightMsg m = LightMsg::ForceOff;
    xQueueSend(lightQueue, &m, pdMS_TO_TICKS(20));
  }
}

bool light_pirEnabled() {
  return pirEnabled;
}

bool light_isOn() {
  return lightOn;
}
