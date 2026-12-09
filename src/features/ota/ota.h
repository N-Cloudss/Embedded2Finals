// =============================================================
//  ota  -  firmware update over Wi-Fi (Feature 10, module M8)
//
//  GET  /update  upload page (built into the firmware, so it works
//                even when LittleFS / data/ is broken)
//  POST /update  the .bin; needs the dashboard login AND the
//                OTA_PASSWORD header, checked before any flash write
//
//  Why a failed update cannot brick the board:
//   1. The new image is written to the OTHER app slot (app0/app1).
//      The running firmware is never touched; only a complete image
//      that passes the checksum/chip check is marked for boot.
//   2. Rollback: the new firmware boots "pending verify" and marks
//      itself valid only after running OTA_CONFIRM_MS. A crash or
//      watchdog reset before that makes the bootloader return to
//      the old firmware.
//
//  The upload runs inside the network task (core 0). Progress is
//  posted on the event bus; security closes the door, ignores the
//  keypad/RFID and shows "UPDATING x%".
// =============================================================
#pragma once
#include <Arduino.h>
#include <WebServer.h>

void ota_begin();     // early in setup(): reports the running slot / pending verify
void ota_addRoutes(WebServer& server, bool (*requireAuth)());   // from the network task
void ota_poll();      // from the network task loop: confirms the new firmware after OTA_CONFIRM_MS
bool ota_inProgress();
const char* ota_lastError();
