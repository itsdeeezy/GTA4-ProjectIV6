// The minimap's buildings turned by the card (FusionFix only, tune word citycard; 0 = worked out on the processor as before, which RTX always does).
// The old way goes through every face round the player in every frame: .13 to .18 ms in the street, near 2 ms high in the air (lab). Here each chunk's faces
// lie in a buffer in world coordinates, and the shader does the sums of Cam, Scr3 and the two tones. The buffers are filled ahead, a slice a frame, for
// chunks 60 m beyond the view; as long as one that is in view is not ready, the old way draws the whole city. Included before Render.
namespace CityCard{
struct Face{float x,y,h,ax,ay;BYTE n[4];short part[2];D3DCOLOR poi;};      // ax, ay: the face's first corner, by which it is turned to the eye
struct Line{float x,y,h,X,Y,H;BYTE at[4];short part[2];};      // both ends in every corner; at: which end, which side
static_assert(sizeof(Face)==32&&sizeof(Line)==32,"as in the declarations");
struct Chunk{uint32_t rec=0,corners=0,faces=0,lines=0,nf=0,nl=0,maxF=0,maxL=0;int step=0;DWORD seen=0;IDirect3DVertexBuffer9 *f=nullptr,*l=nullptr;std::vector<int> roof;};
static std::vector<std::unique_ptr<Chunk>> held;static std::vector<Chunk*> of,view;static IDirect3DVertexShader9 *vsFace=nullptr,*vsLine=nullptr;static IDirect3DPixelShader9* ps=nullptr;
static IDirect3DVertexDeclaration9 *dFace=nullptr,*dLine=nullptr;static IDirect3DDevice9* dev=nullptr;static bool bad=false;static size_t bytes=0;static float K[22][4];static bool lines=false;
#define CITY_PLACE R"(
float4 eye:register(c0);float4 scale:register(c1);float4 mid:register(c2);float4 rt:register(c3);float4 dots:register(c4);float4 look:register(c5);
float4 roof:register(c6);float4 wall:register(c7);float4 entry:register(c8);float4 entryWall:register(c9);float4 edge:register(c10);float4 poi:register(c11);float4 wanted:register(c12);float4 ink:register(c13);float4 parts[8]:register(c14);
struct Out{float4 p:POSITION;float4 c:TEXCOORD0;};
float3 place(float3 p){                                            // Cam, the lift and Scr3: dot x, dot y, w
 float2 d=p.xy-eye.xy;float u=scale.x*(d.x*eye.z+d.y*eye.w),g=scale.x*(d.y*eye.z-d.x*eye.w);float h=max(0,p.z)*dots.z,L=h/(1+h/dots.w);
 float w=max(scale.z+scale.y*g-scale.y*L*mid.z,.05);return float3(mid.x+u/w,mid.y-(g-scale.w)/w-L/w,w);}
float2 target(float2 s){return s*rt.x+rt.yz;}
float4 clip(float2 t,float z,float w){return float4((t.x*dots.x-1)*w,(1-t.y*dots.y)*w,z*w,w);}
float depth(float w){return rt.w*(1-mid.w/w);}
float2 style(float2 part){float id=part.x+part.y*32768;float2 r=float2(0,1);for(int i=0;i<8;i++)if(abs(parts[i].x-id)<.25)r=parts[i].yz;return part.x<0?float2(0,1):r;}
float3 whole(float3 c){return floor(clamp(c+.5,0,255))/255;}
)"
static const char* VS_FACE=CITY_PLACE R"(
float3 tinted(float3 c){if(poi.w<=.003)return c;float l=max(dot(c,float3(77,150,29))/256,1);return lerp(c,min(255,wanted.rgb*pow(l/156,.8)),poi.w);}
Out main(float3 p:POSITION,float2 a:TEXCOORD0,float4 n4:BLENDINDICES,float2 part:TEXCOORD1,float4 m4:COLOR0){
 Out o;float3 s=place(p);float2 st=style(part);float hidden=st.y<.999;
 float3 n=(n4.xyz-128)/127;if(n.x*(look.x-a.x)+n.y*(look.y-a.y)+n.z*900<0)n=-n;
 float nu=n.x*eye.z+n.y*eye.w,ng=n.y*eye.z-n.x*eye.w,hl=sqrt(nu*nu+ng*ng)+1e-6,lam=max(0,(-.6*nu+.8*ng)/hl);
 float hk=saturate((n.z-.35)/.45),hs=hk*hk*(3-2*hk),lw=saturate((lam-.30)/.40),wT=lw*lw*(3-2*lw)*.92,side=.05+.38*wT;
 float ledge=fmod(n4.w,2),T=ledge>.5?.25:side+(1-side)*hs;float3 c=st.x>.5?lerp(entryWall.rgb,entry.rgb,T):lerp(wall.rgb,roof.rgb,T);
 if(n4.w>1.5&&poi.y>.5){                                        // a landmark in its own colours
  float3 m=floor(m4.rgb*255+.5);float l=dot(m,float3(.30,.59,.11)),sat=max(m.r,max(m.g,m.b))-min(m.r,min(m.g,m.b)),k=saturate((125-l)/60)*saturate(1-sat/45)*.9;m=lerp(m,float3(128,136,172),max(k,0));
  l=dot(m,float3(.30,.59,.11));m=l+(m-l)*1.35;m=float3(106,102,100)+m*.78;m=min(255,m*(.70+.34*T));m=lerp(m,m*float3(.34,.36,.42)+float3(18,22,44),poi.x);c=tinted(m);}
 o.c=float4(whole(c),floor(clamp(look.z*st.y*255+.5,0,255))/255);
 o.p=clip(target(s.xy-0),max(0,min(.999,depth(s.z))-5e-7*(1-abs(n.z))),s.z);if(abs(hidden-poi.z)>.5)o.p=float4(2,2,2,1);      // the other pass draws it
 return o;})";
