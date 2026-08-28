#include "display.h"
#include "pin_config.h"
#include "config.h"
#include <U8g2lib.h>
#include <Wire.h>

// JMD's 1.3" I2C OLED boards are SH1106-controller 128x64 panels at
// address 0x3C on every unit we've seen sold under that label -- if
// yours enumerates differently (blank screen, garbled output), this
// constructor is the one line that should need to change. Common
// alternates at the same size: SSD1306 (U8G2_SSD1306_128X64_NONAME_F_HW_I2C)
// and SSD1309.
static U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(
    U8G2_R0, /*reset=*/U8X8_PIN_NONE, /*clock=*/PIN_DISPLAY_SCL, /*data=*/PIN_DISPLAY_SDA);

StatusDisplay g_display;

void StatusDisplay::begin() {
#if DISPLAY_ENABLED
  _ready = u8g2.begin();
  if (!_ready) {
    Serial.println("StatusDisplay: u8g2.begin() failed -- check wiring/address");
    return;
  }
  u8g2.setBusClock(400000);
  u8g2.setI2CAddress(DISPLAY_I2C_ADDR << 1);  // u8g2 wants the 8-bit address
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 12, "DLD640 CONTROLLER");
  u8g2.drawStr(0, 26, "starting...");
  u8g2.sendBuffer();
#endif
}

void StatusDisplay::update(const AppState& state,
                            const TelemetryPoller::Snapshot& telemetry,
                            const char* linkName,
                            bool connected) {
#if DISPLAY_ENABLED
  if (!_ready) return;
  unsigned long now = millis();
  if (now - _lastDrawMs < DISPLAY_REFRESH_MS) return;
  _lastDrawMs = now;

  // Same five lines, same order, as the web UI's telemetry panel --
  // see data/index.html's renderMiniDisplay(). Keep the two in sync
  // if you add/reorder fields on one side.
  char header[24];
  snprintf(header, sizeof(header), "D8X3C %s %s", linkName, connected ? "OK" : "DOWN");

  const char* spot = telemetry.spotTemp.length() ? telemetry.spotTemp.c_str() : "no data";

  char line3[24];
  snprintf(line3, sizeof(line3), "G:%d Z:%dx E:%.2f", state.gain, state.zoom, state.emissivity);

  char line4[24];
  snprintf(line4, sizeof(line4), "Range %s", state.rangeGear == 1 ? "100..600C" : "-20..180C");

  char line5[24];
  if (telemetry.grayAvg >= 0) {
    snprintf(line5, sizeof(line5), "Avg%ld Mn%ld Mx%ld", telemetry.grayAvg, telemetry.grayMin, telemetry.grayMax);
  } else {
    snprintf(line5, sizeof(line5), "no telemetry yet");
  }

  u8g2.clearBuffer();

  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 9, header);

  u8g2.setFont(u8g2_font_logisoso16_tf);
  u8g2.drawStr(0, 30, spot);

  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 42, line3);
  u8g2.drawStr(0, 53, line4);
  u8g2.drawStr(0, 63, line5);

  u8g2.sendBuffer();
#endif
}
