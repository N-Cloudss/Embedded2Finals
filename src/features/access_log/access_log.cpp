// access_log - see access_log.h
#include "access_log.h"
#include "../../config/config.h"
#include <LittleFS.h>
#include <time.h>

namespace {

constexpr const char* CSV_HEADER = "time,name,method,result,note";

QueueHandle_t     queue = nullptr;
SemaphoreHandle_t ringMutex = nullptr;
LogEntry          ring[LOG_RECENT];
uint8_t           ringHead  = 0;   // next slot to write
uint8_t           ringCount = 0;

// CSV fields must not contain separators or line breaks
void copyField(char* dst, size_t size, const char* src) {
  size_t i = 0;
  for (; src && src[i] && i < size - 1; i++) {
    char c = src[i];
    dst[i] = (c == ',' || c == '"') ? ';' : (c == '\n' || c == '\r') ? ' ' : c;
  }
  dst[i] = '\0';
}

void stampTime(char* out, size_t size) {
  struct tm t;
  if (getLocalTime(&t, 0)) strftime(out, size, "%Y-%m-%d %H:%M:%S", &t);
  else                     snprintf(out, size, "T+%lus", (unsigned long)(millis() / 1000));
}

void ringPush(const LogEntry& e) {
  xSemaphoreTake(ringMutex, portMAX_DELAY);
  ring[ringHead] = e;
  ringHead = (ringHead + 1) % LOG_RECENT;
  if (ringCount < LOG_RECENT) ringCount++;
  xSemaphoreGive(ringMutex);
}

// "a,b,c,d,e" -> entry (used when reloading the file at boot)
bool parseLine(const String& line, LogEntry& e) {
  int c1 = line.indexOf(','), c2 = line.indexOf(',', c1 + 1);
  int c3 = line.indexOf(',', c2 + 1), c4 = line.indexOf(',', c3 + 1);
  if (c1 < 0 || c2 < 0 || c3 < 0 || c4 < 0) return false;
  copyField(e.time,   sizeof(e.time),   line.substring(0, c1).c_str());
  copyField(e.name,   sizeof(e.name),   line.substring(c1 + 1, c2).c_str());
  copyField(e.method, sizeof(e.method), line.substring(c2 + 1, c3).c_str());
  copyField(e.result, sizeof(e.result), line.substring(c3 + 1, c4).c_str());
  copyField(e.note,   sizeof(e.note),   line.substring(c4 + 1).c_str());
  return true;
}

void loadRecent() {
  File f = LittleFS.open(LOG_FILE, "r");
  if (!f) return;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    LogEntry e;
    if (line.length() && !line.startsWith("time,") && parseLine(line, e)) ringPush(e);
  }
  f.close();
  Serial.printf("[LOG] %u recent entries loaded from %s\n", ringCount, LOG_FILE);
}

void rotateIfFull(size_t incoming) {
  File f = LittleFS.open(LOG_FILE, "r");
  size_t size = f ? f.size() : 0;
  if (f) f.close();
  if (size + incoming <= LOG_MAX_BYTES) return;
  LittleFS.remove(LOG_OLD_FILE);
  LittleFS.rename(LOG_FILE, LOG_OLD_FILE);
  Serial.printf("[LOG] %s reached %u bytes: rotated to %s\n", LOG_FILE, (unsigned)size, LOG_OLD_FILE);
}

void logTask(void*) {
  LogEntry e;
  char line[sizeof(LogEntry) + 8];
  for (;;) {
    if (xQueueReceive(queue, &e, portMAX_DELAY) != pdTRUE) continue;
    int len = snprintf(line, sizeof(line), "%s,%s,%s,%s,%s\n", e.time, e.name, e.method, e.result, e.note);
    rotateIfFull(len);
    bool isNew = !LittleFS.exists(LOG_FILE);
    File f = LittleFS.open(LOG_FILE, "a");   // [M5 NVS] append to the CSV
    if (!f) { Serial.println("[LOG] cannot open log file"); continue; }
    if (isNew) f.println(CSV_HEADER);
    f.print(line);
    f.close();
  }
}

}  // namespace

void accessLog_begin() {
  ringMutex = xSemaphoreCreateMutex();                           // [M3 Multitasking]
  queue     = xQueueCreate(LOG_QUEUE_LENGTH, sizeof(LogEntry));
  loadRecent();
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(logTask, "log", TASK_STACK_LOG, nullptr, TASK_PRIO_LOG, nullptr, APP_CORE);
}

void accessLog_add(LogMethod method, const char* name, const char* result, const char* note) {
  if (!queue) return;
  LogEntry e;
  stampTime(e.time, sizeof(e.time));
  copyField(e.name,   sizeof(e.name),   (name && name[0]) ? name : "-");
  copyField(e.method, sizeof(e.method), accessLog_methodName(method));
  copyField(e.result, sizeof(e.result), result);
  copyField(e.note,   sizeof(e.note),   note);
  Serial.printf("[LOG] %s | %s | %s | %s | %s\n", e.time, e.name, e.method, e.result, e.note);
  ringPush(e);
  if (xQueueSend(queue, &e, 0) != pdTRUE) Serial.println("[LOG] queue full, entry not written to flash");
}

uint8_t accessLog_recent(LogEntry* out, uint8_t max) {
  xSemaphoreTake(ringMutex, portMAX_DELAY);
  uint8_t n = ringCount < max ? ringCount : max;
  for (uint8_t i = 0; i < n; i++) {
    out[i] = ring[(ringHead + LOG_RECENT - 1 - i) % LOG_RECENT];   // newest first
  }
  xSemaphoreGive(ringMutex);
  return n;
}

const char* accessLog_methodName(LogMethod method) {
  switch (method) {
    case LogMethod::Card:     return "card";
    case LogMethod::Pin:      return "pin";
    case LogMethod::Button:   return "button";
    case LogMethod::Web:      return "web";
    case LogMethod::Telegram: return "telegram";
    case LogMethod::System:   return "system";
  }
  return "?";
}
