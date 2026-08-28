#include "uart_core_link.h"

void UartCoreLink::begin() {
  _serial.begin(DALI_UART_BAUD, SERIAL_8N1, PIN_CORE_RXD, PIN_CORE_TXD);
  _parser.reset();
  for (auto& q : _queue) q.used = false;
}

void UartCoreLink::loop() {
  pollRx();
  pump();
}

void UartCoreLink::sendKey(CoreKey key) {
  char keyStr[2] = {key, '\0'};
  const char* values[] = {keyStr};
  enqueue("KBD", values, 1);
}

void UartCoreLink::sendCommand(const char* cmd, const char* const* values, uint8_t numValues) {
  enqueue(cmd, values, numValues);
}

void UartCoreLink::enqueue(const char* cmd, const char* const* values, uint8_t numValues) {
  uint8_t nextTail = (_queueTail + 1) % UART_QUEUE_DEPTH;
  if (nextTail == _queueHead && _queue[_queueHead].used) {
    // queue full -- drop the frame rather than block or overwrite silently
    if (_logCb) _logCb(true, String("QUEUE FULL, dropped ") + cmd);
    return;
  }

  QueuedFrame& slot = _queue[_queueTail];
  slot.len = DaliProtocol::buildFrame(cmd, values, numValues, slot.data, sizeof(slot.data));
  if (slot.len == 0) {
    if (_logCb) _logCb(true, String("BUILD FAILED for ") + cmd);
    return;
  }
  slot.used = true;
  _queueTail = nextTail;
}

void UartCoreLink::pump() {
  if (!_queue[_queueHead].used) return;  // nothing queued

  unsigned long now = millis();
  if (now - _lastSendMs < DALI_MIN_COMMAND_SPACING_MS) return;  // respect the floor

  QueuedFrame& slot = _queue[_queueHead];
  _serial.write(slot.data, slot.len);
  _lastSendMs = now;

  if (_logCb) {
    // human-readable form for the debug console: strip STX/len/checksum/ETX
    String payload;
    for (size_t i = 3; i < slot.len - 2; i++) payload += (char)slot.data[i];
    _logCb(true, payload);
  }

  slot.used = false;
  _queueHead = (_queueHead + 1) % UART_QUEUE_DEPTH;
}

void UartCoreLink::pollRx() {
  while (_serial.available()) {
    uint8_t b = _serial.read();
    if (_parser.feed(b)) {
      String resp(_parser.payload());
      if (_logCb) _logCb(false, resp);
      if (_responseCb) _responseCb(resp);
    }
  }
}
