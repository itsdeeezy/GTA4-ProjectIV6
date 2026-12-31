// Real hairs under FusionFix: every hair is a curve (HairRec.h), drawn after the game has lit its picture, before glass and glows. The hairs of a head lie in a small texture which the vertex shader reads; all heads
// share one buffer of numbered strips, so thousands of hairs are one draw (one instance a hair cost five times as much: the card is slow with instances of twelve corners). The ribbon turns to the camera in the
// vertex shader. A hair is never drawn thinner than a pixel: what it really is thinner goes into how much it covers, and its edge is laid over one pixel. So there is no grain, no steps and no flicker without any
// smoothing of the whole picture. Light once a corner: sun with the game's own shadow, sky, lamps, two shifted gloss lobes along the hair (after Kajiya and Kay, and Marschner), light that comes through from behind;
// darker towards the skin. Before the hairs the same curves lie down as soft shade on the skin. Used by the lab (npclab.cpp) with its own plain light too. Needs before it: HairRec.h; a compiler function. No game address in here.
#pragma once
#include "HairRec.h"
#include <functional>
namespace HairPass {
static const char* const head_=R"(
 row_major float4x4 VP:register(c24);float4 eye:register(c28);float4 org:register(c29);float4 px:register(c30);float4 how:register(c31);row_major float4x4 W:register(c32);float4 taste:register(c36);float4 gloss:register(c37);float4 radius[2]:register(c38);float4 away:register(c41);float4 bone[144]:register(c64);
 sampler2D Hair:register(s1);float4 from:register(c40);      // from: first piece, segments, 1 / rows, -
 struct Out{float4 p:POSITION;float4 c:TEXCOORD0;float4 e:TEXCOORD1;};
)";
// what the light needs: the lab's own
static const char* const labLight=R"(
 float4 sunL:register(c1);float4 sunC:register(c2);float4 sky:register(c4);float4 low:register(c5);row_major float4x4 SVP:register(c12);float4 lampP[3]:register(c16);float4 lampC[3]:register(c20);sampler2D S:register(s0);
 bool sunLit(){return sunC.r>0;}
 void light(float3 w,float3 n,float2 at,out float3 l,out float3 sun,out float vis,out float3 amb,out float3 lamp){l=sunL.xyz;float4 q=mul(float4(w+n*.006,1),SVP);float2 st=q.xy*float2(.5,-.5)+.5;vis=0;
#ifdef ONE
  vis=tex2Dlod(S,float4(st,0,0)).r>q.z-.0012?1:0;
#else
  [loop]for(int y=-1;y<=1;y++)[loop]for(int x=-1;x<=1;x++)vis+=tex2Dlod(S,float4(st+float2(x,y)*.0007,0,0)).r>q.z-.0012?1:0;vis/=9;
#endif

  sun=sunC.rgb*vis;amb=lerp(low.rgb,sky.rgb,n.z*.5+.5);lamp=0;for(int j=0;j<3;j++){float3 d=lampP[j].xyz-w;float r=length(d);lamp+=lampC[j].rgb*(saturate(dot(n,d/r)*.6+.4)/(1+r*r*lampP[j].w));}}
 float3 inn(float3 c){return pow(c,2.2);}float3 fin(float3 o,float3 df,float d){return pow(max(o/(1+.18*o),0),1/2.2);}
)";
static const char* const main_=R"(
 void take(float2 at,out float4 v,out float4 e){v=tex2Dlod(Hair,float4(at,0,0));e=floor(v/65536);v-=e*65536+32768;}

 // TressHair.h, bend(): the hair is turned about its root by as much as its three guides have been turned about theirs. T: a small step along the hair, ds: how much of the hair that is
 sampler2D Hang:register(s2);sampler2D Turn:register(s3);float4 bends:register(c45);      // bends: 1 when this head's hair moves, 1 / rows of Hang, the person's row in Turn
 float3 turned(float4 q,float3 v){return (v+2*cross(q.xyz,cross(q.xyz,v)+v*sqrt(max(0,1-dot(q.xyz,q.xyz)))))*q.w;}
 void swing(float hang,float s,float ds,float3 out_,inout float3 p,inout float3 T){hang-=1;const float row=floor(hang/1024);const float4 v=tex2Dlod(Hang,float4((hang-row*1024+.5)/1024,(row+.5)*bends.y,0,0)),g=floor(v/65536),r=v-g*65536-32768;
  const float3 o=r.xyz*org.w+org.xyz,a=p-o,b=a+T;const float L=floor(r.w/128),mix=r.w-128*L,i=floor((sqrt(8*mix+1)-1)*.5+.001),c=mix-i*(i+1)*.5;const float3 w=float3(14-i,i-c,c)/14;const float x=min(1,s*L/255)*7,j=min(6,floor(x));const float2 u=float2(x,min(1,(s+ds)*L/255)*7)-j;
  p=0;T=0;[unroll]for(int k=0;k<3;k++){const float at=(g[k]*8+j+.5)/1024;const float4 m=tex2Dlod(Turn,float4(at,bends.z,0,0)),n=tex2Dlod(Turn,float4(at+1./1024,bends.z,0,0))-m;p+=w[k]*turned(m+n*u.x,a);T+=w[k]*turned(m+n*u.y,b);}
  // near the root never lower over the hair's own skin than it was cut: turned back out, not pushed
  const float hold=saturate((.09-length(a))*20);const float3 p1=p+out_*(max(0,dot(a-p,out_))*hold),T1=T+out_*(max(0,dot(b-T,out_))*hold);p=p1*(length(p)/max(1e-6,length(p1)));T=T1*(length(T)/max(1e-6,length(T1)))-p;p+=o;}
 Out main(float2 id:POSITION){Out o;o.p=float4(-9,-9,-9,1);o.c=0;o.e=0;const float nr=from.x+id.x,row=floor(nr/256);const float2 uv=float2(((nr-row*256)*4+.5)/1024,(row+.5)*from.z);
  float4 A,B,C,D,ea,eb,ec,ed;take(uv,A,ea);take(uv+float2(1./1024,0),B,eb);take(uv+float2(2./1024,0),C,ec);take(uv+float2(3./1024,0),D,ed);
  const float more=floor(D.w/8),hang=eb.w+256*ec.w+65536*more;D.w-=8*more;const float4 bw=float4(eb.xyz,255-eb.x-eb.y-eb.z)/255;const int4 k=int4(ea+.5)*3;float4 r0=0,r1=0,r2=0;for(int j=0;j<4;j++){r0+=bone[k[j]]*bw[j];r1+=bone[k[j]+1]*bw[j];r2+=bone[k[j]+2]*bw[j];}
  float2 en=(ec.xy-128)/127.5;float3 N=float3(en,1-abs(en.x)-abs(en.y));if(N.z<0)N.xy=(1-abs(N.yx))*(N.xy>=0?1:-1);const float3 skin=normalize(N);N=float3(dot(r0.xyz,N),dot(r1.xyz,N),dot(r2.xyz,N));N=normalize(mul(float4(N,0),W).xyz);
  float3 a=A.xyz*org.w,root=a+org.xyz;root=float3(dot(r0,float4(root,1)),dot(r1,float4(root,1)),dot(r2,float4(root,1)));root=mul(float4(root,1),W).xyz;const float3 toEye=normalize(eye.xyz-root);
  [branch]if(dot(N,toEye)<away.x)return o;      // on the other side of the head
  [branch]if(how.z>1.5&&dot(N,toEye)>away.y)return o;      // depth only: just the hairs that can stand beyond the outline
  const bool lone=C.w<-.5;const float rnd=(lone?-1-C.w:C.w)/32767.,zone=D.w,keep=zone==1||zone==4?min(1,px.w*4):px.w;const float fade=saturate((keep-rnd)/(keep*.12)+(keep>=1?1:0));[branch]if(fade<=0)return o;
  const float corner=floor(id.y*.5),side=(id.y-corner*2)*2-1,t=corner/from.y,u=1-t,s=lerp(A.w,B.w,t)/32767.;const bool shade=how.z>.5&&how.z<1.5;const float ends=floor(ed.w/16);const float4 col8=float4(ed.xyz*(zone==4?1:exp2((lerp(ed.w-16*ends,ends,t)-8)/7)),ec.z)/255;      // HairRec.h: how bright this piece is at its two ends
  float3 b=B.xyz*org.w,c=C.xyz*org.w,d=D.xyz*org.w;float3 p=a*(u*u*u)+b*(3*u*u*t)+c*(3*u*t*t)+d*(t*t*t),T=(b-a)*(u*u)+(c-b)*(2*u*t)+(d-c)*(t*t);T=dot(T,T)>1e-14?T:d-a;const float deep=col8.a*(1-.55*s);
  p+=org.xyz;[branch]if(bends.x>0&&hang>.5){T*=.15;swing(hang,s,.05*(B.w-A.w)/32767.,skin,p,T);}p=float3(dot(r0,float4(p,1)),dot(r1,float4(p,1)),dot(r2,float4(p,1)));T=float3(dot(r0.xyz,T),dot(r1.xyz,T),dot(r2.xyz,T));
  [flatten]if(zone==4&&ed.w>.5){const float4 q0=float4(a+org.xyz,1);const float3 lid=float3(dot(bone[k.x]-bone[k.y],q0),dot(bone[k.x+1]-bone[k.y+1],q0),dot(bone[k.x+2]-bone[k.y+2],q0))*(ed.w/255);p+=lid*s;T+=lid*((B.w-A.w)/98301.);}      // an upper lash: its tip goes further than its lid
  p=mul(float4(p,1),W).xyz;T=normalize(mul(float4(T,0),W).xyz);
  float3 V=eye.xyz-p;const float dist=length(V);V/=dist;float4 mid=mul(float4(root,1),VP);const float2 at=float2(mid.x/max(mid.w,.1)*.5+.5,.5-mid.y/max(mid.w,.1)*.5);
 
#ifdef BORROW
  const float3 l=key.xyz,E=arrives(float2(nr-row*256,row),t).rgb;
#else
  float3 l,sun,amb,lamp;float vis;light(p,N,at,l,sun,vis,amb,lamp);
#endif

  // the hair's own thickness: beard and lash hairs are stronger, every one ends in a point
  const float4 z4=abs(zone-float4(0,1,2,3))<.5;const float zn=zone;float thick=.002*(zone<3.5?dot(radius[0],z4):zone<4.5?radius[1].x:radius[1].y)*how.x*(.8+.4*frac(rnd*3701))/max(.02,keep);if(lone)thick*=clamp(sqrt(keep),.35,.80);thick*=zn==0?1-.70*smoothstep(.55,1,s):zn==1?1-.88*pow(s,1.6):zn==4?1-.90*pow(s,1.4):zn==5?1-.20*s:1-.60*pow(s,2.2);      // the tips as in the Blender scene (see_real4.py)

  const float broad=2.6;if(shade){const float nl=dot(N,l);const float h=clamp(A.w<=0?dot(p-root,N):(1-col8.a)*.006,.0002,.006);const float3 to=nl>.15&&sunLit()?normalize(l+N*.6)/max(.55,dot(normalize(l+N*.6),N)):N;      // never further aside than the hair stands off
  p=p-to*h+N*.0003;p+=(eye.xyz-p)*.0012/dist;thick*=broad;}
  float4 q=mul(float4(p,1),VP),q2=mul(float4(p+T*.0008,1),VP);{const float4 up=mul(float4(p+V*away.z,1),VP);q.z=up.z*q.w/max(up.w,.02);}      // depth only, .6 mm nearer: a hair lies ON the skin, its middle line at the parting lay .03 mm in it, and the scalp swallowed a strip 5 mm wide
 float2 e=(q2.xy/max(q2.w,.02)-q.xy/max(q.w,.02))*px.yz;e=dot(e,e)>1e-10?normalize(e):float2(0,1);e=float2(-e.y,e.x);
  const float wide=thick*px.x/max(q.w,.05),least=shade?3.2:how.y;float half_=.5*max(wide,least);const float cover=min(1,wide/least);      // as in Blender (covercmp.py), at the outline too
 const float out_=half_+.6;q.xy+=e*side*out_/px.yz*q.w;o.p=q;o.e=float4(side*out_,shade?-out_:half_,0,q.w);
  if(how.z>1.5){o.c=float4(0,0,0,cover*fade);o.e.z=0;return o;}
#ifdef BORROW
  const float scalp=.5;      // the person's own picture has dark hair painted there already
#else
  const float scalp=1.6;
#endif
  // not at the outline: the shade belongs on the skin, never on what is behind the head
  if(shade){o.c=float4(0,0,0,taste.w*cover*fade*saturate(.35+.65*col8.a)*saturate((dot(N,V)-.25)*3.3)*(zone<.5?scalp:zone<1.5?.8:zone<3.5?.5:zone<4.5?0:.4));return o;}

#ifdef BORROW
  // the light of the skin below is there already, with shadow, lamps and grading: only what a hair does with it comes on top, and that is one on the average
  const float3 a1=pow(max(col8.rgb*E,0),2.2),e1=pow(max(E,0),2.2);const float dim=zone<.5?taste.y:max(taste.y,.42),occ=lerp(1,dim,deep*sqrt(deep));const float NL=dot(N,l),TL=dot(T,l),sinL=sqrt(saturate(1-TL*TL)),lum=max(.02,dot(a1,float3(.3,.55,.15)));
  const float tilt=(frac(rnd*3719)-.5)*.10;const float3 H=normalize(l+V);const float t1=dot(normalize(T-N*(.10+tilt)),H),t2=dot(normalize(T+N*(.13+tilt)),H),face=saturate(NL*2.2+.35)*key.w,g1=pow(saturate(1-t1*t1),gloss.x)*face,g2=pow(saturate(1-t2*t2),gloss.y)*face;
  const float t3=dot(normalize(T+N*.05),normalize(float3(0,0,1)+V)),g3=pow(saturate(1-t3*t3),12)*gloss.w*6.25;const float bare=zone<.5?.55:zone==1||zone==4?.15:.8,even=zone<.5?1.04:zone==1?.74:zone==4?.94:1.06;
  // the shine belongs to the hair: weaker the darker the hair is, and mostly in its colour. White shine on dark red hair was brighter than the hair itself
  const float3 a0=pow(col8.rgb,2.2);const float3 shine=lerp(sqrt(a0/max(max(a0.r,a0.g),max(a0.b,1e-4))),1,.10)*clamp(dot(a0,float3(.3,.55,.15))/.025,.15,1);
  float3 col=a1*(tone.x*even*occ*lerp(1,.62+.50*sinL,key.w*.7*saturate(NL*4)))+(e1*shine*(g1*gloss.z+g3*.012)+sqrt(a1*e1)*sqrt(shine)*(g2*gloss.w*.45+g3*.03))*(bare*occ);
  o.c=float4(how.w>.5?float3(1,0,1):pow(max(col,0),1/2.2),cover*fade*taste.z);o.e.z=0;return o;}
