#include "DeskBotUi.h"

#include <esp_app_desc.h>
#include <sys/time.h>

#include "BuzzerTone.h"
#include "DeskBotWowRenderer.h"
#include "Display_ST7701.h"
#include "RtcPcf85063.h"
#include "Touch_CST820.h"
namespace {
Panel p;
unsigned pageMask = 0;
bool timerCheck = false;
void* buffers[2];
int front = 0;
uint32_t frames = 0, errors = 0, lastInput, lastDraw, lastClock, lastReport,
         hitAt, confirmAt, waitAt, partial = 0;
bool dirty = true, activeCycle = false;
void notice(const char* s) {
  strlcpy(p.notice, s, sizeof(p.notice));
  p.noticeAt = millis();
  dirty = true;
}
void warp() { gRuntime.warpFactor = gRuntime.warpFactor % 9 + 1; }
void command(const Control& c) {
  auto& r = gRuntime;
  String op = c.op;
  int n = c.value;
  if (op == "warp")
    warp();
  else if (op == "message") {
    lcarsSetComputerMessage("COMPUTER", c.body);
    p.part = 0;
  } else if (op == "normal" || op == "alert")
    lcarsSetAlert(op == "normal" ? AlertState::NORMAL : AlertState::RED_ALERT);
  else {
    TodoItem old[4];
    memcpy(old, r.todos, sizeof(old));
    uint8_t count = r.todoCount;
    if (op == "add") {
      if (count >= 4) {
        notice("TASKS FULL");
        return;
      }
      r.todos[count] = {};
      strlcpy(r.todos[count].text, c.body,
              sizeof(c.body) > sizeof(r.todos[count].text)
                  ? sizeof(r.todos[count].text)
                  : sizeof(c.body));
      r.todoCount++;
    } else if (n >= 0 && n < count) {
      if (op == "toggle")
        r.todos[n].done = !r.todos[n].done;
      else if (op == "del") {
        for (int j = n; j + 1 < count; j++) r.todos[j] = r.todos[j + 1];
        r.todoCount--;
        p.card = 0;
      } else
        return;
    } else
      return;
    if (!saveTasks()) {
      r.todoCount = count;
      memcpy(r.todos, old, sizeof(old));
      notice("NVS ERROR");
    }
  }
  dirty = true;
  reportState(r);
}
void timerTick(uint32_t now) {
  auto& r = gRuntime;
  if (!r.timerRunning) return;
  uint32_t delta = now - r.timerLastTickMs;
  r.timerLastTickMs = now;
  partial += delta;
  if (partial < 1000) return;
  uint32_t sec = partial / 1000;
  partial %= 1000;
  dirty = true;
  if (sec < r.timerRemainingSec)
    r.timerRemainingSec -= sec;
  else {
    r.timerRemainingSec = 0;
    r.timerRunning = false;
    partial = 0;
    activeCycle = true;
    buzzerPlay(RobotSound::TIMER_DONE);
    notice("OPS COMPLETE");
  }
}
void timerKey(int k, uint32_t now) {
  auto& r = gRuntime;
  if (k == 0) {
    if (activeCycle) {
      if (!p.confirm) {
        p.confirm = true;
        confirmAt = now;
        return;
      }
      activeCycle = false;
      r.timerRunning = false;
      partial = 0;
      p.confirm = false;
    } else
      r.timerTotalSec = r.timerTotalSec == 1500  ? 300
                        : r.timerTotalSec == 300 ? 900
                                                 : 1500;
    r.timerRemainingSec = r.timerTotalSec;
  } else {
    p.confirm = false;
    activeCycle = true;
    if (!r.timerRemainingSec) r.timerRemainingSec = r.timerTotalSec;
    r.timerRunning = !r.timerRunning;
    r.timerLastTickMs = now;
  }
}
void updateLight(){
  int value=nightLevel(gConfig.brightness,gConfig.nightDim,p.clock?p.local.tm_hour:-1);
  if(LCD_GetBacklight()!=value)Set_Backlight(value);
}
void tap(int x, int y, uint32_t now) {
  int k = y >= 312 && y < 384 ? (x >= 99 && x < 235    ? 0
                                 : x >= 245 && x < 381 ? 1
                                                       : -1)
                              : -1;
  bool center = x >= 85 && x < 395 && y >= 111 && y < 300;
  auto& r = gRuntime;
  dirty = true;
  buzzerPlay(RobotSound::TAP);
  if(p.overlay==6){p.overlay=0;return;}
  if(p.overlay==2){
    if(y>=294 && y<346){p.overlay=6;return;}
    if(y>=345 && y<425 && x>=240){p.overlay=4;baseRequest();}
    else p.overlay=1;
    return;
  }
  if(p.overlay==4){if(k==1)baseRequest();else p.overlay=2;return;}
  if(p.overlay==5){
    uint8_t theme=gConfig.theme,desk=gConfig.deskMode;
    if(y>=120 && y<204)gConfig.theme=(theme+1)%7;
    else if(y>=215 && y<298)gConfig.deskMode=(desk+1)%3;
    else {p.overlay=0;return;}
    if(!deskbotSaveConfig()){gConfig.theme=theme;gConfig.deskMode=desk;p.overlay=0;notice("NVS ERROR");}
    return;
  }
  if(p.overlay==1){
    const int choice=menuHit(x,y);
    if(choice==8)p.overlay=0;
    else if(choice==7)p.overlay=2;
    else if(choice>=0)deskbotUiSwitchScreen(DeskScreen(choice));
    return;
  }
  switch (p.page) {
    case 0:
      if(p.mode==0 && x>=300 && x<404 && y>=132 && y<290 && p.comm.enabled){p.overlay=6;break;}
      if (k == 0) {
        deskbotUiSwitchScreen(DeskScreen::TRICORDER);
        buzzerPlay(RobotSound::TRICORDER);
      } else if (k == 1) {
        if (p.impact) {
          p.impact = false;
          lcarsSetAlert(AlertState::NORMAL);
        } else
          lcarsSetAlert(
              r.alertState == AlertState::NORMAL ? AlertState::YELLOW_ALERT
              : r.alertState == AlertState::YELLOW_ALERT ? AlertState::RED_ALERT
                                                         : AlertState::NORMAL);
      } else if (p.mode == 0 && center && x >= 185 && x <= 295)
        warp();
      else if (center || y < 110)
        p.mode = (p.mode + 1) % 3;
      break;
    case 1:
      if(y<110 && p.fresh && !p.hold && p.part==1){
        p.zeroRight=tilt47(-p.imu.ay,p.imu.ax,p.imu.az);
        p.zeroDown=tilt47(p.imu.ax,p.imu.ay,p.imu.az);
        notice("ZERO SET");break;
      }
      if(y<110 && p.part==2){p.motion=Motion47{};notice("RESET");break;}
      if (k == 0 && (p.fresh || p.hold))
        p.hold = !p.hold;
      else if (k == 1) {
        if (p.part)
          p.part = 0;
        else
          p.peaks = !p.peaks;
      } else if (center) {
        p.part = (p.part+1)%3;
        p.peaks = false;
      }
      break;
    case 2:
      if (k >= 0) p.forecast = k ? (p.forecast + 1) % 6 : 0;
      break;
    case 3:
      if (k >= 0) timerKey(k, now);
      break;
    case 4:
      if (!p.card) {
        r.messageUnread = false;
        char msg[224];
        toAsciiSafe(r.messageBody, msg, sizeof(msg));
        if (k == 1 && r.todoCount) {
          p.card = 1;
          p.part = 0;
        } else if (k == 0 || center || k == 1) {
          if ((p.part + 1) * 60 < int(strlen(msg)))
            p.part++;
          else {
            p.part = 0;
            if (r.todoCount) p.card = 1;
          }
        }
      } else if (k == 0)
        p.card = (p.card + 1) % (r.todoCount + 1);
      else if (k == 1) {
        Control c;
        strcpy(c.op, "toggle");
        c.value = p.card - 1;
        command(c);
      }
      break;
    case 6:
      if(p.radio.busy)break;
      if(p.radio.count && y>=45 && y<=(p.plot?86:112) && x>=93 && x<=387){
        p.plot=!p.plot;p.selected=0;p.part=0;break;
      }
      if(p.plot && p.radio.count){
        if(p.radio.ble){
          int best=677;
          for(int i=0;i<p.radio.count;i++){
            int dist=signalDist2(x,y,i,p.radio.rows[i].db);
            if(dist<best){best=dist;p.selected=i;}
          }
          if(y>=317 && y<372)p.selected=(p.selected+1)%p.radio.count;
        }else if(y>=130 && y<=310 && x>=72 && x<408)p.selected=(x-72)/24;
        if(y>=374 && y<433 && x>=115 && x<=365)p.plot=false;
        break;
      }
      if(k>=0){
        if(requestRadio(k==1)){
          p.plot=false;p.selected=0;
          p.radio=RadioList{};p.radio.busy=true;p.radio.ble=k==1;p.part=0;
        }else notice("BUSY");
      }else if(center)p.part=p.radio.next(p.part);
      break;
    case 5:
      if (p.link.service) {
        if (k >= 0) requestService(false);
        break;
      }
      if (p.diag) {
        if (k == 0) {
          p.diag = false;
          requestService(false);
          p.waiting = false;
        } else if (k == 1 && !p.waiting) {
          p.waiting = true;
          waitAt = now;
          requestService(true);
        }
        break;
      }
      if(y>=121 && y<179 && x>=122 && x<358){p.overlay=5;break;}
      if(x>=142 && x<338 && y>=261 && y<307){
        gConfig.nightDim=!gConfig.nightDim;
        if(!deskbotSaveConfig()){gConfig.nightDim=!gConfig.nightDim;notice("NVS ERROR");}
        else notice(gConfig.nightDim?"22-06 / 12% MAX":"NIGHT OFF");
        updateLight();break;
      }
      if (k == 0)
        gConfig.soundEnabled = !gConfig.soundEnabled;
      else if (k == 1)
        gConfig.autoReturnCore = !gConfig.autoReturnCore;
      else if (y >= 184 && y < 260 &&
               ((x >= 91 && x < 167) || (x >= 313 && x < 389)))
        gConfig.brightness =
            constrain(int(gConfig.brightness) + (x < 200 ? -10 : 10), 10, 100);
      else {
        if (center || y < 109 || y > 390) p.diag = true;
        break;
      }
      updateLight();
      buzzerSetEnabled(gConfig.soundEnabled);
      if (!deskbotSaveConfig()) notice("NVS ERROR");
      break;
  }
}
void touch(uint32_t now) {
  if (!Touch_Read_Data()) return;
  const auto gesture=touch_data.gesture;
  if (touch_data.points || gesture!=NONE) lastInput=now;
  if(gesture==SWIPE_UP || gesture==SWIPE_DOWN){
    if(p.waiting || p.link.service)return; // keep the setup session visible
    p.overlay=gesture==SWIPE_UP?1:(p.overlay?0:3);
    dirty=true;
    return;
  }
  if (gesture==SWIPE_LEFT || gesture==SWIPE_RIGHT) {
    if(p.overlay){p.overlay=0;dirty=true;return;}
    const int count=int(DeskScreen::COUNT);
    deskbotUiSwitchScreen(DeskScreen((p.page+(gesture==SWIPE_LEFT?1:count-1))%count));
  } else if (gesture==SINGLE_CLICK && !touch_data.points) {
    if(p.overlay==3){p.overlay=0;dirty=true;return;}
    tap(touch_data.x,touch_data.y,now);
  }
}
void sensor(uint32_t now) {
  bool shake = false, pick = false;
  imuConsumeEvents(shake, pick);
  if (shake) {
    p.impact = true;
    hitAt = now;
    buzzerPlay(RobotSound::RED_ALERT);
    dirty = true;
  }
  if (p.impact && now - hitAt >= 4500) {
    p.impact = false;
    dirty = true;
  }
  if (p.hold && p.page == 1) return;
  auto m = imuGetData();
  p.fresh = m.ready && m.sampleMs && now - m.sampleMs < 600;
  if (!p.fresh || p.imu.sampleMs == m.sampleMs) return;
  p.imu = m;
  p.motion.push(m.ax,m.ay,m.az);
  float value[] = {-m.ay, m.ax, sqrtf(m.gx * m.gx + m.gy * m.gy + m.gz * m.gz)};
  for (int j = 0; j < 3; j++) {
    p.waves[j][p.head] = value[j] / (j == 2 ? 180.f : 1.f);
    p.high[j] = fmaxf(p.high[j], fabsf(value[j]));
  }
  p.head = (p.head + 1) % 96;
}
}  // namespace
void deskbotUiInit() {
  lv_init();
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(panel_handle, 2,
                                                     &buffers[0], &buffers[1]));
  tm t{};
  if (rtcReadTime(t)) {
    timeval tv{mktime(&t), 0};
    settimeofday(&tv, nullptr);
  }
  lastInput = millis();
  lastClock = lastInput - 1100;
  // Check all page render paths in the inactive buffer before starting the
  // network.
  for (int i = 0; i < 20; i++) {
    p.overlay=(i==7||i==8)?i-6:0;
    p.page=i<7?i:(i>=9?6:0);
    // Exercise both plots only in the inactive test buffer, never publish fixtures.
    if(i==19){p.overlay=6;p.page=0;}
    else if(i>=17){p.page=1;p.overlay=0;p.part=i-16;p.fresh=true;}
    else if(i>=15){p.overlay=i-11;p.page=0;}
    else if(i==14){p.overlay=3;p.page=0;}
    else if(i>=11){p.page=2;p.plot=false;p.forecast=i-8;}
    else if(i>=9){
      p.plot=true;p.radio.ble=i==9;p.radio.count=1;
      p.radio.rows[0].db=-60;p.radio.channels.note(6);
    }
    renderPanel((uint16_t*)buffers[1], p, millis());
    unsigned ink = 0;
    for (int y = 70; y < 108; y++)
      for (int x = 115; x < 365; x++)
        if (((uint16_t*)buffers[1])[y * 480 + x]) ++ink;
    unsigned bodyInk=0;
    for(int y=137;y<286;y++) for(int x=100;x<380;x++)
      if(((uint16_t*)buffers[1])[y*480+x]) ++bodyInk;
    if(ink>100 && bodyInk>100)pageMask |= 1u<<i;
    yield();
  }
  p.radio=RadioList{};p.plot=false;p.forecast=0;p.part=0;p.fresh=false;
  p.overlay=0;
  p.page = 0;
  // Exercise pause, resume, wraparound and the two-step reset without NVS or
  // audio.
  auto& r = gRuntime;
  const auto saved=r;
  uint32_t original = r.timerTotalSec;
  timerKey(1, UINT32_MAX - 499);
  timerTick(250);
  timerKey(1, 250);
  timerKey(1, 4000);
  timerTick(4250);
  timerCheck = (r.timerRemainingSec == original - 1 && partial == 0);
  timerKey(0, 4250);
  timerCheck = timerCheck && p.confirm && r.timerRunning;
  timerKey(0, 4300);
  timerCheck = timerCheck && !r.timerRunning && !activeCycle &&
               r.timerRemainingSec == original;
  r=saved; activeCycle=false; p.confirm=false; partial=0;
  p.bringup=(pageMask==((1u<<20)-1)?1u:0u)|(timerCheck?2u:0u)|
            (r.imuReady?4u:0u)|(r.rtcReady?8u:0u);
  lastInput=millis();
}
void deskbotUiSwitchScreen(DeskScreen screen) {
  int idx = int(screen);
  if (idx < 0 || idx >= 7) return;
  if (p.page == 5 && (p.waiting || p.link.service)) requestService(false);
  p.overlay=0;
  p.page = idx;
  p.part = 0;
  p.card = 0;
  p.diag = false;
  p.confirm = false;
  p.waiting = false;
  p.hold = false;
  p.peaks = false;
  if (idx == 4) gRuntime.messageUnread = false;
  lastInput = millis();
  dirty = true;
  // The sampler suppresses repeats; do not discard a following contact.
}
DeskScreen deskbotUiGetScreen() { return DeskScreen(p.page); }
void deskbotUiLoop() {
  uint32_t now = millis();
  if(commRead(p.comm))dirty=true;
  if(p.comm.expire(now))dirty=true;
  static int bootStage=0;
  if(bootStage<8){
    auto* back=(uint16_t*)buffers[1-front];
    renderStartup(back,bootStage++,p.bringup);
    if(LCD_addWindow(0,0,479,479,(uint8_t*)back))front=1-front;
    else{++errors;LCD_Resync();bootStage=8;}
    if(bootStage==8){Touch_DiscardPending();lastInput=millis();dirty=true;}
    return;
  }
  timerTick(now);
  sensor(now);
  static uint32_t lastBase=0;
  if(baseRead(p.base)){lastBase=now;dirty=true;}
  if(p.link.online && !p.link.service && !p.waiting && p.overlay==4 && now-lastBase>=15000){lastBase=now;baseRequest();}
  if(radioSnapshot(p.radio)){
    p.plot=p.radio.count>0;p.selected=0;
    if(p.page==6)p.part=0;
    dirty=true;
  }
  if (linkSnapshot(p.link)) {
    dirty = true;
    gRuntime.wifiConnected = p.link.online;
    if (p.link.service) p.waiting = false;
  }
  if (p.waiting && now - waitAt > 30000) {
    requestService(false);
    p.waiting = false;
    notice("TIMEOUT");
  }
  if (p.confirm && now - confirmAt > 3500) {
    p.confirm = false;
    dirty = true;
  }
  Control c;
  if (nextCommand(c)) command(c);
  RemoteRequest req{};
  const bool received = commRemote(req);
  const uint8_t remote = received ? req.command : 0;
  uint8_t result = remote ? 1 : 0;
  if (remote && !p.waiting && !p.link.service && !p.confirm) {
    Touch_DiscardPending();
    bool applied = true;
    if (remote <= 7) {
      deskbotUiSwitchScreen(DeskScreen(remote - 1));
    } else if (remote <= 10) {
      deskbotUiSwitchScreen(DeskScreen::BRIDGE);
      if (remote == 8) warp();
      else lcarsSetAlert(remote == 9 ? AlertState::RED_ALERT : AlertState::NORMAL);
      reportState(gRuntime);
    } else {
      applied = remote == 17 || deskbotApplyRemote(remote);
      if (!applied) {
        notice("NVS ERROR");
      } else {
        if (remote == 17 || (remote >= 37 && remote <= 39)) p.overlay = 3;
        if (remote == 11 || remote == 12) buzzerSetEnabled(gConfig.soundEnabled);
        updateLight();
        lastInput = millis();
        dirty = true;
      }
    }
    result = applied ? 0 : 2;
    if (applied) Serial.printf("REMOTE47 cmd=%u page=%u overlay=%u\n",
                               unsigned(remote), unsigned(p.page), unsigned(p.overlay));
  }
  if (received) {
    const uint8_t flags = (gConfig.soundEnabled ? 1 : 0) | (gConfig.nightDim ? 2 : 0) |
                          (gConfig.autoReturnCore ? 4 : 0);
    commReply(req, {result, uint8_t(p.page), uint8_t(p.overlay), gConfig.brightness,
                    flags, gConfig.theme, gConfig.deskMode});
  }
  touch(now);
  // Screen switches timestamp lastInput inside touch(). Never subtract a newer
  // timestamp from the older loop start: even 1 ms looks like 49 days idle.
  now = millis();
  if (now - lastClock >= 1000) {
    lastClock = now;
    time_t epoch = time(nullptr);
    p.clock = epoch > 1577836800;
    if (p.clock){localtime_r(&epoch, &p.local);p.moon=moonPhase(epoch);}
    updateLight();
    p.lcdErrors=errors;
    p.touchErrors=Touch_GetDiagnostics().errors;
    p.uptimeSeconds=uint32_t(esp_timer_get_time()/1000000ULL);
    reportState(gRuntime);
    dirty = true;
  }
  if (gConfig.autoReturnCore && p.overlay!=3 && (p.page != 0 || p.overlay) && now - lastInput > 55000 &&
      !(p.page == 3 && gRuntime.timerRunning && !p.overlay) && !p.link.service && !p.waiting)
    { Touch_DiscardPending(); deskbotUiSwitchScreen(DeskScreen::BRIDGE); }
  if (dirty || (p.overlay==3 && gConfig.deskMode!=0 && now-lastDraw>=100) || (!p.overlay && p.page==6 && p.plot && p.radio.ble && now-lastDraw>=100) || !p.overlay && ((p.page == 0 && p.mode == 0) || (p.page == 1 && !p.hold)) &&
                   now - lastDraw >= 33) {
    dirty = false;
    lastDraw = now;
    auto* back = (uint16_t*)buffers[1 - front];
    renderPanel(back, p, now);
    if (LCD_addWindow(0, 0, 479, 479, (uint8_t*)back)) {
      front = 1 - front;
      frames++;
    } else {
      errors++;
      LCD_Resync();
      dirty = true;
    }
  }
  if (now - lastReport >= 5000) {
    lastReport = now;
    auto t = Touch_GetDiagnostics();
    auto app = esp_app_get_description();
    Serial.printf(
        "LCARS47 R4 %02x%02x%02x%02x ms=%lu frames=%lu lcdErr=%lu touch=%lu "
        "ioErr=%lu imu=%d rtc=%d wifi=%d weather=%d heap=%u stack=%u boot=%u netStack=%u audioStack=%u touchStack=%u air=%d sun=%d\n",
        app->app_elf_sha256[0], app->app_elf_sha256[1], app->app_elf_sha256[2],
        app->app_elf_sha256[3], (unsigned long)now, (unsigned long)frames,
        (unsigned long)errors, (unsigned long)t.samples,
        (unsigned long)t.errors, p.fresh, gRuntime.rtcReady, p.link.online,
        p.link.weather.valid, ESP.getFreeHeap(),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)),
        pageMask + (timerCheck ? 1048576 : 0), netStack(), audioStack(), touchStack(),p.link.weather.humidity>=0 && p.link.weather.wind>=0 && p.link.weather.hasFeels && p.link.weather.rain>=0,p.link.weather.sunDate[0]!=0);
  }
}