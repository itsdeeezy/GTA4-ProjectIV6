#pragma once
#include "FsrD3D.h"
#include "IV6PS.h"
#include "FsrPace.h"
#include "FsrScale.h"
#include "FsrOptions.h"
#include "../rays/Dlss.h"
#include <optional>
namespace IV6Amd {
namespace fs=std::filesystem;
inline fs::path here();
struct Host {
 IDirect3DDevice9* dev{};
 FILE* out{};
 Runtime rt;
 Pipeline pipe;
 Frame f{};
 std::unique_ptr<Gpu> gpu;
 std::unique_ptr<iv6rt::Dlss> dlss;
 bool up=false;      // somebody makes the small picture big: FSR or DLSS
 Texture source,history,depth,depthBefore,found,velocity,mask,output,clean,interpolated,more[2],finalFrame;
 unsigned between=0;      // generated pictures after each real one
 Ref<IDirect3DPixelShader9> ps,agree,edge,overlay;
 Pace pace;
 float previous[28]{};
 unsigned frames=0,extra=0,resets=0,skips=0;
 bool pending=false,failed=false;
 LARGE_INTEGER last{},freq{};
 void stats(){
  if(out){fprintf(out,"AMD submitted=%u additional_present=%u reset=%u skipped=%u paced=%u wait_ms=%.2f graded=%u\n",frames,extra,resets,skips,pace.waits,pace.average(),grades);fflush(out);}
 }
 static float sharpness(int mode){
  static const float by[]={0,.3f,.6f,.7f,.8f};return by[mode];
 }
 bool record(){
  Gpu& g=*gpu;
  Surface a,z,v,m,b,c;
  if(!access(source,a)||!access(depth,z)||!access(velocity,v)||!access(mask,m)||!access(output,b)||(rt.fg&&!access(interpolated,c)))return false;
  transfer(g,a,g.color,false);transfer(g,z,g.depth,false);transfer(g,v,g.motion,false);transfer(g,m,g.mask,false);
  if(rt.up)g.move(g.up,VK_IMAGE_LAYOUT_GENERAL);
  if(rt.fg)g.move(g.fg,VK_IMAGE_LAYOUT_GENERAL);
  if(!pipe.process(rt,f,g.cb))return false;
  transfer(g,b,rt.up?g.up:g.color,true);
  if(rt.fg)transfer(g,c,g.fg,true);
  return true;
 }
 // DLSS makes the big picture on its own way. Generated frames still come from here.
 bool other(const float* now){
  Surface a,z,v,b;
  Surface add[3];for(unsigned i=0;i<dlss->between;i++)if(!access(i?more[i-1]:interpolated,add[i]))return false;
  iv6rt::FrameInfo x;memcpy(x.viewProj,now,64);memcpy(x.prevViewProj,previous+12,64);memcpy(x.eye,f.eye,12);x.nearZ=f.nearZ;x.farZ=f.farZ;x.fovY=f.fov;x.jitterX=f.jx;x.jitterY=f.jy;x.dtMs=f.ms;x.reset=f.reset;
  if(!access(source,a)||!access(depth,z)||!access(velocity,v)||!access(output,b)||!dlss->work(a,z,v,b,add,x,f.right,f.up,f.front))return false;
  if(between&&!dlss->between&&!rt.fg)between=0;
  if(!rt.fg)return true;
  Gpu& g=*gpu;Surface c,q,m;
  if(!g.begin()||!access(interpolated,c)||!access(output,q)||!access(mask,m))return false;
  transfer(g,a,g.color,false);transfer(g,z,g.depth,false);transfer(g,v,g.motion,false);transfer(g,m,g.mask,false);transfer(g,q,g.up,false);
  g.move(g.fg,VK_IMAGE_LAYOUT_GENERAL);
  if(!pipe.process(rt,f,g.cb))return false;
  transfer(g,c,g.fg,true);
  return g.submit();
 }
 ~Host(){
  if(gpu)gpu->finish();
  // Retire DLSS while the D3D9 textures used by its return copies are still alive.
  dlss.reset();
  gpu.reset();rt.close();stats();
 }
 // w x h is the scene as it is drawn, ow x oh the finished picture.
 bool init(IDirect3DDevice9* d,Options modes,const fs::path& folder,FILE* file,unsigned w,unsigned h,unsigned ow,unsigned oh,
           std::unique_ptr<iv6rt::sr_flight::Warmed> prepared={}){
  iv6rt::sr_flight::Timer timer{file,"host initialization"};
  dev=d;out=file;
  if(!out||(!modes.mode&&!modes.frameGen))return false;
  const char* names[]={"off","native AA","quality","balanced","performance"};
  fprintf(out,"IV6 AMD SDK 2.4 / upscaling %s / frame generation %d / %ux%u to %ux%u\n",names[modes.mode],modes.frameGen,w,h,ow,oh);
  // SR-only uses the Dlss Card's own adapter. The second AMD Vulkan
  // workspace and overlay are needed only if fallback/FG was selected.
  const bool srOnly=prepared&&modes.mode&&modes.dlss&&!modes.frameGen;
  ps9::Startup made;
  if(!made.load(d,motionSource,&ps.p,out)||!made.load(d,agreeSource,&agree.p,out)||!made.load(d,edgeSource,&edge.p,out)||
     (!srOnly&&(!made.load(d,uiSource,&overlay.p,out)||!rt.init(d,folder.wstring(),out))))return false;
  iv6rt::sr_flight::elapsed(file,"owner shaders and runtime",timer.since);made.report(out);
  f.w=w;f.h=h;f.ow=ow;f.oh=oh;f.sharp=sharpness(modes.mode);
  if(modes.mode&&modes.dlss&&(!iv6rt::sr_flight::enabled()||prepared)){
   iv6rt::sr_flight::Timer build{file,"owner bridge and DLSS activation"};
   dlss=std::make_unique<iv6rt::Dlss>();
   dlss->warm=std::move(prepared);
   if(!dlss->init(d,folder.wstring().c_str(),(folder.parent_path()/L"IV6_Logs"/L"ngx").wstring().c_str(),w,h,ow,oh,modes.frameGen,out)){fprintf(out,"DLSS: %s. FSR does the work.\n",dlss->why);dlss.reset();}
   else fprintf(out,"DLSS makes the picture\n");
  }
  if(srOnly&&!dlss&&!rt.init(d,folder.wstring(),out))return false;
  f.done=dlss!=nullptr;up=modes.mode!=0;
  if(modes.mode&&!dlss&&!rt.create(false,w,h,ow,oh))return false;
  between=dlss&&dlss->between?dlss->between:modes.frameGen?1:0;
  if(between&&!(dlss&&dlss->between)&&!rt.create(true,w,h,ow,oh))return false;
  for(unsigned i=1;i<between;i++)if(!more[i-1].make(d,ow,oh,D3DFMT_A8R8G8B8))return false;
  if(!srOnly||!dlss)gpu.reset(new Gpu(rt));
  QueryPerformanceFrequency(&freq);
  return (!gpu||gpu->setup(f))&&source.make(d,w,h,D3DFMT_A8R8G8B8)&&history.make(d,w,h,D3DFMT_A8R8G8B8)&&
   depth.make(d,w,h,D3DFMT_R32F)&&depthBefore.make(d,w,h,D3DFMT_R32F)&&found.make(d,w,h,D3DFMT_A16B16G16R16F)&&velocity.make(d,w,h,D3DFMT_G32R32F)&&mask.make(d,w,h,D3DFMT_A8R8G8B8)&&output.make(d,ow,oh,D3DFMT_A8R8G8B8)&&clean.make(d,ow,oh,D3DFMT_A8R8G8B8)&&
   (!between||(interpolated.make(d,ow,oh,D3DFMT_A8R8G8B8)&&finalFrame.make(d,ow,oh,D3DFMT_A8R8G8B8)));
 }
 bool smooth(RenderState& state,Texture& to,Texture& from){
  const float size[4]={(float)f.w,(float)f.h,(float)f.ow,(float)f.oh};
  return state.quad(to.view.p,nullptr,edge.p,velocity.tex.p,from.tex.p,nullptr,size,1,f.ow,f.oh);
 }
 // phase: how far the scene was moved by less than a pixel (Subpixel), 0 = not at all.
 bool work(IDirect3DSurface9* color,IDirect3DBaseTexture9* distance,const float* cur,IDirect3DSurface9* dest=nullptr,unsigned phase=0){
  pending=false;
  if(!dest)dest=color;
  const float ox=f.jx,oy=f.jy;
  f.jx=f.jy=0;
  if(phase)Subpixel::offset(phase,f.jx,f.jy);
  LARGE_INTEGER now;QueryPerformanceCounter(&now);
  f.ms=float(double(now.QuadPart-last.QuadPart)*1000./freq.QuadPart);last=now;
  f.reset=!frames||cur[7]!=previous[7]+1||std::abs(cur[6]-previous[6])>.09f||f.ms>95||f.ms<=0;
  float angle=0,dist=0;
  for(int i=0;i<3;i++){
   f.eye[i]=cur[8+i];float delta=f.eye[i]-previous[8+i];dist+=delta*delta;
   f.front[i]=cur[15+i*4];angle+=f.front[i]*previous[15+i*4];
   f.up[i]=cur[13+i*4];f.right[i]=cur[12+i*4];
  }
  auto norm=[](float* v){
   float len=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);if(len>.0001f)for(int i=0;i<3;i++)v[i]/=len;
  };
  norm(f.right);norm(f.up);norm(f.front);
  f.reset=f.reset||angle<.9f||dist>4||pipe.interrupted;
  if(f.reset){++resets;f.ms=16.67f;}
  f.nearZ=cur[4];f.farZ=cur[5];f.fov=cur[6];
  float data[28]{};
  if(!clipToPrevious(cur+12,(f.reset?cur:previous)+12,data))return false;
  data[16]=(float)f.w;data[17]=(float)f.h;data[18]=f.nearZ;data[19]=f.farZ;
  data[20]=f.jx/f.w;data[21]=f.jy/f.h;data[22]=ox/f.w;data[23]=oy/f.h;
  data[24]=f.reset?1.f:0.f;data[25]=phase?1.f:0.f;
  // Depth still comes from the game. Read the same neighbour as Subpixel::fill on a cleared edge.
  data[26]=Subpixel::corner[0]>.5001f?1.5f/f.w:0.f;data[27]=Subpixel::corner[1]>.5001f?1.5f/f.h:0.f;
  if(FAILED(dev->StretchRect(color,nullptr,source.view.p,nullptr,D3DTEXF_NONE)))return false;
  Subpixel::fill(dev,color,source.view.p);
  {
   RenderState state(dev);
   if(!state.quad(depth.view.p,found.view.p,ps.p,distance,source.tex.p,
                  f.reset?source.tex.p:history.tex.p,data,7,f.w,f.h,mask.view.p,depthBefore.tex.p)||
      !state.quad(velocity.view.p,mask.view.p,agree.p,found.tex.p,source.tex.p,
                  f.reset?source.tex.p:history.tex.p,data,7,f.w,f.h,nullptr,depth.tex.p))return false;
  }
  (rt.adapter?rt.adapter:dlss->rt.adapter)->FlushRenderingCommands();
  if(dlss){if(!other(cur+12))return false;pipe.interrupted=false;}
  else if(!gpu->begin()||!record()||!gpu->submit())return false;
   if(up){
   {RenderState state(dev);if(!smooth(state,clean,output))return false;}
   if(FAILED(dev->StretchRect(clean.view.p,nullptr,dest,nullptr,D3DTEXF_NONE)))return false;
  }
  std::swap(source.tex.p,history.tex.p);
  std::swap(source.view.p,history.view.p);
  std::swap(depth.tex.p,depthBefore.tex.p);
  std::swap(depth.view.p,depthBefore.view.p);
  pending=between&&!f.reset;evened=false;
#ifdef IV6_RAYS_LIVE
  after.clear();if(pending&&frames%30==0)capture=GetFileAttributesW((here().parent_path()/L"IV6_Logs"/L"fgcap.txt").c_str())!=INVALID_FILE_ATTRIBUTES;
#endif
  memcpy(previous,cur,sizeof previous);
  if(++frames==1||frames%300==0)stats();
  return true;
 }
 // FusionFix gives the whole picture, HUD and all, another gamma at the very end (Console gamma). The scene without HUD and the
 // generated pictures get the same pass: otherwise every pixel would look like HUD, and the generated pictures like the real one.
 bool evened=false;unsigned grades=0;
 template<class F> void grade(UINT prims,F&& again){
  if(!pending||evened||failed||prims>2)return;
  Ref<IDirect3DBaseTexture9> in;Ref<IDirect3DSurface9> to;D3DSURFACE_DESC a{},b{};D3DVIEWPORT9 v{};
  if(FAILED(dev->GetTexture(0,&in.p))||!in.p||in.p->GetType()!=D3DRTYPE_TEXTURE||FAILED(((IDirect3DTexture9*)in.p)->GetLevelDesc(0,&a))||!(a.Usage&D3DUSAGE_RENDERTARGET)||
     FAILED(dev->GetRenderTarget(0,&to.p))||!to.p||FAILED(to.p->GetDesc(&b))||FAILED(dev->GetViewport(&v)))return;
  if(a.Width!=f.ow||a.Height!=f.oh||b.Width!=f.ow||b.Height!=f.oh||v.Width!=f.ow||v.Height!=f.oh)return;
  DWORD blend=0;RECT cut{};
  if(FAILED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend))||FAILED(dev->GetScissorRect(&cut))){
   pending=false;skips+=between;return;
  }
  if(blend)return;
  // From this point a failed operation may leave a mix of graded and
  // ungraded images. Discard only these extras, preserving normal present.
  auto reject=[&]{pending=false;skips+=between;};
  // The last smoothing belongs before the gamma, as it does for the real picture.
  if(up){RenderState state(dev);for(unsigned k=0;k<between;k++){Texture& m=k?more[k-1]:interpolated;if(!smooth(state,output,m)||FAILED(dev->StretchRect(output.view.p,nullptr,m.view.p,nullptr,D3DTEXF_NONE))){reject();return;}}}
  Texture* all[4]={up?&clean:&output,&interpolated,&more[0],&more[1]};bool ok=true;
  for(unsigned k=0;k<=between&&ok;k++){
   ok=SUCCEEDED(dev->SetRenderTarget(0,finalFrame.view.p))&&SUCCEEDED(dev->SetViewport(&v))&&SUCCEEDED(dev->SetTexture(0,all[k]->tex.p));if(ok)ok=SUCCEEDED(again());
   ok=ok&&SUCCEEDED(dev->StretchRect(finalFrame.view.p,nullptr,all[k]->view.p,nullptr,D3DTEXF_NONE));}
  // Attempt each restore even if an earlier call failed.
  if(FAILED(dev->SetRenderTarget(0,to.p)))ok=false;
  if(FAILED(dev->SetViewport(&v)))ok=false;
  if(FAILED(dev->SetScissorRect(&cut)))ok=false;
  if(FAILED(dev->SetTexture(0,in.p)))ok=false;
  if(!ok){reject();return;}
  evened=true;grades++;
 }