#else
  float3 alb=inn(col8.rgb);const float lum=dot(alb,float3(.3,.55,.15));
  const float NL=dot(N,l),TL=dot(T,l),TV=dot(T,V),sinL=sqrt(saturate(1-TL*TL));const float inside=exp2(-taste.x*deep/(saturate(NL)+.35));
  const float occ=lerp(1,taste.y,deep*sqrt(deep));
  float3 col=alb*(amb*occ+lamp*occ*lerp(1,.8,deep));const float around=lerp(saturate(NL*.72+.28),sinL,.30)*saturate(NL*3+1.15);col+=alb*sun*(around*inside);
  const float3 H=normalize(l+V);const float tilt=(frac(rnd*3719)-.5)*.10;const float t1=dot(normalize(T-N*(.10+tilt)),H),t2=dot(normalize(T+N*(.13+tilt)),H),g1=pow(saturate(1-t1*t1),gloss.x),g2=pow(saturate(1-t2*t2),gloss.y),face=saturate(NL*2.2+.35)*inside;
  col+=sun*(g1*gloss.z*face)+sun*alb*(g2*gloss.w*face/max(.12,sqrt(lum)));
  // from behind: the fringe of the hair lights up
  const float back=pow(saturate(-dot(V,l)),5)*pow(1-abs(dot(N,V)),2);col+=sun*lerp(alb,lum,.2)*back*1.6*(1-deep);
  // sky and lamps have a gloss too, weak and broad
  const float t3=dot(normalize(T+N*.05),normalize(float3(0,0,1)+V));col+=(amb*.10+lamp*.16)*pow(saturate(1-t3*t3),12)*occ;
  o.c=float4(fin(col,amb+sun*.5+lamp,dist),cover*fade*taste.z);o.e.z=pow(dot(amb+sun*.5+lamp,float3(.3,.55,.15)),1/2.2);return o;}
