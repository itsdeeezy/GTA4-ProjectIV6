// Light and shadow of Project IV6, Direct3D 12, shader model 6.5.
// Pass 1 (half size): how much of the lamps' light really arrives at each place, and what glows nearby.
// Pass 2 (full size): puts that onto the finished picture, before the HUD.
cbuffer Frame : register(b0) {
 row_major float4x4 viewProj;
 float3 eye;float nearZ;
 float3 rayX;float farZ;      // the ray of a pixel: front + rayX * ndc.x + rayY * ndc.y, one metre along the axis
 float3 rayY;uint count;
 float3 front;uint tick;
 uint2 size;uint2 half_;
 float night,amount,bounce,ready;
 row_major float4x4 before;      // the last picture's viewProj
 float3 sun;float deep;          // the way to the sun (or moon), how many times light may be thrown on: 0 = the short way
 float3 sunC;float wetOn;float3 skyLow;float skyOn;float3 skyTop;float level;float3 sunTint;float sunReal;float4 seaK;      // the game's own colours of the hour
};
struct Light {float3 p;float range;float3 c;float size;float3 d;float kind,outer,inner,extra,fill;};
RaytracingAccelerationStructure world : register(t0);
StructuredBuffer<Light> lights : register(t1);
Texture2D<float4> colour : register(t2);
Texture2D<float> distance_ : register(t3);
Texture2D<float4> lightIn : register(t4);
Texture2D<float4> glowIn : register(t5);
Texture2D<float4> paintIn : register(t6);      // what the game itself wrote of every surface: its colour,
Texture2D<float4> normalIn : register(t7);     // the way it faces (with the relief of its picture),
Texture2D<float4> glossIn : register(t8);      // x how much it shines, y how sharply
Texture2D<float4> shineIn : register(t9);
Texture2D<float4> heaven : register(t10);      // the light of the sky in every direction (Sky), in the units of the picture
ByteAddressBuffer air : register(t11);         // the page of the weather (WeatherPage.h)
SamplerState round_ : register(s0);
RWTexture2D<float4> out0 : register(u0);
RWTexture2D<float4> out1 : register(u1);
RWTexture2D<float4> out2 : register(u2);
RWTexture2D<float2> out3 : register(u3);
RWTexture2D<float> out4 : register(u4);
RWTexture2D<float4> out5 : register(u5);
RWStructuredBuffer<int> meter : register(u6);      // sum, number, and what one unit of the game's light is in the finished picture (x 65536)
static float E=.05;static bool glassy=false;
void expose(){int e=meter[2];E=e>0?e/65536.:.05;}
static const float3 Y=float3(.2126,.7152,.0722);
float3 lin(float3 c){return pow(saturate(c),2.2);}
float3 show(float3 c){return pow(saturate(c),1/2.2);}
uint mixup(uint v){v=v*747796405u+2891336453u;uint w=((v>>((v>>28)+4))^v)*277803737u;return (w>>22)^w;}
static uint seed;
float rnd(){seed=mixup(seed);return (seed>>8)*(1/16777216.);}
// Even noise over the picture and over time.
float calm(uint2 p,uint n){float2 q=float2(p)+5.588238*float(n&63);return frac(52.9829189*frac(dot(q,float2(.06711056,.00583715))));}
float3 ray(float2 pix){float2 n=(pix+.5)/float2(size)*2-1;return front+rayX*n.x-rayY*n.y;}
float3 place(int2 p){return eye+ray(p)*distance_[p];}
// The flat face at a pixel, from the neighbours on the same surface.
float3 face(int2 p,float3 at,float z){
 int2 m=int2(size)-1;float l=distance_[max(p-int2(1,0),0)],r=distance_[min(p+int2(1,0),m)],u=distance_[max(p-int2(0,1),0)],d=distance_[min(p+int2(0,1),m)];
 float3 a=abs(l-z)<abs(r-z)?at-place(max(p-int2(1,0),0)):place(min(p+int2(1,0),m))-at;
 float3 b=abs(u-z)<abs(d-z)?at-place(max(p-int2(0,1),0)):place(min(p+int2(0,1),m))-at;
 float3 n=cross(b,a);float q=dot(n,n);if(q<1e-14)return normalize(eye-at);n/=sqrt(q);return dot(n,eye-at)<0?-n:n;
}
// The game's own falloff, so that light is only ever taken away where something stands in it.
float3 arrives(Light l,float3 p,float3 n){
 float3 v=l.p-p;float q=dot(v,v),k=saturate(1-q/(l.range*l.range));if(k<=0)return 0;
 float s=sqrt(max(q,1e-4));v/=s;k=saturate((k*k-.3333333)*1.5);k*=saturate((dot(n,v)-.2)*1.25);if(k<=0)return 0;
 if(l.kind>.5)k*=smoothstep(l.outer,max(l.inner,l.outer+.02),dot(-v,l.d));
 return l.c*k;
}
bool blocked(float3 o,float3 d,float a,float b){
 RayDesc r={o,a,d,b};RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
 q.TraceRayInline(world,0,255,r);q.Proceed();return q.CommittedStatus()==COMMITTED_TRIANGLE_HIT;
}
float3 sky(float3 d){return skyLow+skyTop*saturate(d.z*.5+.5);}
// Four looks beside each other: the light of the sky is a small picture, and its places would show as tiles in still water.
float3 above(float3 d){if(skyOn<.5)return sky(d)*E;float2 u=float2(.5+atan2(d.y,d.x+(abs(d.x)+abs(d.y)<1e-6?1e-5:0))/6.2831853,acos(clamp(d.z,-1,1))/3.1415927),h=float2(.62/192,.62/96);float3 s=0;
 [unroll]for(int i=0;i<4;i++){float2 q=u+h*float2(i&1?1:-1,i&2?1:-1);s+=heaven.SampleLevel(round_,float2(q.x,clamp(q.y,.006,.994)),0).rgb;}return s*.25;}
