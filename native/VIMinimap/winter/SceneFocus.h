#pragma once
// FusionFix D3D9. Never infer focus from a camera mode or stale HUD constants.
namespace SceneFocus {
#include "SceneFocus.inc"
enum Kind { Other, Disk, Tent, CoC, Motion };
static Kind pending=Other;
static IDirect3DPixelShader9 *disk=nullptr,*tent=nullptr,*diff=nullptr,*mixPS=nullptr,*panPS=nullptr;
static LONG diskAt=-1,tentAt=-1,focusAt=-1,motionAt=-1;
static float data[9][4]={};
static IDirect3DBaseTexture9 *noise=nullptr,*mask=nullptr;
template<class T> static void drop(T*& p){if(p)p->Release();p=nullptr;}
static void releaseInputs(){drop(noise);drop(mask);}
static Kind identify(IDirect3DPixelShader9* p,UINT n){
 // D3DXAssembleShader of IV6Fix resources 110,113,111. For the five
 // rage_postfx motion variants ignore the RAGE container preceding def c219.
 if(n!=1792&&n!=516&&n!=648&&(n<2492||n>3300))return Other;
 DWORD b[825];if(n%4||FAILED(p->GetFunction(b,&n))||b[0]!=0xffff0300)return Other;
 UINT i=0;
 if(n>1792){
  for(i=1;i+6<n/4;i++)if(b[i]==0x05000051&&b[i+1]==0xa00f00db&&!memcmp(b+i+2,"FusionShader",12))break;
  if(i+6>=n/4)return Other;
 }
 DWORD h=2166136261u;for(UINT j=i;j<n/4;j++)h=(h^b[j])*16777619u;
 if(n==1792&&h==0xbf57619c)return Disk;
 if(n==516&&h==0x03ac951d)return Tent;
 if(n==648&&h==0x3b41250a)return CoC;
 if(i&&(h==0xab856d96||h==0xf8f00598||h==0x09442096||h==0x0e2ca764||h==0xeed3999f))return Motion;
 return Other;
}
static void observe(IDirect3DDevice9* d){
 Kind k=pending;pending=Other;
 if((k==Motion?T_sceneMotion:T_sceneFocus)<=.5f||T_off>.5f||!stamp||!SceneDepth::logs||g_pauseUp||IsRemix())return;
 IDirect3DPixelShader9* p=nullptr;
 if(FAILED(d->GetPixelShader(&p))||!p)return;
 UINT n=0;bool ok=SUCCEEDED(p->GetFunction(nullptr,&n))&&identify(p,n)==k;
 if(ok&&k==Disk){drop(disk);disk=p;diskAt=g_presents;return;}
 if(ok&&k==Tent&&diskAt==g_presents){drop(tent);tent=p;tentAt=g_presents;return;}
 p->Release();if(!ok)return;
 float a[4],b[4],c[4];
 if(k==CoC&&T_sceneFocus>.5f&&tentAt==g_presents&&diskAt==g_presents){
  focusAt=-1;
  if(FAILED(d->GetPixelShaderConstantF(78,data[1],2))||FAILED(d->GetPixelShaderConstantF(210,a,1))||
     FAILED(d->GetVertexShaderConstantF(77,b,1)))return;
  for(int j:{1,2})for(float x:data[j])if(!std::isfinite(x))return;
  if(!(data[1][0]>0&&data[1][2]>0)||(data[2][0]==0&&data[2][2]==0))return;
  if(a[1]!=0&&(!std::isfinite(b[2])||!std::isfinite(b[3])))return;
  data[3][0]=a[1]?b[2]:0;data[3][1]=a[1]?b[3]:0;data[3][2]=a[1]!=0;
  focusAt=g_presents;
 }
 if(k==Motion&&T_sceneMotion>.5f){
  motionAt=-1;releaseInputs();
  if(FAILED(d->GetPixelShaderConstantF(222,a,1))||!(a[3]>0)||
     FAILED(d->GetPixelShaderConstantF(80,b,1))||!(b[0]>0)||
     FAILED(d->GetPixelShaderConstantF(77,c,1))||!c[2]||!c[3]||
     FAILED(d->GetPixelShaderConstantF(72,data[4],4)))return;
  bool still=true;
  for(int j=0;j<4;j++)for(int i=0;i<3;i++){
   float x=data[4+j][i];if(!std::isfinite(x))return;
   if(x!=float(i==j))still=false;
  }
  if(still||FAILED(d->GetPixelShaderConstantF(86,data[8],1)))return;
  data[8][3]=data[8][0];data[8][0]=c[2];data[8][1]=c[3];data[8][2]=std::min(1.f,a[3]*b[0]);
  if(SUCCEEDED(d->GetTexture(6,&noise))&&noise&&SUCCEEDED(d->GetTexture(7,&mask))&&mask)motionAt=g_presents;
  else releaseInputs();
 }
}
struct Image {
 IDirect3DTexture9* t=nullptr;IDirect3DSurface9* s=nullptr;
 void clear(){drop(s);drop(t);}
 bool make(IDirect3DDevice9* d,UINT w,UINT h,D3DFORMAT f){
  if(s){
   D3DSURFACE_DESC q={};
   if(SUCCEEDED(s->GetDesc(&q))&&q.Width==w&&q.Height==h&&q.Format==f)return true;
   clear();
  }
  if(FAILED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,f,D3DPOOL_DEFAULT,&t,nullptr)))return false;
  if(SUCCEEDED(t->GetSurfaceLevel(0,&s)))return true;
  clear();return false;
 }
};
static Image base,sharp,tmp,halfA,halfB;
static IDirect3DSurface9* back=nullptr;
static bool focus=false,moving=false;
static void lose(){
 base.clear();sharp.clear();tmp.clear();halfA.clear();halfB.clear();
 drop(back);drop(disk);drop(tent);drop(diff);drop(mixPS);drop(panPS);releaseInputs();
 diskAt=tentAt=focusAt=motionAt=-1;pending=Other;
}
static void begin(IDirect3DDevice9* d){
 drop(back);
 focus=T_sceneFocus>.5f&&focusAt==g_presents;
 moving=T_sceneMotion>.5f&&motionAt==g_presents&&noise&&mask;
 if((!focus&&!moving)||!SceneDepth::logs||SceneDepth::made!=g_presents||!SceneDepth::plainZ||T_off>.5f||IsRemix())return;
 if(FAILED(d->GetRenderTarget(0,&back))||!back)return;
 D3DSURFACE_DESC q={};back->GetDesc(&q);
 UINT w=g_bbW,h=g_bbH;auto r=Raw::of(d);
 if(q.Width!=w||q.Height!=h||q.MultiSampleType!=D3DMULTISAMPLE_NONE||
    (q.Format!=D3DFMT_A8R8G8B8&&q.Format!=D3DFMT_X8R8G8B8)||
    !base.make(r,w,h,q.Format)||!sharp.make(r,w,h,q.Format)||
    (focus&&(!halfA.make(r,w/2,h/2,D3DFMT_A16B16G16R16F)||!halfB.make(r,w/2,h/2,D3DFMT_A16B16G16R16F)||
      (!diff&&FAILED(r->CreatePixelShader(differenceCode,&diff)))||(!mixPS&&FAILED(r->CreatePixelShader(resolveCode,&mixPS)))))||
    (moving&&((!panPS&&FAILED(r->CreatePixelShader(panCode,&panPS)))||(focus&&!tmp.make(r,w,h,q.Format))))||
    FAILED(d->StretchRect(back,nullptr,base.s,nullptr,D3DTEXF_NONE)))drop(back);
}
static void finish(IDirect3DDevice9* d){
 if(!back)return;
 // Inside Winter's GameState scope. On failure the untouched sharp picture remains.
 if(FAILED(d->StretchRect(back,nullptr,sharp.s,nullptr,D3DTEXF_NONE))||FAILED(d->SetDepthStencilSurface(nullptr))){drop(back);return;}
 for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_SCISSORTESTENABLE})d->SetRenderState(s,0);
 d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
 auto bind=[&](int i,IDirect3DBaseTexture9* t){
  DWORD f=i==2||i==6||i==7?1:2;
  d->SetSamplerState(i,D3DSAMP_MINFILTER,f);d->SetSamplerState(i,D3DSAMP_MAGFILTER,f);
  d->SetSamplerState(i,D3DSAMP_MIPFILTER,0);d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,0);
  d->SetSamplerState(i,D3DSAMP_ADDRESSU,i==6?1:3);d->SetSamplerState(i,D3DSAMP_ADDRESSV,i==6?1:3);
  return SUCCEEDED(d->SetTexture(i,t));
 };
 auto draw=[&](IDirect3DSurface9* to,IDirect3DPixelShader9* ps){
  const float q[]={-1,-1,.5f,1,1,-1,.5f,1,-1,1,.5f,1,1,1,.5f,1};
  return SUCCEEDED(d->SetRenderTarget(0,to))&&SUCCEEDED(d->SetPixelShader(ps))&&SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,16));
 };
 float size[]={float(g_bbW),float(g_bbH),1.f/g_bbW,1.f/g_bbH};
 float at[]={size[2],size[3],0,0};
 memcpy(data[0],SceneDepth::lens,16);
 bool ok=SUCCEEDED(d->SetVertexShader(SceneDepth::vsh))&&SUCCEEDED(d->SetFVF(D3DFVF_XYZW))&&
  SUCCEEDED(d->SetPixelShaderConstantF(0,data[0],9))&&bind(0,base.t)&&bind(1,sharp.t)&&bind(2,SceneDepth::plainZ);
 if(ok&&focus){
  ok=SUCCEEDED(d->SetPixelShaderConstantF(44,size,1))&&SUCCEEDED(d->SetVertexShaderConstantF(0,at,1))&&draw(halfA.s,diff);
  // FF disk and tent already include an additional half pixel.
  at[0]*=.5f;at[1]*=.5f;
  ok=ok&&SUCCEEDED(d->SetVertexShaderConstantF(0,at,1))&&SUCCEEDED(d->SetRenderTarget(0,halfB.s))&&bind(8,halfA.t)&&draw(halfB.s,disk)&&
     bind(8,nullptr)&&SUCCEEDED(d->SetRenderTarget(0,halfA.s))&&bind(8,halfB.t)&&draw(halfA.s,tent)&&bind(8,nullptr)&&
     SUCCEEDED(d->SetRenderTarget(0,moving?tmp.s:back))&&bind(3,halfA.t)&&draw(moving?tmp.s:back,mixPS);
 }else{at[0]*=.5f;at[1]*=.5f;}
 if(d->SetRenderTarget(0,back)==D3D_OK&&ok&&moving&&SUCCEEDED(d->SetVertexShaderConstantF(0,at,1))&&
    bind(1,focus?tmp.t:sharp.t)&&bind(6,noise)&&bind(7,mask))draw(back,panPS);
 for(int i:{0,1,2,3,6,7,8})d->SetTexture(i,nullptr);
 drop(back);releaseInputs();
}
}
