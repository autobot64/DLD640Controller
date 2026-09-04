#pragma once
#include "config.h"

// ============================================================
//  Pin mapping -- edit to match your actual wiring.
//  Single hardware path: UART to the Dali core, plus a general-purpose
//  I2C bus for the status OLED and for probing/talking to whatever else
//  ends up on that bus (see i2c_tools.h). The earlier I2C-only "bare
//  module + GPIO expander" keypad variant has been removed -- it was
//  never confirmed against real hardware and this board only needs one
//  link type. If you bring that back later, the ICoreLink interface in
//  core_link.h is still the extension point.
// ============================================================

// UART2 to the Dali core's 3.3V TTL serial (avoid UART0 / Serial, which
// is tied to USB + boot log on this board). ESP32 lets you remap UART2 to
// any GPIO pair; 16/17 is just the common default silkscreened "RX2/TX2"
// on most dev boards -- confirmed clear of this board's reserved ranges
// (flash SPI, octal PSRAM, native USB D+/D-, strapping pins).
#define PIN_CORE_RXD     17   // ESP32 RX2 <- core header pin 44 (FPGA_TXD, "transmission")
#define PIN_CORE_TXD     16   // ESP32 TX2 -> core header pin 45 (FPGA_TXD, "reception" -- yes, manual labels both TXD)

// Optional: only wire/define this if your backpack exposes a reset or
// attention line. Set to -1 if unused.
#define PIN_CORE_RESET   -1

// ============================================================
//  I2C bus -- status OLED + general scanning/probing (i2c_tools.h)
// ============================================================
// NOTE: GPIO0 is this chip's boot-mode strapping pin -- pulled low at
// power-on/reset, it forces download mode instead of a normal boot. I2C
// idles high via pull-ups, so this is usually fine once the board is
// running, but if you ever get intermittent boot failures (board won't
// come up normally, only reflashes), moving SDA off GPIO0 is the first
// thing to try. Wired to GPIO1/GPIO2 instead here, which sidesteps that
// question entirely -- neither is a strapping pin.
#define PIN_I2C_SDA       1
#define PIN_I2C_SCL       2
#define I2C_CLOCK_HZ      400000UL

// ============================================================
//  Status OLED -- JMD 1.3" I2C display
//  Assumed SH1106 controller, 128x64 pixels, address 0x3C -- that's
//  the common controller/address pairing for boards sold under the
//  "1.3 inch I2C OLED" label (as opposed to 0.96" modules, which are
//  usually SSD1306). This has NOT been confirmed against your specific
//  unit -- if the screen stays blank or shows garbage, the constructor
//  line in display.cpp is the first thing to check; SSD1306 and SSD1309
//  are the other common controllers at this size.
// ============================================================
#define DISPLAY_ENABLED     1
// 7-bit address. If your module's datasheet/silkscreen says "0x78"
// instead, that's the SAME physical address in 8-bit form (0x3C << 1) --
// don't put 0x78 here, display.cpp already does that shift once before
// handing it to u8g2. Putting 0x78 here would shift it again to 0xF0,
// which is nothing.
#define DISPLAY_I2C_ADDR    0x3C
#define PIN_DISPLAY_SDA     PIN_I2C_SDA
#define PIN_DISPLAY_SCL     PIN_I2C_SCL

// ============================================================
//  Common pins
// ============================================================
#define PIN_STATUS_LED     4    // moved off GPIO2 -- that's now I2C SCL, see above
#define PIN_LINK_OK_LED    -1   // optional second LED, -1 if unused
#define PIN_MODE_BUTTON    -1   // optional physical button for macros, -1 if unused
