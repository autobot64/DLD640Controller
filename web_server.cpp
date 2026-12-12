#include "web_server.h"
#include "app_state.h"
#include "config.h"
#include "dali_fields.h"
#include "field_sync.h"
#include "preset_store.h"
#include "i2c_tools.h"
#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

namespace WebServerModule {

static WebServer server(HTTP_PORT);
static ICoreLink* s_link = nullptr;
static TelemetryPoller* s_telemetry = nullptr;

static String s_debugLines[DEBUG_LOG_CAPACITY];
static uint8_t s_debugHead = 0;
static uint8_t s_debugCount = 0;

void pushDebugLine(bool isTx, const String& line) {
  String tagged = (isTx ? "TX " : "RX ") + line;
  s_debugLines[s_debugHead] = tagged;
  s_debugHead = (s_debugHead + 1) % DEBUG_LOG_CAPACITY;
  if (s_debugCount < DEBUG_LOG_CAPACITY) s_debugCount++;
}

// -------- static file serving from LittleFS (the web UI mockup lives in data/) --------
static String contentTypeFor(const String& path) {
  if (path.endsWith(".html")) return "text/html";
  if (path.endsWith(".css"))  return "text/css";
  if (path.endsWith(".js"))   return "application/javascript";
  if (path.endsWith(".json")) return "application/json";
  return "text/plain";
}

static void handleStaticFile() {
  String path = server.uri();
  if (path == "/") path = "/index.html";
  if (!LittleFS.exists(path)) {
    server.send(404, "text/plain", "Not found: " + path);
    return;
  }
  File f = LittleFS.open(path, "r");
  server.streamFile(f, contentTypeFor(path));
  f.close();
}

// -------- GET /status --------
static void handleStatus() {
  JsonDocument doc;
  doc["link"] = s_link->linkName();
  doc["supportsCommands"] = s_link->supportsCommands();

  const auto& snap = s_telemetry->snapshot();
  doc["grayAvg"] = snap.grayAvg;
  doc["grayMin"] = snap.grayMin;
  doc["grayMax"] = snap.grayMax;
  doc["spotTemp"] = snap.spotTemp;
  doc["telemetryAgeMs"] = snap.lastUpdateMs ? (millis() - snap.lastUpdateMs) : -1;

  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// -------- POST /key  {"key":"F"} --------
static void handleKey() {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["key"].is<const char*>()) {
    server.send(400, "application/json", "{\"error\":\"expected {\\\"key\\\":\\\"F\\\"}\"}");
    return;
  }
  const char* keyStr = doc["key"];
  if (strlen(keyStr) != 1) {
    server.send(400, "application/json", "{\"error\":\"key must be one character\"}");
    return;
  }
  s_link->sendKey(keyStr[0]);
  server.send(200, "application/json", "{\"ok\":true}");
}

// -------- POST /cmd  {"cmd":"SPA","values":[3]} --------
// Deliberately does NOT accept "BAC" (baud/protocol change) -- see the
// hard-coded refusal below. This mirrors the UI decision to never expose
// comm-settings changes, at the API layer too, not just in the web page.
static void handleCmd() {
  if (!s_link->supportsCommands()) {
    server.send(409, "application/json", "{\"error\":\"link does not support raw commands\"}");
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["cmd"].is<const char*>()) {
    server.send(400, "application/json", "{\"error\":\"expected {\\\"cmd\\\":\\\"XXX\\\",\\\"values\\\":[...]}\"}");
    return;
  }

  const char* cmd = doc["cmd"];
  if (strcasecmp(cmd, "BAC") == 0) {
    server.send(403, "application/json", "{\"error\":\"comm settings are not editable via this API\"}");
    return;
  }

  // Collect values as strings for buildFrame().
  char valueBufs[8][16];
  const char* valuePtrs[8];
  uint8_t numValues = 0;
  JsonArray arr = doc["values"].as<JsonArray>();
  if (!arr.isNull()) {
    for (JsonVariant v : arr) {
      if (numValues >= 8) break;
      String s = v.as<String>();
      s.toCharArray(valueBufs[numValues], sizeof(valueBufs[numValues]));
      valuePtrs[numValues] = valueBufs[numValues];
      numValues++;
    }
  }

  s_link->sendCommand(cmd, valuePtrs, numValues);
  server.send(200, "application/json", "{\"ok\":true}");
}

// -------- GET /fields --------
// Reports, per AppState field, whether it has a known Dali command --
// lets the web UI show which controls actually reach the camera versus
// which just save to the ESP32's own cache. See dali_fields.cpp for the
// table this reflects.
static void handleFields() {
  JsonDocument doc;
  for (size_t i = 0; i < DaliFields::kFieldCount; i++) {
    const auto& f = DaliFields::kFields[i];
    JsonObject o = doc[f.name].to<JsonObject>();
    o["set"] = f.setCmd != nullptr;
    o["get"] = f.getCmd != nullptr;
  }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// -------- GET /config, POST /config --------
static void handleConfigGet() {
  JsonDocument doc;
  doc["gain"] = g_state.gain;
  doc["brightness"] = g_state.brightness;
  doc["enhancement"] = g_state.enhancement;
  doc["correctionMode"] = g_state.correctionMode;
  doc["zoom"] = g_state.zoom;
  doc["palette"] = g_state.palette;
  doc["mirrorV"] = g_state.mirrorV;
  doc["mirrorH"] = g_state.mirrorH;
  doc["emissivity"] = g_state.emissivity;
  doc["reviseTempC"] = g_state.reviseTempC;
  doc["reviseDistanceM"] = g_state.reviseDistanceM;
  doc["humidityPct"] = g_state.humidityPct;
  doc["ambientTempC"] = g_state.ambientTempC;
  doc["rangeGear"] = g_state.rangeGear;
  doc["fireThreshold"] = g_state.fireThreshold;
  doc["alarmEnabled"] = g_state.alarmEnabled;

  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

static void handleConfigPost() {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"error\":\"invalid json\"}");
    return;
  }

  // Only update fields that were actually sent; merge over the existing
  // state. Each mapped field is pushed to the camera immediately via its
  // known Dali command (see dali_fields.cpp) -- fields with no known
  // command (enhancement, correctionMode, alarmEnabled) still update and
  // persist here, they just never go out over UART. mirrorV/mirrorH share
  // one combined command, sent once at the end if either changed.
  //
  // Every numeric value is clamped to its documented range here, not just
  // in the web UI -- the UI can be bypassed entirely via a raw POST, and
  // an out-of-range value going out over UART is a worse failure mode
  // than silently clamping it.
  bool touchedMirror = false;

  if (doc["gain"].is<int>())           { g_state.gain = constrain((int)doc["gain"], 0, 254); DaliFields::pushField(s_link, g_state, "gain"); }
  if (doc["brightness"].is<int>())     { g_state.brightness = constrain((int)doc["brightness"], 0, 255); DaliFields::pushField(s_link, g_state, "brightness"); }
  if (doc["enhancement"].is<int>())    { g_state.enhancement = constrain((int)doc["enhancement"], 0, 255); }  // no known command
  if (doc["correctionMode"].is<int>()) { g_state.correctionMode = constrain((int)doc["correctionMode"], 0, 2); }  // no known command
  if (doc["zoom"].is<int>())           { g_state.zoom = constrain((int)doc["zoom"], 1, 4); DaliFields::pushField(s_link, g_state, "zoom"); }
  if (doc["palette"].is<int>())        { g_state.palette = constrain((int)doc["palette"], 0, 11); DaliFields::pushField(s_link, g_state, "palette"); }
  if (doc["mirrorV"].is<bool>())       { g_state.mirrorV = doc["mirrorV"]; touchedMirror = true; }
  if (doc["mirrorH"].is<bool>())       { g_state.mirrorH = doc["mirrorH"]; touchedMirror = true; }
  if (doc["emissivity"].is<float>())   { g_state.emissivity = constrain((float)doc["emissivity"], 0.0f, 1.0f); DaliFields::pushField(s_link, g_state, "emissivity"); }
  if (doc["reviseTempC"].is<float>())  { g_state.reviseTempC = constrain((float)doc["reviseTempC"], -10.0f, 10.0f); DaliFields::pushField(s_link, g_state, "reviseTempC"); }
  if (doc["reviseDistanceM"].is<float>()) { g_state.reviseDistanceM = constrain((float)doc["reviseDistanceM"], 0.0f, 50.0f); DaliFields::pushField(s_link, g_state, "reviseDistanceM"); }
  if (doc["humidityPct"].is<int>())    { g_state.humidityPct = constrain((int)doc["humidityPct"], 0, 100); DaliFields::pushField(s_link, g_state, "humidityPct"); }
  if (doc["ambientTempC"].is<float>()) { g_state.ambientTempC = constrain((float)doc["ambientTempC"], -20.0f, 600.0f); DaliFields::pushField(s_link, g_state, "ambientTempC"); }
  if (doc["rangeGear"].is<int>())      { g_state.rangeGear = constrain((int)doc["rangeGear"], 0, 1); DaliFields::pushField(s_link, g_state, "rangeGear"); }
  // fireThreshold: the core's SAV handler accepts 0-10000 and rejects anything
  // above (read from the Nios II firmware, see reverse-engineering/PROTOCOL.md).
  // The manual's 0-21000 made the core answer 0 (invalid) for larger values.
  if (doc["fireThreshold"].is<int>())  { g_state.fireThreshold = constrain((int)doc["fireThreshold"], 0, 10000); DaliFields::pushField(s_link, g_state, "fireThreshold"); }
  if (doc["alarmEnabled"].is<bool>())  { g_state.alarmEnabled = doc["alarmEnabled"]; }  // no known command

  if (touchedMirror) DaliFields::pushMirror(s_link, g_state);

  g_state.save();
  server.send(200, "application/json", "{\"ok\":true}");
}

// -------- GET /debug --------
static void handleDebug() {
  JsonDocument doc;
  JsonArray lines = doc["lines"].to<JsonArray>();
  uint8_t idx = (s_debugHead + DEBUG_LOG_CAPACITY - s_debugCount) % DEBUG_LOG_CAPACITY;
  for (uint8_t i = 0; i < s_debugCount; i++) {
    lines.add(s_debugLines[idx]);
    idx = (idx + 1) % DEBUG_LOG_CAPACITY;
  }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// -------- POST /sync/read, POST /sync/push, GET /sync/status --------
// Bulk read-all-from-camera / push-all-to-camera jobs, run a field at a
// time by FieldSyncer (see field_sync.cpp for why this can't just be a
// blocking loop in the HTTP handler). Both start endpoints accept an
// optional {"saveAsPreset":"name"} body -- only meaningful for /sync/read,
// where it's the "backup current camera settings" flow.
static void handleSyncStart(FieldSyncer::Kind kind) {
  String presetName;
  if (server.hasArg("plain") && server.arg("plain").length()) {
    JsonDocument doc;
    if (!deserializeJson(doc, server.arg("plain")) && doc["saveAsPreset"].is<const char*>()) {
      presetName = PresetStore::sanitizeName(String((const char*)doc["saveAsPreset"]));
    }
  }
  if (!g_fieldSync.start(kind, presetName)) {
    server.send(409, "application/json", "{\"error\":\"" + g_fieldSync.lastError() + "\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}
static void handleSyncRead() { handleSyncStart(FieldSyncer::Kind::ReadAll); }
static void handleSyncPush() { handleSyncStart(FieldSyncer::Kind::PushAll); }

static void handleSyncStatus() {
  JsonDocument doc;
  doc["active"] = g_fieldSync.active();
  switch (g_fieldSync.kind()) {
    case FieldSyncer::Kind::ReadAll: doc["kind"] = "read"; break;
    case FieldSyncer::Kind::PushAll: doc["kind"] = "push"; break;
    default: doc["kind"] = nullptr; break;
  }
  doc["index"] = g_fieldSync.index();
  doc["total"] = g_fieldSync.total();
  if (g_fieldSync.lastError().length()) doc["error"] = g_fieldSync.lastError();
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// -------- Presets: GET/POST /presets, POST /presets/backup, POST /presets/load, DELETE /presets --------
static void handlePresetsGet() {
  JsonDocument doc;
  JsonArray arr = doc["presets"].to<JsonArray>();
  for (auto& n : PresetStore::list()) arr.add(n);
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

static bool parsePresetName(String* outName) {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain")) || !doc["name"].is<const char*>()) {
    server.send(400, "application/json", "{\"error\":\"expected {\\\"name\\\":\\\"...\\\"}\"}");
    return false;
  }
  *outName = PresetStore::sanitizeName(String((const char*)doc["name"]));
  if (outName->isEmpty()) {
    server.send(400, "application/json", "{\"error\":\"invalid preset name\"}");
    return false;
  }
  return true;
}

// Saves the CURRENT AppState as a preset -- whatever's cached right now,
// no camera round-trip. Use /presets/backup instead if you want it to
// read fresh values from the camera first.
static void handlePresetsPost() {
  String name;
  if (!parsePresetName(&name)) return;
  if (!PresetStore::save(g_state, name)) {
    server.send(500, "application/json", "{\"error\":\"failed to save preset\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

// Reads every mapped field from the camera, then saves the result as a
// preset once that finishes -- the "backup current settings" flow.
static void handlePresetsBackup() {
  String name;
  if (!parsePresetName(&name)) return;
  if (!g_fieldSync.start(FieldSyncer::Kind::ReadAll, name)) {
    server.send(409, "application/json", "{\"error\":\"" + g_fieldSync.lastError() + "\"}");
    return;
  }
  server.send(200, "application/json",
              "{\"ok\":true,\"note\":\"reading from camera, will save when done -- poll /sync/status\"}");
}

// Loads a preset into AppState/NVS, then pushes every mapped field to
// the camera. The load itself is immediate; the push runs as a
// background job the client should poll /sync/status for.
static void handlePresetsLoad() {
  String name;
  if (!parsePresetName(&name)) return;
  if (!PresetStore::load(g_state, name)) {
    server.send(404, "application/json", "{\"error\":\"preset not found\"}");
    return;
  }
  g_state.save();
  if (!g_fieldSync.start(FieldSyncer::Kind::PushAll)) {
    server.send(200, "application/json",
                "{\"ok\":true,\"warning\":\"loaded but couldn't start pushing to camera: " +
                    g_fieldSync.lastError() + "\"}");
    return;
  }
  server.send(200, "application/json",
              "{\"ok\":true,\"note\":\"loaded, pushing to camera -- poll /sync/status\"}");
}

static void handlePresetsDelete() {
  if (!server.hasArg("name")) {
    server.send(400, "application/json", "{\"error\":\"missing ?name=\"}");
    return;
  }
  String name = PresetStore::sanitizeName(server.arg("name"));
  if (!PresetStore::remove(name)) {
    server.send(404, "application/json", "{\"error\":\"preset not found\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

// -------- I2C tools: GET /i2c/scan, POST /i2c/send --------
static void handleI2cScan() {
  JsonDocument doc;
  JsonArray arr = doc["addresses"].to<JsonArray>();
  for (uint8_t a : I2cTools::scan()) {
    JsonObject o = arr.add<JsonObject>();
    o["dec"] = a;
    char hex[6];
    snprintf(hex, sizeof(hex), "0x%02X", a);
    o["hex"] = hex;
  }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

static void handleI2cSend() {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["address"].is<int>()) {
    server.send(400, "application/json", "{\"error\":\"expected {\\\"address\\\":60,\\\"bytes\\\":[...]}\"}");
    return;
  }
  int addr = doc["address"];
  if (addr < 0x08 || addr > 0x77) {
    server.send(400, "application/json", "{\"error\":\"address out of 7-bit range (0x08-0x77)\"}");
    return;
  }

  uint8_t bytes[32];
  size_t len = 0;
  JsonArray arr = doc["bytes"].as<JsonArray>();
  if (!arr.isNull()) {
    for (JsonVariant v : arr) {
      if (len >= sizeof(bytes)) break;
      bytes[len++] = (uint8_t)(v.as<int>() & 0xFF);
    }
  }

  bool ok = I2cTools::writeRaw((uint8_t)addr, bytes, len);
  server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"no ACK from device\"}");
}

void begin(ICoreLink* link, TelemetryPoller* telemetry) {
  s_link = link;
  s_telemetry = telemetry;

  // LittleFS.begin() defaults to looking for a partition literally
  // labeled "spiffs" -- that's a naming holdover, not a filesystem
  // requirement, but it means the mount fails outright on any partition
  // scheme whose menu name says "FATFS" (e.g. "16M Flash (3MB APP/9.9MB
  // FATFS)"), because those schemes label their data partition "ffat"
  // instead. Try both rather than assuming one.
  if (!LittleFS.begin(true, "/littlefs", 10, "ffat") &&
      !LittleFS.begin(true, "/littlefs", 10, "spiffs")) {
    Serial.println("LittleFS mount failed -- did you upload the data/ folder?");
  }

  server.on("/status", HTTP_GET, handleStatus);
  server.on("/key", HTTP_POST, handleKey);
  server.on("/cmd", HTTP_POST, handleCmd);
  server.on("/fields", HTTP_GET, handleFields);
  server.on("/config", HTTP_GET, handleConfigGet);
  server.on("/config", HTTP_POST, handleConfigPost);
  server.on("/debug", HTTP_GET, handleDebug);

  server.on("/sync/read", HTTP_POST, handleSyncRead);
  server.on("/sync/push", HTTP_POST, handleSyncPush);
  server.on("/sync/status", HTTP_GET, handleSyncStatus);

  server.on("/presets", HTTP_GET, handlePresetsGet);
  server.on("/presets", HTTP_POST, handlePresetsPost);
  server.on("/presets", HTTP_DELETE, handlePresetsDelete);
  server.on("/presets/backup", HTTP_POST, handlePresetsBackup);
  server.on("/presets/load", HTTP_POST, handlePresetsLoad);

  server.on("/i2c/scan", HTTP_GET, handleI2cScan);
  server.on("/i2c/send", HTTP_POST, handleI2cSend);

  server.onNotFound(handleStaticFile);  // falls through to LittleFS for index.html etc.

  server.begin();
}

void loop() {
  server.handleClient();
}

}  // namespace WebServerModule
