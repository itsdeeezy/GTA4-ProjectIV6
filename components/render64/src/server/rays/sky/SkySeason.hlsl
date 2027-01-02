#include "Season.hlsli"
#include "Atmosphere.hlsli"
#include "CloudRoll.hlsli"
#include "Calendar.hlsli"
#include "NightSky.hlsli"
Texture2D<float4> nightTex:register(t11);

// The Milky Way, the nebulae and the galaxies, once, for the whole sky.
[numthreads(8,8,1)]
void Night(uint3 id:SV_DispatchThreadID){
 const float2 uv=(float2(id.xy)+.5)/float2(4096,2048);const float a=uv.x*6.2831853,b=(.5-uv.y)*3.14159265;
 noiseOut[id.xy]=float4(min(nightStill(float3(cos(b)*cos(a),cos(b)*sin(a),sin(b)),.00153),60),1);
}

// ---- the air over the streets ----
// Fog is a body, not a veil: it lies on the ground and the water, as thick as the weather of that place makes it, its top rises and sinks, it drifts with the wind, and roofs stand out of it. Rain
// and snow hang under the clouds they fall from. The sun comes through the gaps of the clouds in beams, lamps and signs glow into it. Marched at a quarter of the size, softened over the pictures before.
// Sea fog is a cloud that lies on the ground: a deck with a billowing top, hard at its edge, with holes and tongues. Towers cut through it. Its crests shine in the sun and shade the hollows behind.
static const float FOG_LID=1.75;
float fogDeck(float2 xy,float m,out float whole){      // how high the deck stands here, in metres
 const float2 go=lowWindOffset;const float a=noiseTex.SampleLevel(linearWrap,(xy-go)/2300.+.11,0).b,b=noiseTex.SampleLevel(linearWrap,(xy-go*1.15)/620.+.37,0).b;
 whole=smoothstep(.30-.42*m,.50-.30*m,a*.7+b*.3);      // thin fog is banks with gaps, thick fog closes
 return (14+50*m)*(.50+.62*smoothstep(.25,.75,a)+.45*(b-.5))*lerp(.35,1,whole);
}
float fogAt(float3 p,float m,float far_,bool fine){      // how full of drops, 0..1
 float whole;const float deck=fogDeck(p.xy,m,whole);if(p.z>deck*FOG_LID+12)return 0;
 const float3 q=float3(p.xy-lowWindOffset*1.1,p.z);
 // round heads on top, larger ones carrying smaller ones
 const float big=shapeBodies(q/float3(105,105,70)+float3(0,0,nowSec*.0032));float lift=34*big+10*(cloudVolume(q/float3(38,38,24)+float3(3,7,nowSec*.011))-.5);
 [branch]if(fine&&far_<2600)lift+=(13*(cloudVolume(q/float3(13,13,9)+float3(0,5,nowSec*.03))-.5)+6*(cloudVolume(q/5.1+nowSec*.05)-.5)*smoothstep(900,200,far_))*smoothstep(2600,1200,far_);
 const float up=deck+lift*(.45+.55*m)-p.z,edge=smoothstep(0,5+5*m,up);if(edge<=0)return 0;
 // inside it is not even either: between the houses it comes in veils
 float veil=1;[branch]if(fine&&far_<700){veil=lerp(1,.08+1.84*smoothstep(.30,.70,cloudVolume(q/float3(31,31,15)+float3(0,0,nowSec*.02))*.65+cloudVolume(q/float3(9.5,9.5,6)+float3(5,0,nowSec*.05))*.35),smoothstep(700,250,far_)*.95);}
 return edge*whole*veil*lerp(1,.70,smoothstep(12,0,p.z));
}
float4 airAt(float3 p,float far_,out float top){      // x: fog, y: rain or snow, both in 1/m
 const float4 w=shapeWeather(p.xy);const float m=saturate(w.a),fall=w.b*51.;top=0;
 float fog_=0;[branch]if(m>.015)fog_=.026*pow(m,1.15)*lerp(.60,1,smoothstep(4,26,p.z))*fogAt(p,m,far_,cheap==0)+.00022*m*exp(-max(p.z,0)/160.);
 const float streak=.45+1.1*noiseTex.SampleLevel(linearWrap,(p.xy+p.z*float2(.22,.10)-lowWindOffset*.6)/620.+.11,0).b;
 const float hang=fall*smoothstep(cloudBase*1.05,cloudBase*.6,p.z)*streak,white=snow/max(snow+rain,.001);
 return float4(fog_,lerp(.00021*pow(max(hang,0),.66),.00036*pow(max(hang,0),.75),saturate(white)),0,m);
}
// How far a cell of the low picture looks: to the farthest thing in it. With the one in its middle, a bridge's cables were there in one frame and the river behind in the next, and the fog between them jumped.
float farOf(int2 c){const float2 m=(float2(c)+.5)/float2(lowSize),e=1./float2(size);const float4 a=distanceTex.GatherRed(linearClamp,m-e),b=distanceTex.GatherRed(linearClamp,m+e);return max(max(max(a.x,a.y),max(a.z,a.w)),max(max(b.x,b.y),max(b.z,b.w)));}
[numthreads(8,8,1)]
void Mist(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=lowSize))return;const int2 at=int2(id.xy);
 const float2 uv=(float2(at)+.5)/float2(lowSize);const float3 slope=viewRay(uv),dir=normalize(slope);const float len=length(slope);
 float z=farOf(at);const bool sky=z>=.996*farZ||z<=nearZ;
 const float most=9000,reach=sky?(dir.z>.002?min(most,max(1,(max(cloudBase,420.)-eye.z)/dir.z)):most):min(most,z*len);
 const float jit=frac(52.9829189*frac(dot(float2(at),float2(.06711056,.00583715)))+(reuse!=0?(tick&63)*.61803399:0));
 const float3 src=night>.5?moonDir:sunDir;const float cs=dot(dir,src);const float3 power=night>.5?atmMoon():atmSun();const float h=atmEyeKm();
 const float3 beam=power*atmBeam(h,src.z),blue_=power*atmDiffuse(h,src.z)+max(ambient,0)*(.06+.18*night);
 // Drops throw all colours back alike. What comes from everywhere in a fog is sun and sky together, and under closed clouds no blue is left in it.
 const float3 Yf=float3(.2126,.7152,.0722);float3 all_=beam*max(src.z,.12)+blue_;all_=lerp(all_,dot(all_,Yf)*float3(.985,1,1.03),.25+.65*saturate(cover));
 const float3 pale=lerp(beam,dot(beam,Yf)*float3(1.02,1,.97),.12+.60*saturate(cover*1.3-.2));      // drops take the red out of a low sun's light as well
 const float3 white_=all_*(dot(blue_,Yf)/max(dot(all_,Yf),1e-6));
 const float glowCity=saturate(night)*(.35+.65*saturate(cover));
 const float g1=lerp(.78,.60,saturate(shapeWeather(eye.xy).a*1.6)),g2=-.18,ph=(.72*(1-g1*g1)*pow(max(1+g1*g1-2*g1*cs,1e-3),-1.5)+.28*(1-g2*g2)*pow(max(1+g2*g2-2*g2*cs,1e-3),-1.5))/(4*atmPi),phF=.30*ph/(.30+ph)*(1-.55*saturate(cover));      // in a fog the sun is a soft disc, not a white wall
 float3 L=0;float T=1,mean=0;const uint N=cheap!=0?26u:56u;const bool home=padding.y>.5;
 // Fog has a lid: looked at from above, every look goes into the deck itself and none into the clear air over it. Rain and snow are everywhere.
 const float here=saturate(max(shapeWeather(eye.xy).a,fog)),lid=(14+50*here)*1.35*FOG_LID+12;const bool only=rain+snow<.01;float start=0,stop_=reach;
 if(only&&here>.015){if(eye.z>lid)start=dir.z<-1e-4?min(reach,(lid-eye.z)/dir.z):reach;else if(dir.z>1e-4)stop_=min(reach,(lid-eye.z)/dir.z);}
 const float long_=max(stop_-start,0);float was=0;
 [loop]for(uint i=0;i<N;i++){
  const float u=(i+jit)/N,bend=start>0?1.:.35,t=start+long_*u*u*(bend+(1-bend)*u),e=(i+1.)/N,edge=long_*e*e*(bend+(1-bend)*e),ds=edge-was;was=edge;if(long_<=0)break;
  const float3 p=eye+dir*t;float top;const float4 a=airAt(p,t,top);float sigma=a.x+a.y;if(home)sigma*=smoothstep(8,45,t);if(sigma<1e-7)continue;
  const float2 rel=(p.xy-src.xy*(p.z/max(src.z,.06))-eye.xy)/shadowSpan;const float in_=1-smoothstep(.40,.5,max(abs(rel.x),abs(rel.y)));
  const float vis=lerp(1-.75*saturate(cover),shadowTex.SampleLevel(linearClamp,rel+.5,0),in_);
  // the way of the sun through the fog, and how deep below its skin this place is
  float over=0,cover_=0;[branch]if(a.x>3e-4){const float3 to=normalize(float3(src.xy,max(src.z,.10)));const float k=.026*pow(a.w,1.15);
   over=k*(11*fogAt(p+to*7,a.w,t,false)+30*fogAt(p+to*28,a.w,t,false));if(cheap==0)over+=k*80*fogAt(p+to*80,a.w,t,false);
   float w_;cover_=k*max(0,fogDeck(p.xy,a.w,w_)+8-p.z)*w_;}
  const float through=exp(-over)*.68+.32*exp(-over*.20),deep=1-exp(-a.x*70);
  const float3 day_=lerp(blue_,white_,.18+.72*saturate(cover));
  float3 s=pale*vis*(1.5*through*lerp(phF,.0796,.45*deep)+deep*.085*exp(-over*.16))+day_*(.24+.80*exp(-cover_*.42))*(.95+.45*saturate(cover)*(1-night));
  s+=glowCity*float3(.235,.170,.122)*(.16*exp(-max(p.z-10,0)/170.)+.84*exp(-max(p.z-6,0)/30.))*(.4+.6*deep);
  s+=flashStrength*float3(.25,.30,.42)*.5;
  const float st=exp(-sigma*ds);L+=T*s*(1-st);mean+=T*(1-st)*t;T*=st;if(T<.01){T=0;break;}
 }
 // Lamps, signs and lit windows shine into the fog round them: what is bright in the picture, spread as wide as the fog is thick.
 const float thick=1-T;
 [branch]if(thick>.02&&!home){const float turn_=6.2831853*jit;float3 glow=0;float n=0;[loop]for(int k=0;k<14;k++){const float r=sqrt((k+.5)/14.);float s_,c_;sincos(turn_+k*2.3999632,s_,c_);const float2 q=uv+float2(c_*size.y/float(size.x),s_)*r*.085;n++;if(any(q<0)||any(q>1))continue;
   const float zq=distanceTex[int2(q*float2(size))];if(zq>=.99*farZ)continue;float3 c=pow(saturate(colourTex.SampleLevel(linearClamp,q,0).rgb),2.2);const float top_=max(c.r,max(c.g,c.b));glow+=c*smoothstep(.28,.75,top_)*exp(-r*2.2)*saturate(1-exp(-zq*.02));}
  L+=glow/n*thick*(.10+.30*saturate(night));}
 L*=1+.40*(1-night);      // a bright veil by day: the eye opens in fog
 float4 now=float4(L,T);
 // What it looked like a picture ago, at the place this air had then.
 [branch]if(reuse!=0&&flashStrength<.01){const float r=clamp(mean/max(1-T,1e-4),3,reach);const float3 ref=eye+dir*r;const float4 cp=mul(float4(ref,1),prevVP);const float2 o=.5+float2(.5,-.5)*cp.xy/max(cp.w,.001);
  if(cp.w>0&&all(abs(o-.5)<.5-.5/float2(lowSize))){const float4 old=oldMist.SampleLevel(linearClamp,o,0);if(all(isfinite(old)))now=lerp(now,old,.90*(1-smoothstep(.10,.45,abs(now.a-old.a))));}}
 cloudOut[at]=all(isfinite(now))?float4(max(now.rgb,0),saturate(now.a)):float4(0,0,0,1);
}
// How closed the cover is by day (0 to 1), and a colour with that much of its blue gone.
float overcast(){return saturate(padding2.x)*saturate((cover-.45)*3)*(1-night);}
// How strong the game's cold film is now: in rain it has much less of it.
float film(){return saturate(padding2.x)*(1-.62*saturate((6-weatherAir.x)/5))*(1-.75*night)*(1-.8*saturate(rain*1.5));}
float filmHue(){return saturate(padding2.x)*(1-.62*saturate((6-weatherAir.x)/5))*(1-.30*night)*(1-.5*saturate(rain*1.5));}      // the colour of it is there by night and in the rain too
float3 greyed(float3 c,float k){return lerp(c,dot(c,float3(.2126,.7152,.0722))*float3(.985,1,1.035),k);}
// The low picture on the full one: neighbours that stand as far away count, so no fog hangs on an edge.
float4 mistOn(float2 uv,float z,bool sky){
 const float2 q=uv*float2(lowSize)-.5;const int2 b=int2(floor(q));const float2 f=q-b;float4 s=0,any_=0;float w=0,all=0,there=0;
 [unroll]for(int k=0;k<9;k++){const int2 o=int2(k%3,k/3)-int2(f<.5),c=clamp(b+o,0,int2(lowSize)-1);const float2 d=abs(float2(o)-f);
  const float e=farOf(c);const float like=sky?(e>=.996*farZ?1:.0008):exp(-abs(e-z)/(.05*z+2));
  const float q_=exp(-dot(d,d)*1.1),v=q_*like;const float4 x=mistTex[c];s+=x*v;w+=v;all+=q_;any_+=x*q_;there+=min(e,2500)*q_;}
 // A wire between places far away: none of the nine knows its air. It has its part of theirs, as much as it is nearer.
 any_/=all;const float part=saturate(z/max(there/all,1)),T=pow(saturate(any_.a),part);
 return lerp(float4(any_.rgb*((1-T)/max(1-any_.a,1e-3)),T),s/max(w,1e-9),smoothstep(.002,.03,w/all));}

