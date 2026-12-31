// What stands round the plaza's ice: red wall with raised letters, gilded statue on its mountain, frozen basin, spruces, boards with
// shields, skate house (tools/winter/rink/parts.py). One buffer for near and one for far, a run of triangles per material.
// FusionFix: night light and shade are baked into the corners, shine comes from a picture of the surroundings. Remix gets the same shapes
// once, with the full material files, and does the light itself.
#include "Skate.h"
#include "Party.h"
namespace Rock {
struct V{P p;DWORD n,t,l;float u,v;};static_assert(sizeof(V)==32);
enum{Granite,Red,Gold,Metal,Paint,Snow,Wood,Rubber,Cloth_,Glow,Fir,Glass,Ice,Kinds,Mach=Kinds,Skins};      // Mach: the machine's own coat; in the files it stands under Granite
static const char* const name[Skins]={"granite","red","gold","metal","paint","snow","wood","rubber","cloth",nullptr,"boot","glass","ice","mach"};      // the spruces take the tree's own needles; what stands under their number is the skaters' leather
struct Run{UINT kind,first,count;};
struct Lod{UINT nv=0,ni=0;Run run[Kinds]={};std::vector<V> v;std::vector<UINT> f;IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;};
static Lod lod[2],worn[3];static float over[24][24][4]={};static bool dressed=false;static bool have=false,ready=false;static const P mid={-124.f,472.f,8.56f};
static IDirect3DTexture9 *skin[Skins]={},*slope[Skins]={},*env=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static IDirect3DVertexShader9* vsh=nullptr;static IDirect3DPixelShader9 *solid=nullptr,*clear=nullptr;static bool bad=false;
static void dress(){                                          // skate.bin: what the skaters wear (worn.py), for a man and a woman, and the lamplight over the ice
 FILE* fp=open("skate.bin");if(!fp)return;UINT h[2]={};bool good=fread(h,4,2,fp)==2&&h[0]==0x32544B53&&h[1]==Kinds;
 for(auto& L:worn)good=good&&fread(&L.nv,4,2,fp)==2&&fread(L.run,sizeof(Run),Kinds,fp)==Kinds&&L.nv<90000&&L.ni<450000;
 if(good)for(auto& L:worn){L.v.resize(L.nv);good=good&&fread(L.v.data(),sizeof(V),L.nv,fp)==L.nv;}if(good)for(auto& L:worn){L.f.resize(L.ni);good=good&&fread(L.f.data(),4,L.ni,fp)==L.ni;for(auto i:L.f)if(i>=L.nv){good=false;break;}for(auto& r:L.run)if(r.first+r.count>L.ni)good=false;for(auto& v:L.v)if(((v.l>>16)&255)>=Skate::Bones)good=false;}
 dressed=good&&fread(over,sizeof over,1,fp)==1;fclose(fp);if(!dressed)Log("skate.bin not usable");
}
// For the shadow the place throws (Sun.h) corners within 10 cm fall together: an eighth of the triangles, the same corner buffer. From the near set, the far one has no poles.
static std::vector<UINT> thin;static UINT thinN=0;static IDirect3DIndexBuffer9* thinB=nullptr;
static void thinOut(const Lod& L){
 constexpr float cell=.10f;std::unordered_map<UINT64,UINT> place;std::unordered_set<UINT64> had;place.reserve(L.nv/4);thin.clear();
 auto rep=[&](UINT i){const P& p=L.v[i].p;const UINT64 k=(UINT64(int(p.x/cell+4096)&0xffff)<<32)|(UINT64(int(p.y/cell+4096)&0xffff)<<16)|UINT64(int(p.z/cell+4096)&0xffff);return place.emplace(k,i).first->second;};
 for(auto& r:L.run){if(!r.count||r.kind>Glow)continue;for(UINT i=r.first;i+2<r.first+r.count;i+=3){UINT t[3]={rep(L.f[i]),rep(L.f[i+1]),rep(L.f[i+2])};if(t[0]==t[1]||t[1]==t[2]||t[0]==t[2])continue;
  UINT s[3]={t[0],t[1],t[2]};std::sort(s,s+3);if(!had.insert((UINT64(s[0])<<42)|(UINT64(s[1])<<21)|s[2]).second)continue;thin.insert(thin.end(),t,t+3);}}
 thinN=UINT(thin.size());
}
// Snow on the hedges round the ice, FusionFix only (tools/winter/rink/hedgeshell.py): the last part of the near snow run, a table for it behind the file. The heaps in the game's
// hedge model take the game's light, blue by day and brown at night. Each goes with its hedge, which the game drops at 33 to 38 m, like the bulbs (Norway.h).
struct Heap{UINT first,count;P mid;};static std::vector<Heap> heaps;
static bool read(){
 FILE* fp=open("rock.bin");if(!fp)return false;UINT h[2]={};bool good=fread(h,4,2,fp)==2&&h[0]==0x32504B52&&h[1]==Kinds;
 for(auto& L:lod)good=good&&fread(&L.nv,4,2,fp)==2&&fread(L.run,sizeof(Run),Kinds,fp)==Kinds&&L.nv<600000&&L.ni<3000000;
 if(good)for(auto& L:lod)L.v.resize(L.nv);if(good)for(auto& L:lod)good=good&&fread(L.v.data(),sizeof(V),L.nv,fp)==L.nv;
 if(good)for(auto& L:lod){L.f.resize(L.ni);good=good&&fread(L.f.data(),4,L.ni,fp)==L.ni;for(auto i:L.f)if(i>=L.nv){good=false;break;}for(auto& r:L.run)if(r.kind>=Kinds||r.first+r.count>L.ni)good=false;}
 UINT t[2]={};heaps.clear();if(good&&fread(t,4,2,fp)==2&&t[0]==0x50414548&&t[1]&&t[1]<65){heaps.resize(t[1]);UINT all=0;Run& r=lod[0].run[Snow];bool fit=fread(heaps.data(),sizeof(Heap),t[1],fp)==t[1];for(auto& h:heaps){all+=h.count;fit=fit&&h.first>=r.first&&h.first+h.count<=r.first+r.count;}if(fit&&all<=r.count)r.count-=all;else heaps.clear();}
 fclose(fp);if(good){dress();thinOut(lod[0]);}return good;
}
static const char* const text[4]={R"(
 row_major float4x4 VP:register(c0);float4 O:register(c5);float4 lens:register(c10);
 struct o_{float4 p:POSITION;float4 t:COLOR0;float4 l:COLOR1;float2 u:TEXCOORD0;float3 w:TEXCOORD1;float4 n:TEXCOORD2;float3 knit:TEXCOORD3;float3 weave:TEXCOORD4;};
 o_ main(float3 p:POSITION,float4 n:NORMAL,float4 t:COLOR0,float4 l:COLOR1,float2 u:TEXCOORD0){o_ o;o.knit=0;o.weave=0;o.w=p+O.xyz;o.p=mul(float4(o.w,1),VP);if(lens.z>.5)o.p.z=lens.x*o.p.w+lens.y;o.t=float4(t.rgb*1.3,t.a);o.l=l;o.u=u;o.n=float4(n.xyz*2-1,n.w);return o;})",
#define ROCK_SHARED R"(
 sampler2D skin:register(s0);sampler2D slope:register(s1);sampler2D env:register(s4);sampler2D dust:register(s5);float4 eye:register(c0);float4 k:register(c2);float4 lampGain:register(c5);
 float3 shine(float3 r,float rough,float night){r=normalize(r);float2 u=float2(frac(atan2(r.y,r.x)*-.1591549+.5),acos(clamp(r.z,-1,1))*.3183099);float m=min(rough*7.5,5.2);float e=exp2(m)/512.;u.y=clamp(u.y,e,1-e)*.5;
  return lerp(tex2Dlod(env,float4(u,0,m)).rgb,tex2Dlod(env,float4(u.x,u.y+.5,0,m)).rgb*1.6,night);}
 // slopes of the tile, laid on the surface from the way the picture lies on the screen
 float3 bump(float3 n,float3 w,float2 u,float2 s){float3 a=ddx(w),b=ddy(w);float2 p=ddx(u),q=ddy(u);float3 x=cross(b,n),y=cross(n,a);float3 t=x*p.x+y*q.x,v=x*p.y+y*q.y;float m=max(dot(t,t),dot(v,v));return normalize(n+(t*s.x+v*s.y)*rsqrt(max(m,1e-12)));}
 float3 fog(float3 o,float d,float night){return lerp(o,lerp(float3(.60,.64,.68),float3(.16,.17,.19),night),(1-exp2(-max(0,d-5)*lerp(.0110,.0100,night)))*.8);}
)"
 ROCK_SHARED R"(
 // k: metal, depth of the slopes, kind (0 stuff, 1 snow, 2 spruce, 3 lamp glass), least polish
 float4 main(float4 t:COLOR0,float4 l:COLOR1,float2 u:TEXCOORD0,float3 w:TEXCOORD1,float4 n0:TEXCOORD2,float3 knit:TEXCOORD3,float3 weave:TEXCOORD4):COLOR0{
  float night=eye.w;float3 v=w-eye.xyz;float d=length(v);v/=d;float4 a=tex2D(skin,u);if(k.z>2.5)return float4(fog(t.rgb*lerp(1.05,1.35,night),d,night),1);
  float3 n=normalize(n0.xyz);float ao=n0.w;float4 s=float4(.8,.5,.5,.5);
  if(k.z>1.5)clip(a.a-.36);else{s=tex2D(slope,u);n=bump(n,w,u,(s.ag*2-1)*k.y);}
  if(dot(n,v)>0)n=normalize(n-v*dot(n,v)*1.02);
  float3 L=float3(.4413,.3152,.8406),c=a.rgb*t.rgb;float up=.5+.5*n.z;
  float3 day=(lerp(float3(.47,.49,.53),float3(.80,.83,.88),up)+saturate(dot(n,L))*float3(.23,.21,.18))*lerp(.30,1,ao)*sunlit(w,normalize(n0.xyz)).rgb;
  float3 lamp=l.rgb*1.6*(.72+.28*saturate(dot(n,n0.xyz)*1.6-.3+(n.z-n0.z)))+float3(.030,.034,.048)*ao;
  if(k.z>.5&&k.z<1.5&&night>.01){                         // snow: the one night of all winter snow (Lamps.h). Beyond the lamp map (and in the lab) the lamps of the bake, on the same curve
   float3 own=lampKnee(l.rgb*1.6*(.72+.28*saturate(dot(n,n0.xyz)*1.6-.3+(n.z-n0.z))));float4 map=snowLamp(w,n,lampGain.x*exp2(-max(0,w.z-lampGain.y-5)*.16),1);
   lamp=snowNight(up,saturate(dot(n,L)))*lerp(.40,1,ao)+lerp(own,max(map.rgb*lerp(.45,1,ao),own*.5),map.w);}
  float3 light=lerp(day,lamp,night);float ndv=saturate(-dot(n,v)),rough=clamp(s.r,k.w,1);
  float f=pow(1-ndv,5)*(1-rough)*(1-rough);float3 r=reflect(v,n);float3 o;
  float3 mirror=shine(r,rough,night)*lerp(.25,1,ao);
  if(k.x>.5){                                             // metal: only what it mirrors, coloured; lamps close by count as broad shine
float3 g=lerp(c,1,f*.6);float cave=ao*(1.5-.5*ao),shape=.35+.65*saturate(dot(r,float3(.77,0,-.64))*.6+.5);o=g*(mirror*lerp(1.42,.95,night)+lerp(day*.34,lamp*lamp*.52*shape+lamp*.10,night))*lerp(.38,1,cave);o+=g*pow(saturate(dot(r,L)),lerp(60,14,rough))*lerp(.6,0,night)*cave;o=o<.72?o:.72+.42*(1-exp(-(o-.72)*2.0));}
  else if(k.z>.5&&k.z<1.5){                               // snow: soft, light runs on inside it, single grains flash
   float3 sh=lerp(float3(.93,.965,1.0),1,saturate(ao*1.3));o=c*lerp(light,1-(1-light)*(1-light),.22)*sh;float2 g=floor(u*700);g-=512*floor(g/512);float h=frac(sin(dot(g,float2(12.9898,78.233)))*43758.5);h=frac(h+dot(v,float3(3.1,4.7,2.3))*1.7);o+=smoothstep(.988,1,h)*saturate(1.2-d*.16)*light*.5;}
  else o=c*light*(1-f*.5)+mirror*(.045+.9*f);
  if(k.z<0){
   // Blend in the two vertical projections on the curved sides of a hat.
   // The projection and its weights stay in the knit as the head turns.
   float3 blend=weave*weave;blend*=blend;blend/=max(.001,blend.x+blend.y+blend.z);
   float2 grain=tex2D(dust,knit.xy).ra*blend.z+tex2D(dust,knit.zx+.41).ra*blend.y+tex2D(dust,knit.zy+.17).ra*blend.x-.5;
   grain.x*=rsqrt(max(.34,dot(blend,blend)));
   float mass=saturate(-k.z*.87*smoothstep(.09,.91,weave.z)*(1+.7*grain.y));
   float2 heap=tex2D(dust,knit.xy*.21).ra*blend.z+tex2D(dust,knit.zx*.21+.41).ra*blend.y+tex2D(dust,knit.zy*.21+.17).ra*blend.x-.5;      // clumps of a few centimetres, the grain only frays them
   float near_=1-smoothstep(1.8,6,d),over=mass*1.62-.74+heap.x*rsqrt(max(.34,dot(blend,blend)))*1.25+grain.x*.42*near_;
   float flecks=max(smoothstep(-.12,.24,over),lerp(.05+.25*mass*mass,smoothstep(.34-.30*mass,.50-.30*mass,grain.x)*.6,near_));
   float snow=saturate(mass*5)*flecks*(.62+.30*mass);
   o=lerp(o*(1-.1*saturate(mass*2.8)),light*float3(.955,.96,1),snow);
  }
  return float4(fog(o,d,night),1);})",
 ROCK_SHARED R"(
 // panes (k.z 0) and icicles (k.z 1), colour already weighted with the cover
 float4 main(float4 t:COLOR0,float4 l:COLOR1,float2 u:TEXCOORD0,float3 w:TEXCOORD1,float4 n0:TEXCOORD2):COLOR0{
  float night=eye.w;float3 v=w-eye.xyz;float d=length(v);v/=d;float4 a=tex2D(skin,u);float4 s=tex2D(slope,u);float3 n=bump(normalize(n0.xyz),w,u,(s.ag*2-1)*k.y);if(dot(n,v)>0)n=-n;
  float ndv=saturate(-dot(n,v)),f=.04+.96*pow(1-ndv,5);float3 light=lerp(lerp(.70,.98,.5+.5*n.z)*float3(.93,.96,1.0)*sunlit(w,normalize(n0.xyz)).rgb,l.rgb*1.6+float3(.05,.055,.075),night);float3 m=shine(reflect(v,n),s.r,night);
  if(k.z<.5){float e=saturate(a.a*(1+1.5*(1-ndv)));float c=saturate(e+f);float side=saturate(abs(n0.z)*1.2)*.5;c=saturate(c+side);return float4(fog(1,d,night)*0+a.rgb*light*(e+side*.8)+m*f*.95,c);}
  float3 in_=shine(refract(v,n,.763),.22,night);float white=.16+.35*s.b*s.b;float3 o=lerp(in_*float3(.90,.965,1.0),light*float3(.90,.95,1.0),white)*(1-f)+m*f+pow(saturate(dot(reflect(v,n),float3(.4413,.3152,.8406))),40)*.8*(1-night);float c=saturate(.46+f+white*.4);return float4(fog(o,d,night)*c,c);})",
 // worn by a skater: every corner follows one bone; B of COLOR1 the bone, G which of the person's colours
 R"(row_major float4x4 VP:register(c0);float4 O:register(c5);float4 light:register(c6);float4 leg:register(c7);float4 lens:register(c10);float4 B[69]:register(c16);float4 C[8]:register(c86);
 struct o_{float4 p:POSITION;float4 t:COLOR0;float4 l:COLOR1;float2 u:TEXCOORD0;float3 w:TEXCOORD1;float4 n:TEXCOORD2;float3 knit:TEXCOORD3;float3 weave:TEXCOORD4;};
 o_ main(float3 p:POSITION,float4 n:NORMAL,float4 t:COLOR0,float4 l:COLOR1,float2 u:TEXCOORD0){o_ o;int b=int(l.r*255+.5)*3;float h_=0;if(b>58&&b<65){h_=.85*smoothstep(-.03,.07,p.z-leg.z);float2 m_=float2(b<62?-leg.x:leg.x,leg.y);p.xy=m_+(p.xy-m_)*lerp(1,leg.w,smoothstep(-.05,.02,p.z-leg.z));}float4 q=float4(p,1);float3 m=n.xyz*2-1;
  o.knit=p.xyz*2.2+O.w;o.weave=m; float4 r0=B[b],r1=B[b+1],r2=B[b+2];if(h_>0){r0=lerp(r0,B[b-12],h_);r1=lerp(r1,B[b-11],h_);r2=lerp(r2,B[b-10],h_);}o.w=float3(dot(r0,q),dot(r1,q),dot(r2,q))+O.xyz;o.p=mul(float4(o.w,1),VP);if(lens.z>.5)o.p.z=lens.x*o.p.w+lens.y;o.n=float4(normalize(float3(dot(r0.xyz,m),dot(r1.xyz,m),dot(r2.xyz,m))),n.w);o.t=float4(t.rgb*1.3*C[int(l.g*255+.5)].rgb,1);o.l=light*(.8+.2*o.n.z);o.u=u;return o;})"};static IDirect3DVertexShader9* vsw=nullptr;
