// feedback - see feedback.h
#include "feedback.h"
#include "../../config/config.h"
#include "../watchdog/watchdog.h"
#include <esp_arduino_version.h>

namespace {

// ================= sound data =================
struct Note {
  uint16_t freqHz;   // 0 = silence (rest)
  uint16_t ms;
};
struct Melody {
  const Note* notes;
  uint8_t     count;
  bool        quiet;  // low duty = softer
};

// Melodies are data, so a new sound only adds a table and a Sound value
const Note KEY_BEEP[]   = { {2000, 40} };
const Note CARD_BEEP[]  = { {1500, 60}, {2500, 90} };                   // differs from a key click
const Note SUCCESS[]    = { {1047, 100}, {1319, 100}, {1568, 180} };    // C6 E6 G6, rising
const Note FAIL[]       = { {440, 200}, {0, 60}, {330, 350} };          // falling
const Note BLOCKED[]    = { {880, 250}, {440, 250}, {880, 250}, {440, 250}, {880, 250}, {440, 500} };
const Note TICK[]       = { {1000, 30} };
const Note DOOR_CLOSE[] = { {660, 80}, {0, 30}, {440, 120} };

#define MELODY(t, q) Melody{ t, (uint8_t)(sizeof(t) / sizeof(Note)), q }
Melody melodyFor(Sound s) {
  switch (s) {
    case Sound::KeyBeep:   return MELODY(KEY_BEEP, false);
    case Sound::CardBeep:  return MELODY(CARD_BEEP, false);
    case Sound::Success:   return MELODY(SUCCESS, false);
    case Sound::Fail:      return MELODY(FAIL, false);
    case Sound::Blocked:   return MELODY(BLOCKED, false);
    case Sound::Tick:      return MELODY(TICK, true);
    case Sound::DoorClose: return MELODY(DOOR_CLOSE, false);
  }
  return MELODY(KEY_BEEP, false);
}

// ================= commands from other tasks =================
enum class CmdKind : uint8_t { Play, Door, Denied };
struct Cmd {
  CmdKind kind;
  uint8_t value;   // Sound or DoorLed
};
QueueHandle_t cmdQueue = nullptr;

// ================= LEDC wrappers =================
// [M6 PWM] core 3.x addresses pins, 2.x addresses channels: these hide the difference.
bool pwmAttach(int pin, uint8_t ch, uint32_t freq, uint8_t bits) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  return ledcAttachChannel(pin, freq, bits, ch);   // fixed channel, see config.h
#else
  if (ledcSetup(ch, freq, bits) == 0) return false;
  ledcAttachPin(pin, ch);
  return true;
#endif
}
void pwmWrite(int pin, uint8_t ch, uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)ch; ledcWrite(pin, duty);
#else
  (void)pin; ledcWrite(ch, duty);
#endif
}
void buzzerTone(uint32_t freqHz, bool quiet) {   // 0 = off
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWriteTone(PIN_BUZZER, freqHz);             // [M6 PWM] tone = PWM frequency, 50 % duty
#else
  ledcWriteTone(BUZZER_LEDC_CHANNEL, freqHz);
#endif
  if (freqHz && quiet) pwmWrite(PIN_BUZZER, BUZZER_LEDC_CHANNEL, BUZZER_QUIET_DUTY);
}

// ================= sound player (non-blocking) =================
bool     buzzerOk = false;
Melody   playing{nullptr, 0, false};
uint8_t  noteIdx  = 0;
uint32_t noteEnd  = 0;
Sound    fifo[FEEDBACK_SOUND_FIFO];   // sounds waiting behind the one playing
uint8_t  fifoHead = 0, fifoCount = 0;

void queueSound(Sound s) {
  if (!buzzerOk) return;
  if (fifoCount == FEEDBACK_SOUND_FIFO) return;   // a lost beep is better than a late one
  fifo[(fifoHead + fifoCount) % FEEDBACK_SOUND_FIFO] = s;
  fifoCount++;
}

void startNote(uint32_t now) {
  const Note& n = playing.notes[noteIdx];
  buzzerTone(n.freqHz, playing.quiet);
  noteEnd = now + n.ms;
}

