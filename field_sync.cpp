#include "field_sync.h"
#include "config.h"
#include "app_state.h"
#include "dali_fields.h"
#include "preset_store.h"

FieldSyncer g_fieldSync;

// One entry per syncable field. mirrorV stands in for the mirror pair --
// mirrorH is deliberately not listed separately, since both live behind
// one combined SMR/GMR command (see dali_fields.cpp). enhancement,
// correctionMode, and alarmEnabled are left out entirely: they have no
// known command, so there's nothing for a read or push job to do for
// them -- they just keep whatever's in AppState/NVS already.
static const char* kSyncableFields[] = {
    "gain", "brightness", "zoom", "palette", "mirrorV",
    "emissivity", "reviseTempC", "reviseDistanceM",
    "humidityPct", "ambientTempC", "rangeGear", "fireThreshold",
};
static const int kSyncableFieldCount = sizeof(kSyncableFields) / sizeof(kSyncableFields[0]);

void FieldSyncer::begin(ICoreLink* link) {
  _link = link;
}

bool FieldSyncer::start(Kind kind, const String& onDonePreset) {
  if (_kind != Kind::None) {
    _lastError = "a sync job is already running";
    return false;
  }
  if (!_link || !_link->supportsCommands()) {
    _lastError = "link does not support commands";
    return false;
  }
  _kind = kind;
  _index = 0;
  _total = kSyncableFieldCount;
  _onDonePreset = onDonePreset;
  _lastError = "";
  // Fire the first step on the very next loop() rather than waiting a
  // full FIELD_SYNC_STEP_MS after this call.
  _lastStepMs = millis() - FIELD_SYNC_STEP_MS;
  return true;
}

void FieldSyncer::loop() {
  if (_kind == Kind::None) return;
  unsigned long now = millis();
  if (now - _lastStepMs < FIELD_SYNC_STEP_MS) return;
  _lastStepMs = now;

  if (_index >= _total) {
    finish();
    return;
  }
  step();
  _index++;
}

void FieldSyncer::step() {
  const char* name = kSyncableFields[_index];
  if (_kind == Kind::ReadAll) {
    if (strcmp(name, "mirrorV") == 0) {
      _link->sendCommand("GMR", nullptr, 0);
    } else {
      const DaliFields::FieldInfo* f = DaliFields::find(name);
      if (f && f->getCmd) _link->sendCommand(f->getCmd, nullptr, 0);
    }
  } else {  // PushAll
    DaliFields::pushField(_link, g_state, name);  // handles mirrorV specially internally
  }
}

void FieldSyncer::finish() {
  if (_kind == Kind::ReadAll) {
    g_state.save();  // persist whatever came back as the new active config
    if (_onDonePreset.length()) {
      PresetStore::save(g_state, _onDonePreset);
    }
  }
  _kind = Kind::None;
  _onDonePreset = "";
}

void FieldSyncer::handleResponse(const String& response) {
  if (_kind != Kind::ReadAll) return;  // nothing to do for PushAll or when idle
  DaliFields::applyResponse(g_state, response);
}
