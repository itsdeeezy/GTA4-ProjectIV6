#pragma once
// A quarter of a pixel cannot be asked for in Direct3D 9: its viewport holds whole
// numbers. FSR needs exactly that, a picture that moves by less than a pixel from frame
// to frame. The scene's viewport therefore carries a small number in the last bits of
// its far depth (1 - k / 2^24). It is read here, where DXVK hands the viewport to
// Vulkan, turned into the offset and taken out again. No shader is changed.
#include <vulkan/vulkan.h>
#include "FsrOrigin.h"
#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <cstring>
namespace IV6Amd {
struct Subpixel {
 static constexpr unsigned kMost=64;
 // One number more: a full-screen pass. The game moves these by half a pixel of the full picture to meet
 // the middle of the pixels (Direct3D 9). On a smaller picture that falls short and every pass that
 // filters mixes neighbours: the blur grows with each one. This is the missing part.
 static constexpr unsigned kGrid=kMost+1;
 static inline std::atomic<float> gridX{0},gridY{0};
 static float halton(unsigned i,unsigned base){
  float f=1,r=0;
  for(;i;i/=base){f/=base;r+=f*(i%base);}
  return r;
 }
 // k = 1, 2, 3 ... Right and down, in pixels of the scene.
 static void offset(unsigned k,float& x,float& y){x=halton(k,2)-.5f;y=halton(k,3)-.5f;}
 // Where the corner of the scene's picture really lies, in its pixels: Direct3D 9's half pixel (when it was not taken out) and the
 // offset of this picture. Whoever turns a pixel into a place in the world has to know it: at a flat angle half a pixel is a metre.
 static inline float corner[2]{.5f,.5f};
 static void place(unsigned k,bool centred){float x=0,y=0;if(k)offset(k,x,y);corner[0]=x+(centred?0.f:.5f);corner[1]=y+(centred?0.f:.5f);}
 // A corner further in than half a pixel leaves the first column or row without a picture: what was cleared there flashes up, every
 // other picture, along the edge of the screen. The neighbours fill it in the copy everybody works on.
 static void fill(IDirect3DDevice9* d,IDirect3DSurface9* from,IDirect3DSurface9* to){
  D3DSURFACE_DESC a{};if(!from||!to||FAILED(to->GetDesc(&a))||a.Width<4||a.Height<4)return;
  const LONG X=corner[0]>.5001f,Yy=corner[1]>.5001f,w=(LONG)a.Width,h=(LONG)a.Height;auto put=[&](RECT r,RECT q){d->StretchRect(from,&r,to,&q,D3DTEXF_NONE);};
  if(X)put({1,Yy,2,h},{0,Yy,1,h});
  if(Yy)put({X,1,w,2},{X,0,w,1});
  if(X&&Yy)put({1,1,2,2},{0,0,1,1});
 }
 static float mark(unsigned k){return 1.f-float(k)/16777216.f;}
 static unsigned marked(const VkViewport& v){
  if(v.minDepth!=0||v.maxDepth>=1.f||v.maxDepth<1.f-float(kGrid)/16777216.f)return 0;
  return unsigned((1.f-v.maxDepth)*16777216.f+.5f);
 }
 static inline PFN_vkGetInstanceProcAddr instanceProc{};
 static inline PFN_vkGetDeviceProcAddr deviceProc{};
 static inline PFN_vkCmdSetViewport one{};
 static inline PFN_vkCmdSetViewportWithCount counted{};
 static inline std::atomic<bool> ready{false};
 static inline std::atomic<unsigned> moved{0};
 static const VkViewport* change(const VkViewport* v,uint32_t n,VkViewport* copy){
  bool any=false;
  if(!v||n>16)return v;
  for(uint32_t i=0;i<n;i++)any=any||marked(v[i]);
  if(!any)return v;
  for(uint32_t i=0;i<n;i++){
   copy[i]=v[i];
   if(unsigned k=marked(v[i])){
    float x=gridX,y=gridY;if(k!=kGrid)offset(k,x,y);
    // Vulkan centers are at i+0.5. On the projected world only, leave
    // that full half pixel for the signed Halton offset on each side.
    if(k!=kGrid)SceneOrigin::center(copy[i]);
    copy[i].x+=x;copy[i].y+=y;copy[i].maxDepth=1.f;
    if(k!=kGrid)moved.fetch_add(1,std::memory_order_relaxed);
   }
  }
  return copy;
 }
 static VKAPI_ATTR void VKAPI_CALL setOne(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkViewport* v){
  VkViewport copy[16];one(cb,first,n,change(v,n,copy));
 }
 static VKAPI_ATTR void VKAPI_CALL setCounted(VkCommandBuffer cb,uint32_t n,const VkViewport* v){
  VkViewport copy[16];counted(cb,n,change(v,n,copy));
 }
 static PFN_vkVoidFunction wrap(const char* name,PFN_vkVoidFunction f){
  if(!f||!name)return f;
  if(!strcmp(name,"vkGetDeviceProcAddr")){deviceProc=(PFN_vkGetDeviceProcAddr)f;return (PFN_vkVoidFunction)&device;}
  if(!strcmp(name,"vkCmdSetViewport")){one=(PFN_vkCmdSetViewport)f;ready=true;return (PFN_vkVoidFunction)&setOne;}
  if(!strcmp(name,"vkCmdSetViewportWithCount")||!strcmp(name,"vkCmdSetViewportWithCountEXT")){
   counted=(PFN_vkCmdSetViewportWithCount)f;ready=true;return (PFN_vkVoidFunction)&setCounted;
  }
  return f;
 }
 static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL device(VkDevice d,const char* name){return wrap(name,deviceProc(d,name));}
 static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL instance(VkInstance i,const char* name){return wrap(name,instanceProc(i,name));}
 static FARPROC WINAPI find(HMODULE m,LPCSTR name){
  FARPROC f=GetProcAddress(m,name);
  if(f&&HIWORD((ULONG_PTR)name)&&!strcmp(name,"vkGetInstanceProcAddr")){
   instanceProc=(PFN_vkGetInstanceProcAddr)f;return (FARPROC)&instance;
  }
  return f;
 }
 // Only the import table of the DXVK file just loaded, in this process. Before it asks for Vulkan.
 static bool install(HMODULE dxvk){
  auto base=(BYTE*)dxvk;
  auto nt=(IMAGE_NT_HEADERS*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
  auto& dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if(!dir.VirtualAddress)return false;
  for(auto d=(IMAGE_IMPORT_DESCRIPTOR*)(base+dir.VirtualAddress);d->Name;d++){
   if(!d->OriginalFirstThunk)continue;
   auto names=(IMAGE_THUNK_DATA*)(base+d->OriginalFirstThunk),slots=(IMAGE_THUNK_DATA*)(base+d->FirstThunk);
   for(;names->u1.AddressOfData;names++,slots++){
    if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
    if(strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(base+names->u1.AddressOfData))->Name,"GetProcAddress"))continue;
    DWORD old=0;
    if(!VirtualProtect(&slots->u1.Function,8,PAGE_READWRITE,&old))return false;
    slots->u1.Function=(ULONGLONG)&find;
    VirtualProtect(&slots->u1.Function,8,old,&old);
    return true;
   }
  }
  return false;
 }
};
}
