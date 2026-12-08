// =============================================================
//  i2c_bus  -  shared I2C bus + mutex
//  The OLED (display task) and PCF8574 (keypad task) share the
//  same wires, so every I2C transaction must hold this lock.
// =============================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>

void i2cBus_begin();
bool i2cBus_lock(TickType_t wait = portMAX_DELAY);
void i2cBus_unlock();
bool i2cBus_probe(uint8_t addr);   // true if a device answers (takes the lock itself)
void i2cBus_scan();                // prints all found addresses to Serial
