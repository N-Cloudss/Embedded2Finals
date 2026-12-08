// =============================================================
//  door_button  -  push button on the inside of the door
//
//  Flow:  button pulls GPIO LOW -> EXTERNAL INTERRUPT wakes the
//         button task (no work inside the ISR)
//         -> task waits BUTTON_DEBOUNCE_MS and re-reads the pin
//         -> still LOW: posts EventType::DoorButton, waits for release
//  security decides what a press means (open / close / re-open).
// =============================================================
#pragma once

void door_button_begin();
