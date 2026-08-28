#pragma once
#include <Arduino.h>

// Framing for the Dali command protocol, reverse-engineered by the
// RECESSIM community:
//
//   <0x02> <LEN_LO> <LEN_HI> "CMD,v1,v2,...," <checksum> <0x03>
//
// CMD is always 3 uppercase ASCII letters. Values are comma-separated
// ASCII, and there's always a trailing comma even with no values.
// checksum = sum of the payload bytes (the "CMD,v1,...," part) mod 256.
// LEN is the payload length (not including STX/LEN/checksum/ETX).

namespace DaliProtocol {

constexpr uint8_t STX = 0x02;
constexpr uint8_t ETX = 0x03;
constexpr size_t MAX_PAYLOAD = 96;
constexpr size_t MAX_FRAME = MAX_PAYLOAD + 5;  // STX + 2 len bytes + checksum + ETX

// Builds a full frame into outBuf. Returns the frame length, or 0 on
// overflow / invalid args.
size_t buildFrame(const char* cmd, const char* const* values, uint8_t numValues,
                   uint8_t* outBuf, size_t outBufSize);

// Incremental parser -- feed() one byte at a time as it arrives from the
// UART. Returns true exactly once when a complete, checksum-valid frame
// has been assembled; payload()/payloadLen() are valid until the next
// feed() call after that.
class FrameParser {
 public:
  void reset();
  bool feed(uint8_t inByte);
  const char* payload() const { return _payload; }
  size_t payloadLen() const { return _payloadLen; }

 private:
  enum class State { WAIT_STX, LEN_LO, LEN_HI, PAYLOAD, CHECKSUM, WAIT_ETX };
  State _state = State::WAIT_STX;
  uint16_t _expectedLen = 0;
  uint16_t _idx = 0;
  uint8_t _runningChecksum = 0;
  char _payload[MAX_PAYLOAD + 1];
  size_t _payloadLen = 0;
};

}  // namespace DaliProtocol
