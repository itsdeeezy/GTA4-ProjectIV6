#pragma once
// The Direct3D 12 side of the 64-bit renderer. Pictures and one fence are shared with DXVK on the card itself:
// nothing goes through the processor and nobody waits for anybody but the card.
#include "Drift.h"
#include "Card.h"
#include "Scene.h"
#include "Denoise.hpp"
#include "SkyWeather.hpp"
#include "Weather.h"
#include "GatherDXIL.h"
#include "ComposeDXIL.h"
#include "SoftenDXIL.h"
#include "PolishDXIL.h"
#include "WaterDXIL.h"
namespace iv6rt {
struct Options {float sun[4][4]{};      // the hour, as the game gives it to its own light: direction, colour x strength, sky below, sky above
 bool paths=false,light=true,sky=false;int on=0,bounce=1,calm=1;float amount=1,glow=1;};
struct Host : Card {
 UINT hw=0,hh=0;Scene& scene;
 Shared colourIn,distanceIn,finished,kind[3],seaIn;IV6Amd::Texture kindOf[3],sea;bool known=false,seaSeen=false;ComPtr<ID3D12Resource> reach;ComPtr<ID3D12PipelineState> water;
 ComPtr<ID3D12Resource> seaPast[2];UINT seaTurn=0;bool hadSea=false;ComPtr<ID3D12Resource> share,glow,normal,motion,axis,soft,clean[2],shine,meter,consts[FLIGHT],lights[FLIGHT],clock;unsigned char *constAt[FLIGHT]{},*lightAt[FLIGHT]{};
 ComPtr<ID3D12RootSignature> root;ComPtr<ID3D12PipelineState> gather,compose,soften,polish;ComPtr<ID3D12DescriptorHeap> heap;UINT step=0;ComPtr<ID3D12QueryHeap> times;
 Denoise calmA,calmB,calmC;Sky sky;Weather weather;bool skyGood=false;double skyTime=0;ComPtr<ID3D12Resource> air,airUp[FLIGHT],none;unsigned char* airAt[FLIGHT]{};DWORD(*game)()=nullptr;
 IV6Amd::Texture source,far_,back;
 uint64_t frames=0;double ms[3]{};UINT msN=0;FrameInfo last;float lastCorner[2]{};
 explicit Host(Scene& s):scene(s){} bool winter=false;

