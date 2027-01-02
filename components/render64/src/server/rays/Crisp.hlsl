// After DLSS: its picture is soft, and on thin edges and lit windows it still goes back and forth a little from picture to picture.
// First such places are held: a pixel counts as restless when its changes keep turning round (up, down, up). What changes once, a flake
// or a passing car, never gets there and is left alone. Then every pixel is taken a little further from its neighbours, never past the
// brightest or darkest of them, so there are no seams; where there is next to no contrast (sky, grain) nothing is done.
Texture2D<float4> soft:register(t0);Texture2D<float2> motion:register(t1);Texture2D<float4> held0:register(t2);Texture2D<float4> raw0:register(t3);
RWTexture2D<float4> crisp:register(u0);RWTexture2D<float4> held1:register(u1);RWTexture2D<float4> raw1:register(u2);
SamplerState lin:register(s0);
cbuffer K:register(b0){float much;uint W,H;uint fresh;float steady;uint MW,MH;uint pad;};
float3 at(int2 p){return soft[clamp(p,0,int2(W,H)-1)].rgb;}
float lum(float3 c){return dot(c,float3(.299,.587,.114));}
[numthreads(8,8,1)]
void Crisp(uint3 id:SV_DispatchThreadID){
 if(id.x>=W||id.y>=H)return;const int2 p=int2(id.xy);
 const float3 e=at(p),b=at(p+int2(0,-1)),d=at(p+int2(-1,0)),f=at(p+int2(1,0)),h=at(p+int2(0,1));
 const float3 lo=min(min(b,d),min(f,h)),hi=max(max(b,d),max(f,h));
 // the place this pixel had in the last picture
 const float2 uv=(float2(p)+.5)/float2(W,H);const float2 mv=motion[min(int2(uv*float2(MW,MH)),int2(MW,MH)-1)]/float2(MW,MH);
 const float2 was=uv+mv;const float2 step=mv*float2(W,H);const float now=lum(e);
 float3 calm=e;float rest=0,turn=0,off=0;
 if(steady>0&&!fresh&&all(was>0)&&all(was<1)){
  const float4 a=held0.SampleLevel(lin,was,0),r=raw0.SampleLevel(lin,was,0);
  const float change=now-r.x;
  // r.y: the last change that counted. A turn: this one goes the other way.
  const bool counts=abs(change)>.008;const bool turned=counts&&change*r.y<0;
  turn=counts?change:r.y*.9;
  rest=lerp(a.a,turned?1:0,turned?.16:.03);
  // what is held never leaves the range of the pixels round it by more than a little
  // One picture in eight lit windows drop out as a whole, neighbours and all. Up to three such pictures in a row are bridged; what stays
  // different for longer is a real change and gets through at once.
  off=abs(now-lum(a.rgb))>.03?min(r.z+1,16):max(r.z-2,0);
  const float3 q=(hi-lo)*.35+.02+(off<=3.5?.6*smoothstep(.10,.34,rest):0);const float3 back=clamp(a.rgb,min(lo,e)-q,max(hi,e)+q);
  const float slow=1-smoothstep(1.5,6,length(step));      // in fast movement the eye follows nothing, and a held pixel would smear
  const float hold=steady*smoothstep(.10,.34,rest)*lerp(.35,.93,slow);
  calm=lerp(e,back,hold);
 }
 held1[p]=float4(calm,rest);raw1[p]=float4(now,turn,off,0);
 if(much<=0){crisp[p]=float4(calm,1);return;}
 const float3 lo2=min(lo,calm),hi2=max(hi,calm);
 // how far the centre may go before one of the channels runs into black or white
 const float3 room=max(-min(lo,calm)/max(4*hi,1e-4),(1-max(hi,calm))/min(4*lo-4,-1e-4));
 const float span=max(max(hi.r-lo.r,hi.g-lo.g),hi.b-lo.b);
 // restless places are sharpened less: their neighbours would bring the unrest back
 const float w=max(-.1875,min(max(room.r,max(room.g,room.b)),0))*much*smoothstep(.008,.035,span)*(1-.8*steady*smoothstep(.10,.34,rest));
 const float3 o=(calm+w*(b+d+f+h))/(1+4*w);
 crisp[p]=float4(clamp(o,lo2-.02,hi2+.02),1);
}
