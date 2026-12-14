#include "WaveshareDeskBot/TouchGestureTracker.h"
#include <assert.h>
#include <stdio.h>
#include "WaveshareDeskBot/Limits47.h"
#include "WaveshareDeskBot/RadioList.h"
#include "WaveshareDeskBot/Menu47.h"
#include "WaveshareDeskBot/Spectrum.h"
#include "WaveshareDeskBot/Astro47.h"
#include "WaveshareDeskBot/Science47.h"
int main(){
 assert(freshBase(1000,999)&&!freshBase(1000,700)&&!freshBase(1000,1100)&&!freshBase(0,0));
 Motion47 motion;
 for(int i=0;i<64;i++)motion.push(0,0,1);
 assert(motion.rms()<0.0001f && motion.peak==1 && motion.count==64);
 for(int i=0;i<64;i++)motion.push(0,0,i%2?0.75f:1.25f);
 assert(fabsf(motion.rms()-0.25f)<0.001f && motion.peak==1.25f);
 assert(fabsf(tilt47(1,0,1)-45)<0.01f);
 assert(theme47(7)==0 && theme47(6)==6);
 assert(astroMinute("2026-12-14T07:53")==473 && astroMinute("2026-12-14T16:00")==960);
 assert(astroMinute(nullptr)==-1 && astroMinute("2026-12-14T24:15")==-1 && astroMinute("bad")==-1);
 assert(nightLevel(80,true,22)==12 && nightLevel(10,true,5)==10 && nightLevel(90,true,6)==90);
 assert(nightLevel(88,false,23)==88 && nightLevel(88,true,-1)==88 && nightLevel(88,true,21)==88);
 assert(moonPhase(947182440)==0 && moonPhase(948458160)==4);
 ChannelCounts channels;
 for(int i=0;i<50;i++)channels.note(6);
 channels.note(0);channels.note(14);channels.note(15);channels.note(1);
 assert(channels.total==52 && channels.peak==50 && channels.hits[5]==50);
 assert(channels.hits[0]==1 && channels.hits[13]==1);
 assert(signalRadius(-105)>signalRadius(-60) && signalRadius(-60)>signalRadius(-30));
 for(int i=0;i<12;i++){
   auto pt=signalPoint(i,-40);assert(signalHit(pt.x,pt.y,i,-40));
   assert(pt.x>=120 && pt.x<=360 && pt.y>=90 && pt.y<=330);
 }
 assert(!signalHit(240,360,0,-100));
 for(int i=0;i<8;i++)assert(menuHit(menuKeys[i].x,menuKeys[i].y)==i);
 assert(menuHit(240,240)==8 && menuHit(0,0)==-1 && menuHit(240,110)==0);
 TouchGestureTracker vertical;
 assert(!vertical.sample(true,230,380,0,10));
 assert(vertical.sample(true,235,230,0,50)==1);
 assert(!vertical.sample(false,235,230,1,80));
 assert(!vertical.sample(true,230,100,0,110));
 assert(vertical.sample(false,235,220,2,170)==2);
 RadioList devices;
 devices.add("UNNAMED",-42,1,0);devices.add("Watch",-60,1,9);devices.add("UNNAMED",-39,1,0);
 assert(devices.count==1 && devices.rows[0].db==-39 && !strcmp(devices.rows[0].name,"Watch"));
 uint8_t sample[]={3,8,'A','B',0,6,9,'W','a','t','c','h'};
 char result[32]={};
 assert(bleName(sample,5,7,result)==9 && !strcmp(result,"Watch"));
 assert(bleName(sample,5,3,result)==8 && !strcmp(result,"AB"));
 assert(bleName(sample,0,0,result)==0 && !result[0]);
 RadioList list;
 for(int i=0;i<20;i++) list.add("signal",-90+i,i+1);
 assert(list.count==12 && list.rows[0].db==-71 && list.rows[11].db==-82);
 list.add("updated",-45,19);assert(list.count==12 && list.rows[0].id==19 && list.rows[1].id==20);
 list.add("weaker",-90,19);assert(list.rows[0].db==-45);
 assert(list.next(0)==1 && list.next(2)==0);
 assert(validLocation(0,0)&&validLocation(-90,180)&&!validLocation(91,1)&&!validLocation(NAN,0)&&!validLocation(12,-181));
 assert(!validWifi("", "12345678")&&!validWifi("x","short")&&validWifi("test","12345678")&&!validWifi("012345678901234567890123456789012","12345678"));
 TouchGestureTracker t;
 // A click without a sampled contact must not re-use stale coordinates.
 assert(t.sample(false,200,200,5,1000)==0);
 for(unsigned i=0;i<100;i++){
  uint32_t n=2000+i*80;
  assert(t.sample(true,230,200,0,n)==0);
  assert(t.sample(false,230,200,0,n+25)==5);
  assert(t.sample(false,230,200,5,n+35)==0);
 }
 assert(t.sample(true,100,140,5,11000)==0);
 assert(t.sample(true,100,220,0,11020)==0);
 assert(t.sample(false,100,220,0,11040)==0);
 assert(t.sample(true,220,220,0,12000)==0);
 assert(t.sample(false,220,220,0,13000)==0);
 assert(t.sample(true,220,220,0,UINT32_MAX-10)==0);
 assert(t.sample(false,220,220,0,20)==5);
 assert(t.sample(true,300,220,0,100)==0);
 assert(t.sample(false,180,220,3,155)==3);
 puts("PASS 100 quick taps, duplicate, stale click, drag, hold, wrap, swipe");
}
