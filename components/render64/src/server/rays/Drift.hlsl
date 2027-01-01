// What the seasons let fall: leaves from October on, petals of the cherry trees in April, fireflies in the nights of June and July. Project IV6, our own code.
// Every leaf is a thing of its own with its own way down. It finds the ground with a ray, lies on it the way the ground lies, and has sun or shade with a second ray.
// Pass 1 marks the pixels (nearest wins), pass 2 puts them into the finished picture, after the light and the sky.
cbuffer Frame : register(b0) {
 row_major float4x4 viewProj;float3 eye;float nearZ;float3 rayX;float farZ;float3 rayY;uint count;float3 front;uint tick;uint2 size;uint2 half_;float night,amount,bounce,ready;row_major float4x4 before;
 float3 sun;float deep;float3 sunC;float wetOn;float3 skyLow;float skyOn;float3 skyTop;float level;float3 sunTint;float sunReal;float4 seaK;
};
cbuffer Now : register(b1) {uint trees;float time,month,hour;float2 wind;float rain,gust;};
struct Tree {float3 p;float tall;float3 c;float falls;};
RaytracingAccelerationStructure world : register(t0);
StructuredBuffer<Tree> tree : register(t1);
Texture2D<float> distance_ : register(t2);
RWTexture2D<uint> mark : register(u0);
RWTexture2D<float4> picture : register(u1);
RWStructuredBuffer<int> meter : register(u2);
uint mixup(uint v){v=v*747796405u+2891336453u;v=((v>>((v>>28)+4))^v)*277803737u;return (v>>22)^v;}
float chance(uint a,uint b){return (mixup(a*1664525u^mixup(b+0x9e3779b9u))>>8)*(1/16777216.);}
bool ground(float3 o,float3 d,float far_,out float t,out float3 n){
 RayDesc q={o,.01,d,far_};RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> k;k.TraceRayInline(world,0,255,q);k.Proceed();t=far_;n=float3(0,0,1);
 if(k.CommittedStatus()!=COMMITTED_TRIANGLE_HIT)return false;t=k.CommittedRayT();return true;}
bool shaded(float3 o,float3 d){RayDesc q={o,.02,d,120};RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> k;k.TraceRayInline(world,0,255,q);k.Proceed();return k.CommittedStatus()!=COMMITTED_NOTHING;}
void put(int2 p,float w,float3 c,float a){      // nearest first: 12 bits of distance, 4 of cover, 16 of colour
 if(any(p<0)||any(p>=int2(size))||a<.04)return;float z=distance_[p];if(z>nearZ&&w>z+.03+.004*z)return;
 uint d=4095-uint(saturate(log2(1+w)/7)*4095),q=(d<<20)|(uint(saturate(a)*15+.5)<<16)|(uint(saturate(c.r)*31+.5)<<11)|(uint(saturate(c.g)*63+.5)<<5)|uint(saturate(c.b)*31+.5);InterlockedMax(mark[p],q);}
