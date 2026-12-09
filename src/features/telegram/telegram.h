// =============================================================
//  telegram  -  Telegram bot over HTTPS (Feature 8B)
//
//  One task on core 0 (lowest priority) does all network I/O:
//    1. send queued messages (alerts from any task),
//    2. getUpdates long-poll (TG_POLL_TIMEOUT_S) for commands,
//  over one reused TLS connection, certificate checked against
//  the Go Daddy G2 root (telegram_cert.h).
//
//  telegram_send() never blocks: it timestamps the text and puts
//  it in a queue (TG_OUT_QUEUE_LENGTH). While Wi-Fi is down the
//  messages wait; when the queue is full the oldest is dropped.
//
//  Only TELEGRAM_CHAT_ID may give commands. Commands that change
//  something (open/close/away/home) become RemoteCommand events,
//  exactly like dashboard buttons: security decides and replies.
// =============================================================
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
