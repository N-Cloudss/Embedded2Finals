// network - see network.h
#include "network.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../security/security.h"
#include "../home_mode/home_mode.h"
#include "../light/light.h"
#include "../access_log/access_log.h"
#include "../auth/auth.h"
#include "../ota/ota.h"
#include "../watchdog/watchdog.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>

#if __has_include("../../config/secrets.h")
#include "../../config/secrets.h"
#else
#error "Copy src/config/secrets_example.h to src/config/secrets.h and fill it in"
#endif
#if !defined(WIFI_SSID) || !defined(WIFI_PASSWORD)
#error "secrets.h needs WIFI_SSID and WIFI_PASSWORD"
#endif
#if !defined(WEB_USER) || !defined(WEB_PASSWORD)
#error "secrets.h needs WEB_USER and WEB_PASSWORD for the dashboard login (see secrets_example.h)"
#endif

namespace {

WebServer server(WEB_PORT);
volatile bool connected  = false;
volatile bool timeSynced = false;
bool          serverUp   = false;
bool          ntpStarted = false;

// ---------------- web helpers ----------------
bool requireAuth() {
  if (server.authenticate(WEB_USER, WEB_PASSWORD)) return true;
  server.requestAuthentication(BASIC_AUTH, "Smart Access Hub");
  return false;
}

const char* contentType(const String& path) {
  if (path.endsWith(".html")) return "text/html";
  if (path.endsWith(".css"))  return "text/css";
  if (path.endsWith(".js"))   return "application/javascript";
  if (path.endsWith(".json")) return "application/json";
  if (path.endsWith(".ico"))  return "image/x-icon";
  return "text/plain";
}

// [M4 Webserver] static dashboard files from LittleFS /web (behind the same login)
void handleFile() {
  if (!requireAuth()) return;
  String uri = server.uri();
  if (uri.endsWith("/")) uri += "index.html";
  if (uri.indexOf("..") >= 0) { server.send(400, "text/plain", "bad path"); return; }
  String path = String(WEB_ROOT) + uri;
  File f = LittleFS.open(path, "r");
  if (!f || f.isDirectory()) {
    server.send(404, "text/plain", "Not found. Upload data/ to LittleFS (see README).");
    return;
  }
  server.streamFile(f, contentType(path));
  f.close();
}

void sendJson(const JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleStatus() {
  if (!requireAuth()) return;
  SecurityStatus s = security_getStatus();
  JsonDocument doc;
  doc["door"]      = s.door;
  doc["security"]  = s.security;
  doc["triesLeft"] = s.triesLeft;
  doc["maxTries"]  = FAILS_BEFORE_BLOCK;
  doc["mode"]      = homeMode_isAway() ? "AWAY" : "HOME";
  doc["light"]     = light_isOn() ? "ON" : "OFF";
  doc["pir"]       = light_pirEnabled();
  struct tm t;
  if (getLocalTime(&t, 0)) {
    char buf[20];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    doc["time"] = buf;
  } else {
    doc["time"] = nullptr;           // dashboard shows "not synced"
  }
  doc["users"]     = auth_usersFromFile() ? "littlefs" : "demo";   // where auth got its users
  doc["userCount"] = auth_userCount();
  doc["rssi"]   = WiFi.RSSI();
  doc["ip"]     = WiFi.localIP().toString();
  doc["uptime"] = millis() / 1000;
  doc["fw"]     = FIRMWARE_VERSION;
  doc["updating"] = ota_inProgress();
  sendJson(doc);
}

void handleLog() {
  if (!requireAuth()) return;
  static LogEntry entries[LOG_RECENT];   // static: keep 2 KB off the task stack
  uint8_t n = accessLog_recent(entries, LOG_RECENT);
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (uint8_t i = 0; i < n; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["time"]   = entries[i].time;
    o["name"]   = entries[i].name;
    o["method"] = entries[i].method;
    o["result"] = entries[i].result;
    o["note"]   = entries[i].note;
  }
  sendJson(doc);
}

// [M7 Mobile control] the web only ASKS: the security task decides
// (e.g. Open is refused while BLOCKED)
void handleCmd() {
  if (!requireAuth()) return;
  String a = server.arg("action");
  RemoteCmd cmd;
  if      (a == "open")  cmd = RemoteCmd::Open;
  else if (a == "close") cmd = RemoteCmd::Close;
  else if (a == "away")  cmd = RemoteCmd::SetAway;
  else if (a == "home")  cmd = RemoteCmd::SetHome;
  else if (a == "unblock") cmd = RemoteCmd::Unblock;
  else if (a == "pir_on")  cmd = RemoteCmd::PirOn;
  else if (a == "pir_off") cmd = RemoteCmd::PirOff;
  else { server.send(400, "application/json", "{\"ok\":false,\"error\":\"unknown action\"}"); return; }

  Event e{};
  e.type = EventType::RemoteCommand;
  e.data = remoteCmd_pack(cmd, RemoteSource::Web);
  if (!eventBus_post(e, pdMS_TO_TICKS(50))) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"system busy\"}");
    return;
  }
  Serial.printf("[WEB] command '%s' queued\n", a.c_str());
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleCsv() {
  if (!requireAuth()) return;
  File f = LittleFS.open(LOG_FILE, "r");
  if (!f) { server.send(404, "text/plain", "log is empty"); return; }
  server.sendHeader("Content-Disposition", "attachment; filename=access_log.csv");
  server.streamFile(f, "text/csv");
  f.close();
}

void startServer() {
  // [M4 Webserver] REST API for the dashboard
  server.on("/api/status", HTTP_GET,  handleStatus);
  server.on("/api/log",    HTTP_GET,  handleLog);
  server.on("/api/cmd",    HTTP_POST, handleCmd);
  server.on("/log.csv",    HTTP_GET,  handleCsv);
  ota_addRoutes(server, requireAuth); // GET/POST /update
  server.onNotFound(handleFile);     // everything else = a dashboard file
  server.begin();
  serverUp = true;
  Serial.printf("[WEB] dashboard on port %u\n", WEB_PORT);
}

// ---------------- Wi-Fi state ----------------
void onConnected() {
  connected = true;
  IPAddress ip = WiFi.localIP();
  Serial.printf("[WIFI] connected, IP %s, RSSI %d dBm\n", ip.toString().c_str(), WiFi.RSSI());

  if (!ntpStarted) {                       // SNTP keeps re-syncing by itself afterwards
    configTzTime(NTP_TZ, NTP_SERVER_1, NTP_SERVER_2);   // [M4 External API] NTP clock, WIB
    ntpStarted = true;
  }
  MDNS.end();                              // restart mDNS after every reconnect
  if (MDNS.begin(NET_HOSTNAME)) {
    MDNS.addService("http", "tcp", WEB_PORT);
    Serial.printf("[WIFI] dashboard: http://%s.local  or  http://%s\n", NET_HOSTNAME, ip.toString().c_str());
  }
  if (!serverUp) startServer();

  Event e{};
  e.type = EventType::NetConnected;
  e.data = (int32_t)(uint32_t)ip;          // security shows it on the OLED
  eventBus_post(e, pdMS_TO_TICKS(20));
}

void checkClock() {
  if (timeSynced) return;
  struct tm t;
  if (getLocalTime(&t, 0) && t.tm_year > (2024 - 1900)) {
    timeSynced = true;
    char buf[20];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    Serial.printf("[NTP] time synced: %s WIB\n", buf);
    accessLog_add(LogMethod::System, "-", "NTP", "clock synced");
  }
}

void networkTask(void*) {
  watchdog_register();   // [M2 Watchdog]
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(NET_HOSTNAME);
  WiFi.setAutoReconnect(true);
  // No modem sleep: with power save the ESP32 misses incoming packets (notably on
  // phone hotspots) and the dashboard looks unreachable. USB powered, so no cost.
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // [M7 Wi-Fi] station mode, auto-reconnect
  Serial.printf("[WIFI] connecting to '%s'...\n", WIFI_SSID);
  uint32_t lastTry = millis();

  for (;;) {
    bool up = WiFi.status() == WL_CONNECTED;
    if (up && !connected) {
      onConnected();
    } else if (!up && connected) {
      connected = false;
      lastTry   = millis();
      Serial.println("[WIFI] connection lost, door keeps working offline; retrying");
    } else if (!up && millis() - lastTry >= WIFI_RETRY_MS) {
      lastTry = millis();                  // auto-reconnect did not help: start over
      Serial.println("[WIFI] still offline, retrying");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }

    if (serverUp) server.handleClient();
    if (ntpStarted) checkClock();
    ota_poll();                            // keeps a new firmware once it has run OTA_CONFIRM_MS
    watchdog_feed();
    vTaskDelay(pdMS_TO_TICKS(WEB_POLL_MS));
  }
}

}  // namespace

void network_begin() {
  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(networkTask, "network", TASK_STACK_NETWORK, nullptr,
                          TASK_PRIO_NETWORK, nullptr, NET_CORE);
}

bool network_isConnected() { return connected; }
bool network_timeSynced()  { return timeSynced; }
