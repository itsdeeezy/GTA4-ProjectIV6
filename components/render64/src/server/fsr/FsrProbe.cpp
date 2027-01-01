// Hidden, windowed, local DXVK smoke test. No display changes and no game process.
#include "FsrHost.h"
// Frames of 5, 10 and 25 ms. The gap between the two pictures must be half a
// frame, and waiting must not stretch the frame that the next gap is built on.
static bool paceTest(){
 for(double length:{5.,10.,25.}){
  IV6Amd::Pace p;double gap=0;int n=0;
  LARGE_INTEGER next;QueryPerformanceCounter(&next);
  auto until=[&](double ms){LARGE_INTEGER t;next.QuadPart+=LONGLONG(ms*p.freq.QuadPart/1000);do QueryPerformanceCounter(&t);while(t.QuadPart<next.QuadPart);};
  for(int i=0;i<60;i++){
   p.frame();LARGE_INTEGER t;p.wait();QueryPerformanceCounter(&t);
   if(i>30){gap+=p.ms(p.shown,t);++n;}
   next=t;until(length*.4);          // the rest of the frame's own work
  }
  // own work is .4 of the length, so the steady gap is half of that
  const double want=length*.2;gap/=n;
  printf("pace own %.1f ms gap %.2f want %.2f\n",length*.4,gap,want);
  if(std::abs(gap-want)>.35)return false;
 }
 return true;
}
static bool deviceTest(IDirect3DDevice9* d,const wchar_t* folder,IV6Amd::Options settings){
 using namespace IV6Amd;
 Host host;
 if(!host.init(d,settings,folder,stdout,640,360,640,360))return false;
 Texture dist;
 if(!dist.make(d,640,360,D3DFMT_R32F))return false;
 float frame[28]{16278.25f,412.25f,402.25f,24.25f,.05f,1500.f,1,0,0,0,0,1,
   1,0,0,0, 0,1.8f,0,0, 0,0,1.000033f,1, 0,0,-.05000167f,0};
 if(FAILED(d->ColorFill(dist.view.p,nullptr,0xff808080)))return false;
 for(int i=0;i<5;i++){
  Ref<IDirect3DSurface9> dest;
  if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&dest.p)))return false;
  d->ColorFill(dest.p,nullptr,0xff3d5972);
  RECT r{133+i*4,84,238+i*4,265};
  d->ColorFill(dest.p,&r,0xffdd9d5d);
  frame[7]=float(i+1);
  if(FAILED(d->BeginScene()))return false;
  bool worked=host.work(dest.p,dist.tex.p,frame);
  d->EndScene();
  if(!worked){puts("No standalone scene pass");return false;}
  RECT badge{30,20,100,30};
  d->ColorFill(dest.p,&badge,0xff00ddff);
  host.present();
  if(host.failed)return false;
  if(FAILED(d->Present(nullptr,nullptr,nullptr,nullptr)))return false;
  Sleep(9);
 }
 return host.frames==5&&(!settings.frameGen||(host.extra>0&&host.pace.waits>0));
}