// Where the weather keeps its maps.
static const uint SKYMAP=SKY_AT,GROUND=SKY_AT+65536,WAVES=SKY_AT+131072,FOAM=SKY_AT+171072;
float4 four(uint at){uint v=air.Load(at);return float4(v&255,(v>>8)&255,(v>>16)&255,v>>24)/255.;}
float4 chart(uint base,float2 xy){float2 q=(xy+8000)/125-.5;int2 i=floor(q);float2 f=q-i;int2 j=(i+1)&127;i&=127;
 return lerp(lerp(four(base+(i.y*128+i.x)*4),four(base+(i.y*128+j.x)*4),f.x),lerp(four(base+(j.y*128+i.x)*4),four(base+(j.y*128+j.x)*4),f.x),f.y);}
float hash(int2 p){uint v=mixup(uint(p.x)*1597334677u^uint(p.y)*3812015801u);return (v>>8)*(1/16777216.);}
float knoll(float2 p){int2 i=floor(p);float2 f=p-i;f=f*f*(3-2*f);return lerp(lerp(hash(i),hash(i+int2(1,0)),f.x),lerp(hash(i+int2(0,1)),hash(i+1),f.x),f.y);}
// How wet a place in the open is: x the film on it, y standing water. Hollows are where they are, they fill and dry.
float2 wetness(float3 p,float3 n){
 if(wetOn<.5)return 0;float flat=smoothstep(.72,.97,n.z);float4 g=chart(GROUND,p.xy);float film=saturate(g.r*2.2)*lerp(.45,1,flat);
 float deep_=.55*knoll(p.xy*.34)+.3*knoll(p.xy*.93+17)+.15*knoll(p.xy*2.7+5);float pool=flat*flat*smoothstep(.985,.997,n.z)*smoothstep(0,.05,deep_-lerp(.78,.50,saturate(g.g)))*smoothstep(.02,.12,g.g);return float2(film,pool);}
