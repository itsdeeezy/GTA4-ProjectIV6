// Skin and eyes after the game's light, FusionFix side (Remix has its own: NpcRtx.h). The game lights everything the same way: one hard cosine that starts at 14 degrees,
// one dull gloss. Skin is not like that, and its shader cannot know it: when a person is drawn into the four pictures there is no light yet. So the nearest heads are drawn
// twice more, when the game has lit its world and before our snow is painted, with the same bones:
//   1 gather  half size, own picture: the light that ARRIVES at every place of the skin = finished picture / colour. In it the sun is laid out anew (no hard edge, red first), what the
//             shadow picture of the game is too coarse for (brow, nose, lip, collar, hair) is looked up in the depth, and light that comes through ears and nose wings is added.
//             Since 23 Dec, 22:20 the light is laid out by direction (HeadLight.h: sky above, horizon, bright ground), as real light, and the nearest head has its own picture from the light
//             (KeyMap): nose, lip and every single hair throw their shadow; hair near the skin takes light away and gives back a little of its colour.
//   2 paint   onto the picture: that light spread by the profile of skin (red 3 mm, green 1, blue half a millimetre), times the colour, then the gloss of skin in two lobes with
//             pores, wet lips, and eyes with a cornea. All lamps, shadows, blood and dirt stay the game's: they are in what we read.
// The game's own gloss is switched off for these heads (black gloss picture), nothing is counted twice. Not ready, too far, lost = the head keeps the game's light, as before.
// Lab and game use this very text (tools/winter/lab/skinlab.cpp). Needs in front of it: `sunRead`, a text with float4 sunAt(float3 fromEye,float3 n), w = 1 in the sun.
#pragma once
#include <vector>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "HeadLight.h"
namespace NpcLit {
constexpr int LAMPS=3,NEAR_=4;constexpr float REACH=4.5f;      // the nearest four, as far as the finest mesh goes
// pixel constants 0 .. 19
struct Light{float eye[4]={0,0,0,0};      // w: strength 0..1 (fades towards REACH)
 float scr[4]={0,0,0,0};      // 1/width, 1/height, dots a metre at one metre, 1/width of our half picture
 float key[4]={0,0,1,0};      // towards the light that casts the fine shadows; w 1 = the sun, 2 = lamp 0, 0 = none
 float sun[4]={0,0,0,0},sky[4]={0,0,0,0},low[4]={0,0,0,0};      // the game's c18 rgb x w; c37 (from everywhere); c38 (from below)
 float lampP[LAMPS][4]={},lampC[LAMPS][4]={},lampD[LAMPS][4]={};      // place from the eye, 1/reach2 | colour x strength, cone scale (0 = all round) | way it shines, cone offset
 float vp[4][4]={};      // for steps through the depth
 float own[4]={24,1,1,0};      // pores a turn of the picture, gloss, through, 1 = piece without pictures of ours (hands, lower neck)
};
static_assert(sizeof(Light)==20*16,"");
static const char* const vsText=R"(
 row_major float4x4 VP:register(c0);float4 A[4]:register(c4);float4 how:register(c8);float4 cam:register(c9);float4 B[144]:register(c16);
 struct O{float4 p:POSITION;float2 u:TEXCOORD0;float3 r:TEXCOORD1;float4 q:TEXCOORD2;float3 n:TEXCOORD3;float4 t:TEXCOORD4;float c:TEXCOORD5;float4 o:TEXCOORD6;float3 m:TEXCOORD7;};
 O main(float4 c:COLOR0,float4 open:COLOR1,float3 p:POSITION,float4 w:BLENDWEIGHT,float4 b:BLENDINDICES,float3 n:NORMAL,float2 u:TEXCOORD0,float4 t:TANGENT0){
  O o;float3 q,m,g;
  if(how.x>.5){float4 i=floor(b*255+.5)*3;
   float4 x=B[i.x]*w.x+B[i.y]*w.y+B[i.z]*w.z+B[i.w]*w.w,y=B[i.x+1]*w.x+B[i.y+1]*w.y+B[i.z+1]*w.z+B[i.w+1]*w.w,z=B[i.x+2]*w.x+B[i.y+2]*w.y+B[i.z+2]*w.z+B[i.w+2]*w.w;
   q=float3(dot(x,float4(p,1)),dot(y,float4(p,1)),dot(z,float4(p,1)));m=float3(dot(x.xyz,n),dot(y.xyz,n),dot(z.xyz,n));g=float3(dot(x.xyz,t.xyz),dot(y.xyz,t.xyz),dot(z.xyz,t.xyz));
   q=A[0].xyz*q.x+A[1].xyz*q.y+A[2].xyz*q.z+A[3].xyz;m=A[0].xyz*m.x+A[1].xyz*m.y+A[2].xyz*m.z;g=A[0].xyz*g.x+A[1].xyz*g.y+A[2].xyz*g.z;}
  else{q=A[0].xyz*p.x+A[1].xyz*p.y+A[2].xyz*p.z+A[3].xyz;m=A[0].xyz*n.x+A[1].xyz*n.y+A[2].xyz*n.z;g=A[0].xyz*t.x+A[1].xyz*t.y+A[2].xyz*t.z;}
  o.p=mul(float4(q,1),VP);o.q=o.p;o.r=q-cam.xyz;o.n=m;o.t=float4(g,t.w);o.u=u;o.c=c.x;o.o=open;
  // inside of the mouth: light through a slit of the height how.y at the depth x behind the lips, against a slit of 10 mm (for that one the shade in the corner colours is made)
  float x=max(how.z-p.y,0)+.0015,h=how.y;o.m=float3(step(abs(c.w-.99608),.0015),clamp(h/sqrt(h*h+4*x*x+1e-9)*sqrt(.0001+4*x*x)*100,.10,1),how.w);return o;}
)";
static const char* const common=R"(
 sampler2D KSkin:register(s10);sampler2D KFirst:register(s11);sampler2D KLayers:register(s12);float4 upC:register(c20);float4 sideC:register(c21);float4 downC:register(c22);float4 keyC:register(c23);float4 keyD:register(c24);row_major float4x4 KVP:register(c25);float4 hairC:register(c29);      // hairC.w: 1 = there is a KeyMap
 float3 lin(float3 c){return pow(max(c,0),2.2);}
 sampler2D litT:register(s0);sampler2D albT:register(s1);sampler2D farT:register(s2);sampler2D helpT:register(s3);sampler2D nrmT:register(s4);sampler2D glossT:register(s5);sampler2D poreT:register(s6);sampler2D gnT:register(s7);sampler2D eT:register(s8);sampler2D colT:register(s9);
 float4 eye:register(c0);float4 scr:register(c1);float4 key:register(c2);float4 sunC:register(c3);float4 skyC:register(c4);float4 lowC:register(c5);float4 lampP[3]:register(c6);float4 lampC[3]:register(c9);float4 lampD[3]:register(c12);row_major float4x4 VPp:register(c15);float4 own:register(c19);
 struct I{float2 u:TEXCOORD0;float3 r:TEXCOORD1;float4 q:TEXCOORD2;float3 n:TEXCOORD3;float4 t:TEXCOORD4;float c:TEXCOORD5;float4 o:TEXCOORD6;float3 m:TEXCOORD7;};      // m: is it the inside of the mouth, how much light the open lips let in, and what a test wants to see instead of the finished head (word mouthshow). o: how much of sky, horizon, ground and of all round reaches the corner (HeadLight::Shade). c: how open the place is, from the corner colours
 // the game's light of one lamp at a place: its own formula, without the angle
 float3 lampAt(int j,float3 p,out float3 to){float3 d=lampP[j].xyz-p;float k=saturate(1-dot(d,d)*lampP[j].w);to=normalize(d);k=max(k*k-.3333,0)*1.5;if(lampC[j].w>0)k*=saturate((dot(to,-lampD[j].xyz)-lampD[j].w)*lampC[j].w);return lampC[j].rgb*k;}
 // the eye in the picture of eyewet.py: the same place and size for every head, both balls share it. q = place in it (1 = rim of the iris), z = is it one (surface g of the help picture is 0 there; the people of the story have skin at this place)
 // lid edge and tear duct: the small squares in the corners round that disc. Wet, and no light inside them: it would run out behind
 float lidEdge(float2 u,float g){float2 q=abs((frac(u)-float2(0.56250,0.91909))/0.03662);return (1-own.w)*step(max(q.x,q.y),2.3)*step(3.6,dot(q,q))*step(g*255,8);}
 float3 eyeDisc(float2 u,float g){float2 q=(frac(u)-float2(0.56250,0.91909))/0.03662;return float3(q,(1-own.w)*step(dot(q,q),3.39)*step(g*255,8));}
)";
static const std::string& shared(){static const std::string t=std::string(common)+HeadLight::skyText+HeadLight::askText;return t;}      // in front of gatherText and paintText
static const char* const gatherText=R"(
 float4 main(I i,float2 px:VPOS):COLOR0{
  float2 s=(floor(px)*2+.5)*scr.xy;float w=i.q.w,d=tex2Dlod(farT,float4(s,0,0)).r,slope=min(fwidth(w),.006);clip(.0003+.0002*w+slope-abs(w-d));      // what is really seen there: no hair, no collar, no hidden ear
  float3 N=normalize(i.n),V=-normalize(i.r);if(dot(N,V)<-.2)N=-N;float4 g=tex2Dlod(gnT,float4(s,0,0));float a=floor(g.w*255+.5);float3 G=normalize(g.xyz*2-1+float3(floor(a/32),floor(fmod(a,32)/4),fmod(a,4))/float3(8,8,4)/64);
  float3 E=tex2Dlod(litT,float4(s,0,0)).rgb/max(tex2Dlod(albT,float4(s,0,0)).rgb,.03);float4 help=tex2D(helpT,i.u);float thin=help.b*own.z*(1-own.w)*(1-lidEdge(i.u,help.g));float3 disc=eyeDisc(i.u,help.g);
  // --- the light that casts the shadows. With a KeyMap (nearest heads) the head and its hairs as the light sees them; else the game's coarse shadow picture and steps through the depth
  float lamp=step(1.5,key.w),on=step(.5,key.w);float3 L=key.xyz,K=sunC.rgb;if(lamp>.5)K=lampAt(0,i.r,L);
  float nl=dot(G,L),free=1,before=0;float3 at=i.r+eye.xyz;
  [branch]if(hairC.w>.5&&on>.5){float z;const float2 u=keyAt(at+N*.0012,z);free=skinFree(u,z,.0011+.0035*(1-saturate(dot(N,L))),1.6);before=hairsSoft(u,z);}
  else{float4 dq=mul(float4(L,0),VPp);float shut=0;const float n=9;
   [unroll]for(int j=1;j<=9;j++){float t=.0016+.034*(j/n)*(j/n);float4 q=i.q+dq*t;q.xy+=mul(float4(N*.0012,0),VPp).xy;float2 c=q.xy/q.w*float2(.5,-.5)+.5;float z=tex2Dlod(farT,float4(c+.5*scr.xy,0,0)).r,gap=q.w-z;shut=max(shut,smoothstep(.0008+.05*t,.0022+.12*t,gap)*smoothstep(.060,.030,gap)*(1-.55*j/n));}
   free=(1-shut*on)*(key.w>.5&&lamp<.5?sunAt(i.r+N*(.004+.014*(1-saturate(dot(N,L))))+L*.010,N).w:1);}
  if(help.g*255<8&&own.w<.5)free*=smoothstep(.10,.55,i.c);      // the shade of lid and lashes on the ball
  // --- what the game laid on, in its own counting: the strongest light goes out, sky goes out, the other lamps stay
  float sg=key.w>.5&&lamp<.5?sunAt(i.r+N*(.004+.014*(1-saturate(dot(N,L))))+L*.010,N).w:1;
  float3 was=K*(lamp>.5?saturate((nl-.2)*1.25):saturate((nl-.25)*1.33333))*sg*on,rest=max(E-was,0),flat_=skyC.rgb+lowC.rgb*saturate(.5-.5*G.z),others=max(lin(rest)-lin(flat_),0);
  // --- closeness, small: what the 2.5 mm grid of HeadLight.h cannot see (nose holes, lids, mouth). Skin gives red back from inside a fold, so it never goes grey there
  float R=.009*scr.z/w;float shutA=0;static const float2 T[8]={float2(1,0),float2(.7,.7),float2(0,1),float2(-.7,.7),float2(-1,0),float2(-.7,-.7),float2(0,-1),float2(.7,-.7)};
  [unroll]for(int j=0;j<8;j++){float2 c=T[j]*(j%2?.45:1);float z=tex2Dlod(farT,float4(s+c*R*scr.xy,0,0)).r;float up=w-z;shutA+=saturate((up-.0015)/.008)*smoothstep(.050,.022,up);}
  float3 ao=pow(1-.75*saturate(shutA/6.5),float3(.75,1.0,1.06));
  // --- sky, horizon and ground by the way the skin faces, as far as hair and head let them through; what hair takes away comes back in small part and in its colour
  float3 part=skyParts(G.z)*i.o.xyz,sky=upC.rgb*part.x+sideC.rgb*part.y+downC.rgb*part.z;if(disc.z>.5)sky*=smoothstep(.02,.5,i.c);
  float3 all=upC.rgb*.25+sideC.rgb*.27+downC.rgb*.48,back_=hairC.rgb*(1-i.o.w)*(all*.32+keyC.rgb*.02);
  // --- sun or lamp: straight, the spreading below the surface is done by paint(). Through hair: what is left after the hairs before it, and a little warm light that came through them
  float x=saturate(nl);if(disc.z>.5)x=saturate(dot(N,L)*.75+.25);
  float3 passed=exp(-before*1.15)+hairC.rgb*.6*exp(-before*.45)*saturate(before);float3 now=keyC.rgb*on*x*free*passed;
  // --- through thin places. The picture holds exp(-thickness / 6 mm); red goes 3.4 mm, green 1, blue .6
  float3 thru=0;[branch]if(thin>.10&&on>.5){float back=lamp>.5?saturate(-dot(N,L)*1.1-.05):saturate(-dot(N,L)*.9+.12),there=lamp>.5||hairC.w>.5?1:sunAt(i.r+L*.030,L).w;thru=lin(K)*pow(thin,float3(5.8,20,33))*float3(5.,2.2,1.5)*back*there*exp(-before);}
  float3 o=(sky+others*lerp(1,i.o.w,.5))*ao+back_+now+thru;
  o=lerp(o,lin(E)*lerp(1,ao,.4),eye.w);      // eye.w (skinkeep): the light as the game laid it, with its warm sky and its gloss, softened by paint(). Ours alone made her grey and hard: a bluer sky, held off by hair and brow a second time
  if(i.m.z>1.5){o=i.m.z<2.5?lin(E):i.m.z<3.5?ao:all;return float4(o,1);}
  // --- inside of the mouth: what the game lays there is black (tongue 8 where the skin has 103, Snow1381). So the light is ours: sky, sun and lamps that come in between the lips, less by the shade of the corner (FACE's: teeth
  // in front .75, tongue .45, back teeth .2, throat .05), along a softer line. The game takes about 9 of 255 off every tone afterwards, that is why it lies higher than it looks (Snow1384). 1.63: our open sky against the light of finished skin beside the mouth (Snow1383, chin and cheek the same)
  [branch]if(i.m.x>.001){float3 in_=all*1.63+now,to;[unroll]for(int j=0;j<3;j++)in_+=.5*(lin(lampAt(j,i.r,to)+skyC.rgb)-lin(skyC.rgb));o=lerp(o,in_*pow(.24+.66*i.c,2.2)*i.m.y*float3(1.14,.94,.92),i.m.x);}
  float a1=.7+.3*free*exp(-before);return float4(o,1)*a1;}      // real light, not seen brightness: that is how it spreads
)";
static const char* const paintText=R"(
 float D(float a,float nh){float a2=a*a,k=nh*nh*(a2-1)+1;return a2/(k*k);}
 float lobes(float3 N,float3 V,float3 L,float rough,float second,float sharp){float3 H=normalize(V+L);float nh=saturate(dot(N,H)),vh=saturate(dot(V,H)),nl=saturate(dot(N,L)),f=.028+.972*exp2(-8.66*vh-1);
  return nl*f/(4*max(vh*vh,.08))*(D(rough*rough,nh)/(rough+.5)+D(sharp*sharp,nh)/(sharp+.5)*second);}
 float4 main(I i,float2 px:VPOS):COLOR0{
  float2 s=(px+.5)*scr.xy;float w=i.q.w,d=tex2Dlod(farT,float4(s,0,0)).r;clip(.0002+.0001*w+min(fwidth(w),.006)-abs(w-d));      // no wider: the rim of a lid lies half a millimetre above the skin
 
  float3 N=normalize(i.n),V=-normalize(i.r),T=normalize(i.t.xyz-N*dot(N,i.t.xyz)),B=cross(T,N)*i.t.w;if(dot(N,V)<-.2)N=-N;
  float4 help=tex2D(helpT,i.u),gl=tex2D(glossT,i.u);float3 disc=eyeDisc(i.u,help.g);float isEye=disc.z;if(own.w>.5){help=float4(1,.84,0,.9);gl=float4(.32,1,.2,.28);}
  float2 dx=ddx(i.u),dy=ddy(i.u);
  // --- light spread: a place and three rings, 1.4, 3.6 and 7 mm
  float mm=.001*scr.z/w;float2 k=mm*scr.xy,h=s+.5*scr.xy;float4 c0=tex2Dlod(eT,float4(h,0,0));float3 sum=c0.rgb*float3(.27,.56,.73),wt=c0.a*float3(.27,.56,.73);
  static const float2 R1[5]={float2(1.4,0),float2(.433,1.331),float2(-1.133,.823),float2(-1.133,-.823),float2(.433,-1.331)};
  static const float2 R2[7]={float2(3.244,1.562),float2(.801,3.51),float2(-2.245,2.815),float2(-3.6,0),float2(-2.245,-2.815),float2(.801,-3.51),float2(3.244,-1.562)};
  static const float2 R3[7]={float2(7,0),float2(4.364,5.473),float2(-1.558,6.825),float2(-6.307,3.037),float2(-6.307,-3.037),float2(-1.558,-6.825),float2(4.364,-5.473)};
  float edge=lidEdge(i.u,help.g),eyeK=(1-.7*isEye)*(1-edge)*.6*step(.0001,own.z)*(1-.9*i.m.x)*step(i.m.z,1.5);      // teeth are not skin: red wandered 7 mm out of them into the dark, they turned green
       // .6: SKIN's ruler of 23:20, light goes 1.9 mm in red instead of 3.2
  [unroll]for(int a=0;a<5;a++){float4 e=tex2Dlod(eT,float4(h+R1[a]*k*eyeK,0,0));sum+=e.rgb*float3(.070,.070,.050);wt+=e.a*float3(.070,.070,.050);}
  [branch]if(mm>.5){[unroll]for(int b=0;b<7;b++){float4 e=tex2Dlod(eT,float4(h+R2[b]*k*eyeK,0,0));sum+=e.rgb*float3(.0357,.0128,.0029);wt+=e.a*float3(.0357,.0128,.0029);}
   [unroll]for(int c=0;c<7;c++){float4 e=tex2Dlod(eT,float4(h+R3[c]*k*eyeK,0,0));sum+=e.rgb*float3(.0171,.0014,0);wt+=e.a*float3(.0171,.0014,0);}}
  float3 E=sum/max(wt,1e-3);float vis=saturate((c0.a-.7)/.3);vis*=vis;
  // --- the surface: our lines and pores, close up the shared pores as well
  float4 n0=tex2D(nrmT,i.u),po=tex2D(poreT,i.u*own.x);float fine=help.g*(1-isEye)*saturate(mm*1.6-.35)*lerp(.4,1,help.r)*smoothstep(.12,.55,dot(N,V));float2 b0=n0.ag*2-1,b1=(po.ag*2-1)*fine*.8;if(own.w>.5)b0*=1.2;
  float2 bump=b0*1.15+b1;float3 S=normalize(N+T*b0.x*.4+B*b0.y*.4),P=normalize(T*bump.x+B*bump.y+N*sqrt(max(1-dot(bump,bump),.15)));
  float lampKey=step(1.5,key.w);float3 L=key.xyz,K=sunC.rgb*step(.5,key.w);if(lampKey>.5)K=lampAt(0,i.r,L);
  float3 look=L*vis*step(.5,key.w)+float3(0,0,.35);float3 grain=clamp(1+dot(P-S,look)*float3(.75,1.0,1.1),.55,1.5);
  float hole=min(1.6,gl.g*6.1)*(1-saturate(fine*(1-2*po.b)*.8));      // .165 is the middle of our gloss pictures
  float3 alb=tex2Dlod(albT,float4(s,0,0)).rgb;float rough=max(.66-.42*gl.a,.2),amount=own.y*hole*lerp(smoothstep(.05,.6,i.c),1,saturate(help.g*4+own.w));if(own.w>.5)amount=own.y;
  float3 add=0;float nv=saturate(dot(P,V)),spot=isEye>.5?lerp(.10,1,smoothstep(1.12,.98,length(disc.xy))):1;      // one clear reflection in an eye: that of the dome. The same lamp in the white beside it stays faint
  [branch]if(isEye>.5){
   // --- the eye: the iris is a flat disc in the mesh, the corner normals are those of the clear dome over it
   float r=length(disc.xy),iris=smoothstep(1.02,.94,r);float3 flat_=normalize(cross(ddy(i.r),ddx(i.r)));if(dot(flat_,V)<0)flat_=-flat_;P=N;
   float2 toL=float2(dot(L,T),dot(L,B));toL/=max(length(toL),.2);
   E*=1+iris*vis*step(.5,key.w)*.85*-dot(toL,disc.xy);                                  // the dome throws the light onto the far side of the iris
   rough=.15;amount=1.2;hole=1;grain=1;
   float3 Rf=reflect(-V,P);float f=.030+.9*pow(1-saturate(dot(P,V)),5);float3 m=skyLook(Rf.z);add+=f*(upC.rgb*m.x+sideC.rgb*m.y+downC.rgb*m.z)*smoothstep(1.05,.55,Rf.z)*i.o.w;}
  else{      // the sky in the skin: soft picture of it, 2.8 % straight on, more from the side, nothing where hair or a fold covers it
   float3 Rf=normalize(reflect(-V,P)+P*rough*.6),m=skyLook(Rf.z)*i.o.xyz;float f=.028+(.60-.62*rough)*pow(1-max(nv,.35),4)*smoothstep(.02,.30,nv);      /* the last dot of an outline: a row of light dots there (nose against cheek), Cycles has a soft rim of half a dot */ add+=(upC.rgb*m.x+sideC.rgb*m.y+downC.rgb*m.z)*f*amount*i.o.w;}
  float second=isEye>.5?.0:saturate((gl.a-.62)*4)*saturate(gl.g*2)*.7,sharp=.16;if(edge>.5){rough=.45;hole=1.4;second=.4;sharp=.12;}      // the sharp lobe is water: lips near the mouth line, lid edge, tear duct. On dry skin it is lacquer
 
  add+=keyC.rgb*step(.5,key.w)*lobes(P,V,L,rough,second,sharp)*amount*vis*spot;
  [unroll]for(int j=0;j<3;j++){float3 to;float3 c=lampAt(j,i.r,to);if(j==0&&lampKey>.5)c=0;add+=(lin(c+skyC.rgb)-lin(skyC.rgb))*lobes(P,V,to,rough,second,sharp)*amount*i.o.w*spot;}
  if(isEye<.5)add*=smoothstep(.04,.34,dot(N,V));      // the last dot of an outline, by the skin itself and not by its bumps: a lamp shone there as a row of grey dots along the nose and on the lower lid
  add*=lerp(1,max(step(.5,isEye),saturate((gl.a-.62)*4)),eye.w*lerp(.97,.75,smoothstep(.22,.50,dot(alb,float3(.3,.59,.11)))));      // the gloss of dry skin is in the light of the game already
  float3 o=lin(alb)*E*lin(grain)*lerp(.90,1,eye.w)+add*lerp(1,.2*i.m.y,i.m.x);if(i.m.z>.5)o=i.m.z<1.5?pow(max(alb*20,0),2.2):i.m.z<2.5?E*.2177:i.m.z<3.5?E*728:E*lin(alb);o=pow(max(o,0),1/2.2);
  return float4(o,1);}
)";
// The lines of ours in the game's own shader (NpcMat.h) give way for a head that is lit here: no red edge, no bent normal, no light through ears, no fibres. Its gloss picture is Kit::black.
template<class Look> static void quiet(Look& l){for(int k=0;k<4;k++)l.band[k]=0;for(int k=0;k<3;k++)l.through[k]=0;l.shine[2]=l.shine[3]=0;l.wet[3]=0;for(int k=0;k<3;k++)l.sun[k]=0;}
// ---- the draws. Everything the card needs is handed over; the caller keeps and restores the state of the device.
// How far the lips are open, from the bones of this picture. The corners of the mouth we have built carry A = 254 in the head file, its first row on the inner edge of the lips 253, all others 255.
// Of that row the corner in the middle that looks down is the upper lip, the one that looks up the lower. Their distance now, less that of the closed mouth, is the slit the light comes in by.
struct Lips{bool any=false;float p[2][3]={},rest=0,front=0;BYTE w[2][4]={},b[2][4]={};
 void find(const BYTE* v,UINT nv){any=false;float best[2]={.006f,.006f};front=-9;for(UINT i=0;i<nv;i++){const BYTE* o=v+size_t(i)*60;if(o[35]!=253)continue;float q[3],n[3];memcpy(q,o,12);memcpy(n,o+20,12);front=std::max(front,q[1]);const int s=n[2]<-.7f?0:n[2]>.7f?1:-1;
   if(s<0||fabsf(q[0])>=best[s])continue;best[s]=fabsf(q[0]);memcpy(p[s],q,12);memcpy(w[s],o+12,4);memcpy(b[s],o+16,4);}
  any=best[0]<.006f&&best[1]<.006f;if(any)rest=sqrtf((p[0][0]-p[1][0])*(p[0][0]-p[1][0])+(p[0][1]-p[1][1])*(p[0][1]-p[1][1])+(p[0][2]-p[1][2])*(p[0][2]-p[1][2]));}
 float open(const float* bone) const{if(!any)return 0;float q[2][3]={};for(int s=0;s<2;s++)for(int j=0;j<4;j++){if(!w[s][j]||b[s][j]>47)continue;const float* m=bone+b[s][j]*12;for(int r=0;r<3;r++)q[s][r]+=w[s][j]/255.f*(m[r*4]*p[s][0]+m[r*4+1]*p[s][1]+m[r*4+2]*p[s][2]+m[r*4+3]);}
  const float x=q[0][0]-q[1][0],y=q[0][1]-q[1][1],z=q[0][2]-q[1][2],a=sqrtf(x*x+y*y+z*z)-rest;return a>0?std::min(a,.04f):0;}};      // a broken number gives 0
