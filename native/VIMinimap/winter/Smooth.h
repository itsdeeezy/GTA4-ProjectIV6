// Trees and bushes without crawling edges, sharp. FusionFix only (Remix has its own accumulation).
//
// The game draws a tree pixel or it does not: twigs thinner than a pixel break up and jump when the camera moves. Every tree the game draws is noted (Smooth::note, from
// the draw hook) and drawn once more, by model and instanced, into a picture of twice the size that holds nothing but distance and brightness. Four times as many samples
// tell where the twig really runs; the colours come from the finished picture around it: every sample takes the light of the neighbouring pixels of the same distance and
// brightness, samples beside the twig take what is behind it (subpixel reconstruction). So the game's lighting, shadows, fog and lamps stay as they are.
// Off: VIWinter.ini SmoothTrees=0, live: winter_tune.txt smooth=0.
namespace Smooth {
struct Group{IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;IDirect3DBaseTexture9* tex=nullptr;UINT off=0,stride=0,mi=0,nv=0,si=0,pc=0;INT base=0;bool leaf=false;int part=0;float bias=0;DWORD min_=2,many=1;std::vector<float> at;};
static std::vector<Group> groups;static int used=0,shown=0,draws=0,frames=0;static double spent=0,filled=0;static bool tried=false,fine=false;
static IDirect3DTexture9 *mask=nullptr,*scene=nullptr;static IDirect3DSurface9 *maskAt=nullptr,*sceneAt=nullptr,*zAt=nullptr;static UINT W=0,H=0;
static IDirect3DVertexShader9 *vm=nullptr,*vq=nullptr;static IDirect3DPixelShader9 *pm=nullptr,*pr=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static IDirect3DVertexBuffer9* inst=nullptr;static UINT instHas=0;
static std::unordered_map<UINT64,int> seen;
static bool asked(){
 if(Options::configured())return true; // the live master and per-feature gates are now in tick()
 static int is=-1;if(is<0){is=1;if(FILE* f=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,f)){int v=0;if(sscanf(l," SmoothTrees = %d",&v)==1){is=v!=0;break;}}fclose(f);}}return is==1;}
