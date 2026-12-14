// =========================================================
//  telegram - Telegram bot over HTTPS: alerts to the phone and commands from it
//  Feature: 8 Wi-Fi (Part B: Telegram bot), 9 /hang demo
//  Module : M4 External API, M7 Mobile interaction, M3 Multitasking
//  Flow   : one task on core 0: send queued messages, then getUpdates long-poll,
//           over one reused TLS connection checked against the Go Daddy G2 root.
//           telegram_send() never blocks (queue; oldest dropped while offline).
//           Only TELEGRAM_CHAT_ID is obeyed; commands become RemoteCommand events.
// =========================================================
#pragma once
#include <Arduino.h>

// Inline keyboard attached to a message
enum class TgButtons : uint8_t {
  None,
  Menu,          // Status / Log, Open / Close, AWAY / HOME
  StatusOnly,    // View status
  MotionAlert,   // View status / Set HOME
  ConfirmOpen,   // Yes, open / Cancel
  ConfirmHang,   // Yes, hang / Cancel (watchdog demo)
};

void telegram_begin();   // after network_begin()
void telegram_send(const char* text, TgButtons buttons = TgButtons::None);   // any task, non-blocking