// Compiling takes a quarter of a second in all: that happens on the loading thread, the render thread only hands the finished code over.
static ID3DBlob* brewed[4]={};
static ID3DBlob* spotCode[2]={};
static bool brew(){
 if(brewed[3]||vsw)return true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;bool good=true;Marks::brew(cc);
 {static const char* t[2]={"row_major float4x4 VP:register(c0);struct O{float4 p:POSITION;float4 c:COLOR0;float2 u:TEXCOORD0;};O main(float3 p:POSITION,float4 c:COLOR0,float2 u:TEXCOORD0){O o;o.p=mul(float4(p,1),VP);o.p.z-=.00004*o.p.w;o.c=c;o.u=u;return o;}","float4 main(float4 c:COLOR0,float2 u:TEXCOORD0):COLOR0{float2 s=1-smoothstep(c.r,1,abs(u));return float4(lerp(1,float3(.30,.32,.37),s.x*s.y*c.a),1);}"};for(int i=0;i<2;i++){ID3DBlob* e=nullptr;if(FAILED(cc(t[i],strlen(t[i]),nullptr,nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&spotCode[i],&e)))spotCode[i]=nullptr;if(e)e->Release();}}

 for(int i=0;i<4&&good;i++){if(brewed[i])continue;ID3DBlob *code=nullptr,*err=nullptr;const std::string all=i==1||i==2?std::string(std::string(Lamps::read)+Sun::read)+text[i]:std::string(text[i]);if(FAILED(cc(all.c_str(),all.size(),"plaza",nullptr,nullptr,"main",i==1||i==2?"ps_3_0":"vs_3_0",0,0,&code,&err))){Log("plaza shader %d: %s",i,err?(const char*)err->GetBufferPointer():"?");good=false;}else brewed[i]=code;if(err)err->Release();}
 FreeLibrary(lib);return good;
}
static bool program(IDirect3DDevice9* d){
 if(vsh&&vsw&&solid&&clear&&decl)return true;if(bad)return false;bad=true;if(!brew())return false;
 for(int i=0;i<4;i++){auto w=(const DWORD*)brewed[i]->GetBufferPointer();if(FAILED(i==0?d->CreateVertexShader(w,&vsh):i==3?d->CreateVertexShader(w,&vsw):d->CreatePixelShader(w,i==1?&solid:&clear)))return false;}
 for(auto& b:brewed){b->Release();b=nullptr;}
 const D3DVERTEXELEMENT9 e[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_NORMAL,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,20,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,1},{0,24,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
 if(FAILED(d->CreateVertexDeclaration(e,&decl)))return false;bad=false;return true;
}
// One step a frame: buffers, then the tiles two at a time. True while there is more to do.
static bool bring(IDirect3DDevice9* d,int step){
 if(step<5){if(step>1&&!dressed)return true;Lod& L=step>1?worn[step-2]:lod[step];void* p=nullptr;
  if(FAILED(Raw::of(d)->CreateVertexBuffer(L.nv*sizeof(V),D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&L.vb,nullptr))||FAILED(Raw::of(d)->CreateIndexBuffer(L.ni*4,D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,D3DPOOL_MANAGED,&L.ib,nullptr)))return true;
  if(SUCCEEDED(L.vb->Lock(0,0,&p,0))){memcpy(p,L.v.data(),L.nv*sizeof(V));L.vb->Unlock();}if(SUCCEEDED(L.ib->Lock(0,0,&p,0))){memcpy(p,L.f.data(),L.ni*4);L.ib->Unlock();}
  if(step==0&&thinN&&SUCCEEDED(Raw::of(d)->CreateIndexBuffer(thinN*4,D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,D3DPOOL_MANAGED,&thinB,nullptr))){if(SUCCEEDED(thinB->Lock(0,0,&p,0))){memcpy(p,thin.data(),thinN*4);thinB->Unlock();}std::vector<UINT>().swap(thin);}
  std::vector<V>().swap(L.v);std::vector<UINT>().swap(L.f);return true;}
 const int i=step-5;if(i<Skins){char n[64];if(name[i]){sprintf(n,"rock_%s_c.dds",name[i]);skin[i]=readDDS(d,n);sprintf(n,"rock_%s_s.dds",name[i]);slope[i]=readDDS(d,n);}return true;}
 env=readDDS(d,"rock_env.dds");ready=lod[0].vb&&lod[0].ib&&lod[1].vb&&lod[1].ib&&env;return false;
}
static void drop(){auto off=[](auto*& p){if(p)p->Release();p=nullptr;};for(auto& L:lod){off(L.vb);off(L.ib);}for(auto& L:worn){off(L.vb);off(L.ib);}off(thinB);dressed=false;for(auto& t:skin)off(t);for(auto& t:slope)off(t);off(env);ready=false;}
static IDirect3DBaseTexture9* was[2];static DWORD how[3][6];static const D3DSAMPLERSTATETYPE what[6]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_MAXANISOTROPY};
// c5 (where the court is) and c0..c3 are set; c0 of the pixel shader is the eye. glass = the clear things, drawn last.
// Soft dark spots under what stands beside the ice and gets no shadow from the game: the machine in its corner.
static void contact(IDirect3DDevice9* d){
 if(!Party::live)return;struct Q{float x,y,z;DWORD c;float u,v;};static Q q[6];int n=0;
 auto spot=[&](P p,P x,P y,DWORD c){const P k[4]={p-x-y,p+x-y,p+x+y,p-x+y};static const float uv[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};for(int i:{0,1,2,0,2,3})q[n++]={k[i].x,k[i].y,k[i].z,c,uv[i][0],uv[i][1]};};
 const auto& m=Party::machine;if(m.at.x>-112.4f&&(m.at-f.cam).len()<70){const P y={-sinf(m.yaw),cosf(m.yaw),0},x={y.y,-y.x,0};spot(P{m.at.x,m.at.y,m.at.z+.022f}-y*.25f,x*1.45f,y*2.45f,D3DCOLOR_ARGB(200,128,0,0));}
 if(!n)return;
 static IDirect3DVertexShader9* v=nullptr;static IDirect3DPixelShader9* p=nullptr;if(!v&&spotCode[0]&&spotCode[1]){d->CreateVertexShader((const DWORD*)spotCode[0]->GetBufferPointer(),&v);d->CreatePixelShader((const DWORD*)spotCode[1]->GetBufferPointer(),&p);for(auto& c:spotCode){c->Release();c=nullptr;}}
 if(!v||!p)return;static const D3DRENDERSTATETYPE st[]={D3DRS_ALPHABLENDENABLE,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_ZWRITEENABLE,D3DRS_CULLMODE,D3DRS_ALPHATESTENABLE};static const DWORD to[]={1,D3DBLEND_DESTCOLOR,D3DBLEND_ZERO,D3DBLENDOP_ADD,0,D3DCULL_NONE,0};DWORD was_[7];for(int i=0;i<7;i++){d->GetRenderState(st[i],&was_[i]);d->SetRenderState(st[i],to[i]);}
 IDirect3DVertexShader9* v0=nullptr;IDirect3DPixelShader9* p0=nullptr;d->GetVertexShader(&v0);d->GetPixelShader(&p0);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);d->SetVertexShader(v);d->SetPixelShader(p);d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(n/3),q,sizeof(Q));
 d->SetVertexDeclaration(decl);d->SetVertexShader(v0);d->SetPixelShader(p0);if(v0)v0->Release();if(p0)p0->Release();for(int i=0;i<7;i++)d->SetRenderState(st[i],was_[i]);
}
static void people(IDirect3DDevice9* d,bool mirror,float night);static void resurfacer(IDirect3DDevice9* d,bool far_,float night);
static UINT draw(IDirect3DDevice9* d,int far_,bool glass,IDirect3DTexture9* pine,float night,bool mirror=false){
 if(!ready||!program(d))return 0;Lod& L=lod[far_];
 // Depth out of the distance, with the very numbers the scene's depth was turned with. Out of the matrix over the whole city it is rounded: with the near plane at 5 cm
 // that is up to 3 cm at 15 m, another amount for every place and direction of the camera, and a hat lies only millimetres outside the head under it (Snow1715).
 float c10[4],exact[4]={0,0,mirror?0.f:1.f,0};d->GetVertexShaderConstantF(10,c10,1);if(!mirror)memcpy(exact,SceneDepth::logs?SceneDepth::lens:Steady::depth(),8);d->SetVertexShaderConstantF(10,exact,1);static const int at[3]={0,1,4};UINT n=0;
 for(int i=0;i<3;i++)for(int k=0;k<6;k++){d->GetSamplerState(at[i],what[k],&how[i][k]);d->SetSamplerState(at[i],what[k],k<2?(i==2&&k==1?D3DTADDRESS_CLAMP:D3DTADDRESS_WRAP):k==2?(i==2?2:3):k==5?6:2);}
 IDirect3DBaseTexture9* s7=nullptr;float c35[3][4];DWORD how7[8];static const D3DSAMPLERSTATETYPE w7[8]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE,D3DSAMP_MIPMAPLODBIAS,D3DSAMP_MAXANISOTROPY};d->GetTexture(7,&s7);d->GetPixelShaderConstantF(3,c35[0],3);for(int i=0;i<8;i++)d->GetSamplerState(7,w7[i],&how7[i]);Lamps::snow(d);
 d->GetTexture(1,&was[0]);d->GetTexture(4,&was[1]);d->SetTexture(4,env);d->SetVertexDeclaration(decl);d->SetVertexShader(vsh);d->SetPixelShader(glass?clear:solid);d->SetStreamSource(0,L.vb,0,sizeof(V));d->SetIndices(L.ib);
 static const float K[Kinds][4]={{0,1,0,.30f},{0,.6f,0,.16f},{1,1,0,.22f},{1,1,0,.20f},{0,1,0,.22f},{0,1,1,.6f},{0,1,0,.25f},{0,1,0,.5f},{0,1,0,.7f},{0,0,3,1},{0,0,2,1},{0,1,0,.03f},{0,1,1,.05f}};
 for(auto& r:L.run){if(!r.count||(r.kind>=Glass)!=glass)continue;d->SetTexture(0,r.kind==Fir?pine:skin[r.kind==Cloth_?Fir:r.kind]);d->SetTexture(1,slope[r.kind==Cloth_?Fir:r.kind]);d->SetPixelShaderConstantF(2,K[r.kind],1);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,L.nv,r.first,r.count/3);n+=r.count/3;
  if(r.kind==Snow&&!far_&&!mirror)for(auto& h:heaps)if((f.cam-mid-h.mid).len()<35.5f){d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,L.nv,h.first,h.count/3);n+=h.count/3;}}
 if(!glass&&dressed){if(!mirror)contact(d);people(d,mirror,night);resurfacer(d,far_!=0,night);}
 d->SetTexture(7,s7);if(s7)s7->Release();d->SetPixelShaderConstantF(3,c35[0],3);for(int i=0;i<8;i++)d->SetSamplerState(7,w7[i],how7[i]);
 d->SetTexture(1,was[0]);d->SetTexture(4,was[1]);for(auto& w:was){if(w)w->Release();w=nullptr;}for(int i=0;i<3;i++)for(int k=0;k<6;k++)d->SetSamplerState(at[i],what[k],how[i][k]);d->SetVertexShaderConstantF(10,c10,1);return n;
}
// The skaters' skates and scarves; in the mirror picture a plain figure stands for the person as well.
// Hired skates: white figure skates for women, and never black or brown ones, which read as winter boots (Snow1550 s256).
static void colours(int id,float (*c)[4],int woman){static const float shoe[2][5][3]={{{.10f,.16f,.34f},{.26f,.38f,.52f},{.085f,.08f,.08f},{.50f,.53f,.56f},{.10f,.16f,.34f}},{{.88f,.87f,.84f},{.88f,.87f,.84f},{.62f,.72f,.80f},{.88f,.87f,.84f},{.80f,.70f,.70f}}},wool[9][3]={{.44f,.045f,.05f},{.060f,.095f,.21f},{.70f,.66f,.58f},{.075f,.18f,.115f},{.50f,.30f,.075f},{.17f,.17f,.185f},{.31f,.065f,.15f},{.040f,.040f,.045f},{.24f,.30f,.37f}},cloth[4][3]={{.10f,.11f,.13f},{.20f,.15f,.12f},{.12f,.15f,.22f},{.26f,.25f,.24f}};
 const unsigned h=unsigned(id)*2654435761u;auto put=[&](int i,const float* s){for(int k=0;k<3;k++)c[i][k]=s[k];c[i][3]=1;};static const float one[3]={1,1,1},skin_[3]={.42f,.30f,.24f};put(0,one);put(1,shoe[woman!=0][(h>>9)%5]);put(2,wool[(h>>17)%7]);put(3,cloth[(h>>23)&3]);put(4,cloth[(h>>27)&1]);put(5,skin_);
 static const int pair[9]={2,2,0,2,5,0,2,5,2};const int own=int((uint64_t(h)*9)>>32);      // golden steps: whoever comes next in number has another wool
 put(6,wool[own]);put(7,wool[pair[own]]);}
