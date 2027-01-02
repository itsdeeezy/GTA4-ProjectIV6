#define IV6_WEATHER_AIR 1
#ifndef IV6_SKY_COMMON
#define IV6_SKY_COMMON
cbuffer SkyParams:register(b0) {
 row_major float4x4 prevVP;
 float3 eye; float farZ;
 float3 front; float nearZ;
 float3 rayX; float nowSec;
 float3 rayY; float dtSec;
 float3 sunDir; float night;
 float3 sunRGB; float cover;
 float3 ambient; float rain;
 float3 moonDir; float snow;
 float2 wind; float fog; float lightning;
 float wetness; float cloudBase; float cloudHeight; float cloudType;
 uint2 size; uint2 lowSize;
 uint tick; uint reuse; uint cheap; float shadowSpan;
 float3 prevEye; float reserved;
 float2 windOffset; float2 padding;
 float2 upperWindOffset; uint pageValid; float flashStrength; float4 bolt; float2 lowWindOffset; float2 padding2; float3 moonSun; uint lunarValid;float4 weatherAir;float4 calendar;
};
SamplerState linearClamp:register(s0);
SamplerState linearWrap:register(s1);
Texture2D<float4> colourTex:register(t0);
Texture2D<float> distanceTex:register(t1);
Texture2D<float4> singleTex:register(t2);
Texture2D<float4> multiTex:register(t3);
Texture2D<float4> skyTex:register(t4);
Texture2D<float4> oldCloud:register(t5);
Texture2D<float4> cloudTex:register(t6);
Texture2D<float> shadowTex:register(t7);
RWTexture2D<float4> singleOut:register(u0);
RWTexture2D<float4> multiOut:register(u1);
RWTexture2D<float4> skyOut:register(u2);
RWTexture2D<float4> cloudOut:register(u3);
RWTexture2D<float> shadowOut:register(u4);
RWTexture2D<float4> finalOut:register(u5);
float3 viewRay(float2 uv){float2 n=uv*2-1;return front+rayX*n.x-rayY*n.y;}
Texture2D<float4> noiseTex:register(t8);
Texture2D<float4> oldMist:register(t12);
Texture2D<float4> mistTex:register(t13);
RWTexture2D<float4> noiseOut:register(u6);
Texture2D<float4> weatherTex:register(t9);
Texture2D<float4> moonTex:register(t10);
#endif