// world = the instance matrix as the game sends it: rows x, y, z axis and place
static void note(IDirect3DDevice9* d,const float (*world)[4],INT base,UINT mi,UINT nv,UINT si,UINT pc,bool leaf,int part=0){
 const P at={world[3][0],world[3][1],world[3][2]},v=at-f.cam;const float d2=v.dot(v);if(d2>260*260||v.dot(f.dir)<-22)return;
 UINT64 key=UINT64(pc)*0x9E3779B97F4A7C15ull^UINT64(si)*0xC2B2AE3D27D4EB4Full^nv;{int q[3]={int(floorf(at.x*16+.5f)),int(floorf(at.y*16+.5f)),int(floorf(at.z*16+.5f))};for(int k:q){key^=UINT(k);key*=0x100000001B3ull;key^=key>>29;}}
 if(!seen.emplace(key,1).second)return;                                        // the same tree in the shadow or mirror picture
 Group* g=nullptr;for(int i=0;i<used;i++)if(groups[i].pc==pc&&groups[i].si==si&&groups[i].nv==nv&&groups[i].leaf==leaf&&groups[i].part==part){g=&groups[i];break;}
 if(!g){
  if(used==int(groups.size()))groups.emplace_back();g=&groups[used];g->at.clear();g->vb=nullptr;g->ib=nullptr;g->tex=nullptr;
  if(FAILED(d->GetStreamSource(0,&g->vb,&g->off,&g->stride))||!g->vb)return;if(FAILED(d->GetIndices(&g->ib))||!g->ib||(g->stride!=36&&g->stride!=52)){if(g->ib)g->ib->Release();g->vb->Release();g->vb=nullptr;g->ib=nullptr;return;}
  d->GetTexture(0,&g->tex);
  // the same level of the twig picture as the game reads: FusionFix sharpens its textures (level bias below zero). With another level the two pictures
  // show twigs in different places, and those only we see turned into black and white dots on the haze.
  g->bias=0;g->min_=2;g->many=1;{DWORD v=0;float b=0;if(SUCCEEDED(d->GetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,&v))){memcpy(&b,&v,4);if(b>-5&&b<5)g->bias=b;}if(SUCCEEDED(d->GetSamplerState(0,D3DSAMP_MINFILTER,&v))&&v==3){g->min_=3;if(SUCCEEDED(d->GetSamplerState(0,D3DSAMP_MAXANISOTROPY,&v))&&v>=1&&v<=16)g->many=v;}
   static bool said=false;if(!said){said=true;Log("smooth trees: the game's twigs with level bias %.2f, filter %u x%u",g->bias,UINT(g->min_),UINT(g->many));}}
  g->base=base;g->mi=mi;g->nv=nv;g->si=si;g->pc=pc;g->leaf=leaf;g->part=part;used++;}
 for(int k=0;k<3;k++)for(int a=0;a<4;a++)g->at.push_back(world[a][k]);
}
static void drop(){for(int i=0;i<used;i++){auto& g=groups[i];if(g.vb)g.vb->Release();if(g.ib)g.ib->Release();if(g.tex)g.tex->Release();g.vb=nullptr;g.ib=nullptr;g.tex=nullptr;g.at.clear();}used=0;seen.clear();}
// Which draws are plants: vertex and triangle counts of every part in the winter archive (treeparts.bin, tools/winter/trees/treeparts.py).
static std::unordered_map<UINT64,bool> parts;static UINT want[64]={};static DWORD lately=0;
static void tick(bool rx,bool on){
 static bool read_=false;if(!read_){read_=true;if(FILE* fp=open("treeparts.bin")){UINT n=0,q[3];fread(&n,4,1,fp);while(n--&&fread(q,4,3,fp)==3){parts[UINT64(q[0])<<32|q[1]]=q[2]!=0;want[(q[1]>>5)&63]|=1u<<(q[1]&31);const UINT h=PlantPlace(q[0],q[1]);g_plantBits[h>>5]|=1u<<(h&31);}fclose(fp);}Log("smooth trees: %u kinds of parts",UINT(parts.size()));}
 g_plantSieve=T_treesieve>.5f;g_treeTest=int(T_trees+.5f)==1?0:int(T_trees+.5f)?int(T_trees+.5f):9;
 g_smoothOn=on&&!rx&&!parts.empty()&&asked()&&Crisp::live&&SetVSCF_og;Stalks::soft=on&&asked();lately=GetTickCount();if(!g_smoothOn)drop();}
