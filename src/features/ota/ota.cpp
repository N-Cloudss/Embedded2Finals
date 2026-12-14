// ota - see ota.h
#include "ota.h"
#include "../../config/config.h"
#include "../../core/event_bus.h"
#include "../storage/storage.h"
#include "../access_log/access_log.h"
#include "../telegram/telegram.h"
#include "../watchdog/watchdog.h"
#include <Update.h>
#include <esp_ota_ops.h>

#if __has_include("../../config/secrets.h")
#include "../../config/secrets.h"
#endif
#if !defined(OTA_PASSWORD) || !defined(WEB_USER) || !defined(WEB_PASSWORD)
#error "secrets.h needs OTA_PASSWORD, WEB_USER and WEB_PASSWORD (see secrets_example.h)"
#endif

// [M8 OTA] rollback: tell the core NOT to accept a new image at boot by
// itself; ota_poll() does it after the firmware has run OTA_CONFIRM_MS.
#ifdef CONFIG_APP_ROLLBACK_ENABLE
extern "C" bool verifyRollbackLater() { return true; }
#endif

namespace {

constexpr const char* PREF_FW_VERSION = "fw_ver";       // last confirmed version
constexpr const char* PREF_OTA_PENDING = "ota_pending"; // an OTA image was just installed

WebServer*    srv = nullptr;
bool        (*authOk)() = nullptr;
volatile bool busy = false;      // an upload is being written
bool          started = false;   // this request got past the checks (Update.begin ok)
bool          success = false;
size_t        total   = 0;       // expected size (from the page), 0 = unknown
int8_t        lastPct = -1;
bool          confirmed = false; // ota_poll() has done its one-time check
char          error[48] = "";

void post(EventType t, int32_t data, TickType_t wait) {
  Event e{};
  e.type = t;
  e.data = data;
  eventBus_post(e, wait);
}

// Upload failed: abort, keep the old firmware, tell everyone
void fail(const char* why) {
  if (Update.isRunning()) Update.abort();
  strlcpy(error, why, sizeof(error));
  Serial.printf("[OTA] FAILED: %s (old firmware kept)\n", why);
  if (started) {                         // only real attempts reach the log / phone / OLED
    accessLog_add(LogMethod::Web, "Dashboard", "OTA FAIL", why);
    char msg[120];
    snprintf(msg, sizeof(msg), "\xE2\x9D\x8C Firmware update failed: %s.\nStill running %s.", why, FIRMWARE_VERSION);
    telegram_send(msg, TgButtons::None);
    post(EventType::OtaFinished, 0, pdMS_TO_TICKS(50));
  }
  started = false;
  busy    = false;
}

const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Firmware update</title>
<style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:480px;margin:2em auto;padding:0 1em}
.card{background:#1d1d1d;border-radius:10px;padding:1.2em}
input,button{font-size:1em;margin:.4em 0;width:100%;box-sizing:border-box;padding:.6em;border-radius:6px;border:1px solid #444;background:#222;color:#eee}
button{background:#2d6cdf;border:0;cursor:pointer}button:disabled{opacity:.5}
.bar{height:14px;background:#333;border-radius:7px;overflow:hidden;margin:.6em 0}
#fill{height:100%;width:0;background:#3c9a5f}
small{color:#999}a{color:#7aa7ff}
</style></head><body>
<h2>Firmware update</h2>
<div class="card">
<p>Running version <b>%VER%</b> from slot <b>%SLOT%</b>.</p>
<label>Firmware file (<code>SmartAccessHub.ino.bin</code>)</label>
<input type="file" id="file" accept=".bin">
<label>OTA password</label>
<input type="password" id="pw" autocomplete="off">
<button id="go">Upload and install</button>
<div class="bar"><div id="fill"></div></div>
<p id="msg"><small>Do not power off during the update. If it fails, the old firmware keeps running.</small></p>
</div>
<p><a href="/">&larr; Back to the dashboard</a></p>
<script>
const $ = (id) => document.getElementById(id);
$("go").onclick = () => {
  const f = $("file").files[0];
  if (!f) { $("msg").textContent = "Choose a .bin file first."; return; }
  if (!f.name.endsWith(".bin") || f.name.includes("merged") || f.name.includes("bootloader") || f.name.includes("partitions")) {
    $("msg").textContent = "Use SmartAccessHub.ino.bin (not merged / bootloader / partitions).";
    return;
  }
  const fd = new FormData();
  fd.append("firmware", f, f.name);
  const x = new XMLHttpRequest();
  x.open("POST", "/update");
  x.setRequestHeader("X-OTA-Password", $("pw").value);
  x.setRequestHeader("X-OTA-Size", f.size);
  x.upload.onprogress = (e) => {
    if (!e.lengthComputable) return;
    const p = Math.round(e.loaded * 100 / e.total);
    $("fill").style.width = p + "%";
    $("msg").textContent = "Uploading " + p + "%";
  };
  x.onload = () => {
    if (x.status === 200) {
      $("fill").style.width = "100%";
      $("msg").textContent = "Success. Rebooting... the dashboard is back in about 15 s.";
      setTimeout(() => { location.href = "/"; }, 15000);
    } else {
      $("fill").style.width = "0";
      $("msg").textContent = "Failed: " + x.responseText;
      $("go").disabled = false;
    }
  };
  x.onerror = () => { $("msg").textContent = "Connection lost during upload."; $("go").disabled = false; };
  $("go").disabled = true;
  x.send(fd);
};
</script></body></html>
)HTML";

void handlePage() {
  if (!authOk()) return;
  String page = FPSTR(PAGE);
  page.replace("%VER%", FIRMWARE_VERSION);
  page.replace("%SLOT%", esp_ota_get_running_partition()->label);
  srv->send(200, "text/html", page);
}

// Called for every chunk of the uploaded file (network task)
void handleUpload() {
  HTTPUpload& up = srv->upload();
  watchdog_feed();                       // a 1.3 MB upload takes longer than WDT_TIMEOUT_S

  switch (up.status) {
    case UPLOAD_FILE_START: {
      started = false;
      success = false;
      error[0] = '\0';
      lastPct = -1;
      // Checked BEFORE anything is written to flash
      if (!srv->authenticate(WEB_USER, WEB_PASSWORD)) { strlcpy(error, "login required", sizeof(error)); return; }
      if (srv->header("X-OTA-Password") != OTA_PASSWORD) {
        strlcpy(error, "wrong OTA password", sizeof(error));
        Serial.println("[OTA] refused: wrong OTA password");
        accessLog_add(LogMethod::Web, "Dashboard", "DENIED", "OTA: wrong password");
        return;
      }
      if (busy) { strlcpy(error, "an update is already running", sizeof(error)); return; }
      total = (size_t)srv->header("X-OTA-Size").toInt();
      busy = true;
      Serial.printf("[OTA] receiving %s (%u bytes)\n", up.filename.c_str(), (unsigned)total);
      // [M8 OTA] write into the inactive app slot
      if (!Update.begin(total ? total : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
        busy = false;                    // not started: nothing to undo
        snprintf(error, sizeof(error), "%s", Update.errorString());
        Serial.printf("[OTA] refused: %s\n", error);
        return;
      }
      started = true;
      accessLog_add(LogMethod::Web, "Dashboard", "OTA START", up.filename.c_str());
      post(EventType::OtaStarted, 0, pdMS_TO_TICKS(50));
      break;
    }

    case UPLOAD_FILE_WRITE:
      if (!started) return;
      if (Update.write(up.buf, up.currentSize) != up.currentSize) { fail(Update.errorString()); return; }
      if (total) {
        int8_t pct = (int8_t)(Update.progress() * 100 / total);
        if (pct > 100) pct = 100;
        if (pct != lastPct && (pct - lastPct >= 2 || pct == 100)) {   // ~50 updates, not 1000
          lastPct = pct;
          post(EventType::OtaProgress, pct, 0);
        }
      }
      break;

    case UPLOAD_FILE_END:
      if (!started) return;
      // [M8 OTA] end(true): accept the received length, then check the image
      // (magic byte, chip type, SHA-256) before switching the boot slot
      if (!Update.end(true)) { fail(Update.errorString()); return; }
      success = true;
      storage_saveFlag(PREF_OTA_PENDING, true);   // [M5 NVS]
      Serial.printf("[OTA] image OK (%u bytes), new firmware boots next\n", (unsigned)up.totalSize);
      accessLog_add(LogMethod::Web, "Dashboard", "OTA OK", "rebooting into new firmware");
      post(EventType::OtaFinished, 1, pdMS_TO_TICKS(50));
      break;

    case UPLOAD_FILE_ABORTED:
      if (started) fail("upload interrupted");
      break;

    default:
      break;
  }
}

// After the whole request: answer the page, reboot on success
void handleDone() {
  if (!success) {
    if (!error[0]) strlcpy(error, "no file received", sizeof(error));
    int code = strcmp(error, "login required") == 0 ? 401
             : strcmp(error, "wrong OTA password") == 0 ? 403 : 400;
    if (started) fail(error);
    srv->send(code, "text/plain", error);
    return;
  }
  srv->send(200, "text/plain", "OK");
  for (uint32_t t = 0; t < OTA_REBOOT_DELAY_MS; t += 100) {   // page + log finish first
    watchdog_feed();
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  Serial.println("[OTA] rebooting");
  ESP.restart();
}

}  // namespace

void ota_begin() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  bool pending = esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
  Serial.printf("[OTA] firmware %s running from %s%s\n", FIRMWARE_VERSION, running->label,
                pending ? " (NEW: on probation; a crash before the confirm time rolls back)" : "");
}

void ota_addRoutes(WebServer& server, bool (*requireAuth)()) {
  srv    = &server;
  authOk = requireAuth;
  const char* headers[] = {"X-OTA-Password", "X-OTA-Size"};
  server.collectHeaders(headers, 2);      // WebServer drops other headers otherwise
  server.on("/update", HTTP_GET,  handlePage);   // [M4 Webserver]
  server.on("/update", HTTP_POST, handleDone, handleUpload);
}

// One-time check, once the firmware has run OTA_CONFIRM_MS without crashing
void ota_poll() {
  if (confirmed || millis() < OTA_CONFIRM_MS) return;
  confirmed = true;

  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();   // [M8 OTA] keep the new firmware
    Serial.println("[OTA] new firmware confirmed (rollback cancelled)");
  }

  char prev[16];
  storage_loadString(PREF_FW_VERSION, prev, sizeof(prev));
  bool viaOta = storage_loadFlag(PREF_OTA_PENDING, false);
  char msg[140];

  if (strcmp(prev, FIRMWARE_VERSION) != 0) {
    if (prev[0]) {                       // first boot ever with this feature: just remember it
      snprintf(msg, sizeof(msg), "\xE2\x9C\x85 Firmware updated: %s \xE2\x86\x92 %s (%s).",
               prev, FIRMWARE_VERSION, viaOta ? "over Wi-Fi" : "over USB");
      telegram_send(msg, TgButtons::StatusOnly);
      char note[40];
      snprintf(note, sizeof(note), "%s -> %s", prev, FIRMWARE_VERSION);
      accessLog_add(LogMethod::System, "-", "FIRMWARE", note);
      Serial.printf("[OTA] firmware updated %s\n", note);
    }
    storage_saveString(PREF_FW_VERSION, FIRMWARE_VERSION);
  } else if (viaOta) {
    if (esp_ota_get_last_invalid_partition()) {
      snprintf(msg, sizeof(msg), "\xE2\x9A\xA0\xEF\xB8\x8F The new firmware failed to start and was rolled back. "
               "Still running %s.", FIRMWARE_VERSION);
      accessLog_add(LogMethod::System, "-", "ROLLBACK", "new firmware rejected");
      Serial.println("[OTA] !! rolled back to the previous firmware");
    } else {
      snprintf(msg, sizeof(msg), "Firmware re-installed (same version %s).", FIRMWARE_VERSION);
    }
    telegram_send(msg, TgButtons::None);
  }
  if (viaOta) storage_saveFlag(PREF_OTA_PENDING, false);
}

bool ota_inProgress()       { return busy; }
const char* ota_lastError() { return error; }
