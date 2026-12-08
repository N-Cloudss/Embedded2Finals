#include "feedback.h"
#include "../../config/config.h"
#include <esp_arduino_version.h>

namespace {

struct Note {
  uint16_t freqHz;   // 0 = silence (rest)
  uint16_t ms;
};

// Melodies are data, so new sounds only add a table and a Sound value
const Note KEY_BEEP[]  = { {2000, 40} };
const Note CARD_BEEP[] = { {1500, 60}, {2500, 90} };   // differs from a key click
const Note SUCCESS[]  = { {1047, 100}, {1319, 100}, {1568, 180} };   // C6 E6 G6
const Note FAIL[]     = { {440, 200}, {0, 60}, {330, 350} };
const Note BLOCKED[]  = { {880, 250}, {440, 250}, {880, 250}, {440, 250}, {880, 250}, {440, 500} };

QueueHandle_t soundQueue = nullptr;

// ---- LEDC wrappers: the API changed between core 2.x and 3.x ----
bool buzzerAttach() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  // Fixed channel so the master light (channel 2) never shares this timer
  return ledcAttachChannel(PIN_BUZZER, BUZZER_BASE_FREQ_HZ, BUZZER_LEDC_RES_BITS, BUZZER_LEDC_CHANNEL);
#else
  if (ledcSetup(BUZZER_LEDC_CHANNEL, BUZZER_BASE_FREQ_HZ, BUZZER_LEDC_RES_BITS) == 0) return false;
  ledcAttachPin(PIN_BUZZER, BUZZER_LEDC_CHANNEL);                             // 2.x: by channel
  return true;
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
      case Sound::KeyBeep:  playNotes(KEY_BEEP,  sizeof(KEY_BEEP)  / sizeof(Note)); break;
      case Sound::CardBeep: playNotes(CARD_BEEP, sizeof(CARD_BEEP) / sizeof(Note)); break;
      case Sound::Success: playNotes(SUCCESS,  sizeof(SUCCESS)  / sizeof(Note)); break;
      case Sound::Fail:    playNotes(FAIL,     sizeof(FAIL)     / sizeof(Note)); break;
      case Sound::Blocked: playNotes(BLOCKED,  sizeof(BLOCKED)  / sizeof(Note)); break;
    }
  }
}

}  // namespace

void feedback_begin() {
  soundQueue = xQueueCreate(FEEDBACK_QUEUE_LENGTH, sizeof(Sound));
  if (!buzzerAttach()) {
    Serial.printf("[BUZZER] LEDC setup FAILED on GPIO %d\n", PIN_BUZZER);
    return;   // no task: feedback_play() still queues harmlessly
  }
  buzzerTone(0);
  xTaskCreatePinnedToCore(feedbackTask, "feedback", TASK_STACK_FEEDBACK, nullptr,
                          TASK_PRIO_FEEDBACK, nullptr, APP_CORE);
  Serial.printf("[BUZZER] ready on GPIO %d, self-test beep\n", PIN_BUZZER);
  feedback_play(Sound::Success);   // audible check at every boot
}

void feedback_play(Sound s) {
  if (!soundQueue) return;
  xQueueSend(soundQueue, &s, 0);   // never wait: a lost beep is better than a stalled lock
}