float3 skyAt(float2 uv,float3 dir){
 float2 half_=.25/float2(lowSize);float4 layer=.25*(cloudTex.SampleLevel(linearClamp,uv+half_*float2(.9,.4),0)+cloudTex.SampleLevel(linearClamp,uv+half_*float2(-.4,.9),0)+cloudTex.SampleLevel(linearClamp,uv+half_*float2(-.9,-.4),0)+cloudTex.SampleLevel(linearClamp,uv+half_*float2(.4,-.9),0));
 // No world surface at this pixel. Below the physical horizon the
 // atmosphere LUT hits unlit ground. Extend its first sky row as haze
 // over missing distant silhouettes, retaining real terrain and water.
 float3 horizonDir=float3(dir.xy,max(dir.z,.018));
 float3 skyBase=skyLight(horizonDir);
 float horizonFade=smoothstep(.012,.29,-dir.z);
 skyBase*=1-.69*horizonFade;
 // Roll off the bright solar aureole before adding the resolved disc.
 float mx=max(skyBase.r,max(skyBase.g,skyBase.b));
 skyBase*=mx>.55?(.55+.37*(1-exp(-(mx-.55)/.9)))/mx:1;
 float3 clear=skyBase+smoothstep(.12,.95,layer.a)*nightSky(dir,nightTex,2*length(rayY)/float(size.y))*(dot(moonDir,dir)>.999922&&dot(moonDir,moonSun)<.94?0:1);
 float3 sky=layer.rgb+saturate(layer.a)*clear;
 // Compress only the radiance above the shoulder. Preserve disc brightness
 // and hue ratios, without changing the foreground or dimming the moon.
 float peak=max(sky.r,max(sky.g,sky.b));
 const float shut_=saturate((cover-.30)*1.8)*(1-night),knee=lerp(.60,.36,shut_),room_=lerp(.40,.26,shut_);      // behind closed clouds the sun is a pale disc, never a white wall
 float over=max(0,peak-knee);
 sky*=1-(over*over)/max(.001,peak*(room_+over));
 // A closed cover is white paper with the sun behind it, not slate: no blue or violet is left in it, and it is the brightest thing there is.
 {const float k=overcast(),body=1-saturate(layer.a);sky=greyed(sky,k*(.45+.30*body))*(1+.28*k*body);}
 sky+=saturate(layer.a)*skyDisks(dir)+skyOptics(dir,layer.a);
 return sky;
}