// The way the game's renderer uses it: a target of the screen's size is drawn smaller, moved by
// less than a pixel, scaled up by FSR, and the HUD stays sharp on the full picture.
static bool scaleTest(IDirect3DDevice9* d,const wchar_t* folder,int mode){
 using namespace IV6Amd;
 scale.start(d);file.now={mode,0};
 const UINT w=file.now.size(640),h=file.now.size(360);
 if(!scale.begin(d,w,h,stdout))return false;
 IDirect3DTexture9 *col=nullptr,*dist=nullptr,*src=nullptr;
 auto make=[&](D3DFORMAT f,IDirect3DTexture9** x){if(FAILED(d->CreateTexture(640,360,1,D3DUSAGE_RENDERTARGET,f,D3DPOOL_DEFAULT,x,nullptr)))return false;scale.texture(*x,640,360,1,D3DUSAGE_RENDERTARGET,f);return true;};
 if(!make(D3DFMT_A8R8G8B8,&col)||!make(D3DFMT_R32F,&dist)||!make(D3DFMT_A8R8G8B8,&src))return false;
 // the game's full-screen quad: in a vertex buffer, half a pixel of the full picture to the left and up
 Ref<IDirect3DVertexBuffer9> quad;Ref<IDirect3DSurface9> srcS,little;src->GetSurfaceLevel(0,&srcS.p);int mixed=-1;
 {const float ox=-1.f/640,oy=1.f/360,q[4][5]={{-1+ox,1+oy,0,0,0},{1+ox,1+oy,0,1,0},{-1+ox,-1+oy,0,0,1},{1+ox,-1+oy,0,1,1}};void* p=nullptr;
  if(FAILED(d->CreateVertexBuffer(sizeof q,0,D3DFVF_XYZ|D3DFVF_TEX1,D3DPOOL_DEFAULT,&quad.p,nullptr))||FAILED(quad.p->Lock(0,0,&p,0)))return false;memcpy(p,q,sizeof q);quad.p->Unlock();}
 Ref<IDirect3DSurface9> colS,distS,back,shot;
 Ref<IDirect3DSurface9> z;
 col->GetSurfaceLevel(0,&colS.p);dist->GetSurfaceLevel(0,&distS.p);
 d->CreateDepthStencilSurface(640,360,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,FALSE,&z.p,nullptr);scale.surface(z.p,640,360,D3DFMT_D24S8,true);
 d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back.p);
 d->CreateOffscreenPlainSurface(640,360,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&shot.p,nullptr);
 Host host;if(!host.init(d,file.now,folder,stdout,w,h,640,360))return false;
 float frame[28]{16278.25f,412.25f,402.25f,24.25f,.05f,1500.f,1,0,0,0,0,1,
   1,0,0,0, 0,1.8f,0,0, 0,0,1.000033f,1, 0,0,-.05000167f,0};
 struct V{float x,y,z,w;DWORD c;};
 int done=0;
 for(int i=0;i<24;i++){
  scale.zTarget(d,z.p);scale.target(d,0,colS.p);
  D3DVIEWPORT9 vp{0,0,640,360,0,1};scale.setView(d,&vp);
  d->BeginScene();
  scale.target(d,0,srcS.p);scale.setView(d,&vp);scale.wipe(d,0,nullptr,D3DCLEAR_TARGET,0xff000000,1,0);
  {D3DRECT r{320,180,640,360};scale.wipe(d,1,&r,D3DCLEAR_TARGET,0xffffffff,1,0);}
  scale.target(d,0,colS.p);scale.setView(d,&vp);scale.state(D3DRS_ZENABLE,0);d->SetRenderState(D3DRS_ZENABLE,0);d->SetRenderState(D3DRS_LIGHTING,0);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
  d->SetPixelShader(nullptr);d->SetVertexShader(nullptr);scale.fvf(D3DFVF_XYZ|D3DFVF_TEX1);d->SetFVF(D3DFVF_XYZ|D3DFVF_TEX1);d->SetStreamSource(0,quad.p,0,20);scale.bind(d,0,src);
  for(auto k:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})d->SetSamplerState(0,k,D3DTEXF_LINEAR);
  d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
  scale.draw(d,2);d->DrawPrimitive(D3DPT_TRIANGLESTRIP,0,2);
  if(i==23){Ref<IDirect3DSurface9> at;d->GetRenderTarget(0,&at.p);D3DSURFACE_DESC q{};at.p->GetDesc(&q);D3DLOCKED_RECT r{};
   if(SUCCEEDED(d->CreateOffscreenPlainSurface(q.Width,q.Height,q.Format,D3DPOOL_SYSTEMMEM,&little.p,nullptr))&&SUCCEEDED(d->GetRenderTargetData(at.p,little.p))&&SUCCEEDED(little.p->LockRect(&r,nullptr,D3DLOCK_READONLY))){
    mixed=0;for(UINT y=0;y<q.Height;y++)for(UINT x=0;x<q.Width;x++){const int v=((BYTE*)r.pBits)[y*r.Pitch+4*x+1];mixed+=v>4&&v<251;}little.p->UnlockRect();}}
  d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);scale.bind(d,0,nullptr);
  scale.wipe(d,0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff203040,1,0);
  scale.state(D3DRS_ZENABLE,1);d->SetRenderState(D3DRS_ZENABLE,1);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_LIGHTING,0);
  d->SetPixelShader(nullptr);d->SetVertexShader(nullptr);scale.bind(d,0,nullptr);
  const DWORD fvf=D3DFVF_XYZRHW|D3DFVF_DIFFUSE;scale.fvf(fvf);d->SetFVF(fvf);
  // a slanted edge: left of it dark, right of it bright
  V tri[3]={{200,-.5f,.5f,1,0xffe0d0c0},{900,-.5f,.5f,1,0xffe0d0c0},{320,359.5f,.5f,1,0xffe0d0c0}};
  d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,scale.points(d,tri,3,sizeof(V)),sizeof(V));
  scale.fill(d,distS.p,nullptr,0xff808080);
  scale.target(d,0,back.p);
  scale.stretch(d,colS.p,nullptr,back.p,nullptr,D3DTEXF_NONE);
  scale.bind(d,14,dist);
  Ref<IDirect3DSurface9> now;Ref<IDirect3DBaseTexture9> s14;d->GetRenderTarget(0,&now.p);d->GetTexture(14,&s14.p);
  Scale::Item* item=nullptr;frame[7]=float(i+1);
  if(scale.scene(d,item)){
   D3DSURFACE_DESC q{};now.p->GetDesc(&q);
   if(q.Width!=w||q.Height!=h){printf("scene drawn at %ux%u\n",q.Width,q.Height);return false;}
   if(!host.work(now.p,s14.p,frame,item->fullS,scale.phase))return false;
   scale.hud(d);++done;
  }
  // one-pixel HUD lines
  for(int k=0;k<5;k++){D3DRECT r{20+k*2,20,21+k*2,40};scale.wipe(d,1,&r,D3DCLEAR_TARGET,0xffffffff,1,0);}
  d->EndScene();
  if(i==23)d->GetRenderTargetData(back.p,shot.p);
  scale.finish(d);d->Present(nullptr,nullptr,nullptr,nullptr);scale.next(d);Sleep(4);
 }
 D3DLOCKED_RECT r{};if(FAILED(shot.p->LockRect(&r,nullptr,D3DLOCK_READONLY)))return false;
 auto px=[&](int x,int y){return ((BYTE*)r.pBits)[y*r.Pitch+x*4+1];};
 int sharp=0;for(int k=0;k<5;k++)sharp+=px(20+k*2,30)>250&&px(21+k*2,30)<120;
 double worst=0;int width=0;
 for(int y=60;y<300;y+=20){
  double want=200+120.*(y+.5)/360-.5,edge=-1;int soft=0;
  for(int x=150;x<400;x++){int a=px(x,y),b=px(x+1,y);if(edge<0&&b>=128)edge=x+(128.-a)/(b-a?b-a:1);if(a>70&&a<185)++soft;}
  worst=(std::max)(worst,std::abs(edge-want));width=(std::max)(width,soft);
 }
 shot.p->UnlockRect();
 printf("scale mode %d: scene %ux%u, %d upscaled, edge off by %.2f px, %d soft px, HUD lines %d of 5, moved %u, full-screen pass mixes %d px\n",mode,w,h,done,worst,width,sharp,Subpixel::moved.load(),mixed);
 scale.forget(src);scale.forget(col);scale.forget(dist);scale.forget(z.p);
 scale.target(d,0,back.p);scale.zTarget(d,nullptr);d->SetTexture(14,nullptr);scale.end(d);scale.clear();
 col->Release();dist->Release();src->Release();
 return done>=20&&sharp==5&&worst<1.1&&mixed==0;
}

