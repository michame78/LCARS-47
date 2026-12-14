#pragma once
#include "Science47.h"
void baseStart();
void baseRequest();
bool baseRead(Base47&);
#include "RadioList.h"
void radioInit();
void radioPoll(bool service);
bool requestRadio(bool ble);
bool radioSnapshot(RadioList& out);
#include "DeskBotState.h"
struct LinkState {
  bool online = false;
  bool service = false;
  char code[13] = {};
  char ip[24] = {};
  WeatherInfo weather;
};
struct Control {
  char op[12] = {};
  char body[220] = {};
  int value = 0;
};
void deskbotNetStart();
void requestService(bool open);
bool linkSnapshot(LinkState& s);
bool nextCommand(Control& c);
void reportState(const DeskBotRuntime& r);
unsigned netStack();