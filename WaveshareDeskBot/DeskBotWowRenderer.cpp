#include "Raster.h"
namespace {
uint16_t A,L,B,C,P;
constexpr uint16_t R=LCARS_RED;
struct Palette47 {const char* title;uint16_t amber,lilac,blue,cyan,peach;};
constexpr Palette47 palettes[]={
 {"CLASSIC",LCARS_AMBER,LCARS_LILAC,LCARS_BLUE,LCARS_CYAN,LCARS_PEACH},
 {"VOYAGER",0x8dbf,0xcd1f,0xa43f,0x77ff,0xff38},
 {"DEEP SPACE",0xfca0,0xe40c,0xf5c6,0xff10,0xff58},
 {"TACTICAL",0x87ed,0x6655,0xaed0,0x4ff8,0xdff6},
 {"CRIMSON",0xfac8,0xfbd1,0xf50b,0xfdb6,0xfedb},
 {"NIGHT",0xeb20,0xcc47,0xb38a,0xe4c3,0xfd8a},
 {"ICE BLUE",0x6e9f,0x96ff,0x64bf,0x8fff,0xe7ff}
};
uint16_t* f;
const lv_font_t* fonts[] = {&lv_font_montserrat_16, &lv_font_montserrat_20,
                            &lv_font_montserrat_24, &lv_font_montserrat_28,
                            &lv_font_montserrat_32, &lv_font_montserrat_36,
                            &lv_font_montserrat_48};
// Rasterize LVGL's anti-aliased glyphs into the same back buffer on every page.
void label(int x, int y, const char* s, int size, uint16_t color,
           int width = 310, int scale = 1) {
  int len = 0;
  const lv_font_t* font;
  do {
    font = fonts[size];
    len = 0;
    for (const char* t = s; *t; t++)
      len += lv_font_get_glyph_width(font, *t, t[1]) * scale;
    if (len <= width) break;
    if (scale > 1) {
      scale = 1;
      continue;
    }
    if (size == 0) break;
    size--;
  } while (true);
  int pos = x - min(len, width) / 2;
  for (const char* t = s; *t; t++) {
    lv_font_glyph_dsc_t g{};
    if (!lv_font_get_glyph_dsc(font, &g, *t, t[1])) continue;
    if (pos + g.adv_w * scale > x + width / 2 + 1) break;
    const uint8_t* bits = lv_font_get_glyph_bitmap(font, *t);
    int top =
        y +
        (font->line_height / 2 - font->base_line - g.box_h - g.ofs_y) * scale;
    if (bits && g.bpp == 4)
      for (int j = 0; j < g.box_h; j++)
        for (int k = 0; k < g.box_w; k++) {
          int z = j * g.box_w + k;
          int a = ((bits[z / 2] >> ((z & 1) ? 0 : 4)) & 15) * 17;
          if (!a) continue;
          for (int dy = 0; dy < scale; dy++)
            for (int dx = 0; dx < scale; dx++) {
              int xx = pos + (g.ofs_x + k) * scale + dx,
                  yy = top + j * scale + dy;
              if (unsigned(xx) < 480 && unsigned(yy) < 480) {
                uint16_t& pixel = f[yy * 480 + xx];
                pixel = blend565(pixel, color, a);
              }
            }
        }
    pos += g.adv_w * scale;
  }
}
void arc(float r, float a, float b, uint16_t c, int thickness = 12) {
  drawArcSolid(f, 240, 240, r, a * PI_F / 180, b * PI_F / 180, thickness, c);
}
void key(int x, int y, int w, int h, const char* s, uint16_t c) {
  fillRoundRect(f, x, y, w, h, h / 2, c);
  label(x + w / 2, y + h / 2, s, 2, 0, w - 14);
}
void pair(const char* left, const char* right) {
  key(99, 312, 136, 72, left, L);
  key(245, 312, 136, 72, right, A);
}
void lines(const char* a, const char* b, const char* c) {
  label(240, 150, a, 1, L, 242);
  label(240, 207, b, 5, P, 306, 2);
  label(240, 270, c, 1, C, 310);
}
void textPage(const char* body, int page) {
  char ascii[224];
  toAsciiSafe(body, ascii, sizeof(ascii));
  int n = strlen(ascii);
  for (int k = 0; k < 4; k++) {
    int i = page * 60 + k * 15;
    if (i >= n) break;
    char line[16] = {};
    memcpy(line, ascii + i, min(15, n - i));
    label(240, 181 + k * 31, line, 2, P, 307);
  }
}
}  // namespace
void renderStartup(uint16_t* fb,int stage,unsigned checks){
  f=fb;memset(f,0,480*480*2);
  arc(224,-175,-60,LCARS_AMBER);arc(224,-54,42,LCARS_LILAC);arc(224,49,178,LCARS_BLUE);
  label(240,110,"LCARS 47",5,LCARS_AMBER);
  label(240,161,"SYSTEM START",1,LCARS_LILAC);
  const char* names[]={"DISPLAY / UI","OPS TIMER","IMU","RTC"};
  for(int j=0;j<4;j++){
    const int y=208+36*j;
    bool ok=checks&(1u<<j);
    label(194,y,names[j],1,LCARS_PEACH,180);
    label(340,y,j>stage?"--":ok?"OK":"ERR",1,j>stage?LCARS_BLUE:ok?LCARS_CYAN:R,70);
  }
  for(int i=0;i<8;i++)fillRoundRect(f,121+30*i,364,26,13,6,i<=stage?LCARS_AMBER:0x2965);
}
void renderPanel(uint16_t* fb, const Panel& p, uint32_t now) {
  const auto& palette=palettes[theme47(gConfig.theme)];
  A=palette.amber;L=palette.lilac;B=palette.blue;C=palette.cyan;P=palette.peach;
  f = fb;
  memset(f, 0, 480 * 480 * 2);
  // AppSlot order: WhatsApp, Outlook, Teams, Gmail, Messenger, Telegram, Phone, Calendar.
  static constexpr uint16_t inks[]={0x27ea,0x459f,0xab9f,0xfd20,0xfbb7,0x07ff,0xfa08,0xffe0};
  uint16_t colors47[8];
  for (uint8_t i=0; i<8; ++i) colors47[i]=inks[gConfig.appColor[i] & 7];
  const char* apps47[]={"WHATSAPP","OUTLOOK","TEAMS","GMAIL","MESSENGER","TELEGRAM","PHONE","CALENDAR"};
  const auto& comm=p.comm;
  int app=comm.pick(now/2400);
  if(p.overlay==6){
    arc(225,-172,-65,A);arc(225,-60,46,L);arc(225,51,183,B);
    label(240,78,"COMM CENTER",3,A,290);
    label(240,114,!comm.enabled?"SETUP / ANDROID":!p.clock?"CHECK CLOCK":comm.via==1?"BLE / ACTIVE":comm.via==2?"MQTT / ACTIVE":"WAITING FOR PHONE",0,C,290);
    for(int i=0;i<8;i++){
      int x=i%2?327:153,y=163+(i/2)*53;
      char buf[28];snprintf(buf,sizeof buf,"%s  %u",apps47[i],unsigned(comm.counts[i]));
      fillRoundRect(f,x-81,y-21,162,42,19,comm.counts[i]?colors47[i]:0x18e4);
      label(x,y,buf,0,comm.counts[i]?0:P,150);
    }
    key(165,361,150,51,"BACK",L);return;
  }
  if(p.overlay==3){
    const bool dim=p.clock && gConfig.nightDim && (p.local.tm_hour>=22 || p.local.tm_hour<6);
    const auto primary=dim?LCARS_AMBER:P,secondary=dim?scale565(LCARS_AMBER,150):L;
    if(gConfig.deskMode && !dim){
      for(int i=0;i<80;i++){
        float phase=((now/4+i*137u)%1200)/1200.f;
        float a=i*2.399963f,r=30+phase*178;
        int x=240+int(cosf(a)*r),y=240+int(sinf(a)*r);
        if(x>94 && x<386 && y>65 && y<409)continue;
        if(gConfig.deskMode==1)fillCircle(f,x,y,i%3==0?1:0,scale565(P,80+int(170*phase)));
        else drawThickLineSolid(f,x,y,x+int(cosf(a)*phase*9),y+int(sinf(a)*phase*9),0,scale565(i%3?B:C,100+int(150*phase)));
      }
    }
    auto& w=p.link.weather;
    const bool fresh=p.link.online && w.valid && now-w.updatedAtMs<1800000;
    char line[64]="--:--";
    for(int i=0;i<60;i++){
      bool passed=p.clock && i<=p.local.tm_sec;
      arc(221,i*6-90,i*6-85.8f,passed?(dim?LCARS_AMBER:C):0x2925,i%5?5:13);
    }
    if(!p.impact && gRuntime.alertState!=AlertState::RED_ALERT)for(int i=0;i<8;i++)if(comm.counts[i])arc(234,-90+i*45,-51+i*45,dim?scale565(colors47[i],95):colors47[i],6);
    label(240,87,dim?"NIGHT WATCH":"STARFLEET / 47",1,secondary,240);
    if(p.clock)strftime(line,sizeof(line),"%H:%M",&p.local);
    label(240,192,line,6,primary,362,2);
    if(p.clock)strftime(line,sizeof(line),"%d . %m . %Y",&p.local);
    else strcpy(line,"NO TIME");
    label(240,267,line,2,secondary,295);
    if(fresh)snprintf(line,sizeof(line),"%.1f C  /  %s",w.tempC,w.descAscii);
    else strcpy(line,p.link.online?"WEATHER --":"OFFLINE");
    label(240,320,line,2,primary,326);
    auto& state=gRuntime;
    if(p.impact || state.alertState==AlertState::RED_ALERT)strcpy(line,"RED ALERT");
    else if(state.timerRunning)snprintf(line,sizeof(line),"OPS  %02u:%02u",unsigned(state.timerRemainingSec/60),unsigned(state.timerRemainingSec%60));
    else if(!state.timerRemainingSec)strcpy(line,"OPS COMPLETE");
    else strcpy(line,state.messageUnread?"NEW LOG":"TAP / BACK");
    label(240,386,line,1,secondary,242);
    return;
  }
  if(!p.overlay && p.page==6 && p.plot && p.radio.count){
    const auto& scan=p.radio;
    char text[64];
    arc(225,-172,-68,A);arc(225,-62,40,L);arc(225,48,180,B);
    if(scan.ble){
      label(240,63,"BLE / RADAR",2,A,238);
      for(int radius=39;radius<=110;radius+=35)
        drawArcSolid(f,240,205,radius,0,2*PI_F,1,0x2350);
      drawThickLineSolid(f,129,205,351,205,0,0x2350);
      drawThickLineSolid(f,240,94,240,316,0,0x2350);
      float angle=(now%4800)*2*PI_F/4800;
      for(int j=0;j<10;j++){
        float a=angle-j*0.035f;
        drawThickLineSolid(f,240,205,240+int(108*cosf(a)),205+int(108*sinf(a)),0,scale565(C,220-j*20));
      }
      label(84,202,"RSSI",0,L,66);label(396,202,"SNAP",0,L,66);
      for(int i=0;i<scan.count;i++){
        auto pt=signalPoint(i,scan.rows[i].db);
        if(i==p.selected)drawArcSolid(f,pt.x,pt.y,11,0,2*PI_F,2,P);
        fillCircle(f,pt.x,pt.y,6,i==p.selected?A:C);
      }
      auto& row=scan.rows[p.selected];
      label(240,333,row.name,1,P,307);
      snprintf(text,sizeof(text),"%d / %d    %d dBm",p.selected+1,scan.count,row.db);
      label(240,359,text,0,L,250);
    }else{
      label(240,66,"WI-FI / 2.4 GHz",2,A,244);
      const auto& ch=scan.channels;
      snprintf(text,sizeof(text),"%u AP / CHANNELS",ch.total);
      label(240,110,text,1,L,260);
      for(int j=0;j<4;j++)drawHLine(f,72,407,262-j*38,0x2129);
      for(int i=0;i<14;i++){
        int x=84+24*i;
        int height=ch.peak?int(120*ch.hits[i]/ch.peak):0;
        uint16_t color=i==p.selected?A:(i==0||i==5||i==10?C:B);
        if(height)fillRoundRect(f,x-8,262-height,16,height,6,color);
        snprintf(text,sizeof(text),"%d",i+1);label(x,284,text,0,color,24);
      }
      snprintf(text,sizeof(text),"CH %02d   /   %u AP",p.selected+1,ch.hits[p.selected]);
      label(240,327,text,2,P,285);
      label(240,356,"TAP CHANNEL",0,L,245);
    }
    key(153,376,174,52,"LIST",A);
    return;
  }
  if(p.overlay==1){
    const uint16_t colors[]={A,L,B,P,A,L,B,P};
    for(int i=0;i<8;i++){
      const auto& item=menuKeys[i];
      const auto color=i==p.page?C:colors[i];
      arc(226,-110+i*45,-70+i*45,color,i==p.page?14:7);
      key(item.x-51,item.y-32,102,64,item.title,color);
    }
    arc(81,8,171,L,7);arc(81,188,351,A,7);
    label(240,209,"LCARS 47",0,L,134);
    label(240,242,"MENU",3,P,136);
    label(240,275,"CLOSE",0,C,120);
    return;
  }
  if(p.overlay==2){
    arc(225,-172,-65,A);arc(225,-60,46,L);arc(225,51,183,B);
    label(240,87,"ENGINEERING",3,A,290);
    char line[52];
    snprintf(line,sizeof(line),"HEAP FREE   %u KB",unsigned(ESP.getFreeHeap()/1024));
    label(240,144,line,1,P,320);
    snprintf(line,sizeof(line),"PSRAM FREE   %u KB",unsigned(ESP.getFreePsram()/1024));
    label(240,188,line,1,L,330);
    snprintf(line,sizeof(line),"LCD ERR  %u   /   TOUCH  %u",unsigned(p.lcdErrors),unsigned(p.touchErrors));
    label(240,232,line,1,p.lcdErrors||p.touchErrors?R:C,340);
    snprintf(line,sizeof(line),"WI-FI %s   /   RTC %s",p.link.online?"ON":"OFF",gRuntime.rtcReady?"OK":"--");
    label(240,276,line,1,B,330);
    unsigned t=p.uptimeSeconds;
    snprintf(line,sizeof(line),"UP  %02u:%02u:%02u",t/3600,t/60%60,t%60);
    key(137,298,206,45,"COMM",C);
    key(99,355,136,57,"MENU",A);
    key(245,355,136,57,"BASE",L);
    return;
  }
  if(p.overlay==4){
    const auto& b=p.base;
    bool live=p.link.online && freshBase(time(nullptr),b.stamp) && now-b.received<45000;
    arc(225,-173,-65,A);arc(225,-60,45,L);arc(225,50,180,B);
    label(240,87,"STARBASE / HP",3,A,290);
    char line[52];
    if(live){
      snprintf(line,sizeof(line),"CPU %d%%    RAM %d%%",b.cpu,b.ram);label(240,145,line,2,P);
      for(int i=0;i<2;i++){
        int pct=i?b.ram:b.cpu;
        fillRoundRect(f,101,176+i*22,278,12,6,0x2965);
        fillRoundRect(f,101,176+i*22,278*pct/100,12,6,pct>=90?R:i?L:C);
      }
      char temp[14]="--",containers[14]="--";
      if(b.temp!=-100)snprintf(temp,sizeof(temp),"%d C",b.temp);
      if(b.containers>=0)snprintf(containers,sizeof(containers),"%d",b.containers);
      snprintf(line,sizeof(line),"%s / DOCKER %s",temp,containers);label(240,249,line,1,P);
      label(240,282,b.ha<0?"HA --":b.ha?"HA ONLINE":"HA OFFLINE",1,b.ha==0?R:C);
    }else{
      label(240,170,"LOCAL NETWORK",1,L);
      label(240,222,p.link.online?"NO DATA":"OFFLINE",3,P);
      label(240,266,"TAP REFRESH",0,B);
    }
    pair("BACK","REFRESH");
    return;
  }
  if(p.overlay==5){
    arc(224,-174,-30,A);arc(224,-23,76,B);arc(224,83,180,L);
    label(240,87,"DISPLAY",3,A);
    key(99,129,282,64,palette.title,L);
    const char* modes[]={"DESK / CLOCK","DESK / STARS","DESK / WARP"};
    key(99,224,282,64,modes[gConfig.deskMode%3],C);
    key(164,333,152,60,"BACK",A);
    return;
  }
  auto& r = gRuntime;
  auto& w = p.link.weather;
  bool good = p.link.online && w.valid && now - w.updatedAtMs < 1800000;
  bool red = p.impact || r.alertState == AlertState::RED_ALERT,
       yellow = r.alertState == AlertState::YELLOW_ALERT;
  uint16_t theme = red ? R : yellow ? LCARS_YELLOW : A;
  arc(226, -176, -131, theme);
  arc(226, -129, -113, L);
  arc(226, -111, -54, theme);
  arc(226, -52, -23, P);
  arc(226, -21, 9, B);
  arc(226, 11, 48, theme);
  arc(226, 50, 68, L);
  arc(226, 112, 144, B);
  arc(226, 146, 178, P);
  for (int j = 0; j < 7; j++)
    arc(226, 107 - j * 6, 111 - j * 6, j == p.page ? P : 0x62ee,
        j == p.page ? 14 : 7);
  for (int side = 0; side < 2; side++) {
    int x = side ? 412 : 68;
    uint16_t col = side ? L : theme;
    fillRoundRect(f, x - 8, 148, 16, 49, 6, col);
    fillRoundRect(f, side ? 346 : 94, 116, 40, 16, 5, col);
    drawArcSolid(f, side ? 386 : 94, 150, 26, (side ? 1.5f : 1) * PI_F,
                 (side ? 2 : 1.5f) * PI_F, 15, col);
    fillRoundRect(f, x - 8, 204, 16, 50, 3, side ? theme : B);
    fillRoundRect(f, x - 8, 262, 16, 24, 3, side ? P : L);
  }
  char txt[86], timeText[16] = "--:--", timer[16], footer[54] = "NCC-1701";
  if (p.clock) strftime(timeText, sizeof(timeText), "%H:%M", &p.local);
  snprintf(timer, sizeof(timer), "%02u:%02u",
           unsigned(r.timerRemainingSec / 60),
           unsigned(r.timerRemainingSec % 60));
  snprintf(txt, sizeof(txt), "LCARS 47   /   0%d : 07", p.page + 1);
  label(240, 52, txt, 0, B, 188);
  const char* titles[] = {"BRIDGE CORE", "TRICORDER",    "ASTROMETRICS",
                          "OPS CYCLE",   "COMPUTER LOG", "SYSTEM", "SUBSPACE SCAN"};
  label(240, 88,
        p.page == 0 && red      ? "RED ALERT"
        : p.page == 0 && yellow ? "YELLOW ALERT"
                                : titles[p.page],
        4, theme, 292);
  if (p.page == 0) {
    if (p.mode == 0) {
      fillRoundRect(f, 185, 115, 110, 184, 32, 0x08a4);
      const bool incoming=app>=0 && !red && !yellow;
      const bool quiet=gConfig.nightDim && p.clock && (p.local.tm_hour>=22 || p.local.tm_hour<6);
      float period=now-comm.burst<5000 && !quiet ? 1000.f : 3200.f;
      int intensity=quiet?115:185+int(66*sinf((now%uint32_t(period))*2*PI_F/period));
      uint16_t plasma=red?R:yellow?A:incoming?scale565(colors47[app],intensity):C;
      int phase = (now / (310 - 24 * r.warpFactor)) % 5;
      for (int j = 0; j < 15; j++) {
        int dist = abs(7 - j), k = (dist + phase) % 5;
        fillRoundRect(f, 200 + dist * 2, 128 + 11 * j, 80 - dist * 4, 7, 3,
                      scale565(plasma, 245 - k * 41));
      }
      fillRoundRect(f, 187, 193, 106, 29, 14, plasma);
      fillRoundRect(f, 196, 202, 88, 11, 5, 0xffff);
      label(131, 171, "WARP", 1, L, 95);
      snprintf(txt, sizeof(txt), "%u", r.warpFactor);
      label(131, 222, txt, 4, A, 90, 2);
      if(incoming){
        label(350,171,"COMM",1,L,95);
        snprintf(txt,sizeof txt,"%d",comm.sum());label(350,216,txt,4,colors47[app],100);
        label(350,256,comm.via==1?"BLE":"MQTT",0,B,88);
      }else{
      label(350, 171, "LINK", 1, L, 90);
      label(350, 215, p.link.online ? "OK" : "OFF", 4, p.link.online ? P : R,
            96);
      label(350, 256, "WI-FI", 0, B, 88);
      }
    } else if (p.mode == 1) {
      if (good)
        snprintf(txt, sizeof(txt), "%.1f C / %s", w.tempC, w.descAscii);
      else
        strcpy(txt, "WEATHER --");
      lines("EARTH TIME", timeText, txt);
    } else {
      int n = 0;
      for (int j = 0; j < r.todoCount; j++) n += !r.todos[j].done;
      snprintf(txt, sizeof(txt), "%d OPEN DIRECTIVES", n);
      lines(r.timerRunning ? "OPS / ACTIVE" : "OPS / READY", timer, txt);
    }
    pair("SCAN", red ? "NORM" : "ALERT");
    if (good)
      snprintf(footer, sizeof(footer), "%s  /  %.1f C", timeText, w.tempC);
    else
      snprintf(footer, sizeof(footer), "%s  /  %s", timeText,
               p.link.online ? "LINK" : "OFFLINE");
  } else if (p.page == 1) {
    if (!p.fresh && !p.hold)
      lines("QMI8658", "--", "NO SAMPLE");
    else if(p.part==2){
      snprintf(txt,sizeof(txt),"%.3f G",p.motion.current);label(240,150,txt,3,P);
      snprintf(txt,sizeof(txt),"PEAK %.3f G",p.motion.peak);label(240,191,txt,1,A);
      if(p.motion.count>1)snprintf(txt,sizeof(txt),"AC RMS %.3f G",p.motion.rms());else strcpy(txt,"AC RMS --");
      label(240,230,txt,1,L);
      for(int i=0;i<p.motion.count;i++){
        float val=p.motion.samples[(p.motion.pos+64-p.motion.count+i)%64];
        int height=1+int(fminf(1.f,fabsf(val-1.f))*38);
        fillRoundRect(f,112+4*i,294-height,3,height,1,C);
      }
    }else if (p.part) {
      float right=tilt47(-p.imu.ay,p.imu.ax,p.imu.az)-p.zeroRight;
      float down=tilt47(p.imu.ax,p.imu.ay,p.imu.az)-p.zeroDown;
      snprintf(txt,sizeof(txt),"X %+.1f / Y %+.1f DEG",right,down);label(240,143,txt,0,P,258);
      drawArcSolid(f,240,220,59,0,2*PI_F,2,B);
      drawHLine(f,180,300,220,L);
      fillRoundRect(f,239,160,3,121,1,L);
      float scale=52.f/fmaxf(15.f,sqrtf(right*right+down*down));
      fillCircle(f,240+int(right*scale),220+int(down*scale),8,C);
    } else
      for (int j = 0; j < 3; j++) {
        int y = 155 + 56 * j;
        uint16_t c = j == 0 ? C : j == 1 ? A : L;
        label(106, y, j == 0 ? "X" : j == 1 ? "Y" : "G", 1, c, 42);
        if (p.peaks) {
          snprintf(txt, sizeof(txt), "%.2f %s", p.high[j],
                   j == 2 ? "DPS" : "G");
          label(245, y, txt, 2, c, 230);
        } else {
          drawHLine(f, 130, 374, y, 0x2187);
          int last = y;
          for (int k = 0; k < 96; k++) {
            int value =
                y -
                int(constrain(p.waves[j][(p.head + k) % 96], -1.f, 1.f) * 23);
            if (k)
              drawThickLineSolid(f, 130 + (k - 1) * 244 / 95, last,
                                 130 + k * 244 / 95, value, 1, c);
            last = value;
          }
        }
      }
    pair(p.hold ? "LIVE" : "HOLD", p.part    ? "TRACE"
                                   : p.peaks ? "TRACE"
                                             : "PEAK");
    strcpy(footer,p.hold?"HOLD":p.part==1?"TITLE / ZERO":p.part==2?"TITLE / RESET":"TAP / LEVEL");
  } else if (p.page == 2) {
    if (p.clock) arc(211, -90, -90 + p.local.tm_sec * 6, C, 3);
    if (!p.forecast) {
      if (good)
        snprintf(txt, sizeof(txt), "%.1f C / %s", w.tempC, w.descAscii);
      else
        strcpy(txt, w.valid ? "STALE" : "WEATHER --");
      lines("EARTH TIME", timeText, txt);
    } else if(p.forecast==3){
      label(240,142,"ATMOSPHERE",1,L,210);
      if(good && w.hasFeels)snprintf(txt,sizeof(txt),"FEELS %.1f C",w.feels);
      else strcpy(txt,"FEELS --");
      label(240,180,txt,2,P);
      if(good && w.wind>=0)snprintf(txt,sizeof(txt),"WIND %.1f km/h",w.wind);
      else strcpy(txt,"WIND --");
      label(240,218,txt,1,C);
      char humidity[8]="--",rain[8]="--";
      if(good && w.humidity>=0)snprintf(humidity,sizeof(humidity),"%d%%",w.humidity);
      if(good && w.rain>=0)snprintf(rain,sizeof(rain),"%d%%",w.rain);
      snprintf(txt,sizeof(txt),"RH %s / PRECIP +1H %s",humidity,rain);
      label(240,266,txt,1,L,300);
    } else if(p.forecast==4){
      bool sun=good && w.sunDate[0];
      label(240,143,sun?w.sunDate:"SOLAR / NO DATA",1,L,216);
      if(sun)snprintf(txt,sizeof(txt),"RISE   %02d:%02d",w.sunrise/60,w.sunrise%60);
      else strcpy(txt,"RISE   --:--");
      label(240,190,txt,3,A);
      if(sun)snprintf(txt,sizeof(txt),"SET    %02d:%02d",w.sunset/60,w.sunset%60);
      else strcpy(txt,"SET    --:--");
      label(240,237,txt,3,P);
      label(240,279,good?w.cityAscii:"LOCAL TIME",0,C,250);
    } else if(p.forecast==5){
      const char* phases[]={"NEW MOON","WAXING CRESCENT","FIRST QUARTER","WAXING GIBBOUS",
                            "FULL MOON","WANING GIBBOUS","LAST QUARTER","WANING CRESCENT"};
      label(240,137,"LUNAR / APPROX",0,L,200);
      if(p.clock){
        fillCircle(f,240,207,47,0x2965);
        float phase=cosf(p.moon*PI_F/4);
        for(int y=-46;y<=46;y++){
          int span=int(sqrtf(47*47-y*y));int limb=int(phase*span);
          if(p.moon && p.moon<=4)drawHLine(f,240+limb,240+span,207+y,P);
          else if(p.moon>4)drawHLine(f,240-span,240-limb,207+y,P);
        }
      }else label(240,207,"--",3,P);
      label(240,280,p.clock?phases[p.moon]:"NO TIME",1,C,286);
    } else {
      if (good && w.predicted)
        snprintf(txt, sizeof(txt), "%.1f C", w.outlook[p.forecast - 1]);
      else
        strcpy(txt, "--");
      lines(p.forecast == 1 ? "+ 2 H" : "+ 6 H", txt,
            good && w.predicted ? w.cityAscii : "NO DATA");
    }
    pair("NOW", "NEXT");
    if (p.clock)
      snprintf(
          footer, sizeof(footer), "SD %.1f",
          54000.0 + (p.local.tm_year - 100) * 1000.0 +
              (p.local.tm_yday + p.local.tm_hour / 24.0) * 1000.0 / 365.25);
  } else if (p.page == 3) {
    label(240, 151,
          r.timerRunning                           ? "RUNNING"
          : !r.timerRemainingSec                   ? "COMPLETE"
          : r.timerRemainingSec == r.timerTotalSec ? "STANDBY"
                                                   : "HOLD",
          1, L);
    label(240, 211, timer, 5, P, 300, 2);
    fillRoundRect(f, 110, 266, 260, 11, 5, 0x2966);
    fillRoundRect(f, 110, 266, r.timerRemainingSec * 260 / r.timerTotalSec, 11,
                  5, C);
    snprintf(txt, sizeof(txt), "%u MIN", unsigned(r.timerTotalSec / 60));
    pair(p.confirm                                                  ? "SURE?"
         : r.timerRunning || r.timerRemainingSec != r.timerTotalSec ? "RESET"
                                                                    : txt,
         r.timerRunning ? "HOLD" : "ENGAGE");
  } else if (p.page == 4) {
    if (!p.card) {
      char title[33];
      toAsciiSafe(r.messageTitle, title, sizeof(title));
      label(240, 142, title, 1, L, 220);
      textPage(r.messageBody, p.part);
      pair("NEXT", r.todoCount ? "TASKS" : "READ");
      snprintf(footer, sizeof(footer), "LOG / %d", p.part + 1);
    } else {
      auto& t = r.todos[p.card - 1];
      snprintf(txt, sizeof(txt), "TASK %d / %d", p.card, r.todoCount);
      label(240, 142, txt, 1, L, 215);
      textPage(t.text, 0);
      pair("NEXT", t.done ? "UNDO" : "DONE");
      strcpy(footer, t.done ? "COMPLETE" : "OPEN");
    }
  } else if(p.page==6){
    const auto& scan=p.radio;
    const char* band=scan.ble?"BLE":"WI-FI";
    if(!scan.count){
      label(240,159,scan.busy?band:"RADIO SCAN",2,L);
      label(240,212,scan.busy?"SCANNING":scan.failed?"RETRY":scan.ready?"NO SIGNAL":"SELECT BAND",3,P,276);
      label(240,267,scan.ready?band:"2.4 GHz / BLUETOOTH LE",1,C);
    }else{
      snprintf(txt,sizeof(txt),"%s   %d/%d   dBm",band,p.part+1,(scan.count+3)/4);
      label(240,135,txt,1,L,200);
      for(int i=0;i<4&&p.part*4+i<scan.count;i++){
        const auto& row=scan.rows[p.part*4+i];int y=166+i*35;
        label(193,y,row.name,1,P,204);
        snprintf(txt,sizeof(txt),"%d",row.db);label(328,y,txt,1,C,56);
        for(int j=0;j<4;j++) fillRoundRect(f,360+j*8,y+5-j*4,5,6+j*4,2,row.db>=-95+j*13?A:0x2965);
      }
    }
    pair("WI-FI","BLE");
    strcpy(footer,scan.count?(scan.ble?"TITLE / RADAR":"TITLE / GRAPH"):"LOCAL ONLY");
  } else {
    if (p.link.service) {
      label(240, 147, "LCARS-Setup", 2, L);
      label(240, 208, p.link.code, 4, P, 304);
      label(240, 266, "192.168.4.1", 2, C);
      pair("CLOSE", "CLOSE");
      strcpy(footer, "LOCAL / 5 MIN");
    } else if (p.diag) {
      label(240, 151, p.link.online ? p.link.ip : "OFFLINE", 2, L, 228);
      snprintf(txt, sizeof(txt), "IMU %s / RTC %s", p.fresh ? "OK" : "--",
               r.rtcReady ? "OK" : "--");
      label(240, 207, txt, 2, P);
      snprintf(txt, sizeof(txt), "PSRAM %u KB",
               unsigned(ESP.getFreePsram() / 1024));
      label(240, 260, txt, 1, C);
      pair("BACK", p.waiting ? "WAIT" : "SETUP");
      strcpy(footer, "LCARS R4");
    } else {
      key(137,127,206,45,"STYLE / DESK",L);
      key(143,263,194,41,gConfig.nightDim?"NIGHT ON":"NIGHT OFF",gConfig.nightDim?B:L);
      key(91, 184, 76, 76, "-", B);
      key(313, 184, 76, 76, "+", A);
      snprintf(txt, sizeof(txt), "%u%%", gConfig.brightness);
      label(240, 220, txt, 4, P, 132);
      pair(gConfig.soundEnabled ? "SND ON" : "SND OFF",
           gConfig.autoReturnCore ? "AUTO ON" : "AUTO OFF");
      strcpy(footer, "TAP / INFO");
    }
  }
  if(p.page==0 && app>=0 && !red && !yellow)snprintf(footer,sizeof footer,"%s / %u",apps47[app],unsigned(comm.counts[app]));
  if (r.timerRunning && p.page != 3)
    snprintf(footer, sizeof(footer), "OPS %s", timer);
  if (r.messageUnread && p.page != 4) strcpy(footer, "NEW LOG");
  if (p.notice[0] && now - p.noticeAt < 3000)
    strlcpy(footer, p.notice, sizeof(footer));
  if (p.impact) strcpy(footer, "HULL IMPACT!");
  label(240, 414, footer, 1, red ? R : P, 226);
}