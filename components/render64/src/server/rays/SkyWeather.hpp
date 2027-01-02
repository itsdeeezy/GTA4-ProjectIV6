#pragma once
#include "FrameInfo.hpp"
#include <d3d12.h>
#include <wrl/client.h>
#include <cmath>
#include <vector>
#include <cstdio>
#include <cstring>
#include <algorithm>
namespace iv6rt {
namespace sky_detail {
#include "sky/SingleWeather.inc"
#include "sky/MultiWeather.inc"
#include "sky/SkyLightWeather.inc"
#include "sky/NoiseWeather.inc"
#include "sky/CloudsWeather.inc"
#include "sky/ShadowWeather.inc"
#include "sky/DomeWeather.inc"
#include "sky/CompositeWeather.inc"
#include "sky/NightWeather.inc"
#include "sky/MistWeather.inc"
struct Params {
 float prevVP[16];
 float eye[3],farZ,front[3],nearZ,rayX[3],nowSec,rayY[3],dtSec;
 float sunDir[3],night,sunRGB[3],cover,ambient[3],rain,moonDir[3],snow;
 float wind[2],fog,lightning,wetness,cloudBase,cloudHeight,cloudType;
 UINT size[2],lowSize[2],tick,reuse,cheap;float span;
 float prevEye[3],reserved,windOffset[2],padding[2];
 float upperWindOffset[2];UINT pageValid;float flashStrength,bolt[4],lowWindOffset[2],padding2[2];float moonSun[3];UINT lunarValid;float weatherAir[4],calendar[4];
};
static_assert(sizeof(Params)==384);
inline bool basis(Params& p,const float* m) noexcept {
 for(int i=0;i<16;i++)if(!std::isfinite(m[i]))return false;
 // Invert the three linear forms clip.x, clip.y and clip.w.
 float x[3]={m[0],m[4],m[8]},y[3]={m[1],m[5],m[9]},z[3]={m[3],m[7],m[11]};
 for(int i=0;i<3;++i){
  int a=(i+1)%3,b=(i+2)%3;
  p.rayX[i]=y[a]*z[b]-y[b]*z[a];
  p.rayY[i]=z[a]*x[b]-z[b]*x[a];
  p.front[i]=x[a]*y[b]-x[b]*y[a];
 }
 float det=p.front[0]*z[0]+p.front[1]*z[1]+p.front[2]*z[2];
 if(!(std::abs(det)>1.e-6f) || !std::isfinite(det))return false;
 for(int i=0;i<3;++i){p.front[i]/=det;p.rayX[i]/=det;p.rayY[i]/=det;}
 return true;
}
inline float safe(float x,float low,float high,float fallback=0) noexcept {
 return std::isfinite(x)?std::clamp(x,low,high):fallback;
}
inline bool unit(float* out,const float* a) noexcept {
 float r=a[0]*a[0]+a[1]*a[1]+a[2]*a[2];
 if(!std::isfinite(r)||r<1e-9f)return false;
 for(int i=0;i<3;++i)out[i]=a[i]/std::sqrt(r);
 return true;
}
}
struct SkyInputs {
 float sunDir[3]={0,.8f,.6f},sunRGB[3]={1,1,1},ambient[3]={.12f,.16f,.22f};
 float night=0,cover=.48f,rain=0,snow=0,fog=0,wind[2]={8,2},lightning=0,wetness=0,time=0;
 float cloudBase=1050,cloudHeight=1700,cloudType=.55f,moonDir[3]={};
 // Read a coherent copy of the shared page in the host. Pointer required only during record().
 float month=0,hour=0,dull=0;
 float temperatureC=15.f,humidity=.56f;
 float moonSun[3]={};
 const unsigned char* lunarMap=nullptr;
 const unsigned char* skyMap=nullptr;
 float lower[2]={},upper[2]={},bolt[4]={};bool inside=false,traced=false;      // the light in the picture knows the shadow of the clouds already
 template<typename Page> void weather(const Page& page) noexcept {
  static_assert(sizeof(page.sky)==65536);
  month=page.month;hour=page.hour;dull=page.dull;
  skyMap=page.sky;temperatureC=page.temperature;humidity=page.humidity;
  for(int i=0;i<2;i++){lower[i]=page.wind[0][i];wind[i]=page.wind[1][i];upper[i]=page.wind[2][i];}
  for(int i=0;i<4;i++)bolt[i]=page.bolt[i];
  cloudBase=page.base;cover=page.cover;fog=page.fog;night=page.night;
  rain=std::clamp(page.rain/22.f,0.f,1.f);snow=std::clamp(page.snow/8.f,0.f,1.f);
  {const float t=(std::max)(0.f,bolt[3]);const auto stroke=[t](float at,float fall){return t<at?0.f:std::exp(-(t-at)/fall);};      // a stroke, and two more down the same path
   lightning=std::clamp(bolt[2],0.f,1.f)*(std::min)(1.f,stroke(0,.045f)+.7f*stroke(.11f,.05f)+.45f*stroke(.26f,.11f));}
 }
};
class Sky {
 template<class T>using Ptr=Microsoft::WRL::ComPtr<T>;
 using Tex=ID3D12Resource;
 using Params=sky_detail::Params;
 Ptr<ID3D12Device5> dev;
 Ptr<ID3D12RootSignature> root;
 Ptr<ID3D12PipelineState> ps[10];
 Ptr<ID3D12DescriptorHeap> heap;
 Ptr<Tex> tex[14],upload;
 BYTE* mapped=nullptr;
 UINT stride=0,w=0,h=0,lw=0,lh=0,sh=0,index=0;
 FILE* log=nullptr;
 bool lunar=false,valid=false,noiseReady=false,cheap=false;
 uint64_t last=0;
 Params prev{};
 static constexpr auto N=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
 static constexpr auto U=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
 static void turn(ID3D12GraphicsCommandList* cmd,Tex* t,bool write) noexcept {
  D3D12_RESOURCE_BARRIER b{};
  b.Transition={t,0,write?N:U,write?U:N};cmd->ResourceBarrier(1,&b);
 }
 bool fail(const char* at) noexcept {
  if(log){std::fprintf(log,"[IV6 sky] %s\n",at);std::fflush(log);}close();return false;
 }
 D3D12_CPU_DESCRIPTOR_HANDLE cpu(UINT i) const noexcept {
  auto h0=heap->GetCPUDescriptorHandleForHeapStart();h0.ptr+=SIZE_T(stride)*i;return h0;
 }
 bool match(Tex* t,DXGI_FORMAT fmt) const noexcept {
  if(!t)return false;
  auto d=t->GetDesc();
  return d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D&&d.Width==w&&d.Height==h&&d.Format==fmt&&
   d.SampleDesc.Count==1&&d.MipLevels==1&&d.DepthOrArraySize==1&&!(d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE);
 }
public:
 Sky() noexcept=default;
 Sky(const Sky&)=delete;
 Sky& operator=(const Sky&)=delete;
 ~Sky(){close();}
 bool init(ID3D12Device5* device,UINT W,UINT H,FILE* logFile,bool lowCost=false) noexcept {
  using namespace sky_detail;
  if(dev||!device||W<32||H<32||W>16384||H>16384)return false;
  dev=device;log=logFile;w=W;h=H;cheap=lowCost;
  UINT scale=cheap?6u:4u;lw=(w+scale-1)/scale;lh=(h+scale-1)/scale;sh=cheap?128u:256u;
  D3D12_DESCRIPTOR_RANGE ranges[2]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,14,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,7,0,0,14}};
  D3D12_ROOT_PARAMETER p[2]={};p[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
  p[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[1].DescriptorTable={2,ranges};
  D3D12_STATIC_SAMPLER_DESC sam[2]={};
  for(UINT i=0;i<2;i++){
   sam[i].Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;sam[i].AddressU=sam[i].AddressV=sam[i].AddressW=i?D3D12_TEXTURE_ADDRESS_MODE_WRAP:D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
   sam[i].ShaderRegister=i;sam[i].ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sam[i].MaxAnisotropy=1;sam[i].MaxLOD=D3D12_FLOAT32_MAX;
  }
  D3D12_ROOT_SIGNATURE_DESC rs={2,p,2,sam,D3D12_ROOT_SIGNATURE_FLAG_NONE};
  Ptr<ID3DBlob> blob,err;
  if(FAILED(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err))||
     FAILED(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root))))return fail("root signature");
  const D3D12_SHADER_BYTECODE code[]={
   {iv6SkySingle,sizeof(iv6SkySingle)},{iv6SkyMulti,sizeof(iv6SkyMulti)},{iv6SkySkyLight,sizeof(iv6SkySkyLight)},
   {iv6SkyNoise,sizeof(iv6SkyNoise)},{iv6SkyClouds,sizeof(iv6SkyClouds)},{iv6SkyShadow,sizeof(iv6SkyShadow)},{iv6SkyComposite,sizeof(iv6SkyComposite)},{iv6SkyNight,sizeof(iv6SkyNight)},{iv6SkyDome,sizeof(iv6SkyDome)},{iv6SkyMist,sizeof(iv6SkyMist)}};
  for(UINT i=0;i<10;i++){
   D3D12_COMPUTE_PIPELINE_STATE_DESC pd={};pd.pRootSignature=root.Get();pd.CS=code[i];
   if(FAILED(dev->CreateComputePipelineState(&pd,IID_PPV_ARGS(&ps[i]))))return fail("compute pipeline");
  }
  D3D12_DESCRIPTOR_HEAP_DESC hd={D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,21*10*3,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
  if(FAILED(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap))))return fail("heap");
  stride=dev->GetDescriptorHandleIncrementSize(hd.Type);
  constexpr auto rgba=DXGI_FORMAT_R16G16B16A16_FLOAT,byte4=DXGI_FORMAT_R8G8B8A8_UNORM;
  const DXGI_FORMAT fmt[]={rgba,rgba,rgba,byte4,rgba,DXGI_FORMAT_R16_FLOAT,byte4,rgba,byte4,byte4,DXGI_FORMAT_R11G11B10_FLOAT,rgba,rgba,rgba};
  UINT width[]={128,32,192,512,lw*2,sh,w,lw*2,128,1024,4096,512,lw,lw},height[]={32,32,96,512,lh*2,sh,h,lh*2,128,512,2048,256,lh,lh};
  D3D12_HEAP_PROPERTIES hp={};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
  D3D12_RESOURCE_DESC d={};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.DepthOrArraySize=1;d.MipLevels=1;d.SampleDesc.Count=1;
  d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
  for(UINT i=0;i<14;i++){
   d.Width=width[i];d.Height=height[i];d.Format=fmt[i];
   if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,N,nullptr,IID_PPV_ARGS(&tex[i]))))return fail("texture");
  }
  hp.Type=D3D12_HEAP_TYPE_UPLOAD;d.Width=512*3+65536*3+2097152;d.Height=1;d.Format=DXGI_FORMAT_UNKNOWN;
  d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;d.Flags=D3D12_RESOURCE_FLAG_NONE;
  if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&upload)))||
     FAILED(upload->Map(0,nullptr,reinterpret_cast<void**>(&mapped))))return fail("constants");
  return true;
 }
 ID3D12Resource* record(ID3D12GraphicsCommandList4* cmd,const FrameInfo& f,Tex* colour,Tex* distance,const SkyInputs& in) noexcept {
  using namespace sky_detail;
  if(!dev||!cmd||f.slot>=3||f.slot!=f.frame%3||!match(colour,DXGI_FORMAT_R8G8B8A8_UNORM)||colour==tex[6].Get()||
     !match(distance,DXGI_FORMAT_R32_FLOAT)||!(f.farZ>f.nearZ&&f.nearZ>0)||!std::isfinite(f.farZ))return nullptr;
  Params c={};
  if(!basis(c,f.viewProj))return nullptr;
  if(!unit(c.sunDir,in.sunDir))c.sunDir[2]=-1.f;
  bool use=valid&&!f.reset&&f.frame==last+1&&f.dtMs>0&&f.dtMs<120;
  c.dtSec=safe(f.dtMs*.001f,0,.12f,.016f);c.nowSec=safe(in.time,0,1.e7f);
  c.nearZ=f.nearZ;c.farZ=f.farZ;c.tick=UINT(f.frame);c.cheap=cheap?1:0;c.span=5000;
  c.night=safe(in.night,0,1);c.cover=safe(in.cover,0,1);c.rain=safe(in.rain,0,1);c.snow=safe(in.snow,0,1);
  c.fog=safe(in.fog,0,1);c.wetness=safe(in.wetness,0,1);c.lightning=safe(in.lightning,0,1);
  c.cloudBase=safe(in.cloudBase,100,8000,1050);c.cloudHeight=safe(in.cloudHeight,100,8000,1700);c.cloudType=safe(in.cloudType,0,1);
  c.size[0]=w;c.size[1]=h;c.lowSize[0]=lw;c.lowSize[1]=lh;
  for(int i=0;i<2;i++){
   c.wind[i]=safe(in.wind[i],-160,160);
   c.windOffset[i]=prev.windOffset[i]+c.wind[i]*c.dtSec;
  }
  for(int i=0;i<2;i++){
   c.upperWindOffset[i]=prev.upperWindOffset[i]+safe(in.upper[i],-160,160)*c.dtSec;
   c.lowWindOffset[i]=prev.lowWindOffset[i]+safe(in.lower[i],-160,160)*c.dtSec;
  }
  c.flashStrength=c.lightning;c.padding[0]=in.traced?1.f:0.f;c.padding[1]=in.inside?1.f:0.f;c.padding2[0]=safe(in.dull,0,1,0);
  c.pageValid=in.skyMap?1u:0u;
  for(int i=0;i<4;i++)c.bolt[i]=safe(in.bolt[i],-1.e6f,1.e6f);
  // A doorway can change the mist source without a camera cut or weather change.
  use=use&&prev.pageValid==c.pageValid&&prev.padding[1]==c.padding[1];
  bool moon=unit(c.moonDir,in.moonDir);
  for(int i=0;i<3;i++){
   if(!std::isfinite(f.eye[i]))return nullptr;
   c.eye[i]=f.eye[i];c.prevEye[i]=valid?prev.eye[i]:f.eye[i];
   c.sunRGB[i]=safe(in.sunRGB[i],0,16);c.ambient[i]=safe(in.ambient[i],0,8);
   if(!moon)c.moonDir[i]=-c.sunDir[i];
   use=use&&std::abs(c.eye[i]-c.prevEye[i])<80&&std::abs(prev.front[i]-c.front[i])<.32f;
  }
  // Reduce direct radiation under a dense precipitating ceiling without
  // making the low-haze and dry broken-cloud cases unnaturally dim.
  float storm=std::clamp((c.cover-.58f)*2.75f,0.f,1.f)*std::clamp(c.rain+.6f*c.snow,0.f,1.f);
  for(float& channel:c.sunRGB)channel*=1.f-.86f*storm;
  if(!moon&&c.moonDir[2]<.12f){c.moonDir[2]=.42f;unit(c.moonDir,c.moonDir);}
  use=use&&std::abs(c.lightning-prev.lightning)<.08f&&std::abs(c.cover-prev.cover)<.16f&&std::abs(c.night-prev.night)<.1f;
  for(int i=0;i<16;i++)if(!std::isfinite(f.prevViewProj[i]))use=false;
  if(!unit(c.moonSun,in.moonSun))std::memcpy(c.moonSun,c.sunDir,12);
  if(!noiseReady){
   constexpr UINT off=512*3+65536*3;
   lunar=in.lunarMap!=nullptr;
   if(lunar)std::memcpy(mapped+off,in.lunarMap,2097152);else std::memset(mapped+off,0,2097152);
   D3D12_RESOURCE_BARRIER b{};b.Transition={tex[9].Get(),0,N,D3D12_RESOURCE_STATE_COPY_DEST};cmd->ResourceBarrier(1,&b);
   D3D12_TEXTURE_COPY_LOCATION a={},dst={};a.pResource=upload.Get();a.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   a.PlacedFootprint={off,{DXGI_FORMAT_R8G8B8A8_UNORM,1024,512,1,4096}};dst.pResource=tex[9].Get();
   cmd->CopyTextureRegion(&dst,0,0,0,&a,nullptr);
   b.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;b.Transition.StateAfter=N;cmd->ResourceBarrier(1,&b);
  }
  // Jan 1 midnight mean sidereal angle plus the local clock and annual turn.
  // Leap-free local civil calendar. Month is fractional, with January zero.
  constexpr int days[]={0,31,59,90,120,151,181,212,243,273,304,334,365};
  float m=safe(in.month,0,12),hour=safe(in.hour,0,24);
  int monthIndex=(std::min)(11,int(m));
  float annual=(float(days[monthIndex])+(m-float(monthIndex))*float(days[monthIndex+1]-days[monthIndex]))/365.f;
  float angle=6.28318530718f*(.2816f+annual+hour/24.f);
  c.calendar[0]=std::cos(angle);c.calendar[1]=std::sin(angle);c.calendar[2]=annual;
  c.calendar[3]=(std::max)(safe(c.rain*6.f,0,1),use?prev.calendar[3]*std::exp(-.065f*c.dtSec):0.f);
  c.lunarValid=lunar?1u:0u;
  c.weatherAir[0]=safe(in.temperatureC,-70,65,15);
  c.weatherAir[1]=safe(in.humidity,0,1,.5f);
  c.weatherAir[2]=safe(in.upper[0],-160,160);
  c.weatherAir[3]=safe(in.upper[1],-160,160);
  c.reuse=use?1u:0u;std::memcpy(c.prevVP,use?f.prevViewProj:f.viewProj,64);
  std::memcpy(mapped+512*f.slot,&c,sizeof(c));
  if(in.skyMap||!noiseReady){
   const UINT offset=512*3+65536*f.slot;
   if(in.skyMap)std::memcpy(mapped+offset,in.skyMap,65536);else std::memset(mapped+offset,0,65536);
   D3D12_RESOURCE_BARRIER b{};b.Transition={tex[8].Get(),0,N,D3D12_RESOURCE_STATE_COPY_DEST};cmd->ResourceBarrier(1,&b);
   D3D12_TEXTURE_COPY_LOCATION a={},dst={};a.pResource=upload.Get();a.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   a.PlacedFootprint={offset,{DXGI_FORMAT_R8G8B8A8_UNORM,128,128,1,512}};dst.pResource=tex[8].Get();
   cmd->CopyTextureRegion(&dst,0,0,0,&a,nullptr);
   b.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;b.Transition.StateAfter=N;cmd->ResourceBarrier(1,&b);
  }
  ID3D12DescriptorHeap* heaps[]={heap.Get()};cmd->SetDescriptorHeaps(1,heaps);cmd->SetComputeRootSignature(root.Get());
  cmd->SetComputeRootConstantBufferView(0,upload->GetGPUVirtualAddress()+512*f.slot);
  const UINT cur=index?7u:4u,old=index?4u:7u;
  Tex* inputs[]={colour,distance,tex[0].Get(),tex[1].Get(),tex[2].Get(),tex[old].Get(),tex[cur].Get(),tex[5].Get(),tex[3].Get(),tex[8].Get(),tex[9].Get(),tex[10].Get(),tex[index?12:13].Get(),tex[index?13:12].Get()};
  const UINT targets[]={0,1,2,3,cur,5,10,index?13u:12u,6,11},uav[]={0,1,2,6,3,4,6,3,5,2};
  // Bind only the resources consumed by each entry point. The slot's previous
  // command list must have retired before this frame's descriptors are written.
  const UINT reads[]={0,4,12,0,828,796,0,927|4096,2015|2048|8192,796};
  static constexpr UINT made[]={0,1,2,3,4,5,7,9,6,8};
  for(UINT pass=0;pass<10;pass++){
   if((pass==3||pass==6)&&noiseReady)continue;       // 6: the map of the Milky Way and the nebulae, made once
   UINT k=(10*f.slot+pass)*21;
   for(UINT j=0;j<14;++j)if((reads[pass]>>j)&1)
     dev->CreateShaderResourceView(inputs[j],nullptr,cpu(k+j));
   Tex* t=tex[targets[pass]].Get();
   dev->CreateUnorderedAccessView(t,nullptr,nullptr,cpu(k+14+uav[pass]));
   turn(cmd,t,true);
   auto gpu=heap->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=UINT64(stride)*k;
   cmd->SetPipelineState(ps[made[pass]].Get());cmd->SetComputeRootDescriptorTable(1,gpu);
   auto d=t->GetDesc();const UINT part=pass==9&&use?4:1;cmd->Dispatch((UINT(d.Width)/part+7)/8,(d.Height/part+7)/8,1);      // the sky of the mirrors: a sixteenth in each picture
   turn(cmd,t,false);
  }
  last=f.frame;prev=c;index^=1;valid=noiseReady=true;
  return tex[6].Get();
 }
 #ifdef IV6_RAYS_LIVE
 std::vector<Ptr<ID3D12PipelineState>> gone;
 bool swap(UINT i,const void* code,size_t n){D3D12_COMPUTE_PIPELINE_STATE_DESC c{};c.pRootSignature=root.Get();c.CS={code,n};Ptr<ID3D12PipelineState> x;if(!dev||FAILED(dev->CreateComputePipelineState(&c,IID_PPV_ARGS(&x))))return false;gone.push_back(ps[i]);ps[i]=x;return true;}
 #endif
 Tex* lookup() const noexcept {return valid?tex[11].Get():nullptr;}
 Tex* shadow() const noexcept {return valid?tex[5].Get():nullptr;}
 void close() noexcept {
  if(mapped&&upload)upload->Unmap(0,nullptr);
  mapped=nullptr;for(auto& t:tex)t.Reset();for(auto& p:ps)p.Reset();
  root.Reset();upload.Reset();heap.Reset();dev.Reset();log=nullptr;index=0;prev={};lunar=valid=noiseReady=false;
 }
};
}