struct Head{float lip[2]={0,0};      /* Lips: how far open, and how far forward they lie, metres */ IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;UINT nv=0,ni=0;INT base=0;UINT off=0;IDirect3DTexture9 *help=nullptr,*normal=nullptr,*gloss=nullptr,*colour=nullptr;IDirect3DVertexBuffer9* open=nullptr;const HeadLight::Map* map=nullptr;float hair[3]={0,0,0};      /* HeadLight::Shade::skin as a stream; the picture from the light; real colour of the hair. All may be missing */ float at[4][4]={};float bone[48*12]={};int bones=0;bool rest=false,dry=false;      /* dry: no light through it and none spread in it, nails */ float far_=0;bool placed=false;float mid[3]={};      /* the middle of the head in the world, when somebody knows it */ };
struct Kit{IDirect3DVertexShader9* vs=nullptr;IDirect3DPixelShader9 *gather=nullptr,*paint=nullptr;IDirect3DVertexDeclaration9* decl=nullptr;IDirect3DTexture9 *half=nullptr,*pores=nullptr,*black=nullptr;IDirect3DSurface9* to=nullptr;IDirect3DVertexBuffer9* free=nullptr;int w=0,h=0;};      // free: one corner of four times 255, for pieces without Shade
static const D3DVERTEXELEMENT9 elements[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDWEIGHT,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0},{0,20,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,0},{0,32,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,36,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},{0,44,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TANGENT,0},{1,0,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,1},D3DDECL_END()};
// the shared pores: open round pits, no two the same, and no cells between them (those read as leather). x in alpha, y in green, height in red. 512 dots = 24 mm.
static void pores(std::vector<BYTE>& bgra,int N=512){
 std::vector<float> h(size_t(N)*N,.62f);unsigned s=1234567;auto rnd=[&]{s=s*1664525u+1013904223u;return float(s>>8)/16777216.f;};
 for(int k=0;k<1500;k++){const float x=rnd()*N,y=rnd()*N,q=rnd(),r=(k%3?.06f+.05f*q:.10f+.15f*q*q)*N/24.f,deep=(k%3?.10f:.26f)*(.4f+.6f*rnd());const int w=int(r*2.6f)+1;for(int b=-w;b<=w;b++)for(int a=-w;a<=w;a++){float& o=h[size_t(((int(y)+b)%N+N)%N)*N+((int(x)+a)%N+N)%N];const float fx=int(x)+a+.5f-x,fy=int(y)+b+.5f-y;o=std::min(o,.62f-deep*expf(-(fx*fx+fy*fy)/(r*r)));}}
 bgra.resize(size_t(N)*N*4);auto at=[&](int x,int y){return h[size_t((y+N)%N)*N+(x+N)%N];};for(int y=0;y<N;y++)for(int x=0;x<N;x++){const float gx=(at(x+1,y)-at(x-1,y))*3.4f,gy=(at(x,y+1)-at(x,y-1))*3.4f,l=1/sqrtf(1+gx*gx+gy*gy);auto b=[](float q){return BYTE(std::max(0.f,std::min(255.f,q+.5f)));};BYTE* o=&bgra[(size_t(y)*N+x)*4];o[0]=0;o[1]=b(127.5f-127.5f*gy*l);o[2]=b(255*at(x,y));o[3]=b(127.5f-127.5f*gx*l);}
}
// the light round a head from the game's own numbers. to: from the eye to the middle of the head
static bool snowed=false;      // l.low holds the light our snow throws up at people
static HeadLight::World around(const Light& l,const float* to){HeadLight::Raw_ g={};g.snowed=snowed;g.sunny=l.key[3]>.5f&&l.key[3]<1.5f;for(int k=0;k<3;k++){g.sun[k]=l.sun[k];g.sky[k]=l.sky[k];g.low[k]=l.low[k];g.dir[k]=l.key[k];}
 for(int j=0;j<LAMPS;j++){if(l.lampC[j][0]+l.lampC[j][1]+l.lampC[j][2]<=0)continue;float p[3],e=0;for(int k=0;k<3;k++){p[k]=l.lampP[j][k]-to[k];e+=p[k]*p[k];}float q=std::max(0.f,1-e*l.lampP[j][3]);q=std::max(q*q-.3333f,0.f)*1.5f;if(l.lampC[j][3]>0){float c=0;for(int k=0;k<3;k++)c-=p[k]*l.lampD[j][k];q*=std::max(0.f,std::min(1.f,(c/sqrtf(e+1e-9f)-l.lampD[j][3])*l.lampC[j][3]));}memcpy(g.at[g.lamps],p,12);for(int k=0;k<3;k++)g.c[g.lamps][k]=l.lampC[j][k]*q;g.lamps++;}return HeadLight::world(g);}
