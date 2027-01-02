#pragma once
#include "FsrGpu.h"
#include "FsrMotion.h"
#include <d3dcompiler.h>
#include <filesystem>
#include <algorithm>
#include <memory>
namespace IV6Amd {
template<class T> struct Ref {
 T* p{};
 Ref()=default;
 Ref(const Ref&)=delete;
 ~Ref(){if(p)p->Release();}
 T*& fresh(){if(p)p->Release();p=nullptr;return p;}
};
struct Texture {
 Ref<IDirect3DTexture9> tex;
 Ref<IDirect3DSurface9> view;
 bool make(IDirect3DDevice9* d,UINT w,UINT h,D3DFORMAT format){
  return SUCCEEDED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,format,D3DPOOL_DEFAULT,&tex.p,nullptr))&&
    SUCCEEDED(tex.p->GetSurfaceLevel(0,&view.p));
 }
};
struct __declspec(uuid("d56344f5-8d35-46fd-806d-94c351b472c1")) NativeImage : IUnknown {
 virtual HRESULT STDMETHODCALLTYPE GetVulkanImageInfo(VkImage*, VkImageLayout*,VkImageCreateInfo*)=0;
};
inline bool access(Texture& t,Surface& s){
 Ref<NativeImage> link;
 if(FAILED(t.tex.p->QueryInterface(__uuidof(NativeImage),(void**)&link.p)))return false;
 s.info.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
 return SUCCEEDED(link.p->GetVulkanImageInfo(&s.image,&s.layout,&s.info))&&s.image&&s.info.extent.width&&s.info.extent.height&&s.layout!=VK_IMAGE_LAYOUT_UNDEFINED;
}
inline void transfer(Gpu& g,Surface& side,Surface& workspace,bool out){
 auto original=side.layout;
 auto& a=out?workspace:side;
 auto& b=out?side:workspace;
 g.move(a,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
 g.move(b,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
 VkImageBlit blit{};
 blit.srcSubresource=blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 blit.srcOffsets[1]={(int)a.info.extent.width,(int)a.info.extent.height,1};
 blit.dstOffsets[1]={(int)b.info.extent.width,(int)b.info.extent.height,1};
 g.CmdBlitImage(g.cb,a.image,a.layout,b.image,b.layout,1,&blit,VK_FILTER_NEAREST);
 g.move(side,original);
 if(!out)g.move(workspace,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
// Compose once in double precision so the shader never round-trips a
// far-away world position through two single-precision transforms.
inline bool clipToPrevious(const float* vp,const float* prev,float* out){
 double a[4][8]{};
 for(int i=0;i<4;i++)for(int j=0;j<4;j++){a[i][j]=vp[i*4+j];a[i][4+j]=i==j;}
 for(int i=0;i<4;i++){
  int pivot=i;
  for(int j=i+1;j<4;j++)if(std::abs(a[j][i])>std::abs(a[pivot][i]))pivot=j;
  if(std::abs(a[pivot][i])<1e-9)return false;
  if(pivot!=i)std::swap(a[pivot],a[i]);
  double div=a[i][i];for(auto& v:a[i])v/=div;
  for(int j=0;j<4;j++)if(i!=j){
   double s=a[j][i];for(int k=0;k<8;k++)a[j][k]-=s*a[i][k];
  }
 }
 for(int i=0;i<4;i++)for(int j=0;j<4;j++){
  // The input is (ndc.xy, deviceDepth-1, 1). Fold the depth bias
  // into row 3 here to retain the small far-field parallax term.
  double v=0;
  for(int k=0;k<4;k++)v+=(a[i][4+k]+(i==3?a[2][4+k]:0.))*prev[4*k+j];
  out[i*4+j]=(float)v;
  if(!std::isfinite(out[i*4+j]))return false;
 }
 return true;
}
struct RenderState {
 IDirect3DDevice9* d;
 Ref<IDirect3DStateBlock9> saved;
 Ref<IDirect3DSurface9> before[4],depth;
 UINT count=0;
 bool valid=false;
 explicit RenderState(IDirect3DDevice9* dev):d(dev){
  D3DCAPS9 caps{};
  if(FAILED(d->GetDeviceCaps(&caps))||FAILED(d->CreateStateBlock(D3DSBT_ALL,&saved.p)))return;
  count=(std::min)(4u,(UINT)caps.NumSimultaneousRTs);
  for(UINT i=0;i<count;i++)d->GetRenderTarget(i,&before[i].p);
  d->GetDepthStencilSurface(&depth.p);
  valid=before[0].p&&count>=2;
 }
 ~RenderState(){
  if(!valid)return;
  d->SetDepthStencilSurface(nullptr);
  for(UINT k=1;k<count;k++)d->SetRenderTarget(k,nullptr);
  for(UINT k=0;k<count;k++)d->SetRenderTarget(k,before[k].p);
  d->SetDepthStencilSurface(depth.p);saved.p->Apply();
 }
 bool quad(IDirect3DSurface9* dest,IDirect3DSurface9* aux,IDirect3DPixelShader9* ps,
           IDirect3DBaseTexture9* a,IDirect3DBaseTexture9* b,IDirect3DBaseTexture9* c,
           const float* data,UINT constants,UINT w,UINT h,IDirect3DSurface9* third=nullptr,IDirect3DBaseTexture9* e=nullptr){
  if(!valid||(third&&count<3))return false;
  d->SetDepthStencilSurface(nullptr);
  for(UINT k=1;k<count;k++)d->SetRenderTarget(k,nullptr);
  if(FAILED(d->SetRenderTarget(0,dest))||(aux&&FAILED(d->SetRenderTarget(1,aux))))return false;
  if(third&&FAILED(d->SetRenderTarget(2,third)))return false;
  D3DVIEWPORT9 vp{0,0,w,h,0,1};d->SetViewport(&vp);
  for(auto k:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_ALPHABLENDENABLE,
     D3DRS_ALPHATESTENABLE,D3DRS_STENCILENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_FOGENABLE,D3DRS_CLIPPLANEENABLE})d->SetRenderState(k,0);
  d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetRenderState(D3DRS_COLORWRITEENABLE1,15);
  if(third)d->SetRenderState(D3DRS_COLORWRITEENABLE2,15);
  d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
  d->SetVertexShader(nullptr);d->SetPixelShader(ps);
  d->SetRenderState(D3DRS_DITHERENABLE,FALSE);
  d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
  d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1);
  d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);
  d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
  d->SetStreamSourceFreq(0,1);
  d->SetTexture(0,a);d->SetTexture(1,b);d->SetTexture(2,c);d->SetTexture(3,e);
  for(DWORD k=0;k<4;k++){
   const auto filter=k==1||k==2?D3DTEXF_LINEAR:D3DTEXF_POINT;
   d->SetSamplerState(k,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(k,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
   d->SetSamplerState(k,D3DSAMP_MINFILTER,filter);
   d->SetSamplerState(k,D3DSAMP_MAGFILTER,filter);
   d->SetSamplerState(k,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(k,D3DSAMP_SRGBTEXTURE,0);
  }
  if(constants&&FAILED(d->SetPixelShaderConstantF(0,data,constants)))return false;
  const float xy[][6]={{-.5f,-.5f,0,1,0,0},{w-.5f,-.5f,0,1,1,0},{-.5f,h-.5f,0,1,0,1},{w-.5f,h-.5f,0,1,1,1}};
  return SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,xy,sizeof(xy[0])));
 }
};
inline bool compilePS(IDirect3DDevice9* d,const char* src,IDirect3DPixelShader9** ps,FILE* log){
 HMODULE mod=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!mod)return false;
 auto cc=(decltype(&D3DCompile))GetProcAddress(mod,"D3DCompile");
 bool ok=false;
 {
  Ref<ID3DBlob> blob,err;
  if(cc&&SUCCEEDED(cc(src,strlen(src),"IV6FSR",nullptr,nullptr,"main","ps_3_0",0,0,&blob.p,&err.p)))
    ok=SUCCEEDED(d->CreatePixelShader((const DWORD*)blob.p->GetBufferPointer(),ps));
  if(!ok&&err.p)fprintf(log,"Shader: %.400s\n",(const char*)err.p->GetBufferPointer());
 }
 FreeLibrary(mod);
 return ok;
}
// Preserve pixels painted by the game after the scene snapshot, including the HUD.
inline const char* uiSource=R"(
sampler2D realFrame:register(s0);
sampler2D scene:register(s1);
sampler2D generated:register(s2);
float4 main(float2 uv:TEXCOORD0):COLOR0{
 float4 a=tex2D(realFrame,uv);
 float3 e=abs(a.rgb-tex2D(scene,uv).rgb);
 float delta=max(e.x,max(e.y,e.z));
 return float4(lerp(tex2D(generated,uv).rgb,a.rgb,smoothstep(.004,.021,delta)),a.a);
}
)";
}
