// =============================================================
//  access_log  -  access_log.csv in LittleFS (Feature 8)
//
//  Columns: time,name,method,result,note
//  accessLog_add() is safe from any task and returns at once:
//  the entry goes to a RAM ring (newest LOG_RECENT, for the
//  dashboard) and to a queue; the log task writes the file, so a
//  slow flash write never delays the security task.
//  At LOG_MAX_BYTES the file is renamed to access_log.old.csv and
//  a new one starts (at most ~2 x 50 KB of flash).
// =============================================================
#pragma once
#include <Arduino.h>

enum class LogMethod : uint8_t { Card, Pin, Button, Web, Telegram, System };

struct LogEntry {
  char time[20];     // "2026-12-08 14:05:32", or "T+123s" before NTP sync
  char name[16];     // user name, "-" if unknown
  char method[9];    // card / pin / button / web / telegram / system
  char result[12];   // GRANTED, DENIED, BLOCKED, OPEN, CLOSE, AWAY, ...
  char note[40];
};

void        accessLog_begin();   // after storage_begin(): loads the newest entries, starts the task
void        accessLog_add(LogMethod method, const char* name, const char* result, const char* note = "");
uint8_t     accessLog_recent(LogEntry* out, uint8_t max);   // newest first; returns the count
const char* accessLog_methodName(LogMethod method);
