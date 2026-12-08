#include "display_module.h"
#include "../../config/config.h"
#include "../../core/i2c_bus.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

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

void drawLockIcon(int16_t x, int16_t y, bool open) {
  int16_t lift = open ? 4 : 0;                           // open lock: shackle raised
  oled.drawRoundRect(x + 3, y - lift,     10, 12, 5, SSD1306_WHITE);
  oled.drawRoundRect(x + 4, y + 1 - lift,  8, 10, 4, SSD1306_WHITE);
  oled.fillRoundRect(x, y + 7, 16, 11, 2, SSD1306_WHITE); // body
  oled.fillCircle(x + 8, y + 11, 1, SSD1306_BLACK);       // keyhole
  oled.drawFastVLine(x + 8, y + 12, 3, SSD1306_BLACK);
}

// ---------------- screens ----------------
void drawBoot() {
  drawCentered("SMART ACCESS", 6, 1);
  drawCentered("HUB", 20, 2);
  drawCentered("starting...", 50, 1);
}

void drawIdle() {
  drawLockIcon(6, 6, false);
  oled.setTextSize(2);
  oled.setCursor(32, 8);
  oled.print("LOCKED");
  oled.drawFastHLine(0, 30, OLED_WIDTH, SSD1306_WHITE);
  drawCentered("Type PIN to unlock", 38, 1);
  drawCentered("*=del  #=OK", 52, 1);
}

void drawPinEntry(const DisplayModel& m) {
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print("Enter PIN");
  char t[6];
  snprintf(t, sizeof(t), "%2us", m.secondsLeft);
  oled.setCursor(OLED_WIDTH - 18, 0);
  oled.print(t);

  // PIN slots: '*' for typed digits, '_' for empty ones
  oled.setTextSize(2);
  const int16_t slotW = 18;
  int16_t x = (OLED_WIDTH - PIN_MAX_LEN * slotW) / 2 + 3;
  for (uint8_t i = 0; i < PIN_MAX_LEN; i++) {
    oled.setCursor(x + i * slotW, 18);
    oled.print(i < m.pinLength ? '*' : '_');
  }

  // Time-left bar
  oled.drawRect(0, 42, OLED_WIDTH, 7, SSD1306_WHITE);
  if (m.secondsTotal) {
    int16_t fill = (int32_t)(OLED_WIDTH - 4) * m.secondsLeft / m.secondsTotal;
    oled.fillRect(2, 44, fill, 3, SSD1306_WHITE);
  }
  drawCentered("*=del  #=OK", 55, 1);
}

void drawGranted(const DisplayModel& m) {
  drawLockIcon(6, 8, true);
  oled.setTextSize(2);
  oled.setCursor(28, 8);
  oled.print("UNLOCKED");
  oled.drawFastHLine(0, 30, OLED_WIDTH, SSD1306_WHITE);
  drawCentered("Access granted", 38, 1);
  char buf[24];
  snprintf(buf, sizeof(buf), "Relocking in %us", m.secondsLeft);
  drawCentered(buf, 52, 1);
}

void drawDenied(const DisplayModel& m) {
  drawCentered("WRONG PIN", 10, 2);
  oled.drawFastHLine(0, 32, OLED_WIDTH, SSD1306_WHITE);
  char buf[24];
  snprintf(buf, sizeof(buf), "Failed attempts: %u", m.failedAttempts);
  drawCentered(buf, 42, 1);
}

void render(const DisplayModel& m) {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  switch (m.screen) {
    case Screen::Boot:     drawBoot();        break;
    case Screen::Idle:     drawIdle();        break;
    case Screen::PinEntry: drawPinEntry(m);   break;
    case Screen::Granted:  drawGranted(m);    break;
    case Screen::Denied:   drawDenied(m);     break;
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
