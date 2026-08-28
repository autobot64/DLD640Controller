#pragma once
#include <Arduino.h>
#include "core_link.h"

// Runs a "read every mapped field from the camera" or "push every mapped
// field to the camera" job one step at a time across main loop()
// iterations, paced by FIELD_SYNC_STEP_MS. This exists because a bulk
// operation can't just fire N commands into the UART queue back to back
// -- the queue is only 8 deep and there's no per-command ack/retry (see
// uart_core_link.cpp), so trickling one at a time is what keeps this from
// silently dropping frames on the floor.
class FieldSyncer {
 public:
  enum class Kind { None, ReadAll, PushAll };

  void begin(ICoreLink* link);
  void loop();

  // Starts a job. Returns false (and sets lastError()) if one's already
  // running or the link doesn't support commands. `onDonePreset`, if
  // non-empty and kind == ReadAll, saves the resulting AppState as that
  // preset name once the read finishes -- this is the "backup current
  // camera settings" flow.
  bool start(Kind kind, const String& onDonePreset = "");

  // Feed every core-link response through this (alongside Telemetry's) --
  // it applies GET-command responses to AppState while a ReadAll job is
  // active, and ignores everything else.
  void handleResponse(const String& response);

  bool active() const { return _kind != Kind::None; }
  Kind kind() const { return _kind; }
  int index() const { return _index; }
  int total() const { return _total; }
  const String& lastError() const { return _lastError; }

 private:
  ICoreLink* _link = nullptr;
  Kind _kind = Kind::None;
  int _index = 0;
  int _total = 0;
  unsigned long _lastStepMs = 0;
  String _onDonePreset;
  String _lastError;

  void step();
  void finish();
};

extern FieldSyncer g_fieldSync;
