// watchdog - see watchdog.h
#include "watchdog.h"
#include "../../config/config.h"
#include "../access_log/access_log.h"
#include "../telegram/telegram.h"
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <esp_attr.h>
#include <string.h>

namespace {

// RTC memory keeps its content through a watchdog/software reset (not
// through power-off). The magic number tells a real note from garbage.
constexpr uint32_t HANG_MAGIC = 0x48414E47;   // "HANG"
struct HangNote { uint32_t magic; char task[16]; };
RTC_NOINIT_ATTR HangNote hangNote;

bool wdtReset = false;
char note[48] = "";

const char* reasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_SW:       return "software restart";
    case ESP_RST_PANIC:    return "crash (panic)";
    case ESP_RST_INT_WDT:  return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT:      return "other watchdog";
    case ESP_RST_BROWNOUT: return "brownout (power dip)";
    case ESP_RST_EXT:      return "reset pin";
    case ESP_RST_USB:      return "USB reset";
    default:               return "other";
  }
}

}  // namespace

void watchdog_begin() {
  esp_reset_reason_t r = esp_reset_reason();
  wdtReset = r == ESP_RST_TASK_WDT || r == ESP_RST_INT_WDT || r == ESP_RST_WDT ||
             (r == ESP_RST_PANIC && hangNote.magic == HANG_MAGIC);   // some IDF versions report the WDT abort as a panic
  if (wdtReset && hangNote.magic == HANG_MAGIC) {
    hangNote.task[sizeof(hangNote.task) - 1] = '\0';
    snprintf(note, sizeof(note), "task %s (demo /hang)", hangNote.task);
  }
  hangNote.magic = 0;                          // a note is used once
  Serial.printf("[WDT] reset reason: %s\n", reasonName(r));
  if (wdtReset) Serial.printf("[WDT] !! restarted by the watchdog %s\n", note);

  // [M2 Watchdog] the core already started the TWDT (5 s, core 0 idle only).
  // Reconfigure it: our timeout, reboot on timeout, both idle tasks watched.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {
    .timeout_ms     = WDT_TIMEOUT_S * 1000,
    .idle_core_mask = (1 << portNUM_PROCESSORS) - 1,
    .trigger_panic  = true,
  };
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
#else
  esp_task_wdt_init(WDT_TIMEOUT_S, true);      // IDF 4.x: re-init updates timeout + panic
  enableCore1WDT();                            // core 0 idle is watched by default
#endif
  Serial.printf("[WDT] task watchdog %lu s, reboot on timeout\n", (unsigned long)WDT_TIMEOUT_S);
}

void watchdog_register() {
  if (esp_task_wdt_add(nullptr) == ESP_OK)   // [M2 Watchdog] watch the calling task
    Serial.printf("[WDT] watching task '%s'\n", pcTaskGetName(nullptr));
}

void watchdog_feed() { esp_task_wdt_reset(); }   // [M2 Watchdog] "still alive"

void watchdog_noteHang(const char* task) {
  strlcpy(hangNote.task, task, sizeof(hangNote.task));
  hangNote.magic = HANG_MAGIC;
}

bool        watchdog_wasReset()  { return wdtReset; }
const char* watchdog_resetNote() { return note; }

void watchdog_reportBoot() {
  if (!wdtReset) return;
  accessLog_add(LogMethod::System, "-", "WDT RESET", note[0] ? note : "task stopped responding");
  char msg[200];
  snprintf(msg, sizeof(msg),
           "\xE2\x9A\xA0\xEF\xB8\x8F System restarted automatically by the watchdog.\n"
           "Cause: %s\nBLOCKED state and HOME/AWAY mode were kept.",
           note[0] ? note : "a task stopped responding");
  telegram_send(msg, TgButtons::StatusOnly);   // waits in the queue until Wi-Fi + clock are up
}
