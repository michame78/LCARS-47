#pragma once
#include <stdint.h>
#include <string.h>
struct CommState {
  uint64_t stamp=0;
  uint32_t received=0,burst=0;
  uint8_t counts[8]={},via=0;
  bool enabled=false;
  int sum()const {int n=0;for(auto c:counts)n+=c;return n;}
  int pick(unsigned step)const {
    int n=0;for(auto c:counts)n+=c!=0;
    if(!n)return -1;
    int k=step%n;for(int i=0;i<8;i++)if(counts[i] && !k--)return i;
    return -1;
  }
  // Reserved range outside the 0..99 counters. Only after GCM authentication.
  uint8_t remote(uint64_t ms,const uint8_t* v,uint64_t wall,uint8_t route){
    if(route!=1 || wall<1700000000000ULL || ms<=stamp || ms<wall-5000 || ms>wall+5000)return 0;
    if(v[0]!=0xf8 || v[1]!=0x47 || v[2]!=1 || v[3]<1 || (v[3]>17 && v[3]<20) || v[3]>39)return 0;
    if(v[4] || v[5] || v[6] || v[7])return 0;
    stamp=ms;
    return v[3];
  }
  bool apply(uint64_t ms,const uint8_t* v,uint64_t wall,uint32_t now,uint8_t route){
    if(wall<1700000000000ULL || ms<=stamp || ms<wall-60000 || ms>wall+15000)return false;
    for(int i=0;i<8;i++)if(v[i]>99)return false;
    for(int i=0;i<8;i++)if(v[i]>counts[i])burst=now;
    memcpy(counts,v,8);stamp=ms;received=now;via=route;return true;
  }
  bool expire(uint32_t now){
    if(!via || now-received<95000)return false;
    memset(counts,0,8);via=0;return true;
  }
};
bool commRead(CommState& out);
uint8_t commRemote();