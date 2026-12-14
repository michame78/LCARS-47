#include "DeskBotWeb.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_random.h>
#include <esp_sntp.h>

#include <atomic>

#include "RtcPcf85063.h"
#include "WeatherCA.h"
#include "Ota47.h"
#include "Comm47.h"
namespace {
QueueHandle_t links, requests, commands, snapshots;
DeskBotConfig net;
TaskHandle_t networkTask=nullptr;
LinkState linkState;
WebServer server(80);
std::atomic<bool> synced{false};
uint32_t opened, retryAt;
std::atomic<unsigned> lastReason{0};
void publish() { xQueueOverwrite(links, &linkState); }
const char* description(int c) {
  if (c == 0) return "JASNO";
  if (c < 3) return "POLOJASNO";
  if (c == 3) return "ZATAZENO";
  if (c == 45 || c == 48) return "MLHA";
  if (c >= 95) return "BOURKA";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "SNIH";
  if (c >= 80) return "PREHANKY";
  return c >= 61 ? "DEST" : "MRHOLENI";
}
bool weather() {
  WiFiClientSecure tls;
  tls.setCACert(weatherCA);
  tls.setHandshakeTimeout(5);
  HTTPClient http;
  http.setConnectTimeout(4200);
  http.setTimeout(5000);
  http.useHTTP10(true);
  char url[420];
  int size=snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/"
           "forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,"
           "weather_code,relative_humidity_2m,wind_speed_10m,apparent_temperature&"
           "hourly=temperature_2m,precipitation_probability&forecast_hours=8&"
           "daily=sunrise,sunset&forecast_days=1&timezone=auto",
           net.lat, net.lon);
  if(size<0 || size>=int(sizeof(url)))return false;
  if (!http.begin(tls, url) || http.GET() != 200 || http.getSize() > 8192)
    return false;
  JsonDocument doc;
  if (deserializeJson(doc, http.getStream())) return false;
  auto current = doc["current"].as<JsonObject>();
  if (!current["temperature_2m"].is<float>() ||
      !current["weather_code"].is<int>())
    return false;
  WeatherInfo w;
  w.tempC = current["temperature_2m"].as<float>();
  w.weatherCode = current["weather_code"].as<int>();
  if (!isfinite(w.tempC) || fabs(w.tempC) > 100 || w.weatherCode < 0 ||
      w.weatherCode > 99)
    return false;
  auto temps = doc["hourly"]["temperature_2m"].as<JsonArray>();
  if (temps[2].is<float>() && temps[6].is<float>()) {
    w.predicted = true;
    w.outlook[0] = temps[2];
    w.outlook[1] = temps[6];
  }
  auto percent=[](JsonVariantConst val)->int{
    if(!val.is<int>())return -1;
    int n=val.as<int>();return n>=0 && n<=100?n:-1;
  };
  w.humidity=percent(current["relative_humidity_2m"]);
  w.rain=percent(doc["hourly"]["precipitation_probability"][1]);
  if(current["wind_speed_10m"].is<float>()){
    float speed=current["wind_speed_10m"];
    if(isfinite(speed)&&speed>=0&&speed<500)w.wind=speed;
  }
  if(current["apparent_temperature"].is<float>()){
    w.feels=current["apparent_temperature"];
    w.hasFeels=isfinite(w.feels)&&fabsf(w.feels)<=120;
  }
  const char* rise=doc["daily"]["sunrise"][0] | "";
  const char* set=doc["daily"]["sunset"][0] | "";
  w.sunrise=astroMinute(rise);w.sunset=astroMinute(set);
  if(w.sunrise>=0 && w.sunset>=0 && !strncmp(rise,set,10)){
    memcpy(w.sunDate,rise,10);
  }
  strlcpy(w.descAscii, description(w.weatherCode), sizeof(w.descAscii));
  toAsciiSafe(net.city, w.cityAscii, sizeof(w.cityAscii));
  w.valid = true;
  w.updatedAtMs = millis();
  linkState.weather = w;
  publish();
  return true;
}
const char page[] PROGMEM =
    R"WEB(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width, initial-scale=1"><title>LCARS 47</title>
