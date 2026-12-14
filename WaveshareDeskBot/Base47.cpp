#include "DeskBotWeb.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
namespace {
QueueHandle_t reports=nullptr;
TaskHandle_t worker=nullptr;
// Read only the dashboard's public summary. No credentials or commands.
bool loadBase(Base47& b){
  auto ip=WiFi.localIP();
  if(WiFi.status()!=WL_CONNECTED || ip[0]!=192 || ip[1]!=168 || ip[2]!=1)return false;
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(1400);http.setTimeout(1800);http.useHTTP10(true);
  if(!http.begin(client,"http://192.168.1.250:3322/data/status.json") || http.GET()!=200)return false;
  int n=http.getSize();if(n<=0||n>65536)return false;
  JsonDocument filter,doc;
  filter["timestamp"]=true;filter["ha"]["online"]=true;filter["ha"]["stale"]=true;
  for(const char* key:{"cpu_pct","ram_pct","cpu_temp","containers_running"})filter["system"][key]=true;
  if(deserializeJson(doc,http.getStream(),DeserializationOption::Filter(filter)))return false;
  if(!doc["timestamp"].is<int64_t>())return false;
  int64_t stamp=doc["timestamp"];
  if(!freshBase(time(nullptr),stamp))return false;
  auto sys=doc["system"].as<JsonObject>();
  auto metric=[&](const char* key,int lo,int hi,int fallback){
    if(!sys[key].is<float>())return fallback;
    float val=sys[key];return isfinite(val)&&val>=lo&&val<=hi?int(roundf(val)):fallback;
  };
  b.cpu=metric("cpu_pct",0,100,-1);b.ram=metric("ram_pct",0,100,-1);
  b.temp=metric("cpu_temp",-40,150,-100);b.containers=metric("containers_running",0,9999,-1);
  if(doc["ha"]["online"].is<bool>() && doc["ha"]["stale"].is<bool>() && !doc["ha"]["stale"].as<bool>())
    b.ha=doc["ha"]["online"].as<bool>()?1:0;
  if(b.cpu<0 || b.ram<0)return false;
  b.stamp=stamp;b.received=millis();return true;
}
void runBase(void*){
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    Base47 b;
    if(!loadBase(b))b=Base47{};
    xQueueOverwrite(reports,&b);
    Serial.printf("LCARS base valid=%d stack=%u\n",b.stamp!=0,unsigned(uxTaskGetStackHighWaterMark(nullptr)));
  }
}
}
void baseStart(){
  reports=xQueueCreate(1,sizeof(Base47));
  if(reports)xTaskCreatePinnedToCore(runBase,"lcars-hp",8192,nullptr,1,&worker,0);
}
void baseRequest(){if(worker)xTaskNotifyGive(worker);}
bool baseRead(Base47& b){return reports && xQueueReceive(reports,&b,0)==pdTRUE;}
