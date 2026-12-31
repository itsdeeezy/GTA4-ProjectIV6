// The ice of the plaza rink on FusionFix: a sheet with depth, cuts and powder, and a true mirror. What we draw ourselves (tree, statue, wall)
// is drawn once more upside down into a small picture; the game's walls and houses come from the picture of the scene, found on two boxes
// round the court; people on the ice from the scene's depth. Remix traces its own reflections (material 4 in Norway.h).
#include "Marks.h"
namespace Rink {
static float pull=.0024f;static const float level=8.588f,reach=95.f;                 // height of the ice; how far away the mirror is still drawn
static IDirect3DTexture9 *map=nullptr,*glass=nullptr,*scene=nullptr,*glow=nullptr;static IDirect3DSurface9 *far_z=nullptr,*rt0=nullptr,*ds0=nullptr;static D3DVIEWPORT9 view0={};static bool bad=false,seen=false;
static void load(IDirect3DDevice9* d){if(!map)map=readDDS(d,"icemap.dds");if(!glow)glow=readDDS(d,"icelight.dds");}
static void lost(){auto off=[](auto*& p){if(p)p->Release();p=nullptr;};off(glass);off(scene);off(far_z);off(rt0);off(ds0);bad=seen=false;Marks::lost();}
static void drop(){if(map)map->Release();if(glow)glow->Release();map=glow=nullptr;lost();}
static const char* const source=R"(
 sampler2D sheet:register(s0);sampler2D glow:register(s1);sampler2D map:register(s2);sampler2D glass:register(s3);sampler2D scene:register(s4);sampler2D away:register(s5);sampler2D mark:register(s6);sampler2D wide:register(s7);sampler2D shade:register(s8);
 float4 eye:register(c0);float4 tree:register(c2);float4 px:register(c3);row_major float4x4 VP:register(c8);float4 seen:register(c12);float4 own_:register(c13);
 float3 walls(float3 r,float night){return lerp(lerp(float3(.40,.42,.45),float3(.66,.70,.75),smoothstep(.10,.60,r.z)),lerp(float3(.075,.072,.075),float3(.085,.088,.105),smoothstep(.1,.6,r.z)),night);}
 // where a ray meets the court's own walls, or over them the fronts of the houses
 float3 around(float3 p,float3 r,float night,float soft){
  float2 g=abs(r.xy)<1e-4?1e-4:r.xy;float2 a=((g>0?float2(-105,487.6):float2(-143,459.4))-p.xy)/g;float t=min(a.x,a.y);
  if(p.z+r.z*t>13.8){a=((g>0?float2(-52,498):float2(-161,450.5))-p.xy)/g;t=min(a.x,a.y);}
  float4 c=mul(float4(p+r*min(t,140),1),VP);float2 u=c.xy/max(c.w,.01)*float2(.5,-.5)+.5;float in_=saturate(min(min(u.x,1-u.x),min(u.y,1-u.y))*14)*step(.2,c.w)*px.z;
  // Only what is really as far away as that wall: a head or a car in front of it would stand in the ice twice, and in the wrong place.
  float3 s=0;float sum=0;for(int i=0;i<5;i++){float2 q=u+(i?float2(i%2-.5,(i-2.5)*1.6)*soft*.030:0);float k=i?.15:.4;if(seen.x>.5)k*=step(c.w*.86-.5,tex2Dlod(away,float4(q,0,0)).r);s+=tex2Dlod(scene,float4(q,0,0)).rgb*k;sum+=k;}
  // somebody close stands in front of that piece of wall: what is to be seen left and right of him will do
  [branch]if(seen.x>.5&&sum<.95&&in_>0)for(int j=0;j<6;j++){float2 q=u+float2((j%2*2-1)*(.035+.04*(j/2)),0);float k=.12*(1-sum)*step(c.w*.86-.5,tex2Dlod(away,float4(q,0,0)).r)*step(abs(q.x-.5),.5);s+=tex2Dlod(scene,float4(q,0,0)).rgb*k;sum+=k*step(.001,k);}
  return lerp(walls(r,night),s/max(sum,.01),in_*saturate(sum*4));}
 float4 main(float4 c:COLOR0,float2 uv:TEXCOORD0,float3 w:TEXCOORD1,float3 n:TEXCOORD2,float2 pixel:VPOS):COLOR0{
  float night=eye.w;float3 v=w-eye.xyz;float d=length(v);v/=d;float close=saturate(1.3-d*.055),near=saturate(1.2-d*.022);
  float2 u=w.xy*.25,u2=float2(u.x*.7986-u.y*.6018,u.x*.6018+u.y*.7986)*1.37+.37;
  float4 a=tex2D(sheet,u),b=tex2D(sheet,u2);float3 m=tex2D(map,uv).rgb;
  // what happened on it since: lines and powder of the blades, a strip the machine has cleaned, water still standing on that
  float4 mk=0;float3 shad=1;if(own_.x>.5){mk=lerp(tex2D(wide,uv),tex2D(mark,uv),saturate(1.7-d*.085));shad=tex2D(shade,uv).rgb;m*=float3(1-.93*mk.b,1-.35*mk.b,1-.93*mk.b);m.b+=mk.r*.45;m.r+=mk.g*.75;}
  float2 na=a.ag*2-1,nb=b.ag*2-1;nb=float2(nb.x*.7986+nb.y*.6018,nb.y*.7986-nb.x*.6018);
  float cut=saturate((a.r+b.r*.7)*m.b*1.05+mk.r*(.55+.45*a.b)*.85),grain=a.b*.6+b.b*.4,dust=saturate(m.r*(.45+1.1*grain)*1.05+saturate(m.r-.55)*.5);
  // Milk and hair cracks hang two to six centimetres down in the ice: they slide under the surface as one walks.
  float2 in1=v.xy/max(-v.z,.22)*.25;float deep=tex2D(sheet,(u-in1*.05)*.61+.13).b,crack=tex2D(sheet,(u2-in1*.03)*.47+.6).r;
  float milk=saturate(.18+m.g*.55+(deep-.5)*.9);
  float3 body=lerp(float3(.735,.810,.870),float3(.885,.920,.950),milk);body=lerp(body,float3(.89,.925,.95),crack*.30*near);
  body=lerp(body,float3(.95,.965,.98),saturate(cut*lerp(.35,.62,close)));body=lerp(body,float3(.925,.94,.955)*(.93+.14*grain*near),dust);
  float rough=saturate(.10+.12*milk+cut*.40+dust*.85);rough=lerp(rough,.010,mk.a*.95);body*=1-.13*mk.a;
  float3 nn=normalize(float3((na+nb*.7)*lerp(.035,.075,close)*(1-.3*dust)*(1-.85*mk.a)+(grain-.5)*.10*dust,1));
  float ndv=saturate(-dot(v,nn)),F=.045+.955*pow(1-ndv,5);F=min(F*(1.20+.5*mk.a)+.02,.52+.2*mk.a)*(1-.88*dust)*(1-.45*cut);
  // --- mirror
  float3 r=reflect(v,nn);r.z=abs(r.z)+.004;float3 back=around(w,r,night,.35+rough*1.8);
  float soft=.5+rough*5.5;float2 at=(pixel+.5)*px.xy+nn.xy*float2(.42,.62);
  // Rough ice draws a light out towards the eye: many looks up and down, few to the sides.
  float4 own=0;float sum=0;for(int i=0;i<9;i++){float k=(i-4)/4.,q=exp(-k*k*2.2);own+=tex2Dlod(glass,float4(at+float2(((i*5)%9-4)*.0016,k*.055)*(.18+rough*1.7),0,soft*.62))*q;sum+=q;}own*=px.w/sum;
  float3 seen_=back*(1-saturate(own.a))+own.rgb*lerp(1,1.35,night);
  if(seen.x>.5&&d<34){                                    // whoever stands on the ice: along the ray in even steps on the picture, then closer and closer to where it goes behind somebody
   float3 q=reflect(v,normalize(float3(nn.xy*.55,nn.z)));q.z=max(q.z,.02);float far=min(7,2.15/q.z);float4 c0=mul(float4(w,1),VP),c1=mul(float4(w+q*far,1),VP);float cut_=c1.w<.2?saturate((c0.w-.2)/max(c0.w-c1.w,.01)):1;c1=lerp(c0,c1,cut_);far*=cut_;
   float2 z0=c0.xy/c0.w*float2(.5,-.5)+.5,z1=c1.xy/c1.w*float2(.5,-.5)+.5,way=z1-z0;way=abs(way)<1e-5?1e-5:way;float2 out_=((way>0?1:0)-z0)/way;float end_=saturate(min(out_.x,out_.y))/32,jig=frac(52.9829189*frac(dot(pixel,float2(.06711056,.00583715))))*.95;      // only as far as the picture goes: near people get small steps too
   float from=0,to=0,before=-1,last=c0.w,hit=0;
   [loop]for(int j=1;j<=32;j++){float e=(j-jig)*end_,t=e*c0.w/lerp(c1.w,c0.w,e);float4 p=lerp(c0,c1,t);float gap=p.w-tex2Dlod(away,float4(p.xy/p.w*float2(.5,-.5)+.5,0,0)).r;
    if(gap>.02&&before<=.02&&gap<.35+abs(p.w-last)*1.5){hit=1;to=e;break;}from=e;before=gap;last=p.w;}
   [branch]if(hit>.5){
    [loop]for(int g=0;g<4;g++){float e=(from+to)*.5;float4 p=lerp(c0,c1,e*c0.w/lerp(c1.w,c0.w,e));if(p.w-tex2Dlod(away,float4(p.xy/p.w*float2(.5,-.5)+.5,0,0)).r>.02)to=e;else from=e;}
    float t=to*c0.w/lerp(c1.w,c0.w,to);float4 p=lerp(c0,c1,t);float2 z=p.xy/p.w*float2(.5,-.5)+.5,where=w.xy+q.xy*far*t;float past=p.w-tex2Dlod(away,float4(z,0,0)).r;      // slipped in behind an outline instead of meeting a front: nobody can know what is there
    // five looks, only those on the same body: its edge is soft, and nothing of the background comes along; softer the higher up it is
    float3 body_=0;float n_=0;for(int i=0;i<5;i++){float2 o=z+float2(i%2*2-1,i/2*2-1)*(i<4)*float2(1.2,1.6)*px.xy*(1+rough*9*t);float k=step(abs(tex2Dlod(away,float4(o,0,0)).r-p.w),.45);body_+=tex2Dlod(scene,float4(o,0,0)).rgb*k;n_+=k;}
    float2 in2=min(z,1-z),court_=min(where-float2(-131.7,459.5),float2(-109.9,482.3)-where);
    hit=(1-saturate((past-.05)*10))*n_*.2*saturate(min(in2.x,in2.y)*12)*saturate(min(court_.x,court_.y)*8)*(1-.5*t)*saturate((34-d)*.1);seen_=lerp(seen_,body_/max(n_,1),hit*(1-.75*rough));}
  }
  // --- light
  // night: the light of the floods, the statue and the tree lying on the sheet, baked with its shadows; shade along the boards by day
  float4 lit=tex2D(glow,uv);float3 day=float3(.915,.935,.96)*(.95+.10*nn.x)*lerp(.62,1,lit.a),dark=lit.rgb*1.6*(1+.10*nn.x)+.012;day*=sunlit(w,float3(0,0,1)).rgb;
  float3 o=body*lerp(day*shad,dark*shad,night)*(1-F)+seen_*F;
  // Lamps and sky flash up in the cuts and in single grains.
  float turn=frac(dot(floor(u*1024),float2(.7548,.5698))+dot(v,float3(3.1,4.7,2.3))*1.7);o+=smoothstep(.985,1,turn)*close*(cut+dust*.5)*lerp(.30,.45,night);
  float haze=1-exp2(-max(0,d-5)*lerp(.0110,.0100,night));
  return float4(lerp(o,lerp(float3(.60,.64,.68),float3(.16,.17,.19),night),haze*.8),1);})";
