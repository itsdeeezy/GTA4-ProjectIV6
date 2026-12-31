// The light of single hairs is the light of the skin they stand on. The game has lit the head already: finished picture / colour = what arrives there, with its sun and shadow, its lamps, sky, grading and exposure.
// So before the hairs are drawn a small picture is made, one dot a hair piece: where its root lies in the picture, finished colour and own colour are read there (five places within 3 mm, only where the head itself
// is seen) and divided. Roots behind the outline ask a little further round the head, towards the viewer. HairPass.h multiplies this light with the hair's own colour: a hair is then as bright as the
// painted hair on the same place, by day, at dusk and at night, whatever the game does there. Lab: skinlab.cpp with HAIR_LAB; game: HairShow.h.
#pragma once
#include "HeadLight.h"
namespace HairLight {
constexpr int Rows=4096;static IDirect3DTexture9* lit=nullptr;static IDirect3DSurface9* to=nullptr;static IDirect3DPixelShader9* ps=nullptr;static IDirect3DVertexShader9* vs=nullptr;static int row=0;
// for HairPass::ready(): how the vertex shader of the hairs takes this light. s0: lit. c42: row of the piece's dot minus its row in the hair picture, 1/Rows, gain, glossy | c43: towards the sun, w how much of a sun there is
static const char* const vertex=R"(
#define BORROW
 sampler2D Lit:register(s0);float4 lit:register(c42);float4 key:register(c43);float4 tone:register(c44);float4 night:register(c46);
 bool sunLit(){return key.w>.02;}
 // two dots a piece: at its beginning and at its end (lit.z = 1), so that the light runs on from piece to piece. With one light for 4 cm of hair the edge of a lamp's shadow was a row of steps on the crown (24 Dec, night)
 float4 arrives(float2 at,float t){const float y=(at.y+lit.x+.5)*lit.y;const float4 a=tex2Dlod(Lit,float4((at.x*2+.5)/512,y,0,0));[branch]if(lit.z<.5)return a;const float4 b=tex2Dlod(Lit,float4((at.x*2+1.5)/512,y,0,0));return lerp(a,b,b.a>0?(a.a>0?t:1):0);}
)";
static const char* const pixel=R"(
 sampler2D Hair:register(s0);sampler2D Shot:register(s1);sampler2D Alb:register(s2);sampler2D Far:register(s3);
 float4 eye:register(c0);      // w: 1 = there is a picture of distances
 float4 scr:register(c1);      // 1/w, 1/h, dots a metre at one metre, -
 float4 map:register(c2);      // row in the hair picture minus row here, 1/rows of the hair picture (below 0: only the beginnings of the pieces, not their ends), share of the hairs that is drawn, how far a root may look away
 float4 M[3]:register(c3);row_major float4x4 VP:register(c6);float4 mid:register(c10);float4 plain:register(c11);      // place of a number in the world | the middle of the head, its radius | the light when nothing is seen
 static const float2 T[4]={float2(.75,.35),float2(-.35,.75),float2(-.75,-.35),float2(.35,-.75)};
 // A place as bright as the picture can be hardly counts: what is cut off there is red first, and divided by the colour of skin the rest was a green light (brow hairs under a lamp, 24 Dec)
 void look(float3 p,float reach,float left,inout float3 c,inout float3 a,inout float n,float far=1){float4 q=mul(float4(p,1),VP);[branch]if(q.w<.05)return;const float2 u=q.xy/q.w*float2(.5,-.5)+.5+.5*scr.xy,r=max(1.3,.0028*scr.z/q.w)*scr.xy;
  [unroll]for(int k=0;k<4;k++){const float2 s=u+T[k]*r*far;const float d=tex2Dlod(Far,float4(s,0,0)).r;float w=lerp(1,smoothstep(reach,reach*.5,abs(d-q.w)),eye.w)*left;w*=all(s==saturate(s))?1:0;const float3 seen=tex2Dlod(Shot,float4(s,0,0)).rgb;w*=1-.97*smoothstep(.90,.985,max(seen.r,max(seen.g,seen.b)));c+=seen*w;a+=max(tex2Dlod(Alb,float4(s,0,0)).rgb,.03)*w;n+=w*.25;}}
 // how far each channel of a colour can be divided by: red hair has next to no green and blue, what is seen there is gloss and rounding
 float3 sure(float3 a){return smoothstep(.14,.42,a/max(max(a.r,a.g),max(a.b,.001)));}
 // skin that gets as much light as the place in question counts most: what the lamp lights is orange, the shade beside it blue. l: the channels to compare by, L: how bright it is there
 void skin(float3 p,float3 l,float L,inout float3 c,inout float3 a){float3 c1=0,a1=0;float n=0;look(p,.05,1,c1,a1,n);[branch]if(n>.2){const float3 s=sure(a1),m=a1/(n*4);const float q=log2(max(dot(l,c1/a1),.004)/L),w=min(s.g,s.b)*smoothstep(.10,.35,m.g)/(.03+q*q);c+=c1/a1*w;a+=w;}}
 float4 main(float2 px:VPOS):COLOR0{const float2 dot_=floor(px),f=float2(floor(dot_.x*.5),dot_.y);const bool end=dot_.x-2*f.x>.5;clip(end&&map.y<0?-1:1);const float2 uv=float2((f.x*4+.5)/1024,(f.y+map.x+.5)*abs(map.y));const float4 v=tex2Dlod(Hair,float4(uv,0,0)),x=tex2Dlod(Hair,float4(uv+float2(2./1024,0),0,0));
  float rank=x.w-floor(x.w/65536)*65536-32768;rank=(rank<-.5?-1-rank:rank)/32767;clip(map.z*4-rank);      // brows and lashes stay up to four times the share
  const float3 h=(v-floor(v/65536)*65536-32768).xyz;const float2 e=(floor(x/65536).xy-128)/127.5;float3 N=float3(e,1-abs(e.x)-abs(e.y));if(N.z<0)N.xy=(1-abs(N.yx))*(N.xy>=0?1:-1);
  float3 p=float3(dot(M[0],float4(h,1)),dot(M[1],float4(h,1)),dot(M[2],float4(h,1)));N=normalize(float3(dot(M[0].xyz,N),dot(M[1].xyz,N),dot(M[2].xyz,N)));
  const float3 V=normalize(eye.xyz-p);[branch]if(dot(N,V)<map.w)return 0;      // on the other side of the head: never drawn (HairPass::round_)
  [branch]if(end){float3 h1=tex2Dlod(Hair,float4(uv+float2(3./1024,0),0,0)).xyz;h1=h1-floor(h1/65536)*65536-32768;p=float3(dot(M[0],float4(h1,1)),dot(M[1],float4(h1,1)),dot(M[2],float4(h1,1)));}
  const float3 t=normalize(V-N*dot(N,V)+1e-4);float3 c=0,a=0;float n=0;
  look(p,.024,1,c,a,n);
  [branch]if(n<.7){look(p+t*.012-N*.0008,.020,.5*(1-n),c,a,n);look(p+t*.030-N*.005,.024,.35*saturate(1-n*1.5),c,a,n);look(p+t*.055-N*.017,.030,.25*saturate(1-n*2),c,a,n);}
  [branch]if(n<.10){const float3 g=normalize(eye.xyz-mid.xyz),s=normalize(cross(g,float3(0,0,1)));look(mid.xyz+g*mid.w,.05,.02,c,a,n);look(mid.xyz+normalize(g+s*.5)*mid.w,.05,.02,c,a,n);look(mid.xyz+normalize(g-s*.5)*mid.w,.05,.02,c,a,n);}
  look(p,.055,1.1,c,a,n,4.5);      // and wider around, 12 mm, softer: the edge of a lamp's shadow is soft on the forehead, on the hair, where each piece of 4 cm has one light, it stood as a row of steps
  [branch]if(n<=.0005)return float4(plain.rgb,0);
  float3 E=c/a;const float3 w=sure(a);
  [branch]if(min(w.r,min(w.g,w.b))<.98){      // strongly coloured: how bright from the channels that are there, its tint from the bright skin of the same head
   const float3 l=float3(.3,.55,.15)*w*a/dot(float3(.3,.55,.15)*w,a),g=normalize(eye.xyz-mid.xyz),s=normalize(cross(g,float3(0,0,1)));const float L=max(dot(l,E),.004),R=mid.w;float3 cs=plain.rgb*.02,as=.02;
   skin(p+g*.01-float3(0,0,.045),l,L,cs,as);skin(p+g*.02-float3(0,0,.085),l,L,cs,as);
   [loop]for(int k=-2;k<=2;k++){const float3 o=mid.xyz+normalize(g+s*(k*.42))*R;skin(o,l,L,cs,as);skin(o-float3(0,0,.055)-g*R*.1,l,L,cs,as);}
   const float3 T=cs/as;E=lerp(T*(L/max(dot(l,T),1e-5)),E,w);}
  return float4(min(E,4),1);}
)";
static bool ready(IDirect3DDevice9* mk,pD3DCompile cc,std::string& why){
 if(!lit){if(FAILED(mk->CreateTexture(512,Rows,1,D3DUSAGE_RENDERTARGET,D3DFMT_A16B16G16R16F,D3DPOOL_DEFAULT,&lit,nullptr))||FAILED(lit->GetSurfaceLevel(0,&to))){why="no picture for the light";return false;}}if(ps&&vs)return true;
 auto make=[&](const char* t,const char* kind)->ID3DBlob*{ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(t,strlen(t),"hair light",nullptr,nullptr,"main",kind,0,0,&b,&e))){why=e?(const char*)e->GetBufferPointer():"?";b=nullptr;}if(e)e->Release();return b;};
 if(ID3DBlob* b=make("float4 main(float4 p:POSITION):POSITION{return p;}","vs_3_0")){mk->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vs);b->Release();}if(ID3DBlob* b=make(pixel,"ps_3_0")){mk->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps);b->Release();}return vs&&ps;
}
static void lost(){if(to)to->Release();if(lit)lit->Release();if(vs)vs->Release();if(ps)ps->Release();to=nullptr;lit=nullptr;vs=nullptr;ps=nullptr;}
struct In{IDirect3DTexture9 *shot=nullptr,*alb=nullptr,*far_=nullptr;float plain[3]={.5f,.5f,.5f};};      // finished picture, colours, distances (may be missing), all as large as the view
// Once a frame, then one() for every head. The caller keeps render target, depth and view and puts them back.
static void begin(IDirect3DDevice9* d,const In& in,const HairPass::View& v){row=0;d->SetRenderTarget(0,to);d->SetDepthStencilSurface(nullptr);D3DVIEWPORT9 q={0,0,512,DWORD(Rows),0,1};d->SetViewport(&q);static const DWORD s[][2]={{D3DRS_ZENABLE,0},{D3DRS_ZWRITEENABLE,0},{D3DRS_ALPHABLENDENABLE,0},{D3DRS_ALPHATESTENABLE,0},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_COLORWRITEENABLE,15}};for(auto& r:s)d->SetRenderState(D3DRENDERSTATETYPE(r[0]),r[1]);
 d->SetFVF(D3DFVF_XYZW);d->SetVertexShader(vs);d->SetPixelShader(ps);IDirect3DTexture9* t[3]={in.shot,in.alb,in.far_};for(int k=0;k<4;k++){if(k)d->SetTexture(k,t[k-1]);const DWORD f=D3DTEXF_POINT;d->SetSamplerState(k,D3DSAMP_MINFILTER,f);d->SetSamplerState(k,D3DSAMP_MAGFILTER,f);d->SetSamplerState(k,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(k,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(k,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(k,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);}
 const float c[2][4]={{v.eye[0],v.eye[1],v.eye[2],in.far_?1.f:0.f},{1.f/v.w,1.f/v.h,v.zoom*v.h*.5f,0}},p[4]={in.plain[0],in.plain[1],in.plain[2],0};d->SetPixelShaderConstantF(0,c[0],2);d->SetPixelShaderConstantF(6,v.vp,4);d->SetPixelShaderConstantF(11,p,1);}
// The dots of the pieces of list l. bone: the head's. at: what goes to c42.x for this head. mid: the middle of the head in the world
static int rows(const HairPass::Card& c,int l){return int((c.first[l]+c.count[l]+HairPass::Row-1)/HairPass::Row)-int(c.first[l]/HairPass::Row);}
static bool same(const HairPass::Card& c,int l,float& at){const int n=rows(c,l);if(n<1||row+n>Rows)return false;at=float(row-int(c.first[l]/HairPass::Row));row+=n;return true;}      // instead of one(): this head's light of the last picture is still there, in the same rows
static bool one(IDirect3DDevice9* d,const HairPass::Card& c,int l,const float* W,const float* bones,int bone,const float* mid,float& at,float share=1,bool ends=true){
 const int first=int(c.first[l]/HairPass::Row),n=int((c.first[l]+c.count[l]+HairPass::Row-1)/HairPass::Row)-first;if(n<1||row+n>Rows)return false;at=float(row-first);
 const float* B=bones+bone*12;float M[3][4];for(int r=0;r<3;r++){float o[4];for(int k=0;k<4;k++)o[k]=B[k]*W[r]+B[4+k]*W[4+r]+B[8+k]*W[8+r]+(k==3?W[12+r]:0);M[r][3]=o[3]+o[0]*c.o[0]+o[1]*c.o[1]+o[2]*c.o[2];for(int k=0;k<3;k++)M[r][k]=o[k]*c.o[3];}
 const float m[4]={float(first-row),(ends?1.f:-1.f)/c.rows,share,HairPass::round_(c)-.07f},q[4]={mid[0],mid[1],mid[2],.095f};d->SetPixelShaderConstantF(2,m,1);d->SetPixelShaderConstantF(3,M[0],3);d->SetPixelShaderConstantF(10,q,1);d->SetTexture(0,c.t);
 const float y0=1-2*(row-.5f)/Rows,y1=1-2*(row+n-.5f)/Rows,x0=-1-1.f/512,x1=1-1.f/512;const float v[4][4]={{x0,y0,0,1},{x1,y0,0,1},{x0,y1,0,1},{x1,y1,0,1}};row+=n;return SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,v,16));}
