#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "pin_config.h"
#include "core_link.h"
#include "telemetry.h"
#include "app_state.h"
#include "web_server.h"
#include "display.h"
#include "field_sync.h"
#include "i2c_tools.h"

static ICoreLink* g_link = nullptr;
static TelemetryPoller g_telemetry;

static void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected, IP: ");
    Serial.println(WiFi.localIP());
    return;
  }

#if WIFI_AP_FALLBACK
  Serial.println("STA connect failed, starting fallback AP");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASSWORD);
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
#else
  Serial.println("STA connect failed, no AP fallback configured");
#endif
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nDLD640 Controller starting...");

  if (PIN_STATUS_LED >= 0) {
    pinMode(PIN_STATUS_LED, OUTPUT);
    digitalWrite(PIN_STATUS_LED, LOW);
  }

  g_state.load();

  g_link = createCoreLink();
  g_link->setLogCallback([](bool isTx, const String& line) {
    WebServerModule::pushDebugLine(isTx, line);
  });
  g_link->setResponseCallback([](const String& response) {
    // Both listeners get every response -- they each only act on the
    // command names they recognize and ignore the rest, so there's no
    // ordering concern between them.
    g_telemetry.handleResponse(response);
    g_fieldSync.handleResponse(response);
  });
  g_link->begin();

  g_telemetry.begin(g_link);
  g_fieldSync.begin(g_link);

  // I2C bus init before the display -- both the display and I2cTools
  // target the same PIN_I2C_SDA/SCL at the same clock speed, so calling
  // this first and letting the display's own u8g2.begin() reuse the
  // already-configured bus is harmless. If you ever see I2C weirdness,
  // this ordering is worth double-checking first.
  I2cTools::begin();
  g_display.begin();

  connectWiFi();

  WebServerModule::begin(g_link, &g_telemetry);

  if (PIN_STATUS_LED >= 0) digitalWrite(PIN_STATUS_LED, HIGH);
  Serial.println("Ready.");
}

void loop() {
  g_link->loop();          // pumps the outgoing queue, reads any responses
  g_telemetry.loop();      // enqueues the next round-robin poll, if due
  g_fieldSync.loop();      // advances any active read-all/push-all job
  WebServerModule::loop(); // handles incoming HTTP requests

  const auto& snap = g_telemetry.snapshot();
  bool connected = true;
  if (g_link->supportsCommands()) {
    // Proxy for link health -- there's no direct ack/heartbeat, so this
    // just checks whether telemetry has come back recently. See the
    // DISPLAY_LINK_STALE_MS comment in config.h.
    connected = snap.lastUpdateMs != 0 && (millis() - snap.lastUpdateMs) < DISPLAY_LINK_STALE_MS;
  }
  g_display.update(g_state, snap, g_link->linkName(), connected);
}
