// storage - see storage.h
#include "storage.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#include <esp_flash.h>
#endif

namespace {
constexpr const char* PREFS_NAMESPACE = "hub";   // NVS namespace for all project flags

// Shows on Serial which flash layout is really on the chip:
// LittleFS lives in the "spiffs" data partition; OTA needs app0 + app1.
void printPartitions() {
  uint32_t configured = ESP.getFlashChipSize();
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  uint32_t physical = 0;
  esp_flash_get_physical_size(nullptr, &physical);
  Serial.printf("[STORAGE] flash chip %u MB, sketch built for %u MB\n",
                (unsigned)(physical >> 20), (unsigned)(configured >> 20));
#else
  Serial.printf("[STORAGE] sketch built for %u MB flash\n", (unsigned)(configured >> 20));
#endif
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
  for (; it; it = esp_partition_next(it)) {
    const esp_partition_t* p = esp_partition_get(it);
    Serial.printf("[STORAGE]   %-9s 0x%06X  %5u KB%s\n", p->label, (unsigned)p->address,
                  (unsigned)(p->size / 1024), p == running ? "  <- running app" : "");
  }
  esp_partition_iterator_release(it);
}
}

bool storage_begin() {
  printPartitions();
  // formatOnFail = true: a blank chip gets an empty file system instead of
  // a dead mount. Upload data/ afterwards to put users.json on it.
  if (!LittleFS.begin(true)) {   // [M5 NVS] LittleFS
    Serial.println("[STORAGE] LittleFS mount failed");
    return false;
  }
  Serial.printf("[STORAGE] LittleFS ok, %u of %u bytes used\n",
                (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  return true;
}

// Open/close Preferences per call: it is used rarely, and this keeps it
// safe to call from any task without sharing an open handle.
bool storage_loadFlag(const char* key, bool fallback) {
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, true);    // [M5 NVS] Preferences, read-only
  bool v = prefs.getBool(key, fallback);
  prefs.end();
  return v;
}

void storage_saveFlag(const char* key, bool value) {
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, false);
  prefs.putBool(key, value);   // [M5 NVS] survives reboot and power loss
  prefs.end();
}

void storage_loadString(const char* key, char* out, size_t size) {
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, true);
  out[0] = '\0';
  if (prefs.isKey(key)) prefs.getString(key, out, size);
  prefs.end();
}

void storage_saveString(const char* key, const char* value) {
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, false);
  prefs.putString(key, value);
  prefs.end();
}