static const char* VS_LINE=CITY_PLACE R"(
Out main(float3 A:POSITION,float3 B:TEXCOORD0,float4 at:BLENDINDICES,float2 part:TEXCOORD1){
 Out o;float3 a=place(A),b=place(B);float2 p=target(a.xy),q=target(b.xy),d=q-p;float l=length(d);float2 n=float2(-d.y,d.x)/max(l,1e-6)*ink.x;
 float w=at.x>.5?b.z:a.z;float2 t=(at.x>.5?q:p)+(at.y>.5?n:-n);float z=clamp(depth(w)-.00035,0,.999);
 o.c=float4(whole(edge.rgb),floor(clamp(ink.y*style(part).y*255+.5,0,255))/255);o.p=clip(t,z,w);if(l<ink.x*9||min(a.z,b.z)<=.08)o.p=float4(2,2,2,1);return o;})";
static const char* PS=R"(
float4 main(float4 c:TEXCOORD0):COLOR0{return c;})";
static void drop(Chunk& c){for(auto** b:{&c.f,&c.l})if(*b){(*b)->Release();*b=nullptr;}bytes-=size_t(c.maxF)*96+size_t(c.maxL)*192;}
static void lose(){for(auto& c:held)drop(*c);held.clear();of.clear();view.clear();bytes=0;for(IUnknown* u:{(IUnknown*)vsFace,(IUnknown*)vsLine,(IUnknown*)ps,(IUnknown*)dFace,(IUnknown*)dLine})if(u)u->Release();vsFace=vsLine=nullptr;ps=nullptr;dFace=dLine=nullptr;dev=nullptr;}
static bool make(IDirect3DDevice9* d,const std::string& text,const char* profile,IUnknown** to){
 HMODULE m=LoadLibraryA("d3dcompiler_47.dll");pD3DCompile cc=m?Brew::with(m):nullptr;ID3DBlob *c=nullptr,*e=nullptr;
 if(!cc||FAILED(cc(text.c_str(),text.size(),nullptr,nullptr,nullptr,"main",profile,0,0,&c,&e))||!c){Log("radar city on the card: shader: %s",e?(char*)e->GetBufferPointer():"no compiler");if(e)e->Release();return false;}
 const HRESULT hr=profile[0]=='v'?d->CreateVertexShader((DWORD*)c->GetBufferPointer(),(IDirect3DVertexShader9**)to):d->CreatePixelShader((DWORD*)c->GetBufferPointer(),(IDirect3DPixelShader9**)to);c->Release();if(e)e->Release();return SUCCEEDED(hr);}
