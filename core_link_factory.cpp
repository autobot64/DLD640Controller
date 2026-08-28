#include "core_link.h"
#include "uart_core_link.h"

// Single hardware path now -- see pin_config.h for why the earlier I2C
// keypad-expander variant was dropped. ICoreLink stays as the interface
// in case a different link type gets added later.
ICoreLink* createCoreLink() {
  static UartCoreLink link;
  return &link;
}
