#include "telemetry.h"

void TelemetryPoller::begin(ICoreLink* link) {
  _link = link;
  _lastPollMs = millis();
}

void TelemetryPoller::loop() {
  if (!_link || !_link->supportsCommands()) return;  // defensive -- always true on the current UART-only link

  unsigned long now = millis();
  if (now - _lastPollMs < TELEMETRY_POLL_INTERVAL_MS) return;
  _lastPollMs = now;

  // Round-robin one command per interval rather than all four back to
  // back -- DALI_MIN_COMMAND_SPACING_MS already paces the queue, but
  // spreading these out keeps telemetry from crowding out key presses
  // and web-issued commands that share the same queue.
  static const char* kCommands[] = {"GTV", "QYA", "QYI", "QYM"};
  _link->sendCommand(kCommands[_rotation], nullptr, 0);
  _rotation = (_rotation + 1) % 4;
}

void TelemetryPoller::handleResponse(const String& response) {
  // response looks like "QYA,1182" / "QYI,900" / "QYM,2100" / "GTV,..."
  int comma = response.indexOf(',');
  if (comma < 0) return;
  String cmd = response.substring(0, comma);
  String val = response.substring(comma + 1);

  if (cmd == "QYA") _snapshot.grayAvg = val.toInt();
  else if (cmd == "QYI") _snapshot.grayMin = val.toInt();
  else if (cmd == "QYM") _snapshot.grayMax = val.toInt();
  else if (cmd == "GTV") _snapshot.spotTemp = val;
  else return;  // not a telemetry response we track

  _snapshot.lastUpdateMs = millis();
}