#ifdef IV6_RAYS_LIVE
 // Workshop: IV6_Logs\\fgcap.txt asks for the pictures of one frame, and for what was drawn after the scene was handed over.
 struct After {UINT prims;DWORD vw,vh;const void* ps;char kind;};std::vector<After> after;bool capture=false;
 void drawn(char kind,UINT prims){if(!capture||!pending)return;D3DVIEWPORT9 v{};dev->GetViewport(&v);Ref<IDirect3DPixelShader9> q;dev->GetPixelShader(&q.p);after.push_back({prims,v.Width,v.Height,q.p,kind});}
 void keep(IDirect3DSurface9* s,const wchar_t* name){
  D3DSURFACE_DESC q{};Ref<IDirect3DSurface9> m;if(FAILED(s->GetDesc(&q))||FAILED(dev->CreateOffscreenPlainSurface(q.Width,q.Height,q.Format,D3DPOOL_SYSTEMMEM,&m.p,nullptr))||FAILED(dev->GetRenderTargetData(s,m.p)))return;
  D3DLOCKED_RECT b{};if(FAILED(m.p->LockRect(&b,nullptr,D3DLOCK_READONLY)))return;FILE* g=nullptr;_wfopen_s(&g,(here().parent_path()/L"IV6_Logs"/name).c_str(),L"wb");
  if(g){unsigned char h[18]{};h[2]=2;h[12]=q.Width&255;h[13]=q.Width>>8;h[14]=q.Height&255;h[15]=q.Height>>8;h[16]=32;h[17]=0x28;fwrite(h,1,18,g);for(UINT y=0;y<q.Height;y++)fwrite((char*)b.pBits+y*b.Pitch,4,q.Width,g);fclose(g);}m.p->UnlockRect();}
