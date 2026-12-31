// QA only, fogprobe=1. Count bright pixels in the upper left of the GAME image
// copied by ambient(), before any snow. Snow953 loses the whole glow in this area.
// No backbuffer readback, flushing or waiting. A cut or movement can also change
// the count, so report only isolated drops with a matching recovery.
namespace FogProbe {
struct Slot { IDirect3DQuery9* q; LONG frame; };
static Slot ring[12]={};
static unsigned head=0,count=0;
static IDirect3DPixelShader9* ps=nullptr;
static LONG last=-1;
static DWORD older=0,prior=0;
static void lose(){
 for(auto& s:ring)if(s.q){s.q->Release();s.q=nullptr;}
 if(ps){ps->Release();ps=nullptr;}
 head=count=0;last=-1;older=prior=0;
}
static void sample(LONG at,DWORD pixels){
 ++PassLog::sum.checks;
 if(at!=last+1)older=prior=0;
 if(older>100&&prior*2<older&&prior*2<pixels&&pixels*4>older*3&&older*4>pixels*3){
  ++PassLog::sum.dim;PassLog::sum.lastDim=last;
 }
 older=prior;prior=pixels;last=at;
}
static void check(IDirect3DDevice9* d){
 while(count){
  Slot& s=ring[head];DWORD pixels=0;
  const HRESULT hr=s.q->GetData(&pixels,sizeof pixels,0);
  if(hr==S_FALSE)break;
  if(hr==S_OK)sample(s.frame,pixels);else ++PassLog::sum.miss;
  head=(head+1)%12;--count;
 }
 if(count==12||!Storm::vscreen){++PassLog::sum.miss;return;}
 Slot& s=ring[(head+count)%12];
 if(!s.q&&FAILED(d->CreateQuery(D3DQUERYTYPE_OCCLUSION,&s.q))){++PassLog::sum.miss;return;}
 if(!ps){
  static const char* source=R"(
 sampler2D city:register(s0);
 float4 main(float2 uv:TEXCOORD0):COLOR0{
  clip(tex2D(city,uv*float2(.4166667,.3333333)).g-40.0/255.0);
  return 0;
 })";
  HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;
  if(cc)Storm::shader(d,cc,source,nullptr,&ps);
  if(lib)FreeLibrary(lib);
  if(!ps){++PassLog::sum.miss;PassLog::probe=0;return;}
 }
 // Last draw before the saved state is restored. No writes to colour or depth.
 D3DVIEWPORT9 probeView={0,0,53,24,0,1};
 if(FAILED(d->SetRenderState(D3DRS_COLORWRITEENABLE,0))||FAILED(d->SetViewport(&probeView))||
    FAILED(d->SetDepthStencilSurface(nullptr))){++PassLog::sum.miss;return;}
 d->SetRenderState(D3DRS_ZENABLE,FALSE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
 d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
 d->SetVertexShader(Storm::vscreen);d->SetFVF(D3DFVF_XYZW);d->SetPixelShader(ps);
 d->SetTexture(0,lighting);d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,0);
 d->SetSamplerState(0,D3DSAMP_MINFILTER,1);d->SetSamplerState(0,D3DSAMP_MAGFILTER,1);
 if(FAILED(s.q->Issue(D3DISSUE_BEGIN))){++PassLog::sum.miss;return;}
 const HRESULT hr=Storm::quadUP(d,-1.f/53,1.f/24);
 if(FAILED(s.q->Issue(D3DISSUE_END))||FAILED(hr)){++PassLog::sum.miss;return;}
 s.frame=g_presents;++count;
}
}
