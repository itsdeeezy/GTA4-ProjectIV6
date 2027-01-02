#pragma once
// GTA IV lays a flat colour over everything far away: towers turn into white or blue paper. It is thinned out here, in the numbers
// of its fog (c41: start, end, offset, share of the near ramp; c211.x: thickness of FusionFix's fog), before a tower is painted.
// What the real air does to the distance comes from our own sky. [Winter] ClearDistance=0 leaves the game's fog as it is.
#include <windows.h>
#include <cstring>
#include <cmath>
namespace iv6rt {
struct Haze {
 bool on=true,own=true;wchar_t ini[MAX_PATH]{};unsigned turns=0;float copy[224][4],gave[2][4]{};
 void look(){if(turns++%90)return;if(!ini[0]){GetModuleFileNameW(nullptr,ini,MAX_PATH);for(int i=0;i<2;i++)if(wchar_t* s=wcsrchr(ini,L'\\'))*s=0;wcscat_s(ini,L"\\VIWinter\\VIWinter.ini");}on=GetPrivateProfileIntW(L"Winter",L"ClearDistance",1,ini)!=0;own=GetPrivateProfileIntW(L"Winter",L"HistoryGrid",1,ini)!=0;}
 const float* thin(unsigned at,const float* v,unsigned n){
  if(!on||!v||n>224)return v;const bool a=at<=41&&at+n>41,b=at<=211&&at+n>211;if(!a&&!b)return v;
  memcpy(copy,v,n*16);
  // Who reads the numbers back and sets them again gets them once thinned, not twice.
  if(a){float* p=copy[41-at];if(memcmp(p,gave[0],16)&&std::isfinite(p[0])&&std::isfinite(p[1])&&p[1]>p[0]&&p[0]>0){p[1]=p[0]+(p[1]-p[0])*9.f;p[2]*=.08f;p[3]*=.08f;memcpy(gave[0],p,16);}}
  if(b){float* p=copy[211-at];if(memcmp(p,gave[1],16)&&std::isfinite(p[0])&&p[0]>0)p[0]*=.07f;memcpy(gave[1],p,16);}
  return copy[0];
 }
};
inline Haze haze;
}
