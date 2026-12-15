#pragma once
#include <Arduino.h>
#include "Limits47.h"
#include "Astro47.h"
#include <stdint.h>

enum class AlertState : uint8_t {
  NORMAL = 0,
  YELLOW_ALERT = 1,
  RED_ALERT = 2,
  SCANNING = 3,
  THINKING = 4
};

enum class DeskScreen : uint8_t {
  BRIDGE = 0,       // LCARS Main Core + Warp Plasma + Stardate + Alert
  TRICORDER = 1,    // Live IMU Waveform Oscilloscope + Gravity Reticle
  ASTROMETRICS = 2, // Stardate + Earth Time + Planetary Weather
  OPS_TIMER = 3,    // LCARS Mission Countdown (LVGL)
  COMPUTER = 4,     // Starfleet Computer AI Log & Directives (LVGL)
  SUBSPACE = 5,     // Subspace Wi-Fi, Brightness, Sound, Diagnostics (LVGL)
  RADIO = 6,
  COUNT = 7
};

struct WeatherInfo {
  bool valid = false;
  float tempC = 0.0f;
  int weatherCode = 0;
  char descAscii[32] = "OFFLINE";
  char cityAscii[32] = "PRAHA";
  uint32_t updatedAtMs = 0;
  float outlook[2] = {};
  bool predicted = false;
  int humidity=-1, rain=-1, sunrise=-1, sunset=-1;
  float wind=-1, feels=0;
  bool hasFeels=false;
  char sunDate[11]={};
};

struct TodoItem {
  char text[48] = "";
  bool done = false;
};

struct DeskBotConfig {
  char wifiSsid[48] = "";
  char wifiPass[64] = "";
  char city[32] = "Praha";
  float lat = 50.0755f;
  float lon = 14.4378f;
  uint8_t brightness = 88;
  bool soundEnabled = true;
  bool autoReturnCore = true;
  bool nightDim = false;
  uint8_t theme=0, deskMode=0;
  uint8_t appColor[8]={0,1,2,3,4,5,6,7};
};

struct DeskBotRuntime {
  bool wifiConnected = false;
  bool apMode = false;
  char ipAddress[32] = "0.0.0.0";
  char ssidActive[48] = "CONNECTING...";
  bool timeValid = false;
  bool rtcReady = false;
  bool imuReady = false;

  WeatherInfo weather;

  // Starfleet Computer message / AI reply
  char messageTitle[32] = "LCARS ONLINE";
  char messageBody[220] = "Library Computer Access and Retrieval System ready. Swipe for Tricorder, Astrometrics, Ops and Computer Log.";
  uint32_t messageUpdatedMs = 0;
  bool messageUnread = false;

  // Mission Directives (To-Do)
  TodoItem todos[4];
  uint8_t todoCount = 0;

  // Ops Mission Timer
  bool timerRunning = false;
  uint32_t timerTotalSec = 25 * 60;
  uint32_t timerRemainingSec = 25 * 60;
  uint32_t timerLastTickMs = 0;
  char timerLabel[20] = "OPS CYCLE";

  // Ship Alert / Warp state
  AlertState alertState = AlertState::NORMAL;
  uint32_t alertUntilMs = 0;
  uint8_t warpFactor = 5;  // 1..9
};

extern DeskBotConfig gConfig;
extern DeskBotRuntime gRuntime;

void toAsciiSafe(const char *src, char *dst, size_t dstSize);
bool deskbotSaveConfig();
bool deskbotApplyRemote(uint8_t cmd);
bool saveNetwork(const DeskBotConfig &c);
bool saveTasks();
void deskbotLoadConfig();
void lcarsSetAlert(AlertState state, uint32_t durationMs = 0);
void lcarsSetComputerMessage(const char *title, const char *body, AlertState state = AlertState::NORMAL);