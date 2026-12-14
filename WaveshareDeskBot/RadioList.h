#pragma once
#include "Spectrum.h"
#include <stdint.h>
#include <string.h>
// Advertising and scan response each have an independent list of AD fields.
inline int bleName(const uint8_t* data,int adv,int rsp,char (&out)[32]){
  out[0]=0;
  if(adv<0||adv>31||rsp<0||rsp>31)return 0;
  int best=0;
  for(int block=0;block<2;block++){
    const int end=block?adv+rsp:adv;
    for(int i=block?adv:0;i<end;){
      int n=data[i++];
      if(!n||i+n>end)break;
      int kind=data[i];
      if(n>1 && (kind==8||kind==9) && kind>best && data[i+1]){
        memcpy(out,data+i+1,n-1);out[n-1]=0;best=kind;
      }
      i+=n;
    }
  }
  return best;
}
struct RadioRow { char name[26]; uint8_t quality; int db; uint64_t id; };
struct RadioList {
  ChannelCounts channels;
  RadioRow rows[12]{};
  int count=0;
  bool ble=false, busy=false, failed=false, ready=false;
  int next(int page) const { return (page+1)*4<count?page+1:0; }
  void add(const char* name,int db,uint64_t id,int quality=0){
    int i=0;
    while(i<count && rows[i].id!=id) ++i;
    char saved[26];
    if(i<count){
      if(rows[i].quality>quality){
        memcpy(saved,rows[i].name,sizeof(saved));name=saved;quality=rows[i].quality;
      }
      if(rows[i].db>=db){
        if(quality>rows[i].quality){
          strncpy(rows[i].name,name,25);rows[i].name[25]=0;rows[i].quality=quality;
        }
        return;
      }
    }
    if(i==12){ if(rows[11].db>=db)return; i=11; }
    else if(i==count) ++count;
    while(i && rows[i-1].db<db){ rows[i]=rows[i-1]; --i; }
    rows[i].db=db;rows[i].id=id;rows[i].quality=quality;
    strncpy(rows[i].name,name,25);rows[i].name[25]=0;
  }
};