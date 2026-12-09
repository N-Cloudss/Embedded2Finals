// =============================================================
//  network  -  Wi-Fi, mDNS, NTP clock, web dashboard (Feature 8)
//
//  Everything runs in ONE network task on core 0 (next to the
//  Wi-Fi stack), at the lowest priority. The door system on core 1
//  never waits for it: with Wi-Fi down, PIN / card / button work
//  exactly the same.
//
//  Dashboard (files in data/web/, served from LittleFS, all routes
//  behind HTTP basic auth from secrets.h):
//    GET  /              index.html (+ style.css, app.js)
//    GET  /api/status    door, security, mode, light, time (JSON)
//    GET  /api/log       newest LOG_RECENT log entries (JSON)
//    POST /api/cmd       action=open|close|away|home|unblock|pir_on|pir_off
//                        -> event bus
//    GET  /log.csv       full access log download
//    GET/POST /update    firmware upload page (ota module, Feature 10)
// =============================================================
#pragma once
#include <Arduino.h>

void network_begin();          // starts the network task (after storage, log, security)
bool network_isConnected();
bool network_timeSynced();     // true once NTP has set the clock
