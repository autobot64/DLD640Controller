#pragma once
#include "core_link.h"
#include "telemetry.h"

namespace WebServerModule {

void begin(ICoreLink* link, TelemetryPoller* telemetry);
void loop();

// Feed TX/RX lines from the core link into the in-memory ring buffer that
// GET /debug returns.
void pushDebugLine(bool isTx, const String& line);

}  // namespace WebServerModule
