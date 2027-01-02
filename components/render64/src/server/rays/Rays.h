#pragma once
// The one thing main.cpp knows of ray tracing: every call is cheap when it is off.
#include "WaveMark.h"
#include "Haze.h"
#include <bitset>
#include <vector>
#include "Host12.h"
#include "Seasons.h"
#include "Lacquer.h"
#include "../fsr/FsrOptions.h"
#include <tlhelp32.h>
#include <unordered_set>
#include <share.h>
#include <d3dcompiler.h>
namespace iv6rt {
struct Rays {
 Seasons year;Lacquer lacquer;
 Options opt;std::unique_ptr<Host> host;FILE* log=nullptr;bool broken=false,stale=false,wide=false,many=false;UINT rw=0,rh=0;int lastRays=-1;
 // What shines: the register of its strength, by pixel shader. And which vertex shaders move a mesh by bones.
 std::unordered_map<const void*,int> shines;std::unordered_map<const void*,bool> bones;std::unordered_map<const void*,UINT> hue;
 const void *ps=nullptr,*vs=nullptr,*tex0=nullptr;int shine=-1;bool skin=false;float pc[224][4]{};bool alphaTest=false;
 Scene state;      // lives as long as the device: the meshes of the game are written once
 FrameInfo before;LARGE_INTEGER then{},hz{};LightShare* share=nullptr;
 UINT seen[6]{},counted=0;
 static const wchar_t* folder(){static wchar_t p[MAX_PATH]{};if(!p[0]){GetModuleFileNameW(nullptr,p,MAX_PATH);for(int i=0;i<2;i++)if(wchar_t* q=wcsrchr(p,L'\\'))*q=0;}return p;}
 FILE* book(){if(!log){wchar_t p[MAX_PATH];swprintf_s(p,L"%s\\IV6_Logs\\iv6_rays.log",folder());log=_wfsopen(p,L"w",_SH_DENYWR);}return log;}
 void seasons(){static UINT told=0;if(!year.game)year.game=game();year.read(GetTickCount());if(year.on&&told!=year.made.size()&&book()){told=UINT(year.made.size());fprintf(log,"seasons: month %.2f, %zu of %zu leaf and ground shaders rewritten, %u draws so far\n",year.month,year.made.size(),year.files.size(),year.drawn);fflush(log);}}
 static DWORD game(){DWORD me=GetCurrentProcessId(),up=0;HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return 0;PROCESSENTRY32W e{sizeof e};for(BOOL k=Process32FirstW(s,&e);k;k=Process32NextW(s,&e))if(e.th32ProcessID==me)up=e.th32ParentProcessID;CloseHandle(s);return up;}
 const LightPage* lamps(LONG frame){
  if(!share){static DWORD at=0;if(GetTickCount()-at<1000)return nullptr;at=GetTickCount();char n[64];sprintf_s(n,"Local\\IV6Lights_%lu",game());HANDLE m=OpenFileMappingA(FILE_MAP_READ,FALSE,n);if(!m)return nullptr;share=(LightShare*)MapViewOfFile(m,FILE_MAP_READ,0,0,sizeof(LightShare));CloseHandle(m);if(!share)return nullptr;
   if(book())fprintf(log,"rays: lamps of the game found\n");}
  if(share->magic!=LIGHT_MAGIC)return nullptr;const LightPage& p=share->page[UINT(frame)%PAGES];if(p.frame==frame)return &p;return &share->page[UINT(share->now)%PAGES];}
 // ---- shaders ----
 void pixel(const void* s,const DWORD* code,UINT bytes){
  if(bytes>12&&code[1]==0x0001fffe&&code[2]==0x53365649){snows.insert(s);return;}
  snows.erase(s);
  int r=-1;const char* c=(const char*)code;static const char name[]="emissiveMultiplier";
  for(UINT i=0;i+sizeof name<=bytes&&r<0;i++)if(c[i]=='e'&&!memcmp(c+i,name,sizeof name)){      // the table of constants: name, set, register
   const char* t=nullptr;for(UINT k=0;k+4<bytes&&k<64;k+=4)if(!memcmp(c+k,"CTAB",4)){t=c+k+4;break;}
   if(t){const DWORD* h=(const DWORD*)t;const DWORD n=h[3],at=h[4];if(n<200&&size_t(t-c)+at+n*20<=bytes)for(DWORD k=0;k<n;k++){const DWORD* e=(const DWORD*)(t+at+k*20);if(c+i==t+e[0]&&(e[1]&0xffff)==2)r=int(e[1]>>16);}}break;}
  if(r>=0&&r<224)shines[s]=r;      // and, further down, whether only at night
  // The game ships its shaders without names: the registers they read say what they are. Glowing ones are known from the game's own shader files.
  if(!known){known=true;glowing();}const Code k=read(code,bytes);if(r>=0&&r<224&&k.r45)shines[s]=r|256;year.seen(s,code,bytes,k.hash);lacquer.seen(s,code,bytes,k.hash);{const auto t=tints.find(k.hash);if(t!=tints.end())tinted[s]=t->second;else tinted.erase(s);}if(k.sun)hours.insert(s);
  if(k.sun&&waters.count(k.hash))isSea[s]=k.far_;
  if(r<0){if(!known){known=true;glowing();}const auto g=glow.find(k.hash);if(g!=glow.end())shines[s]=g->second;}}
 struct Code{UINT64 hash=14695981039346656037ull;bool sun=false,r45=false,r66=false,r72=false,far_=false;size_t size=0;};
 static Code read(const DWORD* code,size_t bytes){
  Code r;const size_t n=bytes/4;std::bitset<256> use,own;size_t i=1;auto mix=[&](DWORD v){r.hash=(r.hash^v)*1099511628211ull;};
  while(i<n&&code[i]!=0xffff){const DWORD t=code[i],op=t&0xffff;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15;if((t>>31)||op>100||i+len>=n)return Code{0};
   mix(t);for(UINT k=1;k<=len;k++)mix(code[i+k]);
   if(op==81){if((code[i+1]&0x7ff)<256)own.set(code[i+1]&0x7ff);}
   else if(op!=31&&op!=47&&op!=48)for(UINT k=1;k<=len;k++){const DWORD p=code[i+k];if((p>>31)&&(((p>>28)&7)|((p>>8)&0x18))==2&&(p&0x7ff)<256)use.set(p&0x7ff);}
   i+=1+len;}
  if(i>=n)return Code{0};r.size=(i+1)*4;use&=~own;r.sun=use[17]&&use[18];r.r66=use[66];r.r45=use[45];r.r72=use[72];r.far_=use[209];return r;}
 std::unordered_map<UINT64,int> glow;bool known=false;std::unordered_set<UINT64> waters;std::unordered_map<const void*,bool> isSea;bool onSea=false,logSea=false;IV6Amd::Ref<IDirect3DPixelShader9> white[2];
 void glowing(){      // every *emissive*.fxc of the game and of the mods over it
  static const wchar_t* const home[]={L"common\\shaders",L"update\\common\\shaders"};UINT files=0;
  for(const wchar_t* h:home){wchar_t p[MAX_PATH];swprintf_s(p,L"%s\\%s\\win32_30*",folder(),h);WIN32_FIND_DATAW d;HANDLE a=FindFirstFileW(p,&d);if(a==INVALID_HANDLE_VALUE)continue;
   do{if(!(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))continue;wchar_t q[MAX_PATH];swprintf_s(q,L"%s\\%s\\%s\\*.fxc",folder(),h,d.cFileName);WIN32_FIND_DATAW e;HANDLE b=FindFirstFileW(q,&e);if(b==INVALID_HANDLE_VALUE)continue;
    do{const int grows=Seasons::of(e.cFileName),body=Lacquer::of(e.cFileName);const bool wagon=wcsstr(e.cFileName,L"gta_vehicle")!=nullptr;if(!wagon&&!wcsstr(e.cFileName,L"emissive")&&_wcsicmp(e.cFileName,L"water.fxc")&&!grows&&!body)continue;wchar_t f[MAX_PATH];swprintf_s(f,L"%s\\%s\\%s\\%s",folder(),h,d.cFileName,e.cFileName);FILE* o=nullptr;if(e.nFileSizeLow>8000000||_wfopen_s(&o,f,L"rb")||!o)continue;std::vector<char> v(e.nFileSizeLow);const size_t n=fread(v.data(),1,v.size(),o);fclose(o);files++;
     const bool car=wcsstr(e.cFileName,L"vehicle")!=nullptr,lake=wcsstr(e.cFileName,L"water")!=nullptr;std::vector<DWORD> w;
     for(size_t i=0;i+8<n;i++)if(!v[i]&&v[i+1]==3&&v[i+2]==char(-1)&&v[i+3]==char(-1)){w.resize((n-i)/4);memcpy(w.data(),v.data()+i,w.size()*4);const Code c=read(w.data(),w.size()*4);if(!c.size)continue;if(wagon){static const char name[]="matDiffuseColor";for(size_t k=i,low=i>2600?i-2600:0;k>low;k--)if(v[k]=='m'&&k+21<n&&!memcmp(v.data()+k,name,sizeof name)){const int r=(unsigned char)v[k+18]|(unsigned char)v[k+19]<<8;if(r>=64&&r<224)tints[c.hash]=r;break;}}if(grows){year.files[c.hash]=grows;continue;}if(body){lacquer.files[c.hash]=body;i+=c.size-1;continue;}if(lake){if(c.sun)waters.insert(c.hash);}else if(wagon&&!wcsstr(e.cFileName,L"emissive"))i+=0;else if(car?c.r72:c.r66)glow[c.hash]=car?72:c.r45?66|256:66;i+=c.size-1;}
    }while(FindNextFileW(b,&e));FindClose(b);
   }while(FindNextFileW(a,&d));FindClose(a);}
  if(book())fprintf(log,"rays: %zu glowing and %zu water shaders in %u files\n",glow.size(),waters.size(),files);}
 std::unordered_set<const void*> hours;bool hour=false;      // shaders that are given the sun and the sky: c17, c18, c37, c38
 // Several pixel shaders read c17/c18. Some also bind a different light
 // direction in those slots. A late shader switch is not evidence of a
 // world draw. Vote only within this picture, keeping a coherent lighting tuple.
 struct SunVotes {
  struct Group {float direction[3],value[4][4];UINT used,wide,draws;};
  Group groups[4]{};
  UINT count=0,uses=0,draws=0;
  bool overflow=false;
  void clear(){count=uses=draws=0;overflow=false;}
  static float delta(const float* a,const float* b){
   const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return x*x+y*y+z*z;
  }
  Group* find(const float* v){
   for(UINT i=0;i<count;i++)if(delta(groups[i].direction,v)<.0004f)return &groups[i];
   if(count==4){overflow=true;return nullptr;}
   auto& g=groups[count++];memcpy(g.direction,v,12);g.used=g.wide=g.draws=0;return &g;
  }
  void draw(const float* v){
   const float len=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
   if(len>.9f&&len<1.1f){++draws;if(auto* g=find(v))++g->draws;}
  }
  void offer(const float (&src)[4][4],bool full){
   ++uses;if(auto* g=find(src[0])){++g->used;g->wide+=UINT(full);memcpy(g->value,src,sizeof g->value);}
  }
  bool select(float (&current)[4][4])const{
   if(overflow||uses<4||draws<4||count<2)return false;
   for(UINT i=0;i<count;i++){
    const Group& g=groups[i];
    if(g.wide<2||g.used<4||g.draws<4||g.used*4<uses*3||g.draws*4<draws*3)continue;
    if(delta(current[0],g.direction)<.12f)return false;
    memcpy(current,g.value,sizeof g.value);return true;
   }
   return false;
  }
 } sunVotes;
 // Some of the game's lamps are drawn with the sun's own programs: then the last one of a picture was our sun, for that one picture (a red sign, low over the street), and every
 // shadow in the city jumped. The sun is never a pure colour, and it does not jump: another direction has to stay for a while before it counts.
 struct SunKeep {float kept[4][4]{},next[3]{};bool have=false;UINT votes=0,thrown=0;
  static bool plain(const float (&v)[4][4]){const float* c=v[1];const float hi=std::max(c[0],std::max(c[1],c[2])),lo=std::min(c[0],std::min(c[1],c[2]));return hi<.02f||lo>.06f*hi;}
  void pick(float (&v)[4][4]){const bool good=plain(v);const float l=v[0][0]*v[0][0]+v[0][1]*v[0][1]+v[0][2]*v[0][2];if(!have){if(good&&l>.9f&&l<1.1f){memcpy(kept,v,sizeof kept);have=true;}else if(!good)v[1][3]=0;return;}
   if(good&&l<.01f){memcpy(kept,v,sizeof kept);have=false;votes=0;return;}
   if(good&&SunVotes::delta(v[0],kept[0])<.01f){memcpy(kept,v,sizeof kept);if(votes)--votes;return;}
   if(good){if(SunVotes::delta(v[0],next)<.01f)votes+=2;else{memcpy(next,v[0],12);votes=2;}if(votes>=40){memcpy(kept,v,sizeof kept);votes=0;return;}}
   ++thrown;memcpy(v,kept,sizeof kept);}
 } sunKeep;
 void keepHour(){if(!hour)return;static const int from[4]={17,18,37,38};bool ok=true;for(int i=0;i<4;i++)for(int k=0;k<4;k++)ok=ok&&std::isfinite(pc[from[i]][k]);const float* q=pc[17];const float n=q[0]*q[0]+q[1]*q[1]+q[2]*q[2];if(ok&&n>.9f&&n<1.1f){for(int i=0;i<4;i++)memcpy(opt.sun[i],pc[from[i]],16);sunVotes.offer(opt.sun,wide);}}
 void vertex(const void* s,const DWORD* code,UINT bytes){
  bool b=false;const UINT n=bytes/4;for(UINT i=1;i<n&&code[i]!=0xffff;){const DWORD op=code[i]&0xffff;if(op==0xfffe){i+=1+((code[i]>>16)&0x7fff);continue;}const UINT len=(code[i]>>24)&15;if(op==31&&i+1<n&&(code[i+1]&31)==D3DDECLUSAGE_BLENDINDICES)b=true;i+=1+len;}
  bones[s]=b;}
 // Our snow is painted after the game has lit its world. It says itself what it is (own colour, direction, shine), and for that time the game's three pictures of every surface are bound again.
 std::unordered_set<const void*> snows;bool laid=false;DWORD laidMask[3]{};IV6Amd::Ref<IDirect3DSurface9> laidWas[3];UINT snowRuns=0;
 void lay(IDirect3DDevice9* d,const void* s){
  const bool want=!snows.empty()&&opt.on&&opt.light&&!broken&&host&&gb[0].p&&gb[1].p&&gb[2].p&&rw==host->w&&rh==host->h&&snows.count(s);if(want==laid)return;if(!want){lift(d);return;}
  static const D3DRENDERSTATETYPE k[3]={D3DRS_COLORWRITEENABLE1,D3DRS_COLORWRITEENABLE2,D3DRS_COLORWRITEENABLE3};
  for(int i=0;i<3;i++){D3DSURFACE_DESC q{};if(FAILED(gb[i].p->GetDesc(&q))||q.Width!=rw||q.Height!=rh||q.MultiSampleType)return;}
  for(int i=0;i<3;i++){d->GetRenderTarget(i+1,&laidWas[i].p);d->GetRenderState(k[i],&laidMask[i]);d->SetRenderTarget(i+1,gb[i].p);d->SetRenderState(k[i],7);}laid=true;snowRuns++;}
 void lift(IDirect3DDevice9* d){if(!laid)return;laid=false;static const D3DRENDERSTATETYPE k[3]={D3DRS_COLORWRITEENABLE1,D3DRS_COLORWRITEENABLE2,D3DRS_COLORWRITEENABLE3};
  for(int i=0;i<3;i++){d->SetRenderTarget(i+1,laidWas[i].p);d->SetRenderState(k[i],laidMask[i]);if(laidWas[i].p)laidWas[i].p->Release();laidWas[i].p=nullptr;}}
 void usePs(const void* s){if(opt.on)keepHour();hour=opt.on&&hours.count(s)!=0;ps=s;{const auto q=opt.on?isSea.find(s):isSea.end();onSea=q!=isSea.end();logSea=onSea&&q->second;}const auto k=shines.find(s);shine=k==shines.end()?-1:k->second;const auto t=tinted.find(s);tintAt=t==tinted.end()?0:t->second;}
 std::unordered_map<UINT64,int> tints;std::unordered_map<const void*,int> tinted;int tintAt=0;      // the register with the colour of a car
 void useVs(const void* s){vs=s;const auto k=bones.find(s);skin=k!=bones.end()&&k->second;}
 void constant(UINT at,const float* v,UINT n){if(at<224)memcpy(pc[at],v,16*std::min(n,224-at));}
 void target(IDirect3DDevice9* d,UINT i,IDirect3DSurface9* s){lift(d);if(i==1)many=s!=nullptr;if(i==0&&s){D3DSURFACE_DESC d{};s->GetDesc(&d);wide=d.Width>=640&&d.Width>d.Height;rw=d.Width;rh=d.Height;}}
 // The colour of a glowing picture: bright parts count more.
 UINT colour(IDirect3DBaseTexture9* t){
  const auto k=hue.find(t);if(k!=hue.end())return k->second;UINT r=0xffffff;
  if(t&&t->GetType()==D3DRTYPE_TEXTURE){auto* q=(IDirect3DTexture9*)t;D3DSURFACE_DESC d{};UINT l=0;const UINT n=q->GetLevelCount();while(l+1<n&&SUCCEEDED(q->GetLevelDesc(l,&d))&&(d.Width>32||d.Height>32))l++;q->GetLevelDesc(l,&d);D3DLOCKED_RECT b{};
   const bool dxt=d.Format==D3DFMT_DXT1||d.Format==D3DFMT_DXT3||d.Format==D3DFMT_DXT5,raw=d.Format==D3DFMT_A8R8G8B8||d.Format==D3DFMT_X8R8G8B8;
   const bool card=d.Pool==D3DPOOL_DEFAULT;if(card){const auto e=state.look.sent.find(t);if(e!=state.look.sent.end()&&!e->second.level.empty()){const auto* v=&e->second.level[0];for(const auto& w:e->second.level){v=&w;if(w.w<=32&&w.h<=32)break;}b.pBits=(void*)v->bits.data();b.Pitch=INT(v->pitch);d.Width=v->w;d.Height=v->h;}}
   if((dxt||raw)&&(card?b.pBits!=nullptr:SUCCEEDED(q->LockRect(l,&b,nullptr,D3DLOCK_READONLY)))){
    double s[3]{},w=0;auto add=[&](float R,float G,float B){const double m=std::max(R,std::max(G,B)),v=m*m*m+1e-4;s[0]+=R*v;s[1]+=G*v;s[2]+=B*v;w+=v;};
    if(dxt){const UINT size=d.Format==D3DFMT_DXT1?8:16;for(UINT y=0;y<(d.Height+3)/4;y++)for(UINT x=0;x<(d.Width+3)/4;x++){const unsigned char* c=(const unsigned char*)b.pBits+y*b.Pitch+x*size+size-8;for(int i=0;i<2;i++){const UINT v=c[i*2]|c[i*2+1]<<8;add((v>>11)/31.f,((v>>5)&63)/63.f,(v&31)/31.f);}}}
    else for(UINT y=0;y<d.Height;y++)for(UINT x=0;x<d.Width;x++){const unsigned char* c=(const unsigned char*)b.pBits+y*b.Pitch+x*4;add(c[2]/255.f,c[1]/255.f,c[0]/255.f);}
    if(!card)q->UnlockRect(l);r=0;for(int i=0;i<3;i++)r|=UINT(std::min(255.,255*s[i]/w))<<(8*i);}}
  hue[t]=r;return r;}
 void arrived(IDirect3DBaseTexture9* from,IDirect3DBaseTexture9* to){state.look.arrived(from,to);hue.erase(to);}
 void gone(const void* r){hue.erase(r);state.look.gone(r);state.gone(r);}
 void fresh(IDirect3DDevice9* d){      // a state block was put back: ask once what is really set
  stale=false;IV6Amd::Ref<IDirect3DVertexBuffer9> v;UINT o=0,s=0;d->GetStreamSource(0,&v.p,&o,&s);state.stream(v.p,o,s);IV6Amd::Ref<IDirect3DIndexBuffer9> i;d->GetIndices(&i.p);state.indices(i.p);IV6Amd::Ref<IDirect3DVertexDeclaration9> e;d->GetVertexDeclaration(&e.p);state.declaration(e.p);
  IV6Amd::Ref<IDirect3DVertexShader9> a;d->GetVertexShader(&a.p);useVs(a.p);IV6Amd::Ref<IDirect3DPixelShader9> b;d->GetPixelShader(&b.p);usePs(b.p);float c[16];d->GetVertexShaderConstantF(0,c,4);state.constants(0,c,4);DWORD t=0;d->GetRenderState(D3DRS_ALPHATESTENABLE,&t);alphaTest=t!=0;IV6Amd::Ref<IDirect3DBaseTexture9> x;d->GetTexture(0,&x.p);tex0=x.p;d->GetPixelShaderConstantF(0,pc[0],224);}
#ifdef IV6_RAYS_LIVE
 struct Watch {UINT64& to;UINT64 t;Watch(UINT64& x):to(x),t(__rdtsc()){}~Watch(){to+=__rdtsc()-t;}};UINT64 spent[6]{};
#define WATCH(n) Watch watch_(spent[n]);
#else
#define WATCH(n)
#endif
 void draw(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,INT base,UINT min,UINT verts,UINT start,UINT prims){WATCH(0)
  if(opt.on&&hour&&wide&&!broken)sunVotes.draw(pc[17]);
  if(!opt.on||broken||!wide)return;if(stale)fresh(d);if(onSea&&host){seaMask(d,[&]{d->DrawIndexedPrimitive(t,base,min,verts,start,prims);});return;}if(!opt.light)return;const bool solid=many;if(!solid&&shine<0)return;
  seen[0]++;if(alphaTest)seen[1]++;if(shine>=0)seen[2]++;if(skin)seen[3]++;if(!solid)seen[4]++;
  UINT g=0;const bool car=shine==72;if(shine>=0&&!car){const float m=pc[shine&255][0]*(shine&256?pc[45][3]:1);if(m>.01f&&std::isfinite(m)){const UINT h=colour((IDirect3DBaseTexture9*)tex0);for(int i=0;i<3;i++){float c=((h>>(8*i))&255)/255.f;c=c*c*m*.5f;g|=UINT(std::min(255.f,255*std::sqrt(c/8)))<<(8*i);}}if(!solid&&!g)return;}
  else if(car&&!solid)return;      // its lamps were there already, in the solid part
  else if(alphaTest&&skipCut)return;
  state.paint=tex0?colour((IDirect3DBaseTexture9*)tex0):0x808080;
  {const auto& q=state.look.of((IDirect3DBaseTexture9*)tex0,alphaTest);Thing& w=state.wears;w.tex=q.at|((alphaTest?q.cut:0xffffu)<<16);w.scale=q.scale;w.tint=0xffffff;      // and the colour a car is painted in
   if(tintAt>0){UINT v=0;for(int i=0;i<3;i++)v|=UINT(255*std::min(1.f,std::max(0.f,std::isfinite(pc[tintAt][i])?pc[tintAt][i]:1.f)))<<(8*i);w.tint=v;}}
  if(solid&&!gb[0].p)for(int i=0;i<3;i++)d->GetRenderTarget(i,&gb[i].p);
  state.skin=skin;state.glow=g;state.car=car;state.open=true;state.draw(t,base,min,verts,start,prims);state.open=false;}
 // The game draws its water: the same once more, white, into a picture that only says where water is.
 // The program for a surface: the year for what grows, the lacquer for cars.
 IDirect3DPixelShader9* program(IDirect3DDevice9* d,IDirect3DPixelShader9* s){lay(d,s);IDirect3DPixelShader9* const q=year.use(d,s);if(q!=s)return q;IDirect3DPixelShader9* const p=lacquer.use(d,s);return p?p:s;}
 bool sea()const{return onSea&&opt.on&&!broken&&wide&&host;}
 template<class F> void seaMask(IDirect3DDevice9* d,F&& again){
  // The second one puts the depth where FusionFix's own shaders put it.
  auto& mark=white[logSea];if(!mark.p&&FAILED(d->CreatePixelShader(logSea?WAVE_DEEP:WAVE_PLAIN,&mark.p)))return;
  D3DSURFACE_DESC a{};IV6Amd::Ref<IDirect3DSurface9> was[4];for(int i=0;i<4;i++)d->GetRenderTarget(i,&was[i].p);if(!was[0].p||FAILED(was[0].p->GetDesc(&a))||a.Width!=host->w||a.Height!=host->h)return;
  static const D3DRENDERSTATETYPE k[]={D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_COLORWRITEENABLE,D3DRS_ZWRITEENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_STENCILENABLE};static const DWORD v[]={0,0,15,0,0,0};DWORD old[6];for(int i=0;i<6;i++){d->GetRenderState(k[i],&old[i]);d->SetRenderState(k[i],v[i]);}
  D3DVIEWPORT9 vp;d->GetViewport(&vp);IV6Amd::Ref<IDirect3DPixelShader9> p;d->GetPixelShader(&p.p);float c0[4];d->GetPixelShaderConstantF(0,c0,1);
  for(int i=1;i<4;i++)if(was[i].p)d->SetRenderTarget(i,nullptr);d->SetRenderTarget(0,host->sea.view.p);d->SetViewport(&vp);d->SetPixelShader(mark.p);again();seas++;host->seaDrawn=true;
  for(int i=0;i<4;i++)if(i==0||was[i].p)d->SetRenderTarget(i,was[i].p);d->SetViewport(&vp);d->SetPixelShader(p.p);for(int i=0;i<6;i++)d->SetRenderState(k[i],old[i]);}
 UINT seas=0;
 bool skipCut=false;IV6Amd::Ref<IDirect3DSurface9> gb[3];      // colour, direction and shine of every surface: where the game keeps them this picture
 void letGo(){for(auto& q:gb){if(q.p)q.p->Release();q.p=nullptr;}}
 void fail(const char* w){broken=true;host.reset();state.close();if(book()){fprintf(log,"rays: off, %s\n",w);fflush(log);}}
 void release(){sunVotes.clear();sunKeep=SunKeep{};letGo();for(auto& q:white)if(q.p){q.p->Release();q.p=nullptr;}host.reset();state.close();state.lost();hue.clear();stale=true;}
 // ---- the picture is finished, the HUD is not drawn yet. p: the plug-in's packet of 28 numbers ----
 void picture(IDirect3DDevice9* d,const float* p){haze.look();
  lift(d);sunVotes.select(opt.sun);sunVotes.clear();sunKeep.pick(opt.sun);
  if(!opt.on||broken)return;for(int k=4;k<28;k++)if(!std::isfinite(p[k]))return;
  IV6Amd::Ref<IDirect3DSurface9> to;IV6Amd::Ref<IDirect3DBaseTexture9> dist;D3DSURFACE_DESC c{};if(FAILED(d->GetTexture(14,&dist.p))||!dist.p||FAILED(d->GetRenderTarget(0,&to.p))||!to.p||FAILED(to.p->GetDesc(&c))||c.Width<320)return;
  if(host&&(host->w!=c.Width||host->h!=c.Height)){host.reset();state.close();}
  if(!host){host=std::make_unique<Host>(state);host->game=&Rays::game;host->trees=&year.trees;if(!host->init(d,c.Width,c.Height,book())){fail(host->why);return;}before=FrameInfo{};QueryPerformanceFrequency(&hz);}
  FrameInfo f;memcpy(f.viewProj,p+12,64);memcpy(f.eye,p+8,12);f.nearZ=p[4];f.farZ=p[5];f.fovY=p[6];LARGE_INTEGER n;QueryPerformanceCounter(&n);f.dtMs=float(double(n.QuadPart-then.QuadPart)*1000/hz.QuadPart);then=n;
  float q=0;for(int k=0;k<3;k++)q+=(f.eye[k]-before.eye[k])*(f.eye[k]-before.eye[k]);f.reset=q>25||f.dtMs>200||!before.farZ;memcpy(f.prevViewProj,f.reset?f.viewProj:before.viewProj,64);
  WATCH(2)
  host->winter=snowRuns>0;
  const LightPage* l=lamps((LONG)p[7]);if(!host->work(d,to.p,dist.p,gb[0].p?&gb[0].p:nullptr,f,l,opt)){fail(host->why);return;}before=f;letGo();year.trees.clear();year.counted.clear();
  if(++counted%300==1&&log){fprintf(log,"rays: sun shaders %zu, glowing %zu; draws %u, cut out %u, shining %u, on bones %u, after the solid part %u, water %u (%zu programs), snow %u times (%zu programs); waited %.3f ms\n",hours.size(),shines.size(),seen[0],seen[1],seen[2],seen[3],seen[4],seas,isSea.size(),snowRuns,snows.size(),host->waited/std::max<uint64_t>(1,host->frames));fprintf(log,"rays: sun %.2f %.2f %.2f colour %.3f %.3f %.3f x %.3f sky %.3f %.3f %.3f and %.3f %.3f %.3f\n",opt.sun[0][0],opt.sun[0][1],opt.sun[0][2],opt.sun[1][0],opt.sun[1][1],opt.sun[1][2],opt.sun[1][3],opt.sun[2][0],opt.sun[2][1],opt.sun[2][2],opt.sun[3][0],opt.sun[3][1],opt.sun[3][2]);fflush(log);}
  memset(seen,0,sizeof seen);seas=0;snowRuns=0;}
 void settings(int rays,bool sky=false,bool shiny=true){
  #ifdef IV6_RAYS_LIVE
  {static LARGE_INTEGER t0{},t,q;static UINT n=0;static double worst=0;static LARGE_INTEGER was{};QueryPerformanceCounter(&t);QueryPerformanceFrequency(&q);if(was.QuadPart)worst=std::max(worst,double(t.QuadPart-was.QuadPart)*1000/q.QuadPart);was=t;n++;if(!t0.QuadPart)t0=t;const double s=double(t.QuadPart-t0.QuadPart)/q.QuadPart;
   if(s>3){if(book()){fprintf(log,"fps %.1f  slowest %.1f ms  rays %d\n",n/s,worst,rays);
#ifdef IV6_RAYS_LIVE
     static UINT64 c0=0;static LARGE_INTEGER q0{};LARGE_INTEGER q1,qf;QueryPerformanceCounter(&q1);QueryPerformanceFrequency(&qf);const UINT64 c1=__rdtsc();if(q0.QuadPart&&host){const double per=double(q1.QuadPart-q0.QuadPart)/qf.QuadPart*1000/double(c1-c0)/std::max(1.,double(n));fprintf(log,"processor, ms a picture: draws %.2f  picture %.2f  of it scene %.2f  wait %.2f  hand over %.2f\n",spent[0]*per,spent[2]*per,host->spent[0]*per,host->spent[1]*per,host->spent[2]*per);}
     c0=c1;q0=q1;for(auto& q:spent)q=0;if(host)for(auto& q:host->spent)q=0;
#endif
     fflush(log);}n=0;worst=0;t0=t;}}
  #endif
lacquer.on=rays>1&&shiny&&!broken;if(rays*2+sky==lastRays)return;lastRays=rays*2+sky;sunVotes.clear();opt.on=rays>0||sky;opt.light=rays>0;opt.sky=sky;opt.bounce=rays>1;opt.paths=rays>2;if(!opt.on){letGo();if(host){host.reset();state.close();}}}
};
inline Rays rays;
}
