#include "dali_protocol.h"

namespace DaliProtocol {

size_t buildFrame(const char* cmd, const char* const* values, uint8_t numValues,
                   uint8_t* outBuf, size_t outBufSize) {
  if (!cmd || strlen(cmd) != 3) return 0;

  char payload[MAX_PAYLOAD + 1];
  size_t plen = 0;

  auto appendStr = [&](const char* s) {
    size_t l = strlen(s);
    if (plen + l >= sizeof(payload)) return false;
    memcpy(payload + plen, s, l);
    plen += l;
    return true;
  };

  if (!appendStr(cmd)) return 0;
  if (!appendStr(",")) return 0;
  for (uint8_t i = 0; i < numValues; i++) {
    if (!appendStr(values[i])) return 0;
    if (!appendStr(",")) return 0;
  }

  if (outBufSize < plen + 5) return 0;  // STX + 2 len + payload + checksum + ETX

  uint8_t checksum = 0;
  for (size_t i = 0; i < plen; i++) checksum = (checksum + (uint8_t)payload[i]) & 0xFF;

  size_t o = 0;
  outBuf[o++] = STX;
  outBuf[o++] = (uint8_t)(plen & 0xFF);
  outBuf[o++] = (uint8_t)((plen >> 8) & 0xFF);
  memcpy(outBuf + o, payload, plen);
  o += plen;
  outBuf[o++] = checksum;
  outBuf[o++] = ETX;
  return o;
}

void FrameParser::reset() {
  _state = State::WAIT_STX;
  _expectedLen = 0;
  _idx = 0;
  _runningChecksum = 0;
  _payloadLen = 0;
}

bool FrameParser::feed(uint8_t inByte) {
  switch (_state) {
    case State::WAIT_STX:
      if (inByte == STX) {
        _state = State::LEN_LO;
      }
      return false;

    case State::LEN_LO:
      _expectedLen = inByte;
      _state = State::LEN_HI;
      return false;

    case State::LEN_HI:
      _expectedLen |= ((uint16_t)inByte) << 8;
      if (_expectedLen == 0 || _expectedLen > MAX_PAYLOAD) {
        // bogus length, resync
        reset();
        return false;
      }
      _idx = 0;
      _runningChecksum = 0;
      _state = State::PAYLOAD;
      return false;

    case State::PAYLOAD:
      _payload[_idx++] = (char)inByte;
      _runningChecksum = (_runningChecksum + inByte) & 0xFF;
      if (_idx >= _expectedLen) {
        _payload[_idx] = '\0';
        _payloadLen = _idx;
        _state = State::CHECKSUM;
      }
      return false;

    case State::CHECKSUM:
      if (inByte != _runningChecksum) {
        // checksum mismatch, drop and resync
        reset();
        return false;
      }
      _state = State::WAIT_ETX;
      return false;

    case State::WAIT_ETX:
      reset();  // ready for next frame regardless of what we saw
      return (inByte == ETX);
  }
  return false;
}

}  // namespace DaliProtocol
