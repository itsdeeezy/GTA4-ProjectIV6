#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace IV6Amd {
// Only jittered world viewports. Never center a HUD, shadow tile, screen pass,
// already-centered origin, or a viewport from a different render size.
struct SceneOrigin {
 static constexpr std::uint64_t unset=~std::uint64_t{0};
 static inline std::atomic<std::uint64_t> target{0},first{unset};
 static inline bool reported=true; // owner-thread only
 static void begin(unsigned w,unsigned h,bool enable){
  target.store((std::uint64_t(enable)<<63)|(std::uint64_t(w)<<32)|h,std::memory_order_relaxed);
  first.store(unset,std::memory_order_relaxed);
  reported=false;
 }
 static bool legacy(float left,float top){
  return left>=.48f&&left<=.501f&&top>=.48f&&top<=.501f;
 }
 static void center(VkViewport& v){
  const auto cfg=target.load(std::memory_order_relaxed);
  if(v.width!=float((cfg>>32)&0x7fffffffu))return;
  const float h=float(unsigned(cfg));
  if(v.height!=-h&&v.height!=h)return;
  const float left=v.x,top=v.height<0?v.y+v.height:v.y;
  if(!(left>=-.501f&&left<=.501f&&top>=-.501f&&top<=.501f))return;
  if(first.load(std::memory_order_relaxed)==unset){
   float origin[]={left,top};
   std::uint64_t packed;
   std::memcpy(&packed,origin,sizeof packed);
   first.store(packed,std::memory_order_relaxed);
  }
  if((cfg>>63)&&legacy(left,top)){
   v.x=0.f;v.y=v.height<0?h:0.f;
  }
 }
 static void report(FILE* out){
  if(reported||!out)return;
  const auto packed=first.load(std::memory_order_relaxed);
  if(packed==unset)return;
  reported=true;
  const auto cfg=target.load(std::memory_order_relaxed);
  float origin[2];std::memcpy(origin,&packed,sizeof packed);
  fprintf(out,"[IV6 edge] render=%ux%u scene_origin=%.6f,%.6f enabled=%u centered=%u\n",
    unsigned(cfg>>32)&0x7fffffffu,unsigned(cfg),origin[0],origin[1],unsigned(cfg>>63),
    unsigned((cfg>>63)&&legacy(origin[0],origin[1])));
  fflush(out);
 }
};
}