<style>body{background:black;color:#fc9;font:18px Arial;max-width:510px;margin:6vh auto;padding:14px}button,input{padding:13px;border:0;border-radius:22px;margin:5px;font:inherit;max-width:85%}button{background:#f90}input{background:#ddd}h2{color:#c9c}#info{white-space:pre-wrap}</style>
<h2>LCARS 47 / SERVIS</h2>Dočasná místní síť • po 5 minutách se vypne.<p id=info></p><button onclick="send('warp')">WARP +</button><button onclick="send('alert')">ALERT</button><button onclick="send('normal')">NORM</button><p><input id=bodyText placeholder="Text zprávy nebo úkolu"><button onclick="send('message')">Zpráva</button><button onclick="send('add')">Přidat úkol</button></p><div id=tasks></div><p id=result></p><details><summary>COMM / Android</summary><p>Nový klíč zruší předchozí párování. Zkopíruj ho do aplikace. Po restartu ho nelze znovu zobrazit. MQTT je volitelný, bez hesla na portu 1883, jen pro důvěryhodnou domácí síť.</p><input id=broker placeholder="Volitelná místní IPv4 MQTT"><button onclick="pairPhone(false)">Spárovat / změnit klíč</button><button onclick="pairPhone(true)">Vypnout COMM</button><p id=pairOut style="overflow-wrap:anywhere;user-select:all"></p></details><details><summary>Aktualizace firmwaru (podepsaný .ota47)</summary><p>Jen balíček podepsaný offline. Po úspěchu se zařízení restartuje. Nevypínej ho.</p><input id=otaFile type=file accept=.ota47><button id=otaBtn onclick=ota()>Nahrát a ověřit</button><p id=otaOut role=status aria-live=polite></p></details><details><summary>Nastavení sítě a počasí</summary><p>Pro změnu Wi-Fi zadej název i heslo. Pro zachování sítě nech obě pole prázdná.</p><input id=ssid placeholder=SSID maxlength=32><input id=pass type=password autocomplete=new-password placeholder=Heslo><p>Počasí je volitelné. Vyplň město i obě souřadnice, nebo nech všechna tři pole prázdná.</p><input id=city placeholder=Město><input id=lat inputmode=decimal placeholder="Šířka"><input id=lon inputmode=decimal placeholder="Délka"><button id=save onclick="send('config')">Uložit a restartovat</button><p id=feedback role=status aria-live=polite></p></details>
<script>const el=id=>document.getElementById(id);async function refresh(){try{const r=await fetch('/status',{cache:'no-store'});if(!r.ok)throw 0;const j=await r.json();el('info').textContent='WARP '+j.warp+' / '+j.city;el('tasks').replaceChildren();j.tasks.forEach((t,i)=>{let b=document.createElement('button');b.textContent=(t.done?'✓ ':'○ ')+t.text;b.onclick=()=>send('toggle',i);let x=document.createElement('button');x.textContent='Smazat';x.onclick=()=>{if(confirm(t.text))send('del',i)};el('tasks').append(b,x,document.createElement('br'))})}catch{el('info').textContent='Spojení přerušeno'}}let restarting=false;
function report(text){
  const out=el('feedback');out.textContent=text;
  out.scrollIntoView({block:'nearest'});
}
async function send(op,value=0){
  const config=op==='config', save=el('save');
  if(save.disabled)return;
  let obj={op};
  if(config){
    const ssid=el('ssid').value,pass=el('pass').value;
    const bytes=s=>new TextEncoder().encode(s).length;
    if(ssid||pass){
      if(!ssid||bytes(ssid)>32)return report('Zadej název Wi-Fi (1–32 bajtů).');
      if(bytes(pass)<8||bytes(pass)>63)return report('Zadej heslo Wi-Fi (8–63 bajtů).');
      Object.assign(obj,{ssid,pass});
    }
    const city=el('city').value.trim(),coord=id=>el(id).value.trim().replace(',','.');
    const lat=coord('lat'),lon=coord('lon');
    if(city||lat||lon){
      if(!city||!lat||!lon)return report('Doplň město a obě souřadnice, nebo pro samotnou Wi-Fi všechna tři pole smaž.');
      if(bytes(city)>31)return report('Zkrať název města na 31 bajtů.');
      if(![lat,lon].every(n=>Number.isFinite(Number(n)))||Math.abs(lat)>90||Math.abs(lon)>180)
        return report('Šířka musí být od −90 do 90 a délka od −180 do 180.');
      Object.assign(obj,{city,lat:Number(lat),lon:Number(lon)});
    }
    if(!ssid&&!city)return report('Vyplň Wi-Fi nebo polohu. Bez změny není třeba restartovat.');
    save.disabled=true;report('Ukládám…');
  }else Object.assign(obj,{value,body:el('bodyText').value.trim()});
  const show=config?report:text=>{el('result').textContent=text};
  const ctrl=new AbortController(),timeout=setTimeout(()=>ctrl.abort(),8000);
  try{
    const r=await fetch('/command',{method:'POST',signal:ctrl.signal,headers:{'Content-Type':'application/json','X-LCARS':'47'},body:JSON.stringify(obj)});
    const text=await r.text();
    if(r.status===403)return show('Přístup odmítnut. Otevři znovu SETUP a připoj se k LCARS-Setup.');
    if(!r.ok)return show('Změna nepotvrzena: '+text);
    if(config){
      if(r.status!==200||text!=='Ulozeno, restart')throw Error();
      restarting=true;clearInterval(poll);el('pass').value='';
      show('Uloženo. Zařízení se restartuje a LCARS-Setup se odpojí.');
    }else{show(text);setTimeout(refresh,400)}
  }catch{show('Nelze potvrdit změnu. Zkontroluj displej. Pokud neproběhl restart, obnov SETUP a připoj se k LCARS-Setup (platí 5 minut).')}
  finally{clearTimeout(timeout);if(config&&!restarting)save.disabled=false}
}
refresh();const poll=setInterval(refresh,4500);
async function pairPhone(off){
 if(!confirm('Zrušit starý klíč a restartovat displej?'))return;
 const out=el('pairOut');out.textContent='Ukládám…';
 try{
  const r=await fetch('/comm',{method:'POST',headers:{'X-LCARS':'47','Content-Type':'text/plain'},body:off?'off':'pair:'+el('broker').value.trim(),signal:AbortSignal.timeout(10000)});
  const s=await r.text();if(!r.ok){out.textContent=s;return}
  clearInterval(poll);out.textContent=s;setTimeout(()=>out.textContent='',180000);
 }catch{out.textContent='Nepotvrzeno. Otevři znovu SETUP a vytvoř nový klíč.'}
}
async function ota(){
  const f=el('otaFile').files[0],out=el('otaOut'),b=el('otaBtn');
  if(b.disabled)return;
  if(!f)return out.textContent='Vyber soubor .ota47.';
  if(f.size<192||f.size>3145920)return out.textContent='Neplatná velikost souboru.';
  b.disabled=true;clearInterval(poll);out.textContent='Nahrávám a ověřuji…';
  const fd=new FormData();fd.append('fw',f,'fw.ota47');
  try{
    const r=await fetch('/ota',{method:'POST',headers:{'X-LCARS':'47'},body:fd});
    const text=await r.text();
    if(r.ok){out.textContent='Hotovo ('+text+'). Zařízení se restartuje.';return}
    out.textContent='Odmítnuto: '+text;
  }catch{out.textContent='Nelze potvrdit výsledek. Zkontroluj displej a obnov SETUP.'}
  b.disabled=false;
}
</script>)WEB";
bool allowed() {
  return linkState.service && millis() - opened < 300000 &&
         server.hostHeader() == "192.168.4.1";
}
void response(int code, const char* text) {
  if (server.method() == HTTP_POST) Serial.printf("LCARS POST status=%d\n", code);
  server.send(code, "text/plain; charset=utf-8", text);
}
void routes() {
  const char* headers[] = {"X-LCARS"};
  server.collectHeaders(headers, 1);
  // Signed-update upload. Same gate as /command (open service AP, 5 min, host,
  // X-LCARS). Without OtaPublic.h the route answers 501 NO_KEY and writes nothing.
  ota47Attach(server, [] { return allowed() && !uxQueueMessagesWaiting(requests) && server.header("X-LCARS") == "47"; });
  server.on("/", HTTP_GET, [] {
    if (!allowed()) return response(403, "STOP");
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("X-Frame-Options", "DENY");
    server.send_P(200, "text/html; charset=utf-8", page);
  });
  server.on("/status", HTTP_GET, [] {
    if (!allowed()) return response(403, "STOP");
    DeskBotRuntime r;
    if (!xQueuePeek(snapshots, &r, 0)) return response(503, "BUSY");
    JsonDocument doc;
    doc["city"] = net.city;
    doc["warp"] = r.warpFactor;
    auto arr = doc["tasks"].to<JsonArray>();
    for (int i = 0; i < r.todoCount; i++) {
      auto obj = arr.add<JsonObject>();
      obj["text"] = r.todos[i].text;
      obj["done"] = r.todos[i].done;
    }
    String out;
    serializeJson(doc, out);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", out);
  });
  server.on("/command", HTTP_POST, [] {
    if (!allowed() || server.header("X-LCARS") != "47")
      return response(403, "STOP");
    String data = server.arg("plain");
    JsonDocument j;
    if (data.length() > 900 || deserializeJson(j, data))
      return response(400, "JSON");
    String op = j["op"] | "";
    if (op == "config") {
      DeskBotConfig c = net;
      if (j["ssid"].is<const char*>() || j["pass"].is<const char*>()) {
        const char* ss = j["ssid"] | "";
        const char* pw = j["pass"] | "";
        if (!validWifi(ss,pw))
          return response(400, "SSID 1-32 / heslo 8-63 B");
        strlcpy(c.wifiSsid, ss, sizeof(c.wifiSsid));
        strlcpy(c.wifiPass, pw, sizeof(c.wifiPass));
      }
      if (j["city"].is<const char*>()) {
        if(j["lat"].isNull() || j["lon"].isNull())return response(400,"Zadej mesto i souradnice");
        const char* city = j["city"];
        if (strlen(city) > 31 || !strlen(city)) return response(400, "Mesto");
        strlcpy(c.city, city, sizeof(c.city));
      }
      if (!j["lat"].isNull() || !j["lon"].isNull()) {
        if (!j["lat"].is<float>() || !j["lon"].is<float>())
          return response(400, "Zadej obe souradnice");
        if(!j["city"].is<const char*>())return response(400,"Zadej mesto");
        c.lat = j["lat"];
        c.lon = j["lon"];
        if (!validLocation(c.lat,c.lon))
          return response(400, "Rozsah");
      }
      if (!saveNetwork(c)) return response(500, "NVS ERROR");
      response(200, "Ulozeno, restart");
      delay(600);
      ESP.restart();
      return;
    }
    Control cmd;
    const char* body = j["body"] | "";
    int idx = j["value"] | -1;
    if (op == "message" || op == "add") {
      if (!strlen(body) || strlen(body) > (op == "add" ? 47 : 219))
        return response(400, "Delka textu");
      strlcpy(cmd.body, body, sizeof(cmd.body));
    } else if (op == "toggle" || op == "del") {
      if (idx < 0 || idx >= 4) return response(400, "Index");
      cmd.value = idx;
    } else if (op != "warp" && op != "normal" && op != "alert")
      return response(400, "Akce");
    strlcpy(cmd.op, op.c_str(), sizeof(cmd.op));
    if (!xQueueSend(commands, &cmd, 0)) return response(503, "BUSY");
    response(202, "Prijato do fronty, zkontroluj stav.");
  });
}
void station() {
  if (linkState.service) {
    server.stop();
    WiFi.softAPdisconnect(true);
  }
  linkState.service = false;
  memset(linkState.code, 0, sizeof(linkState.code));
  linkState.online = false;
  linkState.ip[0] = 0;
  publish();
  WiFi.mode(WIFI_STA);
  // Only the Core 0 task retries. The driver would otherwise already be connecting.
  WiFi.setAutoReconnect(false);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  retryAt = millis();
  lastReason.store(0);
  WiFi.setSleep(false);
  WiFi.setHostname("lcars");
  if (net.wifiSsid[0] && strlen(net.wifiPass) >= 8)
    WiFi.begin(net.wifiSsid, net.wifiPass);
}
void openAP() {
  if (linkState.service) return;
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, false);
  if (!WiFi.mode(WIFI_AP)) {
    station();
    return;
  }
  uint8_t bytes[12];
  esp_fill_random(bytes, sizeof(bytes));
  for (int i = 0; i < 12; i++)
    linkState.code[i] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[bytes[i] & 31];
  if (!WiFi.softAP("LCARS-Setup", linkState.code, 1, false, 1)) {
    station();
    return;
  }
  opened = millis();
  linkState.online = false;
  linkState.service = true;
  strlcpy(linkState.ip, "192.168.4.1", sizeof(linkState.ip));
  server.begin();
  publish();
}
void run(void*) {
  WiFi.persistent(false);
  routes();
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info){
    lastReason.store(info.wifi_sta_disconnected.reason);
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  station();
  commStart(server,[]{return allowed() && !uxQueueMessagesWaiting(requests) && server.header("X-LCARS")=="47";});
  sntp_set_time_sync_notification_cb([](struct timeval*) { synced = true; });
  uint32_t last = 0, rtcTry = 0, period = 0;
  bool pending = false;
  for (;;) {
    bool want;
    if (xQueueReceive(requests, &want, 0)) {
      if (want)
        openAP();
      else if (linkState.service)
        station();
    }
    commPoll(!linkState.service && WiFi.status()==WL_CONNECTED);
    radioPoll(linkState.service);
    uint32_t t = millis();
    if (linkState.service) {
      if (t - opened >= 300000)
        station();
      else {
        server.handleClient();
        ota47ResetRequest(); // multipart parsing is synchronous, including failed requests
      }
    } else {
      bool ok = WiFi.status() == WL_CONNECTED && uint32_t(WiFi.localIP()) != 0;
      if (ok != linkState.online) {
        linkState.online = ok;
        linkState.ip[0] = 0;
        if (ok) {
          WiFi.localIP().toString().toCharArray(linkState.ip,
                                                sizeof(linkState.ip));
          configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org",
                       "time.google.com");
          period = 0;
        }
        publish();
      }
      if (!ok && net.wifiSsid[0] && strlen(net.wifiPass) >= 8 &&
          t - retryAt > 30000 && lastReason.load() != 0) {
        retryAt = t;
        Serial.printf("LCARS link: status=%u reason=%u\n", unsigned(WiFi.status()),lastReason.exchange(0));
        if (!WiFi.reconnect()) lastReason.store(1);
      }
      if (synced.exchange(false)) {
        pending = true;
        rtcTry = t - 10001;
      }
      if (pending && t - rtcTry > 10000) {
        rtcTry = t;
        tm ti{};
        if (getLocalTime(&ti, 5) && rtcWriteTime(ti)) pending = false;
      }
      if (ok && time(nullptr) > 1700000000 && t - last >= period) {
        last = t;
        period = weather() ? 900000 : 120000;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
}  // namespace
void deskbotNetStart() {
  commInit();
  radioInit();
  net = gConfig;
  links = xQueueCreate(1, sizeof(LinkState));
  requests = xQueueCreate(1, sizeof(bool));
  commands = xQueueCreate(5, sizeof(Control));
  snapshots = xQueueCreate(1, sizeof(DeskBotRuntime));
  if (links && requests && commands && snapshots)
    xTaskCreatePinnedToCore(run, "lcars-net", 16384, nullptr, 1, &networkTask, 0);
}
void requestService(bool open) {
  if (requests) xQueueOverwrite(requests, &open);
}
bool linkSnapshot(LinkState& s) { return links && xQueueReceive(links, &s, 0); }
bool nextCommand(Control& c) {
  return commands && xQueueReceive(commands, &c, 0);
}
void reportState(const DeskBotRuntime& r) {
  if (snapshots) xQueueOverwrite(snapshots, &r);
}
unsigned netStack(){return networkTask?unsigned(uxTaskGetStackHighWaterMark(networkTask)):0;}