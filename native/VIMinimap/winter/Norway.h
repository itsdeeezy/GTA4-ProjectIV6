// The plaza's Christmas tree and the place around it: granite wall, gilded statue, basin, boxes, rail, skate house, ice.
// Static buffers: nothing is transformed or sent per frame. Tree: pine0/1/2.tree (switch at 78 and 170 m), every lamp a
// quad of its own. FusionFix draws about ten batches; RTX keeps retained meshes, a metal and an ice material and soft lamps.
#include "Rink.h"
#include "Plaza.h"
namespace Norway {
struct V{P p,n;DWORD c;float u,v;};static_assert(sizeof(V)==36);
struct Q{P p;DWORD c;float x,y,r,k;};static_assert(sizeof(Q)==32);
struct Part{
 std::vector<V> v;std::vector<UINT> f;std::vector<Bulb> b;UINT lit=0,nv=0,nf=0,nb=0;   // f[lit..] shines at night
 IDirect3DVertexBuffer9 *vb=nullptr,*qb=nullptr;IDirect3DIndexBuffer9 *ib=nullptr,*qi=nullptr;
};
enum{Near,Mid,Far,Stone,Ice,Angel,AngelFar,Parts};                          // Stone: only the small lamps of the place; its shapes are in Plaza.h
static Part part[Parts];static bool ok=false,ice=false,site=false,haveSite=false,haveIce=false;
static const P court={-124.f,472.f,8.56f};static IDirect3DTexture9 *sheet=nullptr;
static IDirect3DPixelShader9 *ps2=nullptr,*ps3=nullptr;
static IDirect3DTexture9* skin=nullptr;static IDirect3DVertexDeclaration9 *decl=nullptr,*qdecl=nullptr;
static IDirect3DVertexShader9 *vs0=nullptr,*vs1=nullptr;static IDirect3DPixelShader9 *ps0=nullptr,*ps1=nullptr;
static bool active=false,ready=false,whole=false;static Item at;static float far_=0;static double spent=0;static int drawn=0;
// The strings of bulbs in the twelve hedges round the ice (tools/winter/rink/hedgebulbs.py) come last in stone.tree, hedge by hedge. The game drops a hedge
// at 40 m; its bulbs go a little sooner, or they hang in the air over nothing.
struct Hedge{UINT first,n;P mid;};static std::vector<Hedge> hedges;static float hedgeFade(const Hedge& h){return 1-Snow::smooth(((f.cam-court-h.mid).len()-33.f)/5.f);}
static int hedgeOf(const Bulb& b){return b.p.z>5.5f&&b.radius>.0165f&&b.radius<.0175f?1+(b.p.y>0?64:0)+int((b.p.x+30.f)/6.1f):0;}
static UINT findHedges(const std::vector<Bulb>& b){hedges.clear();int was=0;UINT plain=UINT(b.size());
 for(UINT i=0;i<b.size();i++){const int h=hedgeOf(b[i]);if(h&&plain==b.size())plain=i;if(h&&h!=was)hedges.push_back({i,0,{0,0,0}});if(h){auto& g=hedges.back();g.mid=g.mid+b[i].p;g.n++;}was=h;}
 for(auto& g:hedges)g.mid=g.mid*(1.f/g.n);return plain;}
static UINT plainLamps=0;
static bool read(const char* name,Part& a){
 FILE* fp=open(name);if(!fp)return false;UINT h[4]={};bool good=fread(h,4,4,fp)==4&&h[0]==0x59574F4E&&h[1]<200000&&h[2]<900000&&h[3]<60000;
 if(good){a.v.resize(h[1]);a.f.resize(h[2]);a.b.resize(h[3]);
  good=fread(a.v.data(),sizeof(V),h[1],fp)==h[1]&&fread(a.f.data(),4,h[2],fp)==h[2]&&fread(a.b.data(),sizeof(Bulb),h[3],fp)==h[3];}
 fclose(fp);if(!good)return false;
 for(auto i:a.f)if(i>=h[1])return false;
 std::vector<UINT> plain,shine;for(size_t i=0;i+2<a.f.size();i+=3){auto& t=(a.v[a.f[i]].c>>24)==254?shine:plain;t.insert(t.end(),&a.f[i],&a.f[i]+3);}
 a.lit=UINT(plain.size());a.f=plain;a.f.insert(a.f.end(),shine.begin(),shine.end());for(auto& v:a.v)v.c|=0xff000000;a.nv=h[1];a.nf=UINT(a.f.size());a.nb=h[3];return true;
}
static const char* const file[Parts]={"pine0.tree","pine1.tree","pine2.tree","stone.tree","rink.tree","angel0.tree","angel1.tree"};
static bool there(const char* n){FILE* fp=open(n);if(fp)fclose(fp);return fp!=nullptr;}
static int castWhat(Sun::Tall* t,int room);
static void load(IDirect3DDevice9*){                      // only looks what is there; tend() brings it in when the plaza comes near
 ok=there(file[Near])&&there(file[Mid])&&there(file[Far])&&there("pine.dds");
 site=ok&&there(file[Stone])&&there("rock.bin")&&there("rock_env.dds");
 ice=ok&&there(file[Ice])&&there("rink.dds");haveSite=site;haveIce=ice;Snow::Land::rink=ice;
 Sun::tall=castWhat;Log("winter plaza files: tree %d site %d ice %d",ok,site,ice);
}
template<class T,class B> static bool fill(B* b,const std::vector<T>& s){void* p;if(!b||FAILED(b->Lock(0,0,&p,0)))return false;memcpy(p,s.data(),s.size()*sizeof(T));b->Unlock();return true;}
static bool buffers(IDirect3DDevice9* d,Part& a){
 if(a.vb&&a.ib&&(a.b.empty()||(a.qb&&a.qi)))return true;
 std::vector<Q> q;std::vector<UINT> i;q.reserve(a.b.size()*4);i.reserve(a.b.size()*6);
 for(size_t k=0;k<a.b.size();k++){auto& b=a.b[k];UINT o=UINT(q.size());float s=.80f+.40f*hash(UINT(k)*7+19);
  for(int j=0;j<4;j++)q.push_back({b.p,b.c|0xff000000,j==0||j==3?-1.f:1.f,j<2?-1.f:1.f,b.radius,s});
  for(UINT j:{0u,1u,2u,0u,2u,3u})i.push_back(o+j);}
 if(!a.vb&&FAILED(Raw::of(d)->CreateVertexBuffer(UINT(a.v.size()*sizeof(V)),D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&a.vb,nullptr)))return false;
 if(!a.ib&&FAILED(Raw::of(d)->CreateIndexBuffer(UINT(a.f.size()*4),D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,D3DPOOL_MANAGED,&a.ib,nullptr)))return false;
 if(q.empty())return fill(a.vb,a.v)&&fill(a.ib,a.f);
 if(!a.qb&&FAILED(Raw::of(d)->CreateVertexBuffer(UINT(q.size()*sizeof(Q)),D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&a.qb,nullptr)))return false;
 if(!a.qi&&FAILED(Raw::of(d)->CreateIndexBuffer(UINT(i.size()*4),D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,D3DPOOL_MANAGED,&a.qi,nullptr)))return false;
 return fill(a.vb,a.v)&&fill(a.ib,a.f)&&fill(a.qb,q)&&fill(a.qi,i);
}
static bool program(IDirect3DDevice9* d){                    // without a device: only compile (loading thread)
 static ID3DBlob* brewed[6]={};static int tried=0;if(ps1&&vs1&&ps0&&vs0&&decl&&qdecl)return true;if(tried==life)return false;tried=d?life:0;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* src[7]={R"(
 row_major float4x4 VP:register(c0);float4 T:register(c4);float4 O:register(c5);float4 eye:register(c6);
 struct Out{float4 p:POSITION;float4 c:COLOR0;float2 uv:TEXCOORD0;float3 w:TEXCOORD1;float3 n:TEXCOORD2;};
 Out main(float4 p:POSITION,float3 n:NORMAL,float4 c:COLOR0,float2 uv:TEXCOORD0){
  Out o;float3 w=float3(T.x*p.x-T.y*p.y,T.y*p.x+T.x*p.y,T.z*p.z)+O.xyz;o.n=float3(T.x*n.x-T.y*n.y,T.y*n.x+T.x*n.y,n.z);w+=o.n*T.w*length(w-eye.xyz);      // T.w: wire never gets thinner than the eye can hold
  o.p=mul(float4(w,1),VP);o.c=c;o.uv=uv;o.w=w;return o;})",R"(
 row_major float4x4 VP:register(c0);float4 T:register(c4);float4 O:register(c5);float4 eye:register(c6);float4 R:register(c7);float4 U:register(c8);
 struct Out{float4 p:POSITION;float4 c:COLOR0;float2 uv:TEXCOORD0;float2 s:TEXCOORD1;};
 Out main(float4 p:POSITION,float4 c:COLOR0,float4 q:TEXCOORD0){
  Out o;float3 w=float3(T.x*p.x-T.y*p.y,T.y*p.x+T.x*p.y,T.z*p.z)+O.xyz;float3 to=eye.xyz-w;float d=length(to);
  // At night the quad holds a halo, by day only the glass. Never under a pixel and a half.
  float2 side=w.xy-O.xy;bool behind=T.w<.5&&dot(side,eye.xy-O.xy)<-.04*length(side)*length(eye.xy-O.xy);
  // By day the lit glass counts, warm colours first; at night the white and blue ones sparkle. Held at a size the eye can see from afar.
  float night=saturate(R.w),blue=saturate((c.b-c.r)*1.4),white=saturate(min(c.r,min(c.g,c.b))*1.6-.3),green=saturate((c.g-c.r)*1.3)*(1-blue);
  // A lamp is 5 cm of glass: near by it is that and no more, far off never less than a bright point. The quad also holds its halo.
  float r=max(q.z*(1+.20*white*night),d*lerp(.00104,.00118,night)*(T.w>.5?.6:1))*4;
  c.rgb=lerp(c.rgb*lerp(float3(1.22,1.02,.92),float3(1.20,.92,.60),white),c.rgb*(1+.30*white+.35*blue),night);
  if(T.w<.5){float f=dot(side,eye.xy-O.xy)/max(.01,length(side)*length(eye.xy-O.xy));c.rgb*=lerp(1,.42+.58*saturate(f*1.35),saturate((d-14)/20));}      // at the rim one looks along the surface and hundreds of lamps share a pixel
  w+=to/d*.07+(R.xyz*q.x+U.xyz*q.y)*r;o.p=mul(float4(w,1),VP);o.c=c;o.uv=q.xy;o.s=float2(q.w*exp2(-.0055*d)*U.w,1);
  // Lights on the far side are behind the needles anyway.
  if(behind)o.p=float4(0,0,-1,1);
  return o;})",R"(
 sampler2D skin:register(s0);float4 eye:register(c0);float4 mode:register(c2);
 float4 main(float4 c:COLOR0,float2 uv:TEXCOORD0,float3 w:TEXCOORD1,float3 n:TEXCOORD2):COLOR0{
  float4 s=tex2D(skin,uv);clip(s.a-.34);float3 v=w-eye.xyz;float d=length(v),night=eye.w;n=normalize(n);
  float3 L=normalize(float3(-.34,.46,.82));float sky=.5+.5*n.z,sun=saturate(dot(n,L)*.8+.2);
  float3 day=lerp(float3(.50,.54,.60),float3(.80,.85,.92),sky)+sun*float3(.52,.49,.43);day*=sunlit(w,n).rgb;
  // At night the needles are nearly black; the lamps around them leave a little of every colour.
  float3 q=w*float3(2.9,3.4,2.6)+w.zxy*float3(1.7,1.3,2.2)+float3(0,2.1,4.2);
  float3 q2=w.yzx*float3(7.1,8.3,6.7)+w*float3(5.3,4.1,6.1)+float3(1.3,3.7,.4);float3 near_=saturate(.5+.16*sin(q)+.38*sin(q2)*sin(q2.yzx*1.7+q));
  float3 dark=lerp(float3(.09,.105,.14),float3(.13,.15,.19),sky),lit=float3(.86,.62,.40)+near_*float3(.62,.46,.46);float sheen=.35+.65*saturate(dot(n,-normalize(v)));
  float white=saturate((min(s.r,min(s.g,s.b))-.55)*5);float3 o=lerp(s.rgb*c.rgb*day*lerp(.78,.98,white),s.rgb*c.rgb*dark+(s.rgb*lerp(1.7,.55,white)+.030)*lit*(c.g*(.25+.75*c.g))*sheen*mode.y,night);      // needles by day; snow, presents and star are the white part of the sheet
  if(mode.x>1.5){     // brass: the sky, the walls and the lamps round it in a polished surface
   float3 r=reflect(normalize(v),n);float up=smoothstep(-.25,.75,r.z),band=saturate(1-abs(r.z-.05)*5);float3 q3=r*float3(9.3,7.7,11.9)+w*1.7;float lamps=pow(saturate(.5+.5*sin(q3.x)*sin(q3.y+1.3)+.25*sin(q3.z)),7);
   o=lerp(c.rgb*(lerp(float3(.34,.32,.30),float3(1.02,1.06,1.12),up)-.22*band)*day+pow(saturate(dot(r,L)),40)*float3(1.1,1.0,.8),c.rgb*(lerp(.10,.24,up)+lamps*float3(1.9,1.5,1.0)),night);}
  else if(mode.x>.5){      // The star: cut glass lit from inside. A facet is dim until it happens to throw a lamp of the core at the eye; then it flares, some of them in colours.
   float3 V=normalize(v);float k=abs(dot(n,V)),g=frac(dot(floor(n*41+.5),float3(.1271,.3117,.0747))*7.13),at_=dot(reflect(V,n),float3(17.3,11.9,23.7))+g*6.283;
   float spark=pow(.5+.5*sin(at_),9),pale=pow(saturate(1-k),3);float3 split=.5+.5*cos(at_*.7+float3(0,2.1,4.2));
   float3 glass=c.rgb*(.50+.62*g+.45*pale)*float3(1.04,1.0,.93)+c.rgb*spark*lerp(float3(2.0,1.86,1.55),split*2.2,step(.84,g));
   float3 clear_=c.rgb*day*(.66+.62*g+.30*pale)+spark*float3(.55,.55,.52)+.10*split*spark;o=lerp(clear_,glass,night);}
  // Drawn after the game's colour grade: the same slight loss of colour as Daylight.h leaves the city.
  o=lerp(lerp(dot(o,float3(.3,.59,.11)).xxx,o,.92),o,night);
  float haze=1-exp2(-max(0,d-5)*lerp(.0110,.0100,night));
  return float4(lerp(o,lerp(float3(.60,.64,.68),float3(.16,.17,.19),night),haze*(mode.x>.5?.35:.8)),1);})",R"(
 float4 eye:register(c0);
 float4 main(float4 c:COLOR0,float2 uv:TEXCOORD0,float2 s:TEXCOORD1):COLOR0{
  float q=length(uv),night=eye.w;clip(1-q);float e=.25;
  // white hot in the middle, its colour round that, then a soft halo; deep inside the tree (alpha) it is dimmer
  float dim=c.a<.01?1:c.a;float body=saturate((e*1.10-q)/(e*.45))*s.x,hot=saturate(1-q/(e*.62));hot*=hot;float h=1-q,halo=h*h*h*lerp(.30,.42,night)*s.x;
  return float4((c.rgb*(body*lerp(1.00,1.25,night)+halo)+body*hot*lerp(.75,.80,night))*dim,body);})",Rink::source,R"(
 // Lamplight of the tree lying on the snow and the stone around it. Not over the sunken court.
 float4 eye:register(c0);
 float4 main(float4 c:COLOR0,float2 uv:TEXCOORD0,float3 w:TEXCOORD1,float3 n:TEXCOORD2):COLOR0{
  float2 q=w.xy-float2(-148.6,472);clip(w.x>-143.0&&abs(w.y-473.3)<14.2?-1:1);float d=length(q);        // reaches as far as the arcades
  float3 hue=float3(.98,.74,.52)+.11*sin(float3(q.x*.9+q.y*.5,q.y*.8+2,q.x*.6-q.y+4));
  return float4(hue*(.62*exp2(-max(0,d-4.6)*.24)+.34*exp2(-d*.075))*(1-smoothstep(22,30,d))*eye.w,0);})"};
 bool good=true;
 for(int i=0;i<6;i++){if(brewed[i])continue;ID3DBlob *code=nullptr,*err=nullptr;
  const std::string all=i==2||i==4?std::string(Sun::read)+src[i]:std::string(src[i]);      // the tree and the ice of the rink ask for the sun
#ifdef RINK_LAB
  if(i==4&&getenv("MIRROR")){std::string t=all;const size_t at_=t.rfind(" float haze=");t.insert(at_," return float4(seen_*(own_.y>.5?F:1),1);");ID3DBlob* e=nullptr;if(FAILED(cc(t.c_str(),t.size(),"norway",nullptr,nullptr,"main","ps_3_0",0,0,&brewed[i],&e)))Log("mirror view: %s",e?(const char*)e->GetBufferPointer():"?");continue;}
#endif
  if(FAILED(cc(all.c_str(),all.size(),"norway",nullptr,nullptr,"main",i<2?"vs_3_0":"ps_3_0",0,0,&code,&err))){Log("plaza tree shader %d: %s",i,err?(const char*)err->GetBufferPointer():"?");good=false;if(err)err->Release();break;}
  if(err)err->Release();brewed[i]=code;}
 if(!d||!good){FreeLibrary(lib);return good;}
 for(int i=0;i<6;i++){auto w=(const DWORD*)brewed[i]->GetBufferPointer();
  good&=SUCCEEDED(i==0?d->CreateVertexShader(w,&vs0):i==1?d->CreateVertexShader(w,&vs1):i==2?d->CreatePixelShader(w,&ps0):i==3?d->CreatePixelShader(w,&ps1):i==4?d->CreatePixelShader(w,&ps2):d->CreatePixelShader(w,&ps3));brewed[i]->Release();brewed[i]=nullptr;}
 FreeLibrary(lib);
 const D3DVERTEXELEMENT9 a[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,0},{0,24,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,28,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
 const D3DVERTEXELEMENT9 b[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
 good&=SUCCEEDED(d->CreateVertexDeclaration(a,&decl))&&SUCCEEDED(d->CreateVertexDeclaration(b,&qdecl));Log("plaza tree shaders %d",good);return good;
}
// ---- the shadow of all this in the game's own shadow pictures (Sun.h): the tree, what stands round the ice, the ice machine
static IDirect3DVertexDeclaration9* castDecl[2]={};
static void castDraw(IDirect3DDevice9* d,int what){
 const float k[4]={what==0?.34f:-1.f,0,0,0};d->SetPixelShaderConstantF(0,k,1);const float deep=Sun::way==2?1.f:0.f;
 if(!castDecl[what?1:0]){const WORD at_=what?24:28;const D3DVERTEXELEMENT9 e[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,at_,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};if(FAILED(d->CreateVertexDeclaration(e,&castDecl[what?1:0])))return;}
 d->SetVertexDeclaration(castDecl[what?1:0]);auto place_=[&](float c,float s,float z,P o){const float t[2][4]={{c,s,z,deep},{o.x,o.y,o.z,0}};d->SetVertexShaderConstantF(3,t[0],2);};
 auto run=[&](IDirect3DVertexBuffer9* vb,UINT stride,IDirect3DIndexBuffer9* ib,UINT nv,UINT from,UINT n){if(!n)return;d->SetStreamSource(0,vb,0,stride);d->SetIndices(ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,nv,from,n/3);Sun::castDraws++;};
 if(what==0){Part& a=part[Mid];place_(at.cs,at.sn,at.s,at.at);d->SetTexture(0,skin);run(a.vb,sizeof(V),a.ib,a.nv,0,a.nf);return;}
 d->SetTexture(0,nullptr);if(what==1){place_(1,0,1,court);run(Rock::lod[0].vb,sizeof(Rock::V),Rock::thinB,Rock::lod[0].nv,0,Rock::thinN);return;}
 const auto& m=Party::machine;Rock::Lod& L=Rock::worn[2];UINT to=0;for(auto& r:L.run)if(r.kind<=Rock::Glow)to=std::max(to,r.first+r.count);place_(cosf(m.yaw),sinf(m.yaw),1,m.at);run(L.vb,sizeof(Rock::V),L.ib,L.nv,0,to);      // its wheels sit under the hood then: nobody sees that in the shade
}
static int castWhat(Sun::Tall* t,int room){
 if(!active||!ready||room<3)return 0;int n=0;if(part[Mid].vb&&part[Mid].ib&&skin)t[n++]={at.at+P{0,0,13.f*at.s},15.f*at.s,castDraw,0,3,.22f};
 if(site&&Rock::ready&&far_<130){if(Rock::thinB)t[n++]={court+P{0,0,2},19,castDraw,1,2,.10f};if(Rock::dressed&&Party::live&&Rock::worn[2].vb&&Rock::worn[2].ib)t[n++]={Party::machine.at+P{0,0,1},2.8f,castDraw,2,1,.08f};}
 return n;
}
// Same render states as the caller's pass; the caller's vertex shader, format and first pixel constants are put back.
// QA runs only: what the graphics card spends on the plaza. The answers are read a few frames later, never waited for.
struct Clock{IDirect3DQuery9 *a=nullptr,*b=nullptr,*f=nullptr,*j=nullptr;int state=0;};
static Clock clocks[8];static int turn=0,gpuN=0;static double gpuMs=0;
static Clock* gpuBegin(IDirect3DDevice9* d){
 static int qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(!qa||T_mute>.5f)return nullptr;
 static UINT ask=0,rest=0;if(T_dfast<.5f||(ask++&15)==8)for(auto& c:clocks)if(c.state==1){UINT64 x=0,y=0,hz=0;BOOL bad=TRUE;
  if(c.j->GetData(&bad,sizeof bad,0)==S_OK&&c.f->GetData(&hz,8,0)==S_OK&&c.a->GetData(&x,8,0)==S_OK&&c.b->GetData(&y,8,0)==S_OK){if(!bad&&hz&&y>=x){gpuMs+=1000.*double(y-x)/double(hz);gpuN++;}c.state=0;}}
 if(T_dfast>.5f&&(rest++&15))return nullptr;
 Clock& c=clocks[turn++&7];if(c.state)return nullptr;
 if(!c.a&&(FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMP,&c.a))||FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMP,&c.b))||FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ,&c.f))||FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT,&c.j)))){qa=0;return nullptr;}
 c.j->Issue(D3DISSUE_BEGIN);c.a->Issue(D3DISSUE_END);return &c;
}
static void gpuEnd(Clock* c){if(!c)return;c->b->Issue(D3DISSUE_END);c->f->Issue(D3DISSUE_END);c->j->Issue(D3DISSUE_END);c->state=1;}
// From 120 m on the tree and its place are mostly behind houses, and were drawn all the same, .06 ms a picture on the game's thread. The card counts its pixels: while
// there are none it is drawn in every fourth picture only, to see whether it has come into view. Tune word treehide, 0 = always drawn, as before.
struct Count{IDirect3DQuery9* q=nullptr;bool open=false,wait=false;LONG at=0;};static Count count_;static bool hidden=false;
static void dropCount(){if(count_.q)count_.q->Release();count_=Count{};hidden=false;}
static bool leaveOut(IDirect3DDevice9* d){
 if(T_treehide<.5f||far_<=120){hidden=false;return false;}Count& c=count_;
 if(c.wait&&g_presents-c.at>=3){DWORD px=0;const HRESULT r=c.q->GetData(&px,sizeof px,0);if(r!=S_FALSE){c.wait=false;hidden=r==S_OK&&px==0;}else if(g_presents-c.at>60)dropCount();}
 const P v=at.at-f.cam;const float front=v.dot(f.dir);if(front<-60||fabsf(v.dot(right))>60+1.7f*std::max(front,0.f))return true;
 if(hidden&&(g_presents&3))return true;
 if(!c.wait&&(hidden||!(g_presents&7))){if(!c.q&&FAILED(d->CreateQuery(D3DQUERYTYPE_OCCLUSION,&c.q))){c.q=nullptr;return false;}c.open=SUCCEEDED(c.q->Issue(D3DISSUE_BEGIN));}
 return false;
}
static void counted(){Count& c=count_;if(c.open){c.q->Issue(D3DISSUE_END);c.open=false;c.wait=true;c.at=g_presents;}}
static void rasterNow(IDirect3DDevice9* d,IDirect3DVertexShader9* back);
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back){if(!active||!ready||leaveOut(d))return;rasterNow(d,back);counted();}
static void rasterNow(IDirect3DDevice9* d,IDirect3DVertexShader9* back){
 if(!active||!ready)return;const double t0=nowMs();
 // Tree, rink and the light on the ground (it ends 30 m from the tree) wholly outside the picture: nothing is sent. The lines on the ice go on, and nobody loses their skates.
 if(T_dfast>.5f&&at.s<1.2f){const P mid_=(site?P{at.at.x+17.6f,at.at.y,at.at.z+8}:P{at.at.x,at.at.y,at.at.z+8})-f.cam;const float r=site?52.f:36.f,front=mid_.dot(f.dir);
  if(front<-r||fabsf(mid_.dot(right))>r*1.8f+1.5f*std::max(front,0.f)||fabsf(mid_.dot(up))>r*1.5f+1.05f*std::max(front,0.f)){
   program(d);if(ice&&site&&far_<60.f){Rink::marked=Marks::paint(d,f.night);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);}
   if(site&&far_<240.f&&Rock::ready&&Rock::dressed){Skate::hatsAt=g_presents;for(auto& w:Skate::all)if(w.id&&Skate::dressedThisFrame(w)&&(w.at-f.cam).len()<=70)w.bare=0;}
   spent+=nowMs()-t0;++drawn;return;}}
 Clock* const clock=gpuBegin(d);
