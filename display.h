#pragma once
#include "app_state.h"
#include "telemetry.h"

// Drives the JMD 1.3" I2C OLED as a small status mirror of what the
// web UI's telemetry panel shows -- same fields, same order, so the
// two stay readable as "the same information, two displays" rather
// than drifting apart. See pin_config.h for the wiring/controller
// assumptions (SH1106, 128x64, 0x3C).
class StatusDisplay {
 public:
  // Safe to call even if no display is wired up -- begin() just leaves
  // _ready false and every update() call becomes a no-op.
  void begin();

  // linkName: "UART" or "I2C" (matches ICoreLink::linkName()).
  // connected: whether the link is currently healthy.
  void update(const AppState& state,
              const TelemetryPoller::Snapshot& telemetry,
              const char* linkName,
              bool connected);

 private:
  bool _ready = false;
  unsigned long _lastDrawMs = 0;
};

extern StatusDisplay g_display;
