#include "web_server.h"
#include "app_state.h"
#include "config.h"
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

  // Only update fields that were actually sent; merge over the existing state.
  if (doc["gain"].is<int>())           g_state.gain = doc["gain"];
  if (doc["brightness"].is<int>())     g_state.brightness = doc["brightness"];
  if (doc["enhancement"].is<int>())    g_state.enhancement = doc["enhancement"];
  if (doc["correctionMode"].is<int>()) g_state.correctionMode = doc["correctionMode"];
  if (doc["zoom"].is<int>())           g_state.zoom = doc["zoom"];
  if (doc["palette"].is<int>())        g_state.palette = doc["palette"];
  if (doc["mirrorV"].is<bool>())       g_state.mirrorV = doc["mirrorV"];
  if (doc["mirrorH"].is<bool>())       g_state.mirrorH = doc["mirrorH"];
  if (doc["emissivity"].is<float>())   g_state.emissivity = doc["emissivity"];
  if (doc["reviseTempC"].is<float>())  g_state.reviseTempC = doc["reviseTempC"];
  if (doc["reviseDistanceM"].is<float>()) g_state.reviseDistanceM = doc["reviseDistanceM"];
  if (doc["humidityPct"].is<int>())    g_state.humidityPct = doc["humidityPct"];
  if (doc["ambientTempC"].is<float>()) g_state.ambientTempC = doc["ambientTempC"];
  if (doc["rangeGear"].is<int>())      g_state.rangeGear = doc["rangeGear"];
  if (doc["fireThreshold"].is<int>())  g_state.fireThreshold = doc["fireThreshold"];
  if (doc["alarmEnabled"].is<bool>())  g_state.alarmEnabled = doc["alarmEnabled"];

  g_state.save();

  // NOTE: this only updates the ESP32-side cached config, it does not by
  // itself push every field to the core. Wire specific fields to specific
  // Dali commands (SCO for gain, IBR for brightness, etc.) here as you
  // verify each one against real hardware -- left as a TODO so this
  // doesn't silently send unverified commands.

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

void begin(ICoreLink* link, TelemetryPoller* telemetry) {
  s_link = link;
  s_telemetry = telemetry;

  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS mount failed -- did you upload the data/ folder?");
  }

  server.on("/status", HTTP_GET, handleStatus);
  server.on("/key", HTTP_POST, handleKey);
  server.on("/cmd", HTTP_POST, handleCmd);
  server.on("/config", HTTP_GET, handleConfigGet);
  server.on("/config", HTTP_POST, handleConfigPost);
  server.on("/debug", HTTP_GET, handleDebug);
  server.onNotFound(handleStaticFile);  // falls through to LittleFS for index.html etc.

  server.begin();
}

void loop() {
  server.handleClient();
}

}  // namespace WebServerModule
