#pragma once
#include <Arduino.h>

// Persisted (NVS-backed) copy of the config-menu values from the outline's
// Section 7. This does NOT automatically read the core's own settings on
// boot -- it's whatever was last set or loaded here. Call POST /sync/read
// (or /presets/backup to also save the result) to pull fresh values from
// the camera on demand; see field_sync.h/dali_fields.h for how that
// works and which fields actually have a known read command.
struct AppState {
  // Image
  int gain = 120;
  int brightness = 78;
  int enhancement = 24;
  int correctionMode = 1;   // 0=Off 1=Short 2=Long
  int zoom = 1;             // 1,2,3,4
  int palette = 1;          // index into palette name table
  bool mirrorV = false;
  bool mirrorH = false;

  // Temperature
  float emissivity = 0.97f;
  float reviseTempC = 0.0f;
  float reviseDistanceM = 2.9f;
  int humidityPct = 60;
  float ambientTempC = 40.0f;
  int rangeGear = 0;        // 0 = -20..180C, 1 = 100..600C

  // Alarm
  int fireThreshold = 2100;
  bool alarmEnabled = true;

  void load();  // from NVS ("dld640" namespace)
  void save();  // to NVS
};

extern AppState g_state;
