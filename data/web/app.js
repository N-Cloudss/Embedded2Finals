// Polls the ESP32 every few seconds; buttons only send a request,
// the ESP32's security task decides what actually happens.
const REFRESH_MS = 3000;
const $ = (id) => document.getElementById(id);

const CLASS = {
  door:     { OPEN: "warn", CLOSING: "warn", LOCKED: "ok" },
  security: { NORMAL: "ok", COOLDOWN: "warn", BLOCKED: "bad", UPDATING: "warn" },
  mode:     { HOME: "ok", AWAY: "warn" },
  light:    { ON: "warn", OFF: "", "PIR OFF": "bad" },
};

function setValue(id, text) {
  const el = $(id);
  el.textContent = text;
  el.className = "value " + ((CLASS[id] || {})[text] || "");
}

async function getJson(url) {
  const r = await fetch(url, { cache: "no-store" });
  if (!r.ok) throw new Error(r.status);
  return r.json();
}

async function refreshStatus() {
  try {
    const s = await getJson("/api/status");
    setValue("door", s.door);
    setValue("mode", s.mode);
    setValue("security", s.security);
    setValue("light", s.pir ? s.light : "PIR OFF");
    $("pir").textContent = s.pir ? "PIR sensor on" : "PIR sensor off: light disabled";
    const pirBtn = $("pirBtn");
    pirBtn.dataset.action = s.pir ? "pir_off" : "pir_on";
    pirBtn.textContent    = s.pir ? "Turn PIR off" : "Turn PIR on";
    pirBtn.className      = s.pir ? "muted" : "";
    // Unblock only makes sense after failed attempts (BLOCKED, cooldown, or tries used)
    $("unblockBtn").disabled = s.security === "NORMAL" && s.triesLeft >= s.maxTries;
    $("unblockBtn").textContent = s.security === "BLOCKED" ? "Unblock (BLOCKED)" : "Reset failed attempts";
    $("clock").textContent = s.time ? s.time.slice(11, 16) : "--:--";
    $("meta").textContent =
      `Firmware v${s.fw} · ${s.time ? s.time + " WIB" : "Clock not synced"} · IP ${s.ip} · Wi-Fi ${s.rssi} dBm · up ${Math.floor(s.uptime / 60)} min` +
      (s.users === "littlefs" ? ` · ${s.userCount} users from LittleFS` : " · WARNING: demo users (users.json not uploaded)") +
      (s.security !== "BLOCKED" ? ` · ${s.triesLeft} tries left` : "");
  } catch (e) {
    $("meta").textContent = "ESP32 not reachable, retrying...";
  }
}

async function refreshLog() {
  try {
    const rows = await getJson("/api/log");
    const body = $("log");
    body.innerHTML = "";
    if (!rows.length) {
      body.innerHTML = '<tr><td colspan="5">No entries yet</td></tr>';
      return;
    }
    for (const e of rows) {
      const tr = document.createElement("tr");
      for (const key of ["time", "name", "method", "result", "note"]) {
        const td = document.createElement("td");
        td.textContent = e[key];          // textContent: log text is never run as HTML
        tr.appendChild(td);
      }
      body.appendChild(tr);
    }
  } catch (e) { /* keep the old table until the next refresh */ }
}

async function sendCommand(action, button) {
  if (action === "unblock" && !confirm("Clear the lockout? PIN and cards will work again.")) return;
  button.disabled = true;
  try {
    const r = await fetch("/api/cmd?action=" + action, { method: "POST" });
    const j = await r.json();
    $("cmdResult").textContent = j.ok ? `Sent: ${button.textContent}` : `Error: ${j.error}`;
  } catch (e) {
    $("cmdResult").textContent = "Command failed: ESP32 not reachable";
  }
  button.disabled = false;
  setTimeout(() => { refreshStatus(); refreshLog(); }, 400);   // show the result quickly
}

// dataset.action is read at click time: the PIR button switches between on/off
document.querySelectorAll("button[data-action]").forEach((b) =>
  b.addEventListener("click", () => sendCommand(b.dataset.action, b)));

function tick() { refreshStatus(); refreshLog(); }
tick();
setInterval(tick, REFRESH_MS);
