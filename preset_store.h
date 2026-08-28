#pragma once
#include <Arduino.h>
#include <vector>
#include "app_state.h"

// Named snapshots of every AppState field (mapped or not -- a preset is
// meant to be a full backup/profile, so unmapped fields like enhancement
// still round-trip even though they never get pushed to the camera).
// Stored as one JSON file per preset under PRESET_DIR on LittleFS.
namespace PresetStore {

// Keeps alnum, '-', '_' only, truncated to PRESET_NAME_MAX_LEN. Returns
// "" if nothing usable is left (empty input, or input that was entirely
// invalid characters) -- callers should treat "" as a rejected name.
String sanitizeName(const String& raw);

bool save(const AppState& state, const String& name);
bool load(AppState& state, const String& name);
bool remove(const String& name);

// Preset names (without the .json extension), sorted alphabetically.
std::vector<String> list();

}  // namespace PresetStore
