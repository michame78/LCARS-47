#pragma once
#include <math.h>
#include <stdint.h>
inline bool freshBase(int64_t now,int64_t stamp){return stamp>0 && stamp>=now-120 && stamp<=now+15;}
inline int theme47(unsigned i){return i<7?i:0;}
inline float tilt47(float axis,float other,float z){return atan2f(axis,sqrtf(other*other+z*z))*57.29578f;}
struct Motion47 {
  float samples[64]={},peak=0,current=0;
  int count=0,pos=0;
  void push(float x,float y,float z){
    current=sqrtf(x*x+y*y+z*z);
    if(current>peak)peak=current;
    samples[pos]=current;pos=(pos+1)%64;if(count<64)count++;
  }
  float rms()const{
    if(!count)return 0;
    float mean=0,sum=0;
    for(int i=0;i<count;i++)mean+=samples[i];
    mean/=count;
    for(int i=0;i<count;i++){float d=samples[i]-mean;sum+=d*d;}
    return sqrtf(sum/count);
  }
};
struct Base47 {
  int cpu=-1,ram=-1,temp=-100,containers=-1,ha=-1;
  int64_t stamp=0;
  uint32_t received=0;
};
