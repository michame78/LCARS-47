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