// lit, albedo, normals: the game's pictures of this frame; dist: how far everything seen is (R32F, metres along the view); scene: where the finished picture lies.
static HRESULT(STDMETHODCALLTYPE* dip)(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT)=nullptr;      // in the game: past our own hooks
static float keep=0;      // skinkeep, 0 to 1
static float show=0;      // tests: 1 colour x 20, 2 half of the light as the game laid it, 3 closeness x 20, 4 colour in our own light of the sky, nothing held off
static bool run(IDirect3DDevice9* d,Kit& k,const std::vector<Head>& heads,Light& l,const float* vp,IDirect3DTexture9* lit,IDirect3DTexture9* albedo,IDirect3DTexture9* normals,IDirect3DTexture9* dist,IDirect3DSurface9* scene,int W,int H,void (*sun)(IDirect3DDevice9*)){
 if(!k.free||!k.vs||!k.gather||!k.paint||!k.decl||!k.to||!k.pores||heads.empty())return false;
 static const D3DRENDERSTATETYPE rs[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CULLMODE,D3DRS_COLORWRITEENABLE,D3DRS_FILLMODE,D3DRS_CLIPPLANEENABLE};static const DWORD want[]={0,0,0,0,0,0,0,D3DCULL_NONE,7,D3DFILL_SOLID,0};for(int i=0;i<11;i++)d->SetRenderState(rs[i],want[i]);
 d->SetVertexShader(k.vs);d->SetVertexDeclaration(k.decl);d->SetVertexShaderConstantF(0,vp,4);const float cam[4]={l.eye[0],l.eye[1],l.eye[2],0};d->SetVertexShaderConstantF(9,cam,1);memcpy(l.vp,vp,64);l.scr[0]=1.f/W;l.scr[1]=1.f/H;l.scr[3]=1.f/k.w;
 auto how=[&](int s,DWORD f,DWORD mip,DWORD a){d->SetSamplerState(s,D3DSAMP_MINFILTER,f);d->SetSamplerState(s,D3DSAMP_MAGFILTER,f==D3DTEXF_ANISOTROPIC?D3DTEXF_LINEAR:f);d->SetSamplerState(s,D3DSAMP_MIPFILTER,mip);d->SetSamplerState(s,D3DSAMP_ADDRESSU,a);d->SetSamplerState(s,D3DSAMP_ADDRESSV,a);d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(s,D3DSAMP_MAXANISOTROPY,8);d->SetSamplerState(s,D3DSAMP_MAXMIPLEVEL,0);};
 for(int s:{0,1,2,7})how(s,D3DTEXF_POINT,D3DTEXF_NONE,D3DTADDRESS_CLAMP);for(int s:{3,4,5,6,9})how(s,s==4||s==6?D3DTEXF_ANISOTROPIC:D3DTEXF_LINEAR,D3DTEXF_LINEAR,D3DTADDRESS_WRAP);how(8,D3DTEXF_LINEAR,D3DTEXF_NONE,D3DTADDRESS_CLAMP);for(int s:{10,11,12})how(s,D3DTEXF_POINT,D3DTEXF_NONE,D3DTADDRESS_CLAMP);
 const float thru=l.own[2];auto all=[&](IDirect3DPixelShader9* ps){d->SetPixelShader(ps);for(auto& h:heads){l.own[3]=h.rest?1.f:0.f;l.own[2]=h.dry?0.f:thru;l.eye[3]=keep;d->SetPixelShaderConstantF(0,(const float*)&l,20);if(sun)sun(d);const float b[4]={h.bones?1.f:0.f,h.lip[0],h.lip[1],show};d->SetVertexShaderConstantF(8,b,1);d->SetVertexShaderConstantF(4,h.at[0],4);if(h.bones)d->SetVertexShaderConstantF(16,h.bone,h.bones*3);
  {float m[3];for(int r=0;r<3;r++)m[r]=(h.bones?h.bone[0*4+3]*h.at[0][r]+h.bone[1*4+3]*h.at[1][r]+h.bone[2*4+3]*h.at[2][r]:.6f*h.at[2][r])+h.at[3][r]-l.eye[r];if(h.placed)for(int r=0;r<3;r++)m[r]=h.mid[r]-l.eye[r];const HeadLight::World w=around(l,m);float c[10][4]={};memcpy(c[0],w.up,16);memcpy(c[1],w.side,16);memcpy(c[2],w.down,16);memcpy(c[3],w.key,16);memcpy(c[4],w.dir,16);if(h.map)memcpy(c[5],h.map->vp,64);memcpy(c[9],h.hair,12);c[9][3]=h.map&&w.dir[3]>.5f?1.f:0.f;d->SetPixelShaderConstantF(20,c[0],10);IDirect3DTexture9* t[3]={h.map?h.map->skin:nullptr,h.map?h.map->first:nullptr,h.map?h.map->layers:nullptr};for(int k=0;k<3;k++)d->SetTexture(10+k,t[k]);d->SetStreamSource(1,h.open?h.open:k.free,0,h.open?4:0);}
  d->SetTexture(3,h.help);d->SetTexture(4,h.normal);d->SetTexture(5,h.gloss);d->SetTexture(9,h.colour);d->SetStreamSource(0,h.vb,h.off,60);d->SetIndices(h.ib);if(dip)dip(d,D3DPT_TRIANGLELIST,h.base,0,h.nv,0,h.ni/3);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,h.base,0,h.nv,0,h.ni/3);}};
 IDirect3DSurface9* z=nullptr;d->GetDepthStencilSurface(&z);d->SetTexture(8,nullptr);d->SetTexture(1,albedo);d->SetTexture(2,dist);d->SetTexture(7,normals);d->SetTexture(6,k.pores);d->SetDepthStencilSurface(nullptr);bool ok=false;
 if(SUCCEEDED(d->SetRenderTarget(0,k.to))){D3DVIEWPORT9 v={0,0,DWORD(k.w),DWORD(k.h),0,1};d->SetViewport(&v);d->SetTexture(0,lit);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0);all(k.gather);d->SetRenderState(D3DRS_COLORWRITEENABLE,7);ok=true;}
 d->SetTexture(0,nullptr);const bool home=SUCCEEDED(d->SetRenderTarget(0,scene));D3DVIEWPORT9 v={0,0,DWORD(W),DWORD(H),0,1};d->SetViewport(&v);
 if(ok&&home){d->SetTexture(8,k.half);all(k.paint);}
 for(int s=0;s<13;s++)d->SetTexture(s,nullptr);d->SetStreamSource(1,nullptr,0,0);d->SetDepthStencilSurface(z);if(z)z->Release();return ok&&home;
}
}
