// =============================================================
//  watchdog  -  Task Watchdog Timer (Feature 9, module M2)
//
//  The ESP-IDF Task Watchdog (TWDT) reboots the chip when a
//  registered task stops checking in for WDT_TIMEOUT_S seconds.
//  Watched: security, keypad, rfid, display, network, telegram.
//  Each of them calls watchdog_register() once and watchdog_feed()
//  on every loop, and never blocks longer than WDT_WAIT_MS, so a
//  silent task really is a stuck task.
//  The idle tasks of both cores are watched too: a task stuck in
//  a busy loop starves its core's idle task and is caught as well.
//
//  After a watchdog reboot the reason is shown (OLED by security,
//  Serial, access log, Telegram). Blocked state and HOME/AWAY are
//  in Preferences, so they come back unchanged.
// =============================================================
#pragma once
#include <Arduino.h>

void watchdog_begin();        // FIRST thing in setup(): before any task starts
void watchdog_register();     // called by a task for itself
void watchdog_feed();         // "still alive", from the registered task
void watchdog_noteHang(const char* task);   // demo: remember which task is about to hang

bool        watchdog_wasReset();   // this boot follows a watchdog reset
const char* watchdog_resetNote();  // e.g. "task security (demo /hang)", "" if unknown
void        watchdog_reportBoot(); // log + Telegram; after accessLog_begin and telegram_begin
