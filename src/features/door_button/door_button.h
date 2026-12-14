// =========================================================
//  door_button - push button on the inside of the door
//  Feature: 3 Servo door + door button
//  Module : M1 External interfacing (interrupt), M3 Multitasking
//  Flow   : press pulls GPIO LOW -> ISR wakes the button task -> debounce + re-read
//           -> EventType::DoorButton. security decides: open / close / re-open.
// =========================================================
#pragma once

void door_button_begin();
