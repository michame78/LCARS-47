#pragma once
#include <stdint.h>

// One horizontal transition per contact, independent of display refresh.
class TouchGestureTracker {
 public:
  uint8_t sample(bool down, uint16_t x, uint16_t y, uint8_t gesture, uint32_t now) {
    if (!down && !pressed) return 0; // Ignore trailing hardware gesture echoes.
    if (down && !pressed) {
      started=now; startX=x; startY=y; moved=false; emitted=false;
    }
    pressed=down;
    if (emitted) return 0;
    const int dx=int(x)-startX, dy=int(y)-startY;
    const int ax=dx<0?-dx:dx, ay=dy<0?-dy:dy;
    if (dx*dx+dy*dy>24*24 || (gesture>=1 && gesture<=4) ||
        gesture==11 || gesture==12) moved=true;
    // The sampler retains the last valid coordinates on release.
    if (ax>86 && 2*ax>3*ay) {
      emitted=true;
      return dx<0?3:4;
    }
    if (ay>86 && 2*ay>3*ax) {
      emitted=true;
      return dy<0?1:2;
    }
    if (gesture==3 || gesture==4) {
      emitted=true;
      return gesture;
    }
    const uint32_t age=now-started;
    if (!down && !moved && age>=10 && age<560) return 5;
    return 0;
  }
 private:
  bool pressed=false, moved=false, emitted=false;
  uint16_t startX=0, startY=0;
  uint32_t started=0;
};