bool all=program(d);
 if(all){
  auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};
  auto wrap=[&](DWORD m){d->SetSamplerState(0,D3DSAMP_ADDRESSU,m);d->SetSamplerState(0,D3DSAMP_ADDRESSV,m);};
  auto mode=[&](float m){float c[4]={m,T_treeglow,0,0};d->SetPixelShaderConstantF(2,c,1);};
  auto draw=[&](Part& p,UINT from,UINT n){if(!n)return;d->SetStreamSource(0,p.vb,0,sizeof(V));d->SetIndices(p.ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,p.nv,from,n/3);};
  const float t[]={at.cs,at.sn,at.s,0},o[]={at.at.x,at.at.y,at.at.z,0},eye[]={f.cam.x,f.cam.y,f.cam.z,f.night},one[]={1,0,1,1},flat[]={1,0,1,0},mid[]={court.x,court.y,court.z,0};      // fourth number: for the lamps 1 = not on the tree; for solid things it pushes the surface out by that much of the distance, so 0 for the ice and the pool of light
  auto own=[&]{d->SetVertexShaderConstantF(4,t,1);d->SetVertexShaderConstantF(5,o,1);};auto world=[&]{d->SetVertexShaderConstantF(4,one,1);d->SetVertexShaderConstantF(5,mid,1);};
  Part& a=part[far_>170.f?Far:far_>78.f?Mid:Near];const bool place_=site&&far_<240.f;
  const float rr[]={right.x,right.y,right.z,f.night};
  auto lamp=[&](int k,float s){Part& p=part[k==2?Stone:k];if(!p.nb||s<=.01f)return;const float uu[]={up.x,up.y,up.z,s};k==2?world():own();d->SetVertexShaderConstantF(7,rr,1);d->SetVertexShaderConstantF(8,uu,1);
   d->SetStreamSource(0,p.qb,0,sizeof(Q));d->SetIndices(p.qi);const UINT most=k==2?plainLamps:p.nb;if(most)d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,p.nb*4,0,most*2);
   if(k==2)for(size_t i_=0;i_<hedges.size();i_++){const Hedge& h=hedges[i_];const float v=hedgeFade(h)*s;if(v<.02f)continue;
    // hedges side by side in the buffer that burn alike go in one draw
    if(T_dfast>.5f){UINT n_=h.n;while(i_+1<hedges.size()&&hedges[i_+1].first==h.first+n_&&hedgeFade(hedges[i_+1])*s==v)n_+=hedges[++i_].n;const float one_[]={up.x,up.y,up.z,v};d->SetVertexShaderConstantF(8,one_,1);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,h.first*4,n_*4,h.first*6,n_*2);continue;}
    const float one_[]={up.x,up.y,up.z,v};d->SetVertexShaderConstantF(8,one_,1);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,h.first*4,h.n*4,h.first*6,h.n*2);}};
  if(ice&&place_&&far_<60.f)Rink::marked=Marks::paint(d,f.night);
  d->SetVertexDeclaration(decl);d->SetVertexShader(vs0);wrap(D3DTADDRESS_CLAMP);
  // What stands round the ice once more, upside down under it: the mirror picture for the ice.
  if(ice&&far_<Rink::reach&&Rink::begin(d)){
   const float low[]={f.cam.x,f.cam.y,2*Rink::level-f.cam.z,f.night};d->SetVertexShaderConstantF(6,low,1);
   rs(D3DRS_ALPHABLENDENABLE,FALSE);rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ZWRITEENABLE,TRUE);
   own();d->SetPixelShader(ps0);d->SetTexture(0,skin);Part& m=part[Mid];mode(0);draw(m,0,m.lit);mode(1);draw(m,m.lit,m.nf-m.lit);
   if(place_){world();d->SetPixelShaderConstantF(0,low,1);Rock::draw(d,1,false,skin,f.night,true);d->SetPixelShaderConstantF(0,eye,1);d->SetVertexDeclaration(decl);d->SetVertexShader(vs0);}
   rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,FALSE);rs(D3DRS_SRCBLEND,D3DBLEND_ONE);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
   d->SetVertexDeclaration(qdecl);d->SetVertexShader(vs1);d->SetPixelShader(ps1);lamp(1,1.3f);if(place_)lamp(2,1);
   d->SetVertexDeclaration(decl);d->SetVertexShader(vs0);Rink::end(d);
  }
  own();d->SetVertexShaderConstantF(6,eye,1);d->SetPixelShader(ps0);d->SetTexture(0,skin);wrap(D3DTADDRESS_CLAMP);
  rs(D3DRS_ALPHABLENDENABLE,FALSE);rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ZWRITEENABLE,TRUE);
  mode(0);draw(a,0,a.lit);mode(1);draw(a,a.lit,a.nf-a.lit);
  if(g_smoothOn){const float m[12]={at.cs,-at.sn,0,at.at.x,at.sn,at.cs,0,at.at.y,0,0,at.s,at.at.z};SmoothAdd(d,a.vb,a.ib,skin,a.nv,0,a.nf/3,m);}
  if(place_){world();Rock::draw(d,far_>62.f,false,skin,f.night);d->SetVertexDeclaration(decl);d->SetVertexShader(vs0);}
  if(ice&&far_<140.f){
   world();d->SetVertexShaderConstantF(4,flat,1);d->SetPixelShader(ps2);d->SetPixelShaderConstantF(2,o,1);d->SetTexture(0,sheet);wrap(D3DTADDRESS_WRAP);Rink::bind(d,far_<Rink::reach);
   // The stains of the old floor (sl_glue_01) lie 1 cm under the ice and the game's shader pulls them towards the eye, more the farther they are: from the parapet they lay on the
   // ice as brown planks (Snow1550 s231). The ice is pulled just as much (.24 % of the way; measured on their edges in s233: .22 %).
   {float m[16];memcpy(m,vp,64);const float A=sqrtf((m[2]*m[2]+m[6]*m[6]+m[10]*m[10])/std::max(1e-9f,m[3]*m[3]+m[7]*m[7]+m[11]*m[11]));m[14]+=(m[14]-A*m[15])*Rink::pull;d->SetVertexShaderConstantF(0,m,4);draw(part[Ice],0,part[Ice].nf);d->SetVertexShaderConstantF(0,vp,4);}
   Rink::unbind(d);
  }
  rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,FALSE);
  // Light on the ground, so only for eyes above it: from the stairs up to the tree one looked at it from below, a bright sheet with a straight edge over half the picture (Snow1482).
  const float above=Snow::smooth((f.cam.z-13.85f)/.45f);
  if(f.night*above>.02f&&far_<140.f){
   // pulled 40 cm towards the eye so snow and steps under it do not cut it
   const P lift=(f.cam-P{at.at.x,at.at.y,13.8f}).unit()*.4f;const float low[]={at.at.x+lift.x,at.at.y+lift.y,13.80f+lift.z,0};d->SetVertexShaderConstantF(4,flat,1);d->SetVertexShaderConstantF(5,low,1);
   static const V pool[4]={{{-30,-30,0},{0,0,1},~0u,0,0},{{30,-30,0},{0,0,1},~0u,1,0},{{30,30,0},{0,0,1},~0u,1,1},{{-30,30,0},{0,0,1},~0u,0,1}};
   rs(D3DRS_SRCBLEND,D3DBLEND_ONE);rs(D3DRS_DESTBLEND,D3DBLEND_ONE);const float dim[]={f.cam.x,f.cam.y,f.cam.z,f.night*above};d->SetPixelShaderConstantF(0,dim,1);d->SetPixelShader(ps3);d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN,2,pool,sizeof(V));d->SetPixelShaderConstantF(0,eye,1);
  }
  if(place_&&far_<140.f){world();rs(D3DRS_SRCBLEND,D3DBLEND_ONE);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);Rock::draw(d,far_>62.f,true,skin,f.night);}
  // Lamps: many small ones melt into fewer larger ones between 60 and 90 m; those stay for as long as the tree is drawn.
  rs(D3DRS_SRCBLEND,D3DBLEND_ONE);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
  d->SetVertexDeclaration(qdecl);d->SetVertexShader(vs1);d->SetPixelShader(ps1);
  const float w=Snow::smooth((far_-60.f)/30.f);
  for(int k=0;k<3;k++){
   if(k<2||place_)lamp(k,k==2?1-Snow::smooth((far_-70.f)/40.f):k?w:1-w);
  }
  rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);wrap(D3DTADDRESS_WRAP);
 }
 d->SetStreamSource(0,nullptr,0,0);d->SetIndices(nullptr);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 gpuEnd(clock);spent+=nowMs()-t0;++drawn;
}
static remixapi_MaterialHandle material(int k){
 // 0 needles, 4 ice (the stone, gold and glass of the place: Plaza.h)
 static remixapi_MaterialHandle m[5]={};if(m[k])return m[k];if(k<2&&!skin)return nullptr;
 const float rough[]={.82f,.34f,.27f,.10f,.13f},metal[]={0,.6f,1,0,0};      // 1: the angels' wire and brass
 remixapi_MaterialInfoGameTexturesEXT gt={};gt.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_GAME_TEXTURES_EXT;gt.colorTexture=k<2?skin:sheet;
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.pNext=&gt;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";
 op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=rough[k];op.metallicConstant=metal[k];op.useDrawCallAlphaState=k!=4&&k!=2;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x495636574e520010ull+k;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 if(k==4){                                                 // the ice: colour, cuts and polish of the whole sheet, read by Remix itself
  static wchar_t file[3][MAX_PATH*2];mi.pNext=&op;op.pNext=nullptr;
  mi.albedoTexture=SnowStuff::file(file[0],L"VIWinter\\ice_a.dds");mi.normalTexture=SnowStuff::file(file[1],L"VIWinter\\ice_n.dds");op.roughnessTexture=SnowStuff::file(file[2],L"VIWinter\\ice_r.dds");
 }
 if(g_rx->CreateMaterial(&mi,&m[k])!=REMIXAPI_ERROR_CODE_SUCCESS)m[k]=nullptr;return m[k];
}
// Both hand over one piece at a time (Pieces.h) and say when there is nothing left to hand over. What is there already is drawn.
struct Given{std::vector<Pieces::Piece> body;std::vector<remixapi_MeshHandle> glow;std::vector<int> hedge;bool cut=false,solid=false,lamps=false;size_t lamp=0,shine=0;int tries=0;};static Given given[Parts];
static bool solid(int i,int k){
 Part& a=part[i];Given& g=given[i];if(i>=Angel)a.lit=a.nf;if(g.solid||a.v.empty())return true;auto mt=material(k);if(!mt)return false;
 if(!g.cut){g.cut=true;Pieces::plan(g.body,0,{{0,i<3?a.lit:UINT(a.f.size()),k}},a.f.data(),UINT(a.v.size()),[&](UINT j){return a.v[j].p;});}
 for(auto& p:g.body)if(!p.h&&p.tries<60){if(!Pieces::room())return false;if(!Pieces::give(p,a.f.data(),UINT(a.v.size()),0x495636574e550000ull+i*256+(&p-g.body.data()),[&](UINT j){auto& s=a.v[j];remixapi_HardcodedVertex o={};memcpy(o.position,&s.p,12);memcpy(o.normal,&s.n,12);o.texcoord[0]=s.u;o.texcoord[1]=s.v;o.color=s.c;return o;},[&](int){return mt;}))p.tries++;return false;}
 g.solid=true;return true;
}
static const float t_=.5257311f,o_=.8506508f;static const P ico[12]={{-t_,0,o_},{t_,0,o_},{-t_,0,-o_},{t_,0,-o_},{0,o_,t_},{0,o_,-t_},{0,-o_,t_},{0,-o_,-t_},{o_,t_,0},{-o_,t_,0},{o_,-t_,0},{-o_,-t_,0}};
static const BYTE side[60]={0,4,1,0,9,4,9,5,4,4,5,8,4,8,1,8,10,1,8,3,10,5,3,8,5,2,3,2,7,3,7,10,3,7,6,10,7,11,6,11,0,6,0,1,6,6,1,10,9,0,11,9,11,2,9,2,5,7,2,11};
static float tall_(const Bulb& b){return 1+1.1f*std::min(1.f,std::max(0.f,(b.p.z-.5f)/6));}
static bool grains(int i){
 // Four-sided grains of light and the star, on the white field of the decoration sheet.
 Part& a=part[i];Given& G=given[i];if(G.lamps||a.v.empty()||(a.b.empty()&&a.lit==a.f.size())){G.lamps=true;return true;}if(!Pieces::room())return false;
 // Corners are shared and the lists are given back: 43000 lamps as loose triangles were 33 MB of the game's own memory for good.
 if(!tex[1]||!ensureMaterial(1))return false;std::vector<remixapi_HardcodedVertex> g;std::vector<uint32_t> ix;g.reserve(Pieces::most/45);ix.reserve(Pieces::most/12);auto full=[&]{return g.size()*Pieces::corner+ix.size()*4>Pieces::most-16384;};if(!G.shine)G.shine=a.lit;size_t lamp=G.lamp,shine=G.shine;const float u=896/4096.f,v=384/2048.f;
 auto add=[&](P p,P n,DWORD c){remixapi_HardcodedVertex o={};memcpy(o.position,&p,12);memcpy(o.normal,&n,12);o.texcoord[0]=u;o.texcoord[1]=v;o.color=c;g.push_back(o);};
 const P c[]={{.94f,0,-.33f},{-.47f,.82f,-.33f},{-.47f,-.82f,-.33f},{0,0,1}};const int q[]={0,1,3,1,2,3,2,0,3,1,0,2};
 // Close by a grain with four sides is a white scrap of paper: what one can walk up to gets a shape. The small lamps of the place hang from a dark
 // socket, with a drop of glass that is brightest in the middle; the tree's lowest seven metres have twenty sides.
 static const float ring[13][3]={{.54f,1.45f,.05f},{.62f,1.38f,.05f},{.62f,.70f,.05f},{.60f,.66f,.55f},{.78f,.42f,.9f},{.92f,.12f,1.f},{.98f,-.18f,1.f},{.97f,-.48f,1.f},{.88f,-.78f,1.f},{.72f,-1.04f,.92f},{.50f,-1.25f,.85f},{.26f,-1.38f,.75f},{.0f,-1.42f,.7f}};      // half width, height, how bright
 auto dim=[](DWORD k,float s){DWORD o=0xff000000;for(int i_=0;i_<3;i_++)o|=DWORD(float((k>>(8*i_))&255)*s)<<(8*i_);return o;};
 auto high=[&](const Bulb& b){return i==0?tall_(b):i==1?2.f:1.f;};
 int hedge=-1;if(i==Stone)for(size_t h=0;h<hedges.size();h++)if(lamp>=hedges[h].first&&lamp<hedges[h].first+hedges[h].n)hedge=int(h);
 const size_t stop=i!=Stone?a.b.size():hedge>=0?size_t(hedges[hedge].first+hedges[hedge].n):size_t(plainLamps);      // a mesh for every hedge
 for(;lamp<stop&&!full();lamp++){auto& b=a.b[lamp];const uint32_t at=uint32_t(g.size());const DWORD k_=b.c|0xff000000;
  // The socket (z) is on top where a string hangs; on a hedge the bulb stands in the leaves with it, else dark caps lay open on the snow (Snow1561 s13).
  if(i==Stone){const float h1=sinf(b.p.x*91.7f+b.p.y*37.1f),h2=sinf(b.p.y*71.3f+b.p.x*19.9f);const P z=P{h1*.45f,h2*.45f,hedge>=0?-1.f:1.f}.unit(),x=P{z.z,0,-z.x}.unit(),y=z.cross(x);constexpr int M=12;
   for(auto& r:ring)for(int j=0;j<M;j++){const float an=j*6.2831853f/M;const P d=x*cosf(an)+y*sinf(an);add(b.p+(d*r[0]+z*r[1])*b.radius,(d+z*(r[1]*.5f)).unit(),dim(k_,r[2]));}
   for(int r=0;r<12;r++)for(int j=0;j<M;j++){const uint32_t p0=at+r*M+j,p1=at+r*M+(j+1)%M;for(uint32_t v_:{p0,p1,p1+M,p0,p1+M,p0+M})ix.push_back(v_);}}
  // FusionFix never draws a lamp smaller than a bright point; here 5 cm of glass at 40 m are a pixel and a half and the tree stood dark (Snow1481). Nobody comes
  // near those higher up, so they grow with their height, to 2.1 times at 6.5 m, which is FusionFix's size at 40 m; the far tree's likewise from 78 m on. No more triangles for it.
  else if(i==0&&b.p.z<7){for(auto& k:ico)add(b.p+k*(b.radius*high(b)),k,k_);for(int k:side)ix.push_back(at+k);}
  else{for(auto& k:c)add(b.p+k*(b.radius*high(b)),k,k_);for(int k:q)ix.push_back(at+k);}}
 if(lamp==a.b.size())for(;shine<a.f.size()&&!(shine%3==a.lit%3&&full());shine++){auto& s=a.v[a.f[shine]];ix.push_back(uint32_t(g.size()));add(s.p+s.n*.006f,s.n,s.c);}
 if(g.empty()){G.lamps=true;return true;}remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=g.data();t.vertices_count=g.size();t.indices_values=ix.data();t.indices_count=ix.size();t.material=Frost::material[1];
 remixapi_MeshInfo m={};m.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;m.hash=0x495636574e560000ull+i*256+G.glow.size();m.surfaces_count=1;m.surfaces_values=&t;remixapi_MeshHandle h=nullptr;Pieces::took(UINT(g.size()*Pieces::corner+ix.size()*4));
 if(g_rx->CreateMesh(&m,&h)!=REMIXAPI_ERROR_CODE_SUCCESS||!h){if(++G.tries>60)G.lamps=true;return false;}G.glow.push_back(h);G.hedge.push_back(hedge);G.lamp=lamp;G.shine=shine;if(lamp==a.b.size()&&shine>=a.f.size())G.lamps=true;return G.lamps;
}
static void put(remixapi_MeshHandle h,const Item& a,int blend){
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestEnabled=blend==1;bl.alphaBlendEnabled=blend==2;bl.alphaTestCompareOp=blend==1?4:7;bl.alphaTestReferenceValue=blend==1?87:0;
 bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=h;ob.doubleSided=TRUE;
 auto& t=ob.transform.matrix;t[0][0]=t[1][1]=a.cs;t[0][1]=-a.sn;t[1][0]=a.sn;t[2][2]=a.s;t[0][3]=a.at.x;t[1][3]=a.at.y;t[2][3]=a.at.z;g_rx->DrawInstance(&ob);
}
static void putAll(int i,const Item& a,int blend){for(auto& p:given[i].body)if(p.h)put(p.h,a,blend);}
static void glowAll(int i,const Item& a){if(i<Stone&&T_treelamps<.5f)return;      // tests: what the lamps of the big tree cost under RTX
 auto& G=given[i];for(size_t k=0;k<G.glow.size();k++){const int h=k<G.hedge.size()?G.hedge[k]:-1;if(h>=0&&(h>=int(hedges.size())||hedgeFade(hedges[h])<.5f))continue;place(G.glow[k],1,a);}}
