// Inside Smooth. Reuse the uploaded instance rows before copying the lit scene for the edge filter.
namespace HedgeNight {
static IDirect3DVertexShader9* vs=nullptr;
static IDirect3DPixelShader9* ps=nullptr;
static bool program(IDirect3DDevice9* d){
 static bool tried=false;if(tried)return vs&&ps;tried=true;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");if(!lib)return false;
 auto cc=Brew::with(lib);
 const char* src[2]={R"(
 row_major float4x4 VP:register(c0);
 struct O{float4 h:POSITION;float2 uv:TEXCOORD0;float4 world:TEXCOORD1;};
 O main(float3 p:POSITION,float2 uv:TEXCOORD0,float4 x:TEXCOORD1,float4 y:TEXCOORD2,float4 z:TEXCOORD3){
  O o;float4 q=float4(p,1);float3 w=float3(dot(q,x),dot(q,y),dot(q,z));
  o.h=mul(float4(w,1),VP);o.uv=uv;o.world=float4(w,o.h.w);return o;})",R"(
 sampler2D leaf:register(s0),depthMap:register(s5);
 float4 screen:register(c0),lampGain:register(c5);
 float4 main(float2 pixel:VPOS,float2 uv:TEXCOORD0,float4 w:TEXCOORD1):COLOR0{
  float4 t=tex2D(leaf,uv);
  float z=tex2Dlod(depthMap,float4((pixel+.5)*screen.xy,0,0)).r;
  // Require the card itself in the finished depth, including holes and foreground occluders.
  clip(.002+.00045*w.w-abs(z-w.w));
  clip(t.a-.5);
  // hedgesnow.py pads are bright and cool. Reject green leaves even at a mixed mip.
  float white=min(t.r,min(t.g,t.b));
  float mask=smoothstep(.24,.46,white)*smoothstep(-.12,-.05,t.b-max(t.r,t.g));      // from .48 the rims of the pads kept the lamp light of the game: bright outlines at dusk (Snow1715)
  clip(mask-.01);
  // The painted relief faces up, irrespective of the upright support card.
  float gain=lampGain.x*exp2(-max(0,w.z-lampGain.y-5)*.16);
  float4 l=snowLamp(w.xyz,float3(0,0,1),gain,screen.z);
  float3 light=lerp(float3(.575,.600,.640),snowNight(1,.82)+l.rgb*l.w*.86,screen.z);      // at dusk the tone of the snow on the rail beside it (People, Coat: the same curve)
  return float4(light*(.88*dot(t.rgb,float3(.3,.59,.11))),mask*screen.w);})"};
 for(int i=0;cc&&i<2;i++){
  const std::string all=i?std::string(Lamps::read)+src[i]:std::string(src[i]);
  ID3DBlob *b=nullptr,*e=nullptr;
  if(FAILED(cc(all.c_str(),all.size(),"hedgenight",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&b,&e)))
   Log("hedgenight shader %d: %s",i,e?(const char*)e->GetBufferPointer():"?");
  if(e)e->Release();if(!b)continue;
  if(i)d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps);
  else d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vs);
  b->Release();
 }
 FreeLibrary(lib);return vs&&ps;
}
// rc_hedgeixr_01_dc9 origins from the placement index used by rink/hedgebulbs.py.
// Seven per side. The east ends have different offsets.
static bool rink(const Group& g){
 if(!g.leaf||g.part||g.nv!=456||g.pc!=384||g.stride!=36||!g.tex||g.at.empty()||g.at.size()>14*12)return false;
 for(size_t j=0;j<g.at.size();j+=12){
  const float x=g.at[j+3],y=g.at[j+7],z=g.at[j+11];
  if(fabsf(z-14.24162f)>.03f)return false;
  bool match=false;
  if(fabsf(y-458.65759f)<.03f||fabsf(y-488.25293f)<.03f)
   for(float a:{-142.59065f,-135.88087f,-129.49995f,-123.40471f,-117.30946f,-111.21422f})
    if(fabsf(x-a)<.03f)match=true;
  if(!match&&!(fabsf(x+105.11148f)<.03f&&fabsf(y-458.65759f)<.03f)
           &&!(fabsf(x+104.73312f)<.03f&&fabsf(y-488.21924f)<.03f))return false;
 }
 return true;
}
// Before the decorations: the glow of the bulbs is added over the hedge, never the other way round (Snow1715: grey patches in the lit bulbs).
static void draw(IDirect3DDevice9* d,IDirect3DTexture9* distance,float night,UINT wide,UINT high){
 UINT offset=0;
 for(int i=0;i<used;i++){
  const Group& g=groups[i];
  if(!rink(g)){offset+=UINT(g.at.size()*4);continue;}
  if(!program(d))return;
  const float screen[]={1.f/wide,1.f/high,Snow::smooth(night),std::min(1.f,night*8)};      // the light of the lamps goes out of the pads early, their tone follows the hour
  d->SetVertexDeclaration(decl);d->SetVertexShader(vs);d->SetVertexShaderConstantF(0,vp,4);
  d->SetPixelShader(ps);d->SetPixelShaderConstantF(0,screen,1);Lamps::snow(d);
  d->SetTexture(0,g.tex);d->SetTexture(5,distance);
  d->SetSamplerState(5,D3DSAMP_MINFILTER,1);d->SetSamplerState(5,D3DSAMP_MAGFILTER,1);d->SetSamplerState(5,D3DSAMP_MIPFILTER,0);
  for(auto s:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(0,s,D3DTADDRESS_WRAP);
  d->SetSamplerState(0,D3DSAMP_MINFILTER,g.min_);d->SetSamplerState(0,D3DSAMP_MAXANISOTROPY,g.many);
  d->SetSamplerState(0,D3DSAMP_MAGFILTER,2);d->SetSamplerState(0,D3DSAMP_MIPFILTER,2);
  DWORD bias;memcpy(&bias,&g.bias,4);d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,bias);
  auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};
  const float nearer=-.00002f;rs(D3DRS_ZENABLE,TRUE);rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);rs(D3DRS_DEPTHBIAS,*(const DWORD*)&nearer);      // our own snow in front of it hides it
  rs(D3DRS_ZWRITEENABLE,FALSE);rs(D3DRS_CULLMODE,D3DCULL_NONE);
  rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_COLORWRITEENABLE,7);
  rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
  d->SetStreamSource(0,g.vb,g.off,g.stride);d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|UINT(g.at.size()/12));
  d->SetStreamSource(1,inst,offset,48);d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);
  d->SetIndices(g.ib);DIP_og(d,D3DPT_TRIANGLELIST,g.base,g.mi,g.nv,g.si,g.pc);
  rs(D3DRS_COLORWRITEENABLE,15);rs(D3DRS_DEPTHBIAS,0);d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(0,D3DSAMP_MAXANISOTROPY,1);
  d->SetStreamSourceFreq(0,1);d->SetStreamSourceFreq(1,1);d->SetStreamSource(1,nullptr,0,0);
  return;
 }
}
}
