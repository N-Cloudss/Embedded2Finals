// =========================================================
//  network - Wi-Fi, mDNS, NTP clock and the web dashboard
//  Feature: 8 Wi-Fi (Part A: dashboard, NTP, log download)
//  Module : M7 Wi-Fi, M4 Webserver/API, M3 Multitasking
//  Flow   : one task on core 0 at the lowest priority; the door on core 1 never waits
//           for it and works the same offline. All routes need HTTP basic auth:
//           GET / (data/web/), GET /api/status, GET /api/log, GET /log.csv,
//           POST /api/cmd?action=open|close|away|home|unblock|pir_on|pir_off -> event bus,
//           GET/POST /update (ota module)
// =========================================================
#pragma once
#include <Arduino.h>

void network_begin();          // starts the network task (after storage, log, security)
bool network_isConnected();
bool network_timeSynced();     // true once NTP has set the clock
