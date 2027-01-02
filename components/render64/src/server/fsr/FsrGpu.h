#pragma once
#include "FsrDispatch.h"
namespace IV6Amd {
struct Surface {
 VkImage image{}; VkDeviceMemory mem{};
 VkImageCreateInfo info{}; VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
 FfxApiResource resource(bool output){
  return ffxApiGetResourceVK((void*)image,ffxApiGetImageResourceDescriptionVK(image,info,0),
         output?FFX_API_RESOURCE_STATE_UNORDERED_ACCESS:FFX_API_RESOURCE_STATE_COMPUTE_READ);
 }
};
// Alternate command pools on the same ordered DXVK queue. Wait only on reuse.
// The small lab test waits on its own fence for CPU pixel checks.
struct Gpu {
 Runtime& rt;
 VkDevice d;
 VkPhysicalDeviceMemoryProperties heaps{};
 struct Slot {
  VkCommandPool pool{};
  VkCommandBuffer buffer{};
  VkFence fence{};
  bool active=false;
 };
 static constexpr unsigned SLOTS=8;      // ray tracing submits twice a picture and must not wait for the one before
 Slot slots[SLOTS]{};
 unsigned turn=0;
 VkCommandBuffer cb{};
 VkDeviceMemory backing{};
 VkBuffer buffer{};
 unsigned char* pixels=nullptr;
 Surface color{},depth{},motion{},mask{},up{},fg{};
 PFN_vkCreateCommandPool CreateCommandPool{};
 PFN_vkDestroyCommandPool DestroyCommandPool{};
 PFN_vkAllocateCommandBuffers AllocateCommandBuffers{};
 PFN_vkBeginCommandBuffer BeginCommandBuffer{};
 PFN_vkEndCommandBuffer EndCommandBuffer{};
 PFN_vkResetCommandPool ResetCommandPool{};
 PFN_vkCreateFence CreateFence{};
 PFN_vkDestroyFence DestroyFence{};
 PFN_vkWaitForFences WaitForFences{};
 PFN_vkResetFences ResetFences{};
 PFN_vkCreateImage CreateImage{};
 PFN_vkDestroyImage DestroyImage{};
 PFN_vkGetImageMemoryRequirements GetImageMemoryRequirements{};
 PFN_vkAllocateMemory AllocateMemory{};
 PFN_vkFreeMemory FreeMemory{};
 PFN_vkBindImageMemory BindImageMemory{};
 PFN_vkCreateBuffer CreateBuffer{};
 PFN_vkDestroyBuffer DestroyBuffer{};
 PFN_vkGetBufferMemoryRequirements GetBufferMemoryRequirements{};
 PFN_vkBindBufferMemory BindBufferMemory{};
 PFN_vkMapMemory MapMemory{};
 PFN_vkUnmapMemory UnmapMemory{};
 PFN_vkCmdCopyBufferToImage CmdCopyBufferToImage{};
 PFN_vkCmdCopyImageToBuffer CmdCopyImageToBuffer{};
 PFN_vkCmdPipelineBarrier CmdPipelineBarrier{};
 PFN_vkQueueSubmit QueueSubmit{};
 PFN_vkCmdBlitImage CmdBlitImage{};
 explicit Gpu(Runtime& r):rt(r),d(r.device.vkDevice){}
 Gpu(const Gpu&)=delete;
 Gpu& operator=(const Gpu&)=delete;
 bool load(){
  if(!(CreateCommandPool=(PFN_vkCreateCommandPool)rt.device.vkDeviceProcAddr(d,"vkCreateCommandPool")))return false;
  if(!(DestroyCommandPool=(PFN_vkDestroyCommandPool)rt.device.vkDeviceProcAddr(d,"vkDestroyCommandPool")))return false;
  if(!(AllocateCommandBuffers=(PFN_vkAllocateCommandBuffers)rt.device.vkDeviceProcAddr(d,"vkAllocateCommandBuffers")))return false;
  if(!(BeginCommandBuffer=(PFN_vkBeginCommandBuffer)rt.device.vkDeviceProcAddr(d,"vkBeginCommandBuffer")))return false;
  if(!(EndCommandBuffer=(PFN_vkEndCommandBuffer)rt.device.vkDeviceProcAddr(d,"vkEndCommandBuffer")))return false;
  if(!(ResetCommandPool=(PFN_vkResetCommandPool)rt.device.vkDeviceProcAddr(d,"vkResetCommandPool")))return false;
  if(!(CreateFence=(PFN_vkCreateFence)rt.device.vkDeviceProcAddr(d,"vkCreateFence")))return false;
  if(!(DestroyFence=(PFN_vkDestroyFence)rt.device.vkDeviceProcAddr(d,"vkDestroyFence")))return false;
  if(!(WaitForFences=(PFN_vkWaitForFences)rt.device.vkDeviceProcAddr(d,"vkWaitForFences")))return false;
  if(!(ResetFences=(PFN_vkResetFences)rt.device.vkDeviceProcAddr(d,"vkResetFences")))return false;
  if(!(CreateImage=(PFN_vkCreateImage)rt.device.vkDeviceProcAddr(d,"vkCreateImage")))return false;
  if(!(DestroyImage=(PFN_vkDestroyImage)rt.device.vkDeviceProcAddr(d,"vkDestroyImage")))return false;
  if(!(GetImageMemoryRequirements=(PFN_vkGetImageMemoryRequirements)rt.device.vkDeviceProcAddr(d,"vkGetImageMemoryRequirements")))return false;
  if(!(AllocateMemory=(PFN_vkAllocateMemory)rt.device.vkDeviceProcAddr(d,"vkAllocateMemory")))return false;
  if(!(FreeMemory=(PFN_vkFreeMemory)rt.device.vkDeviceProcAddr(d,"vkFreeMemory")))return false;
  if(!(BindImageMemory=(PFN_vkBindImageMemory)rt.device.vkDeviceProcAddr(d,"vkBindImageMemory")))return false;
  if(!(CreateBuffer=(PFN_vkCreateBuffer)rt.device.vkDeviceProcAddr(d,"vkCreateBuffer")))return false;
  if(!(DestroyBuffer=(PFN_vkDestroyBuffer)rt.device.vkDeviceProcAddr(d,"vkDestroyBuffer")))return false;
  if(!(GetBufferMemoryRequirements=(PFN_vkGetBufferMemoryRequirements)rt.device.vkDeviceProcAddr(d,"vkGetBufferMemoryRequirements")))return false;
  if(!(BindBufferMemory=(PFN_vkBindBufferMemory)rt.device.vkDeviceProcAddr(d,"vkBindBufferMemory")))return false;
  if(!(MapMemory=(PFN_vkMapMemory)rt.device.vkDeviceProcAddr(d,"vkMapMemory")))return false;
  if(!(UnmapMemory=(PFN_vkUnmapMemory)rt.device.vkDeviceProcAddr(d,"vkUnmapMemory")))return false;
  if(!(CmdCopyBufferToImage=(PFN_vkCmdCopyBufferToImage)rt.device.vkDeviceProcAddr(d,"vkCmdCopyBufferToImage")))return false;
  if(!(CmdCopyImageToBuffer=(PFN_vkCmdCopyImageToBuffer)rt.device.vkDeviceProcAddr(d,"vkCmdCopyImageToBuffer")))return false;
  if(!(CmdPipelineBarrier=(PFN_vkCmdPipelineBarrier)rt.device.vkDeviceProcAddr(d,"vkCmdPipelineBarrier")))return false;
  if(!(QueueSubmit=(PFN_vkQueueSubmit)rt.device.vkDeviceProcAddr(d,"vkQueueSubmit")))return false;
  if(!(CmdBlitImage=(PFN_vkCmdBlitImage)rt.device.vkDeviceProcAddr(d,"vkCmdBlitImage")))return false;
  auto read=(PFN_vkGetPhysicalDeviceMemoryProperties)GetProcAddress(GetModuleHandleW(L"vulkan-1.dll"),"vkGetPhysicalDeviceMemoryProperties");
  if(!read)return false;
  read(rt.device.vkPhysicalDevice,&heaps);
  VkCommandPoolCreateInfo c{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};c.queueFamilyIndex=rt.family;
  for(auto& s:slots){
   if(CreateCommandPool(d,&c,nullptr,&s.pool))return false;
   VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};alloc.commandPool=s.pool;alloc.commandBufferCount=1;
   if(AllocateCommandBuffers(d,&alloc,&s.buffer))return false;
   VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   if(CreateFence(d,&fc,nullptr,&s.fence))return false;
  }
  return true;
 }
 bool allocate(VkMemoryRequirements req,VkMemoryPropertyFlags wanted,VkDeviceMemory& out){
  for(uint32_t i=0;i<heaps.memoryTypeCount;i++)if((req.memoryTypeBits&(1u<<i))&&
      (heaps.memoryTypes[i].propertyFlags&wanted)==wanted){
   VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;a.memoryTypeIndex=i;
   if(!AllocateMemory(d,&a,nullptr,&out))return true;
  }
  return false;
 }
 bool make(Surface& s,uint32_t w,uint32_t h,VkFormat format,bool writable){
  auto& a=s.info;a.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;a.imageType=VK_IMAGE_TYPE_2D;
  a.format=format;a.extent={w,h,1};a.mipLevels=1;a.arrayLayers=1;a.samples=VK_SAMPLE_COUNT_1_BIT;
  a.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
  if(writable)a.usage|=VK_IMAGE_USAGE_STORAGE_BIT;
  if(CreateImage(d,&a,nullptr,&s.image))return false;
  VkMemoryRequirements req{};GetImageMemoryRequirements(d,s.image,&req);
  return allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,s.mem)&&!BindImageMemory(d,s.image,s.mem,0);
 }
 bool setup(Frame& f){
  if(!load()||!make(color,f.w,f.h,VK_FORMAT_R8G8B8A8_UNORM,false)||
     !make(depth,f.w,f.h,VK_FORMAT_R32_SFLOAT,false)||!make(motion,f.w,f.h,VK_FORMAT_R32G32_SFLOAT,false)||!make(mask,f.w,f.h,VK_FORMAT_R8_UNORM,false))return false;
  if((rt.up||f.done)&&!make(up,f.ow,f.oh,VK_FORMAT_R8G8B8A8_UNORM,true))return false;
  if(rt.fg&&!make(fg,f.ow,f.oh,VK_FORMAT_R8G8B8A8_UNORM,true))return false;
  f.color=color.resource(false);f.depth=depth.resource(false);f.motion=motion.resource(false);f.mask=mask.resource(false);
  if(rt.up)f.upscaled=up.resource(true);else if(f.done)f.upscaled=up.resource(false);
  if(rt.fg)f.interpolated=fg.resource(true);
  return true;
 }
 bool host(size_t bytes){
  VkBufferCreateInfo a{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  a.size=bytes;a.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if(CreateBuffer(d,&a,nullptr,&buffer))return false;
  VkMemoryRequirements req{};GetBufferMemoryRequirements(d,buffer,&req);
  return allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,backing)&&
         !BindBufferMemory(d,buffer,backing,0)&&!MapMemory(d,backing,0,bytes,0,(void**)&pixels);
 }
 bool retire(Slot& s){
  if(!s.active)return true;
  if(WaitForFences(d,1,&s.fence,VK_TRUE,UINT64_MAX))return false;
  s.active=false;return true;
 }
 bool finish(){bool ok=true;for(auto& s:slots)ok=retire(s)&&ok;return ok;}
 bool begin(){
  Slot& s=slots[turn];
  if(!retire(s)||ResetFences(d,1,&s.fence)||ResetCommandPool(d,s.pool,0))return false;
  cb=s.buffer;
  VkCommandBufferBeginInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};a.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  return !BeginCommandBuffer(cb,&a);
 }
 bool submit(){
  if(EndCommandBuffer(cb))return false;
  VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};s.commandBufferCount=1;s.pCommandBuffers=&cb;
  rt.adapter->LockSubmissionQueue();
  VkResult r=QueueSubmit(rt.queue,1,&s,slots[turn].fence);
  rt.adapter->ReleaseSubmissionQueue();
  if(r!=VK_SUCCESS)return false;
  slots[turn].active=true;
  turn=(turn+1)%SLOTS;
  return true;
 }
 void move(Surface& s,VkImageLayout layout){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.image=s.image;b.oldLayout=s.layout;b.newLayout=layout;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  if(s.layout!=VK_IMAGE_LAYOUT_UNDEFINED)b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
  b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
  CmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
  s.layout=layout;
 }
 void copy(Surface& s,size_t offset,bool receive){
  VkBufferImageCopy region{};region.bufferOffset=offset;region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  region.imageExtent=s.info.extent;
  if(receive){
   move(s,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   CmdCopyImageToBuffer(cb,s.image,s.layout,buffer,1,&region);
  }else{
   move(s,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
   CmdCopyBufferToImage(cb,buffer,s.image,s.layout,1,&region);
   move(s,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
 }
 ~Gpu(){
  finish();
  if(pixels)UnmapMemory(d,backing);
  if(buffer)DestroyBuffer(d,buffer,nullptr);
  if(backing)FreeMemory(d,backing,nullptr);
  for(auto p:{&color,&motion,&mask,&depth,&up,&fg}){
   if(p->image)DestroyImage(d,p->image,nullptr);
   if(p->mem)FreeMemory(d,p->mem,nullptr);
  }
  for(auto& s:slots){
   if(s.fence)DestroyFence(d,s.fence,nullptr);
   if(s.pool)DestroyCommandPool(d,s.pool,nullptr);
  }
 }
};
}
