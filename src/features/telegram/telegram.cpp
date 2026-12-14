// telegram - see telegram.h
#include "telegram.h"
#include "telegram_cert.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../network/network.h"
#include "../security/security.h"
#include "../home_mode/home_mode.h"
#include "../light/light.h"
#include "../access_log/access_log.h"
#include "../ota/ota.h"
#include "../watchdog/watchdog.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

#if __has_include("../../config/secrets.h")
#include "../../config/secrets.h"
#endif
#if !defined(TELEGRAM_BOT_TOKEN) || !defined(TELEGRAM_CHAT_ID)
#error "secrets.h needs TELEGRAM_BOT_TOKEN and TELEGRAM_CHAT_ID (see secrets_example.h)"
#endif

namespace {

struct OutMsg {
  char      text[TG_TEXT_LEN];
  TgButtons buttons;
};

QueueHandle_t    outQueue = nullptr;
WiFiClientSecure tls;
HTTPClient       http;
int32_t          nextUpdate = 0;      // getUpdates offset (confirms handled updates)

// ---------------- HTTPS ----------------
// [M4 External API] POST a JSON body to a Bot API method. Returns the HTTP code (<= 0 = network error).
// The watchdog is fed between the steps; each step has its own time limit
// (TCP connect, TLS handshake, reply), all well under WDT_TIMEOUT_S.
int apiCall(const char* method, const JsonDocument& body, JsonDocument* reply) {
  watchdog_feed();
  if (!tls.connected()) {
    if (!tls.connect(TG_HOST, 443, (int32_t)TG_CONNECT_MS)) {
      Serial.printf("[TG] %s: cannot connect to %s\n", method, TG_HOST);
      tls.stop();
      return -1;
    }
    watchdog_feed();                   // HTTPClient reuses this open connection
  }
  String url = String("https://") + TG_HOST + "/bot" + TELEGRAM_BOT_TOKEN + "/" + method;
  if (!http.begin(tls, url)) return -1;
  http.addHeader("Content-Type", "application/json");
  String payload;
  serializeJson(body, payload);
  int code = http.POST(payload);
  if (code > 0 && reply) {
    String resp = http.getString();
    DeserializationError err = deserializeJson(*reply, resp);
    if (err) Serial.printf("[TG] %s: bad JSON reply (%s)\n", method, err.c_str());
  }
  http.end();                          // keeps the TLS connection open (setReuse)
  if (code <= 0) Serial.printf("[TG] %s failed: %s\n", method, http.errorToString(code).c_str());
  else if (code != 200) Serial.printf("[TG] %s: HTTP %d\n", method, code);
  return code;
}

// ---------------- keyboards ----------------
void addButton(JsonArray row, const char* text, const char* data) {
  JsonObject b = row.add<JsonObject>();
  b["text"] = text;
  b["callback_data"] = data;
}

void addKeyboard(JsonDocument& body, TgButtons buttons) {
  if (buttons == TgButtons::None) return;
  JsonArray rows = body["reply_markup"]["inline_keyboard"].to<JsonArray>();
  switch (buttons) {
    case TgButtons::Menu: {
      JsonArray r1 = rows.add<JsonArray>();
      addButton(r1, "Status", "/status");   addButton(r1, "Log", "/log");
      JsonArray r2 = rows.add<JsonArray>();
      addButton(r2, "Open door", "/open");  addButton(r2, "Close door", "/close");
      JsonArray r3 = rows.add<JsonArray>();
      addButton(r3, "Set AWAY", "/away");   addButton(r3, "Set HOME", "/home");
      break;
    }
    case TgButtons::StatusOnly:
      addButton(rows.add<JsonArray>(), "View status", "/status");
      break;
    case TgButtons::MotionAlert: {
      JsonArray r = rows.add<JsonArray>();
      addButton(r, "View status", "/status"); addButton(r, "Set HOME", "/home");
      break;
    }
    case TgButtons::ConfirmOpen: {
      JsonArray r = rows.add<JsonArray>();
      addButton(r, "Yes, open", "open_yes");  addButton(r, "Cancel", "cancel");
      break;
    }
    case TgButtons::ConfirmHang: {
      JsonArray r = rows.add<JsonArray>();
      addButton(r, "Yes, hang", "hang_yes");  addButton(r, "Cancel", "cancel");
      break;
    }
    case TgButtons::None:
      break;
  }
}

// Send right now (task only). Returns false on a network error, true otherwise
// (also for a 4xx: retrying a rejected message would block the queue forever).
bool sendNow(const char* text, TgButtons buttons) {
  JsonDocument body;
  body["chat_id"] = TELEGRAM_CHAT_ID;
  body["text"]    = text;
  addKeyboard(body, buttons);
  int code = apiCall("sendMessage", body, nullptr);
  return code > 0;
}

// ---------------- message text ----------------
void timeNow(char* out, size_t size, const char* fmt) {
  struct tm t;
  if (getLocalTime(&t, 0)) strftime(out, size, fmt, &t);
  else                     strlcpy(out, "--", size);
}

String statusText(const char* title) {
  SecurityStatus s = security_getStatus();
  char now[24];
  timeNow(now, sizeof(now), "%Y-%m-%d %H:%M");
  String t = title;
  t += "\nDoor: ";     t += s.door;
  t += "\nMode: ";     t += homeMode_isAway() ? "AWAY" : "HOME";
  t += "\nSecurity: "; t += s.security;
  if (strcmp(s.security, "BLOCKED") != 0) { t += " ("; t += s.triesLeft; t += " tries left)"; }
  t += "\nLight: ";    t += light_pirEnabled() ? (light_isOn() ? "ON" : "OFF") : "PIR off";
  t += "\nTime: ";     t += now; t += " WIB";
  t += "\nFirmware: "; t += FIRMWARE_VERSION;
  return t;
}

String logText() {
  static LogEntry entries[TG_LOG_ENTRIES];
  uint8_t n = accessLog_recent(entries, TG_LOG_ENTRIES);
  String t = "Last " + String(n) + " log entries (newest first):";
  for (uint8_t i = 0; i < n; i++) {
    t += "\n"; t += entries[i].time;
    t += " | "; t += entries[i].name;
    t += " | "; t += entries[i].method;
    t += " | "; t += entries[i].result;
    if (entries[i].note[0]) { t += " | "; t += entries[i].note; }
  }
  if (n == 0) t += "\n(empty)";
  return t;
}

// ---------------- commands ----------------
void postRemote(RemoteCmd cmd) {
  Event e{};
  e.type = EventType::RemoteCommand;
  e.data = remoteCmd_pack(cmd, RemoteSource::Telegram);
  if (!eventBus_post(e, pdMS_TO_TICKS(50))) sendNow("System busy, try again.", TgButtons::None);
  // security replies with the real outcome via telegram_send()
}

// [M7 Mobile control] cmd = "/status", "open_yes", ... ; msgDate = unix time of the message the button sits on (0 = typed)
void handleCommand(String cmd, const char* from, uint32_t msgDate) {
  int at = cmd.indexOf('@');                  // "/status@MyBot" in group-style commands
  if (at > 0) cmd = cmd.substring(0, at);
  int sp = cmd.indexOf(' ');
  if (sp > 0) cmd = cmd.substring(0, sp);
  cmd.toLowerCase();
  Serial.printf("[TG] command %s from %s\n", cmd.c_str(), from);
  accessLog_add(LogMethod::Telegram, from, "CMD", cmd.c_str());

  if (cmd == "/start" || cmd == "/menu" || cmd == "/help") {
    sendNow("Smart Access Hub\n/status /log /open /close /away /home", TgButtons::Menu);
  } else if (cmd == "/status") {
    sendNow(statusText("Status").c_str(), TgButtons::Menu);
  } else if (cmd == "/log") {
    sendNow(logText().c_str(), TgButtons::StatusOnly);
  } else if (cmd == "/open") {
    sendNow("Open the door?", TgButtons::ConfirmOpen);   // one tap must not open the door
  } else if (cmd == "open_yes") {
    time_t now = time(nullptr);
    if (msgDate && now > (time_t)msgDate + (time_t)TG_BUTTON_MAX_AGE_S) {
      sendNow("That confirmation expired. Send /open again.", TgButtons::None);
      accessLog_add(LogMethod::Telegram, from, "DENIED", "expired open button");
    } else {
      postRemote(RemoteCmd::Open);
    }
  } else if (cmd == "/hang") {
    sendNow("Watchdog demo: stop the security task on purpose?\n"
            "The keypad and OLED freeze and the board restarts by itself in about 10 s.",
            TgButtons::ConfirmHang);
  } else if (cmd == "hang_yes") {
    time_t now = time(nullptr);
    if (msgDate && now > (time_t)msgDate + (time_t)TG_BUTTON_MAX_AGE_S) {
      sendNow("That confirmation expired. Send /hang again.", TgButtons::None);
    } else {
      postRemote(RemoteCmd::Hang);
    }
  } else if (cmd == "cancel") {
    sendNow("Cancelled.", TgButtons::None);
  } else if (cmd == "/close") {
    postRemote(RemoteCmd::Close);
  } else if (cmd == "/away") {
    postRemote(RemoteCmd::SetAway);
  } else if (cmd == "/home") {
    postRemote(RemoteCmd::SetHome);
  } else {
    sendNow("Unknown command.", TgButtons::Menu);
  }
}

bool fromOwner(JsonObjectConst chat) {
  char id[24];
  snprintf(id, sizeof(id), "%lld", chat["id"].as<long long>());
  return strcmp(id, TELEGRAM_CHAT_ID) == 0;
}

void rejectStranger(JsonObjectConst chat, const char* name) {
  char note[40];
  snprintf(note, sizeof(note), "chat %lld ignored", chat["id"].as<long long>());
  Serial.printf("[TG] message from unknown %s (%s): ignored\n", note, name);
  accessLog_add(LogMethod::Telegram, name, "DENIED", note);
}

void handleUpdate(JsonObjectConst u) {
  if (u["message"].is<JsonObjectConst>()) {
    JsonObjectConst m = u["message"];
    const char* name = m["from"]["first_name"] | "?";
    if (!fromOwner(m["chat"])) { rejectStranger(m["chat"], name); return; }
    const char* text = m["text"] | "";
    if (text[0] == '/') handleCommand(text, name, 0);
    else sendNow("Use the buttons or a command.", TgButtons::Menu);
  } else if (u["callback_query"].is<JsonObjectConst>()) {
    JsonObjectConst q = u["callback_query"];
    JsonDocument ack;                          // stop the button's loading spinner
    ack["callback_query_id"] = q["id"];
    apiCall("answerCallbackQuery", ack, nullptr);
    const char* name = q["from"]["first_name"] | "?";
    if (!fromOwner(q["message"]["chat"])) { rejectStranger(q["message"]["chat"], name); return; }
    handleCommand(q["data"] | "", name, q["message"]["date"] | 0u);
  }
}

bool pollUpdates(uint8_t timeoutS) {
  JsonDocument body;
  body["offset"]  = nextUpdate;
  body["timeout"] = timeoutS;
  body["limit"]   = 5;
  JsonArray allowed = body["allowed_updates"].to<JsonArray>();
  allowed.add("message");
  allowed.add("callback_query");

  JsonDocument reply;
  if (apiCall("getUpdates", body, &reply) != 200) return false;
  for (JsonObjectConst u : reply["result"].as<JsonArrayConst>()) {
    nextUpdate = (u["update_id"] | 0) + 1;     // confirm it even if handling fails
    handleUpdate(u);
  }
  return true;
}

// Commands sent while the board was off must not run now (e.g. an old /open)
bool dropBacklog() {
  JsonDocument body;
  body["offset"]  = -1;                        // only the newest update
  body["timeout"] = 0;
  JsonDocument reply;
  if (apiCall("getUpdates", body, &reply) != 200) return false;
  JsonArrayConst r = reply["result"].as<JsonArrayConst>();
  if (r.size()) {
    nextUpdate = (r[r.size() - 1]["update_id"] | 0) + 1;
    Serial.println("[TG] old commands from before the boot discarded");
  }
  return true;
}

void registerCommands() {
  JsonDocument body;
  JsonArray list = body["commands"].to<JsonArray>();
  const char* cmds[][2] = {
    {"status", "Door, mode, security, light, time"}, {"log", "Last 10 log entries"},
    {"open", "Open the door (asks to confirm)"},    {"close", "Close the door"},
    {"away", "Set AWAY mode"},                       {"home", "Set HOME mode"},
    {"menu", "Show the buttons"},              {"hang", "Watchdog demo (board restarts)"},
  };
  for (auto& c : cmds) {
    JsonObject o = list.add<JsonObject>();
    o["command"] = c[0];
    o["description"] = c[1];
  }
  apiCall("setMyCommands", body, nullptr);
}

void telegramTask(void*) {
  watchdog_register();               // [M2 Watchdog]
  tls.setCACert(TELEGRAM_ROOT_CA);   // certificate checked, no setInsecure
  tls.setHandshakeTimeout(TG_HANDSHAKE_S);
  http.setReuse(true);
  http.setTimeout(TG_READ_MS);
  http.setConnectTimeout(TG_CONNECT_MS);

  bool ready = false;                          // backlog dropped, commands registered
  bool onlineSent = false;
  for (;;) {
    watchdog_feed();
    // TLS checks the certificate dates, so it needs Wi-Fi AND the NTP clock.
    // During a firmware upload Telegram pauses: the upload gets CPU and RAM.
    if (!network_isConnected() || !network_timeSynced() || ota_inProgress()) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!ready) {
      if (!dropBacklog()) { vTaskDelay(pdMS_TO_TICKS(TG_ERROR_RETRY_MS)); continue; }
      registerCommands();
      ready = true;
      Serial.println("[TG] bot ready");
    }
    if (!onlineSent) {
      String t = statusText("System online");
      t += "\nDashboard: http://" + WiFi.localIP().toString();
      if (sendNow(t.c_str(), TgButtons::Menu)) onlineSent = true;
    }

    // 1. queued alerts: peek first, remove only once Telegram has it
    OutMsg m;
    bool netOk = true;
    while (netOk && xQueuePeek(outQueue, &m, 0) == pdTRUE) {
      netOk = sendNow(m.text, m.buttons);
      if (netOk) xQueueReceive(outQueue, &m, 0);
    }
    // 2. commands (long-poll: returns at once when a command arrives)
    if (!netOk || !pollUpdates(TG_POLL_TIMEOUT_S)) {
      tls.stop();                              // start a fresh TLS session next time
      vTaskDelay(pdMS_TO_TICKS(TG_ERROR_RETRY_MS));
    }
  }
}

}  // namespace

void telegram_begin() {
  outQueue = xQueueCreate(TG_OUT_QUEUE_LENGTH, sizeof(OutMsg));   // [M3 Multitasking]
  xTaskCreatePinnedToCore(telegramTask, "telegram", TASK_STACK_TELEGRAM, nullptr,
                          TASK_PRIO_TELEGRAM, nullptr, NET_CORE);
}

void telegram_send(const char* text, TgButtons buttons) {
  if (!outQueue) return;
  OutMsg m;
  char stamp[12];
  timeNow(stamp, sizeof(stamp), "%H:%M");      // delivery may be late: keep the event time
  snprintf(m.text, sizeof(m.text), "[%s] %s", stamp, text);
  m.buttons = buttons;
  if (xQueueSend(outQueue, &m, 0) != pdTRUE) {
    OutMsg dropped;                            // full (offline): drop the oldest, keep the newest
    xQueueReceive(outQueue, &dropped, 0);
    xQueueSend(outQueue, &m, 0);
    Serial.println("[TG] queue full: oldest message dropped");
  }
  Serial.printf("[TG] queued: %s\n", text);
}
