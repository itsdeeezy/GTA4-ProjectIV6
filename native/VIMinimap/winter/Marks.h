#pragma once
#include "Party.h"
// What happens to the ice (FusionFix). A picture of the sheet from above, 1 cm to a pixel: every blade that touches the ice leaves a fine white
// line in it, a sideways stop scrapes up powder, the resurfacing machine wipes a strip clean and leaves it wet. Lines fade over ten minutes,
// water in one. A second small picture holds the shadows of this frame: a dark spot under everybody, and what each flood on the poles throws.
namespace Marks {
static const UINT N=2048,S=512;static IDirect3DTexture9 *mark=nullptr,*wide=nullptr,*shade=nullptr;static IDirect3DVertexShader9* vs=nullptr;static IDirect3DPixelShader9* ps=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static bool bad=false,fresh=false;static ID3DBlob* brewed[2]={};static double ms=0;static int frames=0;
static const char* const text[2]={
 "struct O{float4 p:POSITION;float4 c:COLOR0;float3 u:TEXCOORD0;};O main(float2 p:POSITION,float3 u:TEXCOORD0,float4 c:COLOR0){O o;o.p=float4(p,.5,1);o.c=c;o.u=u;return o;}",
 // u.z: 0 a line, soft across; 1 even; 2 a spot under somebody; 3 a shadow, soft at the sides and running out; 4 the shadow of a box
 "float4 main(float4 c:COLOR0,float3 u:TEXCOORD0):COLOR0{if(u.z<.5)return c*saturate(1.7-1.7*abs(u.y));if(u.z<1.5)return c;float s=saturate(1-dot(u.xy,u.xy));s=s*s;if(u.z>2.5)s=(1-u.y*u.y)*(1-u.y*u.y)*saturate(1-u.x)*saturate(1.15-u.x*.6);if(u.z>3.5){float2 a=saturate((1-abs(u.xy))*3);s=a.x*a.x*(3-2*a.x)*a.y*a.y*(3-2*a.y);}return float4(lerp(float3(1,1,1),c.rgb,s),1);}"};
static bool brew(pD3DCompile cc){for(int i=0;i<2;i++){if(brewed[i]||vs)continue;ID3DBlob *code=nullptr,*err=nullptr;if(FAILED(cc(text[i],strlen(text[i]),"marks",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&code,&err))){Log("marks shader %d: %s",i,err?(const char*)err->GetBufferPointer():"?");bad=true;}else brewed[i]=code;if(err)err->Release();}return !bad;}
struct Q{float x,y,u,v,k;DWORD c;};static std::vector<Q> pen;
static void lost(){auto off=[](auto*& p){if(p)p->Release();p=nullptr;};off(mark);off(wide);off(shade);fresh=false;}
static bool ready(IDirect3DDevice9* d){
 if(bad)return false;
 if(!vs){if(!brewed[0]||!brewed[1])return false;d->CreateVertexShader((const DWORD*)brewed[0]->GetBufferPointer(),&vs);d->CreatePixelShader((const DWORD*)brewed[1]->GetBufferPointer(),&ps);
  const D3DVERTEXELEMENT9 e[]={{0,0,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_POSITION,0},{0,8,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_TEXCOORD,0},{0,20,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},D3DDECL_END()};d->CreateVertexDeclaration(e,&decl);for(auto& b:brewed){b->Release();b=nullptr;}if(!vs||!ps||!decl){bad=true;return false;}}
 if(!mark){auto make=[&](UINT n,IDirect3DTexture9** t){return SUCCEEDED(Raw::of(d)->CreateTexture(n,n,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,t,nullptr));};if(!make(N,&mark)||!make(S,&wide)||!make(S*2,&shade)){lost();bad=true;Log("marks: no targets");return false;}fresh=true;Log("ice marks ready");}
 return true;
}
static P grid(P a){return{(a.x+131.62f)/21.64f*2-1,1-(a.y-459.56f)/22.62f*2,0};}
static void quad(P a,P b,P c,P d,float k,DWORD col,float u0=-1,float u1=1){const P q[4]={grid(a),grid(b),grid(c),grid(d)};const float u[4]={u0,u1,u1,u0},v[4]={-1,-1,1,1};static const int o[6]={0,1,2,0,2,3};for(int i:o)pen.push_back({q[i].x,q[i].y,u[i],v[i],k,col});}
static void line(P a,P b,float w,float k,DWORD c){P t=b-a;t.z=0;t=t.unit();const P n=P{-t.y,t.x,0}*w;quad(a-n,b-n,b+n,a+n,k,c);}
struct Foot{int id=0;P p[2];bool on[2]={};};static Foot foot[96];
static DWORD rgba(float r,float g,float b,float a){auto q=[](float x){return DWORD(std::min(1.f,std::max(0.f,x))*255+.5f);};return q(a)<<24|q(r)<<16|q(g)<<8|q(b);}
// where a blade stands, which way it points; gives back how high its lowest point is
static float under(const Skate::Who& w,int e,P& p,P& u){const float* m=w.m[Skate::BladeL+e];const P a=Skate::flip(Skate::frames[w.woman].ank,e)+P{0,.03f,-.19f};p={m[0]*a.x+m[1]*a.y+m[2]*a.z+m[3]+w.at.x,m[4]*a.x+m[5]*a.y+m[6]*a.z+m[7]+w.at.y,m[8]*a.x+m[9]*a.y+m[10]*a.z+m[11]+w.at.z};u=P{m[1],m[5],0}.unit();return p.z;}
static void blades(){
 for(int i=0;i<96;i++){auto& w=Skate::all[i];Foot& f_=foot[i];if(!w.id||w.own>.4f||w.vel.x*w.vel.x+w.vel.y*w.vel.y<.12f||g_presents-w.walked>2){f_.id=0;continue;}if(f_.id!=w.id){f_=Foot{};f_.id=w.id;}
  for(int e=0;e<2;e++){const float* m=w.m[Skate::BladeL+e];const P a=Skate::flip(Skate::frames[w.woman].ank,e)+P{0,.03f,-.19f};const P p={m[0]*a.x+m[1]*a.y+m[2]*a.z+m[3]+w.at.x,m[4]*a.x+m[5]*a.y+m[6]*a.z+m[7]+w.at.y,m[8]*a.x+m[9]*a.y+m[10]*a.z+m[11]+w.at.z};
   const bool on=p.z-Skate::level<.024f&&p.x<-109.9f;if(!on){f_.on[e]=false;continue;}if(!f_.on[e]){f_.on[e]=true;f_.p[e]=p;continue;}P s=p-f_.p[e];s.z=0;const float l=s.len();if(l<.045f)continue;if(l<.7f){
     const P y={m[1],m[5],0};const P u=y.unit();const float across=fabsf(s.x*u.y-s.y*u.x)/l;
     if(across>.5f)quad(f_.p[e]-u*.16f,p-u*.16f,p+u*.16f,f_.p[e]+u*.16f,1,rgba(.05f,.10f+.10f*across,0,0));else{const float k=.20f+.30f*Party::rnd();line(f_.p[e],p,.0085f,0,rgba(k,.018f,0,0));}}
   f_.p[e]=p;}}
}
static void flush(IDirect3DDevice9* d){if(!pen.empty())d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(pen.size()/3),pen.data(),sizeof(Q));pen.clear();}
static void shadows(float night){
 static const float lamp[4][8]={{-127.4f,459.4f,-123.5f,468.f,1.f,.86f,.66f,1.f},{-113.9f,459.4f,-114.5f,469.5f,.74f,.86f,1.f,.8f},{-127.4f,487.5f,-126.f,477.f,1.f,.90f,.76f,.95f},{-113.9f,487.5f,-116.5f,477.f,.86f,.82f,1.f,.8f}};
 auto throws=[&](P at,float wide_,float tall){
  if(night<.95f){const P s=P{-.525f,-.375f,0}*tall,t=s.unit(),n=P{-t.y,t.x,0}*wide_;const float k=1-.17f*(1-night);quad(at-n,at+s-n*1.25f,at+s+n*1.25f,at+n,3,rgba(k,k,k+.02f,1),0,1);}
  if(night>.05f){float w[4],sum[3]={.16f,.17f,.20f};for(int i=0;i<4;i++){const float* L=lamp[i];const float dx=at.x-L[2],dy=at.y-L[3];w[i]=L[7]*expf(-(dx*dx+dy*dy)/62.f);for(int c=0;c<3;c++)sum[c]+=w[i]*L[4+c];}
   for(int i=0;i<4;i++){const float* L=lamp[i];P t={at.x-L[0],at.y-L[1],0};const float r=t.len();t=t*(1/r);const P s=t*(tall*r/(13.9f-tall)+.12f),n=P{-t.y,t.x,0}*wide_;float c[3];for(int k=0;k<3;k++)c[k]=1-.80f*night*w[i]*L[4+k]/sum[k];quad(at-n,at+s-n*1.2f,at+s+n*1.2f,at+n,3,rgba(c[0],c[1],c[2],1),0,1);}}};
 // Feet are only known while somebody moves. Whoever stood still got the shade of the one who had that number before: a dark spot alone on the ice, and none
 // under the person (The Ballad of Gay Tony after another game, Snow1161 to 1166).
 for(auto& w:Skate::all){if(!w.id||w.own>.4f||g_presents-w.frame>2||(!IsRemix()&&g_presents-w.shown>2))continue;
  const Foot& f_=foot[&w-Skate::all];P p=w.at;if(f_.id!=w.id);else if(f_.on[0]&&f_.on[1])p=(f_.p[0]+f_.p[1])*.5f;else if(f_.on[0]||f_.on[1])p=(w.at+f_.p[f_.on[1]])*.5f;p.z=0;
  throws(p,.25f,1.7f);const P x={.40f,0,0},y={0,.40f,0};const float k=.66f;quad(p-x-y,p+x-y,p+x+y,p-x+y,2,rgba(k,k,k+.02f,1));
  for(int e=0;e<2;e++){P q,u;const float up=std::max(0.f,1-(under(w,e,q,u)-Skate::level)/.14f);if(up<=0)continue;q.z=0;const P l=u*.21f,b=P{-u.y,u.x,0}*(.060f+.05f*(1-up));const float c=1-.62f*up*up;quad(q-l-b,q+l-b,q+l+b,q-l+b,2,rgba(c,c,c+.02f,1));}}      // the dark line right under a blade, gone when the foot is up
 if(Party::live){const auto& m=Party::machine;const P y={-sinf(m.yaw),cosf(m.yaw),0},x={y.y,-y.x,0},p={m.at.x,m.at.y,0};throws(p,1.15f,1.9f);const P a=x*1.22f,b=y*2.15f,c=p-y*.25f;quad(c-a-b,c+a-b,c+a+b,c-a+b,4,rgba(.36f,.36f,.39f,1));
  for(int i=0;i<4;i++){const P q=p+x*(i&1?.735f:-.735f)+y*(i<2?1.02f:-.98f),u=x*.19f,l=y*.27f;quad(q-u-l,q+u-l,q+u+l,q-u+l,2,rgba(.30f,.30f,.32f,1));}}
}
// before the ice is drawn; leaves the device's targets, shaders and states as they were
static bool paint(IDirect3DDevice9* d,float night){
 if(!ready(d))return false;const double t0=nowMs();IDirect3DSurface9 *rt0=nullptr,*ds0=nullptr,*s=nullptr;D3DVIEWPORT9 view;if(FAILED(d->GetRenderTarget(0,&rt0))||!rt0)return false;d->GetDepthStencilSurface(&ds0);d->GetViewport(&view);
 static const D3DRENDERSTATETYPE st[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_CULLMODE,D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_COLORWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_SRGBWRITEENABLE};
 DWORD was[13];for(int i=0;i<13;i++)d->GetRenderState(st[i],&was[i]);auto rs=[&](D3DRENDERSTATETYPE a,DWORD b){d->SetRenderState(a,b);};
 IDirect3DVertexDeclaration9* de=nullptr;IDirect3DVertexShader9* v0=nullptr;IDirect3DPixelShader9* p0=nullptr;d->GetVertexDeclaration(&de);d->GetVertexShader(&v0);d->GetPixelShader(&p0);
 rs(D3DRS_ZENABLE,0);rs(D3DRS_ZWRITEENABLE,0);rs(D3DRS_CULLMODE,D3DCULL_NONE);rs(D3DRS_ALPHABLENDENABLE,1);rs(D3DRS_ALPHATESTENABLE,0);rs(D3DRS_STENCILENABLE,0);rs(D3DRS_SCISSORTESTENABLE,0);rs(D3DRS_SEPARATEALPHABLENDENABLE,0);rs(D3DRS_SRGBWRITEENABLE,0);rs(D3DRS_COLORWRITEENABLE,15);
 rs(D3DRS_SRCBLEND,D3DBLEND_ONE);rs(D3DRS_DESTBLEND,D3DBLEND_ONE);rs(D3DRS_BLENDOP,D3DBLENDOP_ADD);d->SetVertexDeclaration(decl);d->SetVertexShader(vs);d->SetPixelShader(ps);d->SetDepthStencilSurface(nullptr);
 static double last=0,copied=0;static float due[4]={};const double t=Skate::clockMs();const float dt=std::min(.5f,float(t-last)*.001f);last=t;const P edge[4]={{-131.62f,459.56f,0},{-109.98f,459.56f,0},{-109.98f,482.18f,0},{-131.62f,482.18f,0}};
 mark->GetSurfaceLevel(0,&s);d->SetRenderTarget(0,s);const bool first=fresh;if(fresh){d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0);fresh=false;}
 // fading, a 255th at a time: lines, powder, the clean strip, the water
 static const float every[4]={2.4f,1.3f,1.7f,.26f};DWORD take=0;for(int i=0;i<4;i++)if((due[i]+=dt)>every[i]){due[i]=0;take|=i==0?0x00010000:i==1?0x00000100:i==2?0x00000001:0x01000000;}
 if(take){rs(D3DRS_BLENDOP,D3DBLENDOP_REVSUBTRACT);quad(edge[0],edge[1],edge[2],edge[3],1,take);flush(d);rs(D3DRS_BLENDOP,D3DBLENDOP_ADD);}
 blades();flush(d);
 {static P sled={},old={};static bool on=false;const auto& m=Party::machine;const P y={-sinf(m.yaw),cosf(m.yaw),0},x={y.y,-y.x,0},p=P{m.at.x,m.at.y,0}-y*2.5f;if(Party::live&&m.wet){if(on&&(p-sled).len()>.02f&&(p-sled).len()<1.5f){rs(D3DRS_ALPHABLENDENABLE,0);quad(sled-old,p-x,p+x,sled+old,1,rgba(0,0,1,1));flush(d);rs(D3DRS_ALPHABLENDENABLE,1);line(sled+old*1.015f,p+x*1.015f,.014f,0,rgba(.10f,.30f,0,0));line(sled-old*1.015f,p-x*1.015f,.014f,0,rgba(.10f,.30f,0,0));flush(d);old=x;sled=p;}else if(!on){sled=p;old=x;on=true;}}else on=false;}
 if(first||t-copied>400){copied=t;IDirect3DSurface9* w=nullptr;wide->GetSurfaceLevel(0,&w);d->StretchRect(s,nullptr,w,nullptr,D3DTEXF_LINEAR);w->Release();}
 s->Release();shade->GetSurfaceLevel(0,&s);d->SetRenderTarget(0,s);d->Clear(0,nullptr,D3DCLEAR_TARGET,0xffffffff,1,0);rs(D3DRS_SRCBLEND,D3DBLEND_DESTCOLOR);rs(D3DRS_DESTBLEND,D3DBLEND_ZERO);shadows(night);flush(d);s->Release();
 d->SetRenderTarget(0,rt0);d->SetDepthStencilSurface(ds0);d->SetViewport(&view);rt0->Release();if(ds0)ds0->Release();for(int i=0;i<13;i++)d->SetRenderState(st[i],was[i]);d->SetVertexDeclaration(de);d->SetVertexShader(v0);d->SetPixelShader(p0);if(de)de->Release();if(v0)v0->Release();if(p0)p0->Release();
 ms+=nowMs()-t0;if(++frames%1800==0){Log("ice marks: %.3f ms a frame",ms/1800);ms=0;}return true;
}
}
