// =========================================================
//  access_log - access_log.csv in LittleFS (who, method, result, time)
//  Feature: 8 Wi-Fi (access log, shown on the dashboard and in Telegram /log)
//  Module : M5 Nonvolatile storage, M3 Multitasking
//  Flow   : accessLog_add() from any task -> RAM ring (newest LOG_RECENT) + queue
//           -> log task appends the file, so a slow flash write never delays security.
//           At LOG_MAX_BYTES the file becomes access_log.old.csv and a new one starts.
// =========================================================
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
