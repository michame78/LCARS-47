#pragma once
#include <stdint.h>
struct ChannelCounts {
  unsigned hits[14]={},peak=0,total=0;
  void note(int ch){
    if(ch<1 || ch>14)return;
    ++total;
    if(++hits[ch-1]>peak)peak=hits[ch-1];
  }
};
// Radius indicates RSSI only. Angle spreads adjacent ranks, never bearing.
struct SignalPoint { int x,y; };
inline int signalRadius(int db){return db<=-100?101:db>=-30?42:42+(-30-db)*59/70;}
inline SignalPoint signalPoint(int rank,int db){
  constexpr int u[]={0,50,87,100,87,50,0,-50,-87,-100,-87,-50};
  int a=rank*5%12,r=signalRadius(db);
  return {240+u[a]*r/100,205-u[(a+3)%12]*r/100};
}
inline int signalDist2(int x,int y,int i,int db){
  auto p=signalPoint(i,db);int dx=x-p.x,dy=y-p.y;return dx*dx+dy*dy;
}
inline bool signalHit(int x,int y,int i,int db){return signalDist2(x,y,i,db)<=26*26;}
