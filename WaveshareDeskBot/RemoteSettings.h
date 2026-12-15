#pragma once
#include <stdint.h>

// Change one existing NVS key. A failed write must not change the live setting.
template <class Config, class Save>
bool remoteSetting(Config& cfg, uint8_t cmd, Save save) {
  auto set = [&](const char* key, auto& field, uint8_t value) {
    if (field == value) return true;
    if (!save(key, value)) return false;
    field = value;
    return true;
  };
  if (cmd == 11 || cmd == 12) return set("sound", cfg.soundEnabled, cmd == 11);
  if (cmd == 13 || cmd == 14) return set("nightDim", cfg.nightDim, cmd == 13);
  if (cmd == 15 || cmd == 16) return set("autoEye", cfg.autoReturnCore, cmd == 15);
  if (cmd >= 20 && cmd <= 29) return set("bright", cfg.brightness, (cmd - 19) * 10);
  if (cmd >= 30 && cmd <= 36) return set("palette", cfg.theme, cmd - 30);
  if (cmd >= 37 && cmd <= 39) return set("deskStyle", cfg.deskMode, cmd - 37);
  if (cmd >= 64 && cmd <= 127) {
    const uint8_t slot = (cmd - 64) / 8;
    const char key[] = {'l','e','d',char('0'+slot),0};
    return set(key, cfg.appColor[slot], cmd % 8);
  }
  return false;
}