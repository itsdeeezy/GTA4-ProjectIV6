#pragma once
// Which pixels are car paint, rims and chrome. Project IV6, our own code.
// The game's own car shaders write their surfaces as always; behind the last line stand three more: the fourth channel of the third picture (nobody
// reads it) says what it is, the game's own make-believe mirror goes to sleep (CarPaint.hlsl does that with rays), and how clean the lacquer is moves into the second.
#include <d3d9.h>
#include <unordered_map>
#include <vector>
#include <cstdio>
namespace iv6rt {
struct Lacquer {
 enum Kind{None,Paint,Rims,Chrome};
 std::unordered_map<UINT64,int> files;struct Later{std::vector<DWORD> code;int kind;};std::unordered_map<const void*,Later> wait;std::unordered_map<const void*,IDirect3DPixelShader9*> made;bool on=false;
 static int of(const wchar_t* f){return wcsstr(f,L"gta_vehicle_paint")?Paint:wcsstr(f,L"gta_vehicle_rims")?Rims:wcsstr(f,L"gta_vehicle_chrome")?Chrome:None;}
 static bool rewrite(const DWORD* in,size_t n,int kind,std::vector<DWORD>& out){
  if(n<4||in[0]!=0xffff0300)return false;out.assign(in,in+n);bool third=false,used=false;size_t i=1,x=0,normal=0;const UINT C=217;
  while(i<n&&in[i]!=0xffff){const DWORD t=in[i],o=t&0xffff;if(o==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15;if((t>>31)||i+len>=n)return false;
   for(UINT k=1;k<=(o==81?1:o==31?0:len);k++){const DWORD p=in[i+k];if((p>>31)&&((((p>>28)&7)|((p>>8)&0x18))==2)&&(p&0x7ff)==C)used=true;}
   if(len&&o!=81&&o!=31){const DWORD d=in[i+1];if((((d>>28)&7)|((d>>8)&0x18))==8){const UINT r=d&0x7ff,m=(d>>16)&15;if(r==2){third=true;if(m==1)x=i+1;}if(r==1&&m==7&&o==5&&kind==Paint)normal=i+3;}}      // 8: an output picture
   i+=1+len;}
  if(i>=n||!third||!x||used)return false;
  out[x]=(out[x]&~0xf0000u)|0x20000;      // how much it shone -> y; what stood in y is written later and has to go
  for(size_t k=1;k<i;){const DWORD t=out[k],o=t&0xffff;if(o==0xfffe){k+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15;
   if(k+1!=x&&len&&o!=81&&o!=31){DWORD& d=out[k+1];if((((d>>28)&7)|((d>>8)&0x18))==8&&(d&0x7ff)==2&&((d>>16)&15)==2)d=(d&~0xf0000u)|0x10000;}k+=1+len;}
  const float mark[4]={0,(kind==Paint?200:kind==Rims?176:152)/255.f,1/255.f,0};
  if(normal)out[normal]=0xA0000000u|C|(0xAAu<<16);      // the packed direction: 256 steps into 255 places made two of them one, a seam across every door
  out.resize(i);out.insert(out.end(),{1u|(2u<<24),0x80000800u|2|(9u<<16),0xA0000000u|C|(0x54u<<16),0xffffu});      // mov oC2.xw, c217.xyyy
  DWORD def[6]={81u|(5u<<24),0xA0000000u|C|0xf0000u};memcpy(def+2,mark,16);size_t at=1;while(at<out.size()&&(out[at]&0xffff)==0xfffe)at+=1+((out[at]>>16)&0x7fff);out.insert(out.begin()+at,def,def+6);return true;}
 void seen(const void* s,const DWORD* code,UINT bytes,UINT64 hash){const auto f=files.find(hash);if(f!=files.end())wait[s]={std::vector<DWORD>(code,code+bytes/4),f->second};}
 // The program to use in place of the game's, or none.
 IDirect3DPixelShader9* use(IDirect3DDevice9* d,IDirect3DPixelShader9* s){
  if(!on||!s||wait.empty())return nullptr;auto q=made.find(s);if(q!=made.end())return q->second;const auto w=wait.find(s);if(w==wait.end())return nullptr;
  IDirect3DPixelShader9* p=nullptr;std::vector<DWORD> c;if(rewrite(w->second.code.data(),w->second.code.size(),w->second.kind,c)&&FAILED(d->CreatePixelShader(c.data(),&p)))p=nullptr;made.emplace(s,p);return p;}
 void gone(const void* s){wait.erase(s);const auto q=made.find(s);if(q!=made.end()){if(q->second)q->second->Release();made.erase(q);}}
 void release(){for(auto& q:made)if(q.second)q.second->Release();made.clear();}
};
}
