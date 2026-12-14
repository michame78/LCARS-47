#include "DeskBotWeb.h"
#include <WiFi.h>
#include "Comm47.h"
#include <esp32-hal-bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <atomic>
namespace {
QueueHandle_t jobs, results;
SemaphoreHandle_t done;
RadioList found;
std::atomic<bool> listening{false};
bool initialized=false, fault=false;
void record(const uint8_t* addr, const char* raw, int db, int quality){
  uint64_t id=0;
  memcpy(&id,addr,6);
  char name[26];
  toAsciiSafe(raw,name,sizeof(name));
  for(char* t=name;*t;t++) if(*t<32||*t==127)*t=' ';
  if(!name[0])strcpy(name,found.ble?"UNNAMED":"HIDDEN");
  found.add(name,db,id,quality);
}
void gap(esp_gap_ble_cb_event_t event,esp_ble_gap_cb_param_t* p){
  commGap(event);
  if(!listening.load()) return;
  if(event==ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT){
    if(p->scan_param_cmpl.status==ESP_BT_STATUS_SUCCESS && esp_ble_gap_start_scanning(5)==ESP_OK)return;
  }else if(event==ESP_GAP_BLE_SCAN_START_COMPLETE_EVT){
    if(p->scan_start_cmpl.status==ESP_BT_STATUS_SUCCESS)return;
  }else if(event==ESP_GAP_BLE_SCAN_RESULT_EVT){
    auto& r=p->scan_rst;
    if(r.search_evt==ESP_GAP_SEARCH_INQ_RES_EVT){
      char buf[32]={};
      int quality=bleName(r.ble_adv,r.adv_data_len,r.scan_rsp_len,buf);
      record(r.bda,buf,r.rssi,quality);return;
    }
    if(r.search_evt!=ESP_GAP_SEARCH_INQ_CMPL_EVT)return;
    listening=false;xSemaphoreGive(done);return;
  }else return;
  found.failed=true;listening=false;xSemaphoreGive(done);
}
bool startRadio(){
  if(fault)return false;
  if(!initialized){
    if(!btStart() || esp_bluedroid_init()!=ESP_OK || esp_bluedroid_enable()!=ESP_OK ||
       esp_ble_gap_register_callback(gap)!=ESP_OK){fault=true;return false;}
    initialized=true;
  }
  return true;
}
bool bleScan(){
  if(!startRadio())return false;
  static esp_ble_scan_params_t params{};
  params.scan_type=BLE_SCAN_TYPE_ACTIVE;
  params.scan_interval=0x80;params.scan_window=0x40;
  params.scan_duplicate=BLE_SCAN_DUPLICATE_DISABLE;
  listening=true;
  if(esp_ble_gap_set_scan_params(&params)!=ESP_OK){listening=false;return false;}
  if(xSemaphoreTake(done,pdMS_TO_TICKS(8500))==pdTRUE)return !found.failed;
  listening=false;fault=true;esp_ble_gap_stop_scanning();return false;
}
}
bool radioStart(){return startRadio();}
void radioInit(){
  jobs=xQueueCreate(1,sizeof(bool));results=xQueueCreate(1,sizeof(RadioList));done=xSemaphoreCreateBinary();
}
bool requestRadio(bool ble){return jobs&&results&&done&&xQueueSend(jobs,&ble,0)==pdTRUE;}
bool radioSnapshot(RadioList& out){return results&&xQueueReceive(results,&out,0)==pdTRUE;}
void radioPoll(bool service){
  bool ble;
  if(!jobs||!xQueueReceive(jobs,&ble,0))return;
  RadioList out;
  out.ble=ble;out.ready=true;
  if(service || (ble&&fault))out.failed=true;
  else if(ble){
    found=out;
    if(bleScan())out=found;else out.failed=true;
  }else{
    int n=WiFi.scanNetworks(false,true,true,180);
    out.failed=n<0;
    for(int i=0;i<n&&i<255;i++){
      out.channels.note(WiFi.channel(i));
      auto addr=WiFi.BSSID(i);if(!addr)continue;
      char name[26];toAsciiSafe(WiFi.SSID(i).c_str(),name,sizeof(name));
      for(char* t=name;*t;t++)if(*t<32||*t==127)*t=' ';
      uint64_t id=0;memcpy(&id,addr,6);
      out.add(name[0]?name:"HIDDEN",WiFi.RSSI(i),id);
    }
    WiFi.scanDelete();
  }
  for(auto& row:out.rows)row.id=0;
  Serial.printf("LCARS scan mode=%d count=%d error=%d\n",ble,out.count,out.failed);
  xQueueOverwrite(results,&out);
}