// The game smooths its edges and blurs the distance before this pass, so the rim of a roof, a pole or a leaf holds part of the
// game's own sky, and the sky beside it part of the roof. share() says how much of the old sky a pixel holds (x) and how
// sure that is (y); old is that sky, solid what stands in front of it and far its distance. Then the new sky takes the old one's place.
bool open(int2 q){return distanceTex[clamp(q,0,int2(size)-1)]>=.996*farZ;}
static const int2 WAY[8]={int2(1,0),int2(-1,0),int2(0,1),int2(0,-1),int2(1,1),int2(-1,1),int2(1,-1),int2(-1,-1)};
float2 share(int2 at,bool sky,float3 raw,out float3 old,out float3 solid,out float far){
 old=solid=0;far=0;float2 n=0;float near=9;
 [unroll]for(int k=0;k<8;k++)[unroll]for(int r=1;r<=4;r++){
   const int2 q=at+WAY[k]*r;
   [branch]if(all(q>=0)&&all(q<int2(size))){
     const float z=distanceTex[q];const bool o=z>=.996*farZ;const float w=r*r;
     if(o!=sky)near=min(near,r);
     if(o){old+=colourTex[q].rgb*w;n.x+=w;}else if(z>nearZ){solid+=colourTex[q].rgb*w;far+=z*w;n.y+=w;}
   }
 }
 if(near>4||n.x<.5||n.y<.5)return 0;
 old/=n.x;solid/=n.y;far/=n.y;
 const float3 line_=old-solid;const float l=dot(line_,line_);
 const float t=saturate(dot(raw-solid,line_)/max(l,1e-4));
 const float off=length(raw-solid-line_*t);                         // a lit window or a white ledge lies beside the line: that is no sky
 const float sure=smoothstep(.006,.03,l)*(1-smoothstep(.25,.6,off/sqrt(max(l,1e-4))));
 const float most=sky?1:near<1.5?.8:near<2.5?.55:near<3.5?.3:.15;   // and the blur reaches only so far into the wall
 const float least=sky?(near<1.5?.35:near<2.5?.7:near<3.5?.9:1):0;
 return float2(clamp(t,least,most),sure);
}
float3 overWorld(float3 c,float2 uv,float3 slope,float3 dir,float z){
   // In its cloudy weathers the game lays a cold green film over everything (measured on asphalt: red .62, blue 1.3 of the green). Under a real overcast sky grey is grey, a touch cool.
   {const float k=film()*(1-.7*smoothstep(.45,.85,max(c.r,max(c.g,c.b))));const float3 Y=float3(.2126,.7152,.0722),top0=0;const float hi_=max(c.r,max(c.g,c.b)),teal_=saturate((min(c.g,c.b)-c.r)/max(hi_,1e-4)*5);/* what is bright and not teal never went through the film: our snow. Its white stays white */const float3 w=c*lerp(1,float3(1.40,1,.92),filmHue()*lerp(1-.7*smoothstep(.45,.85,hi_),1,teal_)*lerp(1,teal_,smoothstep(.12,.34,hi_)));c=w*(dot(c,Y)/max(dot(w,Y),1e-5))*(1+(1.10+1.15*(1-smoothstep(.01,.16,dot(c,Y))))*k*(1-saturate(rain*2)*.6)*(1-.75*smoothstep(70,320,z)));}      // and a cloudy day is a bright one
   // By night the same weathers are drowned in blue, lit windows and all.
   {const float k=saturate(max(padding2.x,max(fog*1.6,cover*1.2-.2)))*night*.9;const float3 Y=float3(.2126,.7152,.0722);const float top_=max(c.b,c.g),blue=saturate((top_-c.r)/max(top_,1e-4)*3.)*smoothstep(40,160,z);c=lerp(c,dot(c,Y)*float3(1.10,1,.90)*(1+.5*smoothstep(.25,.6,c.b)),k*blue*(1-smoothstep(.05,.20,dot(c,Y))));}      // what is far only, and only what is blue: a lamp near by keeps its colour
  // By day the game paints its own blue-green haze over everything far away, into the picture itself (measured with our sky off). Most of it comes off again, the light stays.
  {const float3 Y=float3(.2126,.7152,.0722);const float top_=max(c.b,c.g),teal=pow(saturate((top_-c.r)/max(top_,1e-4)*1.45),1.3)*smoothstep(90,420,z)*(z<.985*farZ?1:0);const float l=dot(c,Y);float3 w=max(c+l*float3(.40,-.07,-.42)*teal*(1-night),0);c=w*(l/max(dot(w,Y),1e-5));}      // the tint is taken away, not the colour: brick stays brick
  // In the clear morning hours its film is green instead. A faint green over all of the distance goes, real green (leaves, copper roofs) stays.
  {const float3 Y=float3(.2126,.7152,.0722);const float l=dot(c,Y),mid_=.5*(c.r+c.b),over_=(c.g-max(mid_,c.r))/max(c.g,1e-4);float3 w=c;w.g=lerp(c.g,max(mid_,c.r)*1.02,step(0,over_)*(1-smoothstep(.16,.34,over_))*smoothstep(40,200,z)*(1-night)*.9);c=w*(l/max(dot(w,Y),1e-5));}
  // And its bright sky glows into the towers before it until they stand there whiter than any sky. Under clouds nothing far away outshines the sky behind it.
  {const float3 Y=float3(.2126,.7152,.0722);const float l=dot(c,Y),far_=smoothstep(160,520,z)*(1-night);[branch]if(far_>.01){const float top_=dot(skyLight(normalize(float3(dir.xy,max(dir.z,.08)))),Y)*lerp(1.15,.72,overcast()),k_=.45*top_;const float o=max(0,l-k_);const float soft=l>k_?k_+o*(top_-k_)/(o+top_-k_):l;c*=lerp(1,soft/max(l,1e-5),far_);}}
  // At noon over snow the game opens its eye so far that distant walls burn out to paper. They get their own brightness and colour back, snow on roofs stays white.
  {const float3 Y=float3(.2126,.7152,.0722);const float l=dot(c,Y),far_=saturate(padding2.x)*(1-night)*smoothstep(.10,.34,sunDir.z)*smoothstep(50,230,z)*(z<.985*farZ?1:0);
   c=max(l+(c-l)*(1+.55*far_),0)*lerp(1,lerp(.44,1,smoothstep(.60,.88,l)),far_);}
   float3 p=eye+slope*z;
   float3 to_=night>.5?moonDir:sunDir;float2 rel=(p.xy-to_.xy*(p.z/max(to_.z,.06))-eye.xy)/shadowSpan;
   float vis=shadowTex.SampleLevel(linearClamp,rel+.5,0);
   float inner=1-smoothstep(.36,.50,max(abs(rel.x),abs(rel.y)));
   float diffuse=1-smoothstep(.45,1,max(c.x,max(c.y,c.z)));
   float surfaceSun=(1-night)*smoothstep(.0,.14,sunDir.z)*(padding.x>.5?0:1);      // with ray tracing the light itself knows the clouds (Light.hlsl, gather)
   c*=1-inner*diffuse*surfaceSun*.46*(1-saturate(vis));
   // The game paints the distance in the colour of its own sky, which is gone: brown towers before a blue one. The far keeps its light and takes the
   // hue of the sky behind it. What shines (windows, signs) keeps its own.
   {const float3 Y=float3(.2126,.7152,.0722);const float murk=saturate(fog*1.6+rain*.8);      // in fog and rain the game adds much of its own brown air, and begins right before the eye
    const float far_=lerp(.24,.60,murk)*smoothstep(lerp(260,14,murk),lerp(1300,190,murk),z)*(1-(1-.85*murk)*smoothstep(.30,.62,max(c.x,max(c.y,c.z))));
    if(far_*(1-night)>.01){float3 air_=greyed(skyLight(normalize(float3(dir.xy,max(dir.z,.03)))),.85*overcast());air_=lerp(air_,dot(air_,Y)*float3(1.05,1,.94),.92*night);air_=lerp(air_,dot(air_,Y)*float3(.96,1,1.05),.55*(1-night)*saturate(sunDir.z*4));      // by day a breath of blue, not a coat of paint      // over a city at night the air is grey and a little warm
     c=lerp(c,air_*(dot(c,Y)/max(dot(air_,Y),1e-4)),far_*(1-night));}}
   // A city at night from afar: dark walls and lit windows, no grey paper. The game's veil goes from what is dark, and the windows burn warm.
   {const float3 Y=float3(.2126,.7152,.0722);const float far_=night*smoothstep(90,360,z)*(1-.6*saturate(fog*1.6+rain*.8));[branch]if(far_>.01){const float l=dot(c,Y);c*=lerp(1,lerp(.30,1.12,smoothstep(.022,.17,l)),far_);
    const float hi_=max(c.r,max(c.g,c.b)),grey_=1-smoothstep(.10,.35,(hi_-min(c.r,min(c.g,c.b)))/max(hi_,1e-4));const float3 warm_=float3(1.32,.95,.55);c=lerp(c,warm_*(dot(c,Y)/dot(warm_,Y)),.55*far_*grey_*smoothstep(.09,.28,l));}}
   // The air between scatters what light there is: blue under a blue sky, none of it under a closed one.
   const float3 full=aerial(c,dir,z*length(slope));const float shut=max(overcast(),.95*night);if(shut<.01)return full;
   const float3 only=aerial(0,dir,z*length(slope));return full-only+greyed(only,.85*shut);
}
// The game lets its bright sky glow over everything that stands before it (bloom), before this pass: every roof, mast and tree wears a soft
// pale seam of a sky that is no longer there. Measured at the towers of Broker: a fifth of the sky's shown colour, as wide as a bell of 8 pixels
// at 1080 lines. It is taken off again, and the new sky glows a little in its place.
float3 unglow(int2 at,float3 raw,float3 dir){
 const float wide=8*size.y/1080.;float seen=0;
 [unroll]for(int k=0;k<8;k++)seen+=open(at+int2(WAY[k]*wide*(k&1?.9:1.9)))?1:0;
 [branch]if(seen<.5)return raw;
 float3 sky=0;float n=0;
 [loop]for(int i=0;i<40;i++){float a=i*2.3999632,s,c;sincos(a,s,c);const int2 q=at+int2(round(float2(c,s)*wide*sqrt(-2*log(1-(i+.5)/40.3))));
   if(all(q>=0)&&all(q<int2(size))&&distanceTex[q]>=.996*farZ){sky+=colourTex[q].rgb;n++;}}
 if(n<.5)return raw;
 const float3 now=pow(saturate(skyLight(normalize(float3(dir.xy,max(dir.z,.05))))),1/2.2);
 return max(raw-.20*sky/40,raw*.4)+.07*now*(n/40);
}
float3 mistTone(float4 a){const float3 c=a.rgb;const float p=max(c.r,max(c.g,c.b)),o=max(0,p-.42);return c*(1-(o*o)/max(.001,p*(.26+o)));}
// Render the background separately from the ground. Narrow windows, mast
// silhouettes and foliage use full-resolution device-supplied linear depth.
// The game draws its sea some 800 m far and has a wall of fog behind it. With a clear view there was nothing from there to the horizon, and the houses on the far shore hung in the air.
// The same sea goes on to the horizon: in the colour the game's own water has right before it ends, and into the haze with the distance.
float3 farSea(float2 uv,float3 slope,float3 dir,float3 haze){
 const float t=(eye.z-.1)/max(-dir.z,1e-5);float3 own=0;float n=0,t0=800;
 [unroll]for(int s=-1;s<=1;s++){[loop]for(int k=1;k<=26;k++){const float2 q=uv+float2(s*.021,k*.011);if(q.y>=1||q.x<0||q.x>=1)break;const float e=distanceTex[int2(q*float2(size))];if(e>=.996*farZ||e<=nearZ)continue;
   const float3 w=viewRay(q)*e;if(abs(eye.z+w.z)>1.3||dot(w,w)<4e4)continue;
   [unroll]for(int j=0;j<4;j++){const float2 a=q+float2((j-1.5)*.0055,.006+.005*(j&1));const float b=distanceTex[min(int2(a*float2(size)),int2(size)-1)];if(b<farZ*.99&&b>nearZ&&abs(eye.z+viewRay(a).z*b)<1.3){own+=pow(saturate(colourTex.SampleLevel(linearClamp,a,0).rgb),2.2);n++;t0=min(1600,length(w));}}
   break;}}
 float3 c=n>0?overWorld(own/max(n,1),uv,slope,dir,min(t0,farZ*.9)):haze*lerp(float3(.25,.29,.34),.45,night);
 return lerp(haze,c,exp(-max(t-t0,0)/2600)*smoothstep(0,.004,-dir.z));}