float3 unpackGlow(uint v){float3 c=float3(v&255,(v>>8)&255,((v>>16)&127)*2)/255.;return c*c*8;}
// What a ray finds: the picture where the picture shows it, else the surface's own colour in the light of a few lamps.
float3 found(float3 o,float3 d,float reach,out float way){
 RayDesc q={o,.01,d,reach};RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> k;k.TraceRayInline(world,0,255,q);k.Proceed();way=reach;
 if(k.CommittedStatus()!=COMMITTED_TRIANGLE_HIT){way=1e9;return reach>30&&skyOn>.5?above(d):0;}
 way=k.CommittedRayT();uint g=k.CommittedInstanceContributionToHitGroupIndex(),own=k.CommittedInstanceID();
 float3 h=o+d*way;float4 c=mul(float4(h,1),viewProj);
 if(c.w>nearZ){float2 uv=c.xy/c.w*float2(.5,-.5)+.5;if(uv.x>0&&uv.y>0&&uv.x<1&&uv.y<1){int2 w=uv*size;float e=distance_[w];if(abs(e-c.w)<.1+.02*c.w)return glassy?lin(colour[w].rgb):g&&!((g>>23)&&reach<30)?max(lin(colour[w].rgb),unpackGlow(g)):(g?0:lin(colour[w].rgb));}}
 if(g)return (g>>23)&&reach<30?0:min(unpackGlow(g),glassy?.55:8);
 float3 paint=float3(own&255,(own>>8)&255,(own>>16)&255)/255.;paint*=paint;float3 l=sky(-d);const uint FEW=6;
 if(count){float3 s=0;[loop]for(uint i=0;i<FEW;i++){uint a=min(uint((i+rnd())*count/FEW),count-1);s+=arrives(lights[a],h,-d);}l+=s*(float(count)/FEW);}
 return paint*l*E;
}
// The flat side of what a ray met: two more rays beside it, they meet the same thing.
bool meet(float3 o,float3 d,float reach,out float way,out uint g,out uint own){
 RayDesc q={o,.01,d,reach};RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> k;k.TraceRayInline(world,0,255,q);k.Proceed();
 way=k.CommittedRayT();g=k.CommittedInstanceContributionToHitGroupIndex();own=k.CommittedInstanceID();return k.CommittedStatus()==COMMITTED_TRIANGLE_HIT;
}
float3 side(float3 o,float3 d,float way){
 float3 t=normalize(cross(d,abs(d.z)>.9?float3(1,0,0):float3(0,0,1))),b=cross(d,t);float e=.004+.02/max(way,.5);float3 d1=normalize(d+t*e),d2=normalize(d+b*e);float a,c;uint x,y;
 if(!meet(o,d1,way*1.5+1,a,x,y)||!meet(o,d2,way*1.5+1,c,x,y))return -d;
 float3 h=o+d*way,n=cross(o+d1*a-h,o+d2*c-h);float q=dot(n,n);if(q<1e-16)return -d;n/=sqrt(q);return dot(n,d)>0?-n:n;
}
float3 around(float3 n){float3 t=normalize(cross(n,abs(n.z)>.9?float3(1,0,0):float3(0,0,1))),b=cross(n,t);float a=6.2831853*rnd(),r=rnd(),s=sqrt(r);return t*(cos(a)*s)+b*(sin(a)*s)+n*sqrt(1-r);}
// What one lamp of all, drawn by its share, and the sun send to a place. Both with a shadow ray.
float3 direct(float3 p,float3 n){
 float3 sum=0,o=p+n*.02;
 if(count){const uint FEW=8;int take=-1;float total=0,best=0,u=rnd();float3 mine=0;[loop]for(uint i=0;i<FEW;i++){uint a=min(uint((i+rnd())*count/FEW),count-1);float3 c=arrives(lights[a],p,n);float w=dot(c,Y);if(w<=1e-5)continue;total+=w;float q=w/total;if(u<q){take=a;mine=c;best=w;u/=q;}else u=(u-q)/(1-q);}
  if(take>=0){float3 to=lights[take].p-o;float s=length(to);if(!blocked(o,to/s,.01,max(.02,s-lights[take].size-.22)))sum+=mine*(total/best)*(float(count)/FEW);}}
 float k=dot(n,sun);if(k>0&&dot(sunC,1)>1e-4&&!blocked(o,sun,.02,600))sum+=sunC*sunTint*k;
 return sum*E;
}
// A whole path of light, backwards: from a place out into the city until the sky, a lamp, a neon or the picture itself answers.
static bool heavenToo=false;      // only what is wet shows the sky: the game gives its own sky to dry things already
float3 path(float3 o,float3 d,out float way,bool mirror){
 float3 sum=0,T=1;way=1e9;
 [loop]for(uint b=0;b<uint(deep);b++){
  float t;uint g,own;if(!meet(o,d,160,t,g,own)){if(b||heavenToo)sum+=T*above(d);break;}
  if(!b)way=t;float3 h=o+d*t;float4 c=mul(float4(h,1),viewProj);bool small_=(g>>23)!=0;
  if(g){if(!small_||(mirror&&!b))sum+=T*unpackGlow(g);break;}      // small ones are lamps of their own, direct() has them
  if(c.w>nearZ){float2 uv=c.xy/c.w*float2(.5,-.5)+.5;if(all(uv>0)&&all(uv<1)){int2 w=uv*size;if(abs(distance_[w]-c.w)<.08+.015*c.w){sum+=T*lin(colour[w].rgb);break;}}}      // the picture knows this place, with all its light
  float3 n=side(o,d,t),paint=float3(own&255,(own>>8)&255,(own>>16)&255)/255.;paint=min(paint*paint,.85);
  sum+=T*paint*direct(h,n);T*=paint;float live=saturate(max(T.r,max(T.g,T.b))*1.5);if(rnd()>=live)break;T/=live;
  o=h+n*.02;d=around(n);}
 return sum;
}
[numthreads(8,8,1)]
void gather(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=half_))return;
 expose();int2 p=min(int2(id.xy*2+uint2(tick&1,(tick>>1)&1)),int2(size)-1);float z=distance_[p];
 if(!(z>nearZ&&z<farZ*.6)||ready<.5){out0[id.xy]=float4(1,1,1,1);out1[id.xy]=0;out2[id.xy]=0;out3[id.xy]=0;out4[id.xy]=0;out5[id.xy]=0;return;}
 float3 at=place(p),flat_=face(p,at,z),n=normalIn[p].xyz*2-1;float nn=dot(n,n);n=nn>.5&&nn<1.6&&dot(n/sqrt(nn),flat_)>-.2?n/sqrt(nn):flat_;seed=mixup(id.x+id.y*4099u+tick*26699u);
 float lift=.006+.0016*z;float3 o=at+flat_*lift+normalize(eye-at)*lift*.5;
 // All lamps without shadow, and one of them drawn by its share: one shadow ray speaks for all.
 static const uint RAYS=3;float3 all=0,always=0;float total=0,extra=0;float best[RAYS]={0,0,0};int take[RAYS]={-1,-1,-1};float3 mine[RAYS];float u[RAYS];float4 signC=0;int signAt=-1;float v0=rnd();{float q=calm(id.xy,tick);for(uint j=0;j<RAYS;j++){mine[j]=0;u[j]=frac(q+j*.3333333);}}
  // Whole groups of pixels throw away the lamps that reach none of them, in the same order as without (by Astra, measured 2 to 6 times faster).
  uint here=WaveActiveBallot(true).x;float3 low=WaveActiveMin(at),high=WaveActiveMax(at);
 [loop]for(uint chunk=0;chunk<count;chunk+=32){
  uint left=0xffffffffu>>(32u-min(count-chunk,32u));
  if(count>=16){uint k=min(chunk+WaveGetLaneIndex(),count-1);float3 lp=lights[k].p,e=max(max(low-lp,lp-high),0);float far_=abs(lights[k].range)*1.0001+.01;left&=~(WaveActiveBallot(dot(e,e)>far_*far_).x&here);}
 [loop]while(left!=0){uint i=chunk+firstbitlow(left);left&=left-1;float3 c=arrives(lights[i],at,n);float w=dot(c,Y);if(w<=1e-5)continue;
  if(lights[i].fill>.5){always+=c;continue;}
  if(lights[i].extra>.5){extra+=w;float q=w/extra;if(v0<q){signAt=i;signC=float4(c,w);v0/=q;}else v0=(v0-q)/(1-q);continue;}      // what glows is not in the game's picture yet: it comes on top
  all+=c;total+=w;float share=w/total;[unroll]for(uint j=0;j<RAYS;j++){if(u[j]<share){take[j]=i;mine[j]=c;best[j]=w;u[j]/=share;}else u[j]=(u[j]-share)/(1-share);}}}
 float3 lit=0,got=0;
 [loop]for(uint j=0;j<RAYS+1;j++){bool sign=j==RAYS;int which=sign?signAt:take[j%RAYS];if(which<0)continue;Light l=lights[which];float3 to=l.p-o;float s=length(to);to/=s;
  // A point on the glowing body, not its middle: near the foot of a post the shadow is hard, far away it is soft.
  float3 t=normalize(cross(to,abs(to.z)>.9?float3(1,0,0):float3(0,0,1))),b=cross(to,t);float a=6.2831853*rnd(),r=sqrt(rnd())*l.size;float3 aim=l.p+(t*cos(a)+b*sin(a))*r-o;float far_=length(aim);
  bool dark=blocked(o,aim/far_,.01,max(.02,far_-l.size-.22));      // .22: the lamp's own glass and shade
  if(!dark){if(sign)got=signC.rgb*(extra/signC.w);else lit+=mine[j%RAYS]*(total/max(best[j%RAYS],1e-5))/RAYS;}}
 if(total<=0)lit=all;got*=bounce;
 // What is left, colour by colour. base: what the game gives this place without any lamp.
 float3 base=max(sky(n)+sunC*saturate(dot(n,sun)),.01);all+=always;lit+=always;float3 share=(base+lit)/(base+all);
 {float3 own=lin(paintIn[p].rgb),seen_=lin(colour[p].rgb);float a=dot(own,Y),b=dot(seen_,Y);if(a>.02&&a<.9&&b>.002&&b<.8&&!((id.x|id.y)&3)){InterlockedAdd(meter[0],int(clamp(log2(b/(a*dot(base+all,Y))),-14,4)*64));InterlockedAdd(meter[1],1);}}
 // What glows or is brightly lit sends its light on: one ray to the surroundings.
 float open=1;      // how much of the sky and the street a corner still sees
 if(deep>0){const uint PATHS=2;float3 in_=0;float seen=0;[loop]for(uint i=0;i<PATHS;i++){float way=1e9;float3 d=around(n),c=0;if(dot(d,flat_)>0)c=path(o,d,way,false);float m=dot(c,Y);in_+=c*min(1,3/max(m,1e-3));seen+=smoothstep(0,5,way);}
  open=lerp(.3,1,seen/PATHS);got+=in_/PATHS*bounce;}
 else if(bounce>0){float3 t=normalize(cross(n,abs(n.z)>.9?float3(1,0,0):float3(0,0,1))),b=cross(n,t);float a=6.2831853*rnd(),r=rnd(),s=sqrt(r);float3 d=t*(cos(a)*s)+b*(sin(a)*s)+n*sqrt(1-r);
  float way;float3 near=dot(d,flat_)>0?found(o,d,24,way):(way=1e9,(float3)0);open=lerp(.45,1,smoothstep(0,2.2,way));
  float m=dot(near,Y);got+=near*min(1,1.5/max(m,1e-3))*bounce;}
 // Under a roof, behind glass, in a crack: where the game shows a place darker than the open sky would make it, this light comes in by the same share.
 {float3 own=lin(paintIn[p].rgb);float open_=dot(own*sky(n),Y)*E;if(open_>1e-4)got*=lerp(.04,1,smoothstep(.22,1,dot(lin(colour[p].rgb),Y)/open_));}
 // The mirror picture of what shines: wet road, paint, glass, polished floor.
 float4 shine=0;float2 gloss=glossIn[p].xy;float2 wet=0;bool mirror_=false;
 if(bounce>0&&wetOn>.5&&n.z>.5){wet=wetness(at,flat_);{float3 q=paintIn[p].rgb;wet.y*=1-smoothstep(.10,.24,(q.g-q.b)/max(q.g,.02))*smoothstep(-.06,.02,q.g-q.r);}if(wet.x+wet.y>.02&&blocked(o+float3(0,0,.15),normalize(float3(.02,.03,1)),.05,90))wet=0;      // it does not rain in under a roof
  wet.y*=1-.85*smoothstep(35,110,z);wet.x*=saturate(1-gloss.x*.5);if(max(wet.x*.8,wet.y)>.05){mirror_=true;n=normalize(lerp(n,flat_,max(wet.x*.55,wet.y)));}}
 if(bounce>0&&(gloss.x>.06||mirror_)){float3 v=normalize(at-eye);float rough=lerp(.32,.03,saturate(gloss.y*1.6));if(mirror_)rough=lerp(min(rough,lerp(.30,.13,wet.x)),.012,wet.y);float3 h=normalize(n+(float3(rnd(),rnd(),rnd())*2-1)*rough*.6),d=reflect(v,h);
  if(dot(d,flat_)>.01){float way;heavenToo=mirror_&&skyOn>.5;float3 c=deep>0?path(o,d,way,true):found(o,d,90,way);float fres=.04+.96*pow(1-saturate(dot(-v,h)),5);float much=way<1e8?saturate(gloss.x*1.4)*lerp(fres,1,.12):0;
   if(mirror_){float f0=.02+.98*pow(1-saturate(dot(-v,h)),5);much=max(much,f0*max(wet.x*.75,wet.y));}      // water: 2 parts in 100 from above, all of it at the horizon
   shine=float4(c*min(1,(mirror_?1.1:4)/max(dot(c,Y),1e-3)),1)*much;}}
 // The sun's own colour at this height, where it really shines: a ray to a point of its disc (0.53 degrees), so the edge of the light is soft far from what throws the shadow.
 if(sunReal>.5){float k=dot(n,sun);if(k>.01){float3 t=normalize(cross(sun,abs(sun.z)>.9?float3(1,0,0):float3(0,0,1))),b=cross(sun,t);float a=6.2831853*rnd(),r=sqrt(rnd())*.00465;
  if(!blocked(o,normalize(sun+(t*cos(a)+b*sin(a))*r),.02,400)){float3 s0=sky(n)+all,s1=sunC*k;share*=(s0+s1*sunTint)/max(s0+s1,1e-4);}}}
 share*=1-max(.38*wet.x,.45*wet.y);got*=1-.3*max(wet.x,wet.y);      // wet stone is darker: what goes into the film comes out of it only in part
 out5[id.xy]=shine;
 out0[id.xy]=float4(share*open,1);out1[id.xy]=float4(got,1);out2[id.xy]=float4(n,.6);out4[id.xy]=z;
 float4 c0=mul(float4(at,1),viewProj),c1=mul(float4(at,1),before);out3[id.xy]=c1.w>nearZ?(c1.xy/c1.w-c0.xy/c0.w)*float2(.5,-.5)*half_:0;
}
// One ray per place is grainy: neighbours on the same face share what they found.
[numthreads(8,8,1)]
void soften(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=half_))return;
 float z=distance_[id.xy];float3 n=colour[id.xy].xyz,sum=glowIn[id.xy].rgb;float w=1;
 if(z<=0){out0[id.xy]=0;return;}
 float a=6.2831853*calm(id.xy,tick),wide=half_.y*.03;
 [unroll]for(int i=0;i<12;i++){float r=sqrt((i+.5)/12)*wide;float s,c;sincos(a+i*2.3999632,s,c);int2 k=int2(id.xy)+int2(round(float2(c,s)*r));if(any(k<0)||any(k>=int2(half_)))continue;
  float e=distance_[k];if(e<=0)continue;float3 m=colour[k].xyz;float v=pow(saturate(dot(n,m)),8)*exp(-abs(e-z)/(.02*z+.02*r));sum+=glowIn[k].rgb*v;w+=v;}
 out0[id.xy]=float4(sum/w,1);
}
#include "CarPaint.hlsl"
// Half size to full size along the surfaces.
[numthreads(8,8,1)]
void compose(uint3 id:SV_DispatchThreadID){
 if(all(id.xy==0)){if(meter[1]>50){float e=exp2(meter[0]/(64.*meter[1])),o=meter[2]/65536.;meter[2]=max(1,int((o>0?lerp(o,e,.06):e)*65536));}meter[0]=0;meter[1]=0;}
 if(any(id.xy>=size))return;
 float4 raw=colour[id.xy];float z=distance_[id.xy];if(!(z>nearZ&&z<farZ*.6)||ready<.5){out0[id.xy]=raw;return;}
 int2 off=int2(tick&1,(tick>>1)&1);float2 q=(float2(id.xy)-off)*.5;int2 b=int2(floor(q));float2 f=q-b;float3 s=0,g=0,r=0;float w=0;
 // The plane of the pixel: along a street the distance changes fast and is still one surface.
 int2 m=int2(size)-1;float dx=distance_[min(int2(id.xy)+int2(2,0),m)],ex=distance_[max(int2(id.xy)-int2(2,0),0)],dy=distance_[min(int2(id.xy)+int2(0,2),m)],ey=distance_[max(int2(id.xy)-int2(0,2),0)];
 float slope=min(abs(dx-z),abs(ex-z))+min(abs(dy-z),abs(ey-z));
 [unroll]for(int j=-1;j<=2;j++)[unroll]for(int i=-1;i<=2;i++){
  int2 k=clamp(b+int2(i,j),0,int2(half_)-1);float e=distance_[min(k*2+off,m)];float2 t=abs(float2(i,j)-f);
  float v=exp(-dot(t,t)*.9)*(1e-4+exp(-abs(e-z)/(.004*z+slope*1.5+.01)));s+=lightIn[k].rgb*v;g+=glowIn[k].rgb*v;r+=shineIn[k].rgb*v;w+=v;}
 s/=w;g/=w;r/=w;float3 c=lin(raw.rgb);
 // Its own colour, as far as the picture tells: bright things are not painted brighter.
 float top=max(c.r,max(c.g,c.b));float3 own=lin(paintIn[id.xy].rgb);float3 paint=dot(own,1)>.004||dot(normalIn[id.xy].xyz,1)>.1?own:lerp(.12,c/max(top,.02),.75)*lerp(.55,.25,saturate(top));
 float keep=smoothstep(.75,1,top);      // lamps and signs themselves stay as they are
 c*=lerp(lerp(1,s,amount),1,keep);c+=(paint*g+r)*(1-keep);
 {int kind=sort(id.xy);if(kind)c=lacquer(c,id.xy,kind);}
 // A little grain hides the steps of 8 bits in the dark.
 float3 o=show(c)+(calm(id.xy,tick)-.5)/255.;out0[id.xy]=float4(o,raw.a);
}
// ---- the sea ----
// The surface of the water, traced: waves from Living Water near the camera, wind ripples of the real steepness everywhere (Cox and Munk 1954: the steepness of the sea grows with the wind),
// Fresnel, the mirror picture of sky and city, light that fades with the depth as in the harbour (Secchi depth), foam. In: the finished picture and where the game drew water.
float4 swell(float2 xy){      // height, slope x, slope y, how much of it there is
 int2 corner=int2(asint(air.Load(120)),asint(air.Load(124)));float2 q=(xy-corner)*.5;int2 i=floor(q);if(any(i<1)||any(i>97))return 0;float2 f=q-i;
 #define H_(a,b) asfloat(air.Load(WAVES+(((a)*100+(b))*4)))
 float4 b0=float4((1-f.x)*(1-f.x)*(1-f.x),3*f.x*f.x*f.x-6*f.x*f.x+4,-3*f.x*f.x*f.x+3*f.x*f.x+3*f.x+1,f.x*f.x*f.x)/6,b1=float4((1-f.y)*(1-f.y)*(1-f.y),3*f.y*f.y*f.y-6*f.y*f.y+4,-3*f.y*f.y*f.y+3*f.y*f.y+3*f.y+1,f.y*f.y*f.y)/6;
 float4 c0=float4(-(1-f.x)*(1-f.x),3*f.x*f.x-4*f.x,-3*f.x*f.x+2*f.x+1,f.x*f.x)*.5,c1=float4(-(1-f.y)*(1-f.y),3*f.y*f.y-4*f.y,-3*f.y*f.y+2*f.y+1,f.y*f.y)*.5;
 float h=0;float2 g=0;[unroll]for(int b=0;b<4;b++)[unroll]for(int a=0;a<4;a++){float q_=H_(i.x+a-1,i.y+b-1);h+=q_*b0[a]*b1[b];g+=q_*.5*float2(c0[a]*b1[b],b0[a]*c1[b]);}
 float2 e=min(q,98-q);float in_=smoothstep(1,14,min(e.x,e.y));return float4(h*in_,g*in_,in_);}
