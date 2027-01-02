#pragma once
// The weather page of the game's side, read whole and moved smoothly from one reading to the next. Project IV6, our own code.
#include "WeatherPage.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
namespace iv6rt {
static_assert(offsetof(WeatherPage,sky)==128&&offsetof(WeatherPage,foam)==171200);
struct Weather {
 const WeatherPage* share=nullptr;std::unique_ptr<WeatherPage> now,from,to;LONG seq=0;double t=0,stepAt=0,asked=-10;bool on=false;
 WeatherPage* fake=nullptr;      // the lab's own
 bool open(DWORD game){char n[64];sprintf_s(n,"Local\\IV6Weather_%lu",game);HANDLE m=OpenFileMappingA(FILE_MAP_READ,FALSE,n);if(!m)return false;share=(const WeatherPage*)MapViewOfFile(m,FILE_MAP_READ,0,0,sizeof(WeatherPage));CloseHandle(m);return share!=nullptr;}
 static bool good(const WeatherPage& p){const float* f=&p.hour;for(size_t i=0;i<(offsetof(WeatherPage,waveX)-offsetof(WeatherPage,hour))/4;i++)if(!std::isfinite(f[i]))return false;return p.hour>=0&&p.hour<=24;}
 // One whole page: nobody was writing while it was copied.
 bool take(WeatherPage& o){const WeatherPage* s=fake?fake:share;for(int i=0;i<4;i++){const LONG a=s->seq;if(a&1){YieldProcessor();continue;}MemoryBarrier();memcpy(&o,(const void*)s,sizeof o);MemoryBarrier();if(s->seq==a)return o.magic==WEATHER_MAGIC&&good(o);}return false;}
 const WeatherPage* read(float dt,DWORD(*game)()){
  t+=std::min(dt,.25f);if(!share&&!fake){if(t-asked<1)return nullptr;asked=t;if(!game||!open(game()))return nullptr;}
  if(!now){now=std::make_unique<WeatherPage>();from=std::make_unique<WeatherPage>();to=std::make_unique<WeatherPage>();}
  const LONG s=(fake?fake:share)->seq;if(s!=seq||!on){auto& n=*from;if(!take(n))return on?now.get():nullptr;seq=s;
   if(!on){*to=n;*now=n;*from=n;on=true;stepAt=t;}
   else {const bool sky=memcmp(n.sky,to->sky,sizeof n.sky)||memcmp(n.ground,to->ground,sizeof n.ground);if(sky){*to=n;*from=*now;stepAt=t;}else{*to=n;*from=*now;}
    // the waves come with every step of the water, at 30 Hz
    memcpy(now->waves,to->waves,sizeof now->waves);memcpy(now->foam,to->foam,sizeof now->foam);now->waveX=to->waveX;now->waveY=to->waveY;now->seaLevel=to->seaLevel;now->month=to->month;now->season=to->season;now->winter=to->winter;now->drift=to->drift;now->inside=to->inside;now->dull=to->dull;}}
  const float e=1-std::exp(-dt*2.6f);float *a=&now->hour;const float* b=&to->hour;const size_t n=(offsetof(WeatherPage,waveX)-offsetof(WeatherPage,hour))/4,bolt=(offsetof(WeatherPage,bolt)-offsetof(WeatherPage,hour))/4;
  for(size_t i=1;i<n;i++)if(i<bolt||i>bolt+3)a[i]+=(b[i]-a[i])*e;float h=b[0]-a[0];if(h>12)h-=24;if(h<-12)h+=24;a[0]+=std::fabs(h)>.5f?h:h*e;a[0]=std::fmod(a[0]+24,24.f);
  // The page is written a few times a second only: between two of its pages a stroke goes on by our own clock, or its light stands still.
  static float age=99;if(b[bolt+3]<age||a[bolt]!=b[bolt])memcpy(a+bolt,b+bolt,16);else a[bolt+3]+=dt;age=b[bolt+3];
  // Bytes creep to the new map: an eighth of the way, never less than one step.
  const UINT k=std::max(1u,std::min(64u,UINT(256*(1-std::exp(-dt*3.f)))));step(now->sky,to->sky,sizeof now->sky,k);step(now->ground,to->ground,sizeof now->ground,k);return now.get();}
 static void step(unsigned char* a,const unsigned char* b,size_t n,UINT k){for(size_t i=0;i<n;i++){const int d=int(b[i])-a[i],m=d*int(k);a[i]=(unsigned char)(a[i]+(m>=0?(m+255)>>8:-((-m+255)>>8)));}}
 ~Weather(){if(share)UnmapViewOfFile((const void*)share);}
};
}
