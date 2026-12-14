from pathlib import Path
import subprocess,sys,tempfile
src=Path('WaveshareDeskBot/DeskBotUi.cpp').read_text(encoding='utf8')
def section(a,b):return src[src.index(a):src.index(b,src.index(a))]
code=r"""
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include "WaveshareDeskBot/TouchGestureTracker.h"
enum class DeskScreen {BRIDGE,COUNT=7};
struct {int overlay,page,part,card;bool waiting,diag,confirm,hold,peaks;struct{bool service;}link;}p{};
struct {bool messageUnread,timerRunning;}gRuntime{};
struct {bool autoReturnCore;}gConfig{true};
struct {int x,y,points,gesture;}touch_data{};
enum {NONE,SWIPE_UP,SWIPE_DOWN,SWIPE_LEFT,SWIPE_RIGHT,SINGLE_CLICK,LONG_PRESS=12};
bool dirty,down,moved;int sx,sy,lx,ly;uint32_t pressedAt,lastInput,clockMs,lastClock;
uint32_t millis(){return clockMs;}
void requestService(bool){} void Touch_DiscardPending(){} int taps=0;void tap(int,int,uint32_t){++taps;}
bool Touch_Read_Data(){return true;}
"""+section('void deskbotUiSwitchScreen(', 'DeskScreen deskbotUiGetScreen')+section('void touch(uint32_t', 'void sensor(')+"""
void step(uint32_t now){
"""+section('  touch(now);','  if (now - lastClock')+section('  if (gConfig.autoReturnCore','  if (dirty ||')+r"""
}
int main(){
 int failures=0;
 uint32_t t=UINT32_MAX-620;
 for(int i=1;i<=140;i++){
   t+=200;clockMs=t+(i%4==0);touch_data.gesture=3;step(t);
   if(p.page!=i%7){if(!failures)printf("wrong page at swipe %d: page=%d expected=%d, elapsed=%u\n",i,p.page,i%7,t-lastInput);failures++;p.page=i%7;}
 }
 touch_data.gesture=1;step(clockMs);if(p.overlay!=1)failures++;
 touch_data.gesture=2;step(clockMs);if(p.overlay)failures++;
 p.link.service=true;touch_data.gesture=1;step(clockMs);if(p.overlay)failures++;p.link.service=false;
 p.page=4;touch_data.gesture=2;step(clockMs);if(p.overlay!=3)failures++;
 clockMs+=60000;touch_data.gesture=0;step(clockMs);if(p.overlay!=3 || p.page!=4)failures++;
 touch_data.gesture=5;step(clockMs);if(p.overlay || taps || p.page!=4)failures++;
 p.waiting=true;touch_data.gesture=2;step(clockMs);if(p.overlay)failures++;p.waiting=false;
 p.page=4;touch_data.gesture=0;lastInput=UINT32_MAX-1000;clockMs=lastInput+55001;step(clockMs);if(p.page!=0)failures++;
 TouchGestureTracker tracker;
 int swipes=0;
 for(int i=0;i<140;i++){
   int x=i%2?100:340,dx=i%2?120:-120,dir=i%2?4:3;
   for(int k=0;k<6;k++){
     int hw=i%2 && (k==1||k==3)?dir:0;
     int event=tracker.sample(k<3,x+(k<2?0:dx),220,hw,i*100+k*10);
     if(event==dir)swipes++;else if(event)failures++;
   }
   if(swipes!=i+1)failures++;
 }
 printf("140 page transitions, timeout across wrap, 140 sampled gestures: failures=%d\n",failures);return failures!=0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
 out=Path(tmp)/'navigation.exe'
 subprocess.run([sys.argv[1],'cc','-x','c++','-nostdlib++','-I.','-','-o',str(out)],input=code.encode(),check=True)
 sys.exit(subprocess.run([str(out)]).returncode)