// our drawing has stopped (pause, a room): nothing of the game is held on to. Once a picture
static void idle(){if(used&&GetTickCount()-lately>400){drop();g_smoothOn=false;}}
// QA runs only (winter_tune.txt trees=N), both renderers: what do the trees cost? 0 no trees at all, 2 trunks only, 3 no snow on them, 1 as always
static bool test(IDirect3DDevice9* d,INT base,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){
 if(!(want[(pc>>5)&63]>>(pc&31)&1))return false;auto q=parts.find(UINT64(nv)<<32|pc);if(q==parts.end()||(g_treeTest!=9&&!q->second))return false;hr=D3D_OK;
 if(g_treeTest==3){for(auto& m:Shed::models)if(m.nv==nv&&m.pc==pc){const UINT a=m.card[0],n=m.card[Shed::N]-a;if(n)hr=DIP_og(d,D3DPT_TRIANGLELIST,base,mi,nv,si+3*a,n);return true;}return false;}
 return true;
}
// part: 0 a whole draw, 1 a piece of a shaken tree, 2 a piece that is bare
static void hook(IDirect3DDevice9* d,INT base,UINT mi,UINT nv,UINT si,UINT pc,int part){
 if(!part&&!(want[(pc>>5)&63]>>(pc&31)&1))return;      // no plant has that many triangles: at every draw of the game
 if(GetTickCount()-lately>400||seen.size()>6000){drop();g_smoothOn=false;return;}
 bool leaf=true;if(!part){if(!(want[(pc>>5)&63]>>(pc&31)&1))return;auto q=parts.find(UINT64(nv)<<32|pc);if(q==parts.end())return;leaf=q->second;}
 if(!Crisp::plant){IDirect3DSurface9* s=nullptr;const bool main_=SUCCEEDED(d->GetRenderTarget(1,&s))&&s;if(s)s->Release();if(!main_)return;}      // only the picture itself, no shadows or mirrors
 if(!leaf){bool tree=false;const float x=g_vsc[3][0],y=g_vsc[3][1];if(Shed::load())Shed::around({x,y,0},.3f,[&](UINT){tree=true;});if(!tree)return;}
 note(d,g_vsc,base,mi,nv,si,pc,leaf,part);
}
// one of our own trees: world = three rows of four (axes and place)
static void add(IDirect3DDevice9*,IDirect3DVertexBuffer9* vb,IDirect3DIndexBuffer9* ib,IDirect3DTexture9* tex,UINT nv,UINT from,UINT pc,const float* world){
 if(!vb||!ib||!pc)return;if(used==int(groups.size()))groups.emplace_back();auto& g=groups[used++];vb->AddRef();ib->AddRef();if(tex)tex->AddRef();g.vb=vb;g.ib=ib;g.tex=tex;g.off=0;g.stride=36;g.base=0;g.mi=0;g.nv=nv;g.si=from;g.pc=pc;g.leaf=true;g.part=9;g.bias=0;g.min_=2;g.many=1;g.at.assign(world,world+12);
}
static void lost(){drop();auto off=[](auto*& p){if(p)p->Release();p=nullptr;};off(maskAt);off(sceneAt);off(zAt);off(mask);off(scene);off(inst);instHas=0;W=H=0;if(!(pr&&pm&&vm&&vq&&decl))tried=false;}
static bool program(IDirect3DDevice9* d){
 if(tried)return pr&&pm&&vm&&vq&&decl;tried=true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* src[4]={R"(row_major float4x4 VP:register(c0);
 struct O{float4 h:POSITION;float2 uv:TEXCOORD0;float2 k:TEXCOORD1;};
 O main(float3 p:POSITION,float3 n:NORMAL,float4 c:COLOR0,float2 uv:TEXCOORD0,float4 x:TEXCOORD1,float4 y:TEXCOORD2,float4 z:TEXCOORD3){
  O o;float4 q=float4(p,1);float3 w=float3(dot(q,x),dot(q,y),dot(q,z));o.h=mul(float4(w,1),VP);o.uv=uv;float up=dot(n,z.xyz);o.k=float2(o.h.w,(.35+.65*c.r)*(.74+.26*up));return o;})",
 R"(sampler2D s:register(s0);float4 mode:register(c0);
 float4 main(float2 uv:TEXCOORD0,float2 k:TEXCOORD1):COLOR0{float4 t=tex2D(s,uv);if(mode.x>.5)clip(t.a-mode.y);return float4(k.x,dot(t.rgb,float3(.3,.59,.11))*k.y,0,1);})",
 "float4 at:register(c0);struct O{float4 p:POSITION;float2 u:TEXCOORD0;};O main(float4 p:POSITION){O o;o.p=p;o.u=float2(p.x*.5+.5,.5-p.y*.5)+at.xy;return o;}",
 R"(sampler2D S:register(s0);sampler2D M:register(s1);sampler2D Z:register(s5);float4 px:register(c0);
 // samples: 0 the pixel's own middle, 1..4 left right up down, 5..8 the corners, half a pixel away
 static const float4 X0=float4(0,-.5,.5,0),Y0=float4(0,0,0,-.5),X1=float4(0,-.5,.5,-.5),Y1=float4(.5,-.5,-.5,.5);
 float2 m(float2 u,float x,float y){return tex2Dlod(M,float4(u+(float2(x,y)-.25)*px.xy,0,0)).xy;}
 float4 main(float2 u:TEXCOORD0):COLOR0{
  float4 w0,w1,b0,b1;float2 e;
  e=m(u,0,0);w0.x=e.x;b0.x=e.y;e=m(u,-.5,0);w0.y=e.x;b0.y=e.y;e=m(u,.5,0);w0.z=e.x;b0.z=e.y;e=m(u,0,-.5);w0.w=e.x;b0.w=e.y;
  e=m(u,0,.5);w1.x=e.x;b1.x=e.y;e=m(u,-.5,-.5);w1.y=e.x;b1.y=e.y;e=m(u,.5,-.5);w1.z=e.x;b1.z=e.y;e=m(u,-.5,.5);w1.w=e.x;b1.w=e.y;e=m(u,.5,.5);float w2=e.x,b2=e.y;
  float4 lo4=min(w0,w1),hi4=max(w0,w1);float lo=min(min(min(lo4.x,lo4.y),min(lo4.z,lo4.w)),w2),hi=max(max(max(hi4.x,hi4.y),max(hi4.z,hi4.w)),w2);
  lo4=min(b0,b1);hi4=max(b0,b1);float bl=min(min(min(lo4.x,lo4.y),min(lo4.z,lo4.w)),b2),bh=max(max(max(hi4.x,hi4.y),max(hi4.z,hi4.w)),b2);
  float4 mid=tex2Dlod(S,float4(u,0,0));
  [branch]if(hi>0&&(hi-lo>.02*hi||bh-bl>.03)){
   float4 n0=.25,n1=.25,s0=0,s1=0,back=0;float n2=.25,s2=0,z0=tex2Dlod(Z,float4(u,0,0)).r;int i;
   // the nine pixels: colour, distance in the picture, tree or not, brightness of the tree there. First how much each sample finds, then the colours.
   #define SEEN(x,y) float2 at=u+float2(x,y)*px.xy,q=m(u,x,y);float z=tex2Dlod(Z,float4(at,0,0)).r;float t=q.x>0&&abs(q.x-z)<.02*q.x+.05?1:0;
   #define PIXEL float y=floor(i*.3334),x=i-3*y-1;y-=1;SEEN(x,y)\
    float4 e0=saturate(1-abs(w0-q.x)/(.03*w0+.12)),e1=saturate(1-abs(w1-q.x)/(.03*w1+.12));float e2=saturate(1-abs(w2-q.x)/(.03*w2+.12));\
    e0*=e0*t/((.02+4*(b0-q.y)*(b0-q.y))*(1+4*((X0-x)*(X0-x)+(Y0-y)*(Y0-y))));e1*=e1*t/((.02+4*(b1-q.y)*(b1-q.y))*(1+4*((X1-x)*(X1-x)+(Y1-y)*(Y1-y))));e2*=e2*t/((.02+4*(b2-q.y)*(b2-q.y))*(1+4*((.5-x)*(.5-x)+(.5-y)*(.5-y))));
   [loop]for(i=0;i<9;i++){PIXEL n0+=e0;n1+=e1;n2+=e2;float f=max(z,z0)*1.02+.05;s0+=(abs(X0*2-x)+abs(Y0*2-y)<.5)*(w0<f)*(w0>0);s1+=(abs(X1*2-x)+abs(Y1*2-y)<.5)*(w1<f)*(w1>0);s2+=x+y>1.5?(w2<f)*(w2>0):0;}
   s0*=float4(.25,.125,.125,.125);s1*=float4(.125,.0625,.0625,.0625);s2*=.0625;float left=1-dot(s0,1)-dot(s1,1)-s2;n0=s0/n0;n1=s1/n1;n2=s2/n2;
   float3 o=0;
   [loop]for(i=0;i<9;i++){PIXEL float3 c=tex2Dlod(S,float4(at,0,0)).rgb;o+=c*(dot(n0,e0)+dot(n1,e1)+n2*e2);float r=x*x+y*y;back+=float4(c,1)*((1-t)*(z>lo*.98?1:0)*(r<.5?1000:r<1.5?1:.45));}
   // Twigs the picture missed altogether: the light of the same tree a little further off, so in its fog, shade and lamplight; nothing there: what lies behind.
   float3 rest=back.w>0?back.rgb/back.w:mid.rgb;float lone=.25*(dot(n0,1)+dot(n1,1)+n2);
   [branch]if(lone>.015){float wm=.25*(dot(n0,w0)+dot(n1,w1)+n2*w2)/lone,bm=.25*(dot(n0,b0)+dot(n1,b1)+n2*b2)/lone;float4 far_=0;
    [loop]for(i=0;i<8;i++){float a=i*.7854,x=floor(cos(a)*3+.5),y=floor(sin(a)*3+.5);SEEN(x,y) far_+=float4(tex2Dlod(S,float4(at,0,0)).rgb,1)*(t*saturate(1.5-abs(wm-q.x)/(.03*wm+.3))/(.02+4*(bm-q.y)*(bm-q.y)));}
    o+=lone*(far_.rgb+rest*.05)/(far_.w+.05);}
   o+=left*rest;
   mid.rgb=o;}
  return mid;})"};
 for(int i=0;i<4;i++){ID3DBlob *b=nullptr,*e=nullptr;const bool px=i&1;const std::string all=src[i];if(FAILED(cc(all.c_str(),all.size(),"smooth",nullptr,nullptr,"main",px?"ps_3_0":"vs_3_0",0,0,&b,&e)))Log("smooth trees shader %d: %s",i,e?(const char*)e->GetBufferPointer():"?");if(e)e->Release();if(!b)continue;
  if(px)d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),i==1?&pm:&pr);else d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),i==0?&vm:&vq);b->Release();}
 FreeLibrary(lib);D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,0},{0,24,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,28,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},{1,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},{1,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,2},{1,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,3},D3DDECL_END()};d->CreateVertexDeclaration(el,&decl);
 return pr&&pm&&vm&&vq&&decl;
}
#include "HedgeNight.h"
static bool targets(IDirect3DDevice9* d,D3DFORMAT fmt,UINT w,UINT h){
 if(W==w&&H==h)return mask&&scene&&zAt;W=w;H=h;auto* r=Raw::of(d);
 if(FAILED(r->CreateTexture(w*2,h*2,1,D3DUSAGE_RENDERTARGET,D3DFMT_G16R16F,D3DPOOL_DEFAULT,&mask,nullptr))||FAILED(r->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,fmt,D3DPOOL_DEFAULT,&scene,nullptr))||FAILED(r->CreateDepthStencilSurface(w*2,h*2,D3DFMT_D24X8,D3DMULTISAMPLE_NONE,0,TRUE,&zAt,nullptr))){Log("smooth trees: no room for the pictures");return false;}
 mask->GetSurfaceLevel(0,&maskAt);scene->GetSurfaceLevel(0,&sceneAt);Log("smooth trees: %ux%u",w*2,h*2);return true;
}
// depth = view distance of the finished picture, one float per pixel. Leaves shaders, stream 0 and 1, textures 0 1 5 and the common states changed.
// The part of the picture that holds trees at all, as clip coordinates left, bottom, right, top: outside it nothing has to be looked at or filled.
static bool where(float* r){
 r[0]=r[1]=1;r[2]=r[3]=-1;
 for(int i=0;i<used;i++)for(size_t k=0;k+12<=groups[i].at.size();k+=12){const float* a=&groups[i].at[k];const float g=std::max(1.f,sqrtf(a[2]*a[2]+a[6]*a[6]+a[10]*a[10])),wide=16*g;
  for(int c=0;c<8;c++){const float x=a[3]+(c&1?wide:-wide),y=a[7]+(c&2?wide:-wide),z=a[11]+(c&4?40*g:-3),w=x*vp[3]+y*vp[7]+z*vp[11]+vp[15];if(w<.3f)return false;
   const float X=(x*vp[0]+y*vp[4]+z*vp[8]+vp[12])/w,Y=(x*vp[1]+y*vp[5]+z*vp[9]+vp[13])/w;r[0]=std::min(r[0],X);r[1]=std::min(r[1],Y);r[2]=std::max(r[2],X);r[3]=std::max(r[3],Y);}}
 for(int i=0;i<4;i++)r[i]=std::max(-1.f,std::min(1.f,r[i]));return true;
}
// The rows of all noted trees for the instanced draws.
static bool rows(IDirect3DDevice9* d){
 size_t floats=0;for(int i=0;i<used;i++)floats+=groups[i].at.size();
 if(instHas<floats*4){if(inst)inst->Release();inst=nullptr;instHas=UINT(floats*4*2);if(FAILED(Raw::of(d)->CreateVertexBuffer(instHas,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&inst,nullptr)))instHas=0;}
 void* p=nullptr;if(!inst||!floats||FAILED(inst->Lock(0,UINT(floats*4),&p,D3DLOCK_DISCARD)))return false;
 char* to=(char*)p;for(int i=0;i<used;i++){memcpy(to,groups[i].at.data(),groups[i].at.size()*4);to+=groups[i].at.size()*4;}inst->Unlock();return true;
}
// The painted snow of the hedge at the rink in the light of the night. True = states were changed.
static bool hedge(IDirect3DDevice9* d,IDirect3DTexture9* distance,float night){
 if(!used||!distance||T_hedgenight<.5f||night<=.01f||IsRemix())return false;
 bool any=false;for(int i=0;i<used&&!any;i++)any=HedgeNight::rink(groups[i]);if(!any||!program(d))return false;
 D3DSURFACE_DESC sd={};if(FAILED(distance->GetLevelDesc(0,&sd))||!rows(d))return false;
 HedgeNight::draw(d,distance,night,sd.Width,sd.Height);return true;
}
static bool raster(IDirect3DDevice9* d,IDirect3DTexture9* distance,float night){
 if(!used||!distance)return false;const double t0=nowMs();bool ok=false;
 IDirect3DSurface9 *rt=nullptr,*ds=nullptr;d->GetRenderTarget(0,&rt);d->GetDepthStencilSurface(&ds);D3DSURFACE_DESC sd={};if(rt)rt->GetDesc(&sd);
 if(rt&&program(d)&&targets(d,sd.Format,sd.Width,sd.Height)){
  auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};auto point=[&](int s){d->SetSamplerState(s,D3DSAMP_MINFILTER,1);d->SetSamplerState(s,D3DSAMP_MAGFILTER,1);d->SetSamplerState(s,D3DSAMP_MIPFILTER,0);d->SetSamplerState(s,D3DSAMP_ADDRESSU,3);d->SetSamplerState(s,D3DSAMP_ADDRESSV,3);d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);};
  if(rows(d)){
   d->StretchRect(rt,nullptr,sceneAt,nullptr,D3DTEXF_NONE);
   d->SetTexture(1,nullptr);d->SetRenderTarget(0,maskAt);d->SetDepthStencilSurface(zAt);d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0);
   rs(D3DRS_ZENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,TRUE);rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);rs(D3DRS_ALPHABLENDENABLE,FALSE);rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_CULLMODE,D3DCULL_NONE);
   d->SetVertexDeclaration(decl);d->SetVertexShader(vm);d->SetPixelShader(pm);d->SetVertexShaderConstantF(0,vp,4);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);d->SetSamplerState(0,D3DSAMP_MINFILTER,2);d->SetSamplerState(0,D3DSAMP_MAGFILTER,2);d->SetSamplerState(0,D3DSAMP_MIPFILTER,2);
   float has=-99;DWORD min_=2,many=1;d->SetSamplerState(0,D3DSAMP_MAXANISOTROPY,1);
   UINT from=0;shown=0;draws=0;for(int i=0;i<used;i++){auto& g=groups[i];const UINT n=UINT(g.at.size()/12);if(!n)continue;const float mode[]={g.leaf?1.f:0.f,g.part==9?.34f:.5f,0,0};d->SetPixelShaderConstantF(0,mode,1);d->SetTexture(0,g.tex);
    if(g.bias!=has){has=g.bias;const float b=has+1;d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,*(const DWORD*)&b);}          // twice the size would pick the finer level: one more, and it is the one of the picture
    if(g.min_!=min_)d->SetSamplerState(0,D3DSAMP_MINFILTER,min_=g.min_);if(g.many!=many)d->SetSamplerState(0,D3DSAMP_MAXANISOTROPY,many=g.many);

    d->SetStreamSource(0,g.vb,g.off,g.stride);d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|n);d->SetStreamSource(1,inst,from,48);d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);d->SetIndices(g.ib);
    DIP_og(d,D3DPT_TRIANGLELIST,g.base,g.mi,g.nv,g.si,g.pc);from+=n*48;shown+=n;draws++;}
   d->SetStreamSourceFreq(0,1);d->SetStreamSourceFreq(1,1);d->SetStreamSource(1,nullptr,0,0);const float zero=0;d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,*(const DWORD*)&zero);
   d->SetRenderTarget(0,rt);d->SetDepthStencilSurface(nullptr);rs(D3DRS_ZENABLE,FALSE);rs(D3DRS_ZWRITEENABLE,FALSE);
   d->SetFVF(D3DFVF_XYZW);d->SetVertexShader(vq);d->SetPixelShader(pr);const float half[]={.5f/W,.5f/H,0,0},px[]={1.f/W,1.f/H,0,0};d->SetVertexShaderConstantF(0,half,1);d->SetPixelShaderConstantF(0,px,1);
   d->SetTexture(0,scene);d->SetTexture(1,mask);d->SetTexture(5,distance);point(0);point(1);point(5);
   RECT old={},part={0,0,LONG(W),LONG(H)};d->GetScissorRect(&old);float at[4];if(T_sclip>.5f&&where(at))part={std::max(0L,LONG((at[0]*.5f+.5f)*W)-3),std::max(0L,LONG((.5f-at[3]*.5f)*H)-3),std::min(LONG(W),LONG((at[2]*.5f+.5f)*W)+4),std::min(LONG(H),LONG((.5f-at[1]*.5f)*H)+4)};
   filled+=double(std::max(0L,part.right-part.left))*std::max(0L,part.bottom-part.top)/(double(W)*H);
   static const float q[16]={-1,-1,.5f,1,1,-1,.5f,1,-1,1,.5f,1,1,1,.5f,1};if(part.right>part.left&&part.bottom>part.top){d->SetScissorRect(&part);rs(D3DRS_SCISSORTESTENABLE,TRUE);d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,16);rs(D3DRS_SCISSORTESTENABLE,FALSE);d->SetScissorRect(&old);}
   d->SetTexture(1,nullptr);d->SetTexture(0,nullptr);rs(D3DRS_ZENABLE,TRUE);ok=true;}
  d->SetRenderTarget(0,rt);d->SetDepthStencilSurface(ds);}
 if(rt)rt->Release();if(ds)ds->Release();spent+=nowMs()-t0;frames++;return ok;
}
static void report(){if(frames)Log("smooth trees: %d trees in %d draws, %.3f ms, %.0f %% of the picture looked at",shown,draws,spent/frames,100*filled/frames);spent=filled=0;frames=0;}
}
