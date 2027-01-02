#pragma once
// The weather of Liberty City as one small physical model. Project IV6, our own code.
//  clouds    one moist layer on a 125 m grid: humidity rides with the wind, rising air cools and condenses, condensing warms and lifts on,
//            rain forms after Kessler (1969), falls out, and its evaporation leaves cold air that runs off along the ground as a gust front
//  heat      saturation after Tetens, cloud base after Espy (125 m for each degree between temperature and dew point)
//  wind      logarithmic profile, veering with height, breeze from and to the sea, turbulence that grows with roughness, wakes behind houses
//  ground    water in millimetres: rain, run-off, hollows, evaporation after Penman (1948). Runs on the clock of the game
// Plain C++, no game in here: lab.cpp runs the same code.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "WeatherPage.h"
namespace iv6w {
constexpr int N=iv6rt::WEATHER;constexpr float DX=iv6rt::WEATHER_CELL,HALF=N*DX*.5f;
inline float sat(float v){return v<0?0:v>1?1:v;}
inline float step(float a,float b,float v){v=sat((v-a)/(b-a));return v*v*(3-2*v);}
inline float tetens(float t){return 6.1078f*std::exp(17.27f*t/(t+237.3f));}      // hPa
inline float satmix(float t){return 622*tetens(t)/(1013-tetens(t));}               // g/kg
struct Rng{uint32_t s=12345;float u(){s=s*747796405u+2891336453u;uint32_t w=((s>>((s>>28)+4))^s)*277803737u;return float(((w>>22)^w)>>8)/16777216.f;}float n(){return (u()+u()+u()+u()-2)*1.7320508f;}};
// What kind of day it is: the game's own eight weathers set it, the cells inside it are ours.
struct Climate{float rh,unstable,lift,wind,dt,haze,cover,wet;};      // relative humidity, 0..1.3 how far a cloud can rise, steady lifting m/s, wind m/s at 10 m, C off the season, fog, share of the sky under cloud, mm/h over the city
inline const Climate& climate(int w){static const Climate c[8]={{.46f,.30f,-.012f,3.0f,3,0,.05f,0},{.52f,.55f,0,4.0f,2,0,.20f,0},{.58f,.60f,.004f,6.5f,0,0,.38f,0},{.74f,.45f,.030f,4.5f,-1,.05f,.74f,0},{.88f,.95f,.045f,7.5f,-3,.1f,.86f,4.5f},{.84f,.50f,.040f,5.0f,-2,.15f,.82f,.9f},{.95f,.12f,.006f,1.5f,-2,.92f,.62f,0},{.86f,1.25f,.022f,11.f,-3,.1f,.84f,7.f}};return c[w<0||w>7?2:w];}      // extra sunny, sunny, sunny + windy, cloudy, rain, drizzle, fog, lightning
// New York City. Central Park, normal daily highs and lows 1991-2020 (National Weather Service), C; the sea off the harbour, C.
inline float month(const float* t,float m){const float a=m-.5f;const int i=int(std::floor(a));const float f=a-i;return t[(i+12)%12]*(1-f)+t[(i+13)%12]*f;}      // m: 0 = 1 January .. 12
constexpr float HIGH[12]={4.2f,5.7f,9.9f,16.6f,21.9f,26.5f,29.3f,28.6f,24.6f,18.1f,12.3f,6.9f},LOW[12]={-2.3f,-1.3f,2.1f,7.6f,12.8f,18.f,21.2f,20.5f,16.8f,10.8f,5.6f,1.1f},SEA[12]={6,5,5.5f,8.5f,13,18.5f,22.5f,23.5f,21.5f,17,12.5f,8.5f};
struct Houses{int w=0,h=0;float x0=0,y0=0,cell=8;std::vector<unsigned char> top,ground;      // metres, ground +40
 bool ok()const{return w>0;}
 float at(float x,float y)const{const int i=int(std::floor((x-x0)/cell)),j=int(std::floor((y-y0)/cell));return i<0||j<0||i>=w||j>=h?0.f:float(top[size_t(j)*w+i]);}};
// A restless field that goes on round the edge: M points on a side, each of them wanders; it drifts with the wind.
template<int M> struct Drift {float v[M*M]{};float ox=0,oy=0;bool on=false;
 void tick(Rng& g,float dt,float tau,float u,float w){const float a=on?std::exp(-dt/tau):0,b=std::sqrt(1-a*a);for(float& q:v)q=q*a+b*g.n();on=true;ox+=u*dt;oy+=w*dt;const float L=N*DX;ox-=L*std::floor(ox/L);oy-=L*std::floor(oy/L);}
 float at(float x,float y)const{x=(x-ox)/(N*DX)*M;y=(y-oy)/(N*DX)*M;const int i=int(std::floor(x)),j=int(std::floor(y));float a=x-i,b=y-j;a=a*a*(3-2*a);b=b*b*(3-2*b);auto q=[&](int k,int l){return v[((l%M+M)%M)*M+((k%M+M)%M)];};return (q(i,j)*(1-a)+q(i+1,j)*a)*(1-b)+(q(i,j+1)*(1-a)+q(i+1,j+1)*a)*b;}};
struct V3{float x=0,y=0,z=0;};
struct Sim {
 typedef std::vector<float> F;
 F q,w,c,r,cold,land,city,warm,mist,ax,ay,tmp,fall,rained,asphalt,puddle,roof,soil;Houses houses;Rng rng;
 Climate now=climate(2);float hour=12,date=6,city4=4,seaT=18,windDir=.6f,windWant=.6f,slow[2]{},T=18,sun=0,clock=0;float turb[3]{};float bolt[4]{0,0,0,99};bool started=false;int cold_mode=-1;      // 1: our winter, everything falls as snow. 0: no snow in this game. -1: as the thermometer says
 
