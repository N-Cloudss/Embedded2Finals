// rfid - see rfid.h
#include "rfid.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../watchdog/watchdog.h"
#include <SPI.h>
#include <MFRC522.h>

namespace {

MFRC522 reader(PIN_RFID_SS, PIN_RFID_RST);

// UID bytes -> "A1B2C3D4" (same format as users.json)
void uidToHex(const MFRC522::Uid& uid, char* out, size_t outSize) {
  size_t pos = 0;
  for (uint8_t i = 0; i < uid.size && pos + 2 < outSize; i++) {
    pos += snprintf(out + pos, outSize - pos, "%02X", uid.uidByte[i]);
  }
  out[pos] = '\0';
}

void rfidTask(void*) {
  char     lastUid[UID_STR_LEN + 1] = "";
  uint32_t lastSeenMs = 0;

  watchdog_register();   // [M2 Watchdog]
  for (;;) {
    watchdog_feed();
    vTaskDelay(pdMS_TO_TICKS(RFID_POLL_MS));
    if (!reader.PICC_IsNewCardPresent() || !reader.PICC_ReadCardSerial()) continue;

    Event e{EventType::Card, 0, ""};
    uidToHex(reader.uid, e.uid, sizeof(e.uid));
    reader.PICC_HaltA();   // put the card to sleep so it is not read again at once

    uint32_t now = millis();
    bool repeat = (strcmp(e.uid, lastUid) == 0) && (now - lastSeenMs < RFID_REPEAT_MS);
    lastSeenMs = now;
    if (repeat) continue;

    strncpy(lastUid, e.uid, sizeof(lastUid));
    Serial.printf("[RFID] card %s\n", e.uid);
    eventBus_post(e);
  }
}

}  // namespace

bool rfid_begin() {
  // [M1 Interfacing] SPI on any pins through the S3 GPIO matrix
  SPI.begin(PIN_RFID_SCK, PIN_RFID_MISO, PIN_RFID_MOSI, PIN_RFID_SS);
  reader.PCD_Init();

  // 0x91/0x92 = genuine RC522, 0x88/0xB2 = common clones; 0x00/0xFF = no answer
  byte version = reader.PCD_ReadRegister(MFRC522::VersionReg);
  if (version == 0x00 || version == 0xFF) return false;
  Serial.printf("[RFID] RC522 ready (version 0x%02X)\n", version);

  reader.PCD_SetAntennaGain(MFRC522::RxGain_max);   // better range on breadboard antennas
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(rfidTask, "rfid", TASK_STACK_RFID, nullptr,
                          TASK_PRIO_RFID, nullptr, APP_CORE);
  return true;
}