[numthreads(8,8,1)]
void Composite(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=size))return;
 float2 uv=(float2(id.xy)+.5)/float2(size);
 float3 slope=viewRay(uv);
 float z=distanceTex[id.xy];
 float4 raw=colourTex[id.xy];
 if(!(z>nearZ)){finalOut[id.xy]=raw;return;}
 float3 dir=normalize(slope);
 const bool sky=z>=.996*farZ;const int2 at=int2(id.xy);
 bool rim=false;
 [unroll]for(int k=0;k<8;k++)rim=rim||open(at+WAY[k]*(k<4?3:2))!=sky||(k<4&&open(at+WAY[k])!=sky);
 float2 t=float2(sky?1:0,1);float3 old=0,solid=0;float far=z;
 [branch]if(rim)t=share(at,sky,raw.rgb,old,solid,far);
 // Far things come and go in a grid of dots (every other pixel): there a pixel gets the share of its neighbourhood, not all or nothing.
 [branch]if(rim){float other=0,tent=sky?4:0;[unroll]for(int k=0;k<8;k++){const bool o=open(at+WAY[k]);if(k<4&&o!=sky)other++;tent+=o?(k<4?2:1):0;}
  if(other>=3&&t.y>0){t.x=lerp(.5,tent/16,.6);t.y=1;}else if(other>=3){t.y=1;t.x=sky?1:0;}}
 if(t.y<=0)t.x=sky?1:0;
 float3 behind=0,front_=0;
 [branch]if(sky||t.x>0){behind=skyAt(uv,dir);[branch]if(dir.z<-.0003&&eye.z>1.5)behind=farSea(uv,slope,dir,behind);}
 float4 air_=float4(0,0,0,1);[branch]if(pageValid!=0)air_=mistOn(uv,sky?z:(far>0?far:z),sky);
 // Where wire and sky share a pixel each has its own fog: one for both, and the upper cable of a bridge fell into dashes.
 float4 airF=air_,airB=air_;[branch]if(pageValid!=0&&rim&&t.y>0&&t.x>0&&t.x<1){const float4 o_=mistOn(uv,sky?(far>0?far:z):farZ,!sky);if(sky)airF=o_;else airB=o_;}
 if(sky){
   // Some transparent particles and light sprites don't have their own depth.
   // Keep their small, bright features without reintroducing the stock sky.
   if(!cheap){
     if(rim)behind+=max(raw.rgb-max(old,solid)-.10,0)*.65*step(.5,dot(old,1)>0?1:0);
     else{
       float2 d=2./size;
       float3 local=colourTex.SampleLevel(linearClamp,uv+d,0).rgb+colourTex.SampleLevel(linearClamp,uv-d,0).rgb;
       behind+=max(raw.rgb-.5*local-.075,0)*.65;
     }
   }
   [branch]if(rim&&t.y>0&&t.x<1)front_=overWorld(pow(saturate(unglow(at,solid,dir)),2.2),uv,slope,dir,far);
   t.x=lerp(1,t.x,t.y);
 }else{
   // What the wall itself looks like: the pixel without the old sky in it.
   float3 pure=clamp((raw.rgb-t.x*old)/max(1-t.x,.2),min(raw.rgb,solid),max(raw.rgb,solid));
   front_=overWorld(pow(saturate(unglow(at,rim?lerp(raw.rgb,pure,t.y):raw.rgb,dir)),2.2),uv,slope,dir,z);
   t.x*=t.y;
 }
 [branch]if(pageValid!=0){behind=behind*airB.a+mistTone(airB);front_=front_*airF.a+mistTone(airF);}
 t.x=rim?smoothstep(.12,.88,t.x):t.x;                                // a little crisper than the blur was
 float noise=frac(52.9829189*frac(dot(float2(id.xy),float2(.06711056,.00583715))))-.5;
 float3 encoded=lerp(pow(saturate(front_),1/2.2),pow(saturate(behind),1/2.2),saturate(t.x));
 finalOut[id.xy]=float4(all(isfinite(encoded))?encoded+noise/255.:raw.rgb,raw.a);
}

