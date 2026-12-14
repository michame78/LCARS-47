#include "WaveshareDeskBot/CommState.h"
#include <assert.h>
#include <stdio.h>
int main(){CommState c;uint8_t v[8]={2,1};uint64_t t=1800000000000ULL;
assert(!c.apply(t,v,0,1,1));assert(!c.apply(t-90000,v,t,1,1));assert(!c.apply(t+90000,v,t,1,1));
assert(c.apply(t,v,t,0xfffffff0,1)&&c.sum()==3&&c.pick(0)==0&&c.pick(1)==1);
assert(!c.apply(t,v,t,20,2)&&c.via==1);assert(!c.expire(100));
assert(c.apply(t+1,v,t,110,2)&&c.via==2&&c.burst==0xfffffff0);v[1]=100;assert(!c.apply(t+2,v,t,111,1));
v[1]=v[0]=0;assert(c.apply(t+2,v,t,111,1)&&!c.sum());assert(c.expire(100000)&&!c.via);assert(!c.apply(t+1,v,t,1,1));puts("COMM: freshness, duplicate, switch, invalid, clear, wrap OK");}