#endif
)";
static const char* const pixel=R"(
 void main(float4 c:TEXCOORD0,float4 e:TEXCOORD1,out float4 o:COLOR0,out float4 g:COLOR1){const float s=e.x/e.y;o=float4(e.y<0?c.rgb:done(c.rgb,e.z,e.w),c.a*(e.y<0?saturate(1-s*s):saturate(e.y+.5-abs(e.x))));g=float4(e.w,1,0,e.y<0?0:o.a);}      // g: for Gather
)";
enum{Fine,Middle,Coarse,Strips};static int Seg[Strips]={3,2,1};static std::string before;const UINT Row=256;static UINT most(int k){return 65536u/UINT(Seg[k]*2+2);}      // pieces in one draw: the corners have 16-bit numbers
static IDirect3DVertexShader9* vs=nullptr;static IDirect3DPixelShader9* ps=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static IDirect3DVertexBuffer9* strip[Strips]={};static IDirect3DIndexBuffer9* order[Strips]={};
// light: the text that defines light(), inn(), fin() and sunLit(). last: done(), the last step of a pixel, for the game's grading and fog. mk: the device that makes things (the one underneath the game's)
typedef HRESULT(STDMETHODCALLTYPE* Dip)(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);static Dip dip=nullptr;      // the game: DrawIndexedPrimitive past our own hook
static void made(IDirect3DDevice9* mk,pD3DCompile cc);      // Gather's two programs
static bool ready(IDirect3DDevice9* mk,pD3DCompile cc,const std::string& light,std::string& why,const std::string& last=" float3 done(float3 c,float l,float d){return c;}\n"){const std::string pt=last+pixel;
 if(vs&&ps&&decl&&strip[Coarse]&&order[Coarse])return true;const std::string v=before+std::string(head_)+light+main_;ID3DBlob *b=nullptr,*e=nullptr;
 if(FAILED(cc(v.c_str(),v.size(),"hairs",nullptr,nullptr,"main","vs_3_0",0,0,&b,&e))||!b){why=e?(const char*)e->GetBufferPointer():"?";if(e)e->Release();return false;}if(e)e->Release();e=nullptr;HRESULT h=mk->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vs);b->Release();b=nullptr;if(FAILED(h)){why="vertex shader refused";return false;}
 if(FAILED(cc(pt.c_str(),pt.size(),"hairs",nullptr,nullptr,"main","ps_3_0",0,0,&b,&e))||!b){why=e?(const char*)e->GetBufferPointer():"?";if(e)e->Release();return false;}if(e)e->Release();h=mk->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps);b->Release();if(FAILED(h)){why="pixel shader refused";return false;}made(mk,cc);
 static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_SHORT2,0,D3DDECLUSAGE_POSITION,0},D3DDECL_END()};if(FAILED(mk->CreateVertexDeclaration(el,&decl))){why="layout refused";return false;}
 for(int k=0;k<Strips;k++){const UINT n=most(k),c=UINT(Seg[k]*2+2);std::vector<short> f(size_t(n)*c*2);std::vector<WORD> ix;ix.reserve(size_t(n)*Seg[k]*6);for(UINT i=0;i<n;i++){for(UINT j=0;j<c;j++){f[(size_t(i)*c+j)*2]=short(i);f[(size_t(i)*c+j)*2+1]=short(j);}for(int g=0;g<Seg[k];g++)for(int q:{0,1,2,2,1,3})ix.push_back(WORD(i*c+g*2+q));}
  void* p=nullptr;if(FAILED(mk->CreateVertexBuffer(UINT(f.size()*2),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&strip[k],nullptr))||FAILED(strip[k]->Lock(0,0,&p,0))){why="no buffer";return false;}memcpy(p,f.data(),f.size()*2);strip[k]->Unlock();if(FAILED(mk->CreateIndexBuffer(UINT(ix.size()*2),D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&order[k],nullptr))||FAILED(order[k]->Lock(0,0,&p,0))){why="no buffer";return false;}memcpy(p,ix.data(),ix.size()*2);order[k]->Unlock();}return true;
}
// Hairs leave their distance behind: what comes after them (the winter haze and the flakes of Flakes.h, soft edges) goes by the depth and would take a hair beyond the outline for the far wall behind it. Hairs lie over one another
// half transparent, so no single one of them can write the depth: every hair lays its distance into a second picture, blended like its colour, and at the end one rectangle turns that into depth where the hair
// is as good as solid. Where it covers a part of a pixel the haze takes that part from the same picture (PS_HAZE in Flakes.h): depth can only be all or nothing.
namespace Gather {
static IDirect3DTexture9* t=nullptr;static IDirect3DSurface9 *s=nullptr,*was=nullptr;static UINT w=0,h=0;static IDirect3DVertexShader9* vs=nullptr;static IDirect3DPixelShader9* ps=nullptr;static bool bad=false,on=false;static RECT r={};
static const char* const vtext="float4 rect:register(c40);float4 size:register(c41);void main(float2 id:POSITION,out float4 p:POSITION,out float2 t:TEXCOORD0){const float y=floor(id.y*.5);t=lerp(rect.xy,rect.zw,float2(id.y-y*2,y));p=float4(t.x*2-1-size.x,1-t.y*2+size.y,0,1);}";
static const char* const ptext="sampler2D G:register(s0);float4 k:register(c0);void main(float2 t:TEXCOORD0,out float4 c:COLOR0,out float z:DEPTH){const float2 g=tex2Dlod(G,float4(t,0,0)).rg;clip(g.g-k.z);c=0;z=saturate(k.x+k.y*g.g/max(g.r,.01));}";
static bool ready(IDirect3DDevice9* mk,pD3DCompile cc){if(vs&&ps)return true;if(bad)return false;ID3DBlob *b=nullptr,*e=nullptr;bad=true;if(SUCCEEDED(cc(vtext,strlen(vtext),"hairs",nullptr,nullptr,"main","vs_3_0",0,0,&b,&e))&&b){mk->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vs);b->Release();b=nullptr;}if(e)e->Release();e=nullptr;
 if(SUCCEEDED(cc(ptext,strlen(ptext),"hairs",nullptr,nullptr,"main","ps_3_0",0,0,&b,&e))&&b){mk->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps);b->Release();}if(e)e->Release();bad=!vs||!ps;return !bad;}
