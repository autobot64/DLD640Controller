#pragma once
#include "core_link.h"
#include "config.h"

// Non-blocking, millis()-based round-robin poller for read-only status
// commands. Only does anything on links where supportsCommands() is true
// (the UART variant) -- on the I2C keypad link it's inert.
//
// This replaces sending telemetry requests on a naive fixed timer with no
// regard for the shared command queue; it just enqueues onto the same
// ICoreLink queue as everything else, so DALI_MIN_COMMAND_SPACING_MS in
// config.h is still the single source of truth for pacing.
class TelemetryPoller {
 public:
  struct Snapshot {
    long grayAvg = -1;
    long grayMin = -1;
    long grayMax = -1;
    String spotTemp;  // raw GTV response, unparsed
    unsigned long lastUpdateMs = 0;
  };

  void begin(ICoreLink* link);
  void loop();
  void handleResponse(const String& response);  // call from core_link's response callback

  const Snapshot& snapshot() const { return _snapshot; }

 private:
  ICoreLink* _link = nullptr;
  unsigned long _lastPollMs = 0;
  uint8_t _rotation = 0;  // which command to send next
  Snapshot _snapshot;
};