static bool ready(IDirect3DDevice9* d){
 if(bad)return false;if(dev==d&&vsFace)return true;lose();dev=d;
 static const D3DVERTEXELEMENT9 ef[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},{0,20,D3DDECLTYPE_UBYTE4,0,D3DDECLUSAGE_BLENDINDICES,0},{0,24,D3DDECLTYPE_SHORT2,0,D3DDECLUSAGE_TEXCOORD,1},{0,28,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},D3DDECL_END()};
 static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_TEXCOORD,0},{0,24,D3DDECLTYPE_UBYTE4,0,D3DDECLUSAGE_BLENDINDICES,0},{0,28,D3DDECLTYPE_SHORT2,0,D3DDECLUSAGE_TEXCOORD,1},D3DDECL_END()};
 if(!make(d,VS_FACE,"vs_3_0",(IUnknown**)&vsFace)||!make(d,VS_LINE,"vs_3_0",(IUnknown**)&vsLine)||!make(d,PS,"ps_3_0",(IUnknown**)&ps)||FAILED(d->CreateVertexDeclaration(ef,&dFace))||FAILED(d->CreateVertexDeclaration(el,&dLine))){lose();bad=true;Log("radar city on the card: not possible here, the processor does it");return false;}
 return true;}
static bool kept(const CityRec& r,uint32_t t){const size_t f=size_t(r.t0)+t;const BYTE k=CTC[f];return(k==0||k==6)&&!(radarDetail[f>>3]&(1u<<(f&7)));}
// One slice of the work for a chunk: the ground under its corners, then its faces, then its roof lines. True = finished
static bool work(IDirect3DDevice9* d,Chunk& c,int& units){
 const CityRec& r=CREC[c.rec];const float* V=&CVX[size_t(r.v0)*3];const uint16_t* T=&CTI[size_t(r.t0)*3];float* G=&g_rcGZ[r.v0];uint16_t* TP=&g_rcTP[r.t0];
 if(c.step==0){for(uint32_t t=0;t<r.nt;t++)c.maxF+=kept(r,t);c.maxL=r.ne;c.roof.assign(r.nv,-2);bytes+=size_t(c.maxF)*96+size_t(c.maxL)*192;      // -2: no roof at this corner
  if((c.maxF&&FAILED(Raw::of(d)->CreateVertexBuffer(c.maxF*96,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&c.f,nullptr)))||(c.maxL&&FAILED(Raw::of(d)->CreateVertexBuffer(c.maxL*192,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&c.l,nullptr)))){bad=true;return false;}c.step=1;units-=int(r.nt/40);}
 const bool done=g_rcReady[c.rec]!=0;      // the old way has been here: its ground and parts stand
 if(c.step==1){if(done)c.corners=r.nv;for(;c.corners<r.nv&&units>0;c.corners++,units--)G[c.corners]=TerrZ(V[3*c.corners],V[3*c.corners+1]);if(c.corners<r.nv)return false;c.step=2;}
 if(c.step==2){
  static std::vector<Face> out;out.clear();const bool poi=CPOI.size()==CTC.size()&&CPOC.size()==CTC.size();
  for(;c.faces<r.nt&&units>0;c.faces++){const uint32_t t=c.faces;if(!kept(r,t)){if(!done)TP[t]=0xffff;continue;}units-=2;const uint16_t* q=T+3*t;const float *a=V+size_t(q[0])*3,*b=V+size_t(q[1])*3,*e=V+size_t(q[2])*3;
   if(!done)TP[t]=uint16_t(PartAt((a[0]+b[0]+e[0])*(1.f/3.f),(a[1]+b[1]+e[1])*(1.f/3.f))+1);const int part=int(TP[t])-1;const size_t f=size_t(r.t0)+t;const BYTE k=CTC[f];if(k==6&&part<0)continue;
   const int8_t* N=&CTN[f*3];Face v={0,0,0,a[0],a[1],{BYTE(N[0]+128),BYTE(N[1]+128),BYTE(N[2]+128),0},{short(part<0?-1:part&0x7fff),short(part<0?0:part>>15)},0};
   if(k==6)v.n[3]|=1;if(poi&&CPOI[f]){v.n[3]|=2;v.poi=CPOC[f];}
   for(int j=0;j<3;j++){const float* p=V+size_t(q[j])*3;v.x=p[0];v.y=p[1];v.h=std::max(0.f,p[2]-G[q[j]]);out.push_back(v);if(k==0&&std::abs(int(N[2]))>70&&c.roof[q[j]]==-2)c.roof[q[j]]=part;}}
  if(!out.empty()){void* to=nullptr;if(FAILED(c.f->Lock(c.nf*32,UINT(out.size())*32,&to,0))||!to){bad=true;return false;}memcpy(to,out.data(),out.size()*32);c.f->Unlock();c.nf+=uint32_t(out.size());}
  if(c.faces<r.nt)return false;g_rcReady[c.rec]=1;c.step=3;}
 if(c.step==3){
  static std::vector<Line> out;out.clear();const uint16_t* E=r.ne?CED.data()+size_t(r.e0)*2:nullptr;static const BYTE at[6][2]={{0,0},{0,1},{1,1},{0,0},{1,1},{1,0}};
  for(;c.lines<r.ne&&units>0;c.lines++,units-=2){const uint32_t a=E[2*c.lines],b=E[2*c.lines+1];if(a>=r.nv||b>=r.nv||c.roof[a]==-2||c.roof[b]==-2)continue;const float *p=V+size_t(a)*3,*q=V+size_t(b)*3;if(std::max(p[2]-G[a],q[2]-G[b])<2.2f)continue;
   const int part=c.roof[a];Line v={p[0],p[1],std::max(0.f,p[2]-G[a]),q[0],q[1],std::max(0.f,q[2]-G[b]),{},{short(part<0?-1:part&0x7fff),short(part<0?0:part>>15)}};for(auto& s:at){v.at[0]=s[0];v.at[1]=s[1];out.push_back(v);}}
  if(!out.empty()){void* to=nullptr;if(FAILED(c.l->Lock(c.nl*32,UINT(out.size())*32,&to,0))||!to){bad=true;return false;}memcpy(to,out.data(),out.size()*32);c.l->Unlock();c.nl+=uint32_t(out.size());}
  if(c.lines<r.ne)return false;c.step=4;std::vector<int>().swap(c.roof);}
 return true;}
