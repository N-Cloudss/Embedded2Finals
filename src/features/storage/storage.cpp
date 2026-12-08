#include "storage.h"
#include <LittleFS.h>
#include <Preferences.h>

namespace {
constexpr const char* PREFS_NAMESPACE = "hub";   // NVS namespace for all project flags
}

bool storage_begin() {
  // formatOnFail = true: a blank chip gets an empty file system instead of
  // a dead mount. Upload data/ afterwards to put users.json on it.
  if (!LittleFS.begin(true)) {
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
  prefs.begin(PREFS_NAMESPACE, true);    // read-only
  bool v = prefs.getBool(key, fallback);
  prefs.end();
  return v;
}

void storage_saveFlag(const char* key, bool value) {
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, false);
  prefs.putBool(key, value);
  prefs.end();
}
