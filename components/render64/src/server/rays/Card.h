#pragma once
// Direct3D 12 beside DXVK, on the same card: pictures and one fence are shared. Used by the rays and by DLSS.
#include "Common.h"
#include "../fsr/FsrD3D.h"
#include <vulkan/vulkan_win32.h>
#pragma comment(lib,"d3d12.lib")
#pragma comment(lib,"dxgi.lib")
namespace iv6rt {
struct Card {
 struct Shared {ComPtr<ID3D12Resource> r;IV6Amd::Surface v;};
 FILE* log=nullptr;UINT w=0,h=0;const char* why="";bool needRays=true;
 ComPtr<ID3D12Device5> d;ComPtr<ID3D12CommandQueue> queue;ComPtr<ID3D12CommandAllocator> alloc[FLIGHT];ComPtr<ID3D12GraphicsCommandList4> cmd;
 ComPtr<ID3D12Fence> fence;UINT64 value=0,slotAt[FLIGHT]{},hz=1;double waited=0;
 IV6Amd::Runtime rt;std::unique_ptr<IV6Amd::Gpu> gpu;VkSemaphore line{};
 PFN_vkImportSemaphoreWin32HandleKHR ImportSemaphore{};PFN_vkCreateSemaphore CreateSemaphore{};PFN_vkDestroySemaphore DestroySemaphore{};PFN_vkGetMemoryWin32HandlePropertiesKHR HandleProps{};
 bool fail(const char* s){why=s;if(log){fprintf(log,"rays: %s\n",s);fflush(log);}return false;}
 bool attach(IDirect3DDevice9* dev){
  if(FAILED(dev->QueryInterface(__uuidof(IV6Amd::Adapter),(void**)&rt.adapter))||!rt.adapter)return fail("not DXVK");
  rt.log=log;rt.adapter->GetVulkanHandles(&rt.instance,&rt.device.vkPhysicalDevice,&rt.device.vkDevice);rt.adapter->GetSubmissionQueue(&rt.queue,&rt.index,&rt.family);
  const HMODULE m=GetModuleHandleW(L"vulkan-1.dll");if(!m)return fail("no Vulkan");rt.device.vkDeviceProcAddr=(PFN_vkGetDeviceProcAddr)GetProcAddress(m,"vkGetDeviceProcAddr");
  const auto get=rt.device.vkDeviceProcAddr;const VkDevice v=rt.device.vkDevice;
  ImportSemaphore=(PFN_vkImportSemaphoreWin32HandleKHR)get(v,"vkImportSemaphoreWin32HandleKHR");CreateSemaphore=(PFN_vkCreateSemaphore)get(v,"vkCreateSemaphore");DestroySemaphore=(PFN_vkDestroySemaphore)get(v,"vkDestroySemaphore");
  HandleProps=(PFN_vkGetMemoryWin32HandlePropertiesKHR)get(v,"vkGetMemoryWin32HandlePropertiesKHR");
  if(!ImportSemaphore||!HandleProps||!CreateSemaphore)return fail("the driver cannot share with Direct3D 12");
  const auto props=(PFN_vkGetPhysicalDeviceProperties2)GetProcAddress(m,"vkGetPhysicalDeviceProperties2");if(!props)return fail("old Vulkan");
  VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};p.pNext=&id;props(rt.device.vkPhysicalDevice,&p);
  ComPtr<IDXGIFactory4> f;ComPtr<IDXGIAdapter1> a;LUID luid;memcpy(&luid,id.deviceLUID,8);
  if(!id.deviceLUIDValid||FAILED(CreateDXGIFactory2(0,IID_PPV_ARGS(&f)))||FAILED(f->EnumAdapterByLuid(luid,IID_PPV_ARGS(&a)))||FAILED(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&d))))return fail("no Direct3D 12 on this card");
  D3D12_FEATURE_DATA_D3D12_OPTIONS5 o{};D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_5};
  if(needRays&&(FAILED(d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&o,sizeof o))||o.RaytracingTier<D3D12_RAYTRACING_TIER_1_1||FAILED(d->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&sm,sizeof sm))||sm.HighestShaderModel<D3D_SHADER_MODEL_6_5))return fail("this card has no hardware ray tracing (tier 1.1)");
  gpu=std::make_unique<IV6Amd::Gpu>(rt);return gpu->load()||fail("Vulkan commands");
 }
 // Everything up to the pictures.
 bool open(IDirect3DDevice9* dev){
  if(!attach(dev))return false;
  D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;q.Priority=D3D12_COMMAND_QUEUE_PRIORITY_HIGH;if(FAILED(d->CreateCommandQueue(&q,IID_PPV_ARGS(&queue))))return fail("queue");queue->GetTimestampFrequency(&hz);
  for(auto& a:alloc)if(FAILED(d->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&a))))return fail("allocator");
  if(FAILED(d->CreateCommandList(0,q.Type,alloc[0].Get(),nullptr,IID_PPV_ARGS(&cmd)))||FAILED(cmd->Close()))return fail("list");
  if(FAILED(d->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&fence))))return fail("fence");
  {HANDLE k=nullptr;VkSemaphoreTypeCreateInfo t{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};t.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;VkSemaphoreCreateInfo c{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};c.pNext=&t;
   if(FAILED(d->CreateSharedHandle(fence.Get(),nullptr,GENERIC_ALL,nullptr,&k))||CreateSemaphore(gpu->d,&c,nullptr,&line))return fail("fence handle");
   VkImportSemaphoreWin32HandleInfoKHR i{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};i.semaphore=line;i.handleType=VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT;i.handle=k;const VkResult r=ImportSemaphore(gpu->d,&i);CloseHandle(k);if(r)return fail("DXVK could not open the fence");}
  return true;
 }
 bool bridge(Shared& s,DXGI_FORMAT f,VkFormat vf,UINT W=0,UINT H=0){if(!W){W=w;H=h;}
  auto& g=*gpu;if(!texture(d.Get(),W,H,f,D3D12_RESOURCE_STATE_COMMON,s.r,true))return fail("shared picture");
  HANDLE k=nullptr;if(FAILED(d->CreateSharedHandle(s.r.Get(),nullptr,GENERIC_ALL,nullptr,&k)))return fail("shared picture handle");
  VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};ext.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT;
  auto& a=s.v.info;a={};a.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;a.pNext=&ext;a.imageType=VK_IMAGE_TYPE_2D;a.format=vf;a.extent={W,H,1};a.mipLevels=a.arrayLayers=1;a.samples=VK_SAMPLE_COUNT_1_BIT;
  a.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT;
  bool ok=!g.CreateImage(g.d,&a,nullptr,&s.v.image);a.pNext=nullptr;
  if(ok){VkMemoryRequirements q{};g.GetImageMemoryRequirements(g.d,s.v.image,&q);VkMemoryWin32HandlePropertiesKHR hp{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
   HandleProps(g.d,VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT,k,&hp);UINT bits=q.memoryTypeBits&(hp.memoryTypeBits?hp.memoryTypeBits:~0u);
   VkMemoryDedicatedAllocateInfo own{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};own.image=s.v.image;VkImportMemoryWin32HandleInfoKHR in{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};in.pNext=&own;in.handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT;in.handle=k;
   ok=false;for(UINT i=0;i<g.heaps.memoryTypeCount&&!ok;i++)if(bits&(1u<<i)){VkMemoryAllocateInfo m{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};m.pNext=&in;m.allocationSize=q.size;m.memoryTypeIndex=i;ok=!g.AllocateMemory(g.d,&m,nullptr,&s.v.mem);}
   ok=ok&&!g.BindImageMemory(g.d,s.v.image,s.v.mem,0);}
  CloseHandle(k);return ok||fail("DXVK could not open a shared picture");
 }
 // One submission on DXVK's own queue: wait for a value, say a value.
 bool submit(UINT64 waitFor,UINT64 say){
  auto& g=*gpu;auto& s=g.slots[g.turn];if(g.EndCommandBuffer(g.cb))return false;
  VkTimelineSemaphoreSubmitInfo t{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};t.waitSemaphoreValueCount=waitFor?1:0;t.pWaitSemaphoreValues=&waitFor;t.signalSemaphoreValueCount=say?1:0;t.pSignalSemaphoreValues=&say;
  const VkPipelineStageFlags at=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO};i.pNext=&t;i.commandBufferCount=1;i.pCommandBuffers=&g.cb;i.waitSemaphoreCount=waitFor?1:0;i.pWaitSemaphores=&line;i.pWaitDstStageMask=&at;i.signalSemaphoreCount=say?1:0;i.pSignalSemaphores=&line;
  rt.adapter->LockSubmissionQueue();const VkResult r=g.QueueSubmit(rt.queue,1,&i,s.fence);rt.adapter->ReleaseSubmissionQueue();if(r)return false;s.active=true;g.turn=(g.turn+1)%IV6Amd::Gpu::SLOTS;return true;
 }
 void copy(IV6Amd::Surface& from,IV6Amd::Surface& to){
  auto& g=*gpu;VkImageBlit b{};b.srcSubresource=b.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};b.srcOffsets[1]=b.dstOffsets[1]={(int)from.info.extent.width,(int)from.info.extent.height,1};
  const auto a=from.layout,z=to.layout;g.move(from,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);g.move(to,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);g.CmdBlitImage(g.cb,from.image,from.layout,to.image,to.layout,1,&b,VK_FILTER_NEAREST);
  g.move(from,a==VK_IMAGE_LAYOUT_UNDEFINED?VK_IMAGE_LAYOUT_GENERAL:a);g.move(to,z==VK_IMAGE_LAYOUT_UNDEFINED?VK_IMAGE_LAYOUT_GENERAL:z);
 }
 // The card may be FLIGHT pictures behind, not more.
 bool ready(UINT s){
  if(fence->GetCompletedValue()>=slotAt[s])return true;LARGE_INTEGER a,b,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);
  HANDLE e=CreateEventW(nullptr,FALSE,FALSE,nullptr);fence->SetEventOnCompletion(slotAt[s],e);const DWORD r=WaitForSingleObject(e,4000);CloseHandle(e);QueryPerformanceCounter(&b);waited+=double(b.QuadPart-a.QuadPart)*1000/f.QuadPart;
  return !r||fail("the card did not answer");
 }
 void drain(){if(gpu)gpu->finish();if(queue&&fence&&fence->GetCompletedValue()<value){HANDLE e=CreateEventW(nullptr,FALSE,FALSE,nullptr);fence->SetEventOnCompletion(value,e);WaitForSingleObject(e,2000);CloseHandle(e);}}
 void drop(Shared& s){if(!gpu)return;if(s.v.image)gpu->DestroyImage(gpu->d,s.v.image,nullptr);if(s.v.mem)gpu->FreeMemory(gpu->d,s.v.mem,nullptr);s.v.image={};s.v.mem={};s.r.Reset();}
 ~Card(){drain();if(gpu&&line)DestroySemaphore(gpu->d,line,nullptr);gpu.reset();rt.loaded=false;}
};
}