// Remix: from the stairs a lamp of twenty sides is a hexagon as wide as a hand (Snow1561). Whoever stands close gets balls round them: the lowest seven metres in twenty
// slices, each made when the camera comes within ten metres of it (beyond, a lamp is under ten pixels wide) and given back 40 m away. The lamps of twenty sides stay inside.
struct Slice{UINT first=0,n=0;P mid={};std::vector<remixapi_MeshHandle> h;UINT done=0;int tries=0;};static Slice slice[20];static std::vector<Bulb> low;
static int sliceOf(const P& p){return std::min(19,std::max(0,int((atan2f(p.y,p.x)+3.1415927f)*3.1830989f)));}
static void keepLow(const std::vector<Bulb>& b){                 // on the loading thread: 330 KB stay
 low.clear();for(auto& q:b)if(q.p.z<7)low.push_back(q);low.shrink_to_fit();std::sort(low.begin(),low.end(),[](const Bulb& x,const Bulb& y){return sliceOf(x.p)<sliceOf(y.p);});
 for(auto& c:slice){c.first=c.n=0;}for(UINT i=0;i<low.size();i++){auto& c=slice[sliceOf(low[i].p)];if(!c.n++)c.first=i;}
 for(int i=0;i<20;i++){const float a=(i+.5f)*.31415927f-3.1415927f;slice[i].mid={7*cosf(a),7*sinf(a),0};}
}
struct Ball{std::vector<P> v;std::vector<uint32_t> t;};
static Ball ball(const P* ico,const BYTE* side,int cut){           // every edge of the twenty sides cut in two or three, the corners on the sphere
 Ball o;auto at=[&](P p){p=p.unit();for(size_t i=0;i<o.v.size();i++)if((o.v[i]-p).dot(o.v[i]-p)<1e-6f)return uint32_t(i);o.v.push_back(p);return uint32_t(o.v.size()-1);};
 for(int k=0;k<60;k+=3){const P a=ico[side[k]],b=(ico[side[k+1]]-a)*(1.f/cut),c=(ico[side[k+2]]-a)*(1.f/cut);auto q=[&](int i,int j){return at(a+b*float(i)+c*float(j));};
  for(int i=0;i<cut;i++)for(int j=0;i+j<cut;j++){for(auto x:{q(i,j),q(i+1,j),q(i,j+1)})o.t.push_back(x);if(i+j+1<cut)for(auto x:{q(i+1,j),q(i+1,j+1),q(i,j+1)})o.t.push_back(x);}}
 return o;
}
static bool round_(Slice& c,int id){                               // one mesh a call: true when the slice is complete
 if(c.done>=c.n||c.tries>20)return true;if(!Pieces::room()||!tex[1]||!ensureMaterial(1))return false;static Ball b2,b3;if(b3.v.empty()){b2=ball(ico,side,2);b3=ball(ico,side,3);}
 std::vector<remixapi_HardcodedVertex> g;std::vector<uint32_t> ix;g.reserve(Pieces::most/48);ix.reserve(Pieces::most/12);UINT k=c.done;
 for(;k<c.n&&g.size()*Pieces::corner+ix.size()*4<Pieces::most-16384;k++){auto& b=low[c.first+k];const Ball& s=b.p.z<3.5f?b3:b2;const uint32_t at_=uint32_t(g.size());const float r=b.radius*tall_(b)*1.01f;
  for(auto& q:s.v){remixapi_HardcodedVertex o={};const P w=b.p+q*r;memcpy(o.position,&w,12);memcpy(o.normal,&q,12);o.texcoord[0]=896/4096.f;o.texcoord[1]=384/2048.f;o.color=b.c|0xff000000;g.push_back(o);}for(auto q:s.t)ix.push_back(at_+q);}
 remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=g.data();t.vertices_count=g.size();t.indices_values=ix.data();t.indices_count=ix.size();t.material=Frost::material[1];
 remixapi_MeshInfo m={};m.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;m.hash=0x495636574e5c0000ull+id*16+c.h.size();m.surfaces_count=1;m.surfaces_values=&t;remixapi_MeshHandle h=nullptr;Pieces::took(UINT(g.size()*Pieces::corner+ix.size()*4));
 if(g_rx->CreateMesh(&m,&h)!=REMIXAPI_ERROR_CODE_SUCCESS||!h){c.tries++;return false;}c.h.push_back(h);c.done=k;return k>=c.n;
}
static void balls(const Item& a,float dist){
 if(low.empty()||T_treelamps<.5f)return;static bool have=false;
 if(dist>40){if(have){for(auto& c:slice)if(!c.h.empty()){g_rx->DestroyMesh(c.h.back());c.h.pop_back();c.done=0;return;}have=false;for(auto& c:slice)c.tries=0;}return;}      // one a frame
 const P v=f.cam-a.at;const P eye={a.cs*v.x+a.sn*v.y,-a.sn*v.x+a.cs*v.y,v.z};if(eye.x*eye.x+eye.y*eye.y>17*17)return;
 for(int i=0;i<20;i++){Slice& c=slice[i];P d=eye-c.mid;d.z-=std::min(7.f,std::max(0.f,eye.z));if(!c.n||d.dot(d)>100)continue;if(round_(c,i))for(auto h:c.h)place(h,1,a);have=have||!c.h.empty();}
}
static void lamps(float distance){
 // Soft lamps in mixed colours outside the tree's outline; then the lamps of the place, the same list the night light of FusionFix was baked with
 // (tools/winter/rink/lights.json): lamps at the statue's foot, red-gold on the wall, four floods from the poles on the ice, two in the skate house.
 enum{T=5,N=T+13};static remixapi_LightHandle h[N]={};if(f.night<.25f||!g_rx->CreateLight||!g_rx->DrawLightInstance)return;
 static const float l[N][12]={{-140.2f,464.6f,18.5f,.9f,7.6f,4.9f,2.9f},{-140.2f,479.4f,18.5f,.9f,6.0f,4.9f,4.4f},{-140.9f,472.f,26.5f,.8f,6.4f,5.0f,3.4f},{-157.4f,472.f,21.f,.9f,7.0f,4.7f,3.0f},{-148.6f,472.f,38.8f,.45f,3.2f,3.7f,4.6f},
  {-134.4f,469.9f,9.3f,0.08f,277.1f,166.2f,72.03f,-0.5324f,0.4893f,0.6907f,52.f,0.8f},
  {-134.4f,473.9f,9.3f,0.08f,277.1f,166.2f,72.03f,-0.5324f,-0.4893f,0.6907f,52.f,0.8f},
  {-134.3f,471.9f,9.3f,0.08f,166.2f,109.7f,56.52f,-0.578f,0.f,0.816f,40.f,0.8f},
  {-137.8f,467.9f,9.3f,0.08f,102.9f,43.22f,22.64f,-0.2169f,-0.09713f,0.9713f,70.f,0.9f},
  {-137.8f,476.1f,9.3f,0.08f,102.9f,43.22f,22.64f,-0.2169f,0.09713f,0.9713f,70.f,0.9f},
  {-127.4f,459.4f,22.5f,0.32f,173.2f,121.2f,58.9f,0.2321f,0.5118f,-0.8272f,34.f,0.9f},
  {-113.9f,459.4f,22.5f,0.32f,63.1f,103.9f,185.5f,-0.0349f,0.5875f,-0.8085f,32.f,0.9f},
  {-127.4f,487.5f,22.5f,0.32f,158.3f,117.2f,63.3f,0.08011f,-0.6008f,-0.7954f,32.f,0.9f},
  {-113.9f,487.5f,22.5f,0.32f,77.9f,92.8f,185.5f,-0.1476f,-0.5961f,-0.7892f,34.f,0.9f},
  {-136.2f,461.5f,10.72f,0.05f,172.2f,130.9f,79.2f,0.f,0.f,-1.f,0.f,0.5f},
  {-133.4f,461.5f,10.72f,0.05f,172.2f,130.9f,79.2f,0.f,0.f,-1.f,0.f,0.5f},
  {-136.4f,469.4f,9.3f,0.08f,166.2f,103.1f,49.87f,-0.06099f,0.5642f,0.8234f,46.f,0.8f},
  {-136.4f,474.4f,9.3f,0.08f,166.2f,103.1f,49.87f,-0.06099f,-0.5642f,0.8234f,46.f,0.8f}};
 if(site&&distance<110){static std::vector<remixapi_LightHandle> own;auto& L=Torches::list();own.resize(L.size());for(size_t i=0;i<L.size();i++){const auto& q=L[i];if(!q.kind)continue;if(!own[i]){remixapi_LightInfoSphereEXT s={};s.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO_SPHERE_EXT;s.position={q.x,q.y,q.z};s.radius=.06f;s.volumetricRadianceScale=.04f;const float k=q.bare*q.range*.115f;
   remixapi_LightInfo info={};info.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO;info.pNext=&s;info.hash=0x495636584d540040ull+i;info.radiance={k*powf(q.r/255,2.2f)*22,k*powf(q.g/255,2.2f)*22,k*powf(q.b/255,2.2f)*22};info.isDynamic=1;if(g_rx->CreateLight(&info,&own[i])!=REMIXAPI_ERROR_CODE_SUCCESS){own[i]=nullptr;PassLog::fail(PassLog::Lights);continue;}}
   if(!own[i]||g_rx->DrawLightInstance(own[i])!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Lights);}}
 // the line of light under the coping of the long walls
 if(site&&distance<110){static const float line[5][3]={{-136.38f,459.675f,12.4f},{-123.91f,459.675f,12.4f},{-111.44f,459.675f,12.4f},{-135.98f,487.205f,13.2f},{-109.02f,487.205f,7.6f}};static remixapi_LightHandle strip[5]={};
  for(int i=0;i<5;i++){if(!strip[i]){remixapi_LightInfoCylinderEXT s={};s.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO_CYLINDER_EXT;s.position={line[i][0],line[i][1],12.905f};s.radius=.02f;s.axis={1,0,0};s.axisLength=line[i][2];s.volumetricRadianceScale=.04f;
   remixapi_LightInfo info={};info.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO;info.pNext=&s;info.hash=0x495636584d550040ull+i;info.radiance={7.6f,5.5f,3.3f};info.isDynamic=1;if(g_rx->CreateLight(&info,&strip[i])!=REMIXAPI_ERROR_CODE_SUCCESS){strip[i]=nullptr;PassLog::fail(PassLog::Lights);continue;}}if(!strip[i]||g_rx->DrawLightInstance(strip[i])!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Lights);}}
 for(int i=0;i<N;i++){
  if(i>=T&&!site)break;
  if(!h[i]){auto q=l[i];remixapi_LightInfoSphereEXT s={};s.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO_SPHERE_EXT;s.position={q[0],q[1],q[2]};s.radius=q[3];s.volumetricRadianceScale=i<T?.15f:.05f;
   if(q[10]>0){s.shaping_hasvalue=1;s.shaping_value.direction={q[7],q[8],q[9]};s.shaping_value.coneAngleDegrees=q[10];s.shaping_value.coneSoftness=q[11]*.5f;s.shaping_value.focusExponent=0;}
   remixapi_LightInfo info={};info.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO;info.pNext=&s;info.hash=0x495636584d530040ull+i;info.radiance={q[4],q[5],q[6]};info.isDynamic=1;
   if(g_rx->CreateLight(&info,&h[i])!=REMIXAPI_ERROR_CODE_SUCCESS){h[i]=nullptr;PassLog::fail(PassLog::Lights);continue;}}
  if(!h[i]||g_rx->DrawLightInstance(h[i])!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Lights);
 }
}
// Near the plaza only: read on a thread, one piece a frame to the card, our own copies given back. FusionFix lets go again far away;
// Remix keeps its meshes outside the game's memory.
static void tend(IDirect3DDevice9* d,bool rx){
 static std::atomic<int> got{0};static int step=0;if(!ok)return;
 const float x=f.cam.x+148.6f,y=f.cam.y-472.f,dd=x*x+y*y;int g=got.load();
 if(g==0){if(dd<380.f*380.f){got=1;std::thread([rx]{Short::guard("plaza tree",[rx]{try{bool good=true;for(int i=0;i<Parts;i++)if(there(file[i]))good=read(file[i],part[i])&&good;plainLamps=findHedges(part[Stone].b);if(haveSite&&good&&!Rock::read()){haveSite=site=false;Log("plaza shapes: file not usable");}if(!rx){Rock::brew();program(nullptr);}else{if(haveSite&&good)Rock::portion();if(good)keepLow(part[Near].b);}got=good?2:-1;}catch(const std::bad_alloc&){Short::hit("plaza tree");got=0;}});}).detach();}return;}
 if(g==2){
  if(rx){                                                  // one piece a frame: what is seen from afar, the ice, the place itself from the nearest piece on, the near tree, the lamps
   static int pause_=0,stage=0,refused=0;static double most_=0;static UINT frames_=0;if(pause_>0){pause_--;return;}if(!Pieces::room())return;frames_++;const double t0=nowMs();
   static const struct{int what,part,mat;}order[]={{0,0,0},{1,Far,0},{1,Mid,0},{1,Ice,4},{2,Mid,0},{3,0,0},{4,0,0},{1,Near,0},{2,Stone,0},{2,Near,0},{2,Far,0},{1,AngelFar,1},{2,AngelFar,0},{1,Angel,1},{2,Angel,0},{5,0,0}};
   const auto q=order[stage];bool next=true,fine=true;
   if(q.what==0){skin=readDDS(d,"pine.dds");next=fine=skin!=nullptr;}
   else if(q.what==1){next=solid(q.part,q.mat);fine=next||Pieces::used>0;}
   else if(q.what==2){next=grains(q.part);fine=next||Pieces::used>0;}
   else if(q.what==3){if(haveSite)fine=Rock::upload(material(0),next);}
   else if(q.what==4)ready=true;                            // seen from now on; the rest joins it
   most_=std::max(most_,nowMs()-t0);if(!fine){pause_=50;if(++refused>60){next=true;Log("winter plaza: step %d given up",stage);refused=0;}else if(refused==1)Log("winter plaza: step %d refused, asked for again",stage);}
   if(q.what<5){if(next)stage++;return;}
   size_t mb=0;int n=int(Rock::pieces.size());for(auto& a:part){mb+=a.v.size()*sizeof(V)+a.f.size()*4+a.nb*size_t(152);std::vector<V>().swap(a.v);std::vector<UINT>().swap(a.f);std::vector<Bulb>().swap(a.b);}for(auto& g_:given)n+=int(g_.body.size()+g_.glow.size());
   whole=true;got=3;Log("winter plaza in: ready %d, %u %u %u tris, %u and %u lights, %d pieces in %u frames, longest %.2f ms, our copies %.1f MB",ready,part[0].nf/3,part[1].nf/3,part[2].nf/3,part[0].nb,part[1].nb,n,frames_,most_,mb/1048576.);return;
  }
  const int k=step++;
  if(k==0){skin=readDDS(d,"pine.dds");return;}if(k==1)return;if(k==2){if(haveIce){sheet=readDDS(d,"rink.dds");Rink::load(d);}return;}
  if(k<3+Parts){if(part[k-3].nv)buffers(d,part[k-3]);return;}
  if(haveSite){static int q=0;if(k==3+Parts)q=0;if(Rock::bring(d,q++))return;}
  size_t mb=0;for(auto& a:part){mb+=a.v.size()*sizeof(V)+a.f.size()*4+a.nb*size_t(152);std::vector<V>().swap(a.v);std::vector<UINT>().swap(a.f);std::vector<Bulb>().swap(a.b);}
  bool good=skin!=nullptr;for(auto& a:part)if(a.nv&&(!a.vb||!a.ib||(a.nb&&(!a.qb||!a.qi))))good=false;
  ready=good;got=3;Log("winter plaza in: ready %d, %u %u %u tris, %u and %u lights, meshes %.1f MB",good,part[0].nf/3,part[1].nf/3,part[2].nf/3,part[0].nb,part[1].nb,mb/1048576.);return;
 }
 static int mine=1;const bool once_more=g==3&&!rx&&!ready&&mine!=life;mine=life;      // no room on the card the first time: once more after a device reset
 if(g==3&&!rx&&(dd>450.f*450.f||once_more)){
  auto drop=[](auto*& p){if(p)p->Release();p=nullptr;};ready=false;for(auto& a:part){drop(a.vb);drop(a.ib);drop(a.qb);drop(a.qi);}drop(skin);drop(sheet);Rock::drop();Rink::drop();step=0;got=0;Log("winter plaza out");
 }
}
// The twelve wire angels of the gardens in front of the rink, two rows face to face. The nearest in full, the rest in a third of the wire.
static float choirD[12];static int choirN=0;static bool haveChoir(){return part[Angel].nv&&part[AngelFar].nv;}
static Item angel(int i){static const float x[]={-95.6f,-89.4f,-86.4f,-81.6f,-79.f,-72.6f};const bool n=i&1;return Item{{x[i/2],n?474.655f:469.325f,13.752f},n?-1.f:1.f,0,1,0};}
static UINT choir(bool rx){
 choirN=0;if(!ready||!haveChoir())return 0;UINT n=0;
 for(int i=0;i<12;i++){const Item a=angel(i);const P v=a.at+P{0,0,1.3f}-f.cam;const float l=v.len();choirD[i]=1e9f;if(l>110||v.dot(f.dir)<-3.f)continue;
  choirD[i]=l;choirN++;const int k=l<10?Angel:AngelFar;n+=part[k].nf/3;if(!rx)continue;
  putAll(k,a,0);const float real=f.night;f.night=real+T_treeday*T_treeglow*(1-real);glowAll(k,a);f.night=real;}
 return n;
}
static void sing(IDirect3DDevice9* d,IDirect3DVertexShader9* back){
 if(!choirN||!ready||!program(d))return;auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};
 const float eye[]={f.cam.x,f.cam.y,f.cam.z,f.night},rr[]={right.x,right.y,right.z,f.night},uu[]={up.x,up.y,up.z,1};
 d->SetVertexShaderConstantF(6,eye,1);d->SetVertexShaderConstantF(7,rr,1);d->SetVertexShaderConstantF(8,uu,1);d->SetPixelShaderConstantF(0,eye,1);d->SetTexture(0,skin);d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
 for(int pass=0;pass<2;pass++){
  rs(D3DRS_ALPHABLENDENABLE,pass);rs(D3DRS_ZWRITEENABLE,!pass);if(!pass)rs(D3DRS_ALPHATESTENABLE,FALSE);else{rs(D3DRS_SRCBLEND,D3DBLEND_ONE);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);}
  d->SetVertexDeclaration(pass?qdecl:decl);d->SetVertexShader(pass?vs1:vs0);d->SetPixelShader(pass?ps1:ps0);
  for(int k=Angel;k<=AngelFar;k++){Part& p=part[k];if(!p.vb||!p.ib||(pass&&(!p.qb||!p.qi)))continue;d->SetStreamSource(0,pass?p.qb:p.vb,0,pass?sizeof(Q):sizeof(V));d->SetIndices(pass?p.qi:p.ib);
   for(int m=0;m<(pass?1:2);m++){const float md[4]={m?2.f:0.f,T_treeglow,0,0};if(!pass)d->SetPixelShaderConstantF(2,md,1);const UINT from=m?p.lit:0,n=m?p.nf-p.lit:p.lit;if(!pass&&!n)continue;
    for(int i=0;i<12;i++){if(choirD[i]>1e8f||(choirD[i]<10)!=(k==Angel))continue;const Item a=angel(i);const float t[]={a.cs,a.sn,a.s,pass?1.f:.00030f},o[]={a.at.x,a.at.y,a.at.z,0};d->SetVertexShaderConstantF(4,t,1);d->SetVertexShaderConstantF(5,o,1);
     if(pass)d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,p.nb*4,0,p.nb*2);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,p.nv,from,n/3);}}}
 }
 rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,FALSE);rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP);d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP);
 d->SetStreamSource(0,nullptr,0,0);d->SetIndices(nullptr);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