static void end(IDirect3DDevice9* d){for(int k=0;k<4;k++)d->SetTexture(k,nullptr);}

// ---- Real: the light of hair itself, not that of the skin below (which made it one even brown with a grey sheen on top). The light round the head is in HeadLight.h. A hair is a glass thread with colour in it (Marschner 2003;
// short forms after d'Eon and Karis): R mirrors in the colour of the light, moved towards the root; TT goes through and takes colour; TRT goes in, comes back and takes the colour twice, moved towards the tip.
// Then the light that has gone from hair to hair (dual scattering, simple form): it is what makes hair have a body. All in real light; the numbers of `k` were fitted to Blender's hair (bench.py), light by light.
// Drawn with HairPass::draw(): only the end of its vertex text and the pixel text are other ones. HairPass.h belongs to HAIR, so the text is changed here when it is made (see NOTES_LIGHT.md).
namespace Real {
// The light is worked out at the corners of a hair, not at every dot (that cost 2 ms a head instead of .5), and what stands before it in the light once a frame at two places of every piece.
static IDirect3DVertexShader9 *vs=nullptr,*vsKey=nullptr,*vsKept=nullptr,*vsPiece=nullptr;static IDirect3DPixelShader9 *ps=nullptr,*psFirst=nullptr,*psLayers=nullptr,*psPiece=nullptr;
struct Fit{float R=.78f,TT=.5f,TRT=4.5f,many=.59f,skyR=.67f,skyT=1,skyMany=.90f,spread=.0f,before=.30f,deep=.60f;};static Fit fit;static float terms[4]={1,1,1,1};      // terms: tests, which parts are drawn
static const char* const before_=R"(
#define BORROW
 sampler2D Open:register(s0);float4 lit:register(c42);float4 key:register(c43);float4 tone:register(c44);
 bool sunLit(){return false;}
 float4 arrives(float2 at,float t){return 1;}
)";
static const char* const lightText=R"(
 float4 gradeR:register(c250);float4 gradeG:register(c251);float4 gradeB:register(c252);float4 gradeQ:register(c253);      // the game grades its picture before the hairs are drawn: HeadShow::Grade
 float4 kUp:register(c46);float4 kSide:register(c47);float4 kDown:register(c48);float4 kKey:register(c49);float4 kDir:register(c50);float4 kLP[2]:register(c51);float4 kLC[2]:register(c53);float4 k0:register(c55);float4 k1:register(c56);float4 only:register(c57);float4 q0:register(c58);float4 q1:register(c59);float4 q2:register(c60);float4 q3:register(c61);      // q0 to q3: plain numbers. Written into the text they each took a constant of their own, and with the moving hair there were 258 of 256
 float g(float b,float x){return .3989/b*exp(-.5*x*x/(b*b));}
 float F(float c){const float x=1-c,y=x*x;return .0465+.9535*y*y*x;}
 static float mirror=1;      // brow hairs hardly mirror (GROOM: IOR 1.18), or they look blue-grey under the sky
 // one light: what comes back of light on a hair. C: its colour (that of much hair together), b: how rough
 float3 thread(float3 L,float3 V,float3 T,float3 C,float b,float tilt,float sV,float cV){
  const float sL=dot(T,L),cL=sqrt(max(.0004,1-sL*sL)),x=sL+sV,cd=sqrt(saturate(.5+.5*(cV*cL+sV*sL))),VL=dot(V,L);const float cp=clamp((VL-sL*sV)/(cL*cV),-1,1),ch=sqrt(.5+.5*cp);
  const float3 lc=log(C);float3 o=(g(b,x+tilt)*.8+g(b*2.2,x+tilt)*.3)*.25*ch*F(sqrt(saturate(.5+.5*VL)))*k0.x*only.x*mirror;
  {const float a=1.55/cd*.645+.36*cd,h=ch*(1+.6452*(.6-.8*cp)),f=1-F(cd*sqrt(saturate(1-h*h)));o+=g(b*.5,x-tilt*.5)*f*f*exp(lc*(.5*sqrt(saturate(1-h*h/(a*a)))/cd))*exp(q0.x*cp+q0.y)*k0.y*only.y;}
  {const float f=F(cd*.5);o+=g(b*2,x-tilt*2)*(1-f)*(1-f)*f*exp(lc*(.8/cd))*exp(q0.z*cp+q0.w)*k0.z*only.z;}
  return o*3.1416*cL/max(cd*cd,.1);}
 // v: how open to sky, horizon, ground, all round. before: does the light pass the head, how many hairs stand before this one
 float3 hairLight(float3 V,float3 T,float3 N,float3 C,float b,float tilt,float4 v,float2 before){
  const float sV=dot(T,V),cV=sqrt(max(.0004,1-sV*sV));float3 col=0;const float3 C85=pow(C,q3.w),root=sqrt(C);      // C85: the colour of light that went from hair to hair
  // the strongest light: straight light is gone after one or two hairs, what went through them carries on with their colour
  if(kDir.w>.5){const float n_=before.y*k1.w,x=dot(T,kDir.xyz)+sV;const float3 deep=exp(-n_*lerp(.70,.16,root))*C85;col+=kKey.rgb*before.x*(thread(kDir.xyz,V,T,C,b,tilt,sV,cV)*exp(-n_)+deep*(k0.w*only.w)*exp(-3.*x*x));}
  [unroll]for(int j=0;j<2;j++){const float l=kLP[j].w*saturate(dot(N,kLP[j].xyz)*1.15+.22)*min(1,v.w*2);col+=kLC[j].rgb*l*(thread(kLP[j].xyz,V,T,C,b,tilt,sV,cV)+C85*k0.w);}
  // sky, horizon and ground: the ring of directions a hair mirrors to the eye, from the front of it and from both sides (out_ = height of the side ones)
  {const float base=-sV*T.z,out_=T.x*V.y-T.y*V.x;
   const float3 look=(skyThread(V.z+2*base)+q1.w*(skyThread(base+out_)+skyThread(base-out_)))*q1.xyz,soft=lerp(q2.xyz,look,q2.w),open=saturate(v.xyz*q3.xyz),m=kUp.rgb*(look.x*open.x)+kSide.rgb*(look.y*open.y)+kDown.rgb*(look.z*open.z);
   const float gr=1-cV;col+=m*lerp(1,pow(C,.45)*3.2,.36)*((.060+.35*gr*gr*gr)*k1.x*only.x*mirror);      // a part of it has been inside the hair and has its colour: without that grey light makes auburn hair wine red
   // from hair to hair light goes round corners, red furthest
   const float3 far_=lerp(1.0,.34,root),op=max(open,.11);col+=C85*(k1.z*only.w)*(kUp.rgb*soft.x*pow(op.x,far_)+kSide.rgb*soft.y*pow(op.y,far_)+kDown.rgb*soft.z*pow(op.z,far_));}
  return col;}
)";
// end of the vertex shader. The picture Open: 1024 wide, 256 pieces a row; left half two dots a piece (begin, end) of sky, horizon, ground, all round; right half two dots a piece (at 1/4 and 3/4) of what stands before it in the light
static const char* const vsTail=R"(
  // every hair its own brightness (log spread tone.y, as measured hair), roughness (.24 to .45) and tilt of its scales (2 to 4 degrees): no band of shine that runs over all of them
  {const float3 f=frac(rnd*float3(3719,9241,6151));const float own=dot(f,1)*2-3,y=(at_.y+.5)*from.z;
  float4 v=lerp(tex2Dlod(Open,float4((at_.x*2+.5)/1024,y,0,0)),tex2Dlod(Open,float4((at_.x*2+1.5)/1024,y,0,0)),t);float2 before=float2(1,0);
  // her own shoulders stand between the ends of the hair and the ground: Open knows only hair and head. kUp.w = height of the shoulders in mm, kDown.w = how wide (mm x mm, 0 = no body), kSide.w = what they throw back
  if(zone<.5){const float up_=max(0,o.w.z-kUp.w);v.z*=lerp(kSide.w,1,saturate(up_*up_/(up_*up_+kDown.w+.01)));}
  [branch]if(kDir.w>.5)before=saturate(lerp(tex2Dlod(Open,float4((at_.x*2+512.5)/1024,y,0,0)).xy,tex2Dlod(Open,float4((at_.x*2+513.5)/1024,y,0,0)).xy,t*2-.5))*float2(1,16);
  const float3 C=clamp(pow(max(col8.rgb,.004),2.2)*exp(tone.y*own),.0008,.95);if(zone==1)mirror=.15;else if(zone==4)mirror=.45;float3 col=hairLight(V,T,N,C,zone==1?.42:.167*(1+.78*frac(rnd*7577)),.070*(1+frac(rnd*4441)),v,before);
  if(zone==1)col*=float3(1.2,.58,.38);else if(zone==4)col*=.7;      // single hairs flat on warm skin: its light goes through them (measured in Cycles)
  // snow that lies in the hair: how much of it here, and how bright it is. Where it lies is asked at every dot (psMain)
  float3 snow=0;[branch]if(tone.z>.003&&zone<.5){o.w.w=tone.z*smoothstep(.10,.72,N.z)*smoothstep(.30,.75,v.x);snow=.88*(kUp.rgb*(.66*v.x)+kSide.rgb*(.26*v.y)+kDown.rgb*(.08*v.z));if(kDir.w>.5)snow+=.88*kKey.rgb*(before.x*saturate(dot(N,kDir.xyz)*.8+.2)*exp(-.35*before.y));[unroll]for(int j=0;j<2;j++)snow+=.88*kLC[j].rgb*(kLP[j].w*saturate(dot(N,kLP[j].xyz)*.8+.2));}
  {const float3 x=min(pow(max(col,0),1/2.2),gradeQ.w),y=min(pow(max(snow,0),1/2.2),gradeQ.w);o.c=float4(max(0,float3(dot(gradeR,float4(x,1)),dot(gradeG,float4(x,1)),dot(gradeB,float4(x,1)))+gradeQ.xyz*x*x),cover*fade*taste.z);o.s=float4(max(0,float3(dot(gradeR,float4(y,1)),dot(gradeG,float4(y,1)),dot(gradeB,float4(y,1)))+gradeQ.xyz*y*y),tone.w);}o.e.z=0;return o;}}
)";
// The other way (hairway 1): the light the game has laid on the head below each hair, as in HairPass.h, so that hair is as red as the game's own hair in the same light. New: a small neutral gloss on all of it
// (tone.y; without it green and blue were a third of the game's), the gloss of the strongest lamp at night (key), and the snow of psMain.
static const char* const keptTail=R"(
  // which way the hair faces, from its place on the head and not from the piece's own normal: that one changes from piece to piece, and with the gain of a lamp in front (lit.w) each change was an edge in the light on the crown
  float behind=0;if(zone<.5){const float3 q_=normalize(o.w.xyz-float3(0,54,min(o.w.z,585)));behind=1-smoothstep(-.45,.15,q_.y);N=float3(dot(r0.xyz,q_),dot(r1.xyz,q_),dot(r2.xyz,q_));N=normalize(mul(float4(N,0),W).xyz);}
  {float3 a1=pow(max(col8.rgb*E,0),2.2);const float3 e1=pow(max(E,0),2.2);const float dim=zone<.5?taste.y:max(taste.y,.42),occ=lerp(1,dim,deep*sqrt(deep));const float NL=dot(N,l),TL=dot(T,l),sinL=sqrt(saturate(1-TL*TL)),tilt=(frac(rnd*3719)-.5)*.10;
  a1*=1-night.x*behind+lit.w*saturate(NL*1.4);      // night.x: at night the skull under the hair at the back has the light of the open sky, the game's own hair is nearly black there (Snow1370: ours twice as red). What a lamp gives stays
  //      // a lamp in front of the face: the skin below hanging hair sees it from the side only, the hair itself in full
  const float3 H=normalize(l+V);const float t1=dot(normalize(T-N*(.10+tilt)),H),t2=dot(normalize(T+N*(.13+tilt)),H),face=saturate(NL*2.2+.35)*key.w,g1=pow(saturate(1-t1*t1),gloss.x)*face,g2=pow(saturate(1-t2*t2),gloss.y)*face;
  const float t3=dot(normalize(T+N*.05),normalize(float3(0,0,1)+V)),g3=pow(saturate(1-t3*t3),12)*gloss.w*6.25,bare=zone<.5?.55:zone==1||zone==4?.15:.8,even=zone<.5?1.04:zone==1?1:zone==4?.94:1.06;
  const float3 a0=pow(max(col8.rgb,1e-4),2.2),shine=lerp(sqrt(a0/max(max(a0.r,a0.g),max(a0.b,1e-4))),1,.10)*clamp(dot(a0,float3(.3,.55,.15))/.025,.15,1);
  float3 seen=pow(max(a1*((zone==1||zone==4?max(tone.x,1):tone.x)*even*occ*lerp(1,.62+.50*sinL,key.w*.7*saturate(NL*4)))+(e1*shine*(g1*gloss.z+g3*.012)+sqrt(a1*e1)*sqrt(shine)*(g2*gloss.w*.45+g3*.03))*(bare*occ),0),1/2.2);
  [branch]if(zone<.5){seen+=E*float3(1,.92,.80)*(tone.y*sqrt(occ));if(tone.z>.003){o.w.w=tone.z*smoothstep(.52,.88,normalize(o.w.xyz-float3(0,54,585)).z)*(1-.8*deep);const float fl=max(dot(E,float3(.3,.55,.15)),1e-3);o.s=float4(min(clamp(E/fl,float3(.99,.97,.86),float3(1.10,1.01,1.03))*fl*.84,1),tone.w);/* snow is white: the light read off dark red hair made it cyan at dusk *//* on the crown, by the place of the hair: a long hair that hangs has its root's normal all the way down */}}
  o.c=float4(seen,cover*fade*taste.z);o.e.z=0;return o;}}
)";
// two dots a piece in the right half of Open
static const char* const pieceTail=R"(
  o.w=float4(p,s);o.p=float4((512+at_.x*2+t*2-.5)/512-1,1-(at_.y+side*.5)*2*from.z,.5,1);o.c=1;o.e=0;return o;}
)";
static const char* const keyTail=R"(
  o.c=float4(p,cover*fade);o.w=float4(q.z*.50,0,0,0);return o;}
)";
// Flakes in the hair are small balls that stay where the hair was cut (w.xyz, mm): every hair that runs through one is white there, so a flake lies across several hairs and goes with them.
static const char* const psMain=R"(
 float flake(float3 q,float much){const float3 i=floor(q);const float h=frac(sin(dot(i,float3(12.9898,78.233,37.719)))*43758.5453);const float3 m=.42+.16*frac(h*float3(71.3,113.7,191.9));const float r=.17+.24*frac(h*317.1);return h<much?1-smoothstep(r*.7,r,length((q-i-m)*float3(1,1,1.25))):0;}
 void main(float4 c:TEXCOORD0,float4 e:TEXCOORD1,float4 w:TEXCOORD2,float4 s:TEXCOORD3,out float4 o:COLOR0,out float4 gather:COLOR1){
  float a=c.a*saturate(e.y+.5-abs(e.x));clip(a-.002);float3 col=c.rgb;
  [branch]if(w.w>.003){float3 q=w.xyz+s.w*37;q=float3(dot(q,float3(.36,.48,-.8)),dot(q,float3(-.8,.6,0)),dot(q,float3(.48,.64,.6)));q+=1.3*sin(q.yzx*.61+q.zxy*.23)+.5*sin(q.zxy*1.9);      // turned and bent: no rows
   const float3 z=sin(q*.21+1.7*sin(q.yzx*.13));const float m=w.w*saturate(.75+.55*z.x*z.y+.45*z.z);const float white=max(flake(q/9.4,m*1.15),max(flake(q/6.1+13,m*.9),flake(q/3.6+29,m*.3)));col=lerp(col,s.rgb,white*.94);a=lerp(a,sqrt(a),white*.6);}
  o=float4(col,a);gather=float4(e.w,1,0,a);}
)";
static const char* const pieceHead="row_major float4x4 KVP:register(c10);sampler2D KSkin:register(s0);sampler2D KFirst:register(s1);sampler2D KLayers:register(s2);";
static const char* const pieceMain="float4 main(float4 w:TEXCOORD2):COLOR0{float z;const float2 u=keyAt(w.xyz,z);return float4(skinFree(u,z,.004,1.5),hairsBefore(u,z)/16,0,1);}";
static const char* const firstMain="float4 main(float4 c:TEXCOORD0,float4 e:TEXCOORD1,float4 w:TEXCOORD2):COLOR0{clip(c.a*saturate(e.y+.5-abs(e.x))-.004);return w.x;}";
static const char* const layersMain="sampler2D KFirst:register(s1);float4 main(float4 c:TEXCOORD0,float4 e:TEXCOORD1,float4 w:TEXCOORD2,float2 px:VPOS):COLOR0{const float a=c.a*saturate(e.y+.5-abs(e.x)),d=(w.x-tex2Dlod(KFirst,float4((px+.5)/512,0,0)).r)*1000;return a*float4(d<2.5,d>=2.5&&d<6,d>=6&&d<14,d>=14);}";
static bool change(std::string& s,const char* a,const std::string& b){const size_t i=s.find(a);if(i==std::string::npos)return false;s.replace(i,strlen(a),b);return true;}
static bool ready(IDirect3DDevice9* mk,pD3DCompile cc,std::string& why){if(vs&&vsKept&&vsKey&&vsPiece&&ps&&psFirst&&psLayers&&psPiece)return true;D3DCAPS9 cap;if(FAILED(mk->GetDeviceCaps(&cap))||cap.MaxVertexShader30InstructionSlots<1300){why="this card allows only short corner programs, the old hair light stays";return false;}      // ours: 1150 long, the old one 720

 std::string h=HairPass::head_,m=HairPass::main_;const size_t i=m.find("#ifdef BORROW\n  // the light of the skin below"),j=m.find("  const float corner=");if(i==std::string::npos||j==std::string::npos){why="HairPass.h has changed: light text not found";return false;}m.resize(i);
 if(!change(h,"float4 e:TEXCOORD1;","float4 e:TEXCOORD1;float4 w:TEXCOORD2;")||!change(m,"o.c=0;o.e=0;const float nr=from.x+id.x,row=floor(nr/256);","o.c=0;o.e=0;o.w=0;const float nr=from.x+id.x,row=floor(nr/256);const float2 at_=float2(nr-row*256,row);")){why="HairPass.h has changed: corner text not found";return false;}
 auto make=[&](const std::string& t,const char* kind)->ID3DBlob*{ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(t.c_str(),t.size(),"hair light",nullptr,nullptr,"main",kind,0,0,&b,&e))){why=e?(const char*)e->GetBufferPointer():"?";b=nullptr;}if(e)e->Release();return b;};
 auto V=[&](const std::string& t,IDirect3DVertexShader9*& o){if(ID3DBlob* b=make(t,"vs_3_0")){const HRESULT r=mk->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&o);b->Release();if(FAILED(r)){char q[80];sprintf(q,"the card refuses a corner program of %zu letters, %08lx",t.size(),r);why=q;}}return o!=nullptr;};auto P=[&](const std::string& t,IDirect3DPixelShader9*& o){if(ID3DBlob* b=make(t,"ps_3_0")){const HRESULT r=mk->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&o);b->Release();if(FAILED(r)){char q[80];sprintf(q,"the card refuses a pixel program of %zu letters, %08lx",t.size(),r);why=q;}}return o!=nullptr;};
 std::string light=h,lit=m;if(!change(light,"float4 w:TEXCOORD2;","float4 w:TEXCOORD2;float4 s:TEXCOORD3;")||!change(lit,"o.w=0;","o.w=0;o.s=0;")||!change(lit,"p+=org.xyz;[branch]if(bends.x>0","p+=org.xyz;o.w.xyz=p*1000;[branch]if(bends.x>0")){why="HairPass.h has changed: corner text";return false;}
 return V(light+HairLight::vertex+lit+keptTail,vsKept)&&V(std::string(before_)+light+HeadLight::skyText+lightText+lit+vsTail,vs)&&V(before_+h+m+keyTail,vsKey)&&V(before_+h+m+pieceTail,vsPiece)&&P(psMain,ps)&&P(firstMain,psFirst)&&P(layersMain,psLayers)&&P(std::string(pieceHead)+HeadLight::askText+pieceMain,psPiece);}
