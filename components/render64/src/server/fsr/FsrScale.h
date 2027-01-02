#pragma once
// The presets of FSR below native resolution. The game goes on believing in its full
// size. Every render target of the screen's size has a smaller twin here, and until the
// scene is finished all drawing and reading goes to the twins. FSR then fills the real
// one, and the HUD, the map and the menus are drawn on it at full sharpness.
#include "FsrSubpixel.h"
#include "FsrFade.h"
#include <d3d9.h>
#include <array>
#include <cstdio>
#include <memory>
#include <unordered_map>
#include <vector>
namespace IV6Amd {
struct Scale {
 struct Item {
  IDirect3DTexture9 *full{},*less{};
  IDirect3DSurface9 *fullS{},*lessS{};
  D3DFORMAT format{};
  DWORD usage=0;
  bool depth=false,back=false,low=false; // low = the twin holds the newest picture
 };
 struct Size {UINT reg;float v[4];};
 struct Tracked {
  D3DVIEWPORT9 view{};
  RECT cut{};
  bool z=false,rhw=false;
  IDirect3DBaseTexture9* tex[21]{};
  float bias[16]{};
  std::vector<Size> sizes[2];
 };
 UINT W=0,H=0,w=0,h=0;
 bool on=false;       // FSR works on the scene (also at native size, for the sub-pixel movement)
 bool low=false;      // this part of the frame is the scene
 bool seen=false;     // the last frames had a scene that FSR can use
 bool recording=false,failed=false,scaled0=false;
 unsigned missed=0,phase=0,phases=8,still=0;
 float clearZ=1.f;
 FILE* log{};
 std::unordered_map<void*,std::shared_ptr<Item>> items;      // surface and texture, both lead to the item
 IDirect3DSurface9 *want[4]{},*wantZ{};
 Tracked t;
 D3DVIEWPORT9 sent{};bool sentOk=false;
 struct Block {D3DSTATEBLOCKTYPE type;Tracked t;};
 std::unordered_map<void*,Block> blocks;
 std::unordered_map<void*,bool> rhwDecl;
 std::vector<float> temp;
 std::vector<BYTE> verts;
 unsigned oddities[6]{};

 bool smaller()const{return w<W;}
 Item* find(void* p){if(!p||items.empty())return nullptr;auto i=items.find(p);return i==items.end()?nullptr:i->second.get();}
 void odd(int k,const char* text,unsigned a=0,unsigned b=0){
  if(log&&oddities[k]++<4){fprintf(log,"Scale: %s %u %u\n",text,a,b);fflush(log);}
 }
 static int stage(DWORD s){return s<16?(int)s:s>=D3DDMAPSAMPLER&&s<=D3DVERTEXTEXTURESAMPLER3?16+int(s-D3DDMAPSAMPLER):-1;}