#endif
 // Show the generated scene with the current HUD first, then hand the intact
 // real frame back to the normal DXVK present. Never change the display mode.
 void present(IDirect3DSwapChain9* chain=nullptr,const RECT* src=nullptr,const RECT* dst=nullptr,
              HWND wnd=nullptr,const RGNDATA* dirty=nullptr,DWORD flags=0){
  if(failed||!between)return;
  pace.frame();
  if(!pending)return;
  pending=false;
  // Never replay partial dirty regions.
  if(dirty||(flags&~(D3DPRESENT_DONOTWAIT|D3DPRESENT_FORCEIMMEDIATE))){++skips;return;}
  Ref<IDirect3DSurface9> back;
  if(FAILED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back.p))||
     FAILED(dev->StretchRect(back.p,nullptr,finalFrame.view.p,nullptr,D3DTEXF_NONE))){++skips;return;}
#ifdef IV6_RAYS_LIVE
  const bool saving=capture&&!after.empty();if(saving){keep((up?clean:output).view.p,L"fg_scene.tga");keep(finalFrame.view.p,L"fg_final.tga");keep(interpolated.view.p,L"fg_made.tga");fprintf(out,"after the scene: %zu draws\n",after.size());for(auto& a:after)fprintf(out,"  %c prims %u view %lux%lu shader %p\n",a.kind,a.prims,a.vw,a.vh,a.ps);}