static bool runMotion(IV6Amd::Runtime& rt){
 using namespace IV6Amd;
 Frame f{1280,720,1920,1080};
 f.nearZ=.05f;f.farZ=1500;f.fov=1;f.ms=1000.f/60;
 Gpu gpu(rt);
 Pipeline pipe;
 size_t n=size_t(f.w)*f.h,out=size_t(f.ow)*f.oh;
 if(!gpu.setup(f)||!gpu.host(n*17+8*out))return false;
 float prev=0;int distinct=0;
 for(int k=0;k<12;k++){
  f.jx=(k%2?-.25f:.25f);f.jy=(k%4<2?.32f:-.32f);
  f.reset=(k==0||k==8);
  const int front=300+(k%8)*12;
  for(unsigned y=0;y<f.h;++y)for(unsigned x=0;x<f.w;++x){
   size_t j=size_t(y)*f.w+x;
   const bool bar=x>=front&&x<front+224&&y>=96&&y<624;
   ((uint32_t*)gpu.pixels)[j]=bar?0xff71aee4u:0xff3a271cu;
   ((float*)(gpu.pixels+4*n))[j]=bar?.15f:.01f; // reversed: 1 near, 0 far
   gpu.pixels[16*n+8*out+j]=0;
   auto m=(float*)(gpu.pixels+8*n)+2*j;m[0]=bar&&!f.reset?-12.f:0;m[1]=0;
  }
  if(!gpu.begin())return false;
  gpu.copy(gpu.color,0,false);gpu.copy(gpu.depth,4*n,false);gpu.copy(gpu.motion,8*n,false);gpu.copy(gpu.mask,16*n+8*out,false);
  gpu.move(gpu.up,VK_IMAGE_LAYOUT_GENERAL);gpu.move(gpu.fg,VK_IMAGE_LAYOUT_GENERAL);
  if(!pipe.process(rt,f,gpu.cb))return false;
  gpu.copy(gpu.up,16*n,true);gpu.copy(gpu.fg,16*n+4*out,true);
  if(!gpu.submit()||!gpu.finish())return false;
  auto pos=[&](size_t extra)->float{
   auto line=gpu.pixels+16*n+extra+4*(f.oh/2)*f.ow;
   for(unsigned x=0;x<f.ow;x++)if(line[x*4]>120)return (float)x;
   return -1;
  };
  float a=pos(0),b=pos(4*out);
  printf("source %d upscaled %.1f generated %.1f reset %d\n",front,a,b,(int)f.reset);
  if(std::abs(a-front*1.5f)>4)return false;
  if(!f.reset&&b>prev+2&&b<a-2)++distinct;
  prev=a;
 }
 printf("Valid intermediate positions: %d / 10\n",distinct);
 return distinct>=8;
}