float foamAt(float2 xy){int2 corner=int2(asint(air.Load(120)),asint(air.Load(124)));float2 q=(xy-corner)*.5;int2 i=floor(q);if(any(i<0)||any(i>98))return 0;float2 f=q-i;
 #define F_(a,b) ((air.Load((FOAM+(a)*100+(b))&~3u)>>(((FOAM+(a)*100+(b))&3u)*8))&255)
 return lerp(lerp(F_(i.x,i.y),F_(i.x+1,i.y),f.x),lerp(F_(i.x,i.y+1),F_(i.x+1,i.y+1),f.x),f.y)/255.;}
[numthreads(8,8,1)]
void water(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=size))return;float z=distance_[id.xy];out4[id.xy]=z;out1[id.xy]=0;if(glossIn[id.xy].r<.5||seaK.w<=0)return;
 float3 way=ray(id.xy);if(way.z>-1e-4||eye.z<level+.05)return;float t=(level-eye.z)/way.z;if(t>12000)return;
 float4 s=0;[unroll]for(int k=0;k<3;k++){s=swell((eye+way*t).xy);t=(level+s.x-eye.z)/way.z;}
 bool bed=z>nearZ&&z<farZ*.6;if(t<nearZ||(bed&&z<t-.05-.004*t))return;      // something stands before the water
 expose();seed=mixup(id.x+id.y*4099u+tick*26699u);float3 P=eye+way*t;float far_=length(way)*t;float3 v=normalize(-way);
 // Ripples: each as steep as its share of the whole; those smaller than a pixel become roughness.
 float2 wind=seaK.xy;float U=length(wind);float2 w0=U>.05?wind/U:float2(1,0);float total=.0018+.0042*min(U,18),foot=far_*length(rayY)*2/size.y/sqrt(max(v.z,.02)),lost=0;float2 slope=s.yz;const int N=14;
 float2 warp=float2(knoll(P.xy*.21),knoll(P.xy*.21+91))*2.2;
 [loop]for(int i=0;i<N;i++){float L=11*pow(.72,i),a=(hash(int2(i,7))-.5)*2.3;float2 d=float2(w0.x*cos(a)-w0.y*sin(a),w0.x*sin(a)+w0.y*cos(a));float k=6.2831853/L,o_=sqrt(9.81*k+7.4e-5*k*k*k);
  float part=total/N*(L>4?1-.85*s.w:1),keep=exp(-pow(foot/L*1.7,2));float ph=dot(P.xy+warp*min(1,L*.5),d)*k-o_*seaK.z+hash(int2(i,31))*6.2831853;slope+=d*(cos(ph)*sqrt(2*part)*keep);lost+=part*(1-keep*keep);}
 float gusts=.55+.9*knoll(P.xy*.013+w0*seaK.z*-.05);slope*=lerp(1,gusts,.6);      // cat's paws: the wind touches the water in patches
 float3 n=normalize(float3(-slope,1));float c=dot(n,v);if(c<.04){n=normalize(n+v*(.04-c));c=.04;}
 float eff=sqrt(c*c+lost*.45),F=.0204+.9796*pow(1-min(eff,1),5)/(1+9*lost);
 // The mirror picture.
 float3 refl=0;glassy=true;const int TWO=2;[loop]for(int j=0;j<TWO;j++){float r1=frac(calm(id.xy,tick)+j*.5),r2=frac(calm(id.yx+uint2(37,11),tick)+j*.5);float g=sqrt(-2*log(max(r1,.02)))*sqrt(lost+5e-4)*.55;float3 m=normalize(n+float3(cos(6.2831853*r2),sin(6.2831853*r2),0)*g);
  float3 d=reflect(-v,m);d.z=abs(d.z)+.004;d=normalize(d);float w_;float3 o=P+float3(0,0,.05+.0005*far_),h=ready>.5?(deep>0?path(o,d,w_,true):found(o,d,600,w_)):above(d);refl+=h*min(1,1.1/max(dot(h,Y),1e-3));}
 refl/=TWO;
 // What comes up out of the water: the bed, seen through it, and the water's own green.
 float3 day=(sky(float3(0,0,1))+sunC*sunTint*max(sun.z,0)*.9)*E;float3 K=float3(.80,.40,.46)*(1.9/clamp(seaK.w,.5,12));float deep_=bed?max(0,z-t)*length(way):1e4;float3 T=exp(-K*deep_*1.35);
 float3 up=float3(.010,.027,.026)*day*(1-T);if(bed)up+=lin(paintIn[id.xy].rgb)*.8*day*T;
 up+=float3(.004,.022,.017)*sunC*E*saturate(s.x*.8)*pow(saturate(dot(-v,normalize(float3(sun.xy,.15)))),3)*2;      // the sun through the top of a wave
 float3 col=lerp(up,refl,saturate(F));
 // The road of light below the sun or the moon.
 if(dot(sunC,1)>1e-4&&sun.z>.01){float3 h=normalize(v+sun);float q=lost+.0011,nh=max(dot(n,h),1e-3),tan2=(1-nh*nh)/(nh*nh),D=exp(-tan2/q)/(3.14159*q*nh*nh*nh*nh),f=.0204+.9796*pow(1-saturate(dot(v,h)),5),sp=f*D/(4*max(eff,.05));
  if(sp>1e-3&&(ready<.5||!blocked(P+float3(0,0,.05),sun,.02,600)))col+=sunC*sunTint*E*min(sp,24)*.9;}
 // Foam: where waves break, behind boats, and a thin edge at walls and beaches.
 float edge=bed?saturate(1-deep_*max(v.z,.05)/.16):0,fo=saturate(foamAt(P.xy)*1.15+edge*.38);
 if(fo>.01){float2 x=P.xy-w0*seaK.z*.12;float p=.46*knoll(x*1.3)+.31*knoll(x*3.7+5)+.23*knoll(x*(far_<60?11:5)+9);float a=smoothstep(1-fo,1-fo+.30,p+.12)*saturate(fo*3);col=lerp(col,float3(.60,.63,.64)*day+refl*.05,a*.85);}
 // Gathered over time, in a scale where one glint does not outshine all others. Smooth water close by needs hardly any of it and stays quick.
 col=max(col,0);col/=1+dot(col,Y);
 {float4 q=mul(float4(P,1),before);float3 old=0;float w=0;if(q.w>nearZ){float2 u=(q.xy/q.w*float2(.5,-.5)+.5)*size-.5;int2 k=int2(floor(u));float2 e=u-k;
   [unroll]for(int b=0;b<2;b++)[unroll]for(int a=0;a<2;a++){int2 m=k+int2(a,b);if(any(m<0)||any(m>=int2(size)))continue;float4 o=lightIn[m];float y=(a?e.x:1-e.x)*(b?e.y:1-e.y)*(abs(o.a-q.w)<.06*q.w+.1&&o.a>0?1:0);old+=o.rgb*y;w+=y;}}
  if(w>.3)col=lerp(col,old/w,lerp(.80,.94,saturate(sqrt(lost)*11)));}
 out1[id.xy]=float4(col,t);col/=max(1-dot(col,Y),.02);
 out0[id.xy]=float4(show(col)+(calm(id.xy,tick)-.5)/255.,1);out4[id.xy]=t;
}
