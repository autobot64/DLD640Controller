#include "preset_store.h"
#include "config.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <algorithm>

namespace PresetStore {

String sanitizeName(const String& raw) {
  String out;
  for (size_t i = 0; i < raw.length() && (int)out.length() < PRESET_NAME_MAX_LEN; i++) {
    char c = raw[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_') out += c;
  }
  return out;
}

static String pathFor(const String& name) {
  return String(PRESET_DIR) + "/" + name + ".json";
}

static void toJson(const AppState& s, JsonDocument& doc) {
  doc["gain"] = s.gain;
  doc["brightness"] = s.brightness;
  doc["enhancement"] = s.enhancement;
  doc["correctionMode"] = s.correctionMode;
  doc["zoom"] = s.zoom;
  doc["palette"] = s.palette;
  doc["mirrorV"] = s.mirrorV;
  doc["mirrorH"] = s.mirrorH;
  doc["emissivity"] = s.emissivity;
  doc["reviseTempC"] = s.reviseTempC;
  doc["reviseDistanceM"] = s.reviseDistanceM;
  doc["humidityPct"] = s.humidityPct;
  doc["ambientTempC"] = s.ambientTempC;
  doc["rangeGear"] = s.rangeGear;
  doc["fireThreshold"] = s.fireThreshold;
  doc["alarmEnabled"] = s.alarmEnabled;
}

static void fromJson(AppState& s, JsonDocument& doc) {
  if (doc["gain"].is<int>())              s.gain = doc["gain"];
  if (doc["brightness"].is<int>())        s.brightness = doc["brightness"];
  if (doc["enhancement"].is<int>())       s.enhancement = doc["enhancement"];
  if (doc["correctionMode"].is<int>())    s.correctionMode = doc["correctionMode"];
  if (doc["zoom"].is<int>())              s.zoom = doc["zoom"];
  if (doc["palette"].is<int>())           s.palette = doc["palette"];
  if (doc["mirrorV"].is<bool>())          s.mirrorV = doc["mirrorV"];
  if (doc["mirrorH"].is<bool>())          s.mirrorH = doc["mirrorH"];
  if (doc["emissivity"].is<float>())      s.emissivity = doc["emissivity"];
  if (doc["reviseTempC"].is<float>())     s.reviseTempC = doc["reviseTempC"];
  if (doc["reviseDistanceM"].is<float>()) s.reviseDistanceM = doc["reviseDistanceM"];
  if (doc["humidityPct"].is<int>())       s.humidityPct = doc["humidityPct"];
  if (doc["ambientTempC"].is<float>())    s.ambientTempC = doc["ambientTempC"];
  if (doc["rangeGear"].is<int>())         s.rangeGear = doc["rangeGear"];
  if (doc["fireThreshold"].is<int>())     s.fireThreshold = constrain((int)doc["fireThreshold"], 0, 10000);
  if (doc["alarmEnabled"].is<bool>())     s.alarmEnabled = doc["alarmEnabled"];
}

bool save(const AppState& state, const String& name) {
  if (name.isEmpty()) return false;
  if (!LittleFS.exists(PRESET_DIR)) LittleFS.mkdir(PRESET_DIR);

  File f = LittleFS.open(pathFor(name), "w");
  if (!f) return false;

  JsonDocument doc;
  toJson(state, doc);
  // Uptime-relative, not wall-clock -- there's no RTC or NTP wired up, so
  // this is only useful for "which preset did I save more recently",
  // not an actual date.
  doc["savedAtUptimeMs"] = millis();

  serializeJson(doc, f);
  f.close();
  return true;
}

bool load(AppState& state, const String& name) {
  if (name.isEmpty()) return false;
  String path = pathFor(name);
  if (!LittleFS.exists(path)) return false;

  File f = LittleFS.open(path, "r");
  if (!f) return false;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return false;

  fromJson(state, doc);
  return true;
}

bool remove(const String& name) {
  if (name.isEmpty()) return false;
  String path = pathFor(name);
  if (!LittleFS.exists(path)) return false;
  return LittleFS.remove(path);
}

std::vector<String> list() {
  std::vector<String> names;
  File dir = LittleFS.open(PRESET_DIR);
  if (!dir || !dir.isDirectory()) return names;

  File entry = dir.openNextFile();
  while (entry) {
    String n = entry.name();
    int slash = n.lastIndexOf('/');
    if (slash >= 0) n = n.substring(slash + 1);
    if (n.endsWith(".json")) {
      names.push_back(n.substring(0, n.length() - 5));
    }
    entry = dir.openNextFile();
  }
  std::sort(names.begin(), names.end());
  return names;
}

}  // namespace PresetStore
