#include "i2c_tools.h"
#include "pin_config.h"
#include <Wire.h>

namespace I2cTools {

void begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
}

std::vector<uint8_t> scan() {
  std::vector<uint8_t> found;
  for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) found.push_back(addr);
  }
  return found;
}

bool writeRaw(uint8_t addr7, const uint8_t* data, size_t len) {
  Wire.beginTransmission(addr7);
  if (len) Wire.write(data, len);
  return Wire.endTransmission() == 0;
}

}  // namespace I2cTools
