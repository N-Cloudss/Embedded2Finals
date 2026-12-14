// auth - see auth.h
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
bool    fromFile  = false;

// Fallback when users.json was never uploaded: clearly fake demo users, so
// real cards only work when the file really comes from LittleFS.
// Serial and the OLED warn when this is used. Never put real UIDs here.
const char DEFAULT_USERS[] = R"([
  { "uid": "A1B2C3D4", "name": "Demo Owner", "role": "master", "pin": "1234" },
  { "uid": "E5F6A7B8", "name": "Demo Guest", "role": "guest",  "pin": "5678", "hours": "08:00-17:00" }
])";

// Two users with the same PIN: the first match wins, so the other can never use it
void warnDuplicatePins() {
  for (uint8_t i = 0; i < userCount; i++) {
    for (uint8_t j = i + 1; j < userCount; j++) {
      if (users[i].pin[0] && strcmp(users[i].pin, users[j].pin) == 0) {
        Serial.printf("[AUTH] WARNING: %s and %s share a PIN; it always logs in as %s\n",
                      users[i].name, users[j].name, users[i].name);
      }
    }
  }
}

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
  if (!getLocalTime(&now, 0)) {               // NTP (network module) not synced yet
    Serial.println("[AUTH] WARNING: clock not synced, guest schedule not checked (guest allowed)");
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
  fromFile = false;

  File f = LittleFS.open(USERS_FILE, "r");   // [M5 NVS] users.json from LittleFS
  if (f) {
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) Serial.printf("[AUTH] %s: %s\n", USERS_FILE, err.c_str());
    else     fromFile = loadUsers(doc);
  } else {
    Serial.printf("[AUTH] %s not found (upload the data/ folder)\n", USERS_FILE);
  }

  if (fromFile) {
    Serial.printf("[AUTH] users loaded from LittleFS: %u users (%s)\n", userCount, USERS_FILE);
  } else {
    Serial.println("[AUTH] !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
    Serial.println("[AUTH] !! WARNING: users.json NOT loaded from LittleFS        !!");
    Serial.println("[AUTH] !! Using built-in DEMO users (PIN 1234 / 5678).        !!");
    Serial.println("[AUTH] !! Your real cards will NOT work. Upload data/ folder. !!");
    Serial.println("[AUTH] !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
    doc.clear();
    deserializeJson(doc, DEFAULT_USERS);
    loadUsers(doc);
  }
  warnDuplicatePins();

  for (uint8_t i = 0; i < userCount; i++) {
    Serial.printf("[AUTH] user %-15s %-6s uid=%s\n", users[i].name,
                  users[i].role == Role::Master ? "master" : "guest", users[i].uid);
  }
  return fromFile;
}

bool    auth_usersFromFile() { return fromFile; }
uint8_t auth_userCount()     { return userCount; }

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