 Drift<8> front;Drift<40> bubbles;
 Sim(){const size_t n=size_t(N)*N;for(F* f:{&q,&w,&c,&r,&cold,&land,&city,&warm,&mist,&ax,&ay,&tmp,&fall,&rained,&asphalt,&puddle,&roof,&soil})f->assign(n,0.f);}
 static float cell(const F& f,float x,float y){      // bilinear, the map goes on round its edge
  x=(x+HALF)/DX-.5f;y=(y+HALF)/DX-.5f;const int i=int(std::floor(x)),j=int(std::floor(y));const float a=x-i,b=y-j;auto g=[&](int u,int v){return f[size_t(v&(N-1))*N+(u&(N-1))];};
  return (g(i,j)*(1-a)+g(i+1,j)*a)*(1-b)+(g(i,j+1)*(1-a)+g(i+1,j+1)*a)*b;}
 void blur(F& f,int times){for(int t=0;t<times;t++){for(int j=0;j<N;j++)for(int i=0;i<N;i++)tmp[size_t(j)*N+i]=.25f*(f[size_t(j)*N+((i-1)&(N-1))]+2*f[size_t(j)*N+i]+f[size_t(j)*N+((i+1)&(N-1))]);
  for(int j=0;j<N;j++)for(int i=0;i<N;i++)f[size_t(j)*N+i]=.25f*(tmp[size_t((j-1)&(N-1))*N+i]+2*tmp[size_t(j)*N+i]+tmp[size_t((j+1)&(N-1))*N+i]);}}
 // Where the city is dense: what stands there, smoothed. Called once the houses are known.
 void setCity(){for(int j=0;j<N;j++)for(int i=0;i<N;i++){float s=0;for(int b=0;b<4;b++)for(int a=0;a<4;a++)s+=std::min(40.f,houses.at((i+a*.25f+.1f)*DX-HALF,(j+b*.25f+.1f)*DX-HALF));city[size_t(j)*N+i]=s/16;}blur(city,2);for(auto& c_:city)c_=sat(c_/9);}
 bool open(const char* path){FILE* f=nullptr;if(fopen_s(&f,path,"rb"))return false;char m[4];int wh[2];float o[3];bool ok=fread(m,1,4,f)==4&&!memcmp(m,"IV6C",4)&&fread(wh,4,2,f)==2&&fread(o,4,3,f)==3&&wh[0]>0&&wh[0]<4096&&wh[1]>0&&wh[1]<4096;
  if(ok){houses.w=wh[0];houses.h=wh[1];houses.x0=o[0];houses.y0=o[1];houses.cell=o[2];houses.top.resize(size_t(wh[0])*wh[1]);std::vector<unsigned char> l(size_t(N)*N);ok=fread(houses.top.data(),1,houses.top.size(),f)==houses.top.size()&&fread(l.data(),1,l.size(),f)==l.size();if(ok){F g(l.size());for(size_t i=0;i<l.size();i++)g[i]=l[i]/255.f;setLand(g);setCity();}else houses.w=0;}
  fclose(f);return ok;}
 // Where land is: the way to the shore gives the breeze its direction.
 void setLand(const F& l){land=l;F s=l;blur(s,24);for(int j=0;j<N;j++)for(int i=0;i<N;i++){const size_t k=size_t(j)*N+i;ax[k]=(s[size_t(j)*N+((i+1)&(N-1))]-s[size_t(j)*N+((i-1)&(N-1))]);ay[k]=(s[size_t((j+1)&(N-1))*N+i]-s[size_t((j-1)&(N-1))*N+i]);const float m=std::sqrt(ax[k]*ax[k]+ay[k]*ay[k]);const float g=m>1e-5f?sat(m*14)/m:0;ax[k]*=g;ay[k]*=g;}}
 // The large wind, without houses. z in metres above the ground.
 void wind(float x,float y,float z,float& u,float& v)const{
  const float rough=.03f+.8f*cell(land,x,y),h=std::max(z,2.f),prof=h<1000?std::log(h/rough+1)/std::log(10/rough+1):std::log(1000/rough+1)/std::log(10/rough+1)+(h-1000)/4000;
  const float a=windDir+.35f*sat(h/1000)+.15f*sat((h-1000)/2000),s=now.wind*std::min(prof,3.2f);u=std::cos(a)*s+slow[0];v=std::sin(a)*s+slow[1];
  const float low=std::exp(-h/350),b=breeze*low;      // towards the land by day, back at night, weaker
  u+=cell(ax,x,y)*b;v+=cell(ay,x,y)*b;
  const float e=DX,k=5.f*low;u-=(cell(cold,x+e,y)-cell(cold,x-e,y))*k;v-=(cell(cold,x,y+e)-cell(cold,x,y-e))*k;}      // the cold air of a shower runs off
 float cloudShade=0,breeze=0,level=0,pour=0;F cells;
 // With the houses: what stands upwind takes the wind away and shakes it, what stands downwind throws it up, a gap makes it faster.
 V3 air(float x,float y,float zWorld,float ground,float& shake)const{
  float u,v;const float z=std::max(1.f,zWorld-ground);wind(x,y,z,u,v);const float s=std::sqrt(u*u+v*v);V3 o{u,v,0};shake=.12f+.10f*cell(land,x,y);if(s<.1f)return o;
  const float dx=u/s,dy=v/s;
  if(houses.ok()){float lost=0,up=0;for(int i=1;i<=24;i++){const float d=i*8.f;const float a=houses.at(x-dx*d,y-dy*d)-z;if(a>1)lost=std::max(lost,.9f*std::exp(-d/(2.17f*a)));      // a tenth is still missing five heights behind it
     if(i<=8){const float b=houses.at(x+dx*d,y+dy*d);if(b>z+2)up=std::max(up,.55f*std::exp(-d*d/(b*b))*sat(z/b+.15f));}}
   const float l=houses.at(x-dy*16,y+dx*16)-z,r_=houses.at(x+dy*16,y-dx*16)-z;const float gap=l>4&&r_>4&&lost<.3f?1.25f:1;
   o.x*=(1-lost)*gap;o.y*=(1-lost)*gap;o.z+=s*up;shake+=.45f*lost;}
  o.z+=.8f*cell(w,x,y)*std::min(1.f,z/400.f)+(z>20?.0f:0);return o;}
 void gusts(float dt,float speed){const float tau=std::max(1.2f,120.f/std::max(3.f,speed)*.25f),k=std::exp(-dt/tau),g=std::sqrt(1-k*k);for(float& t:turb)t=t*k+g*rng.n();}
 void advect(F& f,float scale,float dt){for(int j=0;j<N;j++)for(int i=0;i<N;i++){const float x=(i+.5f)*DX-HALF,y=(j+.5f)*DX-HALF;const size_t k=size_t(j)*N+i;tmp[k]=cell(f,x-U[k]*dt*scale,y-V[k]*dt*scale);}f.swap(tmp);}
 F U,V,big;
 // dt: seconds. pace: how much faster the sky lives than a real one (a day of the game has 48 minutes). gameDt: seconds of the game's clock
 void tick(float dt,float gameDt,int weather,float h,float when,float pace=3.f){      // when: 0..12, the time of the year
  Climate to=climate(weather);{const float warmth=.30f+.70f*sat(.5f-.62f*std::cos((when-.7f)/12*6.2831853f));if(to.unstable>.7f&&warmth<.8f)to.lift*=1.5f;to.unstable*=warmth;}
  if(weather>=0&&weather<3){const float night_=1-sat(sun*5),fair=weather==2?.5f:1;to.rh*=1-.10f*night_*fair;to.lift-=.007f*night_*fair;to.unstable*=1-.45f*night_*fair;}      // clouds of fair weather live from the warm ground and dissolve after sunset      // towers belong to summer; winter rains and snows steadily for hours
  const float k=started?1-std::exp(-dt/45):1;now.rh+=(to.rh-now.rh)*k;now.unstable+=(to.unstable-now.unstable)*k;now.lift+=(to.lift-now.lift)*k;now.wind+=(to.wind-now.wind)*k;now.dt+=(to.dt-now.dt)*k;now.haze+=(to.haze-now.haze)*k;{const float q_=started?1-std::exp(-dt/22):1;now.cover+=(to.cover-now.cover)*q_;now.wet+=(to.wet-now.wet)*q_;}
  hour=h;date=when;const float hi=month(HIGH,when),lo=month(LOW,when);seaT=month(SEA,when);
  const float half=6+1.45f*std::cos((when-5.7f)/12*6.2831853f);sun=std::max(0.f,std::cos((h-12.2f)/half*1.5707963f))*(std::fabs(h-12.2f)<half);      // 9 h of day in December, 15 in June
  T=(hi+lo)*.5f+(hi-lo)*.5f*std::sin((h-9)/24*6.2831853f)*(1-.6f*cloudShade)+now.dt*(when>3.5f&&when<10?1.f:.5f);
  if(cold_mode==1)T=std::min(T-4.f,-1.5f);else if(cold_mode==0)T=std::max(T,3.f);
  // Where the wind goes: from the south-west in summer, the north-west in winter; a storm of the cold half of the year is a nor'easter.
  {const bool cold_=when<4.5f||when>9.5f,storm=weather==4||weather==7;windWant=storm&&cold_?-2.36f:cold_?-.65f:.75f;const float d=std::remainder(windWant-windDir,6.2831853f);windDir+=d*(1-std::exp(-dt*pace/900))+rng.n()*.004f*std::sqrt(dt*pace);}
  // The sea breeze grows with how much warmer the land is than the sea, comes late in the morning and dies in the evening; a strong wind off the land keeps it out.
  {const float gap=T-seaT+2*sun*(1-cloudShade),want=gap>1&&sun>.25f?std::min(6.5f,1.5f*std::sqrt(gap))*(1-.7f*cloudShade)*(1-step(7,11,now.wind)):sun<.05f&&gap<-2?-1.4f:0.f;breeze+=(want-breeze)*(1-std::exp(-dt*pace/1500));}
  // The heat island: 4 C at night in summer and autumn, 3 in winter and spring, up to 8 when it is clear and still, little by day, less after a sea breeze.
  {const float night=1-sat(sun*3),u=((when>5&&when<11)?4.f:3.f)*(.25f+.75f*night)*(1+.9f*(1-cloudShade)*(1-step(1.5f,4.5f,now.wind)))*(1-.35f*sat(breeze/5));city4+=(u-city4)*(1-std::exp(-dt*pace/1200));}
  {const float a=std::exp(-dt*pace/300),b=std::sqrt(1-a*a);for(float& s:slow)s=s*a+b*rng.n()*.22f*now.wind;}
  const float s=dt*pace,want=now.rh*satmix(T);const size_t n=size_t(N)*N;if(U.size()!=n){U.assign(n,0);V.assign(n,0);big.assign(n,0);cells.assign(n,0);}
  if(!started){for(size_t i=0;i<n;i++)q[i]=want*(1+.05f*rng.n());blur(q,3);started=true;}
  for(int j=0;j<N;j++)for(int i=0;i<N;i++)wind((i+.5f)*DX-HALF,(j+.5f)*DX-HALF,900,U[size_t(j)*N+i],V[size_t(j)*N+i]);
  advect(q,1,s);advect(w,1,s);advect(c,1,s);advect(r,1,s);advect(cold,.5f,s);
  // Rising air: the sun on the land, waves in the air, the warmth of what condenses; cold air and the weight of water hold it down.
  {float u,v;wind(0,0,1500,u,v);front.tick(rng,s,2400,u*.8f,v*.8f);bubbles.tick(rng,s,420,u,v);}
  F& noise=fall;const float fast=s*.0085f*(.25f+now.unstable);for(int j=0;j<N;j++)for(int i=0;i<N;i++){const float x=(i+.5f)*DX-HALF,y=(j+.5f)*DX-HALF;const float b_=bubbles.at(x,y);noise[size_t(j)*N+i]=b_*fast;cells[size_t(j)*N+i]=b_;big[size_t(j)*N+i]=front.at(x,y);}
  // The fronts. Most of New York's clouds and nearly all of its rain and snow are made by air that is lifted over hundreds of kilometres, which a map of 16 cannot know.
  // They come in from outside: a deck with holes and bands in it that drifts with the wind, as much of it as this kind of day has, and the rain that belongs to it.
  // Single clouds, towers and squalls still grow out of the warmth of the city on top of it.
  {double have=0,down=0;for(size_t i=0;i<n;i++){have+=1-std::exp(-2.6f*c[i]);down+=rained[i];}have/=n;down/=n;
   level=std::min(3.f,std::max(-3.f,level+float(now.cover-have)*s*.022f));pour=std::min(4.f,std::max(0.f,pour+float(now.wet-down)*s*.0009f));if(to.wet<.1f)pour*=std::exp(-s/40);
   const float patchy=sat((now.unstable-.45f)*1.3f),deckW=.60f+.18f*sat(now.wet);
   for(size_t i=0;i<n;i++){const float g=(.62f-.25f*patchy)*big[i]+(.38f+.25f*patchy)*cells[i],deck=deckW*step(-.15f,.95f,g+level);
    if(deck>c[i])c[i]+=(deck-c[i])*(1-std::exp(-s/150));else if(now.wet<2.f){const float dry_=(c[i]-deck)*(1-std::exp(-s/(w[i]>2.f&&r[i]<.3f?700:110)));c[i]-=dry_;q[i]+=.3f*dry_;}      // behind the front the air sinks and the deck breaks up
    if(to.wet<.1f)r[i]*=std::exp(-s/(w[i]>3.5f?400:45));
    if(pour>.001f){const float band=sat(g*(1+1.4f*patchy)+.75f-1.15f*patchy);r[i]+=s*pour*band*sat(c[i]*2.2f)/1800;}}}
  double mean=0,shade=0;
  for(size_t i=0;i<n;i++){const float heat=.012f*(sun*land[i]+.10f*city4*city[i])*(1-sat(c[i]*1.5f))*now.unstable,latent=.060f*now.unstable*c[i]*(.55f+.45f*sat(big[i]+.5f)),weight=.0098f*(c[i]+r[i])*1.4f,air=-.05f*cold[i];
   w[i]+=(heat+latent-weight+air)*s+noise[i];w[i]*=std::exp(-s/260);w[i]=std::min(16.f,std::max(-7.f,w[i]));mean+=w[i];}
  mean/=n;F around=w;blur(around,10);      // what goes up comes down around it
  for(size_t i=0;i<n;i++){
   w[i]-=.02f*s/3*(around[i]*.6f+float(mean)*.4f);const float up=w[i]*.5f+now.lift*(4+14*big[i]);
   warm[i]=T+(city4*city[i]-1.f)*land[i]+(1-land[i])*.5f*(seaT-T)-.8f*cold[i];      // what a street, a field and the harbour feel
   const float qs=satmix(T),rh=q[i]/qs,dew=T-(1-std::min(rh,1.f))*22,lcl=125*std::max(0.f,T-dew),top=850+1100*sat(sun*1.3f)*land[i]+250*std::max(0.f,w[i])+2800*sat(now.unstable)*sat(w[i]*.3f);
   if(up>0&&lcl<top&&q[i]>.25f*qs){const float d=std::min(q[i]*.02f*s,up*.0045f*s*step(0,350,top-lcl));c[i]+=d;q[i]-=d;}      // 2 g/kg for each kilometre of lift
   const float dry=std::max(0.f,.9f-rh)*(up>0?.25f:1.f)*(1+2*std::max(0.f,-up));const float e=std::min(c[i],(.0016f*dry+.0003f)*s*(c[i]+.06f));c[i]-=e;q[i]+=e;
   const float gain=std::min(c[i],s*(1e-3f*std::max(0.f,c[i]-.5f)+2.2e-3f*c[i]*std::pow(std::max(0.f,r[i]),.875f)*1.0f));c[i]-=gain;r[i]+=gain;      // Kessler
   const float gone_=1-step(.03f,.30f,c[i]),out=r[i]*(1-std::exp(-s/(240-170*gone_)));r[i]-=out;const float ev=std::min(out,out*std::max(.85f*gone_,.35f*std::max(0.f,1-rh)));      // the last rain of a cloud that is gone dries up on its way down
   q[i]+=ev;rained[i]=(out-ev)/s*3600*1.1f*2.0f;cold[i]=(cold[i]+2.5f*ev+.25f*out)*std::exp(-s/900);
   // Fog as New York has it: in rain of the cold months, over a sea colder than the air (spring), and on clear still nights away from the warm city.
   {const float near_=q[i]/satmix(warm[i]),v=std::sqrt(U[i]*U[i]+V[i]*V[i])*.45f,rain=step(.90f,1.02f,near_)*step(.15f,1.5f,rained[i])*.5f,sea=(1-land[i])*step(.5f,5,T-seaT)*step(.72f,.95f,rh)*(1-step(7,12,v)),
     ray=land[i]*(1-.85f*city[i])*(1-sat(sun*4))*(1-sat(c[i]*3))*(1-step(1.5f,4,v))*step(.70f,.92f,near_+.12f*(1-sat(sun*4)));const float want_=std::max(now.haze>.5f?now.haze*(.84f+.16f*step(.60f,.92f,near_))*(.86f+.28f*sat(big[i]*.5f+.5f)):now.haze*step(.72f,1,near_+.06f),std::max(rain,std::max(sea,ray))*(.4f+.6f*sat(now.rh+.1f)));mist[i]+=(want_-mist[i])*(1-std::exp(-s/150));}
   fall[i]=rained[i];      // kg/m2: a layer 2 km thick, mm an hour
   q[i]+=(want*(1+.06f*(1-land[i])+.16f*big[i])-q[i])*(1-std::exp(-s/300));shade+=sat(c[i]*2);}
  cloudShade=float(shade/n);
  // Lightning where air rises fast through much water.
  bolt[3]+=dt;{size_t b=0;float m=0;for(int t=0;t<400;t++){const size_t i=size_t(rng.u()*n)%n;const float e=std::max(0.f,w[i]-4.f)*(r[i]+c[i]);if(e>m){m=e;b=i;}}if(m>2&&rng.u()<dt*std::min(.35f,m*.02f)){bolt[0]=(b%N+.5f)*DX-HALF;bolt[1]=(b/N+.5f)*DX-HALF;bolt[2]=sat(.4f+m*.03f);bolt[3]=0;}}
  // The ground, on the clock of the game. Snow does not wet anything: below half a degree nothing is added here.
  const float g=std::min(gameDt,600.f),hourly=g/3600;const float es=tetens(T),delta=4098*es/((T+237.3f)*(T+237.3f)),gamma=.66f;
  for(size_t i=0;i<n;i++){const float rh=std::min(1.f,q[i]/satmix(std::max(-20.f,warm[i]))),p=snows(warm[i])?0:fall[i]*hourly,v=std::sqrt(U[i]*U[i]+V[i]*V[i])*.45f;
   const float net=std::max(0.f,520*sun*(1-.7f*sat(c[i]*1.6f))-30),E=((delta*net*86400/2.45e6f)+gamma*.26f*(1+.54f*v)*std::max(0.f,es*(1-rh)))/(delta+gamma)/24*hourly;      // Penman, mm
   auto film=[&](F& f,float most,float share,float rate){f[i]=std::max(0.f,f[i]+p*share-E*rate*(.35f+.65f*sat(f[i]/(.3f*most))));const float over=std::max(0.f,f[i]-most);f[i]-=over;return over;};
   const float run=film(asphalt,.6f,1,1.25f);puddle[i]=std::min(12.f,std::max(0.f,puddle[i]+run*1.6f+p*.2f-E));film(roof,1.6f,1,1.1f);soil[i]=std::min(25.f,std::max(0.f,soil[i]+p*.8f-E*.55f));}
  clock+=dt;
 }
 bool snows(float t)const{return cold_mode==1||(cold_mode<0&&t<=.5f);}
 void page(iv6rt::WeatherPage& o,float x,float y)const{
  auto b=[](float v){return (unsigned char)(sat(v)*255+.5f);};
  for(size_t i=0;i<size_t(N)*N;i++){o.sky[i*4]=b(1-std::exp(-2.6f*c[i]));o.sky[i*4+1]=b(w[i]*.14f+.3f*(r[i]>.2f));o.sky[i*4+2]=b(fall[i]/51);o.sky[i*4+3]=b(mist[i]);
   o.ground[i*4]=b(asphalt[i]);o.ground[i*4+1]=b(puddle[i]/12);o.ground[i*4+2]=b(roof[i]/1.6f);o.ground[i*4+3]=b(soil[i]/25);}
  const float here=cell(warm,x,y),rh=std::min(1.f,cell(q,x,y)/satmix(here)),p=cell(fall,x,y);o.hour=hour;o.night=1-step(0,.25f,sun);o.temperature=here;o.humidity=rh;for(int i=0;i<3;i++){const float z[3]={10,1000,3000};wind(x,y,z[i],o.wind[i][0],o.wind[i][1]);}
  o.gust=turb[0]*.25f*std::hypot(o.wind[0][0],o.wind[0][1]);o.cover=1-std::exp(-2.6f*cell(c,x,y));o.rain=snows(here)?0:p;o.snow=snows(here)?p:0;o.fog=cell(mist,x,y);o.seaWind[0]=o.wind[0][0];o.seaWind[1]=o.wind[0][1];o.base=std::max(250.f,125*22*(1-rh)*(1-.62f*sat(now.haze*1.2f-.1f)));memcpy(o.bolt,bolt,16);}
};
}
