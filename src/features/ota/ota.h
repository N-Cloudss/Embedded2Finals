// =========================================================
//  ota - firmware update over Wi-Fi at /update, with automatic rollback
//  Feature: 10 OTA
//  Module : M8 OTA, M4 Webserver
//  Flow   : GET /update (page built into the firmware), POST /update (.bin; needs the
//           dashboard login AND the OTA_PASSWORD header, checked before any flash write).
//           The image goes to the OTHER app slot; only a complete, verified image is
//           booted. The new firmware marks itself valid after OTA_CONFIRM_MS; a crash or
//           reset before that returns to the old one. Progress -> event bus -> OLED.
// =========================================================
#pragma once
#include <Arduino.h>
#include <WebServer.h>

void ota_begin();     // early in setup(): reports the running slot / pending verify
void ota_addRoutes(WebServer& server, bool (*requireAuth)());   // from the network task
void ota_poll();      // from the network task loop: confirms the new firmware after OTA_CONFIRM_MS
bool ota_inProgress();
const char* ota_lastError();
