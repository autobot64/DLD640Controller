#pragma once
#include "config.h"

// ============================================================
//  Pin mapping -- edit to match your actual wiring.
//  Selected automatically based on BOARD_VARIANT in config.h.
// ============================================================

#if BOARD_VARIANT == BOARD_VARIANT_BACKPACK_UART

  // UART2 to the Dali core's 3.3V TTL serial (avoid UART0 / Serial, which
  // is tied to USB + boot log). ESP32 lets you remap UART2 to any GPIO
  // pair; 16/17 is just the common default silkscreened "RX2/TX2" on most
  // dev boards.
  #define PIN_I2C_SDA       21
  #define PIN_I2C_SCL       22
  #define I2C_BIT_KEY_PLUS   0   // -> KEY1
  #define I2C_BIT_KEY_MINUS  1   // -> KEY2
  #define I2C_BIT_KEY_F      2   // -> KEY3
  #define I2C_BIT_KEY_M      3   // -> KEY4
  #define I2C_BIT_KEY_C      4   // -> KEY5

  #define KEY_PULSE_MS       80  // how long to hold each key line low
  #define I2C_CLOCK_HZ      100000UL
  #define I2C_EXPANDER_ADDR 0x20   // PCF8574 default with A0-A2 tied to GND
  #define PIN_CORE_RXD     16   // ESP32 RX2 <- core header pin 44 (FPGA_TXD, "transmission")
  #define PIN_CORE_TXD     17   // ESP32 TX2 -> core header pin 45 (FPGA_TXD, "reception" -- yes, manual labels both TXD)

  // Optional: only wire/define this if your backpack exposes a reset or
  // attention line. Set to -1 if unused.
  #define PIN_CORE_RESET   -1

#elif BOARD_VARIANT == BOARD_VARIANT_BARE_I2C

  // I2C bus to a GPIO expander (PCF8574 assumed) that pulls the core's
  // KEY1-KEY5 header pins low to emulate button presses.
  #define PIN_I2C_SDA       21
  #define PIN_I2C_SCL       22
  #define I2C_CLOCK_HZ      100000UL
  #define I2C_EXPANDER_ADDR 0x20   // PCF8574 default with A0-A2 tied to GND

  // PCF8574 output-pin -> core key mapping. This assumes the expander's
  // P0-P4 outputs are wired to the core's KEY1-KEY5 pins in this order --
  // adjust the bit numbers to match your actual wiring, don't assume it
  // matches the silkscreen order.
  //
  // From the D8X3C manual pinout (J2 connector):
  //   pin 3 KEY4 = M     pin 4 KEY5 = C     pin 5 KEY1 = +
  //   pin 6 KEY2 = -      pin 7 KEY3 = F
  // There is no confirmed KEY mapping for "S" on the J2 header -- the
  // manual only documents 5 keys (F, M, C, +, -), not 6. Until you verify
  // otherwise on real hardware, treat S as unavailable on the bare-module
  // (I2C) variant; sendKey('S') will log a warning and do nothing.
  #define I2C_BIT_KEY_PLUS   0   // -> KEY1
  #define I2C_BIT_KEY_MINUS  1   // -> KEY2
  #define I2C_BIT_KEY_F      2   // -> KEY3
  #define I2C_BIT_KEY_M      3   // -> KEY4
  #define I2C_BIT_KEY_C      4   // -> KEY5

  #define KEY_PULSE_MS       80  // how long to hold each key line low

#else
  #error "Unsupported BOARD_VARIANT -- set it in config.h or platformio.ini"
#endif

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
#define DISPLAY_I2C_ADDR    0x78

#if BOARD_VARIANT == BOARD_VARIANT_BARE_I2C
  // The bare-module variant already has an I2C bus running for the
  // keypad expander -- share it. Different address (0x3C vs 0x20),
  // same two wires.
  #define PIN_DISPLAY_SDA   PIN_I2C_SDA
  #define PIN_DISPLAY_SCL   PIN_I2C_SCL
#else
  // The backpack/UART variant has no I2C bus in use yet -- give the
  // display its own on the ESP32's usual default I2C pins.
  #define PIN_DISPLAY_SDA   21
  #define PIN_DISPLAY_SCL   22
#endif

// ============================================================
//  Common pins (both variants)
// ============================================================
#define PIN_STATUS_LED     2    // onboard LED on most ESP32 dev boards
#define PIN_LINK_OK_LED    -1   // optional second LED, -1 if unused
#define PIN_MODE_BUTTON    -1   // optional physical button for macros, -1 if unused
