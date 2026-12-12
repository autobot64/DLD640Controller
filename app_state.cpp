#include "app_state.h"
#include <Preferences.h>

AppState g_state;

static const char* kNamespace = "dld640";

void AppState::load() {
  Preferences prefs;
  prefs.begin(kNamespace, /*readOnly=*/true);

  gain            = prefs.getInt("gain", gain);
  brightness      = prefs.getInt("bright", brightness);
  enhancement     = prefs.getInt("enh", enhancement);
  correctionMode  = prefs.getInt("corrMode", correctionMode);
  zoom            = prefs.getInt("zoom", zoom);
  palette         = prefs.getInt("palette", palette);
  mirrorV         = prefs.getBool("mirV", mirrorV);
  mirrorH         = prefs.getBool("mirH", mirrorH);

  emissivity      = prefs.getFloat("emiss", emissivity);
  reviseTempC     = prefs.getFloat("revT", reviseTempC);
  reviseDistanceM = prefs.getFloat("revD", reviseDistanceM);
  humidityPct     = prefs.getInt("humid", humidityPct);
  ambientTempC    = prefs.getFloat("ambT", ambientTempC);
  rangeGear       = prefs.getInt("rangeGear", rangeGear);

  fireThreshold   = constrain(prefs.getInt("fireThr", fireThreshold), 0, 10000);  // older builds allowed up to 21000
  alarmEnabled    = prefs.getBool("alarmEn", alarmEnabled);

  prefs.end();
}

void AppState::save() {
  Preferences prefs;
  prefs.begin(kNamespace, /*readOnly=*/false);

  prefs.putInt("gain", gain);
  prefs.putInt("bright", brightness);
  prefs.putInt("enh", enhancement);
  prefs.putInt("corrMode", correctionMode);
  prefs.putInt("zoom", zoom);
  prefs.putInt("palette", palette);
  prefs.putBool("mirV", mirrorV);
  prefs.putBool("mirH", mirrorH);

  prefs.putFloat("emiss", emissivity);
  prefs.putFloat("revT", reviseTempC);
  prefs.putFloat("revD", reviseDistanceM);
  prefs.putInt("humid", humidityPct);
  prefs.putFloat("ambT", ambientTempC);
  prefs.putInt("rangeGear", rangeGear);

  prefs.putInt("fireThr", fireThreshold);
  prefs.putBool("alarmEn", alarmEnabled);

  prefs.end();
}
