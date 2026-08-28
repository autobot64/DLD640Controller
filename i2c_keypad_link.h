#pragma once
#include "core_link.h"
#include "pin_config.h"

// Bare-module variant: no Dali protocol channel at all. This link only
// emulates physical key presses by pulsing lines on an I2C GPIO expander
// (PCF8574 assumed -- see pin_config.h for the bit mapping). There is no
// telemetry/readback path here; supportsCommands() is false and
// sendCommand() just logs a warning and does nothing.
class I2cKeypadLink : public ICoreLink {
 public:
  void begin() override;
  void loop() override;

  void sendKey(CoreKey key) override;
  void sendCommand(const char* cmd, const char* const* values, uint8_t numValues) override;

  void setResponseCallback(CoreResponseCallback cb) override { _responseCb = cb; }
  void setLogCallback(CoreLogCallback cb) override { _logCb = cb; }

  bool supportsCommands() const override { return false; }
  const char* linkName() const override { return "I2C"; }

 private:
  int8_t bitForKey(CoreKey key) const;  // -1 if unmapped (e.g. 'S')
  void writeExpander(uint8_t value);

  CoreResponseCallback _responseCb;
  CoreLogCallback _logCb;

  // non-blocking pulse state: which bit is currently held low, and when
  // to release it
  int8_t _activeBit = -1;
  unsigned long _releaseAtMs = 0;
  uint8_t _idleState = 0xFF;  // PCF8574 outputs are active-low; idle = all high
};
