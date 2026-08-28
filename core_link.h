#pragma once
#include <Arduino.h>
#include <functional>

// One of 'F','S','M','C','+','-'
using CoreKey = char;

// Invoked with a raw parsed response payload, e.g. "SPA,1" or "QYA,1182".
// The only implementation left (UartCoreLink) always has a return
// channel; this stays std::function-based in case a link type without
// one gets added later.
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

  // Always true for the current (UART) implementation -- kept as a real
  // capability check rather than removed, in case a future link type
  // can press buttons but can't send/read arbitrary Dali commands.
  virtual bool supportsCommands() const = 0;

  virtual const char* linkName() const = 0;  // "UART" (the only link type now)
};

// Factory -- returns the ICoreLink implementation. Just UartCoreLink for
// now; kept as a factory function (rather than constructing it directly
// in main.cpp) so adding another link type later doesn't mean touching
// main.cpp.
ICoreLink* createCoreLink();
