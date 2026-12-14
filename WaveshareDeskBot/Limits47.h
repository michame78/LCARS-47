#pragma once
#include <math.h>
#include <string.h>
inline bool validLocation(float lat,float lon){return isfinite(lat)&&isfinite(lon)&&fabsf(lat)<=90&&fabsf(lon)<=180;}
inline bool validWifi(const char*s,const char*p){return s&&p&&strlen(s)>0&&strlen(s)<=32&&strlen(p)>=8&&strlen(p)<=63;}
