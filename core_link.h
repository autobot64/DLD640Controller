#pragma once
#include <Arduino.h>
#include <functional>

// One of 'F','S','M','C','+','-'
using CoreKey = char;

// Invoked with a raw parsed response payload, e.g. "SPA,1" or "QYA,1182".
// Never invoked on the I2C keypad variant (it has no return channel).
using CoreResponseCallback = std::function<void(const String& response)>;

// Invoked with a human-readable line for the debug console, tagged as
// either an outgoing ("tx") or incoming ("rx") event.
using CoreLogCallback = std::function<void(bool isTx, const String& line)>;

class ICoreLink {
 public:
  virtual ~ICoreLink() {}

  virtual void begin() = 0;
  virtual void loop() = 0;  // call every main loop() iteration, must not block

  virtual void sendKey(CoreKey key) = 0;

  // No-op (with a logged warning) on links that don't support raw commands.
  virtual void sendCommand(const char* cmd, const char* const* values, uint8_t numValues) = 0;

  virtual void setResponseCallback(CoreResponseCallback cb) = 0;
  virtual void setLogCallback(CoreLogCallback cb) = 0;

  // false for the I2C keypad-only link: it can press buttons but can't
  // send arbitrary Dali commands or read anything back.
  virtual bool supportsCommands() const = 0;

  virtual const char* linkName() const = 0;  // "UART" or "I2C"
};

// Factory -- returns the implementation selected by BOARD_VARIANT.
ICoreLink* createCoreLink();