 bool init(IDirect3DDevice9* dev,UINT W,UINT H,FILE* f){
  log=f;w=W;h=H;hw=(W+1)/2;hh=(H+1)/2;if(!open(dev))return false;
  if(!bridge(colourIn,DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM)||!bridge(kind[0],DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM)||!bridge(kind[1],DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM)||!bridge(kind[2],DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM)||!bridge(distanceIn,DXGI_FORMAT_R32_FLOAT,VK_FORMAT_R32_SFLOAT)||!bridge(seaIn,DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM)||!bridge(finished,DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM))return false;
  const auto UAV=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
  if(!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,share)||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,glow)||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,normal)||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16_FLOAT,UAV,motion)||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,soft)||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,clean[0])||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,clean[1])||!texture(d.Get(),hw,hh,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,shine)||!texture(d.Get(),hw,hh,DXGI_FORMAT_R32_FLOAT,UAV,axis)||!texture(d.Get(),w,h,DXGI_FORMAT_R32_FLOAT,UAV,reach)||!texture(d.Get(),w,h,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,seaPast[0])||!texture(d.Get(),w,h,DXGI_FORMAT_R16G16B16A16_FLOAT,UAV,seaPast[1]))return fail("light pictures");if(!buffer(d.Get(),16,D3D12_HEAP_TYPE_DEFAULT,UAV,true,meter))return fail("light meter");
  if(!calmA.init(d.Get(),hw,hh,log)||!calmB.init(d.Get(),hw,hh,log)||!calmC.init(d.Get(),hw,hh,log))return fail("denoiser");
  for(UINT i=0;i<FLIGHT;i++){if(!buffer(d.Get(),512,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,consts[i])||!buffer(d.Get(),sizeof(Light)*LIGHTS,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,lights[i]))return fail("constants");
   consts[i]->Map(0,nullptr,(void**)&constAt[i]);lights[i]->Map(0,nullptr,(void**)&lightAt[i]);}
  D3D12_DESCRIPTOR_RANGE r[3]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,9,2,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,6,0,0,9},{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,2,14,0,15}};D3D12_ROOT_PARAMETER p[8]{};p[6].ParameterType=p[7].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;p[6].Descriptor.ShaderRegister=12;p[7].Descriptor.ShaderRegister=13;p[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;p[5].Descriptor.ShaderRegister=11;D3D12_STATIC_SAMPLER_DESC ss{};ss.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;ss.AddressU=ss.AddressV=ss.AddressW=D3D12_TEXTURE_ADDRESS_MODE_WRAP;ss.MaxLOD=D3D12_FLOAT32_MAX;ss.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;ss.MaxAnisotropy=1;
  if(!buffer(d.Get(),(sizeof(WeatherPage)+255)&~255ull,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,false,air))return fail("weather");for(UINT i=0;i<FLIGHT;i++){if(!buffer(d.Get(),(sizeof(WeatherPage)+255)&~255ull,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,airUp[i]))return fail("weather");airUp[i]->Map(0,nullptr,(void**)&airAt[i]);}
  p[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;p[4].Descriptor.ShaderRegister=6;
  p[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;p[1].ParameterType=p[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;p[2].Descriptor.ShaderRegister=1;p[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[3].DescriptorTable={3,r};
  D3D12_ROOT_SIGNATURE_DESC rd{8,p,1,&ss};ComPtr<ID3DBlob> b,e;if(FAILED(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&b,&e))||FAILED(d->CreateRootSignature(0,b->GetBufferPointer(),b->GetBufferSize(),IID_PPV_ARGS(&root))))return fail("root");
  D3D12_COMPUTE_PIPELINE_STATE_DESC c{};c.pRootSignature=root.Get();c.CS={GatherDXIL,sizeof GatherDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&gather))))return fail("light program");
  c.CS={ComposeDXIL,sizeof ComposeDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&compose))))return fail("picture program");
  c.CS={SoftenDXIL,sizeof SoftenDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&soften))))return fail("softening program");
  c.CS={PolishDXIL,sizeof PolishDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&polish))))return fail("polishing program");
  c.CS={WaterDXIL,sizeof WaterDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&water))))return fail("water program");
  D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,17*5*FLIGHT,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap))))return fail("heap");step=d->GetDescriptorHandleIncrementSize(hd.Type);
  D3D12_QUERY_HEAP_DESC th{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,4*FLIGHT,0};if(FAILED(d->CreateQueryHeap(&th,IID_PPV_ARGS(&times)))||!buffer(d.Get(),32*FLIGHT,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,false,clock))return fail("clock");
  if(!scene.init(d.Get(),log))return fail("scene");
  for(auto& q:kindOf)if(!q.make(dev,w,h,D3DFMT_A8R8G8B8))return fail("Direct3D 9 pictures");
  if(!sea.make(dev,w,h,D3DFMT_A8R8G8B8))return fail("Direct3D 9 pictures");dev->ColorFill(sea.view.p,nullptr,0);
  if(!source.make(dev,w,h,D3DFMT_A8R8G8B8)||!far_.make(dev,w,h,D3DFMT_R32F)||!back.make(dev,w,h,D3DFMT_A8R8G8B8))return fail("Direct3D 9 pictures");
  if(log){fprintf(log,"rays: ready, %u x %u, light at %u x %u\n",w,h,hw,hh);fflush(log);}return true;
 }
 #ifdef IV6_RAYS_LIVE
 // For the workshop only: new programs while the game runs, from IV6_Logs\\rays\\.
 FILETIME liveAt{};
 void live(){if(frames%30)return;wchar_t p[MAX_PATH];GetModuleFileNameW(nullptr,p,MAX_PATH);for(int i=0;i<2;i++)if(wchar_t* q=wcsrchr(p,L'\\'))*q=0;const std::wstring dir=std::wstring(p)+L"\\IV6_Logs\\rays\\";
  WIN32_FILE_ATTRIBUTE_DATA a{};if(!GetFileAttributesExW((dir+L"go").c_str(),GetFileExInfoStandard,&a)||!CompareFileTime(&a.ftLastWriteTime,&liveAt))return;liveAt=a.ftLastWriteTime;
  auto one=[&](const wchar_t* n,ComPtr<ID3D12PipelineState>& to){FILE* f=nullptr;if(_wfopen_s(&f,(dir+n).c_str(),L"rb"))return;std::vector<char> b(1<<20);b.resize(fread(b.data(),1,b.size(),f));fclose(f);D3D12_COMPUTE_PIPELINE_STATE_DESC c{};c.pRootSignature=root.Get();c.CS={b.data(),b.size()};ComPtr<ID3D12PipelineState> x;const HRESULT r=d->CreateComputePipelineState(&c,IID_PPV_ARGS(&x));if(SUCCEEDED(r)){old.push_back(to);to=x;}fprintf(log,"rays: live %ls %08lx\n",n,r);fflush(log);};
  one(L"gather.dxil",gather);one(L"compose.dxil",compose);one(L"soften.dxil",soften);one(L"polish.dxil",polish);one(L"water.dxil",water);
  auto sky_=[&](const wchar_t* n,UINT i){FILE* f=nullptr;if(!skyGood||_wfopen_s(&f,(dir+n).c_str(),L"rb"))return;std::vector<char> b(2<<20);b.resize(fread(b.data(),1,b.size(),f));fclose(f);const bool ok=sky.swap(i,b.data(),b.size());if(log){fprintf(log,"rays: new sky program %u %s\n",i,ok?"in":"refused");fflush(log);}};
  sky_(L"Clouds.dxil",4);sky_(L"Shadow.dxil",5);sky_(L"Composite.dxil",6);sky_(L"Mist.dxil",9);sky_(L"Dome.dxil",8);}
 std::vector<ComPtr<ID3D12PipelineState>> old;
 #endif
 struct Constants {float viewProj[16],eye[3],nearZ,rayX[3],farZ,rayY[3];UINT count;float front[3];UINT tick;UINT size[2],half[2];float night,amount,bounce,ready,before[16],sun[3],deep,sunC[4],skyLow[4],skyTop[4],sunTint[4],seaK[4];float more[4];};
 static_assert(sizeof(Constants)==336);
 static bool rays(const FrameInfo& f,Constants& c){
  // The columns of the matrix: x and y over distance are two planes, w is the way ahead.
  const float* m=f.viewProj;const double X[3]={m[0],m[4],m[8]},Yy[3]={m[1],m[5],m[9]},W[3]={m[3],m[7],m[11]};
  auto cross=[](const double* a,const double* b,double* o){o[0]=a[1]*b[2]-a[2]*b[1];o[1]=a[2]*b[0]-a[0]*b[2];o[2]=a[0]*b[1]-a[1]*b[0];};double a[3],b[3],e[3];cross(X,Yy,a);cross(Yy,W,b);cross(W,X,e);
  const double det=a[0]*W[0]+a[1]*W[1]+a[2]*W[2];if(!(std::abs(det)>1e-6))return false;for(int i=0;i<3;i++){c.front[i]=float(a[i]/det);c.rayX[i]=float(b[i]/det);c.rayY[i]=float(e[i]/det);}return true;
 }
 // Where sun and moon stand. The height comes from the clock, so that dusk is red when the game turns on its lamps; the side from the game's own light, so that shadows fit.
 static float noonward(float h){const float day=(h-6.f)/(20.2f-6.f);return std::sin(3.14159265f*std::min(1.15f,std::max(-.15f,day)));}
 // What is left of sunlight on its way through the air (red, green, blue): Rayleigh, haze and ozone over the air mass of Kasten and Young 1989. Brightness stays the game's, only the colour moves towards it.
 void sunlight(const WeatherPage& p,Constants& c){
  for(int i=0;i<4;i++)c.sunTint[i]=i<3?1.f:0.f;const float z=std::min(.97f,(p.winter>.5f?.52f:.86f)*noonward(p.hour));if(!(c.sunC[0]+c.sunC[1]+c.sunC[2]>1e-4f))return;
  const float closed=std::min(1.f,std::max(0.f,(p.cover-.45f)/.5f));
  if(z<-.03f){const float full=.5f-.5f*std::cos(6.2831853f*p.moon),k=.8f+1.5f*full*(1-closed);static const float blue[3]={.88f,.97f,1.14f};if(z<-.1f){for(int i=0;i<3;i++)c.sunTint[i]=k*blue[i];c.sunTint[3]=1;}return;}      // the moon: bright when it is full and the sky is open
  const float deg=std::asin(std::max(0.f,z))*57.29578f,mass=std::min(14.f,1/(std::max(0.f,z)+.50572f*std::pow(deg+6.07995f,-1.6364f)));
  static const float tau[3]={.0405f+.076f+.008f,.097f+.100f+.030f,.2436f+.134f+.001f},Y[3]={.2126f,.7152f,.0722f};float t[3],a=0,b=0;
  for(int i=0;i<3;i++){t[i]=std::exp(-tau[i]*mass);a+=t[i]*Y[i];b+=c.sunC[i]*Y[i];}
  float l=0;for(int i=0;i<3;i++){const float game=c.sunC[i]/b,real=t[i]/a;c.sunTint[i]=std::min(1.8f,std::max(.45f,1+(.25f+.35f*std::min(1.f,z/.3f))*(real/std::max(.05f,game)-1)));l+=c.sunC[i]/b*c.sunTint[i]*Y[i];}
  for(int i=0;i<3;i++)c.sunTint[i]/=l;c.sunTint[3]=1;
  // Under closed clouds no red evening sun reaches the street: what light there is, is grey.
  for(int i=0;i<3;i++)c.sunTint[i]=(c.sunTint[i]+(std::min(3.f,b/std::max(c.sunC[i],1e-4f))-c.sunTint[i])*.75f*closed)*(1-.3f*closed);}
 void hour(SkyInputs& in,const WeatherPage& p,const Constants& c){
  auto smooth=[](float a,float b,float v){v=std::min(1.f,std::max(0.f,(v-a)/(b-a)));return v*v*(3-2*v);};
  const float h=p.hour,rise=6.f,set=20.2f,day=(h-rise)/(set-rise),up=std::sin(3.14159265f*std::min(1.15f,std::max(-.15f,day))),east=-std::cos(3.14159265f*std::min(1.f,std::max(0.f,day)));
  in.night=1-smooth(5.4f,6.8f,h)*(1-smooth(19.6f,21.f,h));float x=c.sun[0],y=c.sun[1];const float l=std::sqrt(x*x+y*y);if(l>.15f&&c.sun[2]>-.2f){x/=l;y/=l;}else{x=-east*.9f;y=-.45f;}
  const float top=p.winter>.5f?.52f:.86f,z=std::min(.97f,top*up),s=std::sqrt(1-z*z);
  if(!sunOk){side[0]=x;side[1]=y;sunOk=true;}side[0]+=(x-side[0])*.02f;side[1]+=(y-side[1])*.02f;const float n=std::max(1e-3f,std::sqrt(side[0]*side[0]+side[1]*side[1]));
  in.sunDir[0]=side[0]/n*s;in.sunDir[1]=side[1]/n*s;in.sunDir[2]=h<rise-1.5f||h>set+1.5f?-.35f:z;
  in.moonDir[0]=side[0]/n*.8f;in.moonDir[1]=side[1]/n*.8f;in.moonDir[2]=.6f;
  {const float m_=std::fmod(p.moon+1.f,1.f)*2-1,a=6.2831853f*(.5f+.5f*std::copysign(std::pow(std::max(0.f,std::fabs(m_)*.74f),1.35f),m_)),      // a little longer round its full face, and never quite gone
    k=std::cos(a),r=std::sin(a),hx=-in.moonDir[1]/.8f,hy=in.moonDir[0]/.8f;in.moonSun[0]=in.moonDir[0]*k-hx*r;in.moonSun[1]=in.moonDir[1]*k-hy*r;in.moonSun[2]=in.moonDir[2]*k;if(moonMap())in.lunarMap=moonMap();}
  for(int i=0;i<3;i++)in.ambient[i]=(i==0?.12f:i==1?.16f:.22f)*(1-.8f*in.night);skyTime+=std::min(.1f,last.dtMs*.001f);in.time=float(std::fmod(skyTime,86400.));}
 // The moon as NASA's Lunar Reconnaissance Orbiter measured it (CGI Moon Kit, SVS 4720): colour and height, 1024 x 512.
 const unsigned char* moonMap(){if(!moonAsked){moonAsked=true;wchar_t p[MAX_PATH];GetModuleFileNameW(nullptr,p,MAX_PATH);if(wchar_t* q=wcsrchr(p,L'\\')){wcscpy_s(q+1,MAX_PATH-(q+1-p),L"moon.bin");FILE* f=_wfsopen(p,L"rb",_SH_DENYNO);if(f){moonData.resize(2097152);if(fread(moonData.data(),1,2097152,f)!=2097152)moonData.clear();fclose(f);}}}return moonData.empty()?nullptr:moonData.data();}
 std::vector<unsigned char> moonData;bool moonAsked=false;
 UINT64 spent[6]{};Drift drift;bool driftAsked=false;std::vector<Tree>* trees=nullptr;UINT falling=0;bool seaDrawn=false;float side[2]{};bool sunOk=false;
 // colour: the picture before the HUD, distance: metres along the axis. The result replaces the colour.
 bool work(IDirect3DDevice9* dev,IDirect3DSurface9* colour,IDirect3DBaseTexture9* dist,IDirect3DSurface9* const* surfaces,FrameInfo f,const LightPage* page,const Options& opt){
  #ifdef IV6_RAYS_LIVE
  live();
  #endif
  seaSeen=seaDrawn;seaDrawn=false;
  f.slot=UINT(f.frame=frames)%FLIGHT;const UINT s=f.slot;const bool first=!frames;
  if(FAILED(dev->StretchRect(colour,nullptr,source.view.p,nullptr,D3DTEXF_NONE)))return fail("picture copy");
  IV6Amd::Subpixel::fill(dev,colour,source.view.p);
  {IV6Amd::Ref<IDirect3DSurface9> z;if(FAILED(((IDirect3DTexture9*)dist)->GetSurfaceLevel(0,&z.p))||FAILED(dev->StretchRect(z.p,nullptr,far_.view.p,nullptr,D3DTEXF_NONE)))return fail("distance copy");IV6Amd::Subpixel::fill(dev,z.p,far_.view.p);}
  known=surfaces!=nullptr;for(int i=0;i<3;i++)if((known||first)&&FAILED(dev->StretchRect(known&&surfaces[i]?surfaces[i]:colour,nullptr,kindOf[i].view.p,nullptr,D3DTEXF_NONE)))return fail("surface copy");
  if(known)for(int i=0;i<3;i++)if(surfaces[i])IV6Amd::Subpixel::fill(dev,surfaces[i],kindOf[i].view.p);
  if(first&&FAILED(dev->StretchRect(colour,nullptr,back.view.p,nullptr,D3DTEXF_NONE)))return fail("first copy");
  #ifdef IV6_RAYS_LIVE
  #define LAP(n) {const UINT64 q_=__rdtsc();spent[n]+=q_-lap;lap=q_;}
  UINT64 lap=__rdtsc();
  #else
  #define LAP(n)
  #endif
  rt.adapter->FlushRenderingCommands();LAP(1)auto& g=*gpu;IV6Amd::Surface a,z,o;
  if(!IV6Amd::access(source,a)||!IV6Amd::access(far_,z)||!IV6Amd::access(back,o)||!g.begin())return fail("Vulkan pictures");
  copy(a,colourIn.v);copy(z,distanceIn.v);if(seaSeen){IV6Amd::Surface q;if(!IV6Amd::access(sea,q))return fail("water picture");copy(q,seaIn.v);}if(known)for(int i=0;i<3;i++){IV6Amd::Surface q;if(!IV6Amd::access(kindOf[i],q))return fail("surface picture");copy(q,kind[i].v);}const UINT64 v1=++value;if(!submit(0,v1))return fail("submission");
  if(!ready(s))return false;
  if(!first&&frames>=FLIGHT){UINT64* t=nullptr;D3D12_RANGE q{s*32,s*32+32};if(SUCCEEDED(clock->Map(0,&q,(void**)&t))){t+=s*4;for(int i=0;i<3;i++)ms[i]+=double(t[i+1]-t[i])*1000./hz;msN++;D3D12_RANGE n{};clock->Unmap(0,&n);}}
  if(FAILED(alloc[s]->Reset())||FAILED(cmd->Reset(alloc[s].Get(),nullptr)))return fail("list reset");
  cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,s*4);LAP(2)
  const WeatherPage* wp=weather.read(f.dtMs*.001f,game);const bool heaven=opt.sky&&wp;if(heaven&&!skyGood){skyGood=sky.init(d.Get(),w,h,log);if(!skyGood&&log)fprintf(log,"rays: no sky\n");}
  if(wp){memcpy(airAt[s],wp,sizeof *wp);auto q=turn(air.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);cmd->ResourceBarrier(1,&q);cmd->CopyBufferRegion(air.Get(),0,airUp[s].Get(),0,sizeof *wp);std::swap(q.Transition.StateBefore,q.Transition.StateAfter);cmd->ResourceBarrier(1,&q);}
  const auto tlas=opt.light?scene.build(cmd.Get(),f):0;LAP(0)cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,s*4+1);
  Constants c{};memcpy(c.viewProj,f.viewProj,64);memcpy(c.before,f.prevViewProj,64);memcpy(c.eye,f.eye,12);c.nearZ=f.nearZ;c.farZ=f.farZ;if(!rays(f,c)){cmd->Close();return fail("camera");}
  // Project each history lookup onto its own pixel grid. The independent DLSS/FSR motion stays unjittered.
  const float* nowCorner=IV6Amd::Subpixel::corner;
  const float* prevCorner=first||f.reset||!haze.own?nowCorner:lastCorner;
  {const float sx=2*nowCorner[0]/w,sy=2*nowCorner[1]/h;for(int i=0;i<3;i++)c.front[i]+=c.rayY[i]*sy-c.rayX[i]*sx;
   const auto alignVP=[](float* m,float dx,float dy){for(int i=0;i<4;i++){m[i*4]+=m[i*4+3]*dx;m[i*4+1]-=m[i*4+3]*dy;}};
   alignVP(c.viewProj,sx,sy);alignVP(c.before,2*prevCorner[0]/w,2*prevCorner[1]/h);}
  c.count=page?std::min<UINT>(page->count,LIGHTS):0;if(c.count)memcpy(lightAt[s],page->at,c.count*sizeof(Light));
  {for(const Light& q:scene.signs){if(c.count>=LIGHTS)break;bool has=false;      // the glass of a lamp the game already lights with is no second lamp
    for(LONG i=0;page&&i<page->count&&!has;i++){const float* p=page->at[i].p;const float x=p[0]-q.p[0],y=p[1]-q.p[1],z=p[2]-q.p[2];has=x*x+y*y+z*z<2.6f;}if(!has)memcpy(lightAt[s]+(c.count++)*sizeof(Light),&q,sizeof(Light));}}c.tick=(UINT)frames;c.more[0]=winter?1.f:0.f;c.more[1]=wp?wp->hour:12.f;c.more[2]=c.more[3]=0;c.size[0]=w;c.size[1]=h;c.half[0]=hw;c.half[1]=hh;c.night=wp?wp->night:page?page->night:0;c.amount=opt.amount;c.bounce=opt.bounce?opt.glow:0;c.ready=tlas?(wp&&wp->inside>1.5f?2.f:1.f):0.f;
  {float s[3];const float* S=opt.sun[0];const float k=std::max(0.f,opt.sun[1][3]);for(int i=0;i<3;i++){s[i]=std::max(0.f,opt.sun[1][i])*k;}
   const float l=std::sqrt(S[0]*S[0]+S[1]*S[1]+S[2]*S[2]);c.deep=opt.paths&&opt.bounce?4.f:0.f;for(int i=0;i<3;i++){c.sun[i]=l>.1f?-S[i]/l:0;c.sunC[i]=l>.1f?s[i]:0;c.skyLow[i]=std::max(0.f,opt.sun[2][i]);c.skyTop[i]=std::max(0.f,opt.sun[3][i]);}}
  for(int i=0;i<4;i++)c.sunTint[i]=i<3?1.f:0.f;if(wp)sunlight(*wp,c);
  c.sunC[3]=wp&&wp->winter<.5f?1.f:0.f;c.skyLow[3]=heaven&&skyGood&&sky.lookup()?1.f:0.f;c.skyTop[3]=wp?wp->seaLevel:0;
  if(wp){c.seaK[0]=wp->seaWind[0];c.seaK[1]=wp->seaWind[1];c.seaK[2]=float(std::fmod(skyTime,20000.));c.seaK[3]=std::max(.5f,wp->clarity);}
  memcpy(constAt[s],&c,sizeof c);
  ID3D12DescriptorHeap* hs[]={heap.Get()};cmd->SetDescriptorHeaps(1,hs);cmd->SetComputeRootSignature(root.Get());
  auto table=[&](UINT pass,ID3D12Resource* const* srv,ID3D12Resource* const* uav){ID3D12Resource* const above[1]={skyGood?sky.lookup():nullptr};const UINT at=(s*5+pass)*17;auto q=heap->GetCPUDescriptorHandleForHeapStart();q.ptr+=SIZE_T(at)*step;
   for(int i=0;i<9;i++,q.ptr+=step){ID3D12Resource* const r=i<8?srv[i]:above[0];D3D12_SHADER_RESOURCE_VIEW_DESC n{};n.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;n.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;n.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;n.Texture2D.MipLevels=1;d->CreateShaderResourceView(r,r?nullptr:&n,q);}
   for(int i=0;i<6;i++,q.ptr+=step){D3D12_UNORDERED_ACCESS_VIEW_DESC n{};n.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;n.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;d->CreateUnorderedAccessView(uav[i],nullptr,uav[i]?nullptr:&n,q);}
   for(int i=0;i<2;i++,q.ptr+=step){D3D12_SHADER_RESOURCE_VIEW_DESC n{};n.Format=i?DXGI_FORMAT_BC4_UNORM:DXGI_FORMAT_BC1_UNORM;n.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2DARRAY;n.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;n.Texture2DArray={0,Surface::MIPS,0,i?Surface::HOLES:Surface::MOST,0,0};d->CreateShaderResourceView(i?scene.look.cuts.Get():scene.look.pictures.Get(),&n,q);}
  auto k=heap->GetGPUDescriptorHandleForHeapStart();k.ptr+=UINT64(at)*step;cmd->SetComputeRootDescriptorTable(3,k);};
  cmd->SetComputeRootConstantBufferView(0,consts[s]->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(2,lights[s]->GetGPUVirtualAddress());if(tlas)cmd->SetComputeRootShaderResourceView(1,tlas);cmd->SetComputeRootShaderResourceView(5,air->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(6,scene.look.rows[s]->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(7,scene.look.corners->GetGPUVirtualAddress());cmd->SetComputeRootUnorderedAccessView(4,meter->GetGPUVirtualAddress());
  ID3D12Resource *K[3]={known?kind[0].r.Get():nullptr,known?kind[1].r.Get():nullptr,known?kind[2].r.Get():nullptr},*in[8]={colourIn.r.Get(),distanceIn.r.Get(),nullptr,nullptr,K[0],K[1],K[2],nullptr},*out[6]={share.Get(),glow.Get(),normal.Get(),motion.Get(),axis.Get(),shine.Get()};
  const auto U=D3D12_RESOURCE_STATE_UNORDERED_ACCESS,N=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  if(tlas){cmd->SetPipelineState(gather.Get());table(0,in,out);cmd->Dispatch((hw+7)/8,(hh+7)/8,1);}
  D3D12_RESOURCE_BARRIER b[6];ID3D12Resource* mid[6]={share.Get(),glow.Get(),normal.Get(),motion.Get(),axis.Get(),shine.Get()};for(int i=0;i<6;i++)b[i]=turn(mid[i],U,N);cmd->ResourceBarrier(6,b);
  ID3D12Resource *still=share.Get(),*warm=glow.Get(),*gleam=shine.Get();const bool calm=tlas&&opt.calm;if(calm){
   FrameInfo moved=f;moved.jitterX=-.5f*float(frames&1);moved.jitterY=-.5f*float((frames>>1)&1);      // each picture looks at another one of the four pixels
   ID3D12Resource *si[8]={normal.Get(),axis.Get(),nullptr,warm},*so[6]={soft.Get()};cmd->SetPipelineState(soften.Get());table(2,si,so);cmd->Dispatch((hw+7)/8,(hh+7)/8,1);auto q0=turn(soft.Get(),U,N);cmd->ResourceBarrier(1,&q0);warm=soft.Get();
   if(auto* q=calmA.record(cmd.Get(),moved,still,axis.Get(),normal.Get(),motion.Get()))still=q;if(auto* q=calmB.record(cmd.Get(),moved,warm,axis.Get(),normal.Get(),motion.Get()))warm=q;if(auto* q=calmC.record(cmd.Get(),moved,gleam,axis.Get(),normal.Get(),motion.Get()))gleam=q;
   cmd->SetDescriptorHeaps(1,hs);cmd->SetComputeRootSignature(root.Get());cmd->SetComputeRootConstantBufferView(0,consts[s]->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(1,tlas);cmd->SetComputeRootShaderResourceView(5,air->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(6,scene.look.rows[s]->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(7,scene.look.corners->GetGPUVirtualAddress());cmd->SetComputeRootUnorderedAccessView(4,meter->GetGPUVirtualAddress());cmd->SetComputeRootShaderResourceView(2,lights[s]->GetGPUVirtualAddress());
   ID3D12Resource *pi[8]={normal.Get(),axis.Get(),still,warm},*po[6]={clean[0].Get(),clean[1].Get()};cmd->SetPipelineState(polish.Get());table(4,pi,po);cmd->Dispatch((hw+7)/8,(hh+7)/8,1);D3D12_RESOURCE_BARRIER q1[2]={turn(clean[0].Get(),U,N),turn(clean[1].Get(),U,N)};cmd->ResourceBarrier(2,q1);still=clean[0].Get();warm=clean[1].Get();}
  cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,s*4+2);
  ID3D12Resource *in2[8]={colourIn.r.Get(),distanceIn.r.Get(),still,warm,K[0],K[1],K[2],gleam},*out2[6]={finished.r.Get()};
  cmd->SetPipelineState(compose.Get());table(1,in2,out2);cmd->Dispatch((w+7)/8,(h+7)/8,1);
  for(int i=0;i<6;i++)b[i]=turn(mid[i],N,U);cmd->ResourceBarrier(6,b);if(calm){D3D12_RESOURCE_BARRIER q0[3]={turn(soft.Get(),N,U),turn(clean[0].Get(),N,U),turn(clean[1].Get(),N,U)};cmd->ResourceBarrier(3,q0);}
  // The sky and the air between here and there come last: the light above was made for the clear picture.
  // The water lies over the finished picture; the sky needs to know how far it is.
  // A skipped water pass leaves the old texture in the ring. A typed null SRV returns zero alpha and rejects every history tap.
  const bool reuseSea=hadSea&&!first&&!f.reset&&f.dtMs>0&&f.dtMs<100;
  const bool wet=seaSeen&&wp;if(wet){ID3D12Resource *in3[8]={nullptr,distanceIn.r.Get(),reuseSea?seaPast[seaTurn].Get():nullptr,nullptr,K[0],nullptr,seaIn.r.Get(),nullptr},*out3[6]={finished.r.Get(),seaPast[seaTurn^1].Get(),nullptr,nullptr,reach.Get()};in3[0]=colourIn.r.Get();
   cmd->SetPipelineState(water.Get());table(3,in3,out3);D3D12_RESOURCE_BARRIER q{};q.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;cmd->ResourceBarrier(1,&q);auto past=turn(seaPast[seaTurn].Get(),U,N);cmd->ResourceBarrier(1,&past);cmd->Dispatch((w+7)/8,(h+7)/8,1);std::swap(past.Transition.StateBefore,past.Transition.StateAfter);cmd->ResourceBarrier(1,&past);seaTurn^=1;}
  if(heaven&&skyGood){ID3D12Resource* const range=wet?reach.Get():distanceIn.r.Get();if(wet){auto q=turn(range,U,N);cmd->ResourceBarrier(1,&q);}SkyInputs in;in.weather(*wp);in.inside=wp->inside>.5f&&wp->inside<1.5f;in.traced=tlas&&c.skyLow[3]>.5f&&c.sunTint[3]>.5f;hour(in,*wp,c);auto q0=turn(finished.r.Get(),U,N);cmd->ResourceBarrier(1,&q0);ID3D12Resource* made=sky.record(cmd.Get(),f,finished.r.Get(),range,in);if(wet){auto q=turn(range,N,U);cmd->ResourceBarrier(1,&q);}
   if(made){D3D12_RESOURCE_BARRIER q[2]={turn(made,N,D3D12_RESOURCE_STATE_COPY_SOURCE),turn(finished.r.Get(),N,D3D12_RESOURCE_STATE_COPY_DEST)};cmd->ResourceBarrier(2,q);cmd->CopyResource(finished.r.Get(),made);q[0]=turn(made,D3D12_RESOURCE_STATE_COPY_SOURCE,N);q[1]=turn(finished.r.Get(),D3D12_RESOURCE_STATE_COPY_DEST,U);cmd->ResourceBarrier(2,q);}
   else{std::swap(q0.Transition.StateBefore,q0.Transition.StateAfter);cmd->ResourceBarrier(1,&q0);}}
  if(tlas&&wp&&trees&&!trees->empty()){if(!driftAsked){driftAsked=true;if(!drift.init(d.Get(),w,h)&&log)fprintf(log,"rays: no leaves\n");}
   auto q0=settle(finished.r.Get());cmd->ResourceBarrier(1,&q0);falling=drift.record(d.Get(),cmd.Get(),s,f.dtMs*.001f,*wp,*trees,f.eye,consts[s]->GetGPUVirtualAddress(),tlas,meter->GetGPUVirtualAddress(),distanceIn.r.Get(),finished.r.Get());}
  cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,s*4+3);cmd->ResolveQueryData(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,s*4,4,clock.Get(),s*32);
  if(FAILED(cmd->Close()))return fail("list");const UINT64 v2=++value;queue->Wait(fence.Get(),v1);ID3D12CommandList* l[]={cmd.Get()};queue->ExecuteCommandLists(1,l);queue->Signal(fence.Get(),v2);slotAt[s]=v2;
  if(!g.begin())return fail("Vulkan list");copy(finished.v,o);if(!submit(v2,0))return fail("submission back");
  if(FAILED(dev->StretchRect(back.view.p,nullptr,colour,nullptr,D3DTEXF_NONE)))return fail("picture back");
  if(d->GetDeviceRemovedReason()!=S_OK)return fail("Direct3D 12 device lost");
  if(seaSeen)dev->ColorFill(sea.view.p,nullptr,0);
  LAP(2)
  hadSea=wet;
  #ifdef IV6_RAYS_LIVE
  {static UINT turns=0;static bool on=false;static FILE* t=nullptr;if(turns++%30==0){wchar_t q[MAX_PATH];GetModuleFileNameW(nullptr,q,MAX_PATH);for(int i=0;i<2;i++)if(wchar_t* e=wcsrchr(q,L'\\'))*e=0;wcscat_s(q,L"\\IV6_Logs\\trace.on");on=GetFileAttributesW(q)!=INVALID_FILE_ATTRIBUTES;if(on&&!t){*wcsrchr(q,L'\\')=0;wcscat_s(q,L"\\trace.csv");t=_wfsopen(q,L"w",_SH_DENYNO);if(t)fputs("frame,near,far,fov,dt,reset,ex,ey,ez,heaven,skygood,inside,cover,fog,dull,hour,night,sunx,suny,sunz,sunr,sung,sunb,skyl,skyt,tint,real,corner0,corner1,wet\n",t);}}
   if(on&&t){fprintf(t,"%llu,%.4f,%.1f,%.3f,%.1f,%d,%.2f,%.2f,%.2f,%d,%d,%.0f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f,%.3f,%.3f,%d\n",(unsigned long long)frames,f.nearZ,f.farZ,f.fovY,f.dtMs,int(f.reset),f.eye[0],f.eye[1],f.eye[2],int(heaven),int(skyGood),wp?wp->inside:-1,wp?wp->cover:-1,wp?wp->fog:-1,wp?wp->dull:-1,wp?wp->hour:-1,wp?wp->night:-1,c.sun[0],c.sun[1],c.sun[2],c.sunC[0],c.sunC[1],c.sunC[2],c.skyLow[0],c.skyTop[0],c.sunTint[0],c.sunTint[3],nowCorner[0],nowCorner[1],int(wet));if(frames%60==0)fflush(t);}}
  #endif
  lastCorner[0]=nowCorner[0];lastCorner[1]=nowCorner[1];last=f;if(++frames%300==1&&log&&msN){fprintf(log,"rays: picture %llu, %u things (%llu triangles), %u built, %u waiting, %llu MB, %u lamps, %u trees shed, %u pictures, %u with holes, %llu MB corners (sent %u %zu MB, not read %u %u %u %u %u %u) | scene %.2f light %.2f picture %.2f ms\n",(unsigned long long)frames,scene.instances,(unsigned long long)scene.triangles,scene.builds,scene.waiting,(unsigned long long)(scene.memory>>20),c.count,falling,scene.look.held,scene.look.holed,(unsigned long long)(scene.look.end>>20),scene.look.why[6],scene.look.sentBytes>>20,scene.look.why[0],scene.look.why[1],scene.look.why[2],scene.look.why[3],scene.look.why[4],scene.look.why[5],ms[0]/msN,ms[1]/msN,ms[2]/msN);fflush(log);ms[0]=ms[1]=ms[2]=0;msN=0;}
  return true;
 }
 ~Host(){drain();for(auto* s:{&colourIn,&distanceIn,&finished,&seaIn,&kind[0],&kind[1],&kind[2]})drop(*s);}

};
}
