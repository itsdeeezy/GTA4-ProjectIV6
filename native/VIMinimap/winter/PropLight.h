// WinterHud composites onto the graded city. Sun's deferred constants are linear,
// so take their chromaticity and relative energy, not their absolute HDR magnitude.
// The filtered pre-winter RT supplies a bounded exposure correction. Storm::raster
// applies the falling snow and its depth-dependent extinction once, afterwards.
namespace PropLight {
static IDirect3DTexture9* card=nullptr;
static UINT samples=0;
static void lose(){if(card)card->Release();card=nullptr;samples=0;}
static void probe(IDirect3DDevice9* d){
 if(T_grey<.5f){if(card)lose();return;}
 if(card)return;
 if(FAILED(Raw::of(d)->CreateTexture(1,1,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&card,nullptr)))return;
 D3DLOCKED_RECT r={};
 if(FAILED(card->LockRect(0,&r,nullptr,D3DLOCK_DISCARD))){lose();return;}
 *static_cast<DWORD*>(r.pBits)=0xff808080;
 if(FAILED(card->UnlockRect(0)))lose();
}
static void bind(IDirect3DDevice9* d){
 const float night=sat(f.night),day=1-night;
 P high=P{.67f,.705f,.75f}*day+P{.121f,.143f,.178f}*night;
 P low=P{.34f,.36f,.405f}*day+P{.077f,.084f,.103f}*night;
 P sun=P{.115f,.108f,.095f}*day,axis={-.34f,.46f,.82f};
 const auto lum=[](P a){return a.dot({.30f,.55f,.15f});};
 const float y=lum(Sun::sky),g=lum(Sun::lower);
 if(g_presents-Sun::colourAt<=2&&y>.0001f&&y<500){
  axis=Sun::keyDirection;
  const P a=Sun::sky,b=Sun::lower;
  // Reject layouts in which c38 is padding or belongs to a different effect.
  const bool valid=g>.10f*y&&g<1.26f*y&&std::min(b.x,std::min(b.y,b.z))>=0;
  const float key=std::max(0.f,lum(Sun::bright)),direct=day*sat(6*axis.z)*std::min(.58f,key/(y+key+.001f));
  const float base=lum(high)*(1-.52f*direct);
  high=(a*(.64f/y)+P{.36f,.36f,.36f})*base;
  low=valid?(b*(.64f/y)+P{.18f,.18f,.18f})*base:high*.55f;
  sun=Sun::bright*(.87f*direct/std::max(.001f,key));
 }
 const float data[6][4]={{high.x,high.y,high.z,sat((Snow::amount-.008f)*9)},
  {low.x,low.y,low.z,sat(Snow::climate.glaze+Snow::climate.rate*480.f)},
  {sun.x,sun.y,sun.z,sat(T_grey)},{axis.x,axis.y,axis.z,std::max(0.f,std::min(2.f,T_propGain))},
  {.70f-.52f*night,.73f-.53f*night,.77f-.53f*night,std::max(0.f,T_fog)*(.011f+.003f*night)},
  {night,T_lamp,Lamps::closest[0].p[3],Lamps::closest[1].p[3]}};
 d->SetPixelShaderConstantF(10,data[0],6);
 d->SetPixelShaderConstantF(16,Lamps::closest[0].p,6);
 if(T_grey>.5f&&g_presents%180==0&&samples){Log("prop grey %u game draws night %.2f sky %.3f ground %.3f age %ld CSM %.0f cones %d gain %.2f",samples,night,y,g,long(g_presents-Sun::colourAt),Sun::k[0][3],int(data[5][2]>0)+int(data[5][3]>0),data[3][3]);samples=0;}
}
static const char* const read=R"(
 sampler2D city:register(s1);
 float4 zenith:register(c10),bounce:register(c11),keyLight:register(c12),keyDir:register(c13),mist:register(c14),street:register(c15);
 float4 cone[6]:register(c16);
 float3 headlight(float3 w,float3 n,float4 p,float4 a,float4 c){
  float3 l=p.xyz-w;float d2=max(dot(l,l),.001);l*=rsqrt(d2);
  float r=saturate(1-d2*p.w),x=saturate((-dot(l,a.xyz)-a.w)*c.w);
  return c.rgb*(x*r*r*saturate(dot(l,n)));
 }
 struct Incident {float3 diffuse,local,sky,direct,shade;float visibility;};
 Incident arrive(float3 w,float3 n,float3 face,float2 at,float sampled,float height,float wrap){
  Incident o;float night=street.x;
  float3 guide=tex2Dlod(city,float4(at,0,0)).rgb;
  float value=dot(guide,float3(.30,.55,.15));
  float exposure=keyDir.w*lerp(1,clamp(.68+value*.82+night*.20,.70,1.09),sampled);
  float4 shadow=sunlit(w,face);o.visibility=shadow.a;o.shade=shadow.rgb;
  float up=.5+.5*n.z;float facing=dot(n,keyDir.xyz);
  o.sky=lerp(bounce.xyz,zenith.xyz,up)*exposure;
  o.direct=keyLight.xyz*(exposure*lerp(1,shadow.a,saturate(sunEye.w)));
  float3 lamps=0;
  [branch]if(lampAt.w>.5){
   float4 l=snowLamp(w,n,street.y*exp2(-max(0,w.z-height-5)*.16),night);
   lamps=l.rgb*l.w;
  }
  [branch]if(street.z>0){
   float3 h=headlight(w,n,cone[0],cone[1],cone[2])+headlight(w,n,cone[3],cone[4],cone[5]);
   lamps=max(lamps,h*street.y/(1+dot(h,float3(.3,.55,.15))*street.y));
  }
  o.local=lamps;
  o.diffuse=o.sky+o.direct*saturate(facing+wrap*(1-facing))+lamps;
  return o;
 }
 // Neon, shop windows, lit signs and walls light what hangs beside them. The game's own small picture (128 x 72, taken before the winter is drawn) shows
 // them; it is read behind the piece and .6 and 1.6 m round it, so the light belongs to the place and stays when the view turns. A lit wall gives back about
 // .62 of the light that falls on it (as the eye sees it), hence 1.45. Never brighter than full light: nothing glows by itself.
 float3 around(float2 at,float d){
  float2 r=float2(.5,.89)/max(d,1.6);float3 s=tex2Dlod(city,float4(at,0,0)).rgb*2;float w=2;
  static const float2 ring[8]={float2(.6,0),float2(-.6,0),float2(0,.6),float2(0,-.6),float2(1.13,1.13),float2(-1.13,1.13),float2(1.13,-1.13),float2(-1.13,-1.13)};
  for(int i=0;i<8;i++){float3 c=tex2Dlod(city,float4(at+ring[i]*r,0,0)).rgb;float k=(i<4?1:.7)*(1+1.4*saturate(max(c.r,max(c.g,c.b))-.5));s+=c*k;w+=k;}
  s*=1.45/w;float l=dot(s,float3(.30,.55,.15));return lerp(s,l,.12)*min(1,lerp(.78,.96,street.x)/max(l,.01));
 }
 // clumps of a few centimetres, coarser far away. Two fixed sizes blended: the place itself must never be scaled by the distance. A thousand metres from the
 // middle of the map that moved the pattern by whole clumps from pixel to pixel, and from 9 m on the inside of a wreath was a grid of white dots.
 float lumps(float3 p){float3 s=sin(p*float3(61,67,73)+1.9*sin(p.yzx*float3(37,41,43)));return s.x*s.y+s.y*s.z+s.z*s.x;}
 float clump(float3 p,float d){
  float l=lerp(lumps(p),lumps(p*.30),saturate((d-6)*.12));
  return lerp(.5+.42*l,.5,saturate((d-45)*.02));
 }
 float3 finishProp(float3 rgb,float3 diffuse,float d){
  float3 grey=diffuse*(128./255.);
  float3 graded=lerp(dot(rgb,float3(.30,.55,.15)),rgb,.90);
  return lerp(mist.xyz,lerp(graded,grey,keyLight.w),exp2(-max(0,d-5)*mist.w));
 }
)";
}
