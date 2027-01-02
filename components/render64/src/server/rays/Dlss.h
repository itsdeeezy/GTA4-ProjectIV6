#pragma once
// DLSS Super Resolution for the 64-bit renderer. The upscaler's own depth and movement pictures go in,
// the finished picture comes out. On a card without it nothing here starts and FSR does the work.
#include "Card.h"
#include "SrWarm.h"
#include "Gen.h"
#include "Crisp.h"
namespace iv6rt {
struct Dlss : Card {
 UINT ow=0,oh=0;uint64_t frame=0;Sr sr;Gen gen;Crisp crisp;UINT between=0;Shared colour,depth,motion,out,mid[Gen::MOST];      // between: pictures DLSS adds after each real one
 std::unique_ptr<sr_flight::Warmed> warm;
 ~Dlss(){drain();gen.close();sr.close();for(auto* s:{&colour,&depth,&motion,&out})drop(*s);for(auto& s:mid)drop(s);}
 ComPtr<ID3D12QueryHeap> times;ComPtr<ID3D12Resource> ticks;      // test builds: how long the card needs
 double cost(){if(!ticks)return 0;drain();UINT64* t=nullptr;D3D12_RANGE r{0,16};if(FAILED(ticks->Map(0,&r,(void**)&t)))return 0;const double v=double(t[1]-t[0])*1000/hz;ticks->Unmap(0,nullptr);return v;}
 bool begin(UINT s){return SUCCEEDED(alloc[s]->Reset())&&SUCCEEDED(cmd->Reset(alloc[s].Get(),nullptr));}
 bool init(IDirect3DDevice9* dev,const wchar_t* dll,const wchar_t* cache,UINT W,UINT H,UINT OW,UINT OH,UINT add,FILE* file){
  log=file;w=W;h=H;ow=OW;oh=OH;needRays=false;
  if(!open(dev))return false;
  if(!bridge(colour,DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM)||!bridge(depth,DXGI_FORMAT_R32_FLOAT,VK_FORMAT_R32_SFLOAT)||!bridge(motion,DXGI_FORMAT_R16G16_FLOAT,VK_FORMAT_R16G16_SFLOAT)||!bridge(out,DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM,OW,OH))return false;
  crisp.init(d.Get(),out.r.Get(),motion.r.Get());
  #ifdef IV6_RAYS_LIVE
  sr.model=sr_flight::model();
  D3D12_QUERY_HEAP_DESC qh{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,2,0};d->CreateQueryHeap(&qh,IID_PPV_ARGS(&times));buffer(d.Get(),16,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,false,ticks);
  #endif
  if(warm){
   if(!warm->matches(d.Get(),w,h,ow,oh))return fail("cached SR device or dimensions changed");
   warm->feature.restartHistory();
   if(!add)return true; // No native FG creation list required for SR alone.
   if(!begin(0))return fail("DLSS list");
  }else if(!begin(0)||!sr.init(d.Get(),cmd.Get(),dll,w,h,ow,oh,log,cache))return fail("DLSS is not available");
  if(add&&gen.init(cmd.Get(),w,h,ow,oh,log)){between=(std::min)((std::min)(add,gen.most),Gen::MOST);for(UINT i=0;i<between;i++)if(!bridge(mid[i],DXGI_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM,OW,OH))return false;}
  if(FAILED(cmd->Close()))return fail("DLSS list");
  ID3D12CommandList* l[]={cmd.Get()};queue->ExecuteCommandLists(1,l);queue->Signal(fence.Get(),++value);slotAt[0]=value;return ready(0);
 }
 // The pictures are Direct3D 9 textures, already flushed by the caller.
 bool work(IV6Amd::Surface& c,IV6Amd::Surface& z,IV6Amd::Surface& m,IV6Amd::Surface& to,IV6Amd::Surface* add,FrameInfo f,const float* right,const float* up,const float* front){
  const UINT s=UINT(frame%FLIGHT);if(!ready(s)||!gpu->begin())return fail("turn");
  copy(c,colour.v);copy(z,depth.v);copy(m,motion.v);const UINT64 in=++value;if(!submit(0,in))return fail("hand over");
  if(!begin(s))return fail("list");
  const auto R=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,U=D3D12_RESOURCE_STATE_UNORDERED_ACCESS,C=D3D12_RESOURCE_STATE_COMMON;
  D3D12_RESOURCE_BARRIER b[]={turn(colour.r.Get(),C,R),turn(depth.r.Get(),C,R),turn(motion.r.Get(),C,R),turn(out.r.Get(),C,U)};cmd->ResourceBarrier(4,b);
  f.frame=frame;f.slot=s;crisp.look();
  if(times)cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
  const auto started=frame?sr_flight::Clock::time_point{}:sr_flight::Clock::now();
  const bool ok=(warm?warm->feature:sr).evaluate(cmd.Get(),f,colour.r.Get(),depth.r.Get(),motion.r.Get(),crisp.on()?crisp.soft.Get():out.r.Get());
  if(ok&&crisp.on())crisp.work(cmd.Get(),f.reset||!frame);
  else crisp.fresh=true;  // No current history exists if this dispatch was skipped.
  if(!frame)sr_flight::elapsed(log,"first live evaluation recording",started);
  if(times){cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);cmd->ResolveQueryData(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,ticks.Get(),0);}
  if(ok&&between){
   D3D12_RESOURCE_BARRIER g[1+Gen::MOST]{turn(out.r.Get(),U,R)};ID3D12Resource* o[Gen::MOST]{};for(UINT i=0;i<between;i++){o[i]=mid[i].r.Get();g[1+i]=turn(o[i],C,U);}cmd->ResourceBarrier(1+between,g);
   const bool made=gen.work(cmd.Get(),f,right,up,front,out.r.Get(),depth.r.Get(),motion.r.Get(),o,between);
   for(auto& q:g)std::swap(q.Transition.StateBefore,q.Transition.StateAfter);cmd->ResourceBarrier(1+between,g);
   if(!made){fprintf(log,"DLSS frame generation stays off\n");fflush(log);between=0;}      // the real pictures go on
  }
  for(auto& q:b)std::swap(q.Transition.StateBefore,q.Transition.StateAfter);cmd->ResourceBarrier(4,b);
  if(FAILED(cmd->Close()))return fail("close");
  queue->Wait(fence.Get(),in);ID3D12CommandList* l[]={cmd.Get()};queue->ExecuteCommandLists(1,l);const UINT64 done=++value;queue->Signal(fence.Get(),done);slotAt[s]=done;frame++;
  if(!gpu->begin())return fail("turn back");
  if(ok){copy(out.v,to);for(UINT i=0;i<between;i++)copy(mid[i].v,add[i]);}return submit(done,0)&&ok;
 }
};
}