void stepSound(uint32_t now) {
  if (playing.notes && (int32_t)(now - noteEnd) >= 0) {   // current note finished
    if (++noteIdx < playing.count) { startNote(now); return; }
    playing.notes = nullptr;
    buzzerTone(0, false);
  }
  if (!playing.notes && fifoCount) {                        // start the next waiting sound
    playing  = melodyFor(fifo[fifoHead]);
    fifoHead = (fifoHead + 1) % FEEDBACK_SOUND_FIFO;
    fifoCount--;
    noteIdx  = 0;
    startNote(now);
  }
}

// ================= RGB LED =================
struct Rgb { uint8_t r, g, b; };
constexpr Rgb RED{255, 0, 0}, GREEN{0, 255, 0}, BLUE{0, 0, 255}, OFF{0, 0, 0};

bool     ledOk       = false;
DoorLed  door        = DoorLed::Locked;
uint32_t doorSince   = 0;     // when the current door colour started (animation phase)
Rgb      fadeFrom    = OFF;   // colour shown when the last change happened
uint32_t fadeStart   = 0;
uint32_t deniedStart = 0;
bool     denied      = false;
uint32_t selfTestEnd = 0;
Rgb      shown       = OFF;   // what is on the LED right now

Rgb mix(Rgb a, Rgb b, uint32_t num, uint32_t den) {        // a -> b, num/den of the way
  return { (uint8_t)(a.r + ((int)b.r - a.r) * (int)num / (int)den),
           (uint8_t)(a.g + ((int)b.g - a.g) * (int)num / (int)den),
           (uint8_t)(a.b + ((int)b.b - a.b) * (int)num / (int)den) };
}

// The colour the door state wants at this moment (animations included)
Rgb doorColour(uint32_t now) {
  uint32_t t = now - doorSince;
  switch (door) {
    case DoorLed::Locked: return RED;
    case DoorLed::Open:   return GREEN;
    case DoorLed::Closing: {
      // Triangle wave 20 % .. 100 %: starts bright, so the fade from green is visible
      uint32_t p = t % RGB_BREATH_MS, half = RGB_BREATH_MS / 2;
      uint32_t level = p < half ? half - p : p - half;     // half .. 0 .. half
      return { 0, 0, (uint8_t)(51 + 204 * level / half) };
    }
    case DoorLed::Blocked:
      return (t / RGB_BLINK_MS) % 2 == 0 ? RED : OFF;
  }
  return OFF;
}

Rgb ledColour(uint32_t now) {
  if ((int32_t)(selfTestEnd - now) > 0) {                   // boot: R, G, B
    uint32_t step = (now - (selfTestEnd - 3 * RGB_SELFTEST_STEP_MS)) / RGB_SELFTEST_STEP_MS;
    return step == 0 ? RED : step == 1 ? GREEN : BLUE;
  }
  if (denied) {                                             // off, red, off, red
    uint32_t step = (now - deniedStart) / RGB_DENIED_STEP_MS;
    if (step < 4) return step % 2 == 0 ? OFF : RED;
    denied    = false;                                      // back to the door colour, smoothly
    fadeFrom  = RED;
    fadeStart = now;
  }
  Rgb target = doorColour(now);
  uint32_t f = now - fadeStart;
  return f < RGB_FADE_MS ? mix(fadeFrom, target, f, RGB_FADE_MS) : target;
}

// Squared brightness: the eye sees small duty changes at the dark end
// much more than at the bright end, so this makes fades look even.
uint32_t gammaDuty(uint8_t v) {
  constexpr uint32_t MAX = (1u << RGB_LEDC_RES_BITS) - 1;
  return (uint32_t)v * v * MAX / (255u * 255u);
}

void stepLed(uint32_t now) {
  if (!ledOk) return;
  Rgb c = ledColour(now);
  if (c.r == shown.r && c.g == shown.g && c.b == shown.b) return;   // no LEDC write needed
  shown = c;
  pwmWrite(PIN_RGB_R, RGB_LEDC_CH_R, gammaDuty(c.r));   // common cathode: more duty = brighter
  pwmWrite(PIN_RGB_G, RGB_LEDC_CH_G, gammaDuty(c.g));
  pwmWrite(PIN_RGB_B, RGB_LEDC_CH_B, gammaDuty(c.b));
}

