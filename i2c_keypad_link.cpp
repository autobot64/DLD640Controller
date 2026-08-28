#include <Arduino.h>
#include "i2c_keypad_link.h"
#include <Wire.h>
#include "config.h"
#include "pin_config.h"
#include "core_link.h"
#include "telemetry.h"
#include "app_state.h"
#include "web_server.h"
#include "display.h"

void I2cKeypadLink::begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
  writeExpander(_idleState);
}

int8_t I2cKeypadLink::bitForKey(CoreKey key) const {
  switch (key) {
    case '+': return I2C_BIT_KEY_PLUS;
    case '-': return I2C_BIT_KEY_MINUS;
    case 'F': return I2C_BIT_KEY_F;
    case 'M': return I2C_BIT_KEY_M;
    case 'C': return I2C_BIT_KEY_C;
    case 'S': return -1;  // not exposed on the J2 header, see pin_config.h
    default:  return -1;
  }
}

void I2cKeypadLink::writeExpander(uint8_t value) {
  Wire.beginTransmission(I2C_EXPANDER_ADDR);
  Wire.write(value);
  Wire.endTransmission();
}

void I2cKeypadLink::sendKey(CoreKey key) {
  int8_t bit = bitForKey(key);
  if (bit < 0) {
    if (_logCb) _logCb(true, String("KEY '") + key + "' has no I2C mapping, ignored");
    return;
  }
  if (_activeBit >= 0) {
    // a press is already in flight -- drop rather than overlap/corrupt it
    if (_logCb) _logCb(true, "KEY press already in progress, dropped");
    return;
  }

  uint8_t pressed = _idleState & ~(1 << bit);  // active-low: clear the bit
  writeExpander(pressed);
  _activeBit = bit;
  _releaseAtMs = millis() + KEY_PULSE_MS;

  if (_logCb) _logCb(true, String("I2C pulse KEY[") + key + "]");
}

void I2cKeypadLink::sendCommand(const char* cmd, const char* const* /*values*/, uint8_t /*numValues*/) {
  if (_logCb) _logCb(true, String("sendCommand(") + cmd + ") not supported on I2C keypad link");
}

void I2cKeypadLink::loop() {
  if (_activeBit >= 0 && millis() >= _releaseAtMs) {
    writeExpander(_idleState);
    _activeBit = -1;
  }
}
