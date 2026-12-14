// =========================================================
//  secrets_example - template for the credentials (placeholders only)
//  Feature: 8 Wi-Fi / dashboard / Telegram, 10 OTA
//  Module : M4 Webserver/API, M7 Wi-Fi, M8 OTA
//  Flow   : copy to secrets.h (same folder) and fill it in.
//           secrets.h is in .gitignore and is never committed.
// =========================================================
#pragma once

#define WIFI_SSID          "your-wifi-name"       // 2.4 GHz network
#define WIFI_PASSWORD      "your-wifi-password"

#define TELEGRAM_BOT_TOKEN "123456789:ABCdefGhIJKlmNoPQRsTUVwxyZ"   // from @BotFather
#define TELEGRAM_CHAT_ID   "123456789"            // only this chat is obeyed

// Second password, asked on the /update page before firmware is written
#define OTA_PASSWORD       "change-me-too"

// Web dashboard login (HTTP basic auth)
#define WEB_USER           "admin"
#define WEB_PASSWORD       "change-me"
