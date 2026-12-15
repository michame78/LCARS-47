#include "WaveshareDeskBot/CommState.h"
#include <assert.h>
#include <stdio.h>
#include "WaveshareDeskBot/RemoteSettings.h"
static void settingsTest(){
 struct { bool soundEnabled=true,nightDim=false,autoReturnCore=true; uint8_t brightness=88,theme=0,deskMode=0,appColor[8]={}; } cfg;
 int writes=0;
 auto save=[&](const char*,uint8_t){writes++;return true;};
 auto fail=[](const char*,uint8_t){return false;};
 assert(!remoteSetting(cfg,20,fail)&&cfg.brightness==88);
 assert(!remoteSetting(cfg,12,fail)&&cfg.soundEnabled);
 for(int i=20;i<=29;i++)assert(remoteSetting(cfg,i,save)&&cfg.brightness==(i-19)*10);
 assert(remoteSetting(cfg,29,save)&&writes==10);
 for(int i=30;i<=36;i++)assert(remoteSetting(cfg,i,save)&&cfg.theme==i-30);
 for(int i=37;i<=39;i++)assert(remoteSetting(cfg,i,save)&&cfg.deskMode==i-37);
 assert(remoteSetting(cfg,12,save)&&!cfg.soundEnabled);
 assert(remoteSetting(cfg,11,save)&&cfg.soundEnabled);
 assert(remoteSetting(cfg,13,save)&&cfg.nightDim);
 assert(remoteSetting(cfg,14,save)&&!cfg.nightDim);
 assert(remoteSetting(cfg,16,save)&&!cfg.autoReturnCore);
 assert(remoteSetting(cfg,15,save)&&cfg.autoReturnCore);
 assert(writes==24);
 for(int i=0;i<256;i++)if(i<11||(i>=17&&i<=19)||(i>39&&i<64)||i>127)assert(!remoteSetting(cfg,i,save));
 assert(writes==24);
 for(int slot=0;slot<8;slot++){
   for(int pick=1;pick<=8;pick++){
     int cmd=64+8*slot+pick%8;
     assert(!remoteSetting(cfg,cmd,fail)&&cfg.appColor[slot]==pick-1);
     auto store=[&](const char* key,uint8_t v){
       assert(!strncmp(key,"led",3)&&key[3]=='0'+slot&&!key[4]&&v==pick%8);writes++;return true;
     };
     assert(remoteSetting(cfg,cmd,store)&&cfg.appColor[slot]==pick%8);
     assert(remoteSetting(cfg,cmd,fail));
   }
 }
 assert(writes==88);
}
static void replyTest(){
 RemoteRequest req{};
 req.stamp=0x0102030405060708ULL; req.command=39;
 for(int i=0;i<12;i++)req.nonce[i]=i+1;
 uint8_t aad[16],body[16];
 const uint8_t expected[]={1,2,3,4,5,6,7,8,39,2,6,3,88,5,6,2};
 const uint8_t binding[]={'R','8','3','!',1,2,3,4,5,6,7,8,9,10,11,12};
 DeviceSnapshot snap{2,6,3,88,5,6,2};
 packReply(req,snap,aad,body);
 assert(!memcmp(body,expected,16)&&!memcmp(aad,binding,16));
 req.command=0;snap.result=0;req.nonce[0]++;
 packReply(req,snap,aad,body);
 assert(!body[8]&&!body[9]&&memcmp(aad,binding,16));
 puts("R83: command and snapshot binding OK");
}
int main(){replyTest();settingsTest();CommState c;uint8_t v[8]={2,1};uint64_t t=1800000000000ULL;
assert(!c.apply(t,v,0,1,1));assert(!c.apply(t-90000,v,t,1,1));assert(!c.apply(t+90000,v,t,1,1));
assert(c.apply(t,v,t,0xfffffff0,1)&&c.sum()==3&&c.pick(0)==0&&c.pick(1)==1);
assert(!c.apply(t,v,t,20,2)&&c.via==1);assert(!c.expire(100));
assert(c.apply(t+1,v,t,110,2)&&c.via==2&&c.burst==0xfffffff0);v[1]=100;assert(!c.apply(t+2,v,t,111,1));
v[1]=v[0]=0;assert(c.apply(t+2,v,t,111,1)&&!c.sum());assert(c.expire(100000)&&!c.via);assert(!c.apply(t+1,v,t,1,1));uint8_t cmd[8]={0xf8,0x47,1,1};
for(int i=1;i<=127;i++){
 if(i==18||i==19||(i>39&&i<64))continue;
 cmd[3]=i;uint64_t when=t+100+i;
 assert(!c.remote(when,cmd,t,2));
 assert(c.remote(when,cmd,t,1)==i);
 assert(!c.remote(when,cmd,t,1));
 assert(!c.apply(when,v,t,999,1));
 assert(!c.via&&!c.sum());
}
for(int bad=0;bad<=255;bad++){
 if((bad>=1&&bad<=17)||(bad>=20&&bad<=39)||(bad>=64&&bad<=127))continue;
 cmd[3]=bad;assert(!c.remote(t+250,cmd,t,1));
}
cmd[3]=2;cmd[7]=1;assert(!c.remote(t+250,cmd,t,1));cmd[7]=0;
assert(!c.remote(t+250,cmd,t+12000,1));assert(!c.remote(t+30000,cmd,t,1));
assert(c.apply(t+300,v,t,1000,1));assert(!c.remote(t+250,cmd,t,1));
assert(c.remote(t+301,cmd,t,1)==2 && c.received==1000 && c.via==1);
puts("BLE: 37 controls and 64 color commands, malformed, expiry, replay, MQTT exclusion, counter isolation OK");
puts("COMM: freshness, duplicate, switch, invalid, clear, wrap OK");}