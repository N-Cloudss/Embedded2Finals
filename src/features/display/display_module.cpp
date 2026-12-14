// display_module - see display_module.h
#include "display_module.h"
#include "../../config/config.h"
#include "../../core/i2c_bus.h"
#include "../watchdog/watchdog.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <string.h>

namespace {

Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

DisplayModel      model;                    // latest request, protected by modelMutex
SemaphoreHandle_t modelMutex        = nullptr;
TaskHandle_t      displayTaskHandle = nullptr;

// ---------------- drawing helpers ----------------
void drawCentered(const char* text, int16_t y, uint8_t size) {
  oled.setTextSize(size);
  int16_t x1, y1;
  uint16_t w, h;
  oled.getTextBounds(text, 0, y, &x1, &y1, &w, &h);
  oled.setCursor((OLED_WIDTH - (int16_t)w) / 2, y);
  oled.print(text);
}

// Big text if it fits the width (12 px per char at size 2), else small text
void drawTitle(const char* text, int16_t y) {
  if ((int16_t)strlen(text) * 12 <= OLED_WIDTH) drawCentered(text, y, 2);
  else                                          drawCentered(text, y + 4, 1);
}

void drawLockIcon(int16_t x, int16_t y, bool open) {
  int16_t lift = open ? 4 : 0;                           // open lock: shackle raised
  oled.drawRoundRect(x + 3, y - lift,     10, 12, 5, SSD1306_WHITE);
  oled.drawRoundRect(x + 4, y + 1 - lift,  8, 10, 4, SSD1306_WHITE);
  oled.fillRoundRect(x, y + 7, 16, 11, 2, SSD1306_WHITE); // body
  oled.fillCircle(x + 8, y + 11, 1, SSD1306_BLACK);       // keyhole
  oled.drawFastVLine(x + 8, y + 12, 3, SSD1306_BLACK);
}

// Small bulb in the top-right corner: filled = master light on
void drawLightStatus(bool on, bool pirEnabled) {
  const int16_t cx = 119, cy = 5;
  if (on) oled.fillCircle(cx, cy, 4, SSD1306_WHITE);
  else    oled.drawCircle(cx, cy, 4, SSD1306_WHITE);
  oled.fillRect(cx - 2, cy + 5, 5, 3, SSD1306_WHITE);   // screw base
  if (!pirEnabled) oled.drawLine(cx - 6, cy + 7, cx + 6, cy - 5, SSD1306_WHITE);   // crossed out
  oled.setTextSize(1);
  const char* text = !pirEnabled ? "PIR-" : on ? "ON" : "OFF";
  oled.setCursor(OLED_WIDTH - (int16_t)strlen(text) * 6 - 1, 14);
  oled.print(text);
}

// ---------------- screens ----------------
void drawBoot() {
  drawCentered("SMART ACCESS", 6, 1);
  drawCentered("HUB", 20, 2);
  drawCentered("firmware v" FIRMWARE_VERSION, 42, 1);
  drawCentered("starting...", 54, 1);
}

void drawIdle(const DisplayModel& m) {
  drawLightStatus(m.lightOn, m.pirEnabled);
  drawLockIcon(6, 6, false);
  oled.setTextSize(2);
  oled.setCursor(32, 8);
  oled.print("LOCKED");
  oled.drawFastHLine(0, 30, OLED_WIDTH, SSD1306_WHITE);
  drawCentered(m.demoUsers ? "! DEMO USERS: no file" : "Tap card or type PIN", 33, 1);
  drawCentered(m.away ? "master card = HOME" : "A = set AWAY", 43, 1);

  // Bottom row: mode (AWAY inverted so it stands out) | Wi-Fi | clock
  oled.setTextSize(1);
  if (m.away) {
    oled.fillRect(0, 52, 29, 12, SSD1306_WHITE);
    oled.setTextColor(SSD1306_BLACK);
    oled.setCursor(3, 54);
    oled.print("AWAY");
    oled.setTextColor(SSD1306_WHITE);
  } else {
    oled.setCursor(3, 54);
    oled.print("HOME");
  }
  drawCentered(m.wifi ? "WiFi" : "offline", 54, 1);
  oled.setCursor(OLED_WIDTH - 5 * 6, 54);
  oled.print(m.clock);
}

// '*' for typed digits, '_' for empty ones
void drawPinSlots(uint8_t typed, int16_t y) {
  oled.setTextSize(2);
  const int16_t slotW = 18;
  int16_t x = (OLED_WIDTH - PIN_MAX_LEN * slotW) / 2 + 3;
  for (uint8_t i = 0; i < PIN_MAX_LEN; i++) {
    oled.setCursor(x + i * slotW, y);
    oled.print(i < typed ? '*' : '_');
  }
}

void drawPinEntry(const DisplayModel& m) {
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print("Enter PIN");

  drawPinSlots(m.pinLength, 18);
  drawCentered("*=del  #=OK", 46, 1);
  drawCentered("* on empty = cancel", 56, 1);
}

void drawConfirmAway() {
  drawCentered("SET AWAY", 4, 2);
  oled.drawFastHLine(0, 24, OLED_WIDTH, SSD1306_WHITE);
  drawCentered("Tap master card", 32, 1);
  drawCentered("(card only, no PIN)", 42, 1);
  drawCentered("* = cancel", 55, 1);
}

void drawOpen(const DisplayModel& m) {
  drawLockIcon(6, 8, true);
  oled.setTextSize(2);
  oled.setCursor(40, 8);
  oled.print("OPEN");
  oled.drawFastHLine(0, 30, OLED_WIDTH, SSD1306_WHITE);
  drawCentered(m.line1, 36, 1);
  if (m.secondsLeft) {                          // last seconds before auto-close
    char buf[24];
    snprintf(buf, sizeof(buf), "Auto-close in %us", m.secondsLeft);
    drawCentered(buf, 52, 1);
  } else {
    drawCentered(m.line2[0] ? m.line2 : "Button = close", 52, 1);
  }
}

void drawClosing() {
  drawCentered("CLOSING...", 6, 2);
  oled.drawFastHLine(0, 28, OLED_WIDTH, SSD1306_WHITE);
  drawCentered("Door is moving", 36, 1);
  drawCentered("Button = re-open", 50, 1);
}

void drawMessage(const DisplayModel& m) {
  drawTitle(m.title, 6);
  oled.drawFastHLine(0, 28, OLED_WIDTH, SSD1306_WHITE);
  drawCentered(m.line1, 36, 1);
  drawCentered(m.line2, 50, 1);
}

void drawCooldown(const DisplayModel& m) {
  drawTitle(m.title, 4);
  oled.drawFastHLine(0, 24, OLED_WIDTH, SSD1306_WHITE);
  drawCentered(m.line1, 32, 1);
  char buf[32];
  snprintf(buf, sizeof(buf), "Wait %us - %u %s left", m.secondsLeft, m.triesLeft,
           m.triesLeft == 1 ? "try" : "tries");
  drawCentered(buf, 50, 1);
}

void drawBlocked() {
  drawCentered("BLOCKED", 4, 2);
  oled.drawFastHLine(0, 24, OLED_WIDTH, SSD1306_WHITE);
  drawCentered("Too many failures", 32, 1);
  drawCentered("Master card only", 48, 1);
}

// Firmware upload: title, percent and a progress bar
void drawUpdating(const DisplayModel& m) {
  drawTitle(m.title, 4);
  oled.drawFastHLine(0, 24, OLED_WIDTH, SSD1306_WHITE);
  char pct[8];
  snprintf(pct, sizeof(pct), "%u%%", m.progress);
  drawCentered(pct, 30, 1);
  oled.drawRect(4, 41, OLED_WIDTH - 8, 8, SSD1306_WHITE);
  oled.fillRect(6, 43, (OLED_WIDTH - 12) * m.progress / 100, 4, SSD1306_WHITE);
  drawCentered(m.line1, 54, 1);
}

void render(const DisplayModel& m) {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  switch (m.screen) {
    case Screen::Boot:     drawBoot();        break;
    case Screen::Idle:     drawIdle(m);       break;
    case Screen::PinEntry: drawPinEntry(m);   break;
    case Screen::ConfirmAway: drawConfirmAway();  break;
    case Screen::Open:     drawOpen(m);       break;
    case Screen::Closing:  drawClosing();     break;
    case Screen::Message:  drawMessage(m);    break;
    case Screen::Cooldown: drawCooldown(m);   break;
    case Screen::Blocked:  drawBlocked();     break;
    case Screen::Updating: drawUpdating(m);   break;
  }
}

void displayTask(void*) {
  watchdog_register();   // [M2 Watchdog]
  for (;;) {
    watchdog_feed();
    // Wait for a display_show(), but wake every WDT_WAIT_MS to check in
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(WDT_WAIT_MS)) == 0) continue;

    DisplayModel local;
    xSemaphoreTake(modelMutex, portMAX_DELAY);
    local = model;
    xSemaphoreGive(modelMutex);

    render(local);              // draws into RAM only, no I2C yet
    i2cBus_lock();              // hold the bus only while sending the frame
    oled.display();
    i2cBus_unlock();
  }
}

}  // namespace

bool display_begin() {
  modelMutex = xSemaphoreCreateMutex();   // [M3 Multitasking] model shared between tasks

  i2cBus_lock();
  // periphBegin = false: Wire was already started by i2cBus_begin()
  bool ok = oled.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR, true, false);
  i2cBus_unlock();
  if (!ok) return false;

  // [M3 Multitasking] own FreeRTOS task
  xTaskCreatePinnedToCore(displayTask, "display", TASK_STACK_DISPLAY, nullptr,
                          TASK_PRIO_DISPLAY, &displayTaskHandle, APP_CORE);
  display_show(DisplayModel{});   // boot screen
  return true;
}

void display_show(const DisplayModel& m) {
  if (!displayTaskHandle) return;
  xSemaphoreTake(modelMutex, portMAX_DELAY);
  model = m;
  xSemaphoreGive(modelMutex);
  xTaskNotifyGive(displayTaskHandle);
}
