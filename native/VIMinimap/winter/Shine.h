#pragma once
// The sky in glass and polished metal (FusionFix; Remix traces its own). Once a frame the game draws the city round the player into one small picture, REFLECTION_MAP_COLOUR,
// in light values without an upper limit, and every window, lamp post, car and piece of chrome adds that picture to its own colour. Under a closed winter sky the
// sky in it is so bright that glass ran over into pure white, with the torn edges of the coarse houses in it. Here the picture is taken before the first
// thing of the world is drawn: what is bright is bent below a ceiling (houses keep their place under it), and it is made a little softer.
// VIWinter.ini SkyInGlass / winter_tune refl= : the ceiling, in eighths of the game's light (a closed sky is 22 to 30, a grey wall 1 to 5); 1 = as the game has it. By night nothing is taken from lamps and lit windows.
namespace Shine {
static IDirect3DTexture9* half=nullptr;static IDirect3DVertexShader9* vsh=nullptr;static IDirect3DPixelShader9 *pin=nullptr,*pout=nullptr;static bool bad=false;static UINT wide=0;static double ms=0;static int times=0;
static const char* const VS_FLAT="float4 k:register(c0);struct O{float4 p:POSITION;float2 u:TEXCOORD0;};O main(float4 p:POSITION){O o;o.p=float4(p.xy+k.xy,0,1);o.u=float2(p.x*.5+.5,.5-p.y*.5);return o;}";
// Alpha says that a picture has been through here: when the game keeps one for a second frame it is not bent and blurred again.
static const char* const PS_BEND=R"(
sampler2D s:register(s0);float4 k:register(c0);                // one texel of the source, ceiling
float4 main(float2 u:TEXCOORD0):COLOR0{
 float3 sum=0;float done=1;
 for(int y=0;y<4;y++)for(int x=0;x<4;x++){float4 c=tex2Dlod(s,float4(u+k.xy*(float2(x,y)-1.5),0,0));done=min(done,step(abs(c.a-.6103515625),.0004));
  c.rgb=max(c.rgb,0);float L=dot(c.rgb,float3(.3,.59,.11)),knee=k.z*.45,room=k.z-knee,to=L<knee?L:knee+room*(1-exp(-(L-knee)/room));
  sum+=lerp(c.rgb*(to/max(L,.0001)),to*float3(.975,.995,1.03),saturate((L-knee)/max(k.z,.01))*.7);}      // a closed sky is grey
 return float4(sum/16,done);})";
static const char* const PS_SOFT=R"(
sampler2D s:register(s0);float4 k:register(c0);                // one texel of the source times the width of the blur
float4 main(float2 u:TEXCOORD0):COLOR0{
 float4 c=tex2Dlod(s,float4(u,0,0));clip(.5-c.a);float3 sum=c.rgb*.25;
 for(int i=-1;i<2;i+=2){sum+=.125*(tex2Dlod(s,float4(u+float2(k.x*i,0),0,0)).rgb+tex2Dlod(s,float4(u+float2(0,k.y*i),0,0)).rgb);for(int j=-1;j<2;j+=2)sum+=.0625*tex2Dlod(s,float4(u+k.xy*float2(i,j),0,0)).rgb;}
 return float4(sum,.6103515625);})";
