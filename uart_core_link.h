#pragma once
#include "core_link.h"
#include "dali_protocol.h"
#include "pin_config.h"
#include "config.h"

class UartCoreLink : public ICoreLink {
 public:
  void begin() override;
  void loop() override;

  void sendKey(CoreKey key) override;
  void sendCommand(const char* cmd, const char* const* values, uint8_t numValues) override;

  void setResponseCallback(CoreResponseCallback cb) override { _responseCb = cb; }
  void setLogCallback(CoreLogCallback cb) override { _logCb = cb; }

  bool supportsCommands() const override { return true; }
  const char* linkName() const override { return "UART"; }

 private:
  struct QueuedFrame {
    uint8_t data[DaliProtocol::MAX_FRAME];
    size_t len;
    bool used;
  };

  void enqueue(const char* cmd, const char* const* values, uint8_t numValues);
  void pump();       // sends the next queued frame if enough time has passed
  void pollRx();     // feeds any available bytes into the frame parser

  HardwareSerial _serial{2};  // UART2
  DaliProtocol::FrameParser _parser;
  CoreResponseCallback _responseCb;
  CoreLogCallback _logCb;

  QueuedFrame _queue[UART_QUEUE_DEPTH];
  uint8_t _queueHead = 0;
  uint8_t _queueTail = 0;
  unsigned long _lastSendMs = 0;
};