// The mirror picture: everything between begin and end is drawn upside down about the ice.
static bool begin(IDirect3DDevice9* d){
 seen=false;if(bad||f.cam.z<level+.05f)return false;
 if(!glass){
  D3DFORMAT fm=D3DFMT_A8R8G8B8;const UINT w=g_bbW/2,h=g_bbH/2;
  if(FAILED(Raw::of(d)->CreateTexture(w,h,0,D3DUSAGE_RENDERTARGET|D3DUSAGE_AUTOGENMIPMAP,fm,D3DPOOL_DEFAULT,&glass,nullptr))||FAILED(Raw::of(d)->CreateDepthStencilSurface(w,h,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,TRUE,&far_z,nullptr))||
     FAILED(Raw::of(d)->CreateTexture(w/2,h/2,1,D3DUSAGE_RENDERTARGET,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&scene,nullptr))){lost();bad=true;Log("rink mirror: no target");return false;}
  Log("rink mirror %ux%u",w,h);
 }
 if(FAILED(d->GetRenderTarget(0,&rt0))||!rt0)return false;d->GetDepthStencilSurface(&ds0);d->GetViewport(&view0);
 IDirect3DSurface9* s=nullptr;if(SUCCEEDED(scene->GetSurfaceLevel(0,&s))){seen=SUCCEEDED(d->StretchRect(rt0,nullptr,s,nullptr,D3DTEXF_LINEAR));s->Release();}
 if(FAILED(glass->GetSurfaceLevel(0,&s)))return false;d->SetRenderTarget(0,s);s->Release();d->SetDepthStencilSurface(far_z);d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0);
 float m[16];for(int k=0;k<4;k++){m[k]=vp[k];m[4+k]=vp[4+k];m[8+k]=-vp[8+k];m[12+k]=vp[12+k]+2*level*vp[8+k];}d->SetVertexShaderConstantF(0,m,4);return true;
}
static void end(IDirect3DDevice9* d){
 d->SetRenderTarget(0,rt0);d->SetDepthStencilSurface(ds0);d->SetViewport(&view0);if(rt0)rt0->Release();if(ds0)ds0->Release();rt0=ds0=nullptr;d->SetVertexShaderConstantF(0,vp,4);
}
static IDirect3DBaseTexture9* keep[7]={};static DWORD how[7][5];static const int slot[7]={1,2,3,4,6,7,8};static bool marked=false;static const D3DSAMPLERSTATETYPE what[5]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER};
static void bind(IDirect3DDevice9* d,bool near_){
 IDirect3DBaseTexture9* t[7]={glow,map,glass,scene,Marks::mark,Marks::wide,Marks::shade};
 for(int i=0;i<7;i++){const int s=slot[i];d->GetTexture(s,&keep[i]);d->SetTexture(s,t[i]);for(int k=0;k<5;k++){d->GetSamplerState(s,what[k],&how[i][k]);d->SetSamplerState(s,what[k],k<2?3:k==4&&i>2?0:2);}d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);}
 const float on[4]={marked&&Marks::mark?1.f:0.f,0,0,0};d->SetPixelShaderConstantF(13,on,1);
 SceneDepth::bind(d);const float p[4]={1.f/g_bbW,1.f/g_bbH,seen&&near_?1.f:0.f,glass&&seen&&near_?1.f:0.f};d->SetPixelShaderConstantF(3,p,1);
}
static void unbind(IDirect3DDevice9* d){marked=false;for(int i=0;i<7;i++){const int s=slot[i];d->SetTexture(s,keep[i]);if(keep[i])keep[i]->Release();keep[i]=nullptr;for(int k=0;k<5;k++)d->SetSamplerState(s,what[k],how[i][k]);}}
}