// nearby: the chunks in and round the view, in their own order. True = everything in view is on the card
static bool prepare(IDirect3DDevice9* d,const std::vector<uint32_t>& nearby,float x0,float y0,float x1,float y1){
 if(!ready(d))return false;if(of.size()!=CREC.size()){for(auto& c:held)drop(*c);held.clear();of.assign(CREC.size(),nullptr);}
 const DWORD now=GetTickCount();int units=1200;bool all=true;view.clear();
 for(int round=0;round<2&&!bad;round++)for(uint32_t i:nearby){const CityRec& r=CREC[i];const bool in=!(r.x1<x0||r.x0>x1||r.y1<y0||r.y0>y1);if(in!=(round==0))continue;      // what is in view first
  Chunk* c=of[i];if(!c){if(bytes>48u<<20||units<=0){all=all&&!in;continue;}held.push_back(std::make_unique<Chunk>());c=of[i]=held.back().get();c->rec=i;}
  c->seen=now;if(c->step<4&&!(units>0&&work(d,*c,units))){all=all&&!in;if(bad)return false;}if(in)view.push_back(c);}
 static DWORD swept=0;if(now-swept>5000){swept=now;for(size_t i=0;i<held.size();)if(now-held[i]->seen>20000){drop(*held[i]);of[held[i]->rec]=nullptr;held[i]=std::move(held.back());held.pop_back();}else i++;}
 return all&&!bad;}
static void begin(IDirect3DDevice9* d){d->SetVertexShader(vsFace);d->SetPixelShader(ps);d->SetVertexDeclaration(dFace);}
static void end(IDirect3DDevice9* d){d->SetVertexShader(nullptr);d->SetPixelShader(nullptr);d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);}
static void faces(IDirect3DDevice9* d,bool hidden){K[11][2]=hidden?1.f:0.f;d->SetVertexShaderConstantF(0,K[0],22);begin(d);for(Chunk* c:view)if(c->nf){d->SetStreamSource(0,c->f,0,32);d->DrawPrimitive(D3DPT_TRIANGLELIST,0,c->nf/3);}end(d);}
static void outlines(IDirect3DDevice9* d){d->SetVertexShaderConstantF(0,K[0],22);begin(d);d->SetVertexShader(vsLine);d->SetVertexDeclaration(dLine);for(Chunk* c:view)if(c->nl){d->SetStreamSource(0,c->l,0,32);d->DrawPrimitive(D3DPT_TRIANGLELIST,0,c->nl/3);}end(d);}
}
