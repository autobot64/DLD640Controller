#include "core_link.h"
#include "config.h"

#if BOARD_VARIANT == BOARD_VARIANT_BACKPACK_UART
  #include "uart_core_link.h"
#elif BOARD_VARIANT == BOARD_VARIANT_BARE_I2C
  #include "i2c_keypad_link.h"
#endif

ICoreLink* createCoreLink() {
#if BOARD_VARIANT == BOARD_VARIANT_BACKPACK_UART
  static UartCoreLink link;
#elif BOARD_VARIANT == BOARD_VARIANT_BARE_I2C
  static I2cKeypadLink link;
#endif
  return &link;
}
