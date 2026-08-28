#pragma once
#include <Arduino.h>
#include <vector>

// Generic I2C probing/debugging, not tied to any specific device. This
// replaces the earlier GPIO-expander keypad variant, which assumed a
// PCF8574 wired to the core's KEY1-KEY5 pins -- that was never confirmed
// against real hardware. What's here instead is just "find what's on the
// bus" and "poke it manually", useful for the OLED and for anything else
// that ends up on this I2C bus later.
namespace I2cTools {

// Call once, after (or in place of) the display's own Wire init -- see
// the ordering note in main.cpp's setup(). Safe to call even if the
// display already brought the bus up with the same pins/speed.
void begin();

// Returns the 7-bit addresses (0x08-0x77) that ACKed a zero-length write.
// This is a plain blocking scan -- ~112 addresses at 400kHz is on the
// order of tens of milliseconds, but it will stall the main loop for
// that long, so it's meant to be triggered on demand (a button/endpoint),
// not run continuously.
std::vector<uint8_t> scan();

// Raw write of `len` bytes to `addr7`. Returns true if the device ACKed.
// No protocol assumptions -- whatever you pass goes out verbatim.
bool writeRaw(uint8_t addr7, const uint8_t* data, size_t len);

}  // namespace I2cTools
