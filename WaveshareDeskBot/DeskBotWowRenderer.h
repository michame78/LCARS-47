#pragma once
#include <lvgl.h>
#include "Menu47.h"

#include "DeskBotWeb.h"
#include "ImuQmi8658.h"
#include "CommState.h"
struct Panel {
  CommState comm;
  Base47 base;
  Motion47 motion;
  float zeroRight=0,zeroDown=0;
  unsigned bringup=0;
  int overlay=0; // 1 launcher, 2 engineering, 3 desk clock
  uint32_t lcdErrors=0,touchErrors=0,uptimeSeconds=0;
  int page = 0, mode = 0, forecast = 0, card = 0, part = 0;
  bool hold = false, peaks = false, diag = false, confirm = false,
       waiting = false, impact = false;
  LinkState link;
  RadioList radio;
  bool plot=false;
  int selected=0;
  tm local{};
  bool clock = false;
  int moon=0;
  float waves[3][96] = {}, high[3] = {};
  int head = 0;
  ImuData imu;
  bool fresh = false;
  char notice[34] = {};
  uint32_t noticeAt = 0;
};
void renderStartup(uint16_t* fb,int stage,unsigned checks);
void renderPanel(uint16_t* fb, const Panel& p, uint32_t now);