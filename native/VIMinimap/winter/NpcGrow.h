// Grows every hair of a person as a curve of its own: scalp, brows, moustache, beard, lashes, stubble. No drawing here: the result is HRS1 (tools\winter\groom\FORMAT.md),
// NpcHairDraw / NpcRx draw it. Input: the near mesh of the finished head (.hed) and its hair map (.hmp, LAYOUT4.md). Nothing in here comes from any other game's files: the
// amounts (hairs a cm2, millimetres, degrees) are numbers, all curves are made by this code.
// Same head + same recipe = same hairs, bit for bit: all chance comes from Dice(seed, number of the hair).
// Axes: +x = the person's right, +y = where the face looks, +z = up, metres.
#pragma once
#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <queue>
#include <vector>
namespace NpcGrow {
struct V{float x=0,y=0,z=0;};
static inline V operator+(V a,V b){return{a.x+b.x,a.y+b.y,a.z+b.z};}
static inline V operator-(V a,V b){return{a.x-b.x,a.y-b.y,a.z-b.z};}
static inline V operator*(V a,float s){return{a.x*s,a.y*s,a.z*s};}
static inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static inline V cross(V a,V b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static inline float len(V a){return sqrtf(dot(a,a));}
static inline V unit(V a){const float l=len(a);return l>1e-9f?a*(1/l):V{0,0,1};}
static inline V mix(V a,V b,float t){return a+(b-a)*t;}
static inline V flat(V d,V n){return unit(d-n*dot(d,n));}
static inline float clamp(float v,float a,float b){return v<a?a:v>b?b:v;}
static inline float lerp(float a,float b,float t){return a+(b-a)*t;}
static inline float ease(float a,float b,float v){const float t=clamp((v-a)/(b-a),0,1);return t*t*(3-2*t);}
static inline uint32_t stir(uint32_t h){h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return h;}
struct Dice{uint32_t s;Dice(uint32_t a,uint32_t b):s(stir(a*0x9E3779B9u+stir(b+0x51ED270Bu))){}
 uint32_t next(){s+=0x9E3779B9u;return stir(s);}
 float u(){return float(next()>>8)*(1/16777216.f);}
 float n(){const float a=u(),b=u();return clamp(sqrtf(-2*logf(a+1e-7f))*cosf(6.2831853f*b),-3,3);}
 float around(float s){return expf(n()*s);}};                                   // 1, more or less by the share s
// smooth chance in space, about -1..1, one wave every SIZE metres
static float haze(V p,float size,uint32_t seed){const float x=p.x/size,y=p.y/size,z=p.z/size;const int i=int(floorf(x)),j=int(floorf(y)),k=int(floorf(z));float f[3]={x-i,y-j,z-k};for(auto& q:f)q=q*q*(3-2*q);float r=0;
 for(int c=0;c<8;c++){const int a=c&1,b=c>>1&1,d=c>>2;const uint32_t h=stir(uint32_t(i+a)*73856093u^uint32_t(j+b)*19349663u^uint32_t(k+d)*83492791u^seed*2654435761u);r+=(a?f[0]:1-f[0])*(b?f[1]:1-f[1])*(d?f[2]:1-f[2])*(float(h>>8)*(2/16777216.f)-1);}return clamp(r*1.6f,-1,1);}
static inline float toLin(float s){return s<=.04045f?s/12.92f:powf((s+.055f)/1.055f,2.4f);}
static inline float toSrgb(float l){return l<=.0031308f?l*12.92f:1.055f*powf(l,1/2.4f)-.055f;}
enum Zone{Scalp,Brow,Lip,Beard,Lash,Stubble,Zones};

// ---- input
struct Map{int w=0,h=0;const uint8_t* pl[15]={};std::vector<uint16_t> lid[4];          // planes in the order of LAYOUT4.md, 13 to 15 = the untouched old picture in the same layout (R G B, black = nothing there); lids: his right upper, lower, left upper, lower
 float at(int k,float u,float v)const{const float x=clamp(u*w-.5f,0,w-1.001f),y=clamp(v*h-.5f,0,h-1.001f);const int i=int(x),j=int(y);const float s=x-i,t=y-j;const uint8_t* p=pl[k]+size_t(j)*w+i;return (p[0]*(1-s)+p[1]*s)*(1-t)+(p[w]*(1-s)+p[w+1]*s)*t;}};
struct Head{const uint8_t* v=nullptr;uint32_t nv=0;const uint16_t* ix=nullptr;uint32_t ni=0;V O;   // near mesh, 60 bytes a corner (place 0, normal 20, picture 36)
 V place(uint32_t i)const{V r;memcpy(&r,v+size_t(i)*60,12);return r;} V normal(uint32_t i)const{V r;memcpy(&r,v+size_t(i)*60+20,12);return r;}
 void uv(uint32_t i,float& a,float& b)const{memcpy(&a,v+size_t(i)*60+36,4);memcpy(&b,v+size_t(i)*60+40,4);}};
// places on the face that are the same dot of the picture on everybody
struct Marks{V nose,chin,jaw,nasion,brow,crown,back,mouthR,mouthL,eyeInR,eyeInL,eyeOutR,eyeOutL,earTopR,earTopL,earLowR,earLowL,earR,earL,wingR,wingL,lipUp,lipLow;};

// ---- recipe: what kind of hair
enum Style{Bald,Back,Forward,Side,Afro,Long,Bun,Braids};
struct Recipe{int style=Back;uint32_t seed=11;bool man=true;
 float scalp=170,top=.026f,side=.011f,nape=.008f,rise=.24f,big=.0150f,bigPull=.30f,lock=.0060f,lockPull=.56f,tuft=.0021f,tuftPull=.52f,yaw=.05f,lockYaw=.10f,loose=.035f,shorter=.16f,wave=.0020f,waveLen=.034f,frizz=.00016f,flip=.0045f,curl=0,pitch=.0026f,lift=0,ramp=.012f,edge=.10f;   // hairs a cm2, metres, shares, radians
 float burn=.012f;                                                                                                            // sideburn
 float brow=120,browLen=.0076f,beard=170,beardLen=.0078f,lip=190,lipLen=.0066f,lash=150,lashLen=.0072f,stubble=60,stubLen=.0014f;
 float high=.0065f,over=.0025f;                                                   // thickest layer of combed hair; how far tips may pass the border of the hair
 float white=-1,var=.22f,grey=3.2f,beardGain=1.7f,deep=.74f,soil=.42f,thin=.30f,browDeep=.45f,bright=1,wisps=.10f,beardBend=.22f,wall=230,freeHang=1.2f,cut=.0018f,sunk=.001f,floor=.80f,here=0,fore=1,spread=.0007f,fine=.65f,piece=.042f,thick=1,strand=1.4f,lockWide=.013f,between=.38f,beardCover=.50f,fringe=320,fringeWide=.0175f,fringeLen=.40f,down=95,downWide=.011f,thin_=.024f,tipPull=1.5f,mixBeard=.10f,real=0,roots=101,volume=.0250f,full=.120f,gleam=3.1f,rollUp=.0010f,dome=.42f,partWide=.0016f,napeUp=.003f,below=.045f,partX=.004f,broken=.012f,browLow=.0012f,browFlat=.85f,backUp=0,backFull=.45f,backSwell=.45f,rootBrown=0,bandGap=.0024f,cross=0,free=0,slim=0,arc=3.2f,round=0,inkShare=0,ink=.70f,swell=.007f,closeIn=.010f,cheek=.007f,whorl=.95f,rich=.18f,rootDark=.30f,tipLight=1.10f;             // fringe: thin single hairs a cm2 where the picture only paints the hairline, over fringeWide metres outside it, fringeLen of the length beside it; down: the same round the beard; thin_: their half width in mm; tipPull: a lock is weak near the root and strong at the tip; mixBeard: how different two beard hairs are
                                                        // white: share of white hairs, -1 = read from the picture
 void set(const char* k,float v){
#define F_(n) if(!strcmp(k,#n)){n=v;return;}
  F_(scalp)F_(top)F_(side)F_(nape)F_(rise)F_(lock)F_(lockPull)F_(tuft)F_(tuftPull)F_(yaw)F_(lockYaw)F_(loose)F_(wave)F_(curl)F_(big)F_(bigPull)F_(shorter)F_(waveLen)F_(frizz)F_(flip)F_(pitch)F_(lift)F_(ramp)F_(edge)F_(deep)F_(soil)F_(thin)F_(browDeep)F_(bright)F_(wisps)F_(beardBend)F_(wall)F_(freeHang)F_(cut)F_(sunk)F_(floor)F_(here)F_(fore)F_(spread)F_(fine)F_(piece)F_(thick)F_(strand)F_(lockWide)F_(between)F_(burn)F_(grey)F_(beardGain)F_(brow)F_(browLen)F_(beard)F_(beardLen)F_(lip)F_(lipLen)F_(lash)F_(lashLen)F_(stubble)F_(stubLen)F_(white)F_(var)F_(high)F_(over)F_(fringe)F_(fringeWide)F_(fringeLen)F_(down)F_(downWide)F_(thin_)F_(tipPull)F_(mixBeard)F_(real)F_(roots)F_(volume)F_(rollUp)F_(swell)F_(broken)F_(browLow)F_(browFlat)F_(backUp)F_(backFull)F_(backSwell)F_(rootBrown)F_(bandGap)F_(cross)F_(free)F_(slim)F_(arc)F_(round)F_(inkShare)F_(ink)F_(dome)F_(partWide)F_(napeUp)F_(cheek)F_(closeIn)F_(whorl)F_(rich)F_(rootDark)F_(tipLight)F_(full)F_(gleam)F_(below)F_(partX)F_(beardCover)
#undef F_
  if(!strcmp(k,"style"))style=int(v);else if(!strcmp(k,"seed"))seed=uint32_t(v);else if(!strcmp(k,"man"))man=v>0;}
 void words(const char* s){while(*s){while(*s==' ')s++;char k[24];int n=0;while(*s&&*s!='='&&*s!=' '&&n<23)k[n++]=*s++;k[n]=0;if(*s!='='){while(*s&&*s!=' ')s++;continue;}char* e=nullptr;const float v=strtof(s+1,&e);if(e<=s+1)break;s=e;set(k,v);}}};

// ---- output
#pragma pack(push,1)
struct Piece{int16_t p[4][4];uint8_t c[4];};
struct Top{uint32_t sign=0x31535248,version=1,pieces=0,hairs=0;float O[3]={},unit=.00002f,radius[6]={.040f,.040f,.045f,.048f,.040f,.038f};uint32_t flags=1,zero=0;};
#pragma pack(pop)
static_assert(sizeof(Piece)==36&&sizeof(Top)==64,"HRS1");
struct Told{int n[Zones]={};float cm2[Zones]={},ms=0;int deep=0;float longest[Zones]={};};
struct Out{Top top;std::vector<Piece> p;std::vector<uint16_t> corner;std::vector<V> root;std::vector<float> uv;std::vector<uint8_t> zone;Told told;};   // root, uv, zone: one a hair, for the picture under the hair

// ---- the skin: corners of one place become one point, so nothing here sees the borders of the picture
struct Skin{std::vector<V> p,n;std::vector<int> to,tri,from,nb;std::vector<uint32_t> cor;std::vector<float> nl,area;const Head* h=nullptr;
 int points()const{return int(p.size());} int tris()const{return int(tri.size()/3);}
 void make(const Head& hd){h=&hd;struct K{int x,y,z;uint32_t i;};std::vector<K> k(hd.nv);for(uint32_t i=0;i<hd.nv;i++){const V q=hd.place(i);k[i]={int(floorf(q.x*20000+.5f)),int(floorf(q.y*20000+.5f)),int(floorf(q.z*20000+.5f)),i};}
  std::sort(k.begin(),k.end(),[](const K& a,const K& b){return a.x!=b.x?a.x<b.x:a.y!=b.y?a.y<b.y:a.z!=b.z?a.z<b.z:a.i<b.i;});to.assign(hd.nv,0);
  for(size_t i=0;i<k.size();i++){if(!i||k[i].x!=k[i-1].x||k[i].y!=k[i-1].y||k[i].z!=k[i-1].z){p.push_back(hd.place(k[i].i));n.push_back({});}to[k[i].i]=int(p.size())-1;n.back()=n.back()+hd.normal(k[i].i);}for(auto& q:n)q=unit(q);
  std::vector<std::pair<int,int>> e;for(uint32_t t=0;t+2<hd.ni;t+=3){const int a=to[hd.ix[t]],b=to[hd.ix[t+1]],c=to[hd.ix[t+2]];if(a==b||b==c||a==c)continue;const float s=len(cross(p[b]-p[a],p[c]-p[a]))*.5f;if(s<1e-11f)continue;
   for(int j=0;j<3;j++)cor.push_back(hd.ix[t+j]);tri.insert(tri.end(),{a,b,c});area.push_back(s);for(auto q:{std::make_pair(a,b),std::make_pair(b,c),std::make_pair(c,a)}){e.push_back(q);e.push_back({q.second,q.first});}}
  std::sort(e.begin(),e.end());e.erase(std::unique(e.begin(),e.end()),e.end());from.assign(p.size()+1,0);for(auto& q:e){from[q.first+1]++;nb.push_back(q.second);nl.push_back(len(p[q.first]-p[q.second]));}for(size_t i=0;i<p.size();i++)from[i+1]+=from[i];}
 V spot(int t,float a,float b,V* nn=nullptr)const{const int* q=&tri[size_t(t)*3];const float c=1-a-b;if(nn)*nn=unit(n[q[0]]*c+n[q[1]]*a+n[q[2]]*b);return p[q[0]]*c+p[q[1]]*a+p[q[2]]*b;}
 void pic(int t,float a,float b,float& u,float& v)const{const uint32_t* q=&cor[size_t(t)*3];float x[3],y[3];for(int j=0;j<3;j++)h->uv(q[j],x[j],y[j]);const float c=1-a-b;u=x[0]*c+x[1]*a+x[2]*b;v=y[0]*c+y[1]*a+y[2]*b;}
 float on(const std::vector<float>& f,int t,float a,float b)const{const int* q=&tri[size_t(t)*3];return f[q[0]]*(1-a-b)+f[q[1]]*a+f[q[2]]*b;}
 V on(const std::vector<V>& f,int t,float a,float b)const{const int* q=&tri[size_t(t)*3];return f[q[0]]*(1-a-b)+f[q[1]]*a+f[q[2]]*b;}
 // goes over the whole skin in small steps: fn(triangle, a, b, u, v, share of area); a point gets the sum of its three triangles' shares by put()
 template<class Fn> void over(float perMm2,int most,Fn&& fn)const{for(int t=0;t<tris();t++){const int c=int(clamp(area[t]*1e6f*perMm2,1,float(most)));Dice d(77,uint32_t(t));for(int i=0;i<c;i++){const float r=sqrtf((i+d.u())/c),q=d.u(),a=r*(1-q),b=r*q;float x,y;pic(t,a,b,x,y);fn(t,a,b,x,y,area[t]/c);}}}
 template<class T> void put(std::vector<T>& f,int t,float a,float b,T v)const{const int* q=&tri[size_t(t)*3];f[q[0]]=f[q[0]]+v*(1-a-b);f[q[1]]=f[q[1]]+v*a;f[q[2]]=f[q[2]]+v*b;}
 template<class T> void smooth(std::vector<T>& f,int times,float k=.6f)const{std::vector<T> g(f.size());for(int r=0;r<times;r++){for(size_t i=0;i<p.size();i++){T s=f[i]*0.f;float w=0;for(int j=from[i];j<from[i+1];j++){const float a=1/(nl[j]+.0004f);s=s+f[nb[j]]*a;w+=a;}g[i]=w>0?f[i]*(1-k)+s*(k/w):f[i];}f.swap(g);}}
 // way to the line where f passes TH, in metres: more than 0 inside, less outside
 void shore(const std::vector<float>& f,float th,std::vector<float>& d)const{const float far_=1;d.assign(p.size(),far_);typedef std::pair<float,int> Q;for(int in=0;in<2;in++){std::vector<float> e(p.size(),far_);std::priority_queue<Q,std::vector<Q>,std::greater<Q>> q;
   for(size_t i=0;i<p.size();i++)if((f[i]>th)==(in==1))for(int j=from[i];j<from[i+1];j++){const float g=f[nb[j]];if((g>th)!=(f[i]>th)){const float s=fabsf(f[i]-th)/std::max(1e-6f,fabsf(f[i]-g))*nl[j];if(s<e[i]){e[i]=s;q.push({s,int(i)});}}}
   while(!q.empty()){const Q a=q.top();q.pop();if(a.first>e[a.second])continue;for(int j=from[a.second];j<from[a.second+1];j++){const int o=nb[j];if((f[o]>th)!=(in==1))continue;const float s=a.first+nl[j]*.95f;if(s<e[o]){e[o]=s;q.push({s,o});}}}
   for(size_t i=0;i<p.size();i++)if((f[i]>th)==(in==1))d[i]=in?e[i]:-e[i];}}
};
static V nearestTo(const Head& h,float u,float v){float b=9;uint32_t k=0;for(uint32_t i=0;i<h.nv;i++){float x,y;h.uv(i,x,y);const float d=(x-u)*(x-u)+(y-v)*(y-v);if(d<b){b=d;k=i;}}return h.place(k);}
static void marks(const Head& h,Marks& m){struct{V* p;float u,v;}t[]={{&m.nose,.5f,.5527f},{&m.chin,.5f,.7332f},{&m.jaw,.5f,.7824f},{&m.nasion,.4925f,.4419f},{&m.brow,.5f,.3889f},{&m.crown,.3078f,.0221f},{&m.back,.0265f,.2209f},{&m.mouthR,.4637f,.6616f},{&m.mouthL,.5365f,.6625f},
  {&m.eyeInR,.4389f,.4505f},{&m.eyeInL,.5613f,.4511f},{&m.eyeOutR,.409f,.4474f},{&m.eyeOutL,.5906f,.4479f},{&m.earTopR,.2049f,.4227f},{&m.earTopL,.7951f,.4227f},{&m.earLowR,.2038f,.5506f},{&m.earLowL,.7962f,.5506f},{&m.earR,.2155f,.4896f},{&m.earL,.7845f,.4896f},
  {&m.wingR,.4708f,.5573f},{&m.wingL,.5292f,.5573f},{&m.lipUp,.4972f,.6537f},{&m.lipLow,.4995f,.6671f}};for(auto& q:t)*q.p=nearestTo(h,q.u,q.v);}

// ---- the air around the head: how far to the skin, which way is out, which way the hair is combed there
struct Air{V lo;int n[3]={};float c=.003f;std::vector<float> d,e;std::vector<int8_t> dir;std::vector<int> tr;const Skin* sk=nullptr;
 struct At{float d,e;V n,f;};           // d: height over the skin, e: way to the border of the hair (more than 0 inside)
 static V close(V p,V a,V b,V c,float& s,float& t){const V ab=b-a,ac=c-a,ap=p-a;const float d1=dot(ab,ap),d2=dot(ac,ap);if(d1<=0&&d2<=0){s=t=0;return a;}const V bp=p-b;const float d3=dot(ab,bp),d4=dot(ac,bp);if(d3>=0&&d4<=d3){s=1;t=0;return b;}
  const float vc=d1*d4-d3*d2;if(vc<=0&&d1>=0&&d3<=0){s=d1/(d1-d3);t=0;return a+ab*s;}const V cp=p-c;const float d5=dot(ab,cp),d6=dot(ac,cp);if(d6>=0&&d5<=d6){s=0;t=1;return c;}const float vb=d5*d2-d1*d6;if(vb<=0&&d2>=0&&d6<=0){s=0;t=d2/(d2-d6);return a+ac*t;}
  const float va=d3*d6-d5*d4;if(va<=0&&d4-d3>=0&&d5-d6>=0){t=(d4-d3)/((d4-d3)+(d5-d6));s=1-t;return b+(c-b)*t;}const float q=1/(va+vb+vc);s=vb*q;t=vc*q;return a+ab*s+ac*t;}
 // deep: the middle of the head, farther from the skin than the field reaches, counts as inside. Without it hairs of a piece began in there and came out through the crown
 void make(const Skin& s,const std::vector<V>& flow,const std::vector<float>& shore,float room,int layers,bool deep=false){sk=&s;V hi{-9,-9,-9};lo={9,9,9};for(auto& q:s.p){lo={std::min(lo.x,q.x),std::min(lo.y,q.y),std::min(lo.z,q.z)};hi={std::max(hi.x,q.x),std::max(hi.y,q.y),std::max(hi.z,q.z)};}
  const V r{room,room,room};lo=lo-r;hi=hi+r;n[0]=int((hi.x-lo.x)/c)+2;n[1]=int((hi.y-lo.y)/c)+2;n[2]=int((hi.z-lo.z)/c)+2;const size_t N=size_t(n[0])*n[1]*n[2];d.assign(N,room+.01f);tr.assign(N,-1);std::vector<float> a(N,0),b(N,0);std::vector<int> line;
  auto id=[&](int x,int y,int z){return(size_t(z)*n[1]+y)*n[0]+x;};auto cell=[&](size_t i){return V{lo.x+(i%n[0])*c,lo.y+(i/n[0]%n[1])*c,lo.z+(i/(size_t(n[0])*n[1]))*c};};
  auto test=[&](size_t i,int t,V q){float u,v;const V z=close(q,s.p[s.tri[size_t(t)*3]],s.p[s.tri[size_t(t)*3+1]],s.p[s.tri[size_t(t)*3+2]],u,v)-q;const float l=dot(z,z);if(tr[i]<0||l<d[i]){d[i]=l;tr[i]=t;a[i]=u;b[i]=v;}};
  for(int t=0;t<s.tris();t++){V l{9,9,9},g{-9,-9,-9};for(int j=0;j<3;j++){const V q=s.p[s.tri[size_t(t)*3+j]];l={std::min(l.x,q.x),std::min(l.y,q.y),std::min(l.z,q.z)};g={std::max(g.x,q.x),std::max(g.y,q.y),std::max(g.z,q.z)};}
   const int x0=int((l.x-lo.x)/c),x1=int((g.x-lo.x)/c)+1,y0=int((l.y-lo.y)/c),y1=int((g.y-lo.y)/c)+1,z0=int((l.z-lo.z)/c),z1=int((g.z-lo.z)/c)+1;
   for(int z=z0;z<=z1;z++)for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){const size_t i=id(x,y,z);test(i,t,cell(i));}}
  for(size_t i=0;i<N;i++)if(tr[i]>=0)line.push_back(int(i));const int st[6]={1,-1,n[0],-n[0],n[0]*n[1],-n[0]*n[1]};
  auto edge=[&](size_t i){const int x=int(i%n[0]),y=int(i/n[0]%n[1]),z=int(i/(size_t(n[0])*n[1]));return x<1||y<1||z<1||x>n[0]-2||y>n[1]-2||z>n[2]-2;};
  for(int r_=0;r_<layers&&!line.empty();r_++){std::vector<int> next;for(int i:line){if(edge(i))continue;for(int q:st)if(tr[size_t(i+q)]<0){tr[size_t(i+q)]=-2-r_;next.push_back(i+q);}}      // -2-r: being filled
   std::sort(next.begin(),next.end());next.erase(std::unique(next.begin(),next.end()),next.end());std::vector<int> got(next.size(),-1);
   for(size_t k=0;k<next.size();k++){const size_t i=next[k];const V q=cell(i);int best=-1;float bd=1e9f,ba=0,bb=0;int seen[6],ns=0;for(int o:st){const int64_t j=int64_t(i)+o;if(j<0||j>=int64_t(N)||tr[size_t(j)]<0)continue;const int t=tr[size_t(j)];bool dup=false;for(int e=0;e<ns;e++)dup|=seen[e]==t;if(dup)continue;seen[ns++]=t;
      float u,v;const V z=close(q,s.p[s.tri[size_t(t)*3]],s.p[s.tri[size_t(t)*3+1]],s.p[s.tri[size_t(t)*3+2]],u,v)-q;const float l=dot(z,z);if(l<bd){bd=l;best=t;ba=u;bb=v;}}got[k]=best;d[i]=bd;a[i]=ba;b[i]=bb;}
   for(size_t k=0;k<next.size();k++)tr[size_t(next[k])]=got[k];line.swap(next);}
  dir.assign(N*6,0);e.assign(N,-1);for(size_t i=0;i<N;i++){if(tr[i]<0){d[i]=room;continue;}e[i]=clamp(s.on(shore,tr[i],a[i],b[i]),-.05f,.05f);V nn;const V q=s.spot(tr[i],a[i],b[i],&nn);const V f=s.on(flow,tr[i],a[i],b[i]);const V w=cell(i)-q;const float l=len(w);d[i]=dot(w,nn)<0?-l:l;const V o=l>.0015f&&d[i]>0?unit(mix(w*(1/l),nn,.35f)):nn;int8_t* z=&dir[i*6];z[0]=int8_t(o.x*127);z[1]=int8_t(o.y*127);z[2]=int8_t(o.z*127);z[3]=int8_t(f.x*127);z[4]=int8_t(f.y*127);z[5]=int8_t(f.z*127);}
  if(deep){std::vector<uint8_t> seen_(N,0);for(size_t at_=0;at_<line.size();at_++){const size_t i=size_t(line[at_]);if(edge(i))continue;for(int q:st){const size_t j=size_t(int64_t(i)+q);if(tr[j]>=0||seen_[j])continue;seen_[j]=1;d[j]=d[i]<0?-room:room;line.push_back(int(j));}}}}
 // the place of the skin below p
 int below(V p,float& a,float& b)const{const int x=int(clamp((p.x-lo.x)/c+.5f,0,n[0]-1.f)),y=int(clamp((p.y-lo.y)/c+.5f,0,n[1]-1.f)),z=int(clamp((p.z-lo.z)/c+.5f,0,n[2]-1.f));const int t=tr[(size_t(z)*n[1]+y)*n[0]+x];if(t>=0)close(p,sk->p[sk->tri[size_t(t)*3]],sk->p[sk->tri[size_t(t)*3+1]],sk->p[sk->tri[size_t(t)*3+2]],a,b);return t;}
 At at(V p)const{const float x=clamp((p.x-lo.x)/c,0,n[0]-1.001f),y=clamp((p.y-lo.y)/c,0,n[1]-1.001f),z=clamp((p.z-lo.z)/c,0,n[2]-1.001f);const int i=int(x),j=int(y),k=int(z);const float a=x-i,b=y-j,e=z-k;At r{0,0,{},{}};const size_t o=(size_t(k)*n[1]+j)*n[0]+i;
  for(int q=0;q<8;q++){const float w=(q&1?a:1-a)*(q&2?b:1-b)*(q&4?e:1-e);const size_t m=o+(q&1)+(q&2?n[0]:0)+(q&4?size_t(n[0])*n[1]:0);const int8_t* g=&dir[m*6];r.d+=d[m]*w;r.e+=this->e[m]*w;r.n=r.n+V{float(g[0]),float(g[1]),float(g[2])}*w;r.f=r.f+V{float(g[3]),float(g[4]),float(g[5])}*w;}r.n=unit(r.n);r.f=unit(r.f);return r;}
};

#include "NpcGrowZones.h"
}