static void lost(){if(was)was->Release();if(s)s->Release();if(t)t->Release();if(vs)vs->Release();if(ps)ps->Release();was=s=nullptr;t=nullptr;vs=nullptr;ps=nullptr;bad=on=false;w=h=0;}
// after begin(): the picture beside the one that is being drawn into. area: where hairs can be
static bool start(IDirect3DDevice9* d,IDirect3DDevice9* mk,const RECT& area){on=false;if(bad||!vs||!ps)return false;IDirect3DSurface9* o=nullptr;D3DSURFACE_DESC q={};if(FAILED(d->GetRenderTarget(0,&o))||!o)return false;o->GetDesc(&q);o->Release();if(q.MultiSampleType!=D3DMULTISAMPLE_NONE)return false;
 if(!t||w!=q.Width||h!=q.Height){if(s)s->Release();if(t)t->Release();s=nullptr;t=nullptr;w=q.Width;h=q.Height;if(FAILED(mk->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_G16R16F,D3DPOOL_DEFAULT,&t,nullptr))||FAILED(t->GetSurfaceLevel(0,&s))){bad=true;return false;}}
 r=area;r.left=std::max(0L,r.left);r.top=std::max(0L,r.top);r.right=std::min(LONG(w),r.right);r.bottom=std::min(LONG(h),r.bottom);if(r.left>=r.right||r.top>=r.bottom||FAILED(d->ColorFill(s,&r,0)))return false;if(FAILED(d->GetRenderTarget(1,&was)))was=nullptr;if(FAILED(d->SetRenderTarget(1,s))){bad=true;if(was)was->Release();was=nullptr;return false;}d->SetRenderState(D3DRS_COLORWRITEENABLE1,3);return on=true;}
