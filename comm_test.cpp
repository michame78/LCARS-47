#include "WaveshareDeskBot/CommState.h"
#include <assert.h>
#include <stdio.h>
int main(){CommState c;uint8_t v[8]={2,1};uint64_t t=1800000000000ULL;
assert(!c.apply(t,v,0,1,1));assert(!c.apply(t-90000,v,t,1,1));assert(!c.apply(t+90000,v,t,1,1));
assert(c.apply(t,v,t,0xfffffff0,1)&&c.sum()==3&&c.pick(0)==0&&c.pick(1)==1);
assert(!c.apply(t,v,t,20,2)&&c.via==1);assert(!c.expire(100));
assert(c.apply(t+1,v,t,110,2)&&c.via==2&&c.burst==0xfffffff0);v[1]=100;assert(!c.apply(t+2,v,t,111,1));
v[1]=v[0]=0;assert(c.apply(t+2,v,t,111,1)&&!c.sum());assert(c.expire(100000)&&!c.via);assert(!c.apply(t+1,v,t,1,1));uint8_t cmd[8]={0xf8,0x47,1,1};
for(int i=1;i<=10;i++){
 cmd[3]=i;uint64_t when=t+100+i;
 assert(!c.remote(when,cmd,t,2));
 assert(c.remote(when,cmd,t,1)==i);
 assert(!c.remote(when,cmd,t,1));
 assert(!c.apply(when,v,t,999,1));
 assert(!c.via&&!c.sum());
}
cmd[3]=11;assert(!c.remote(t+120,cmd,t,1));cmd[3]=0;assert(!c.remote(t+120,cmd,t,1));
cmd[3]=2;cmd[7]=1;assert(!c.remote(t+120,cmd,t,1));cmd[7]=0;
assert(!c.remote(t+120,cmd,t+12000,1));assert(!c.remote(t+30000,cmd,t,1));
assert(c.apply(t+200,v,t,1000,1));assert(!c.remote(t+150,cmd,t,1));
assert(c.remote(t+201,cmd,t,1)==2 && c.received==1000 && c.via==1);
puts("BLE: all 10 commands, malformed, expiry, replay, MQTT exclusion, counter isolation OK");
puts("COMM: freshness, duplicate, switch, invalid, clear, wrap OK");}