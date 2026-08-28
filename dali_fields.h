#pragma once
#include <Arduino.h>
#include "core_link.h"
#include "app_state.h"

// Maps AppState fields to Dali SET/GET command pairs, where a command is
// actually confirmed. Source: the RECESSIM wiki's command table -- none
// of this has been verified against your specific hardware beyond
// whatever you've tested yourself. Fields with no known command
// (enhancement, correctionMode, alarmEnabled) are listed with
// setCmd/getCmd == nullptr and are never sent over UART; they still
// save to NVS and round-trip through presets, they just never touch
// the camera. Don't add a command here on a guess -- an unconfirmed
// entry is worse than an honestly-absent one.
namespace DaliFields {

struct FieldInfo {
  const char* name;    // matches the JSON key used by /config and /fields
  const char* setCmd;  // nullptr if no known command
  const char* getCmd;  // nullptr if no known command
  double scale;        // wire value = round(appStateValue * scale)
  bool isBool;
};

// mirrorV and mirrorH both point at SMR/GMR -- that's one combined 2-bit
// command (bit0 = horizontal, bit1 = vertical), not two independent ones.
// They're listed here so /fields reports both as "linked", but the actual
// encode/decode for them is special-cased in pushField()/applyResponse()
// below rather than going through the generic scale math.
extern const FieldInfo kFields[];
extern const size_t kFieldCount;

const FieldInfo* find(const char* name);

// Sends the one field's current AppState value to the camera, if (and
// only if) it has a known setCmd. Returns false for unmapped fields, if
// the link doesn't support commands, or if name is unrecognized.
bool pushField(ICoreLink* link, const AppState& state, const char* name);

// Sends the combined SMR mirror command built from the two current bits.
// No-op if the link doesn't support commands.
void pushMirror(ICoreLink* link, const AppState& state);

// Parses a "CMD,value" response and applies it to `state` if CMD matches
// a known getCmd (GMR included). Returns the AppState field name that was
// updated ("mirrorV"/"mirrorH" both, for GMR), or "" if the response
// didn't match anything this table knows about.
String applyResponse(AppState& state, const String& response);

}  // namespace DaliFields
