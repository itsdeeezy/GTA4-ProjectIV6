#pragma once
#include "FsrVulkan.h"
#include <cmath>
#include <array>
#include <cstdint>
namespace IV6Amd {
struct Frame {
 uint32_t w{},h{},ow{},oh{};
 FfxApiResource color{},depth{},motion{},mask{},upscaled{},interpolated{};
 float ms{},jx{},jy{},nearZ{},farZ{},fov{},sharp{};
 bool reset{},done{};      // done: the full-size picture is already there, made by another upscaler
 float eye[3]{},front[3]{0,0,1},up[3]{0,1,0},right[3]{1,0,0};
};
struct Pipeline {
 uint64_t next=1;
 bool interrupted=true;
 bool process(Runtime& rt,Frame& f,VkCommandBuffer cb){
  bool ok=rt.loaded&&cb&&(rt.up||rt.fg)&&f.w&&f.h&&f.ow&&f.oh&&f.color.resource&&f.depth.resource&&f.motion.resource&&
    (!rt.fg||f.interpolated.resource)&&(!rt.up||f.upscaled.resource)&&
    (rt.up||f.done||(f.w==f.ow&&f.h==f.oh))&&
    f.ms>0&&f.ms<250&&f.fov>0&&f.fov<3.14f&&f.nearZ>0&&f.farZ>f.nearZ&&
    std::isfinite(f.jx)&&std::isfinite(f.jy)&&std::isfinite(f.farZ);
  for(auto a:{f.eye,f.front,f.up,f.right})for(int i=0;i<3;i++)ok=ok&&std::isfinite(a[i]);
  if(!ok){interrupted=true;return false;}
  const bool reset=interrupted||f.reset;
  interrupted=true;
  auto check=[&](const char* name,ffxReturnCode_t r){
   if(r)fprintf(rt.log,"Frame %llu %s status %u\n",(unsigned long long)next,name,r);
   return r==0;
  };
  if(rt.up){
   ffxDispatchDescUpscale u{};
   u.header.type=FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
   u.commandList=cb;u.color=f.color;u.depth=f.depth;u.motionVectors=f.motion;u.reactive=f.mask;u.output=f.upscaled;
   u.jitterOffset={f.jx,f.jy};u.motionVectorScale={1,1}; // unjittered current-to-previous pixels
   u.renderSize={f.w,f.h};u.upscaleSize={f.ow,f.oh};u.reset=reset;
   u.frameTimeDelta=f.ms;u.preExposure=1;u.cameraNear=f.nearZ;u.cameraFar=f.farZ;
   u.cameraFovAngleVertical=f.fov;u.viewSpaceToMetersFactor=1;
   u.enableSharpening=f.sharp>0;u.sharpness=f.sharp;u.flags=FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;
   if(!check("upscale",rt.api.Dispatch(&rt.up,&u.header)))return false;
  }
  if(rt.fg){
   ffxConfigureDescFrameGeneration conf{};
   conf.header.type=FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
   conf.frameGenerationEnabled=true;
   conf.flags=FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
   conf.generationRect={0,0,(int)f.ow,(int)f.oh};conf.frameID=next;
   if(!check("fg config",rt.api.Configure(&rt.fg,&conf.header)))return false;
   ffxDispatchDescFrameGenerationPrepareV2 prep{};
   prep.header.type=FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2;
   prep.commandList=cb;prep.frameID=next;prep.depth=f.depth;prep.motionVectors=f.motion;
   prep.renderSize={f.w,f.h};prep.jitterOffset={f.jx,f.jy};prep.motionVectorScale={1,1};
   prep.reset=reset;prep.frameTimeDelta=f.ms;prep.cameraNear=f.nearZ;prep.cameraFar=f.farZ;
   prep.cameraFovAngleVertical=f.fov;prep.viewSpaceToMetersFactor=1;
   for(int k=0;k<3;k++){
    prep.cameraPosition[k]=f.eye[k];prep.cameraUp[k]=f.up[k];
    prep.cameraRight[k]=f.right[k];prep.cameraForward[k]=f.front[k];
   }
   if(!check("fg prepare",rt.api.Dispatch(&rt.fg,&prep.header)))return false;
   // The host resolves the scene before UI. Manual interpolation never owns DXVK's swapchain.
   ffxDispatchDescFrameGeneration gen{};
   gen.header.type=FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
   gen.commandList=cb;gen.frameID=next;gen.numGeneratedFrames=1;gen.reset=reset;
   gen.backbufferTransferFunction=FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
   gen.generationRect=conf.generationRect;gen.minMaxLuminance[0]=.01f;gen.minMaxLuminance[1]=100;
   gen.presentColor=rt.up||f.done?f.upscaled:f.color;gen.outputs[0]=f.interpolated;
   if(!check("fg interpolate",rt.api.Dispatch(&rt.fg,&gen.header)))return false;
  }
  ++next;interrupted=false;return true;
 }
};
}
