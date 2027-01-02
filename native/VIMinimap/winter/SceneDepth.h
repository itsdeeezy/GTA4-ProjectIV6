// The distance of what the game itself drew, for snow that must not outlive the thing it lies on (awnings and roofs that are
// not loaded or drawn from far). One full-screen copy a frame; the game's own depth buffer is a readable texture here.
namespace SceneDepth {
static IDirect3DTexture9 *copy=nullptr,*from=nullptr;static IDirect3DSurface9 *target=nullptr,*was=nullptr;static IDirect3DPixelShader9* psh=nullptr;static IDirect3DVertexShader9* vsh=nullptr;
static bool bad=false,fresh=false;static float lens[4]={};
// Official FusionFix brings its own game shaders (update\\common\\shaders, 105 files): nearly every one of them writes the LOGARITHM of the distance
// into the depth buffer, log2(w / near) / log2(far / near), against flickering far away. Everything of ours has the ordinary depth of its projection and
// would lie behind all of the city. So that buffer is turned once a frame into an ordinary one of our own (the same full-screen draw that makes the
// distances), and we draw against that. The FusionFix for RTX and the bare game keep the ordinary depth: there nothing changes.
static bool logs=false;static float logNear=0,logSpan=0;static IDirect3DTexture9 *plainZ=nullptr;static IDirect3DSurface9* plain=nullptr;static IDirect3DPixelShader9* pshLog=nullptr;static LONG made=-1;static bool noPlain=false;
static std::unordered_map<IDirect3DPixelShader9*,bool> writers;
static bool writes(IDirect3DPixelShader9* p){                // does this shader of the game write its own depth with FusionFix's constant c209?
 auto it=writers.find(p);if(it!=writers.end())return it->second;if(writers.size()>4000)writers.clear();bool own=false,lg=false;UINT n=0;
 if(SUCCEEDED(p->GetFunction(nullptr,&n))&&n>8&&n<(1u<<20)){std::vector<DWORD> w(n/4+1);if(SUCCEEDED(p->GetFunction(w.data(),&n)))
  for(size_t i=1,end=n/4;i<end&&(w[i]&0xffff)!=0xffff;){const DWORD t=w[i];if((t&0xffff)==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15,op=t&0xffff;if(i+len>=end)break;
   if(op!=31&&op!=81)for(UINT j=1;j<=len;j++){const DWORD q=w[i+j];if(!(q&0x80000000u))continue;const int type=int((q>>28)&7)|int((q>>8)&0x18);if(j==1&&type==9)own=true;if(j>1&&type==2&&(q&0x7ff)==209)lg=true;}
   i+=1+len;}}
 return writers[p]=own&&lg;
}
// at a draw of the game into its scene, with the camera of this frame in vp
static void look(IDirect3DDevice9* d){
 if(!logs){IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return;const bool own=writes(p);p->Release();if(!own)return;}
 float c[4];if(FAILED(d->GetPixelShaderConstantF(209,c,1))||!(c[3]>.001f&&c[3]<50)||!(c[2]>10&&c[2]<1e7f)||!(fabsf(c[0]*c[3]-1)<.01f))return;
 const float A=vp[2]*vp[3]+vp[6]*vp[7]+vp[10]*vp[11],B=vp[14]-A*vp[15];if(!(fabsf(-B/A/c[3]-1)<.03f))return;      // another camera's
 logNear=c[3];logSpan=float(log2(double(c[2])));if(!logs){logs=true;Log("winter: the game writes logarithmic depth (official FusionFix shaders), near %.3f far %.0f",logNear,logNear*c[2]);}
}
static bool program(IDirect3DDevice9* d){
 if(psh&&vsh&&pshLog)return true;if(bad)return false;
  bad=true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
  const char* text[3]={"float4 at:register(c0);struct O{float4 p:POSITION;float2 u:TEXCOORD0;};O main(float4 p:POSITION){O o;o.p=p;o.u=float2(p.x*.5+.5,.5-p.y*.5)+at.xy;return o;}",
   "sampler2D z:register(s0);float4 lens:register(c0);float4 main(float2 u:TEXCOORD0):COLOR0{float w=1/max((tex2D(z,u).r-lens.x)/lens.y,1e-7);clip(lens.z>0&&w>300?-1:1);return w;}",
   "sampler2D z:register(s0);float4 lens:register(c0);float4 lg:register(c1);void main(float2 u:TEXCOORD0,out float4 c:COLOR0,out float o:DEPTH){float w=lg.x*exp2(tex2D(z,u).r*lg.y);c=w;o=saturate(lens.x+lens.y/w);}"};
  for(int i=0;i<3;i++){ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(text[i],strlen(text[i]),"depth",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&b,&e)))return false;
   HRESULT hr=i?d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),i==1?&psh:&pshLog):d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vsh);b->Release();if(FAILED(hr))return false;}
  bad=false;return true;
}
// what we test our drawing against
static IDirect3DSurface9* ground(){return logs&&plain&&made==g_presents?plain:depth;}
static bool take(IDirect3DDevice9* d){
 fresh=false;if(bad||!depth)return false;
 if(!target){
  if(!program(d))return false;bad=true;
  if(FAILED(Raw::of(d)->CreateTexture(g_bbW,g_bbH,1,D3DUSAGE_RENDERTARGET,D3DFMT_R32F,D3DPOOL_DEFAULT,&copy,nullptr))||!copy){Log("winter scene depth: no target");return false;}
  if(FAILED(copy->GetSurfaceLevel(0,&target))||!target){copy->Release();copy=nullptr;bad=false;return false;}bad=false;
 }
 if(logs&&!plain&&!noPlain){
  const HRESULT hr=Raw::of(d)->CreateTexture(g_bbW,g_bbH,1,D3DUSAGE_DEPTHSTENCIL,(D3DFORMAT)MAKEFOURCC('I','N','T','Z'),D3DPOOL_DEFAULT,&plainZ,nullptr);if(SUCCEEDED(hr)&&plainZ)plainZ->GetSurfaceLevel(0,&plain);
  noPlain=!plain;Log("winter scene depth: an ordinary one beside the game's, %ux%u: %s (%x)",g_bbW,g_bbH,plain?"ready":"unavailable, skipping incompatible depth",hr);
 }
 if(logs&&!plain)return false;
 if(depth!=was||!from){if(from)from->Release();from=nullptr;was=depth;
  if(FAILED(depth->GetContainer(__uuidof(IDirect3DTexture9),(void**)&from)))from=nullptr;static int said=0;if(said++<2)Log("winter scene depth: %s",from?"readable":"not a texture");}
 if(!from)return false;
 // view distance = B/(z-A) for this frame's projection. Both are below zero with a depth that grows with the distance: divided first, limited after
 // (limited first, every distance came out as -1000000 and nothing that asks for it ever did anything).
 const float A=vp[2]*vp[3]+vp[6]*vp[7]+vp[10]*vp[11];lens[0]=A;lens[1]=vp[14]-A*vp[15];lens[2]=1.f/g_bbW;lens[3]=1.f/g_bbH;
 const bool turn=logs&&made!=g_presents,own=logs&&!turn&&plain;                          // first the game's own depth, turned; later in the frame ours, with our snow in it
 // The second time the exact distances of the first stay where they are beyond 300 m: nothing of ours is worth it there. Worked out again from 24 bits, sky came
 // back a few parts in a thousand nearer or not, by the last digit of this picture's camera. With a moving camera the whole picture flashed.
 // Preserve lens.zw for the motion shader in SceneFocus.
 const float decode[4]={A,lens[1],own?1.f:0.f,0.f};
 const float lg[4]={logNear,logSpan,0,0};
 IDirect3DSurface9* rt=nullptr,*ds=nullptr;if(FAILED(d->GetRenderTarget(0,&rt))||!rt)return false;d->GetDepthStencilSurface(&ds);
 // The second copy follows geometry which read the first one in s5.
 // Never submit a full-screen depth draw to the game target on a failed switch.
 d->SetTexture(5,nullptr);
 auto restore=[&](){
  d->SetTexture(0,nullptr);
  const HRESULT colour=d->SetRenderTarget(0,rt),z=d->SetDepthStencilSurface(ds);
  rt->Release();if(ds)ds->Release();
  return SUCCEEDED(colour)&&SUCCEEDED(z);
 };
 if(FAILED(d->SetDepthStencilSurface(nullptr))||FAILED(d->SetRenderTarget(0,target))||
    (turn&&FAILED(d->SetDepthStencilSurface(plain)))||FAILED(d->SetTexture(0,own?plainZ:from))){
  restore();return false;
 }
 float half[4]={.5f/g_bbW,.5f/g_bbH,0,0};d->SetVertexShader(vsh);d->SetPixelShader(turn?pshLog:psh);d->SetVertexShaderConstantF(0,half,1);d->SetPixelShaderConstantF(0,decode,1);if(turn)d->SetPixelShaderConstantF(1,lg,1);d->SetFVF(D3DFVF_XYZW);
 d->SetSamplerState(0,D3DSAMP_MINFILTER,1);d->SetSamplerState(0,D3DSAMP_MAGFILTER,1);d->SetSamplerState(0,D3DSAMP_MIPFILTER,0);d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(0,D3DSAMP_ADDRESSU,3);d->SetSamplerState(0,D3DSAMP_ADDRESSV,3);
 for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE})d->SetRenderState(s,0);
 if(turn&&plain){d->SetRenderState(D3DRS_ZENABLE,TRUE);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_ZFUNC,D3DCMP_ALWAYS);d->SetRenderState(D3DRS_DEPTHBIAS,0);d->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS,0);}
 d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);
 static const float q[16]={-1,-1,.5f,1,1,-1,.5f,1,-1,1,.5f,1,1,1,.5f,1};
 const HRESULT hr=d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,16);
 fresh=restore()&&SUCCEEDED(hr);
 if(fresh&&turn)made=g_presents;
 return fresh;
}
static void lose(){
 auto off=[](auto*& p){if(p)p->Release();p=nullptr;};off(target);off(copy);off(from);was=nullptr;off(plain);off(plainZ);off(psh);off(pshLog);off(vsh);bad=noPlain=false;made=-1;writers.clear();
}
// Pixel shader constants c8..c11 = projection, c12 = 1 when usable; texture 5.
static void bind(IDirect3DDevice9* d){
 float on[4]={fresh?1.f:0.f,0,0,0};d->SetPixelShaderConstantF(8,vp,4);d->SetPixelShaderConstantF(12,on,1);if(!fresh)return;
 d->SetTexture(5,copy);d->SetSamplerState(5,D3DSAMP_MINFILTER,1);d->SetSamplerState(5,D3DSAMP_MAGFILTER,1);d->SetSamplerState(5,D3DSAMP_MIPFILTER,0);d->SetSamplerState(5,D3DSAMP_SRGBTEXTURE,0);
 d->SetSamplerState(5,D3DSAMP_ADDRESSU,3);d->SetSamplerState(5,D3DSAMP_ADDRESSV,3);
}
}