static bool program(IDirect3DDevice9* d){
 if(vsh&&pin&&pout)return true;if(bad)return false;bad=true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* text[3]={VS_FLAT,PS_BEND,PS_SOFT};
 for(int i=0;i<3;i++){ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(text[i],strlen(text[i]),"shine",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&b,&e))){Log("winter glass: %s",e?(const char*)e->GetBufferPointer():"?");return false;}
  const HRESULT hr=i?d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),i==1?&pin:&pout):d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vsh);b->Release();if(FAILED(hr))return false;}
 bad=false;return true;
}
static float ceiling(){
 if(T_refl<0){char s[16]="";GetPrivateProfileStringA("Winter","SkyInGlass",".35",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());T_refl=std::max(.02f,std::min(1.f,float(atof(s))));Log("sky in glass: ceiling %.2f",T_refl);}
 return T_refl;
}
static float loose(WORD h){const int e=(h>>10)&31;const float m=float(h&1023);return (h&0x8000?-1.f:1.f)*(e?ldexpf(1+m/1024,e-15):ldexpf(m,-24));}
// winter_tune reflsay=1 (tests): what the game put into the picture, as numbers and as a small drawing in the log
static void say(IDirect3DDevice9* d,UINT n){
 static DWORD last=0;if(GetTickCount()-last<4000)return;last=GetTickCount();IDirect3DSurface9 *a=nullptr,*m=nullptr;half->GetSurfaceLevel(0,&a);
 if(SUCCEEDED(Raw::of(d)->CreateOffscreenPlainSurface(n,n,D3DFMT_A16B16G16R16F,D3DPOOL_SYSTEMMEM,&m,nullptr))&&SUCCEEDED(d->GetRenderTargetData(a,m))){D3DLOCKED_RECT r;
  if(SUCCEEDED(m->LockRect(&r,nullptr,D3DLOCK_READONLY))){std::vector<float> v;float done=0;P c={};auto at=[&](UINT x,UINT y){const WORD* q=(const WORD*)((BYTE*)r.pBits+y*r.Pitch)+4*x;done+=loose(q[3]);const P o={loose(q[0]),loose(q[1]),loose(q[2])};c=c+o;return o.x*.3f+o.y*.59f+o.z*.11f;};
   for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++)v.push_back(at(x,y));const float all=float(n*n);const P mean=c*(1/all);const float old=done/all;std::vector<float> s=v;std::sort(s.begin(),s.end());
   Log("sky in glass, the game's picture: light at 5/25/50/75/95/99 %% = %.3f %.3f %.3f %.3f %.3f %.3f, most %.3f, mean colour %.3f %.3f %.3f, night %.2f, seen before %.2f",s[size_t(all*.05f)],s[size_t(all*.25f)],s[size_t(all*.5f)],s[size_t(all*.75f)],s[size_t(all*.95f)],s[size_t(all*.99f)],s.back(),mean.x,mean.y,mean.z,f.night,old);
   static int drawn=0;if(drawn++<6)for(UINT y=0;y<20;y++){char line[50];for(UINT x=0;x<40;x++)line[x]=" .:-=+*#%@"[std::min(9,std::max(0,int(v[size_t((y+.5f)*n/20)*n+size_t((x+.5f)*n/40)]*8)))];line[40]=0;Log("  |%s|",line);}
   m->UnlockRect();}}
 if(m)m->Release();if(a)a->Release();
}
// render thread, at the first draw of the world into the game's G-buffer: the picture is finished, nothing has looked at it yet
// Done as soon as the game takes its hands off the picture: nothing else is bound then. At the first draw of the world its four big targets had to be taken off and put back for it,
// 12 target changes in the middle of the busiest pass where 5 do. The game may come back to the picture several times a frame (once for
// each level): ours follows the last visit, by the number of visits of the two frames before. If that number changes, it is done at the first draw as ever.
static std::unordered_map<IDirect3DSurface9*,bool> known;static IDirect3DTexture9* whose=nullptr;static bool inside=false,busy=false;static int visits=0,visitsWas=0,visitsBefore=0;static LONG visitAt=-1,early=-1;static int soon=0,late=0;
static void calm(IDirect3DDevice9* d);
static void turns(IDirect3DDevice9* d,IDirect3DSurface9* to){      // the game binds another first target
 if(busy||T_glassend<.5f||T_off>.5f||bad||!stamp||dead||!g_exeOk)return;
 if(visitAt!=g_presents){visitAt=g_presents;visitsBefore=visitsWas;visitsWas=visits;visits=0;inside=false;BYTE* rt=*(BYTE**)VA(0x1720FD0);IDirect3DTexture9* tx=rt?*(IDirect3DTexture9**)(rt+0x34):nullptr;
  if(tx!=whose||known.size()>256){whose=tx;visitsWas=visitsBefore=0;known.clear();}}
 if(!whose||!to)return;auto at=known.find(to);if(at==known.end()){IDirect3DTexture9* of=nullptr;if(FAILED(to->GetContainer(IID_IDirect3DTexture9,(void**)&of)))of=nullptr;if(of)of->Release();at=known.emplace(to,of==whose).first;}      // asked once for each target: a pointer to a level need not be the same every time
 const bool is=at->second;
 if(is){if(!inside){inside=true;visits++;if(early==g_presents)early=-1;}return;}      // back again after all: once more at the first draw
 if(inside){inside=false;if(visits==visitsWas&&visitsWas==visitsBefore&&early!=g_presents){busy=true;__try{calm(d);early=g_presents;soon++;}__finally{busy=false;}}}
}
static void atFirstDraw(IDirect3DDevice9* d){if(early==g_presents)return;busy=true;__try{calm(d);late++;}__finally{busy=false;}}
static void calm(IDirect3DDevice9* d){
 const float top=ceiling();if((top>=1&&T_reflsay<.5f)||bad||!g_exeOk||T_off>.5f)return;
 BYTE* rt=*(BYTE**)VA(0x1720FD0);IDirect3DTexture9* tx=rt?*(IDirect3DTexture9**)(rt+0x34):nullptr;if(!tx)return;
 D3DSURFACE_DESC q={};if(FAILED(tx->GetLevelDesc(0,&q))||q.Format!=D3DFMT_A16B16G16R16F||!(q.Usage&D3DUSAGE_RENDERTARGET)||q.Width!=q.Height||q.Width<8||q.Width>4096){static int said=0;if(said++<3)Log("sky in glass: the game's picture is another one (%ux%u format %d), left alone",q.Width,q.Height,int(q.Format));return;}
 if(!program(d))return;const double t0=nowMs();const UINT n=q.Width<128?q.Width:std::min(256u,q.Width/2);      // with the game's lowest setting the whole city is 16 x 16 dots
 if(!half||wide!=n){if(half)half->Release();half=nullptr;wide=n;if(FAILED(Raw::of(d)->CreateTexture(n,n,1,D3DUSAGE_RENDERTARGET,D3DFMT_A16B16G16R16F,D3DPOOL_DEFAULT,&half,nullptr))||!half){bad=true;half=nullptr;return;}
  Log("sky in glass: the game's picture %ux%u, %u levels, usage %x; ours %u",q.Width,q.Height,tx->GetLevelCount(),q.Usage,n);}
 static const D3DRENDERSTATETYPE rs[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_CULLMODE,D3DRS_COLORWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_FILLMODE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE};static const DWORD want[]={0,0,0,0,D3DCULL_NONE,15,0,0,D3DFILL_SOLID,0,0};
 static const D3DSAMPLERSTATETYPE ss[]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE,D3DSAMP_MAXMIPLEVEL};static const DWORD sw[]={D3DTADDRESS_CLAMP,D3DTADDRESS_CLAMP,D3DTEXF_LINEAR,D3DTEXF_LINEAR,D3DTEXF_NONE,0,0};
 constexpr int Nr=sizeof rs/sizeof *rs,Ns=sizeof ss/sizeof *ss;DWORD r0[Nr],s0[Ns];float vc[4],pc[4];D3DVIEWPORT9 vp0;IDirect3DSurface9 *old[4]={},*ds=nullptr;IDirect3DVertexShader9* v0=nullptr;IDirect3DPixelShader9* p0=nullptr;IDirect3DVertexDeclaration9* e0=nullptr;IDirect3DVertexBuffer9* b0=nullptr;IDirect3DBaseTexture9* x0=nullptr;UINT off=0,stride=0;
 for(int i=0;i<4;i++)d->GetRenderTarget(i,&old[i]);d->GetDepthStencilSurface(&ds);d->GetViewport(&vp0);for(int i=0;i<Nr;i++)d->GetRenderState(rs[i],&r0[i]);for(int i=0;i<Ns;i++)d->GetSamplerState(0,ss[i],&s0[i]);d->GetVertexShaderConstantF(0,vc,1);d->GetPixelShaderConstantF(0,pc,1);
 d->GetVertexShader(&v0);d->GetPixelShader(&p0);d->GetVertexDeclaration(&e0);d->GetStreamSource(0,&b0,&off,&stride);d->GetTexture(0,&x0);
 for(int i=1;i<4;i++)if(old[i])d->SetRenderTarget(i,nullptr);d->SetDepthStencilSurface(nullptr);
 for(int i=0;i<Nr;i++)if(r0[i]!=want[i])d->SetRenderState(rs[i],want[i]);for(int i=0;i<Ns;i++)if(s0[i]!=sw[i])d->SetSamplerState(0,ss[i],sw[i]);d->SetVertexShader(vsh);d->SetFVF(D3DFVF_XYZW);
 auto draw=[&](IDirect3DTexture9* to,UINT level,IDirect3DTexture9* from,IDirect3DPixelShader9* ps,float x,float y,float z){IDirect3DSurface9* o=nullptr;if(FAILED(to->GetSurfaceLevel(level,&o))||!o)return;D3DSURFACE_DESC g;o->GetDesc(&g);d->SetTexture(0,nullptr);d->SetRenderTarget(0,o);o->Release();
  D3DVIEWPORT9 v={0,0,g.Width,g.Height,0,1};d->SetViewport(&v);d->SetTexture(0,from);d->SetPixelShader(ps);const float a[4]={-1.f/g.Width,1.f/g.Height,0,0},b[4]={x,y,z,0};d->SetVertexShaderConstantF(0,a,1);d->SetPixelShaderConstantF(0,b,1);
  static const float t[16]={-1,1,0,1,1,1,0,1,-1,-1,0,1,1,-1,0,1};d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,t,16);};
 const float one=(n<q.Width?1.f:.5f)/q.Width,own=1.f/n;
 if(T_reflsay>.5f){draw(half,0,tx,pin,one,one,60000.f);say(d,n);}
 if(top<1){draw(half,0,tx,pin,one,one,top*8+std::max(0.f,4-top*8)*f.night);
  const UINT levels=(q.Usage&D3DUSAGE_AUTOGENMIPMAP)?1:tx->GetLevelCount();for(UINT l=0;l<levels;l++){const float w=own*(l?float(1<<(l-1)):.8f);draw(tx,l,half,pout,w,w,0);}}
 d->SetTexture(0,nullptr);d->SetRenderTarget(0,old[0]);for(int i=1;i<4;i++)if(old[i])d->SetRenderTarget(i,old[i]);d->SetDepthStencilSurface(ds);d->SetViewport(&vp0);if(top<1&&(q.Usage&D3DUSAGE_AUTOGENMIPMAP))tx->GenerateMipSubLevels();
 for(int i=0;i<Nr;i++)if(r0[i]!=want[i])d->SetRenderState(rs[i],r0[i]);for(int i=0;i<Ns;i++)if(s0[i]!=sw[i])d->SetSamplerState(0,ss[i],s0[i]);
 d->SetVertexShaderConstantF(0,vc,1);d->SetPixelShaderConstantF(0,pc,1);d->SetVertexShader(v0);d->SetPixelShader(p0);d->SetVertexDeclaration(e0);d->SetStreamSource(0,b0,off,stride);d->SetTexture(0,x0);
 for(auto* u:old)if(u)u->Release();for(IUnknown* u:{(IUnknown*)ds,(IUnknown*)v0,(IUnknown*)p0,(IUnknown*)e0,(IUnknown*)b0,(IUnknown*)x0})if(u)u->Release();
 ms+=nowMs()-t0;times++;static DWORD told=0;if(GetTickCount()-told>20000){told=GetTickCount();Log("sky in glass: ceiling %.2f, %.3f ms a frame; %d times right after the game, %d at the first draw; the game came to it %d times in the frame before, %zu targets known",top,ms/times,soon,late,visitsWas,known.size());soon=late=0;ms=0;times=0;}
}
static void lose(){known.clear();whose=nullptr;if(half)half->Release();half=nullptr;for(IUnknown* u:{(IUnknown*)vsh,(IUnknown*)pin,(IUnknown*)pout})if(u)u->Release();vsh=nullptr;pin=pout=nullptr;bad=false;}
}