int wmain(int argc,wchar_t** argv) {
 if(argc!=3)return 1;
 setvbuf(stdout,nullptr,_IONBF,0);
 SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
 auto host=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!host)return 2;
 printf("DXVK hook %d\n",(int)IV6Amd::Subpixel::install(host));
 auto fn=(IDirect3D9*(WINAPI*)(UINT))GetProcAddress(host,"Direct3DCreate9");
 auto d3d=fn?fn(D3D_SDK_VERSION):nullptr;
 if(!d3d)return 3;
 HWND window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"IV6 offscreen",
                        WS_POPUP,-1910,20,640,360,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!window)return 4;
 D3DPRESENT_PARAMETERS p{};
 p.Windowed=TRUE;p.hDeviceWindow=window;p.SwapEffect=D3DSWAPEFFECT_DISCARD;
 p.BackBufferWidth=640;p.BackBufferHeight=360;p.BackBufferFormat=D3DFMT_A8R8G8B8;
 p.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 IDirect3DDevice9* d=nullptr;
 HRESULT hr=d3d->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MULTITHREADED,&p,&d);
 fprintf(stdout,"DXVK device result 0x%08x\n",(unsigned)hr);
 int result=5;
 if(SUCCEEDED(hr)&&d){
  IV6Amd::Runtime rt;
  if(rt.init(d,argv[2],stdout)){
   rt.list("Upscaling",FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE);
   rt.list("FrameGeneration",FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION);
   rt.list("FG swapchain",FFX_API_CREATE_CONTEXT_DESC_TYPE_FGSWAPCHAIN_VK);
   bool a=rt.create(false,1280,720,1920,1080);
   bool b=rt.create(true,1280,720,1920,1080);
   result=(a&&b&&runMotion(rt))?0:6;
  }
  rt.close();
  for(int mode=1;mode<=4&&result==0;mode++)if(!scaleTest(d,argv[2],mode))result=9;
  if(result==0&&!paceTest())result=8;
  if(result==0&&(!deviceTest(d,argv[2],{1,1})||!deviceTest(d,argv[2],{0,1})||!deviceTest(d,argv[2],{1,0})))result=7;
  d->Release();
 }
 d3d->Release();DestroyWindow(window);FreeLibrary(host);
 return result;
}