 // ---- what the game makes and gives back
 void start(IDirect3DDevice9* d){           // after CreateDevice and Reset
  clear();
  IDirect3DSurface9* b=nullptr;D3DSURFACE_DESC s{};
  if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&b))||!b)return;
  b->GetDesc(&s);W=w=s.Width;H=h=s.Height;
  auto i=std::make_shared<Item>();i->fullS=b;i->format=s.Format;i->usage=D3DUSAGE_RENDERTARGET;i->back=true;
  items[b]=i;want[0]=b;b->Release();
  IDirect3DSurface9* z=nullptr;
  if(SUCCEEDED(d->GetDepthStencilSurface(&z))&&z){z->GetDesc(&s);surface(z,s.Width,s.Height,s.Format,true);wantZ=z;z->Release();}
 }
 void texture(IDirect3DTexture9* x,UINT tw,UINT th,UINT levels,DWORD usage,D3DFORMAT f){
  if(items.count(x))items.erase(x);
  if(!x||!(usage&(D3DUSAGE_RENDERTARGET|D3DUSAGE_DEPTHSTENCIL))||tw!=W||th!=H)return;
  if(levels!=1&&x->GetLevelCount()!=1){odd(0,"screen-sized target with smaller levels, format",f,x->GetLevelCount());return;}
  IDirect3DSurface9* s=nullptr;
  if(FAILED(x->GetSurfaceLevel(0,&s))||!s)return;
  auto i=std::make_shared<Item>();
  i->full=x;i->fullS=s;i->format=f;i->usage=usage;i->depth=(usage&D3DUSAGE_DEPTHSTENCIL)!=0;
  items[x]=i;items[s]=i;s->Release();
 }
 void surface(IDirect3DSurface9* s,UINT tw,UINT th,D3DFORMAT f,bool depth){
  if(items.count(s))items.erase(s);
  if(!s||tw!=W||th!=H)return;
  auto i=std::make_shared<Item>();
  i->fullS=s;i->format=f;i->depth=depth;i->usage=depth?D3DUSAGE_DEPTHSTENCIL:D3DUSAGE_RENDERTARGET;
  items[s]=i;
 }
 static void drop(Item& i){
  if(i.lessS)i.lessS->Release();
  if(i.less)i.less->Release();
  i.less=nullptr;i.lessS=nullptr;i.low=false;
 }
 void forget(void* p){
  for(auto& x:t.tex)if(x==p)x=nullptr;
  Item* i=find(p);
  if(!i||i->back||(i->full&&i->full!=p))return;
  auto keep=items[p];
  for(auto& x:want)if(x==keep->fullS)x=nullptr;
  if(wantZ==keep->fullS)wantZ=nullptr;
  drop(*keep);items.erase(keep->fullS);if(keep->full)items.erase(keep->full);
 }
 void clear(){
  for(auto& i:items)drop(*i.second);
  items.clear();blocks.clear();
  for(auto& x:want)x=nullptr;
  wantZ=nullptr;t=Tracked{};on=low=seen=scaled0=recording=sentOk=false;missed=0;W=H=w=h=0;
 }

 // ---- which of the two
 bool twin(IDirect3DDevice9* d,Item& i){
  if(i.lessS)return true;
  if(i.full){
   if(FAILED(d->CreateTexture(w,h,1,i.usage,i.format,D3DPOOL_DEFAULT,&i.less,nullptr))||FAILED(i.less->GetSurfaceLevel(0,&i.lessS)))i.lessS=nullptr;
  }else if(i.depth)d->CreateDepthStencilSurface(w,h,i.format,D3DMULTISAMPLE_NONE,0,FALSE,&i.lessS,nullptr);
  else d->CreateRenderTarget(w,h,i.format,D3DMULTISAMPLE_NONE,0,FALSE,&i.lessS,nullptr);
  if(!i.lessS){drop(i);failed=true;odd(1,"no smaller target, format",i.format);}
  return i.lessS!=nullptr;
 }
 void rebind(IDirect3DDevice9* d,Item& i){
  if(!i.full)return;
  for(int s=0;s<21;s++)if(t.tex[s]==i.full)d->SetTexture(s<16?s:D3DDMAPSAMPLER+s-16,i.low?i.less:i.full);
 }
 void flip(IDirect3DDevice9* d,Item& i,bool toLow){
  if(i.low==toLow)return;
  // The screen itself is painted over each time, and depth of two sizes cannot be exchanged.
  if(!i.depth&&!(i.back&&toLow))d->StretchRect(i.low?i.lessS:i.fullS,nullptr,toLow?i.lessS:i.fullS,nullptr,D3DTEXF_LINEAR);
  i.low=toLow;rebind(d,i);
 }
 IDirect3DSurface9* write(IDirect3DDevice9* d,Item& i,bool less){
  less=less&&smaller()&&!failed&&twin(d,i);
  if(!i.depth||less||!seen)flip(d,i,less);          // a depth picture of this scene stays readable behind the HUD
  return less?i.lessS:i.fullS;
 }
 void depth(IDirect3DDevice9* d){
  if(Item* i=find(wantZ))d->SetDepthStencilSurface(write(d,*i,low));
 }
 HRESULT target(IDirect3DDevice9* d,DWORD n,IDirect3DSurface9* s){
  if(n<4)want[n]=s;
  if(!on)return d->SetRenderTarget(n,s);
  Item* i=find(s);
  IDirect3DSurface9* a=i?write(d,*i,low):s;
  HRESULT hr=d->SetRenderTarget(n,a);
  if(n==0&&s){
   scaled0=a!=s;
   D3DSURFACE_DESC q{};if(i){q.Width=W;q.Height=H;}else s->GetDesc(&q);
   t.view={0,0,q.Width,q.Height,0,1};t.cut={0,0,(LONG)q.Width,(LONG)q.Height};sentOk=false;
   if(low&&wantZ&&!scaled0&&i&&smaller())odd(2,"scene target without a twin, format",i->format);
  }
  return hr;
 }
 HRESULT zTarget(IDirect3DDevice9* d,IDirect3DSurface9* s){
  wantZ=s;Item* i=on?find(s):nullptr;
  return d->SetDepthStencilSurface(i?write(d,*i,low):s);
 }
 HRESULT bind(IDirect3DDevice9* d,DWORD s,IDirect3DBaseTexture9* x){
  if(recording)return d->SetTexture(s,x);
  int k=stage(s);if(k>=0)t.tex[k]=x;
  if(on&&x)if(Item* i=find(x))if(i->low&&i->less)x=i->less;
  return d->SetTexture(s,x);
 }

 // ---- where on it
 static LONG at(LONG v,UINT a,UINT b){return b?LONG((LONGLONG(v)*a*2+b)/(2*LONGLONG(b))):v;}
 RECT less(const RECT& r)const{
  RECT o{at(r.left,w,W),at(r.top,h,H),at(r.right,w,W),at(r.bottom,h,H)};
  if(o.right<=o.left&&r.right>r.left)o.right=o.left+1;
  if(o.bottom<=o.top&&r.bottom>r.top)o.bottom=o.top+1;
  return o;
 }
 void view(IDirect3DDevice9* d,bool pass=false){
  D3DVIEWPORT9 v=t.view;
  pass=pass&&scaled0&&smaller()&&!t.z&&!t.rhw&&!v.X&&!v.Y&&v.Width==W&&v.Height==H&&v.MinZ==0&&v.MaxZ==1.f&&Subpixel::ready;
  if(scaled0){RECT r=less({(LONG)v.X,(LONG)v.Y,(LONG)(v.X+v.Width),(LONG)(v.Y+v.Height)});v.X=r.left;v.Y=r.top;v.Width=r.right-r.left;v.Height=r.bottom-r.top;}
  // Only what is tested against the scene's depth moves. Full-screen effects keep their grid.
  if(low&&phase&&t.z&&wantZ&&v.MinZ==0&&v.MaxZ==1.f&&find(want[0]))v.MaxZ=Subpixel::mark(phase);
  else if(pass)v.MaxZ=Subpixel::mark(Subpixel::kGrid);
  if(sentOk&&!memcmp(&v,&sent,sizeof v))return;
  if(SUCCEEDED(d->SetViewport(&v))){sent=v;sentOk=true;}
 }
 HRESULT setView(IDirect3DDevice9* d,const D3DVIEWPORT9* v){
  if(!on||recording||!v)return d->SetViewport(v);
  t.view=*v;view(d);return D3D_OK;
 }
 HRESULT setCut(IDirect3DDevice9* d,const RECT* r){
  if(!on||recording||!r)return d->SetScissorRect(r);
  t.cut=*r;RECT q=scaled0?less(*r):*r;return d->SetScissorRect(&q);
 }
 void state(D3DRENDERSTATETYPE s,DWORD v){if(s==D3DRS_ZENABLE&&!recording)t.z=v!=0;}
 // Streets and walls seen at a flat angle: every texture with smaller versions of itself is read along the slope, as finely as the player asked for.
 // Nothing is taken from what the game asks for itself. Pictures without smaller versions (shadow maps, the passes at the end) stay as they are.
 struct Look{DWORD min=D3DTEXF_POINT,mip=D3DTEXF_NONE,most=1;} looks[16];int fine=0;
 HRESULT look(IDirect3DDevice9* d,DWORD s){
  const Look& l=looks[s];const bool more=fine>0&&l.mip!=D3DTEXF_NONE&&(l.min==D3DTEXF_LINEAR||l.min==D3DTEXF_ANISOTROPIC);
  d->SetSamplerState(s,D3DSAMP_MAXANISOTROPY,more?std::max<DWORD>(l.most,1u<<fine):l.most);return d->SetSamplerState(s,D3DSAMP_MINFILTER,more?DWORD(D3DTEXF_ANISOTROPIC):l.min);}
 // A saved set of states was put back behind our back: what it says counts, read through our own addition.
 void reread(IDirect3DDevice9* d){
  for(DWORD s=0;s<16;s++){DWORD a=0,m=0,n=1;d->GetSamplerState(s,D3DSAMP_MINFILTER,&a);d->GetSamplerState(s,D3DSAMP_MIPFILTER,&m);d->GetSamplerState(s,D3DSAMP_MAXANISOTROPY,&n);
   Look& l=looks[s];const bool ours=fine>0&&a==D3DTEXF_ANISOTROPIC&&n==std::max<DWORD>(l.most,1u<<fine);l.mip=m;
   if(!ours){l.min=a;l.most=n;}else if(l.min!=D3DTEXF_LINEAR&&l.min!=D3DTEXF_ANISOTROPIC){l.min=D3DTEXF_LINEAR;l.most=1;}
   if(ours?m==D3DTEXF_NONE:fine>0)look(d,s);}}
 void unfiltered(){for(Look& l:looks)l={};fine=0;}      // a new device, or one that was reset
 void filtering(IDirect3DDevice9* d,int level){if(level==fine)return;fine=level;for(DWORD s=0;s<16;s++)look(d,s);}
 HRESULT sampler(IDirect3DDevice9* d,DWORD s,D3DSAMPLERSTATETYPE k,DWORD v){
  if(s<16&&!recording&&(k==D3DSAMP_MINFILTER||k==D3DSAMP_MIPFILTER||k==D3DSAMP_MAXANISOTROPY)){
   Look& l=looks[s];(k==D3DSAMP_MINFILTER?l.min:k==D3DSAMP_MIPFILTER?l.mip:l.most)=v;
   if(k==D3DSAMP_MIPFILTER)d->SetSamplerState(s,k,v);return look(d,s);}
  if(k==D3DSAMP_MIPMAPLODBIAS&&s<16&&!recording){
   memcpy(&t.bias[s],&v,4);
   if(on&&low){float b=t.bias[s]+sharper();memcpy(&v,&b,4);}
  }
  return d->SetSamplerState(s,k,v);
 }
 // Textures as detailed as the finished picture, not as the small one. At full size too: many pictures a part of a pixel apart carry more than one of them.
 float sharper()const{return smaller()||phase?std::log2(float(w)/W)-.5f:0.f;}
 HRESULT wipe(IDirect3DDevice9* d,DWORD n,const D3DRECT* r,DWORD f,D3DCOLOR c,float z,DWORD st){
  if(on&&low&&(f&D3DCLEAR_ZBUFFER)&&find(wantZ))clearZ=z;
  if(!on||!scaled0||!n||!r)return d->Clear(n,r,f,c,z,st);
  std::vector<D3DRECT> q(n);
  for(DWORD k=0;k<n;k++){RECT a=less({r[k].x1,r[k].y1,r[k].x2,r[k].y2});q[k]={a.left,a.top,a.right,a.bottom};}
  return d->Clear(n,q.data(),f,c,z,st);
 }
 HRESULT stretch(IDirect3DDevice9* d,IDirect3DSurface9* a,const RECT* ra,IDirect3DSurface9* b,const RECT* rb,D3DTEXTUREFILTERTYPE f){
  Item *i=on?find(a):nullptr,*j=on?find(b):nullptr;
  if(!i&&!j)return d->StretchRect(a,ra,b,rb,f);
  RECT qa,qb;
  if(j){b=write(d,*j,j->depth?i&&i->low:low);if(b==j->lessS&&rb){qb=less(*rb);rb=&qb;}}
  if(i){a=i->low?i->lessS:i->fullS;if(i->low&&ra){qa=less(*ra);ra=&qa;}}
  if(i&&i->low&&!(j&&j->low)&&!i->depth&&f==D3DTEXF_NONE)f=D3DTEXF_LINEAR;
  if(j&&j->low&&!(i&&i->low)&&!j->depth&&f==D3DTEXF_NONE)f=D3DTEXF_LINEAR;
  return d->StretchRect(a,ra,b,rb,f);
 }
 HRESULT fill(IDirect3DDevice9* d,IDirect3DSurface9* s,const RECT* r,D3DCOLOR c){
  Item* i=on?find(s):nullptr;RECT q;
  if(i){s=write(d,*i,low);if(s==i->lessS&&r){q=less(*r);r=&q;}}
  return d->ColorFill(s,r,c);
 }
 IDirect3DSurface9* whole(IDirect3DDevice9* d,IDirect3DSurface9* s){   // before the picture is fetched or replaced in full size
  Item* i=on?find(s):nullptr;
  if(i&&i->low&&!i->depth)d->StretchRect(i->lessS,nullptr,i->fullS,nullptr,D3DTEXF_LINEAR);
  return s;
 }

 // ---- shaders that are told the size of the screen
 bool sizeIn(const float* v)const{
  auto two=[&](const float* p){return (p[0]==(float)W&&p[1]==(float)H)||(p[0]==1.f/W&&p[1]==1.f/H)||(p[0]==.5f/W&&p[1]==.5f/H);};
  return two(v)||two(v+2);
 }
 void sizeOut(const float* v,float* o)const{
  for(int k=0;k<4;k+=2){
   o[k]=v[k];o[k+1]=v[k+1];
   if(v[k]==(float)W&&v[k+1]==(float)H){o[k]=(float)w;o[k+1]=(float)h;}
   else if(v[k]==1.f/W&&v[k+1]==1.f/H){o[k]=1.f/w;o[k+1]=1.f/h;}
   else if(v[k]==.5f/W&&v[k+1]==.5f/H){o[k]=.5f/w;o[k+1]=.5f/h;}
  }
 }
 const float* constants(int ps,UINT start,const float* v,UINT n){
  if(!on||!smaller()||recording||!v)return v;
  auto& list=t.sizes[ps];
  for(size_t k=0;k<list.size();)if(list[k].reg>=start&&list[k].reg<start+n){list[k]=list.back();list.pop_back();}else ++k;
  const float a=(float)W,b=1.f/W,c=.5f/W;
  bool copied=false;
  for(UINT k=0;k<n;k++){
   const float* p=v+4*k;
   if(p[0]!=a&&p[0]!=b&&p[0]!=c&&p[2]!=a&&p[2]!=b&&p[2]!=c)continue;
   if(!sizeIn(p)){
    if(low&&log&&oddities[5]++<24)fprintf(log,"Scale: one-sided size %cs c%u %.7g %.7g %.7g %.7g\n",ps?'p':'v',start+k,p[0],p[1],p[2],p[3]);
    continue;
   }
   Size s;s.reg=start+k;memcpy(s.v,p,16);list.push_back(s);
   if(!low)continue;
   if(!copied){temp.assign(v,v+4*n);copied=true;}
   sizeOut(p,&temp[4*k]);
  }
  return copied?temp.data():v;
 }
 void sendSizes(IDirect3DDevice9* d){
  for(int ps=0;ps<2;ps++)for(auto& s:t.sizes[ps]){
   float o[4];if(low)sizeOut(s.v,o);else memcpy(o,s.v,16);
   ps?d->SetPixelShaderConstantF(s.reg,o,1):d->SetVertexShaderConstantF(s.reg,o,1);
  }
 }

 // ---- drawing
 void draw(IDirect3DDevice9* d,UINT primitives){
  if(!on)return;
  if(low)view(d,primitives<=2);
  if(scaled0&&t.rhw)odd(3,"screen positions in a vertex buffer");
 }
 void fvf(DWORD f){if(!recording)t.rhw=(f&D3DFVF_POSITION_MASK)==D3DFVF_XYZRHW;}
 void declared(IDirect3DVertexDeclaration9* x){
  D3DVERTEXELEMENT9 e[MAXD3DDECLLENGTH+1]{};UINT n=MAXD3DDECLLENGTH+1;bool r=false;
  if(x&&SUCCEEDED(x->GetDeclaration(e,&n)))for(UINT k=0;k<n&&e[k].Stream!=0xff;k++)r=r||e[k].Usage==D3DDECLUSAGE_POSITIONT;
  rhwDecl[x]=r;
 }
 void declare(IDirect3DVertexDeclaration9* x){if(!recording){auto i=rhwDecl.find(x);t.rhw=i!=rhwDecl.end()&&i->second;}}
 // Points already given in pixels of the screen.
 const void* points(IDirect3DDevice9* d,const void* v,UINT count,UINT stride){
  if(!on)return v;
  if(low)view(d);
  if(!scaled0||!t.rhw||!v||stride<16)return v;
  verts.assign((const BYTE*)v,(const BYTE*)v+size_t(count)*stride);
  for(UINT k=0;k<count;k++){
   float* p=(float*)(verts.data()+size_t(k)*stride);
   p[0]=(p[0]+.5f)*w/W-.5f;p[1]=(p[1]+.5f)*h/H-.5f;
  }
  return verts.data();
 }
 static UINT count(D3DPRIMITIVETYPE p,UINT n){
  switch(p){case D3DPT_POINTLIST:return n;case D3DPT_LINELIST:return 2*n;case D3DPT_LINESTRIP:return n+1;case D3DPT_TRIANGLELIST:return 3*n;default:return n+2;}
 }
 void query(IDirect3DQuery9* q,HRESULT hr,void* data,DWORD size){     // visible pixels, counted as on the full screen
  if(on&&smaller()&&hr==S_OK&&data&&size>=4&&q->GetType()==D3DQUERYTYPE_OCCLUSION){
   double v=double(*(DWORD*)data)*W/w*H/h;*(DWORD*)data=v>4294967040.?4294967040u:(DWORD)v;
  }
 }

 // ---- saved states
 void keep(IDirect3DStateBlock9* b,D3DSTATEBLOCKTYPE type){if(b)blocks[b]={type,t};}
 void kept(IDirect3DStateBlock9* b){auto i=blocks.find(b);if(i!=blocks.end())i->second.t=t;}
 void lost(IDirect3DStateBlock9* b){blocks.erase(b);}
 void applied(IDirect3DDevice9* d,IDirect3DStateBlock9* b){
  auto i=blocks.find(b);
  if(i!=blocks.end()&&i->second.type==D3DSBT_ALL){
   t=i->second.t;
   if(on)settle(d);
  }else if(i!=blocks.end()){
   Tracked& s=i->second.t;
   if(i->second.type==D3DSBT_PIXELSTATE){t.z=s.z;t.sizes[1]=s.sizes[1];memcpy(t.bias,s.bias,sizeof t.bias);}
   if(i->second.type==D3DSBT_VERTEXSTATE){t.rhw=s.rhw;t.sizes[0]=s.sizes[0];}
   if(on)settle(d);
  }else{
   DWORD v=0;if(SUCCEEDED(d->GetRenderState(D3DRS_ZENABLE,&v)))t.z=v!=0;
   sentOk=false;if(on)view(d);
  }
 }
 void settle(IDirect3DDevice9* d){
  sentOk=false;view(d);const RECT c=t.cut;setCut(d,&c);
  for(auto& x:t.tex)if(x)if(Item* i=find(x))rebind(d,*i);
  if(smaller())sendSizes(d);
  biases(d);
 }
 void biases(IDirect3DDevice9* d){
  for(DWORD s=0;s<16;s++){float b=t.bias[s]+(low?sharper():0.f);DWORD v;memcpy(&v,&b,4);d->SetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,v);}
 }

 // ---- the parts of a frame
 void part(IDirect3DDevice9* d,bool scene){
  if(low==scene)return;
  low=scene;
  const D3DVIEWPORT9 v=t.view;const RECT c=t.cut;
  for(DWORD n=0;n<4;n++)if(find(want[n]))target(d,n,want[n]);
  depth(d);
  t.view=v;t.cut=c;settle(d);
 }
 bool centred=false;
 bool begin(IDirect3DDevice9* d,unsigned sw,unsigned sh,FILE* out){
  end(d);
  log=out;failed=false;
  if(!W||sw>W||sh>H)return false;
  w=sw;h=sh;
  char edgeFlag[2]{};
  const bool center=!(GetEnvironmentVariableA("IV6_EDGE_CENTER",edgeFlag,2)==1&&edgeFlag[0]=='0');
  centred=smaller()&&center;SceneOrigin::begin(w,h,centred);Subpixel::place(0,centred);
  phases=unsigned(std::ceil(8.f*(float(W)/w)*(float(W)/w)));
  // From here on everything is followed. What was set before is asked for once.
  d->GetViewport(&t.view);d->GetScissorRect(&t.cut);
  DWORD v=0;d->GetRenderState(D3DRS_ZENABLE,&v);t.z=v!=0;
  for(DWORD s=0;s<16;s++){v=0;d->GetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,&v);memcpy(&t.bias[s],&v,4);}
  Subpixel::gridX=-.5f*(1-float(w)/W);Subpixel::gridY=-.5f*(1-float(h)/H);
  on=true;low=false;seen=false;missed=0;sentOk=false;scaled0=false;
  t.sizes[0].clear();t.sizes[1].clear();
  if(smaller()){
   std::vector<float> c(1024);
   if(SUCCEEDED(d->GetVertexShaderConstantF(0,c.data(),256)))constants(0,0,c.data(),256);
   if(SUCCEEDED(d->GetPixelShaderConstantF(0,c.data(),224)))constants(1,0,c.data(),224);
  }
  for(auto& b:blocks)b.second.t.sizes[0].clear(),b.second.t.sizes[1].clear();
  return true;
 }
 void end(IDirect3DDevice9* d){
  if(!on)return;
  part(d,false);seen=false;
  for(auto& i:items)flip(d,*i.second,false);
  for(auto& i:items)drop(*i.second);
  on=false;phase=0;Subpixel::place(0,false);fade.tick(false);w=W;h=H;
 }
 // The scene is complete. Gives the picture FSR starts from and the one it has to fill.
 bool scene(IDirect3DDevice9* d,Item*& item){
  item=find(want[0]);
  missed=0;seen=true;
  return item&&low;
 }
 void hud(IDirect3DDevice9* d){
  Item* i=find(want[0]);
  if(i){i->low=false;rebind(d,*i);}        // filled by FSR
  part(d,false);
  if(i&&find(wantZ)&&smaller()){
   D3DVIEWPORT9 f{0,0,W,H,0,1};d->SetViewport(&f);sentOk=false;
   const D3DFORMAT z=find(wantZ)->format;
   d->Clear(0,nullptr,D3DCLEAR_ZBUFFER|(z==D3DFMT_D16||z==D3DFMT_D24X8||z==D3DFMT_D32?0:D3DCLEAR_STENCIL),0,clearZ,0);
   view(d);
  }
 }
 // Before the picture is shown. A frame whose scene never came is shown stretched.
 void finish(IDirect3DDevice9* d){
  if(!on||!low)return;
  ++missed;
  part(d,false);
 }
 void next(IDirect3DDevice9* d){
  if(!on)return;
  SceneOrigin::report(log);
  if(failed){end(d);return;}
  if(!seen&&!missed)return;
  if(missed>2){seen=false;missed=0;phase=0;Subpixel::place(0,centred);fade.tick(false);return;}
  if(!seen)return;
  phase=Subpixel::ready?phase%phases+1:0;Subpixel::place(phase,centred);
  fade.tick(phase!=0);
  part(d,true);
 }
};
}
