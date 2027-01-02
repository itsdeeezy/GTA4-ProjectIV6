#pragma once
// DLSS Frame Generation: one to three pictures between two real ones, made in the same list as the upscaling.
#include "Common.h"
#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_dlssg.h>
#include <nvsdk_ngx_helpers_dlssg_d3d.h>
#include <cmath>
#include <utility>
namespace iv6rt {
struct Gen {
 static constexpr UINT MOST=3;
 FILE* log=nullptr;NVSDK_NGX_Parameter *caps=nullptr,*par[FLIGHT][MOST]{};NVSDK_NGX_Handle* made=nullptr;UINT most=0,w=0,h=0,ow=0,oh=0;
 bool report(const char* s,NVSDK_NGX_Result r){if(log){fprintf(log,"DLSS frame generation: %s 0x%08x\n",s,(unsigned)r);fflush(log);}return false;}
 bool no(const char* s,NVSDK_NGX_Result r){report(s,r);close();return false;}
 // NGX is already running (Sr has started it).
 bool init(ID3D12GraphicsCommandList4* cmd,UINT W,UINT H,UINT OW,UINT OH,FILE* file){
  log=file;w=W;h=H;ow=OW;oh=OH;auto r=NVSDK_NGX_D3D12_GetCapabilityParameters(&caps);if(NVSDK_NGX_FAILED(r)||!caps)return no("no answer",r);
  int there=0;r=caps->Get("FrameGeneration.Available",&there);if(NVSDK_NGX_FAILED(r)||!there){int why=0;caps->Get("FrameGeneration.FeatureInitResult",&why);return no("not on this card or driver",(NVSDK_NGX_Result)why);}
  int n=0;caps->Get(NVSDK_NGX_DLSSG_Parameter_MultiFrameCountMax,&n);most=n<1?1:UINT(n);
  for(auto& a:par)for(auto& p:a)if(NVSDK_NGX_FAILED(r=NVSDK_NGX_D3D12_AllocateParameters(&p))||!p)return no("parameters",r);
  NVSDK_NGX_DLSSG_Create_Params c{};c.Width=ow;c.Height=oh;c.NativeBackbufferFormat=DXGI_FORMAT_R8G8B8A8_UNORM;c.RenderWidth=w;c.RenderHeight=h;
  r=NGX_D3D12_CREATE_DLSSG(cmd,1,1,&made,par[0][0],&c);if(NVSDK_NGX_FAILED(r)||!made)return no("not created",r);
  fprintf(log,"DLSS frame generation: ready, up to %ux on this card\n",most+1);fflush(log);return true;
 }
 static bool invert(const double* m,double* out){
  double a[4][8]{};for(int i=0;i<4;i++)for(int j=0;j<4;j++){a[i][j]=m[i*4+j];a[i][4+j]=i==j;}
  for(int i=0;i<4;i++){int p=i;for(int j=i+1;j<4;j++)if(std::abs(a[j][i])>std::abs(a[p][i]))p=j;if(std::abs(a[p][i])<1e-12)return false;if(p!=i)for(int k=0;k<8;k++)std::swap(a[p][k],a[i][k]);
   const double d=a[i][i];for(double& v:a[i])v/=d;for(int j=0;j<4;j++)if(j!=i){const double s=a[j][i];for(int k=0;k<8;k++)a[j][k]-=s*a[i][k];}}
  for(int i=0;i<4;i++)for(int j=0;j<4;j++)out[i*4+j]=a[i][4+j];return true;
 }
 static void times(const double* a,const double* b,double* o){for(int i=0;i<4;i++)for(int j=0;j<4;j++){double v=0;for(int k=0;k<4;k++)v+=a[i*4+k]*b[k*4+j];o[i*4+j]=v;}}
 // World to clip with 1 near and 0 far, like the depth picture.
 static void turned(const float* m,double* o){for(int i=0;i<16;i++)o[i]=m[i];for(int i=0;i<4;i++)o[i*4+2]=o[i*4+3]-o[i*4+2];}
 // picture: no HUD in it. motion: this picture to the one before, in pixels of the small picture. Everything readable, outputs writable.
 bool work(ID3D12GraphicsCommandList4* cmd,const FrameInfo& f,const float* right,const float* up,const float* front,ID3D12Resource* picture,ID3D12Resource* depth,ID3D12Resource* motion,ID3D12Resource* const* out,UINT n){
  float V2C[4][4]{},C2V[4][4]{},one[4][4]{},C2P[4][4]{},P2C[4][4]{};double a[16],b[16],ia[16],p[16]{},ip[16],t[16],it[16];
  turned(f.viewProj,a);turned(f.reset?f.viewProj:f.prevViewProj,b);if(!invert(a,ia))return false;times(ia,b,t);if(!invert(t,it))return false;
  auto along=[&](int c,const float* x){return f.viewProj[c]*x[0]+f.viewProj[c+4]*x[1]+f.viewProj[c+8]*x[2];};
  const double A=along(2,front);p[0]=along(0,right);p[5]=along(1,up);p[10]=1-A;p[11]=1;p[14]=f.nearZ*A;if(!invert(p,ip))return false;
  for(int i=0;i<4;i++)for(int j=0;j<4;j++){V2C[i][j]=(float)p[i*4+j];C2V[i][j]=(float)ip[i*4+j];one[i][j]=i==j;C2P[i][j]=(float)t[i*4+j];P2C[i][j]=(float)it[i*4+j];}
  NVSDK_NGX_DLSSG_Opt_Eval_Params o{};memcpy(o.cameraViewToClip,V2C,64);memcpy(o.clipToCameraView,C2V,64);memcpy(o.clipToLensClip,one,64);memcpy(o.clipToPrevClip,C2P,64);memcpy(o.prevClipToClip,P2C,64);
  o.jitterOffset[0]=f.jitterX;o.jitterOffset[1]=f.jitterY;o.mvecScale[0]=1.f/w;o.mvecScale[1]=1.f/h;for(int i=0;i<3;i++){o.cameraPos[i]=f.eye[i];o.cameraUp[i]=up[i];o.cameraRight[i]=right[i];o.cameraFwd[i]=front[i];}
  o.cameraNear=f.nearZ;o.cameraFar=f.farZ;o.cameraFOV=f.fovY;o.cameraAspectRatio=float(ow)/oh;o.depthInverted=true;o.cameraMotionIncluded=true;o.reset=f.reset;o.multiFrameCount=n;
  #ifdef IV6_RAYS_LIVE
  {static float s=[]{char q[16]{};return GetEnvironmentVariableA("IV6_GEN_SCALE",q,16)?(float)atof(q):1.f;}();o.mvecScale[0]*=s;o.mvecScale[1]*=s;}
  #endif
  for(UINT i=0;i<n;i++){
   NVSDK_NGX_D3D12_DLSSG_Eval_Params e{};e.pBackbuffer=picture;e.pDepth=depth;e.pMVecs=motion;e.pOutputInterpFrame=out[i];o.multiFrameIndex=i+1;
   const auto r=NGX_D3D12_EVALUATE_DLSSG(cmd,made,par[f.slot][i],&e,&o);
   // Other slots and preceding evaluations in this list can still refer to the
   // feature. Dlss::work disables extras and ~Dlss drains before gen.close().
   if(NVSDK_NGX_FAILED(r))return report("picture failed",r);
  }
  return true;
 }
 void close(){if(made)NVSDK_NGX_D3D12_ReleaseFeature(made);made=nullptr;for(auto& a:par)for(auto& p:a)if(p){NVSDK_NGX_D3D12_DestroyParameters(p);p=nullptr;}if(caps)NVSDK_NGX_D3D12_DestroyParameters(caps);caps=nullptr;}
};
}