// before end(): from the picture into the depth. vp: as in View
static void stop(IDirect3DDevice9* d,const float* vp,float enough){if(!on)return;on=false;d->SetRenderTarget(1,was);if(was)was->Release();was=nullptr;d->SetRenderState(D3DRS_COLORWRITEENABLE1,15);int m=0;for(int i=1;i<3;i++)if(fabsf(vp[i*4+3])>fabsf(vp[m*4+3]))m=i;const float a=vp[m*4+2]/vp[m*4+3],b=vp[14]-a*vp[15];
 const float c[8]={r.left/float(w),r.top/float(h),r.right/float(w),r.bottom/float(h),1.f/w,1.f/h,0,0},k[4]={a,b,enough,0};IDirect3DBaseTexture9* old=nullptr;d->GetTexture(0,&old);static const D3DSAMPLERSTATETYPE ss[]={D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE};static const DWORD sv[]={D3DTEXF_POINT,D3DTEXF_POINT,D3DTEXF_NONE,0};DWORD o[4];for(int i=0;i<4;i++){d->GetSamplerState(0,ss[i],&o[i]);d->SetSamplerState(0,ss[i],sv[i]);}
 d->SetTexture(0,t);d->SetVertexShader(vs);d->SetPixelShader(ps);d->SetVertexShaderConstantF(40,c,2);d->SetPixelShaderConstantF(0,k,1);d->SetRenderState(D3DRS_ALPHABLENDENABLE,0);d->SetRenderState(D3DRS_COLORWRITEENABLE,0);d->SetRenderState(D3DRS_ZWRITEENABLE,1);d->SetStreamSource(0,strip[Coarse],0,4);d->SetIndices(order[Coarse]);if(dip)dip(d,D3DPT_TRIANGLELIST,0,0,4,0,2);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,4,0,2);
 d->SetTexture(0,old);if(old)old->Release();for(int i=0;i<4;i++)d->SetSamplerState(0,ss[i],o[i]);}
}
static void lost(){Gather::lost();if(vs)vs->Release();if(ps)ps->Release();if(decl)decl->Release();for(int k=0;k<Strips;k++){if(strip[k])strip[k]->Release();if(order[k])order[k]->Release();strip[k]=nullptr;order[k]=nullptr;}vs=nullptr;ps=nullptr;decl=nullptr;}
static void made(IDirect3DDevice9* mk,pD3DCompile cc){Gather::ready(mk,cc);}
struct Card{IDirect3DTexture9 *t=nullptr,*hang=nullptr;UINT hangs=1;std::shared_ptr<Tress::Guides> guides;      /* TressHair.h; hang: on which guides each hair hangs */ UINT rows=0,first[Hrs::Lists]={},count[Hrs::Lists]={};std::vector<Hrs::Part> part[Hrs::Lists];float o[4]={},radius[8]={},keep[Hrs::Lists]={1};UINT bytes=0,hairs=0;float reach=0;      /* how far the hairs go from their roots, 95 of 100 stay below */ UINT told[3]={};uint64_t name=0;mutable bool said=false;      /* hairs in the file, hairs and pieces taken; for the count in the log */ void off(){for(auto q:{&t,&hang}){if(*q)(*q)->Release();*q=nullptr;}guides.reset();}};
static const bool farSide=true;      // only as long as HairLight.h lights roots that look away further than -.46 (there map.w = round_(card)-.01): without that light they are a black strip beside the hair
static float round_(const Card& c){return !farSide||c.reach<.06f?-.45f:c.reach>.12f?-1.01f:-.45f-.56f*(c.reach-.06f)/.06f;}      // the hairs of the far side of the head: a short one ends behind it, the ends of long ones show beside it (from[4]: how far a root may look away)
struct Turns{IDirect3DTexture9* t=nullptr;float row=.5f;};      // what the guides of one person do now (Tress::State::now, 1024 wide, a row for each person). Without t the hair stays as it was cut
static IDirect3DTexture9* floats(IDirect3DDevice9* mk,UINT w,UINT h,const std::function<void(BYTE*,INT)>& fill){IDirect3DTexture9 *s=nullptr,*t=nullptr;D3DLOCKED_RECT q;if(FAILED(mk->CreateTexture(w,h,1,0,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,&t,nullptr)))return nullptr;if(FAILED(mk->CreateTexture(w,h,1,0,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,&s,nullptr))||FAILED(s->LockRect(0,&q,nullptr,0))){if(s)s->Release();t->Release();return nullptr;}fill((BYTE*)q.pBits,q.Pitch);s->UnlockRect(0);const HRESULT e=mk->UpdateTexture(s,t);s->Release();if(FAILED(e)){t->Release();return nullptr;}return t;}
static bool upload(IDirect3DDevice9* mk,const Hrs::Ready& r,Card& c){c.off();if(r.i.empty())return false;c.rows=UINT((r.i.size()+Row-1)/Row);c.bytes=c.rows*Row*64;c.t=floats(mk,Row*4,c.rows,[&](BYTE* p,INT n){for(size_t i=0;i<r.i.size();i++)Hrs::texels(r.i[i],(float*)(p+(i/Row)*n)+(i%Row)*16);});if(!c.t)return false;
 const size_t m=r.hang.size()/4;if(m&&r.guides){c.hangs=UINT((m+1023)/1024);c.hang=floats(mk,1024,c.hangs,[&](BYTE* p,INT n){for(size_t k=0;k*4096<r.hang.size();k++)memcpy(p+k*n,&r.hang[k*4096],std::min<size_t>(4096,r.hang.size()-k*4096)*4);});if(c.hang){c.bytes+=c.hangs*16384;c.guides=r.guides;}}
 for(int k=0;k<Hrs::Lists;k++){c.first[k]=r.first[k];c.count[k]=r.count[k];c.keep[k]=r.keep[k];c.part[k]=r.part[k];}memcpy(c.o,r.o,16);memcpy(c.radius,r.radius,24);c.hairs=r.hairs;c.reach=r.reach;
 return true;}
