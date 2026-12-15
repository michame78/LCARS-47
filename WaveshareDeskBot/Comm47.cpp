#include "Comm47.h"
#include "CommState.h"
#include <Preferences.h>
#include <WiFi.h>
#include <esp_gatts_api.h>
#include <esp_gatt_common_api.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <mqtt_client.h>
#include <sys/time.h>
namespace {
struct Profile { uint8_t key[16]; uint8_t broker[4]; } profile{};
struct Frame {uint8_t raw[44];uint8_t via;};
QueueHandle_t inbox,updates,remoteQueue,replyQueue,readCache;
struct ReplyEvent { RemoteRequest request; DeviceSnapshot snapshot; };
struct SealedReply { uint8_t raw[44]; };
// Only the network task owns profile and performs crypto. GATT reads a copy.
void sealReply(const ReplyEvent& event) {
  uint8_t aad[16], body[16];
  packReply(event.request, event.snapshot, aad, body);
  SealedReply reply{};
  esp_fill_random(reply.raw, 12);
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  bool ok = !mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, profile.key, 128) &&
    !mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, 16, reply.raw, 12,
                              aad, 16, body, reply.raw+12, 16, reply.raw+28);
  mbedtls_gcm_free(&g);
  if (ok && readCache) xQueueOverwrite(readCache, &reply);
}
CommState state;
uint16_t serviceHandle,writeHandle;
char topic[40],uri[48];
esp_mqtt_client_handle_t client;
// UUIDs in BLE wire order; advertising includes service UUID and short name.
uint8_t advert[]={2,1,6,17,7,0x47,0,0,0,0,0,0,0x80,0,0x40,0x47,0x17,1,0,0xca,0x47,8,9,'L','C','A','R','S','4','7'};
void advertise(){
  static esp_ble_adv_params_t params{};
  params.adv_int_min=160;params.adv_int_max=240;
  params.adv_type=ADV_TYPE_IND;params.own_addr_type=BLE_ADDR_TYPE_PUBLIC;
  params.channel_map=ADV_CHNL_ALL;params.adv_filter_policy=ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY;
  esp_ble_gap_start_advertising(&params);
}
bool enqueue(const void* data,int n,uint8_t via){
  if(n!=44 || !inbox)return false;
  Frame f;memcpy(f.raw,data,44);f.via=via;
  return xQueueSend(inbox,&f,0)==pdTRUE;
}
esp_bt_uuid_t uuid(uint8_t kind){
  esp_bt_uuid_t id{};id.len=ESP_UUID_LEN_128;
  memcpy(id.uuid.uuid128,advert+5,16);id.uuid.uuid128[12]=kind;return id;
}
void gatt(esp_gatts_cb_event_t e,esp_gatt_if_t iface,esp_ble_gatts_cb_param_t* p){
  if(e==ESP_GATTS_REG_EVT && p->reg.status==ESP_GATT_OK){
    esp_gatt_srvc_id_t s{};s.is_primary=true;s.id.uuid=uuid(1);
    esp_ble_gatts_create_service(iface,&s,4);
  }else if(e==ESP_GATTS_CREATE_EVT && p->create.status==ESP_GATT_OK){
    serviceHandle=p->create.service_handle;
    auto id=uuid(2);
    esp_ble_gatts_add_char(serviceHandle,&id,ESP_GATT_PERM_WRITE|ESP_GATT_PERM_READ,ESP_GATT_CHAR_PROP_BIT_WRITE|ESP_GATT_CHAR_PROP_BIT_READ,nullptr,nullptr);
  }else if(e==ESP_GATTS_ADD_CHAR_EVT && p->add_char.status==ESP_GATT_OK){
    writeHandle=p->add_char.attr_handle;esp_ble_gatts_start_service(serviceHandle);
  }else if(e==ESP_GATTS_START_EVT && p->start.status==ESP_GATT_OK){
    esp_ble_gap_set_device_name("LCARS47");esp_ble_gap_config_adv_data_raw(advert,sizeof(advert));
  }else if(e==ESP_GATTS_DISCONNECT_EVT)advertise();
  else if(e==ESP_GATTS_READ_EVT){
    const auto& q=p->read;
    esp_gatt_rsp_t rsp{};
    rsp.attr_value.handle=q.handle;
    rsp.attr_value.offset=q.offset;
    SealedReply reply{};
    esp_gatt_status_t status=ESP_GATT_OK;
    if(q.handle!=writeHandle) status=ESP_GATT_INVALID_HANDLE;
    else if(q.offset>sizeof reply.raw) status=ESP_GATT_INVALID_OFFSET;
    else if(readCache && xQueuePeek(readCache,&reply,0)==pdTRUE){
      rsp.attr_value.len=sizeof reply.raw-q.offset;
      memcpy(rsp.attr_value.value,reply.raw+q.offset,rsp.attr_value.len);
    }
    esp_ble_gatts_send_response(iface,q.conn_id,q.trans_id,status,&rsp);
  }else if(e==ESP_GATTS_WRITE_EVT){
    auto& w=p->write;
    bool ok=w.handle==writeHandle && !w.is_prep && !w.offset && enqueue(w.value,w.len,1);
    if(w.need_rsp)esp_ble_gatts_send_response(iface,w.conn_id,w.trans_id,ok?ESP_GATT_OK:ESP_GATT_ERROR,nullptr);
  }
}
void mqtt(void*,esp_event_base_t,int32_t id,void* data){
  auto e=static_cast<esp_mqtt_event_handle_t>(data);
  if(id==MQTT_EVENT_CONNECTED)esp_mqtt_client_subscribe(e->client,topic,0);
  if(id==MQTT_EVENT_DATA && !e->retain && !e->current_data_offset && e->total_data_len==44 &&
     e->topic && e->topic_len==strlen(topic) && !memcmp(e->topic,topic,e->topic_len))enqueue(e->data,e->data_len,2);
}
bool acceptFrame(const Frame& f){
  uint8_t msg[16];mbedtls_gcm_context g;mbedtls_gcm_init(&g);
  bool valid=!mbedtls_gcm_setkey(&g,MBEDTLS_CIPHER_ID_AES,profile.key,128) &&
    !mbedtls_gcm_auth_decrypt(&g,16,f.raw,12,nullptr,0,f.raw+28,16,f.raw+12,msg);
  mbedtls_gcm_free(&g);if(!valid)return false;
  uint64_t stamp=0;for(int i=0;i<8;i++)stamp=stamp*256+msg[i];
  timeval tv;gettimeofday(&tv,nullptr);
  const uint64_t wall=uint64_t(tv.tv_sec)*1000+tv.tv_usec/1000;
  RemoteRequest event{};
  event.stamp=stamp;
  event.at=millis();
  memcpy(event.nonce,f.raw,12);
  if(msg[8]==0xf8){
    // Do not accept a captured pre-reboot command during the freshness window.
    if(!remoteQueue || esp_timer_get_time()<11000000)return false;
    const uint8_t cmd=state.remote(stamp,msg+8,wall,f.via);
    if(cmd){
      event.command=cmd;
      xQueueSend(remoteQueue,&event,0);
    }
    return false; // never refresh notification expiry or trigger a burst
  }
  if(!state.apply(stamp,msg+8,wall,millis(),f.via))return false;
  if(f.via==1 && remoteQueue)xQueueSend(remoteQueue,&event,0);
  return true;
}
bool privateIP(IPAddress a){return a[0]==10 || (a[0]==192&&a[1]==168) || (a[0]==172&&a[1]>=16&&a[1]<=31);}
}
void commGap(esp_gap_ble_cb_event_t e){if(e==ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT)advertise();}
bool commRead(CommState& out){return updates && xQueueReceive(updates,&out,0)==pdTRUE;}
void commStart(WebServer& s,bool (*gate)()){
  // Created before loop reads the queue by commInit on the setup core.
  s.on("/comm",HTTP_POST,[&s,gate](){
    s.sendHeader("Cache-Control","no-store");
    if(!gate())return s.send(403,"text/plain","STOP");
    const String arg=s.arg("plain");Profile next{};
    bool off=arg=="off";
    if(!off){
      if(!arg.startsWith("pair:"))return s.send(400,"text/plain","FORMAT");
      if(arg.length()>5){IPAddress ip;if(!ip.fromString(arg.substring(5))||!privateIP(ip))return s.send(400,"text/plain","Pouzij lokalni IPv4");
        for(int i=0;i<4;i++)next.broker[i]=ip[i];}
      esp_fill_random(next.key,16);
    }
    Preferences n;
    if(!n.begin("lcars4",false)||n.putBytes("comm",&next,sizeof next)!=sizeof next)return s.send(500,"text/plain","NVS ERROR");
    n.end();char key[33]={};for(int i=0;i<16;i++)sprintf(key+2*i,"%02x",next.key[i]);
    s.send(200,"text/plain",off?"OFF":key);delay(1200);ESP.restart();
  });
  Preferences n;if(!n.begin("lcars4",true))return;
  bool ok=n.getBytesLength("comm")==sizeof profile && n.getBytes("comm",&profile,sizeof profile)==sizeof profile;n.end();
  uint8_t zero[16]={};if(!ok||!memcmp(profile.key,zero,16)||!updates||!inbox)return;
  state.enabled=true;xQueueOverwrite(updates,&state);
  uint8_t hash[32];if(profile.broker[0] && !mbedtls_sha256(profile.key,16,hash,0)){
    snprintf(topic,sizeof topic,"lcars47/%02x%02x%02x%02x/phone",hash[0],hash[1],hash[2],hash[3]);
    snprintf(uri,sizeof uri,"mqtt://%s:1883",IPAddress(profile.broker).toString().c_str());
  }
  if(radioStart() && esp_ble_gatts_register_callback(gatt)==ESP_OK){
    esp_ble_gatt_set_local_mtu(128);esp_ble_gatts_app_register(47);
  }
}
bool commRemote(RemoteRequest& req){
  return remoteQueue && xQueueReceive(remoteQueue,&req,0)==pdTRUE && millis()-req.at<=750;
}
void commReply(const RemoteRequest& req, DeviceSnapshot snapshot){
  ReplyEvent event{req,snapshot};
  if(replyQueue)xQueueSend(replyQueue,&event,0);
}
void commInit(){
  remoteQueue=xQueueCreate(4,sizeof(RemoteRequest));
  replyQueue=xQueueCreate(4,sizeof(ReplyEvent));
  readCache=xQueueCreate(1,sizeof(SealedReply));
  updates=xQueueCreate(1,sizeof(CommState));
  inbox=xQueueCreate(8,sizeof(Frame));
}
void commPoll(bool online){
  if(!state.enabled)return;
  ReplyEvent reply{};
  for(int i=0; replyQueue && i<4 && xQueueReceive(replyQueue,&reply,0)==pdTRUE; ++i)sealReply(reply);
  static uint32_t retry=0;
  if(online && uri[0] && !client && (!retry || millis()-retry>30000)){
    retry=millis();esp_mqtt_client_config_t cfg{};cfg.broker.address.uri=uri;
    cfg.network.timeout_ms=3000;cfg.buffer.size=512;
    client=esp_mqtt_client_init(&cfg);
    if(client && (esp_mqtt_client_register_event(client,MQTT_EVENT_ANY,mqtt,nullptr)!=ESP_OK || esp_mqtt_client_start(client)!=ESP_OK)){
      esp_mqtt_client_destroy(client);client=nullptr;
    }
  }else if(!online && client){esp_mqtt_client_destroy(client);client=nullptr;}
  Frame f;bool changed=state.expire(millis());
  for(int i=0;i<8 && xQueueReceive(inbox,&f,0)==pdTRUE;i++)changed|=acceptFrame(f);
  if(changed)xQueueOverwrite(updates,&state);
}