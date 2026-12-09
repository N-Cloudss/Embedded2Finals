// =============================================================
//  secrets_example.h - template for your credentials
//  Copy this file to secrets.h (same folder) and fill it in.
//  secrets.h is in .gitignore, so it never goes to GitHub.
//  Needed from Feature 8 (Wi-Fi).
// =============================================================
#pragma once

#define WIFI_SSID          "your-wifi-name"
#define WIFI_PASSWORD      "your-wifi-password"

#define TELEGRAM_BOT_TOKEN "123456789:ABCdefGhIJKlmNoPQRsTUVwxyZ"
#define TELEGRAM_CHAT_ID   "123456789"

// Second password, asked on the /update page before firmware is written (Feature 10)
#define OTA_PASSWORD       "change-me-too"

// Web dashboard login (HTTP basic auth)
#define WEB_USER           "admin"
#define WEB_PASSWORD       "change-me"