static const uint SLOTS=192;
[numthreads(64,1,1)]
void drift(uint3 id:SV_DispatchThreadID){
 uint n=id.x/SLOTS,i=id.x%SLOTS;if(n>=trees)return;Tree T=tree[n];uint own=asuint(floor(T.p.x*4))*73856093u^asuint(floor(T.p.y*4))*19349663u;
 float r0=chance(own,i*7),r1=chance(own,i*7+1),r2=chance(own,i*7+2),r3=chance(own,i*7+3),r4=chance(own,i*7+4);
 bool petal=month>2.9&&month<5,fly=month>5&&month<7.3;float E=meter[2]>0?meter[2]/65536.:.05;
 float2 way=wind/max(length(wind),.1);float blow=min(length(wind),9);
 if(fly){      // one in four trees has them; they blink as they rise, every one in its own time
  if(hour>4.5&&hour<20.4||rain>.1||i>=14||chance(own,991)>.45)return;float s=time*.13+r0*40;float3 at=T.p+float3(sin(s*1.7+r1*9)*3+(r1-.5)*13,cos(s*1.3+r2*9)*3+(r2-.5)*13,2.6);float t;float3 g;if(!ground(at,float3(0,0,-1),9,t,g))return;
  float beat=frac(time/(4.2+2*r3)+r4);at.z+=-t+.35+1.5*frac(r0*7+s*.2)+.35*beat;float lit=smoothstep(0,.05,beat)*(1-smoothstep(.09,.2,beat));if(lit<.02)return;
  float4 c=mul(float4(at,1),viewProj);if(c.w<.6||c.w>70)return;float2 p=(c.xy/c.w*float2(.5,-.5)+.5)*size;float px=clamp(.030/c.w*size.y,1.1,9);int k=int(ceil(px));
  for(int y=-k;y<=k;y++)for(int x=-k;x<=k;x++){int2 q=int2(p)+int2(x,y);float e=length(float2(q)+.5-p)/px;float a=exp(-e*e*3.2)*lit;put(q,c.w,lerp(float3(.62,.92,.16),float3(1,1,.72),saturate(exp(-e*e*12))),a);}
  return;}
 float few=petal?(chance(own,77)<.30?smoothstep(3.25,3.65,month)*(1-smoothstep(4.25,4.7,month)):0):smoothstep(8.9,10.4,month)*(1-.85*smoothstep(11.2,11.95,month));
 if(few<=0)return;
 const uint AIR=petal?34:22;bool flying=i<AIR;float3 at;float3 N,A;float turn_;float big=petal?.016+.006*r3:.042+.034*r3;
 float a0=6.2831853*r0,far0=sqrt(r1)*(flying?3.6:7.5);
 if(flying){
  if(r4>few*(petal?1:.9)*(petal?1:lerp(.35,1,T.falls)))return;
  float fall=petal?.55:.95+.5*r2,high=T.tall*(.5+.45*r2),P=high/fall+6+9*r3,u=time/P+r3*17;uint turn0=uint(int(floor(u))+4096);float s=frac(u)*P;
  a0=6.2831853*chance(own+turn0,i);far0=sqrt(chance(own+turn0,i+900))*3.4;at=T.p+float3(cos(a0)*far0,sin(a0)*far0,high);
  float t;float3 g;if(!ground(at,float3(0,0,-1),30,t,g))return;float land=t/fall,f=min(s,land);      // it falls straight above its place on the ground, blown from where the wind comes
  float sway=(1-smoothstep(land-.5,land,s));float3 off=float3(-way*(land-f)*blow*.16,0)+float3(sin(f*2.6+r0*9),cos(f*2.1+r1*9),0)*.32*sway;
  float3 from=at+float3(0,0,.02-f*fall)+off;if(s<land&&off.x*off.x+off.y*off.y>16)return;at=from;if(s>=land)at.z=at.z+.0;
  float w1=f*(3.1+2*r2),w2=f*(2.3+2*r1)+r0*6;float3 lie=float3(.14*(r0-.5),.14*(r1-.5),1);float3 tumble=float3(sin(w1)*cos(w2),sin(w1)*sin(w2),cos(w1));N=normalize(lerp(lie,tumble,sway));turn_=r4*40+f*1.3;
  if(s>land+5)return;      // then another one takes its place
 } else {
  if(petal?r4>few*.9:r4>few*lerp(.45,1,T.falls))return;
  // It lies there; a strong gust moves it a little way.
  far0*=petal?.7:1;at=T.p+float3(cos(a0)*far0,sin(a0)*far0,1.6);at.xy+=way*(.25*gust*.1*sin(time*.35+r2*30));float t;float3 g;if(!ground(at,float3(0,0,-1),8,t,g)||t<.25)return;at.z-=t-.012-.012*r2;
  N=normalize(float3((r2-.5)*.55,(r3-.5)*.55,1));turn_=r4*97;}
 float4 c=mul(float4(at,1),viewProj);if(c.w<.35||c.w>48)return;float2 m=c.xy/c.w;if(any(abs(m)>1.1))return;
 A=normalize(cross(N,abs(N.z)>.9?float3(1,0,0):float3(0,0,1)));float3 B=cross(N,A);float cs=cos(turn_),sn=sin(turn_);float3 X=(A*cs+B*sn)*big,Y=(B*cs-A*sn)*big;
 // Its two sides as steps on the screen, and back from the screen to the leaf.
 float4 cx=mul(float4(X,0),viewProj),cy=mul(float4(Y,0),viewProj);float2 S=float2(.5,-.5)*size;float2 p=(m*float2(.5,-.5)+.5)*size,jx=(cx.xy-m*cx.w)/c.w*S,jy=(cy.xy-m*cy.w)/c.w*S;
 float det=jx.x*jy.y-jx.y*jy.x,area=abs(det);float2 box=min(abs(jx)+abs(jy),60);
 float3 light=(skyLow+skyTop*saturate(N.z*.5+.5));float k=abs(dot(N,sun));if(dot(sunC,1)>1e-3&&!shaded(at+float3(0,0,.03),sun))light+=sunC*sunTint*(k*.85+.25);      // thin: light comes through as well
 static const float3 kinds[6]={float3(.42,.20,.045),float3(.36,.115,.03),float3(.30,.055,.025),float3(.26,.14,.05),float3(.17,.09,.045),float3(.38,.26,.07)};
 float3 paint=petal?lerp(float3(.80,.50,.56),float3(.86,.74,.76),r2):lerp(kinds[uint(r1*5.99)],kinds[uint(chance(own,5)*5.99)],.55)*(.7+.6*r3);if(!petal&&!flying)paint*=lerp(1,.72,r0);if(rain>.3&&!flying)paint*=.7;
 float3 col=pow(saturate(paint*light*E),1/2.2);
 if(area<1.6||max(box.x,box.y)<1){put(int2(p),c.w,col,saturate(area*1.9));return;}
 int2 lo=int2(floor(p-box)),hi=int2(ceil(p+box));
 [loop]for(int y=lo.y;y<=hi.y;y++)[loop]for(int x=lo.x;x<=hi.x;x++){float2 e=float2(x,y)+.5-p,l=float2(e.x*jy.y-e.y*jy.x,jx.x*e.y-jx.y*e.x)/det;float r=length(l),an=atan2(l.y,l.x);
  float edge=petal?.62+.16*cos(an)-.10*exp(-abs(an)*6):r3<.55?.58+.30*pow(abs(cos(an*2.5)),.8)+.05*cos(an*15):.34+.55*pow(abs(cos(an)),2.2);      // maple or a plain long leaf
  float a=saturate((edge-r)*sqrt(area)*.8+.5);if(a<=0)continue;float vein=petal?1:1-.20*exp(-abs(l.y)*26)*step(0,1)+.10*sin(l.x*9+r2*9)*.5;put(int2(x,y),c.w,col*vein*(1-.16*saturate(r)*(petal?-1:1)),a);}
}
[numthreads(8,8,1)]
void fallen(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=size))return;uint q=mark[id.xy];if(!q)return;mark[id.xy]=0;float a=((q>>16)&15)/15.;float3 c=float3((q>>11)&31,((q>>5)&63)*.5,q&31)/31.;float4 o=picture[id.xy];
 if(month>5&&month<7.3)o.rgb=saturate(o.rgb+c*a*(1-o.rgb*.5));else o.rgb=lerp(o.rgb,c,a);picture[id.xy]=o;
}
