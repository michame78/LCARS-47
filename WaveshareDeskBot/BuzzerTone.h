#pragma once
#include <stdint.h>

enum class RobotSound : uint8_t {
  NONE = 0,
  TAP,
  LCARS_OK,
  COMPUTER_WORK,
  TRICORDER,
  RED_ALERT,
  HAIL,
  TIMER_DONE,
  BOOT
};

void buzzerInit();
void buzzerSetEnabled(bool enabled);
bool buzzerIsEnabled();
void buzzerPlay(RobotSound sound);
unsigned audioStack();