static int hatOf(int id){return int((uint64_t(unsigned(id)*2654435761u+0x20000000u)*3)>>32);}                 // ribbed, with a pompom, long with bands
// skate.bin keeps the hats in runs people have no other use for: near ones in granite to gold, plainer far ones in snow to rubber
static bool onHead(UINT run,int hat,bool far_){return run<=Gold?!far_&&int(run)==hat:run>=Snow&&run<=Rubber?far_&&int(run-Snow)==hat:run==Metal||run==Paint?far_:run>=Fir?!far_:true;}
static bool onlyWool(UINT run){return run<=Gold||(run>=Snow&&run<=Rubber)||run==Cloth_;}      // hats and scarf
static int stuffOf(UINT run){return run==Metal||run==Glass?Metal:run==Paint?Paint:run==Fir?Fir:Cloth_;}      // boots: leather, steel and laces near, plain ones far
static const float* lampOver(P at){const int x=std::min(23,std::max(0,int((at.x+131.62f)/21.64f*24))),y=std::min(23,std::max(0,int((at.y-459.56f)/22.62f*24)));return over[y][x];}
static void people(IDirect3DDevice9* d,bool mirror,float night){
 Skate::hatsAt=g_presents;
 d->SetVertexShader(vsw);float keep[4],c6[4],was_[78][4];d->GetVertexShaderConstantF(5,keep,1);d->GetVertexShaderConstantF(6,c6,1);d->GetVertexShaderConstantF(16,was_[0],78);float c7[4];d->GetVertexShaderConstantF(7,c7,1);
 IDirect3DBaseTexture9* s5=nullptr;DWORD how5[6];d->GetTexture(5,&s5);for(int i=0;i<6;i++){d->GetSamplerState(5,what[i],&how5[i]);d->SetSamplerState(5,what[i],i<2?D3DTADDRESS_WRAP:i==5?1:2);}d->SetTexture(5,Coat::fine);      // the grain of the powder on a hat has its own place, the knit keeps its relief
 for(auto& w:Skate::all){const float away=(w.at-f.cam).len();if(!w.id||!Skate::dressedThisFrame(w)||away>70)continue;
#ifdef RINK_LAB
  static const bool none=getenv("BARE")!=nullptr;if(none){w.bare=getenv("BARE")[0]=='2'?0:99;continue;}      // as if nothing could be drawn: soles on the ice
#endif
  Skate::worn(w);Lod& L=worn[w.woman];if(!L.vb||!L.ib)continue;w.bare=0;
  const float o[4]={w.at.x,w.at.y,w.at.z,float((UINT(w.id)*2654435761u)>>16)/65536.f};const float* e=lampOver(w.at);const float l[4]={e[0],e[1],e[2],1};float c[8][4];colours(w.id,c,w.woman);const Skate::Frame& fr=Skate::frames[w.woman];const float leg[4]={fr.ank.x,fr.ank.y,fr.ank.z,w.fit.leg>0?w.fit.leg:1};d->SetVertexShaderConstantF(7,leg,1);d->SetVertexShaderConstantF(5,o,1);d->SetVertexShaderConstantF(6,l,1);d->SetVertexShaderConstantF(16,&w.put[0][0],Skate::Bones*3);d->SetVertexShaderConstantF(86,&c[0][0],8);
  const int hat=hatOf(w.id);d->SetStreamSource(0,L.vb,0,sizeof(V));d->SetIndices(L.ib);
  for(auto& r:L.run){if(!r.count||(r.kind==Glow&&!mirror)||(r.kind==Metal&&away>32)||!onHead(r.kind,hat,mirror||away>9))continue;const bool steel=stuffOf(r.kind)==Metal;const int s=stuffOf(r.kind);
   const bool cap=r.kind<=Gold||(r.kind>=Snow&&r.kind<=Rubber);
   const float powder=cap&&Coat::fine?w.snow:0;
   const float k[4]={steel?1.f:0.f,1,-powder,steel?.16f:.35f};
   d->SetTexture(0,skin[s]);d->SetTexture(1,slope[s]);d->SetPixelShaderConstantF(2,k,1);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,L.nv,r.first,r.count/3);}}
 d->SetTexture(5,s5);if(s5)s5->Release();for(int i=0;i<6;i++)d->SetSamplerState(5,what[i],how5[i]);
 d->SetVertexShaderConstantF(5,keep,1);d->SetVertexShaderConstantF(6,c6,1);d->SetVertexShaderConstantF(16,was_[0],78);d->SetVertexShaderConstantF(7,c7,1);
}
// The resurfacing machine (machine.py): body, wheels, the sled behind it and the steering wheel, each a bone.
static void rig(float (*b)[12]){
 const auto& m=Party::machine;static const float hub[4][3]={{-.735f,1.02f,.40f},{.735f,1.02f,.40f},{-.735f,-.98f,.40f},{.735f,-.98f,.40f}};const float c=cosf(m.yaw),s=sinf(m.yaw);
 auto put=[&](int i,P x,P y,P z,P o){const P k[4]={x,y,z,o-(x*o.x+y*o.y+z*o.z)};for(int q=0;q<4;q++){b[i][q]=k[q].x*c-k[q].y*s;b[i][4+q]=k[q].x*s+k[q].y*c;b[i][8+q]=k[q].z;}};
 put(0,{1,0,0},{0,1,0},{0,0,1},{0,0,0});for(int i=0;i<4;i++){const float a=-m.roll/.40f,t=i<2?m.steer:0;const P y={0,cosf(a),sinf(a)},z={0,-sinf(a),cosf(a)};auto turn=[&](P v){return P{v.x*cosf(t)-v.y*sinf(t),v.x*sinf(t)+v.y*cosf(t),v.z};};put(1+i,turn({1,0,0}),turn(y),turn(z),{hub[i][0],hub[i][1],hub[i][2]});}
 static float up=.13f;up+=((m.wet?0.f:.13f)-up)*.03f;put(5,{1,0,0},{0,1,0},{0,0,1},{0,0,0});for(int q=8;q<12;q++)if(q==11)b[5][q]+=up;
 const P ax=P{0,-.62f,.78f}.unit();const float t=m.steer*5;auto r=[&](P v){return v*cosf(t)+ax.cross(v)*sinf(t)+ax*(ax.dot(v)*(1-cosf(t)));};put(6,r({1,0,0}),r({0,1,0}),r({0,0,1}),{-.33f,-.66f,1.70f});
}
static void resurfacer(IDirect3DDevice9* d,bool far_,float night){
 if(!Party::live)return;Lod& L=worn[2];const auto& m=Party::machine;const float away=(m.at-f.cam).len();if(!L.vb||!L.ib||away>90)return;float b[Skate::Bones][12]={};rig(b);
 float keep[4],c6[4],was_[78][4];d->GetVertexShaderConstantF(5,keep,1);d->GetVertexShaderConstantF(6,c6,1);d->GetVertexShaderConstantF(16,was_[0],78);float c7[4];d->GetVertexShaderConstantF(7,c7,1);d->SetVertexShader(vsw);const float o[4]={m.at.x,m.at.y,m.at.z,0};const float* e=lampOver(m.at);const float l[4]={e[0]*1.1f,e[1]*1.1f,e[2]*1.1f,1};float c[8][4];for(auto& q:c)for(auto& v:q)v=1;const float leg[4]={0,0,0,1};d->SetVertexShaderConstantF(7,leg,1);
 d->SetVertexShaderConstantF(5,o,1);d->SetVertexShaderConstantF(6,l,1);d->SetVertexShaderConstantF(16,b[0],Skate::Bones*3);d->SetVertexShaderConstantF(86,&c[0][0],8);d->SetStreamSource(0,L.vb,0,sizeof(V));d->SetIndices(L.ib);
 static const float K[Kinds][4]={{0,1,0,.3f},{0,.6f,0,.16f},{1,.6f,0,.24f},{1,1,0,.20f},{0,.5f,0,.16f},{0,1,1,.6f},{0,1,0,.25f},{0,1,0,.5f},{0,1,0,.30f},{0,0,3,1}};
 for(auto& r:L.run){if(!r.count||r.kind>Glow)continue;const int coat=r.kind==Granite?int(Mach):int(r.kind);d->SetTexture(0,skin[coat]);d->SetTexture(1,slope[coat]);d->SetPixelShaderConstantF(2,K[r.kind],1);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,L.nv,r.first,r.count/3);}
 d->SetVertexShaderConstantF(5,keep,1);d->SetVertexShaderConstantF(6,c6,1);d->SetVertexShaderConstantF(16,was_[0],78);d->SetVertexShaderConstantF(7,c7,1);(void)far_;
}
// --- Remix: three things to place, whatever the number of materials.
static remixapi_MaterialHandle material(int k,remixapi_MaterialHandle needles){
 if(k==Fir&&needles)return needles;static remixapi_MaterialHandle m[Skins]={};if(m[k])return m[k];static wchar_t file[Skins][3][MAX_PATH*2];static wchar_t rel[Skins][3][64];
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.hash=0x495636524b520010ull+k;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.5f;op.metallicConstant=k==Gold||k==Metal?1.f:0.f;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfoTranslucentEXT tr={};tr.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_TRANSLUCENT_EXT;tr.transmittanceTexture=L"";tr.refractiveIndex=k==Ice?1.31f:1.12f;tr.transmittanceColor=k==Ice?remixapi_Float3D{.90f,.96f,1.f}:remixapi_Float3D{.985f,.995f,.99f};tr.transmittanceMeasurementDistance=k==Ice?.10f:.05f;
 if(name[k]){static const wchar_t kind[3]={L'a',L'n',L'r'};for(int i=0;i<3;i++){swprintf(rel[k][i],64,L"VIWinter\\rock_%hs_%c.dds",name[k],kind[i]);SnowStuff::file(file[k][i],rel[k][i]);}mi.normalTexture=file[k][1];if(k<Glass||k==Mach){mi.albedoTexture=file[k][0];op.roughnessTexture=file[k][2];}}
 if(k==Glow){op.roughnessConstant=.6f;mi.emissiveIntensity=6.f;mi.emissiveColorConstant={1.f,.74f,.42f};}
 mi.pNext=k==Glass||k==Ice?(void*)&tr:(void*)&op;if(g_rx->CreateMaterial(&mi,&m[k])!=REMIXAPI_ERROR_CODE_SUCCESS)m[k]=nullptr;return m[k];
}
// Cut on the loading thread; then the nearest piece first, one a frame. Remix takes the full set at every distance.
static std::vector<Pieces::Piece> pieces;
static void portion(){
 pieces.clear();const Lod& L=lod[0];std::vector<Pieces::Range> r[3];for(auto& q:L.run)if(q.count)r[q.kind>=Glass?2:q.kind==Fir?1:0].push_back({q.first,q.count,int(q.kind)});
 for(int g=0;g<3;g++)if(!r[g].empty())Pieces::plan(pieces,g,r[g],L.f.data(),L.nv,[&](UINT i){return mid+L.v[i].p;});      // 0 solid, 1 spruces, 2 clear
 std::vector<V>().swap(lod[1].v);std::vector<UINT>().swap(lod[1].f);
}
static remixapi_HardcodedVertex corner(const V& q,const float* tone=nullptr){
 remixapi_HardcodedVertex o={};memcpy(o.position,&q.p,12);for(int c=0;c<3;c++)o.normal[c]=float((q.n>>(8*c))&255)/127.5f-1;o.texcoord[0]=q.u;o.texcoord[1]=q.v;
 DWORD t=0xff000000;for(int c=0;c<3;c++)t|=DWORD(std::min(255.f,float((q.t>>(8*c))&255)*1.3f*(tone?tone[2-c]:1)))<<(8*c);o.color=t;return o;
}
static bool upload(remixapi_MaterialHandle needles,bool& whole){          // false: refused, ask again later
 Lod& L=lod[0];int best=-1;float least=1e9f;for(size_t i=0;i<pieces.size();i++)if(!pieces[i].h&&pieces[i].tries<60){const float d=(pieces[i].mid-f.cam).len()-pieces[i].half+(pieces[i].group==2?20.f:0.f);if(d<least){least=d;best=int(i);}}
 whole=best<0||L.v.empty();if(whole){std::vector<V>().swap(L.v);std::vector<UINT>().swap(L.f);return true;}
 if(!Pieces::room())return true;Pieces::Piece& p=pieces[best];
 if(Pieces::give(p,L.f.data(),L.nv,0x495636524b540000ull+best,[&](UINT i){return corner(L.v[i]);},[&](int k){return k==Cloth_?material(Fir,nullptr):material(k,needles);}))return true;
 p.tries++;return false;
}
// What hangs on one bone as a thing of its own, in the colour it is asked for. The bones carry it, nothing is rebuilt.
static remixapi_MeshHandle cut(const Lod& L,DWORD bone,uint64_t hash){
 if(L.v.empty())return nullptr;std::vector<UINT> f;std::vector<Pieces::Range> r;
 for(auto& q:L.run){const UINT from=UINT(f.size());for(UINT i=0;i+2<q.count;i+=3)if(((L.v[L.f[q.first+i]].l>>16)&255)==bone)f.insert(f.end(),&L.f[q.first+i],&L.f[q.first+i]+3);if(f.size()>from)r.push_back({from,UINT(f.size())-from,int(q.kind)});}
 std::vector<Pieces::Piece> p;Pieces::plan(p,0,r,f.data(),L.nv,[&](UINT i){return L.v[i].p;});if(p.empty())return nullptr;      // no part of it comes near the limit
 Pieces::give(p[0],f.data(),L.nv,hash,[&](UINT i){return corner(L.v[i]);},[&](int k){return material(k==Granite?int(Mach):k,nullptr);});return p[0].h;
}
// All a person wears (skates, scarf, hat) in their own colours as one thing with bones; made once, when the person first shows up.
struct Outfit{int id=0;bool plain=false;float leg=0;LONG used=0;remixapi_MeshHandle h=nullptr;};static Outfit outfit[72];static std::vector<std::pair<LONG,remixapi_MeshHandle>> gone;
static remixapi_MeshHandle outfitOf(const Skate::Who& w){
 const float away=(w.at-f.cam).len();const bool pl=away>7;          // 35,000 to 42,000 triangles near, 3,500 beyond; Remix bends every one of them anew each frame
 Outfit* o=&outfit[0];const float leg=w.fit.leg>0?w.fit.leg:1;for(auto& q:outfit){if(q.id==w.id&&q.plain==pl){if(q.leg==leg||!q.h){q.used=g_presents;if(q.h)return q.h;}o=&q;break;}if(q.used<o->used)o=&q;}
 if(!Pieces::room())return nullptr;Pieces::took(1<<20);if(o->h)gone.push_back({g_presents,o->h});*o=Outfit{};o->id=w.id;o->plain=pl;o->leg=leg;o->used=g_presents;
 const Lod& L=worn[w.woman];if(L.v.empty())return nullptr;float c[8][4];colours(w.id,c,w.woman);const int hat=hatOf(w.id);const P a=Skate::frames[w.woman].ank;std::vector<remixapi_HardcodedVertex> v;std::vector<UINT> f,back(L.nv,~0u);std::vector<float> wt;std::vector<uint32_t> ix;struct Cut{size_t i;UINT n;int k;size_t v;UINT nv;};std::vector<Cut> cuts;
 for(auto& r:L.run){if(!r.count||r.kind==Glow||!onHead(r.kind,hat,pl))continue;const size_t at=f.size(),v0=v.size();for(UINT i=0;i<r.count;i++){const UINT q=L.f[r.first+i];UINT& b=back[q];if(b==~0u){b=UINT(v.size()-v0);const V& p=L.v[q];remixapi_HardcodedVertex e={};P u=p.p;const int bone=(p.l>>16)&255;float shin=0;      // the shaft of the boot bends with the shin, the foot of it with the blade: otherwise it comes through the trousers
     if(bone==Skate::BladeL||bone==Skate::BladeR){const float mx=bone==Skate::BladeL?-a.x:a.x,s=1+(leg-1)*Cloth::ss(-.05f,.02f,u.z-a.z);u.x=mx+(u.x-mx)*s;u.y=a.y+(u.y-a.y)*s;shin=.85f*Cloth::ss(-.03f,.07f,p.p.z-a.z);}
     memcpy(e.position,&u,12);for(int k=0;k<3;k++)e.normal[k]=float((p.n>>(8*k))&255)/127.5f-1;e.texcoord[0]=p.u;e.texcoord[1]=p.v;DWORD t=0xff000000;const float* tone=c[std::min<int>(7,(p.l>>8)&255)];for(int k=0;k<3;k++)t|=DWORD(std::min(255.f,float((p.t>>(8*k))&255)*1.3f*tone[2-k]))<<(8*k);e.color=t;v.push_back(e);for(int k=0;k<4;k++){wt.push_back(k==0?1-shin:k==1?shin:0);ix.push_back(UINT(k==1&&shin>0?bone-4:bone));}}f.push_back(b);}
  cuts.push_back({at,UINT(f.size()-at),stuffOf(r.kind),v0,UINT(v.size()-v0)});}      // corners belong to one run only: every surface sends its own and no more
 std::vector<remixapi_MeshInfoSurfaceTriangles> s;for(auto& q:cuts){remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=v.data()+q.v;t.vertices_count=q.nv;t.indices_values=f.data()+q.i;t.indices_count=q.n;t.material=material(q.k,nullptr);if(!t.material)return nullptr;t.skinning_hasvalue=TRUE;t.skinning_value.bonesPerVertex=4;t.skinning_value.blendWeights_values=wt.data()+4*q.v;t.skinning_value.blendWeights_count=4*q.nv;t.skinning_value.blendIndices_values=ix.data()+4*q.v;t.skinning_value.blendIndices_count=4*q.nv;s.push_back(t);}
 static UINT serial=0;remixapi_MeshInfo m={};m.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;m.hash=0x495636534b560000ull+(++serial);m.surfaces_count=UINT(s.size());m.surfaces_values=s.data();if(s.empty()||g_rx->CreateMesh(&m,&o->h)!=REMIXAPI_ERROR_CODE_SUCCESS)o->h=nullptr;return o->h;
}
static void hang(remixapi_MeshHandle mesh,const float* m,P at,const Skate::Who* w=nullptr){
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestCompareOp=7;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 remixapi_InstanceInfoBoneTransformsEXT bt={};if(w){bt.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BONE_TRANSFORMS_EXT;bt.boneTransforms_values=(const remixapi_Transform*)w->put;bt.boneTransforms_count=Skate::Bones;bl.pNext=&bt;}
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=mesh;ob.doubleSided=TRUE;auto& t=ob.transform.matrix;for(int r=0;r<3;r++)for(int q=0;q<4;q++)t[r][q]=m[r*4+q];t[0][3]+=at.x;t[1][3]+=at.y;t[2][3]+=at.z;g_rx->DrawInstance(&ob);
}
#include "Trace.h"
// Called in the middle of the game's order to draw this person, so skate and foot are of the same picture; the things themselves were made in wear(), one a frame.
static void hangOn(Skate::Who& w){
 const float away=(w.at-f.cam).len();if(!dressed||away>60||g_presents-Skate::hatsAt>2)return;remixapi_MeshHandle h=nullptr;for(auto& q:outfit)if(q.id==w.id&&q.h){q.used=g_presents;h=q.h;if(q.plain==(away>7))break;}
 if(!h)return;static const float still[12]={1,0,0,0,0,1,0,0,0,0,1,0};Skate::worn(w);hang(h,still,w.at,&w);w.hung=g_presents;w.bare=0;Skate::hungs++;
}
static void wear(){
 if(!dressed)return;Skate::dress=hangOn;
 {static UINT n=0;static DWORD t=0;n++;if(GetTickCount()-t>10000){if(t&&Skate::orders)Log("rink clothes for Remix: a frame %.1f pieces ordered by the game (%.1f seen by the draw hook), %.1f whole people, %.1f with skates and hat",float(Skate::orders)/n,float(Skate::seenOrders)/n,float(Skate::whole)/n,float(Skate::hungs)/n);t=GetTickCount();n=0;Skate::orders=Skate::seenOrders=Skate::whole=Skate::hungs=0;}}
 Skate::hatsAt=g_presents;for(size_t i=0;i<gone.size();)if(g_presents-gone[i].first>8){g_rx->DestroyMesh(gone[i].second);gone[i]=gone.back();gone.pop_back();}else i++;
 static const float still[12]={1,0,0,0,0,1,0,0,0,0,1,0};for(auto& w:Skate::all){if(!w.id||g_presents-w.frame>3||(w.at-f.cam).len()>60||!Skate::dressedThisFrame(w))continue;
#ifdef RINK_LAB
  Skate::worn(w);if(auto mesh=outfitOf(w))hang(mesh,still,w.at,&w);
#else
  outfitOf(w);
#endif
 }
 if(Party::live){static remixapi_MeshHandle part_[7]={};static int asked[7]={};for(int k=0;k<7;k++)if(!part_[k]&&asked[k]<4&&Pieces::room()){asked[k]++;part_[k]=cut(worn[2],k,0x495636534b550100ull+k);}float b[Skate::Bones][12]={};rig(b);for(int k=0;k<7;k++)if(part_[k])hang(part_[k],b[k],Party::machine.at);}
 Trace::show();
}
}
