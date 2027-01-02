// The waves as GTA IV's own water shader has them, for the traced light on them: three layers of its wave picture and the shape of the surface.
// The slope goes out in two halves of a number per channel, so an ordinary 8-bit picture is enough. Nothing drawn is 0.
// Compiled for Direct3D 9 (ps_3_0, entry mark) into WaveMark.h; DEEP puts the depth where FusionFix's own shaders put it (c209).
sampler2D wavePicture : register(s0);
float4 logDepth : register(c209);
float2 two(float a){a=saturate(a)*254.+1.;float h=floor(a);return float2(h/255.,a-h);}
float4 mark(float3 shape:TEXCOORD1,float3 at:TEXCOORD2,float3 eye:TEXCOORD3
#ifdef DEEP
 ,float4 deep:TEXCOORD9,out float depth:DEPTH
#endif
 ):COLOR{
 float3 way=at-eye;float near_=max(1-dot(way,way)*.0004,0);
 float2 n=(tex2D(wavePicture,at.xy*.002).zw-.5)*.0512*(1-near_)+shape.xy*near_/shape.z
  +(tex2D(wavePicture,at.xy*.01).zw-.5)*.256+(tex2D(wavePicture,at.xy*.0454545).zw-.5)*.4654545*near_;
#ifdef DEEP
 depth=abs(deep.y)<=0?deep.z/deep.w:log2(deep.w*logDepth.x)*logDepth.y;
#endif
 return float4(two(n.x+.5),two(n.y+.5));
}
