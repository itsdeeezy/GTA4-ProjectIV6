#pragma once
// The leaves, the grass and the lawns of New York through the year. Project IV6, our own code, after the seasons of "The Living Continent".
// The game's tree, grass and ground shaders get ten instructions behind the line that reads their picture: what is green takes the colour of the
// season, brown bark, paving and snow stay as they are. Each tree has its own timing and its own autumn colour, from the place where it stands.
// The date comes with the weather page (LivingWater.asi). Season 0 in VIWinter.ini, winter all year: nothing is changed, not one shader is made.
#include "WeatherPage.h"
#include <d3d9.h>
#include <array>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cmath>
#include <algorithm>
namespace iv6rt {
struct Seasons {
 enum Kind{None,Leaves,Grass,Lawn};
 struct Look{float tint[3],amount,scale,g,drop,b;};
 std::unordered_map<UINT64,int> files;      // programs of the game's own shader files: what they draw
 struct Made{IDirect3DPixelShader9* ps;int kind;};
 std::unordered_map<const void*,Made> made;const void* asked=nullptr;int kind=None;bool on=false;float month=6,snow=0;const WeatherPage* page=nullptr;DWORD looked=0,game=0;UINT drawn=0;
 std::vector<std::array<float,8>> trees;std::unordered_set<UINT64> counted;      // the trees of this picture, for what falls from them
 static int of(const wchar_t* f){return wcsstr(f,L"gta_trees")?Leaves:wcsstr(f,L"gta_grass")?Grass:wcsstr(f,L"gta_terrain")?Lawn:None;}
 static DWORD dst(UINT r,UINT mask,bool sat=false){return 0x80000000u|r|(mask<<16)|(sat?1u<<20:0);}
 static DWORD src(UINT r,UINT swizzle=0xE4,bool c=false,bool neg=false){return 0x80000000u|(c?0x20000000u:0)|(r&0x7ff)|(swizzle<<16)|(neg?1u<<24:0);}
 static DWORD op(UINT o,UINT n){return o|(n<<24);}
 // A copy of the program in which every picture of a surface (s0, for ground also its other layers) goes through the season.
 static bool rewrite(const DWORD* in,size_t n,int kind,std::vector<DWORD>& out){
  UINT used=0;std::vector<size_t> at;size_t i=1;if(n<4||in[0]!=0xffff0300)return false;
  while(i<n&&in[i]!=0xffff){const DWORD t=in[i],o=t&0xffff;if(o==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15;if((t>>31)||i+len>=n)return false;
   if(o!=81&&o!=31&&o!=47&&o!=48)for(UINT k=1;k<=len;k++){const DWORD p=in[i+k];if((p>>31)&&!((p>>28)&7)&&!((p>>11)&3))used|=1u<<(p&31);}
   if(o==66&&len==3&&((in[i+3]&0x7ff)==0||(kind==Lawn&&(in[i+3]&0x7ff)<4))&&((in[i+1]>>16)&15)==15&&!((in[i+1]>>28)&7))at.push_back(i+1+len);
   i+=1+len;}
  if(i>=n||at.empty())return false;UINT a=32,b=32;for(UINT r=0;r<32;r++)if(!(used>>r&1)){if(a==32)a=r;else{b=r;break;}}if(b==32)return false;
  const UINT X=0,Y=0x55,Z=0xAA,W=0xFF,T=190,S=191,L=192;out.assign(in,in+1);size_t from=1;
  for(size_t p:at){out.insert(out.end(),in+from,in+p);from=p;const UINT r=in[p-3]&0x7ff;
   auto put=[&](std::initializer_list<DWORD> v){out.insert(out.end(),v);};
   put({op(8,3),dst(a,1),src(r),src(L,0xE4,true)});                                            // a.x: how bright
   put({op(2,3),dst(a,2),src(r,Y),src(r,X,false,true)});                                        // green over red
   put({op(4,4),dst(a,2,true),src(a,Y),src(S,X,true),src(S,Y,true)});
   put({op(2,3),dst(a,4),src(r,Y),src(r,Z,false,true)});                                        // green over blue
   put({op(4,4),dst(a,4,true),src(a,Z),src(S,X,true),src(S,W,true)});
   put({op(5,3),dst(a,4),src(a,Y),src(a,Z)});                                                   // a.z: a green leaf
   put({op(5,3),dst(a,2),src(a,Z),src(T,W,true)});
   put({op(5,3),dst(b,7),src(a,X),src(T,0xE4,true)});
   put({op(18,4),dst(r,7),src(a,Y),src(b),src(r)});
   if(kind!=Lawn)put({op(4,4),dst(r,8),src(a,Z),src(S,Z,true,true),src(r,W)});}                // the leaf falls: nothing is left of it
  out.insert(out.end(),in+from,in+i+1);return true;}
 // ---- the year ----
 static float up(float a,float b,float x){x=std::min(1.f,std::max(0.f,(x-a)/(b-a)));return x*x*(3-2*x);}
 static void mix(float* o,const float* b,float k){for(int i=0;i<3;i++)o[i]+=(b[i]-o[i])*k;}
 static float chance(float x,float y,float k){const float s=std::sin(x*12.9898f+y*78.233f+k*37.719f)*43758.547f;return s-std::floor(s);}
 // Months: 0 = 1 January. New York: buds in the middle of April, full in the middle of May, the best colour around the first of November, bare by December.
 static Look leaves(float m,float x,float y){
  const float own=chance(std::floor(x*.5f),std::floor(y*.5f),1),sort=chance(std::floor(x*.5f),std::floor(y*.5f),2),o=(own-.5f)*.9f;Look l{{1,1,1},0,12,.35f,0,.25f};
  const float spring=m+o*.7f,fall=m+o;static const float fresh[3]={1.02f,1.27f,.52f},colour[5][3]={{1.52f,1.22f,.44f},{1.55f,.98f,.42f},{1.50f,.70f,.42f},{1.28f,1.12f,.52f},{1.22f,.92f,.55f}},brown[3]={1.16f,.90f,.60f};
  if(fall>8.2f||spring<3.3f){const int k=std::min(4,int(sort*5));for(int i=0;i<3;i++)l.tint[i]=colour[k][i];mix(l.tint,brown,up(10.1f,10.9f,fall));l.amount=fall>8.2f?.92f*up(8.7f,9.9f,fall):.92f;l.drop=fall>8.2f?1.15f*up(9.9f,10.9f,fall):1.15f;}
  else {for(int i=0;i<3;i++)l.tint[i]=fresh[i];l.scale=7;l.g=2.7f;l.b=-.30f;l.amount=.86f;static const float full[3]={.80f,1.10f,.40f};mix(l.tint,full,up(4.5f,5.8f,spring));l.drop=1.15f*(1-up(3.35f,4.3f,spring));if(m>6.6f){static const float late[3]={1.1f,1.1f,.62f};mix(l.tint,late,.5f*up(6.8f,8.2f,m));l.amount=.86f*(1-up(7.9f,8.25f,fall));}}
  return l;}
 static Look grass(float m){
  static const float fresh[3]={.96f,1.20f,.50f},dry[3]={1.30f,1.14f,.66f},straw[3]={1.24f,1.08f,.74f};Look l{{1,1,1},0,10,.15f,0,.12f};
  if(m<4.6f||m>10.6f){for(int i=0;i<3;i++)l.tint[i]=straw[i];l.amount=.82f;if(m<4.6f){mix(l.tint,fresh,up(2.6f,3.6f,m));l.amount=.82f-.5f*up(3.4f,4.6f,m);}}
  else if(m<6.2f){for(int i=0;i<3;i++)l.tint[i]=fresh[i];l.amount=.55f;}
  else {for(int i=0;i<3;i++)l.tint[i]=fresh[i];const float a=.5f*(1-up(8.6f,9.2f,m));mix(l.tint,dry,.45f*up(6.4f,7.8f,m));mix(l.tint,straw,up(9.2f,10.6f,m));l.amount=std::max(a,.82f*up(9.3f,10.7f,m));}
  return l;}
 // ---- what main.cpp calls ----
 void read(DWORD now){if(now-looked<500)return;looked=now;if(!page&&game){char n[64];sprintf_s(n,"Local\\IV6Weather_%lu",game);HANDLE h=OpenFileMappingA(FILE_MAP_READ,FALSE,n);if(h){page=(const WeatherPage*)MapViewOfFile(h,FILE_MAP_READ,0,0,sizeof(WeatherPage));CloseHandle(h);}}
  on=false;if(page&&page->magic==WEATHER_MAGIC&&std::isfinite(page->month)&&page->month>=0&&page->month<=12&&page->season>.5f){on=true;month=page->month;snow=page->winter;}}
 void seen(const void* s,const DWORD* code,UINT bytes,UINT64 hash){const auto f=files.find(hash);if(f==files.end())return;wait[s]={std::vector<DWORD>(code,code+bytes/4),f->second};}
 struct Later{std::vector<DWORD> code;int kind;};std::unordered_map<const void*,Later> wait;
 IDirect3DPixelShader9* use(IDirect3DDevice9* d,IDirect3DPixelShader9* s){
  asked=s;kind=None;if(!on||!s||files.empty())return s;auto q=made.find(s);
  if(q==made.end()){const auto w=wait.find(s);if(w==wait.end())return s;Made m{nullptr,w->second.kind};std::vector<DWORD> c;if(rewrite(w->second.code.data(),w->second.code.size(),m.kind,c)&&FAILED(d->CreatePixelShader(c.data(),&m.ps)))m.ps=nullptr;q=made.emplace(s,m).first;}
  if(!q->second.ps)return s;kind=q->second.kind;return q->second.ps;}
 void draw(IDirect3DDevice9* d,const float (*world)[4]){
  if(!kind)return;drawn++;if(kind==Leaves&&trees.size()<2000){const float *o=world[3],up=std::sqrt(world[2][0]*world[2][0]+world[2][1]*world[2][1]+world[2][2]*world[2][2]);
   if(std::isfinite(o[0])&&std::isfinite(o[1])&&std::fabs(o[0])+std::fabs(o[1])>1&&up>.2f&&up<5&&counted.insert(UINT64(UINT(INT(o[0]*2)))<<32|UINT(INT(o[1]*2))).second)trees.push_back({o[0],o[1],o[2],8*up,1,1,1,chance(std::floor(o[0]*.5f),std::floor(o[1]*.5f),3)});}
  const Look l=kind==Leaves?leaves(month,world[3][0],world[3][1]):grass(month);const float c[12]={l.tint[0],l.tint[1],l.tint[2],l.amount,l.scale,l.g,l.drop,l.b,.30f,.55f,.15f,0};d->SetPixelShaderConstantF(190,c,3);}
 void gone(const void* s){wait.erase(s);const auto q=made.find(s);if(q!=made.end()){if(q->second.ps)q->second.ps->Release();made.erase(q);}}
 void release(){for(auto& q:made)if(q.second.ps)q.second.ps->Release();made.clear();kind=None;}
};
}
