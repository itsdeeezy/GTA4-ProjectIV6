#pragma once
// Build against the AMD FSR SDK 2.4.0 headers. Never copy GPU handles across processes.
#ifndef PLATFORM_WINDOWS
#define PLATFORM_WINDOWS 1
#endif
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <windows.h>
#include <d3d9.h>
#include <vulkan/vulkan.h>
#include <api/include/ffx_api_loader.h>
#include <api/include/vk/ffx_api_vk.h>
#include <upscalers/include/ffx_upscale.h>
#include <framegeneration/include/ffx_framegeneration.h>
#include <framegeneration/include/vk/ffx_api_framegeneration_vk.h>
#include <string>
#include <cstdio>
#include "FsrOptions.h"
namespace IV6Amd {
// Prefix of the public D3D9 DXVK interop contract.
struct __declspec(uuid("2eaa4b89-0107-4bdb-87f7-0f541c493ce0")) Adapter : IUnknown {
 virtual void STDMETHODCALLTYPE GetVulkanHandles(VkInstance*,VkPhysicalDevice*,VkDevice*)=0;
 virtual void STDMETHODCALLTYPE GetSubmissionQueue(VkQueue*,uint32_t*,uint32_t*)=0;
 virtual void STDMETHODCALLTYPE TransitionTextureLayout(IUnknown*,const VkImageSubresourceRange*,VkImageLayout,VkImageLayout)=0;
 virtual void STDMETHODCALLTYPE FlushRenderingCommands()=0;
 virtual void STDMETHODCALLTYPE LockSubmissionQueue()=0;
 virtual void STDMETHODCALLTYPE ReleaseSubmissionQueue()=0;
};
struct Runtime {
 Adapter* adapter{};
 VkDeviceContext device{};
 VkInstance instance{};
 VkQueue queue{};
 uint32_t index{},family{};
 HMODULE lib[3]{};
 ffxFunctions api{};
 ffxContext up{},fg{};
 FILE* log{};
 bool loaded=false;
 Runtime()=default;
 Runtime(const Runtime&)=delete;
 Runtime& operator=(const Runtime&)=delete;
 ~Runtime(){close();}
 void close(){
  if(loaded){
   if(fg)api.DestroyContext(&fg,nullptr);
   if(up)api.DestroyContext(&up,nullptr);
  }
  fg=up=nullptr;
  if(adapter){adapter->Release();adapter=nullptr;}
  for(int i=2;i>=0;--i)if(lib[i]){FreeLibrary(lib[i]);lib[i]=nullptr;}
  loaded=false;
 }
 bool init(IDirect3DDevice9* d,const std::wstring& directory,FILE* output){
  log=output;
  if(!log||!d||FAILED(d->QueryInterface(__uuidof(Adapter),(void**)&adapter))||!adapter)return false;
  adapter->GetVulkanHandles(&instance,&device.vkPhysicalDevice,&device.vkDevice);
  adapter->GetSubmissionQueue(&queue,&index,&family);
  HMODULE module=GetModuleHandleW(L"vulkan-1.dll");
  if(!module||!device.vkDevice||!device.vkPhysicalDevice||!instance||!queue)return false;
  device.vkDeviceProcAddr=(PFN_vkGetDeviceProcAddr)GetProcAddress(module,"vkGetDeviceProcAddr");
  auto properties=(PFN_vkGetPhysicalDeviceProperties)GetProcAddress(module,"vkGetPhysicalDeviceProperties");
  if(!device.vkDeviceProcAddr||!properties)return false;
  VkPhysicalDeviceProperties card{};
  properties(device.vkPhysicalDevice,&card);
  fprintf(log,"Vulkan %u.%u.%u / %s / queue family %u index %u\n",
       VK_VERSION_MAJOR(card.apiVersion),VK_VERSION_MINOR(card.apiVersion),VK_VERSION_PATCH(card.apiVersion),card.deviceName,family,index);
  const wchar_t* names[]={L"amd_fidelityfx_upscaler_vk.dll",L"amd_fidelityfx_framegeneration_vk.dll",L"amd_fidelityfx_loader_vk.dll"};
  for(int i=0;i<3;i++){
   auto path=directory+L"\\"+names[i];
   lib[i]=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
   if(!lib[i]){fprintf(log,"Runtime %d unavailable: %lu\n",i,GetLastError());return false;}
  }
  ffxLoadFunctions(&api,lib[2]);
  loaded=api.CreateContext&&api.DestroyContext&&api.Configure&&api.Query&&api.Dispatch;
  return loaded;
 }
 bool list(const char* name,uint64_t type){
  ffxQueryDescGetVersions q{};
  q.header.type=FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
  q.createDescType=type;
  q.device=&device;
  uint64_t count=0;q.outputCount=&count;
  auto status=api.Query(nullptr,&q.header);
  fprintf(log,"%s available=%llu query=%u\n",name,(unsigned long long)count,status);
  if(status||!count||count>64)return false;
  uint64_t ids[64]{};const char* names[64]{};
  q.versionIds=ids;q.versionNames=names;
  if(api.Query(nullptr,&q.header))return false;
  for(uint64_t i=0;i<count;++i)fprintf(log,"  %s\n",names[i]?names[i]:"unnamed");
  return true;
 }
 bool identity(ffxContext& ctx,const char* name){
  ffxQueryGetProviderVersion q{};
  q.header.type=FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
  auto result=api.Query(&ctx,&q.header);
  fprintf(log,"%s provider=%s query=%u\n",name,q.versionName?q.versionName:"none",result);
  return !result&&q.versionName;
 }
 bool create(bool generation,unsigned w,unsigned h,unsigned ow,unsigned oh){
  if(!loaded||!w||!h||w>ow||h>oh||ow>8192||oh>8192||(generation?fg:up))return false;
  ffxCreateBackendVKDesc backend{};
  backend.header.type=FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
  backend.deviceContext=device;
  ffxReturnCode_t r{};
  if(generation){
   ffxCreateContextDescFrameGenerationVersion v{};
   v.header={FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_VERSION,&backend.header};
   v.version=FFX_FRAMEGENERATION_VERSION;
   ffxCreateContextDescFrameGeneration params{};
   params.header={FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION,&v.header};
   params.maxRenderSize={w,h};
   params.displaySize={ow,oh};
   params.flags=FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED;
   params.backBufferFormat=FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
   r=api.CreateContext(&fg,&params.header,nullptr);
  }else{
   ffxCreateContextDescUpscaleVersion v{};
   v.header={FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION,&backend.header};
   v.version=FFX_UPSCALER_VERSION;
   ffxCreateContextDescUpscale params{};
   params.header={FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,&v.header};
   params.maxRenderSize={w,h};
   params.maxUpscaleSize={ow,oh};
   params.flags=FFX_UPSCALE_ENABLE_AUTO_EXPOSURE|FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
   r=api.CreateContext(&up,&params.header,nullptr);
  }
  const char* name=generation?"FrameGeneration":"Upscaling";
  fprintf(log,"%s create=%u %ux%u to %ux%u\n",name,r,w,h,ow,oh);
  return !r&&identity(generation?fg:up,name);
 }
};
}
