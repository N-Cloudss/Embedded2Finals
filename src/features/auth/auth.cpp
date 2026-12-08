#include "auth.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace {

struct User {
  char    uid[UID_STR_LEN + 1];
  char    name[USER_NAME_LEN + 1];
  char    pin[PIN_MAX_LEN + 1];    // "" = card only
  Role    role;
  int16_t startMin;                // guest hours in minutes after midnight, -1 = no limit
  int16_t endMin;
};

User    users[MAX_USERS];
uint8_t userCount = 0;

// Same content as data/users.json: keeps the demo usable if the file
// was never uploaded. Serial warns loudly when this is used.
const char DEFAULT_USERS[] = R"([
  { "uid": "4BC48A77", "name": "Owner", "role": "master", "pin": "123456" },
  { "uid": "796CADE6", "name": "Guest", "role": "guest",  "pin": "123456", "hours": "08:00-17:00" }
])";

void copyUpper(char* dst, const char* src, size_t size) {
  size_t i = 0;
  for (; src[i] && i + 1 < size; i++) dst[i] = toupper((unsigned char)src[i]);
  dst[i] = '\0';
}

bool validPin(const char* pin) {
  size_t len = strlen(pin);
  if (len == 0) return true;                               // card-only user
  if (len < PIN_MIN_LEN || len > PIN_MAX_LEN) return false;
  for (size_t i = 0; i < len; i++) if (!isdigit((unsigned char)pin[i])) return false;
  return true;
}

// "08:00-17:00" -> 480, 1020. Returns false if the text is malformed.
bool parseHours(const char* text, int16_t& start, int16_t& end) {
  int h1, m1, h2, m2;
  if (sscanf(text, "%d:%d-%d:%d", &h1, &m1, &h2, &m2) != 4) return false;
  if (h1 < 0 || h1 > 23 || h2 < 0 || h2 > 24 || m1 < 0 || m1 > 59 || m2 < 0 || m2 > 59) return false;
  start = h1 * 60 + m1;
  end   = h2 * 60 + m2;
  return true;
}

bool loadUsers(JsonDocument& doc) {
  JsonArrayConst list = doc.as<JsonArrayConst>();
  if (list.isNull()) return false;

  userCount = 0;
  for (JsonObjectConst u : list) {
    if (userCount >= MAX_USERS) {
      Serial.printf("[AUTH] more than %u users, rest ignored\n", MAX_USERS);
      break;
    }
    const char* role = u["role"] | "";
    const char* pin  = u["pin"]  | "";
    User& dst = users[userCount];

    if      (strcmp(role, "master") == 0) dst.role = Role::Master;
    else if (strcmp(role, "guest")  == 0) dst.role = Role::Guest;
    else { Serial.printf("[AUTH] skipped user with role '%s'\n", role); continue; }

    if (!validPin(pin)) { Serial.printf("[AUTH] skipped user: bad PIN '%s'\n", pin); continue; }

    copyUpper(dst.uid, u["uid"] | "", sizeof(dst.uid));
    strlcpy(dst.name, u["name"] | "?", sizeof(dst.name));
    strlcpy(dst.pin, pin, sizeof(dst.pin));

    dst.startMin = dst.endMin = -1;
    const char* hours = u["hours"] | "";
    if (dst.role == Role::Guest && hours[0] && !parseHours(hours, dst.startMin, dst.endMin)) {
      Serial.printf("[AUTH] %s: bad hours '%s', guest has no time limit\n", dst.name, hours);
    }
    userCount++;
  }
  return userCount > 0;
}

bool inSchedule(const User& u) {
  if (u.role == Role::Master || u.startMin < 0) return true;
  struct tm now;
  if (!getLocalTime(&now, 0)) {               // no NTP clock yet (Feature 8)
    Serial.println("[AUTH] time unknown, guest schedule not checked");
    return true;
  }
  int16_t m = now.tm_hour * 60 + now.tm_min;
  if (u.startMin <= u.endMin) return m >= u.startMin && m < u.endMin;
  return m >= u.startMin || m < u.endMin;     // overnight, e.g. 22:00-06:00
}

AuthResult makeResult(const User& u) {
  AuthResult r;
  r.role       = u.role;
  r.scheduleOk = inSchedule(u);
  strlcpy(r.name, u.name, sizeof(r.name));
  if (u.startMin >= 0) {
    snprintf(r.hours, sizeof(r.hours), "%02d:%02d-%02d:%02d",
             u.startMin / 60, u.startMin % 60, u.endMin / 60, u.endMin % 60);
  }
  return r;
}

}  // namespace

bool auth_begin() {
  JsonDocument doc;
  bool fromFile = false;

  File f = LittleFS.open(USERS_FILE, "r");
  if (f) {
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) Serial.printf("[AUTH] %s: %s\n", USERS_FILE, err.c_str());
    else     fromFile = loadUsers(doc);
  } else {
    Serial.printf("[AUTH] %s not found (upload the data/ folder)\n", USERS_FILE);
  }

  if (!fromFile) {
    Serial.println("[AUTH] WARNING: using built-in default users");
    doc.clear();
    deserializeJson(doc, DEFAULT_USERS);
    loadUsers(doc);
  }

  for (uint8_t i = 0; i < userCount; i++) {
    Serial.printf("[AUTH] user %-15s %-6s uid=%s\n", users[i].name,
                  users[i].role == Role::Master ? "master" : "guest", users[i].uid);
  }
  return fromFile;
}

AuthResult auth_checkPin(const char* pin) {
  for (uint8_t i = 0; i < userCount; i++) {
    if (users[i].pin[0] && strcmp(users[i].pin, pin) == 0) return makeResult(users[i]);
  }
  return AuthResult{};
}

AuthResult auth_checkCard(const char* uid) {
  char wanted[UID_STR_LEN + 1];
  copyUpper(wanted, uid, sizeof(wanted));
  for (uint8_t i = 0; i < userCount; i++) {
    if (users[i].uid[0] && strcmp(users[i].uid, wanted) == 0) return makeResult(users[i]);
  }
  return AuthResult{};
}