void setDoor(DoorLed d, uint32_t now) {
  if (d == door) return;
  fadeFrom  = shown;            // fade from whatever is visible now
  fadeStart = now;
  door      = d;
  doorSince = now;
}

// ================= task =================
void handle(const Cmd& c, uint32_t now) {
  switch (c.kind) {
    case CmdKind::Play:   queueSound((Sound)c.value); break;
    case CmdKind::Door:   setDoor((DoorLed)c.value, now); break;
    case CmdKind::Denied:
      queueSound(Sound::Fail);
      denied      = true;
      deniedStart = now;
      break;
  }
}

void feedbackTask(void*) {
  watchdog_register();   // [M2 Watchdog]
  Cmd c;
  for (;;) {
    // Sleep one step, or less when a command arrives
    if (xQueueReceive(cmdQueue, &c, pdMS_TO_TICKS(FEEDBACK_STEP_MS)) == pdTRUE) {
      uint32_t now = millis();
      handle(c, now);
      while (xQueueReceive(cmdQueue, &c, 0) == pdTRUE) handle(c, now);
    }
    uint32_t now = millis();
    stepSound(now);
    stepLed(now);
    watchdog_feed();
  }
}

void post(CmdKind k, uint8_t v) {
  if (!cmdQueue) return;
  Cmd c{k, v};
  xQueueSend(cmdQueue, &c, 0);   // never wait: feedback must not stall the lock
}

}  // namespace

void feedback_begin() {
  cmdQueue = xQueueCreate(FEEDBACK_QUEUE_LENGTH, sizeof(Cmd));   // [M3 Multitasking]

  ledOk = pwmAttach(PIN_RGB_R, RGB_LEDC_CH_R, RGB_LEDC_FREQ_HZ, RGB_LEDC_RES_BITS) &&
          pwmAttach(PIN_RGB_G, RGB_LEDC_CH_G, RGB_LEDC_FREQ_HZ, RGB_LEDC_RES_BITS) &&
          pwmAttach(PIN_RGB_B, RGB_LEDC_CH_B, RGB_LEDC_FREQ_HZ, RGB_LEDC_RES_BITS);
  if (ledOk) Serial.printf("[RGB] ready on R %d, G %d, B %d, self-test\n", PIN_RGB_R, PIN_RGB_G, PIN_RGB_B);
  else       Serial.println("[RGB] LEDC setup FAILED");

  if (BUZZER_ENABLED) {
    buzzerOk = pwmAttach(PIN_BUZZER, BUZZER_LEDC_CHANNEL, BUZZER_BASE_FREQ_HZ, BUZZER_LEDC_RES_BITS);
    if (buzzerOk) { buzzerTone(0, false); Serial.printf("[BUZZER] ready on GPIO %d, self-test beep\n", PIN_BUZZER); }
    else          Serial.printf("[BUZZER] LEDC setup FAILED on GPIO %d\n", PIN_BUZZER);
  } else {
    Serial.println("[BUZZER] disabled in config.h (BUZZER_ENABLED = false)");
  }

  uint32_t now = millis();
  selfTestEnd = now + 3 * RGB_SELFTEST_STEP_MS;
  fadeFrom    = BLUE;           // self-test ends on blue, then fades to the door colour
  fadeStart   = selfTestEnd;
  doorSince   = now;
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(feedbackTask, "feedback", TASK_STACK_FEEDBACK, nullptr,
                          TASK_PRIO_FEEDBACK, nullptr, APP_CORE);
  feedback_play(Sound::Success);   // audible check at every boot
}

void feedback_play(Sound s)       { post(CmdKind::Play, (uint8_t)s); }
void feedback_setDoor(DoorLed d)  { post(CmdKind::Door, (uint8_t)d); }
void feedback_denied()            { post(CmdKind::Denied, 0); }
