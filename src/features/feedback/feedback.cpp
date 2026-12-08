#include "feedback.h"
#include "../../config/config.h"
#include <esp_arduino_version.h>

namespace {

struct Note {
  uint16_t freqHz;   // 0 = silence (rest)
  uint16_t ms;
};

// Melodies are data, so new sounds only add a table and a Sound value
const Note KEY_BEEP[] = { {2000, 40} };
const Note SUCCESS[]  = { {1047, 100}, {1319, 100}, {1568, 180} };   // C6 E6 G6
const Note FAIL[]     = { {440, 200}, {0, 60}, {330, 350} };

QueueHandle_t soundQueue = nullptr;

// ---- LEDC wrappers: the API changed between core 2.x and 3.x ----
void buzzerAttach() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_BUZZER, BUZZER_BASE_FREQ_HZ, BUZZER_LEDC_RES_BITS);   // 3.x: by pin
#else
  ledcSetup(BUZZER_LEDC_CHANNEL, BUZZER_BASE_FREQ_HZ, BUZZER_LEDC_RES_BITS);
  ledcAttachPin(PIN_BUZZER, BUZZER_LEDC_CHANNEL);                      // 2.x: by channel
#endif
}

void buzzerTone(uint32_t freqHz) {   // 0 = off; otherwise 50 % duty square wave
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWriteTone(PIN_BUZZER, freqHz);
#else
  ledcWriteTone(BUZZER_LEDC_CHANNEL, freqHz);
#endif
}

void playNotes(const Note* notes, size_t count) {
  for (size_t i = 0; i < count; i++) {
    buzzerTone(notes[i].freqHz);
    vTaskDelay(pdMS_TO_TICKS(notes[i].ms));   // the task sleeps; others keep running
  }
  buzzerTone(0);
}

void feedbackTask(void*) {
  Sound s;
  for (;;) {
    if (xQueueReceive(soundQueue, &s, portMAX_DELAY) != pdTRUE) continue;
    switch (s) {
      case Sound::KeyBeep: playNotes(KEY_BEEP, sizeof(KEY_BEEP) / sizeof(Note)); break;
      case Sound::Success: playNotes(SUCCESS,  sizeof(SUCCESS)  / sizeof(Note)); break;
      case Sound::Fail:    playNotes(FAIL,     sizeof(FAIL)     / sizeof(Note)); break;
    }
  }
}

}  // namespace

void feedback_begin() {
  soundQueue = xQueueCreate(FEEDBACK_QUEUE_LENGTH, sizeof(Sound));
  buzzerAttach();
  buzzerTone(0);
  xTaskCreatePinnedToCore(feedbackTask, "feedback", TASK_STACK_FEEDBACK, nullptr,
                          TASK_PRIO_FEEDBACK, nullptr, APP_CORE);
}

void feedback_play(Sound s) {
  if (!soundQueue) return;
  xQueueSend(soundQueue, &s, 0);   // never wait: a lost beep is better than a stalled lock
}