static void lost(){for(auto v:{&vs,&vsKept,&vsKey,&vsPiece}){if(*v)(*v)->Release();*v=nullptr;}for(auto p:{&ps,&psFirst,&psLayers,&psPiece}){if(*p)(*p)->Release();*p=nullptr;}}
using HeadLight::opened;
static HairPass::View fromLight(const HeadLight::Map& m,const float* mid,const float* L,float part=1){HairPass::View v;memcpy(v.vp,m.vp,64);for(int k=0;k<3;k++)v.eye[k]=mid[k]+L[k]*30;v.w=v.h=HeadLight::Dots;v.zoom=2*part/HeadLight::Size;return v;}
// the hairs of one head into its KeyMap (the head itself lies in m.skin and m.z already). Afterwards render targets, view, shaders and blending are other ones: the caller puts them back
static void keyMap(IDirect3DDevice9* d,HeadLight::Map& m,const HairPass::Card& c,const float* world,const float* bones,int nb,const float* mid,const float* L,float cap,float part=1){
 const HairPass::View v=fromLight(m,mid,L,part);const auto was=HairPass::taste;HairPass::taste.least=1.15f;D3DVIEWPORT9 q={0,0,DWORD(HeadLight::Dots),DWORD(HeadLight::Dots),0,1};for(int k=1;k<4;k++)d->SetRenderTarget(k,nullptr);
 for(int turn=0;turn<2;turn++){d->SetTexture(1,nullptr);d->SetRenderTarget(0,turn?m.layersS:m.firstS);d->SetDepthStencilSurface(m.z);d->SetViewport(&q);d->Clear(0,nullptr,D3DCLEAR_TARGET,turn?0:0x7f7f7f7f,1,0);HairPass::begin(d);d->SetVertexShader(vsKey);d->SetPixelShader(turn?psLayers:psFirst);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);d->SetRenderState(D3DRS_BLENDOP,turn?D3DBLENDOP_ADD:D3DBLENDOP_MIN);
  if(turn){d->SetTexture(1,m.first);for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER})d->SetSamplerState(1,s,s==D3DSAMP_MIPFILTER?D3DTEXF_NONE:D3DTEXF_POINT);}HairPass::draw(d,c,v,world,bones,nb,3.f,false,cap);}
 d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);HairPass::taste=was;}
