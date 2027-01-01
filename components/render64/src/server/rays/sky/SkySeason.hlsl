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

// Render the background separately from the ground. Narrow windows, mast
// silhouettes and foliage use full-resolution device-supplied linear depth.
[numthreads(8,8,1)]
void Composite(uint3 id:SV_DispatchThreadID){
 if(any(id.xy>=size))return;
 float2 uv=(float2(id.xy)+.5)/float2(size);
 float3 slope=viewRay(uv);
 float z=distanceTex[id.xy];
 float4 raw=colourTex[id.xy];
 float3 c=pow(saturate(raw.rgb),2.2);
 float3 dir=normalize(slope);
 if(z>=.996*farZ){
   float2 half_=.5/float2(lowSize);float4 layer=.25*(cloudTex.SampleLevel(linearClamp,uv+half_*float2(.9,.4),0)+cloudTex.SampleLevel(linearClamp,uv+half_*float2(-.4,.9),0)+cloudTex.SampleLevel(linearClamp,uv+half_*float2(-.9,-.4),0)+cloudTex.SampleLevel(linearClamp,uv+half_*float2(.4,-.9),0));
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
   float over=max(0,peak-.60);
   sky*=1-(over*over)/max(.001,peak*(.40+over));
   sky+=saturate(layer.a)*skyDisks(dir)+skyOptics(dir,layer.a);
   // Some transparent particles and light sprites don't have their own depth.
   // Keep their small, bright features without reintroducing the stock sky.
   float3 extra=0;
   if(!cheap){
     float2 d=2./size;
     float3 local=colourTex.SampleLevel(linearClamp,uv+d,0).rgb+colourTex.SampleLevel(linearClamp,uv-d,0).rgb;
     extra=max(raw.rgb-.5*local-.075,0)*.65;
   }
   c=sky+extra;
 }else if(z>nearZ){
   float3 p=eye+slope*z;
   float2 rel=(p.xy-eye.xy)/shadowSpan;
   float vis=shadowTex.SampleLevel(linearClamp,rel+.5,0);
   float inner=1-smoothstep(.36,.50,max(abs(rel.x),abs(rel.y)));
   float diffuse=1-smoothstep(.45,1,max(c.x,max(c.y,c.z)));
   float surfaceSun=(1-night)*smoothstep(.0,.14,sunDir.z);
   c*=1-inner*diffuse*surfaceSun*.46*(1-saturate(vis));
   c=aerial(c,dir,z*length(slope));
 }else {finalOut[id.xy]=raw;return;}
 float noise=frac(52.9829189*frac(dot(float2(id.xy),float2(.06711056,.00583715))))-.5;
 float3 encoded=pow(saturate(c),1/2.2);
 finalOut[id.xy]=float4(all(isfinite(encoded))?encoded+noise/255.:raw.rgb,raw.a);
}