#endif
  const bool sync=synced(chain);
  bool shown=false;
  for(unsigned k=0;k<between&&!failed;k++){
  Texture& made=k?more[k-1]:interpolated;bool ready=false;
  if(k&&FAILED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back.fresh()))){++skips;break;}
  if(SUCCEEDED(dev->BeginScene())){
   {
    RenderState state(dev);
    // The generated picture gets the same smooth edges, or they would flicker between the two.
    ready=(!up||evened||smooth(state,output,made))&&
     state.quad(back.p,nullptr,overlay.p,finalFrame.tex.p,up?clean.tex.p:output.tex.p,up&&!evened?output.tex.p:made.tex.p,nullptr,0,f.ow,f.oh);
   }
   if(FAILED(dev->EndScene()))ready=false;
#ifdef IV6_RAYS_LIVE
   if(saving&&ready&&!k){keep(back.p,L"fg_shown.tga");capture=false;after.clear();fflush(out);_wremove((here().parent_path()/L"IV6_Logs"/L"fgcap.txt").c_str());}
#endif
  }
  if(ready){
   HRESULT hr=chain?chain->Present(src,dst,wnd,nullptr,flags):dev->Present(src,dst,wnd,nullptr);
   if(hr==D3D_OK){++extra;shown=true;}
   else if(hr==D3DERR_WASSTILLDRAWING)++skips;
   else {failed=true;fprintf(out,"Extra presentation rejected\n");}
  }else ++skips;
  // With V-Sync the display queue already separates the pictures.
  if(shown&&!sync)pace.wait(k+1,between+1);
  }
  Ref<IDirect3DSurface9> current;
  if(FAILED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&current.p))||
     FAILED(dev->StretchRect(finalFrame.view.p,nullptr,current.p,nullptr,D3DTEXF_NONE))){
    failed=true;fprintf(out,"Real-frame presentation unavailable\n");
  }
 }
 bool synced(IDirect3DSwapChain9* chain){
  Ref<IDirect3DSwapChain9> first;
  if(!chain&&FAILED(dev->GetSwapChain(0,&first.p)))return false;
  D3DPRESENT_PARAMETERS p{};
  return SUCCEEDED((chain?chain:first.p)->GetPresentParameters(&p))&&p.PresentationInterval!=D3DPRESENT_INTERVAL_IMMEDIATE;
 }
};
// The plug-in marks its scene packet with these four values.
inline bool tagged(const float* p){return p&&p[0]==16278.25f&&p[1]==412.25f&&p[2]==402.25f&&p[3]==24.25f;}
namespace flight=iv6rt::sr_flight;
inline flight::One<flight::Warmed> srPool;
inline std::unique_ptr<flight::Warmed> prepared;
inline Options active;
inline bool switching=false;
inline IDirect3DDevice9* currentDevice=nullptr; // identity only, never handed to a worker
inline std::unique_ptr<Host> player;
inline Scale scale;
inline OptionFile file;
inline bool broken=false;      // the card or the driver cannot do it: the original picture stays
inline fs::path here(){
 wchar_t exe[32768]{};
 return GetModuleFileNameW(nullptr,exe,32768)?fs::path(exe).parent_path():fs::path();
}
inline FILE* book(){
 static FILE* f=[]{
  FILE* g=nullptr;
  g=_wfsopen((here().parent_path()/L"IV6_Logs"/L"iv6_fsr.log").c_str(),L"w",0x20);
  if(!g)_wfopen_s(&g,L"NUL",L"w");
  return g;
 }();
 return f;
}

