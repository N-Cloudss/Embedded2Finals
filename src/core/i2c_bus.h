// =========================================================
//  i2c_bus - shared I2C bus (OLED + PCF8574 keypad) guarded by a mutex
//  Feature: 1 PIN unlock (keypad + OLED)
//  Module : M1 External interfacing, M3 Multitasking
//  Flow   : the display task and the keypad task use the same wires,
//           so every transaction holds i2cBus_lock() / i2cBus_unlock().
// =========================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>

void i2cBus_begin();
bool i2cBus_lock(TickType_t wait = portMAX_DELAY);
void i2cBus_unlock();
bool i2cBus_probe(uint8_t addr);   // true if a device answers (takes the lock itself)
void i2cBus_scan();                // prints all found addresses to Serial
