#pragma once
#include <stdint.h>
#include <string.h>
inline int astroMinute(const char* iso){
  if(!iso || strlen(iso)!=16 || iso[10]!='T' || iso[13]!=':')return -1;
  for(int i=11;i<16;i++)if(i!=13 && (iso[i]<'0'||iso[i]>'9'))return -1;
  int h=(iso[11]-'0')*10+iso[12]-'0',m=(iso[14]-'0')*10+iso[15]-'0';
  return h<24 && m<60?h*60+m:-1;
}
inline int nightLevel(int normal,bool enabled,int hour){
  return enabled && hour>=0 && hour<24 && (hour>=22 || hour<6) && normal>12?12:normal;
}
// Approximate octants from the mean synodic month and 2000-01-06 18:14 UTC.
inline int moonPhase(int64_t epoch){
  constexpr int64_t period=2551443;
  int64_t seconds=((epoch-947182440)%period+period)%period;
  return int((8*seconds+period/2)/period)%8;
}
