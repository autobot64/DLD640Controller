#include "dali_fields.h"
#include <math.h>

namespace DaliFields {

// clang-format off
const FieldInfo kFields[] = {
  // name               setCmd   getCmd   scale    isBool
  {"gain",              "SCO",   "GCO",   1.0,     false},
  {"brightness",        "IBR",   "GBR",   1.0,     false},
  {"enhancement",       nullptr, nullptr, 1.0,     false},  // no known command
  {"correctionMode",    nullptr, nullptr, 1.0,     false},  // no known command
  {"zoom",              "SZM",   "GZM",   1.0,     false},
  {"palette",           "SPA",   "GPA",   1.0,     false},
  {"mirrorV",           "SMR",   "GMR",   1.0,     true},   // combined bitmask, see pushMirror()
  {"mirrorH",           "SMR",   "GMR",   1.0,     true},   // combined bitmask, see pushMirror()
  {"emissivity",        "SEM",   "GEM",   100.0,   false},  // wire value is emissivity x100
  {"reviseTempC",       "SRT",   "GRT",   10.0,    false},  // wire value is degrees x10
  {"reviseDistanceM",   "SRD",   "GRD",   100.0,   false},  // wire value is meters x100
  {"humidityPct",       "SHD",   "GHD",   1.0,     false},
  {"ambientTempC",      "SET",   "GET",   1.0,     false},
  {"rangeGear",         "STD",   "GTD",   1.0,     false},
  {"fireThreshold",     "SAV",   "GAV",   1.0,     false},  // core accepts 0-10000 (SAV handler in the Nios II firmware); manual's 0-21000 and wiki's 0-9999 are both wrong
  {"alarmEnabled",      nullptr, nullptr, 1.0,     true},   // no known command
};
// clang-format on
const size_t kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

const FieldInfo* find(const char* name) {
  for (size_t i = 0; i < kFieldCount; i++) {
    if (strcmp(kFields[i].name, name) == 0) return &kFields[i];
  }
  return nullptr;
}

static bool getStateValue(const AppState& s, const char* name, double* out) {
  if (strcmp(name, "gain") == 0)             { *out = s.gain; return true; }
  if (strcmp(name, "brightness") == 0)       { *out = s.brightness; return true; }
  if (strcmp(name, "zoom") == 0)             { *out = s.zoom; return true; }
  if (strcmp(name, "palette") == 0)          { *out = s.palette; return true; }
  if (strcmp(name, "rangeGear") == 0)        { *out = s.rangeGear; return true; }
  if (strcmp(name, "humidityPct") == 0)      { *out = s.humidityPct; return true; }
  if (strcmp(name, "ambientTempC") == 0)     { *out = s.ambientTempC; return true; }
  if (strcmp(name, "emissivity") == 0)       { *out = s.emissivity; return true; }
  if (strcmp(name, "reviseTempC") == 0)      { *out = s.reviseTempC; return true; }
  if (strcmp(name, "reviseDistanceM") == 0)  { *out = s.reviseDistanceM; return true; }
  if (strcmp(name, "fireThreshold") == 0)    { *out = s.fireThreshold; return true; }
  return false;
}

static void setStateValue(AppState& s, const char* name, double value) {
  if (strcmp(name, "gain") == 0)             { s.gain = (int)lround(value); return; }
  if (strcmp(name, "brightness") == 0)       { s.brightness = (int)lround(value); return; }
  if (strcmp(name, "zoom") == 0)             { s.zoom = (int)lround(value); return; }
  if (strcmp(name, "palette") == 0)          { s.palette = (int)lround(value); return; }
  if (strcmp(name, "rangeGear") == 0)        { s.rangeGear = (int)lround(value); return; }
  if (strcmp(name, "humidityPct") == 0)      { s.humidityPct = (int)lround(value); return; }
  if (strcmp(name, "ambientTempC") == 0)     { s.ambientTempC = (float)value; return; }
  if (strcmp(name, "emissivity") == 0)       { s.emissivity = (float)value; return; }
  if (strcmp(name, "reviseTempC") == 0)      { s.reviseTempC = (float)value; return; }
  if (strcmp(name, "reviseDistanceM") == 0)  { s.reviseDistanceM = (float)value; return; }
  if (strcmp(name, "fireThreshold") == 0)    { s.fireThreshold = (int)lround(value); return; }
}

bool pushField(ICoreLink* link, const AppState& state, const char* name) {
  if (!link || !link->supportsCommands()) return false;

  if (strcmp(name, "mirrorV") == 0 || strcmp(name, "mirrorH") == 0) {
    pushMirror(link, state);
    return true;
  }

  const FieldInfo* f = find(name);
  if (!f || !f->setCmd) return false;

  double raw;
  if (!getStateValue(state, name, &raw)) return false;

  int wireVal = (int)lround(raw * f->scale);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d", wireVal);
  const char* values[] = {buf};
  link->sendCommand(f->setCmd, values, 1);
  return true;
}

void pushMirror(ICoreLink* link, const AppState& state) {
  if (!link || !link->supportsCommands()) return;
  int mask = (state.mirrorH ? 1 : 0) | (state.mirrorV ? 2 : 0);
  char buf[4];
  snprintf(buf, sizeof(buf), "%d", mask);
  const char* values[] = {buf};
  link->sendCommand("SMR", values, 1);
}

String applyResponse(AppState& state, const String& response) {
  int comma = response.indexOf(',');
  if (comma < 0) return "";
  String cmd = response.substring(0, comma);
  int raw = response.substring(comma + 1).toInt();

  if (cmd == "GMR") {
    state.mirrorH = raw & 0x01;
    state.mirrorV = (raw & 0x02) != 0;
    return "mirror";
  }

  for (size_t i = 0; i < kFieldCount; i++) {
    const FieldInfo& f = kFields[i];
    // Skip the mirror rows here -- GMR is handled above, and matching
    // them again would just be dead code (their getCmd is "GMR" too,
    // but we've already returned by this point for that case).
    if (strcmp(f.name, "mirrorV") == 0 || strcmp(f.name, "mirrorH") == 0) continue;
    if (!f.getCmd || cmd != f.getCmd) continue;

    double value = raw / f.scale;
    setStateValue(state, f.name, value);
    return String(f.name);
  }
  return "";
}

}  // namespace DaliFields