static void sampler(IDirect3DDevice9* d,DWORD k,IDirect3DBaseTexture9* t){d->SetTexture(k,t);for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})d->SetSamplerState(k,s,D3DTEXF_POINT);d->SetSamplerState(k,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(k,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(k,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(k,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);}
// after keyMap(): what stands before each piece that v shows, into the right half of open. Every second frame is enough. Render targets, view and shaders are other ones afterwards, as with keyMap()
static void pieces(IDirect3DDevice9* d,const HeadLight::Map& m,const HairPass::Card& c,IDirect3DTexture9* open,const HairPass::View& v,const float* world,const float* bones,int nb,float dist){
 IDirect3DSurface9* to=nullptr;if(!open||FAILED(open->GetSurfaceLevel(0,&to)))return;d->SetTexture(D3DVERTEXTEXTURESAMPLER0,nullptr);for(int k=0;k<4;k++)d->SetTexture(k,nullptr);d->SetDepthStencilSurface(nullptr);d->SetRenderTarget(0,to);for(int k=1;k<4;k++)d->SetRenderTarget(k,nullptr);D3DVIEWPORT9 q={0,0,1024,c.rows,0,1};d->SetViewport(&q);HairPass::begin(d);
 d->SetRenderState(D3DRS_ZENABLE,0);d->SetRenderState(D3DRS_ALPHABLENDENABLE,0);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetVertexShader(vsPiece);d->SetPixelShader(psPiece);d->SetPixelShaderConstantF(10,m.vp,4);sampler(d,0,m.skin);sampler(d,1,m.first);sampler(d,2,m.layers);
 const float was=HairPass::full;HairPass::full=HairPass::share(c,v,dist);HairPass::draw(d,c,v,world,bones,nb,3.f,false);HairPass::full=was;for(int k=0;k<3;k++)d->SetTexture(k,nullptr);d->SetRenderState(D3DRS_ZENABLE,1);to->Release();}
static void kept(IDirect3DDevice9* d,float k,float gloss,float snow,float own,float back=0){const float night[4]={back,0,0,0};d->SetVertexShaderConstantF(46,night,1);d->SetVertexShader(vsKept);d->SetPixelShader(ps);sampler(d,D3DVERTEXTEXTURESAMPLER0,HairLight::lit);const float tone[4]={k,gloss,snow,own};d->SetVertexShaderConstantF(44,tone,1);}      // hairway 1; c42 and c43 are the caller's
// after HairPass::begin(): programs, light and the picture of this head. Then HairPass::draw(); at the end SetTexture(D3DVERTEXTEXTURESAMPLER0,nullptr)
static void light(IDirect3DDevice9* d,const HeadLight::World& w,IDirect3DTexture9* open,const float (*grade)[4]=nullptr,float snow=0,float own=0){static const float same[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,99}};d->SetVertexShaderConstantF(250,grade?grade[0]:same[0],4);d->SetVertexShader(vs);d->SetPixelShader(ps);sampler(d,D3DVERTEXTEXTURESAMPLER0,open);const float tone[4]={1,fit.spread,snow,own};d->SetVertexShaderConstantF(44,tone,1);
 float c[12][4]={};memcpy(c[0],w.up,16);memcpy(c[1],w.side,16);memcpy(c[2],w.down,16);memcpy(c[3],w.key,16);memcpy(c[4],w.dir,16);memcpy(c[5],w.lampP,32);memcpy(c[7],w.lampC,32);const float a[4]={fit.R,fit.TT,fit.TRT,fit.many},b[4]={fit.skyR,fit.skyT,fit.skyMany,fit.before};memcpy(c[9],a,16);memcpy(c[10],b,16);memcpy(c[11],terms,16);d->SetVertexShaderConstantF(46,c[0],12);
 const float q[4][4]={{-3.65f,-3.98f,17,-16.78f},{.4545f*1.15f,.4545f*1.10f,.4545f*.97f,.6f},{.25f,.27f,.48f,.82f},{2,1.5f,1.7f,fit.deep}};d->SetVertexShaderConstantF(58,q[0],4);}
}
}
