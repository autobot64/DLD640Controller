#pragma once
#include <Arduino.h>

// Persisted (NVS-backed) copy of the config-menu values from the outline's
// Section 7. This is the ESP32-side cache of what we last set on the
// core -- it does not read the core's own settings on boot, since the
// only way to do that is by parsing OSD menu text, which isn't
// implemented here. Treat these as "last value we sent", not "ground
// truth" until you've verified the core actually applied it.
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