// What mirrors and water see: the whole sky with its clouds, all round, a sixteenth of it anew in every picture. In alpha: how much of the sun (or the
// moon) gets through the clouds to each place of the ground, 6 km round, the map repeats itself and stays where it is in the world.
[numthreads(8,8,1)]
void Dome(uint3 id:SV_DispatchThreadID){
 const uint2 n=uint2(512,256);uint2 q=id.xy;
 if(reuse!=0){const uint k=(tick*7)&15;if(any(id.xy>=n/4))return;q=id.xy*4+uint2(k&3,k>>2);}
 if(any(q>=n))return;
 const float2 uv=(float2(q)+.5)/float2(n);const float az=(uv.x-.5)*6.2831853,po=uv.y*3.14159265;
 const float3 dir=float3(sin(po)*cos(az),sin(po)*sin(az),cos(po));
 float3 base=skyLight(float3(dir.xy,max(dir.z,.018)))*(1-.69*smoothstep(.012,.29,-dir.z));
 const float mx=max(base.r,max(base.g,base.b));base*=mx>.55?(.55+.37*(1-exp(-(mx-.55)/.9)))/mx:1;
 float through=1;
 [branch]if(pageValid!=0){
  [branch]if(dir.z>-.01){float range;const float4 c=pageMarch(q,dir,range);base=c.rgb+saturate(c.a)*base;const float peak=max(base.r,max(base.g,base.b)),over=max(0,peak-.60);base*=1-(over*over)/max(.001,peak*(.40+over));
   {const float k=overcast(),body=1-saturate(c.a);base=greyed(base,k*(.45+.30*body))*(1+.28*k*body);
   // what is mirrored goes through overWorld() as well and comes out of it grey
   const float3 Y=float3(.2126,.7152,.0722),w=base/lerp(1,float3(1.40,1,.92),filmHue());base=w*(dot(base,Y)/max(dot(w,Y),1e-5));}}
  const float3 src=night>.5?moonDir:sunDir;
  [branch]if(src.z>.03){const float2 ground=(floor(eye.xy/6000.-uv+.5)+uv)*6000.;const uint many=12;const float ds=cloudDepth()/(src.z*many);float3 p=float3(ground,0)+src*(cloudBase/src.z+.5*ds);float tau=0;
   [loop]for(uint j=0;j<many;++j,p+=src*ds){tau+=pageOptical(p)*ds;if(tau>5.6)break;}
   through=lerp(1,exp(-tau),smoothstep(.03,.13,src.z));}
 }
 skyOut[q]=all(isfinite(base))?float4(max(base,0),through):float4(0,0,0,1);
}
