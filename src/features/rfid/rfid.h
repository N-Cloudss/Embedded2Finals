// =============================================================
//  rfid  -  RC522 card reader over SPI
//
//  Flow:  rfid task polls the reader every RFID_POLL_MS
//         -> card found: UID read and turned into a hex string
//         -> posts EventType::Card to the event bus
//  The same card is reported again only after RFID_REPEAT_MS,
//  so holding a card on the reader counts as one tap.
// =============================================================
#pragma once

bool rfid_begin();   // false if the RC522 does not answer on SPI
