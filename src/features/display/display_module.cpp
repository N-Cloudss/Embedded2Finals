#include "display_module.h"
#include "../../config/config.h"
#include "../../core/i2c_bus.h"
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
void drawLightStatus(bool on) {
  const int16_t cx = 119, cy = 5;
  if (on) oled.fillCircle(cx, cy, 4, SSD1306_WHITE);
  else    oled.drawCircle(cx, cy, 4, SSD1306_WHITE);
  oled.fillRect(cx - 2, cy + 5, 5, 3, SSD1306_WHITE);   // screw base
  oled.setTextSize(1);
  oled.setCursor(on ? 113 : 110, 14);
  oled.print(on ? "ON" : "OFF");
}

// ---------------- screens ----------------
void drawBoot() {
  drawCentered("SMART ACCESS", 6, 1);
  drawCentered("HUB", 20, 2);
  drawCentered("starting...", 50, 1);
}

void drawIdle(const DisplayModel& m) {
  drawLightStatus(m.lightOn);
  drawLockIcon(6, 6, false);
  oled.setTextSize(2);
  oled.setCursor(32, 8);
  oled.print("LOCKED");
  oled.drawFastHLine(0, 30, OLED_WIDTH, SSD1306_WHITE);
  drawCentered("Tap card or type PIN", 38, 1);
  drawCentered("*=del  #=OK", 52, 1);
}

void drawPinEntry(const DisplayModel& m) {
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print("Enter PIN");

  // PIN slots: '*' for typed digits, '_' for empty ones
  oled.setTextSize(2);
  const int16_t slotW = 18;
  int16_t x = (OLED_WIDTH - PIN_MAX_LEN * slotW) / 2 + 3;
  for (uint8_t i = 0; i < PIN_MAX_LEN; i++) {
    oled.setCursor(x + i * slotW, 18);
    oled.print(i < m.pinLength ? '*' : '_');
  }

  drawCentered("*=del  #=OK", 46, 1);
  drawCentered("* on empty = cancel", 56, 1);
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

void render(const DisplayModel& m) {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  switch (m.screen) {
    case Screen::Boot:     drawBoot();        break;
    case Screen::Idle:     drawIdle(m);       break;
    case Screen::PinEntry: drawPinEntry(m);   break;
    case Screen::Open:     drawOpen(m);       break;
    case Screen::Closing:  drawClosing();     break;
    case Screen::Message:  drawMessage(m);    break;
    case Screen::Cooldown: drawCooldown(m);   break;
    case Screen::Blocked:  drawBlocked();     break;
  }
}

void displayTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);   // wait for a display_show()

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
  modelMutex = xSemaphoreCreateMutex();

  i2cBus_lock();
  // periphBegin = false: Wire was already started by i2cBus_begin()
  bool ok = oled.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR, true, false);
  i2cBus_unlock();
  if (!ok) return false;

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
