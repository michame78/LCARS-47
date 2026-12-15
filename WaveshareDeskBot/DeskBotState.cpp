#include "DeskBotState.h"
#include "Science47.h"

#include <Preferences.h>
#include <string.h>

#include "BuzzerTone.h"

DeskBotConfig gConfig;
DeskBotRuntime gRuntime;

namespace {
Preferences prefs;
}

void toAsciiSafe(const char* src, char* dst, size_t dstSize) {
  if (!dst || dstSize == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t out = 0;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(src);
  while (*p && out + 1 < dstSize) {
    if (*p < 0x80) {
      dst[out++] = static_cast<char>(*p++);
      continue;
    }
    if ((p[0] & 0xE0) == 0xC0 && p[1] != 0) {
      const uint16_t cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
      p += 2;
      char mapped = ' ';
      switch (cp) {
        case 0x00E1:
        case 0x00E4:
          mapped = 'a';
          break;
        case 0x00C1:
        case 0x00C4:
          mapped = 'A';
          break;
        case 0x010D:
          mapped = 'c';
          break;
        case 0x010C:
          mapped = 'C';
          break;
        case 0x010F:
          mapped = 'd';
          break;
        case 0x010E:
          mapped = 'D';
          break;
        case 0x00E9:
        case 0x011B:
          mapped = 'e';
          break;
        case 0x00C9:
        case 0x011A:
          mapped = 'E';
          break;
        case 0x00ED:
          mapped = 'i';
          break;
        case 0x00CD:
          mapped = 'I';
          break;
        case 0x0148:
          mapped = 'n';
          break;
        case 0x0147:
          mapped = 'N';
          break;
        case 0x00F3:
        case 0x00F6:
          mapped = 'o';
          break;
        case 0x00D3:
        case 0x00D6:
          mapped = 'O';
          break;
        case 0x0159:
          mapped = 'r';
          break;
        case 0x0158:
          mapped = 'R';
          break;
        case 0x0161:
          mapped = 's';
          break;
        case 0x0160:
          mapped = 'S';
          break;
        case 0x0165:
          mapped = 't';
          break;
        case 0x0164:
          mapped = 'T';
          break;
        case 0x00FA:
        case 0x016F:
        case 0x00FC:
          mapped = 'u';
          break;
        case 0x00DA:
        case 0x016E:
        case 0x00DC:
          mapped = 'U';
          break;
        case 0x00FD:
          mapped = 'y';
          break;
        case 0x00DD:
          mapped = 'Y';
          break;
        case 0x017E:
          mapped = 'z';
          break;
        case 0x017D:
          mapped = 'Z';
          break;
        default:
          mapped = ' ';
          break;
      }
      dst[out++] = mapped;
    } else if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
      p += 3;
      dst[out++] = '-';
    } else if ((p[0] & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
      p += 4;
    } else {
      ++p;
    }
  }
  dst[out] = '\0';
}

struct NetworkProfile {
  char ssid[48], pass[64], city[32];
  float lat, lon;
};
struct Missions {
  uint8_t count;
  TodoItem items[4];
};
void deskbotLoadConfig() {
  if (prefs.begin("deskbot", true)) {
    NetworkProfile n{};
    if (prefs.getBytesLength("net2") == sizeof(n) &&
        prefs.getBytes("net2", &n, sizeof(n)) == sizeof(n)) {
      n.ssid[47] = n.pass[63] = n.city[31] = 0;
      strlcpy(gConfig.wifiSsid, n.ssid, sizeof(gConfig.wifiSsid));
      strlcpy(gConfig.wifiPass, n.pass, sizeof(gConfig.wifiPass));
      strlcpy(gConfig.city, n.city, sizeof(gConfig.city));
      gConfig.lat = n.lat;
      gConfig.lon = n.lon;
    } else {
      prefs.getString("ssid", "")
          .toCharArray(gConfig.wifiSsid, sizeof(gConfig.wifiSsid));
      prefs.getString("pass", "")
          .toCharArray(gConfig.wifiPass, sizeof(gConfig.wifiPass));
      prefs.getString("city", "Praha")
          .toCharArray(gConfig.city, sizeof(gConfig.city));
      gConfig.lat = prefs.getFloat("lat", 50.0755);
      gConfig.lon = prefs.getFloat("lon", 14.4378);
    }
    if(!validLocation(gConfig.lat,gConfig.lon)){gConfig.lat=50.0755f;gConfig.lon=14.4378f;strcpy(gConfig.city,"Praha");}
    gConfig.brightness = constrain(prefs.getUChar("bright", 88), 10, 100);
    gConfig.soundEnabled = prefs.getBool("sound", true);
    gConfig.theme=theme47(prefs.getUChar("palette",0));
    for (uint8_t i=0; i<8; ++i) {
      const char key[] = {'l','e','d',char('0'+i),0};
      const uint8_t color = prefs.getUChar(key,i);
      gConfig.appColor[i] = color < 8 ? color : i;
    }
    gConfig.deskMode=prefs.getUChar("deskStyle",0)%3;
    gConfig.nightDim = prefs.getBool("nightDim",false);
    gConfig.autoReturnCore = prefs.getBool("autoEye", true);
    Missions m{};
    if (prefs.getBytesLength("tasks2") == sizeof(m) &&
        prefs.getBytes("tasks2", &m, sizeof(m)) == sizeof(m) && m.count <= 4) {
      gRuntime.todoCount = m.count;
      for (int i = 0; i < m.count; i++) {
        m.items[i].text[47] = 0;
        gRuntime.todos[i] = m.items[i];
      }
    }
    prefs.end();
  }
  toAsciiSafe(gConfig.city, gRuntime.weather.cityAscii,
              sizeof(gRuntime.weather.cityAscii));
}
bool saveNetwork(const DeskBotConfig& c) {
  Preferences prefs;  // independent handle, single atomic network record
  NetworkProfile n{};
  strlcpy(n.ssid, c.wifiSsid, sizeof(n.ssid));
  strlcpy(n.pass, c.wifiPass, sizeof(n.pass));
  strlcpy(n.city, c.city, sizeof(n.city));
  n.lat = c.lat;
  n.lon = c.lon;
  if (!prefs.begin("deskbot", false)) return false;
  NetworkProfile verified{};
  bool ok = prefs.putBytes("net2", &n, sizeof(n)) == sizeof(n) &&
            prefs.getBytes("net2", &verified, sizeof(verified)) == sizeof(n) &&
            memcmp(&n, &verified, sizeof(n)) == 0;
  prefs.end();
  return ok;
}
bool saveTasks() {
  Missions m{};
  m.count = gRuntime.todoCount;
  memcpy(m.items, gRuntime.todos, sizeof(m.items));
  if (!prefs.begin("deskbot", false)) return false;
  bool ok = prefs.putBytes("tasks2", &m, sizeof(m)) == sizeof(m);
  prefs.end();
  return ok;
}
#include "RemoteSettings.h"
bool deskbotApplyRemote(uint8_t cmd) {
  return remoteSetting(gConfig, cmd, [](const char* key, uint8_t value) {
    if (!prefs.begin("deskbot", false)) return false;
    bool ok = prefs.putUChar(key, value) == 1;
    prefs.end();
    return ok;
  });
}

bool deskbotSaveConfig() {
  if (!prefs.begin("deskbot", false)) return false;
  bool ok = prefs.putUChar("bright", gConfig.brightness) &&
            prefs.putBool("sound", gConfig.soundEnabled) &&
            prefs.putBool("autoEye", gConfig.autoReturnCore) &&
            prefs.putBool("nightDim", gConfig.nightDim) &&
            prefs.putUChar("palette",gConfig.theme) && prefs.putUChar("deskStyle",gConfig.deskMode);
  prefs.end();
  return ok;
}
void lcarsSetAlert(AlertState state, uint32_t durationMs) {
  gRuntime.alertState = state;
  gRuntime.alertUntilMs = durationMs > 0 ? (millis() + durationMs) : 0;
  if (state == AlertState::RED_ALERT) {
    buzzerPlay(RobotSound::RED_ALERT);
  } else if (state == AlertState::SCANNING) {
    buzzerPlay(RobotSound::TRICORDER);
  } else if (state == AlertState::THINKING) {
    buzzerPlay(RobotSound::COMPUTER_WORK);
  } else {
    buzzerPlay(RobotSound::LCARS_OK);
  }
}

void lcarsSetComputerMessage(const char* title, const char* body,
                             AlertState state) {
  strlcpy(gRuntime.messageTitle, title ? title : "COMPUTER",
          sizeof(gRuntime.messageTitle));
  strlcpy(gRuntime.messageBody, body ? body : "", sizeof(gRuntime.messageBody));
  gRuntime.messageUpdatedMs = millis();
  gRuntime.messageUnread = true;
  if (state != AlertState::NORMAL) {
    lcarsSetAlert(state, 6000);
  } else {
    buzzerPlay(RobotSound::HAIL);
  }
}