struct Taste{float inside=1.5f,floor_=.34f,solid=1,contact=.30f,g1=110,g2=22,k1=.085f,k2=.16f,wide=1,least=1.0f,many=2.5f,enough=.95f,paint=0;};static Taste taste;
struct View{float vp[16],eye[3];int w=0,h=0;float zoom=1;};      // vp: rows, for a row vector. zoom: 1 / tan(half the picture's height)
static int pick(const Card& c,float keep){int l=Hrs::Lists-1;while(l>0&&c.keep[l]<keep-1e-4f)l--;return l;}      // the shortest list that has so many
// Which share of the hairs is drawn: as many as are needed to cover the same when each is as wide as one pixel. More cannot be seen, they would be thinner than a pixel. full > 0: tests, that share whatever the distance
static float full=0;static float share(const Card& c,const View& v,float d){if(full>0)return std::min(full,c.keep[0]);const float pixel=2*std::max(.15f,d)/(v.zoom*std::max(1,v.h));return std::min(c.keep[0],std::max(.006f,.002f*std::max(.02f,c.radius[0])*taste.wide/pixel*taste.many));}
static UINT calls=0,sent=0,hairs=0,turned=0;      // of the last head
// states common to all heads of a frame: call once, then draw() for each head; light constants and shadow pictures are the caller's
static void begin(IDirect3DDevice9* d){d->SetVertexDeclaration(decl);d->SetVertexShader(vs);d->SetPixelShader(ps);static const DWORD s[][2]={{D3DRS_ZENABLE,1},{D3DRS_ZWRITEENABLE,0},{D3DRS_ZFUNC,D3DCMP_LESSEQUAL},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_ALPHATESTENABLE,0},{D3DRS_ALPHABLENDENABLE,1},{D3DRS_SRCBLEND,D3DBLEND_SRCALPHA},{D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA},{D3DRS_BLENDOP,D3DBLENDOP_ADD},{D3DRS_SEPARATEALPHABLENDENABLE,0},{D3DRS_COLORWRITEENABLE,7}};for(auto& q:s)d->SetRenderState(D3DRENDERSTATETYPE(q[0]),q[1]);const DWORD S=D3DVERTEXTEXTURESAMPLER1;for(auto q:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})d->SetSamplerState(S,q,D3DTEXF_POINT);d->SetSamplerState(S,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(S,D3DSAMP_SRGBTEXTURE,0);for(auto q:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(S,q,D3DTADDRESS_CLAMP);for(DWORD t:{DWORD(D3DVERTEXTEXTURESAMPLER2),DWORD(D3DVERTEXTEXTURESAMPLER3)}){for(auto q:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})d->SetSamplerState(t,q,D3DTEXF_POINT);d->SetSamplerState(t,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(t,D3DSAMP_SRGBTEXTURE,0);for(auto q:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(t,q,D3DTADDRESS_CLAMP);}}
static void end(IDirect3DDevice9* d){d->SetTexture(D3DVERTEXTEXTURESAMPLER2,nullptr);d->SetTexture(D3DVERTEXTEXTURESAMPLER3,nullptr);d->SetTexture(D3DVERTEXTEXTURESAMPLER1,nullptr);d->SetRenderState(D3DRS_ALPHABLENDENABLE,0);d->SetRenderState(D3DRS_ZWRITEENABLE,1);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);}
// world: four rows; bones: 3 x 4 floats each, as the game's vertex shader has them from c64. Returns the pieces drawn
static UINT draw(IDirect3DDevice9* d,const Card& c,const View& v,const float* world,const float* bones,int nb,float dist,bool contact=true,float cap=1,const Turns& turns=Turns()){
 calls=sent=turned=0;if(!c.t)return 0;const float keep=std::min(share(c,v,dist),cap);hairs=UINT(keep*c.hairs);const int l=pick(c,keep);const int k=dist<1?Fine:dist<2.6f?Middle:Coarse;float c30[4]={v.zoom*v.h*.5f,v.w*.5f,v.h*.5f,keep},eye[4]={v.eye[0],v.eye[1],v.eye[2],0},how[4]={taste.wide,taste.least,0,taste.paint},from[8]={0,float(Seg[k]),1.f/c.rows,0,round_(c),0,.0006f,0};const float t[8]={taste.inside,taste.floor_,taste.solid,taste.contact,taste.g1,taste.g2,taste.k1,taste.k2};
 d->SetVertexShaderConstantF(24,v.vp,4);d->SetVertexShaderConstantF(28,eye,1);d->SetVertexShaderConstantF(29,c.o,1);d->SetVertexShaderConstantF(32,world,4);d->SetVertexShaderConstantF(36,t,2);d->SetVertexShaderConstantF(38,c.radius,2);d->SetVertexShaderConstantF(64,bones,UINT(nb)*3);d->SetTexture(D3DVERTEXTEXTURESAMPLER1,c.t);const bool moves=c.hang&&turns.t;const float bends[4]={moves?1.f:0.f,1.f/c.hangs,turns.row,0};d->SetVertexShaderConstantF(45,bends,1);d->SetTexture(D3DVERTEXTEXTURESAMPLER2,moves?c.hang:nullptr);d->SetTexture(D3DVERTEXTEXTURESAMPLER3,moves?turns.t:nullptr);
 auto go=[&](UINT first,UINT count,int kind){while(count){const UINT n=std::min(count,most(kind));from[0]=float(first);d->SetVertexShaderConstantF(40,from,2);if(dip)dip(d,D3DPT_TRIANGLELIST,0,0,n*UINT(Seg[kind]*2+2),0,n*UINT(Seg[kind])*2);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,n*UINT(Seg[kind]*2+2),0,n*UINT(Seg[kind])*2);first+=n;count-=n;calls++;sent+=n;}};auto kind=[&](int q){d->SetStreamSource(0,strip[q],0,4);d->SetIndices(order[q]);from[1]=float(Seg[q]);};
 if(contact&&dist<5&&taste.contact>0){how[2]=1;const int m=std::min(l+1,Hrs::Lists-1);c30[3]=std::min(keep,c.keep[m]);      /* half of the hairs, drawn wider, give the same soft shade */ d->SetVertexShaderConstantF(31,how,1);d->SetVertexShaderConstantF(30,c30,1);kind(Coarse);from[4]=.24f;go(c.first[m],c.count[m],Coarse);from[4]=round_(c);how[2]=0;c30[3]=keep;}
 // Without the collected distance (Gather, below): the hairs that can stand beyond the outline of short hair are drawn a second time, distance only. On long hair that tears holes, there it is left out
 auto depths=[&](float limit){const int m=std::min(l+1,Hrs::Lists-1);c30[3]=std::min(keep,c.keep[m]);how[2]=2;from[5]=limit;static const DWORD s[][3]={{D3DRS_COLORWRITEENABLE,0,7},{D3DRS_ZWRITEENABLE,1,0},{D3DRS_ALPHATESTENABLE,1,0},{D3DRS_ALPHABLENDENABLE,0,1}};for(auto& q:s)d->SetRenderState(D3DRENDERSTATETYPE(q[0]),q[1]);d->SetRenderState(D3DRS_ALPHAREF,56);d->SetRenderState(D3DRS_ALPHAFUNC,D3DCMP_GREATER);
  d->SetVertexShaderConstantF(31,how,1);d->SetVertexShaderConstantF(30,c30,1);const int q=std::min(k+1,int(Coarse));kind(q);go(c.first[m],c.count[m],q);for(auto& r:s)d->SetRenderState(D3DRENDERSTATETYPE(r[0]),r[2]);d->SetRenderState(D3DRS_ALPHAREF,65);how[2]=0;from[5]=0;c30[3]=keep;};
 d->SetVertexShaderConstantF(30,c30,1);d->SetVertexShaderConstantF(31,how,1);kind(k);struct See{float d;const Hrs::Part* p;};See see[16];int n=0;for(auto& p:c.part[l]){if(n>15)break;float m[2][3];for(int q=0;q<2;q++){const float* s=q?p.dir:p.mid;float b[3];const float* B=bones+std::min(int(p.bone),nb-1)*12;for(int r=0;r<3;r++)b[r]=B[r*4]*s[0]+B[r*4+1]*s[1]+B[r*4+2]*s[2]+(q?0:B[r*4+3]);for(int r=0;r<3;r++)m[q][r]=b[0]*world[r]+b[1]*world[4+r]+b[2]*world[8+r]+(q?0:world[12+r]);}
  float e[3]={v.eye[0]-m[0][0],v.eye[1]-m[0][1],v.eye[2]-m[0][2]};const float z=sqrtf(e[0]*e[0]+e[1]*e[1]+e[2]*e[2]),f=(e[0]*m[1][0]+e[1]*m[1][1]+e[2]*m[1][2])/std::max(1e-4f,z);const float turn=acosf(std::min(1.f,std::max(-1.f,f)))-acosf(std::min(1.f,std::max(-1.f,p.cone)));if((!farSide||c.reach<.06f)&&turn>2.05f){turned+=p.count;continue;}see[n++]={z,&p};}      // even the hair that is turned to us most looks away by 27 degrees: a hair of a centimetre stands above the edge of the head from there
 std::sort(see,see+n,[](const See& a,const See& b){return a.d>b.d;});{const UINT shade=sent;for(int i=0;i<n;i++)go(see[i].p->first,see[i].p->count,k);sent-=shade;}
 if(!Gather::on&&c.reach<.09f)depths(.55f);
 return sent;
}
}