// DXVK queries stay on the D3D9 owner. An empty key never guesses adapter zero.
inline bool adapterKey(IDirect3DDevice9* d,uint64_t& value){
 Ref<Adapter> dx;
 if(FAILED(d->QueryInterface(__uuidof(Adapter),(void**)&dx.p))||!dx.p)return false;
 VkInstance instance{};VkPhysicalDevice physical{};VkDevice dev{};
 dx.p->GetVulkanHandles(&instance,&physical,&dev);
 auto vulkan=GetModuleHandleW(L"vulkan-1.dll");
 if(!physical||!vulkan)return false;
 auto props=(PFN_vkGetPhysicalDeviceProperties2)GetProcAddress(vulkan,"vkGetPhysicalDeviceProperties2");
 if(!props)return false;
 VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
 VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};p.pNext=&id;
 props(physical,&p);
 if(!id.deviceLUIDValid||p.properties.vendorID!=0x10de)return false;
 memcpy(&value,id.deviceLUID,sizeof value);return true;
}
inline void retire(){
 // Finish both queues and release any FG handle before an SR owner can shut
 // down NGX. Keep only the independent feature and its device, no DXVK images.
 std::unique_ptr<flight::Warmed> item=std::move(prepared);
 if(player&&player->dlss&&player->dlss->warm&&!player->failed)
  item=std::move(player->dlss->warm);
 player.reset();
 if(item){
  auto key=item->key;
  if(SUCCEEDED(item->device->GetDeviceRemovedReason())&&srPool.keep(key,item))
   fprintf(book(),"[SR switch] parked %ux%u -> %ux%u\n",key.w,key.h,key.ow,key.oh);
 }
}
inline void applyMode(IDirect3DDevice9* d,Options next){
 flight::Timer timer{next.mode?book():nullptr,"owner apply"};
 switching=false;active=next;
 if(!next.mode||broken){scale.end(d);return;}
 if(!scale.begin(d,next.size(scale.W),next.size(scale.H),book())){
  scale.end(d);active={};return;
 }
 fprintf(book(),"Scene %ux%u of %ux%u, sub-pixel movement %s\n",scale.w,scale.h,scale.W,scale.H,Subpixel::ready?"ready":"not available");fflush(book());
}
inline flight::Key wanted{};
inline flight::Clock::time_point requested{};
inline void activate(IDirect3DDevice9* d){
 if(!switching||d!=currentDevice||broken)return;
 const auto status=srPool.probe(wanted);
 if(status==flight::Status::pending){
  if(flight::Clock::now()-requested<std::chrono::seconds(60))return;
  // Do not cancel a vendor call. Leave its resources owned by the worker.
  fprintf(book(),"[SR switch] preparation exceeded 60s, using FSR until a new request\n");
  retire();auto fallback=file.now;fallback.dlss=0;applyMode(d,fallback);return;
 }
 if(status==flight::Status::missing){
  const auto folder=here();
  const auto cache=folder.parent_path()/L"IV6_Logs"/L"ngx";
  FILE* log=book();
  fprintf(log,"[SR switch] preparing %ux%u -> %ux%u model=%u\n",wanted.w,wanted.h,wanted.ow,wanted.oh,wanted.model);fflush(log);
  if(srPool.start(wanted,[path=folder.wstring(),data=cache.wstring(),log](flight::Key key){
    auto item=std::make_unique<flight::Warmed>();item->key=key;
    if(!item->prepare(path,data,log))item.reset();
    return item;
  }))return;
 }
 // Reached only between frames, after a successful join or creation failure.
 // The old FSR session was still rendering while we waited.
 retire();
 if(status==flight::Status::ready)prepared=srPool.take(wanted);
 auto next=file.now;
 if(!prepared){next.dlss=0;fprintf(book(),"[SR switch] prepare failed, FSR fallback\n");}
 else fprintf(book(),"[SR switch] adopting completed feature\n");
 flight::elapsed(book(),"request to handoff (includes asynchronous time)",requested);
 applyMode(d,next);
}
inline void configure(IDirect3DDevice9* d){
 const auto next=file.now;
 switching=false;
 if(!flight::enabled()){
  player.reset();applyMode(d,next);return;
 }
 if(!next.mode||!next.dlss||broken){
  retire();srPool.forgetFailure();applyMode(d,next);return;
 }
 if(!scale.W||!scale.H||!adapterKey(d,wanted.adapter)){
  retire();auto fallback=next;fallback.dlss=0;applyMode(d,fallback);return;
 }
 // NGX is process-global. During a change from one DLSS mode to another,
 // return to native temporarily. A previous FSR mode may continue unmodified.
 if(prepared||(player&&player->dlss)){
  retire();active={};scale.end(d);
 }
 wanted.w=next.size(scale.W);wanted.h=next.size(scale.H);wanted.ow=scale.W;wanted.oh=scale.H;
 wanted.model=flight::model();switching=true;requested=flight::Clock::now();
 activate(d);
}
inline void shutdownSR(){
 switching=false;player.reset();prepared.reset();srPool.clear();currentDevice=nullptr;active={};
}
inline void release(IDirect3DDevice9* d){
 if(d==currentDevice)shutdownSR();
 scale.clear();
}
inline void created(IDirect3DDevice9* d){
 if(!file.path[0]){
  const auto ini=(here().parent_path()/L"VIWinter"/L"VIWinter.ini").wstring();
  if(ini.size()<1024)wcscpy_s(file.path,ini.c_str());
  file.poll();
 }
 if(currentDevice)shutdownSR();
 currentDevice=d;scale.start(d);scale.unfiltered();scale.filtering(d,file.now.filter);configure(d);
}
inline void fail(IDirect3DDevice9* d,const char* why){
 fprintf(book(),"%s, original picture retained\n",why);
 broken=true;switching=false;player.reset();prepared.reset();scale.end(d);fflush(book());
}
inline void scene(IDirect3DDevice9* d,const float* data){
 if(broken||!d||!data||(!active.mode&&!active.frameGen)||(player&&(player->dev!=d||player->failed)))return;
 for(unsigned k=4;k<28;k++)if(!std::isfinite(data[k]))return;
 Ref<IDirect3DSurface9> target;
 Ref<IDirect3DBaseTexture9> distance;
 D3DSURFACE_DESC desc{};
 if(FAILED(d->GetTexture(14,&distance.p))||!distance.p||FAILED(d->GetRenderTarget(0,&target.p))||
    !target.p||FAILED(target.p->GetDesc(&desc))||desc.Width<320||desc.Height<180)return;
 UINT ow=desc.Width,oh=desc.Height;
 IDirect3DSurface9* dest=target.p;
 if(scale.on){
  Scale::Item* item=nullptr;
  // The first picture after a menu or a change is still drawn in full and without movement.
  if(!scale.scene(d,item))return;
  dest=item->fullS;ow=scale.W;oh=scale.H;
  if(desc.Width!=scale.w||desc.Height!=scale.h){fail(d,"The scene has an unexpected size");return;}
 }
 if(player&&(player->f.w!=desc.Width||player->f.h!=desc.Height||player->f.ow!=ow||player->f.oh!=oh))player.reset();
 if(!player){
  player=std::make_unique<Host>();
  if(!player->init(d,active,here(),book(),desc.Width,desc.Height,ow,oh,std::move(prepared))){fail(d,"Initialization failed");return;}
 }
 if(!player->work(target.p,distance.p,data,dest,scale.on?scale.phase:0)){player->stats();fail(d,"AMD processing failed");return;}
 if(scale.on)scale.hud(d);
}
#ifdef IV6_RAYS_LIVE
inline void drawn(char kind,UINT prims){if(player)player->drawn(kind,prims);}
#else
inline void drawn(char,UINT){}
#endif
template<class F> inline void grade(UINT prims,F&& again){if(player)player->grade(prims,again);}
inline void skipPresent(IDirect3DDevice9* d){
 if(player&&player->dev==d){player->pending=false;++player->skips;}
}
inline void beforePresent(IDirect3DDevice9* d,IDirect3DSwapChain9* chain,const RECT* src,const RECT* dst,HWND wnd,const RGNDATA* dirty,DWORD flags){
 scale.finish(d);
 if(player&&player->dev==d)player->present(chain,src,dst,wnd,dirty,flags);
}
inline void afterPresent(IDirect3DDevice9* d){
 if(currentDevice!=d)return;
 const auto was=file.now;
 const bool changed=file.poll();
 const auto now=file.now;
 const bool scaleChanged=was.mode!=now.mode||was.frameGen!=now.frameGen||was.dlss!=now.dlss;
 if(changed&&(!flight::enabled()||scaleChanged))configure(d);
 else if(switching)activate(d);
 scale.next(d);scale.filtering(d,file.now.filter);
}
}
