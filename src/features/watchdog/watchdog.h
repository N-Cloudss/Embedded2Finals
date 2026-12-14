// =========================================================
//  watchdog - Task Watchdog Timer (TWDT): reboots the chip when a watched task hangs
//  Feature: 9 Watchdog
//  Module : M2 Watchdog
//  Flow   : watched tasks (security, keypad, rfid, display, feedback, network, telegram)
//           call watchdog_register() once and watchdog_feed() every loop, and never block
//           longer than WDT_WAIT_MS -> silent for WDT_TIMEOUT_S = stuck -> reboot.
//           Boot: reset reason -> OLED, Serial, access log, Telegram. Block state and
//           HOME/AWAY are in Preferences, so they come back unchanged.
// =========================================================
#pragma once
#include <Arduino.h>

void watchdog_begin();        // FIRST thing in setup(): before any task starts
void watchdog_register();     // called by a task for itself
void watchdog_feed();         // "still alive", from the registered task
void watchdog_noteHang(const char* task);   // demo: remember which task is about to hang

bool        watchdog_wasReset();   // this boot follows a watchdog reset
const char* watchdog_resetNote();  // e.g. "task security (demo /hang)", "" if unknown
void        watchdog_reportBoot(); // log + Telegram; after accessLog_begin and telegram_begin
