#pragma once
struct MenuKey {int x,y;const char* title;};
constexpr MenuKey menuKeys[]={
  {240,77,"BRIDGE"},{353,132,"TRI"},{396,240,"ASTRO"},{353,348,"OPS"},
  {240,403,"LOG"},{127,348,"SYSTEM"},{84,240,"SCAN"},{127,132,"ENG"}
};
inline int menuHit(int x,int y){
  int dx=x-240,dy=y-240;
  if(dx*dx+dy*dy<=78*78)return 8;
  for(int i=0;i<8;i++){
    dx=x-menuKeys[i].x;dy=y-menuKeys[i].y;
    if(dx>=-54 && dx<54 && dy>=-39 && dy<39)return i;
  }
  return -1;
}
