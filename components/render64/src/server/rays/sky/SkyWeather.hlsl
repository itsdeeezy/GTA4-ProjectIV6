#include "SkyCommonWeather.hlsli"
#include "Atmosphere.hlsli"
#include "CloudShapes.hlsli"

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
   float4 layer=cloudTex.SampleLevel(linearClamp,uv,0);
   float3 skyBase=skyLight(dir);
   // Roll off the bright solar aureole before adding the resolved disc.
   float mx=max(skyBase.r,max(skyBase.g,skyBase.b));
   skyBase*=lerp(1,1/(1+1.18*mx),(1-night)*(1-smoothstep(.027,.145,length(dir-sunDir))));
   float3 clear=skyBase+skyDisks(dir);
   float3 sky=layer.rgb+saturate(layer.a)*clear;
   // Some transparent particles and light sprites don't have their own depth.
   // Keep their small, bright features without reintroducing the stock sky.
   float3 extra=0;
   if(!cheap){
     float2 d=2./size;
     float3 local=colourTex.SampleLevel(linearClamp,uv+d,0).rgb+colourTex.SampleLevel(linearClamp,uv-d,0).rgb;
     bool alone=true;
     [unroll]for(int e=0;e<4;e++)alone=alone&&distanceTex[clamp(int2(id.xy)+int2(e==0?2:e==1?-2:0,e==2?2:e==3?-2:0),0,int2(size)-1)]>=.996*farZ;
     extra=alone?max(raw.rgb-.5*local-.075,0)*.65:0;
   }
   c=sky+extra;
 }else if(z>nearZ){
   // The game blurs the distance before this pass: the rim of a far roof holds light of the game's own bright sky, which is gone now.
   // Up to three pixels from the new sky a brighter pixel takes the colour that lies just behind it on the same wall.
   [branch]if(z>45){
     static const int2 WAY[8]={int2(1,0),int2(-1,0),int2(0,1),int2(0,-1),int2(1,1),int2(-1,1),int2(1,-1),int2(-1,-1)};
     float2 away=0;
     [unroll]for(int k=0;k<8;k++){
       int2 q=int2(id.xy)+WAY[k]*(k<4?3:2);
       if(all(q>=0)&&all(q<int2(size))&&distanceTex[q]>=.996*farZ)away-=normalize(float2(WAY[k]));
     }
     float g=dot(away,away);
     if(g>.1){
       int2 q=clamp(int2(round(float2(id.xy)+away/sqrt(g)*4)),0,int2(size)-1);
       float behind=distanceTex[q];
       if(behind<.99*farZ&&abs(behind-z)<.08*z){
         float3 wall=pow(saturate(colourTex[q].rgb),2.2);
         if(dot(c,float3(.21,.72,.07))>dot(wall,float3(.21,.72,.07)))c=lerp(c,wall,.85*smoothstep(45,110,z));
       }
     }
   }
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