static UINT show(const Item& a,float dist,bool rx){
 active=true;at=a;far_=dist;const int i=dist>170.f?Far:dist>78.f?Mid:Near;
 if(f.night>.015f&&dist<220){P c={0,0,25.2f},star=a.at+c+(f.cam-a.at-c).unit()*1.7f;bill(6,star,3.2f,3.2f,col(.80f,.90f,1,.24f*f.night));}
 if(f.night>.015f){                                         // the air around it glows: seen over the roofs before the tree itself is
  const float k=f.night*T_treeglow;const P eye=(f.cam-a.at-P{0,0,11}).unit()*8.f;
  bill(6,a.at+P{0,0,10.5f}+eye,17,20,col(1,.72f,.48f,(.10f+.10f*Snow::smooth((dist-60)/160))*k));bill(6,a.at+P{0,0,9.f}+eye,34,34,col(1,.66f,.44f,.055f*k));}
 UINT n=part[i].nf/3;if(site&&dist<240)n+=Rock::lod[dist>62].ni/3;if(!rx)return n;
 const Item home={court,1,0,1,0};
 putAll(given[i].solid?i:given[Mid].solid?Mid:Far,a,1);      // the near tree is the last to be complete
 // At .22 they gave less light than the haze and the snow around them and stood in the tree as grey dots.
 {const float real=f.night;f.night=real+T_treeday*T_treeglow*(1-real);glowAll(given[i].lamps?i:Mid,a);if(whole)balls(a,dist);
  // By day from across the rink a bulb of 5 cm is a pixel or two and drowns in the needles, and more light only bleaches it (1.8: white). FusionFix never draws one smaller
  // than a pixel and a half. So the larger bulbs of the middle tree join in, at a light that leaves them their colour.
  if(i==Far||(i==Near&&given[Near].lamps&&given[Mid].lamps&&dist>25.f&&real<.5f))glowAll(Mid,a);   // the lamps burn by day too
  if(site&&dist<110)glowAll(Stone,home);f.night=real;}
 if(site&&dist<240)for(auto& p:Rock::pieces)if(p.h&&(p.group<2||dist<140))put(p.h,home,p.group==1);       // Remix: triangles cost it nothing, one set for every distance
 if(ice&&dist<140)putAll(Ice,home,0);
 if(site&&dist<110)Rock::wear();return n;
}
// The wall, statue and rink need our court (no fountain); the episodes keep theirs and get the tree alone.
static void open_(bool open){site=open&&haveSite;ice=open&&haveIce;}
static void report(){if(drawn)Log("plaza tree %.3f ms per frame on the render thread",spent/drawn);if(gpuN)Log("plaza GPU %.3f ms per frame (%d frames, %.0f m away)",gpuMs/gpuN,gpuN,far_);gpuMs=0;gpuN=0;spent=0;drawn=0;}
}
