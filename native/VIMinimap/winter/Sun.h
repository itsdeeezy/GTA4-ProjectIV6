#pragma once
// The game's own sun shadows on everything we draw ourselves (FusionFix; Remix does this by itself). Our snow is painted into the finished
// picture, after the game has lit its world: without this the shadow of a house would end at the edge of the snow. The game keeps four shadow
// pictures side by side in one texture (10, 30, 85 and 256 m). At the draw that lights the world with them we look at what is bound there:
// the texture, its matrix, the four tiles, the softness and the light of the sun and of the sky. So the shade on the snow has the same place, the same depth and the same blue as on the road beside it.
// Shadow quality 0 (or no such draw in the last two frames) = nothing bound, no texture read. VIWinter.ini SunShadow = 0 switches it off.
// Three ways to keep such a picture are known, told apart by what is bound:
//   0  the game's own shaders (and FusionFix for RTX): R32F, height towards the sun, highest wins.
//   1  official FusionFix 5.1: R32F, .5 - .0005 * height, lowest wins; place shifted along the normal, more the further away.
//   2  FusionFix after 5.1 (not released yet): a depth texture (D24X8) with the same shift; the card compares by itself and gives back the lit share.
namespace Sun {
constexpr int R=40,Rn=18;                                 // pixel constants 40..57 and sampler 15: nobody else of ours has them
static IDirect3DTexture9* map=nullptr;static LONG at=-9;static float k[Rn][4]={};static bool bad=false;
static LONG colourAt=-9;
struct Kind{bool lights=false,hemisphere=false;float scale=0,mid=0;};      // scale, mid: FusionFix's c139, .0005 and .5
static std::map<IDirect3DPixelShader9*,Kind> kinds;static Kind now;static int way=0,taken=0;static P towards={-.34f,.46f,.82f};static float soft=0,sunAbove=0;static P bright,sky,keyDirection,lower;
static const char* const read=R"(
 sampler2D sunMap:register(s15);float4 sunEye:register(c40);float4 sunX:register(c41);float4 sunY:register(c42);float4 sunZ:register(c43);float4 sunCut:register(c44);float4 sunAxis:register(c45);
 // The light of this hour on snow: where the sun (or the moon) stands and how strong it is, its colour and how strong the sky is, the colour of the sky and how low the sun stands. 1 1 1 and 1 = the even white day of before.
 float4 snowSun:register(c55);float4 snowSunC:register(c56);float4 snowSkyC:register(c57);
 // Snow never burns out: what is brighter than a white sheet levels off and keeps its form.
 float3 snowTop(float3 c){float3 o=max(c-.90,0);return min(c,.90)+.15*(1-exp(-o/.15));}
 // Snow throws light on rather than back: towards a low sun it is brighter and glows.
 float snowOn(float3 v){float a=saturate(dot(v,snowSun.xyz)*.5+.5);a*=a;return 1+.45*a*a*snowSkyC.w;}
 // The same for snow whose light was worked out before, for a fixed sun: new light over old.
 float3 snowTurn(float3 n){float up=.5+.5*n.z;float3 a=lerp(float3(.330,.352,.392),float3(.448,.464,.492),up),s=float3(.555,.541,.515);
  return clamp((a*snowSunC.w*snowSkyC.rgb+s*snowSun.w*snowSunC.rgb*saturate((dot(n,snowSun.xyz)+.30)/1.30))/(a+s*saturate((dot(n,float3(-.446,.603,.661))+.30)/1.30)),.5,1.45);}
 float4 sunT[4]:register(c46);float4 sunOff:register(c50);float4 sunShade:register(c51);float4 sunGrid:register(c52);float4 sunFar:register(c53);float4 sunRead:register(c54);
 // p = place seen from the camera, n = out of the surface. xyz = what is left of the daylight here, w = 1 in the sun .. 0 in the shade
 float4 sunAt(float3 p,float3 n){
  float reach=length(p)*sunAxis.w;
  [branch]if(sunEye.w<.5||reach>=1)return 1;
  float deep=-dot(p,sunAxis.xyz);float4 m=float4(1,step(sunCut.xyz,deep));float3 q=p+n*(dot(m,sunOff)+dot(m,sunFar)*deep);                       // which of the four pictures: the game's own choice
  float2 u=float2(dot(q,sunX.xyz)+sunX.w,dot(q,sunY.xyz)+sunY.w)*float2(dot(m,sunT[0]),dot(m,sunT[1]))+float2(dot(m,sunT[2]),dot(m,sunT[3]));
  float z=dot(q,sunZ.xyz)+sunZ.w,s=z*sunRead.y+sunRead.z,tile=dot(m.yzw,.25);
  // Three by three looks, weighted by how much of the soft edge each covers: smooth without the grain of a turned pattern, which would crawl on white.
  float2 g=u*sunGrid.xy-1,b=floor(g),f=g-b;float3 X=clamp((b.x+float3(.5,1.5,2.5))*sunGrid.z,tile+sunCut.w,tile+.25-sunCut.w),Y=(b.y+float3(.5,1.5,2.5))*sunGrid.w,h=float3(1-f.x,1,f.x),v=float3(1-f.y,1,f.y);
  float3 a0=float3(tex2Dlod(sunMap,float4(X.x,Y.x,z,0)).r,tex2Dlod(sunMap,float4(X.y,Y.x,z,0)).r,tex2Dlod(sunMap,float4(X.z,Y.x,z,0)).r);
  float3 a1=float3(tex2Dlod(sunMap,float4(X.x,Y.y,z,0)).r,tex2Dlod(sunMap,float4(X.y,Y.y,z,0)).r,tex2Dlod(sunMap,float4(X.z,Y.y,z,0)).r);
  float3 a2=float3(tex2Dlod(sunMap,float4(X.x,Y.z,z,0)).r,tex2Dlod(sunMap,float4(X.y,Y.z,z,0)).r,tex2Dlod(sunMap,float4(X.z,Y.z,z,0)).r);
  float lit=(dot(saturate(a0*sunRead.x+s),h)*v.x+dot(saturate(a1*sunRead.x+s),h)+dot(saturate(a2*sunRead.x+s),h)*v.z)*.25;
  lit=saturate(lit+reach*reach*(sunRead.w-(3-2*sunRead.w)*lit));      // how the shade thins out with the distance: the game adds 1.5 r2, FusionFix goes over to full light
  return float4(lerp(sunShade.rgb,1,lit),lit);}
 float4 sunlit(float3 world,float3 n){return sunAt(world-sunEye.xyz,n);}
)";
static float moonlit(float o){return o+(1-o)*.85f*sat(f.night);}      // what of the light stays in a shadow by night
static float wanted(){
 if(T_shade<0){char s[16]="";GetPrivateProfileStringA("Winter","SunShadow","1",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());T_shade=std::max(0.f,std::min(1.f,float(atof(s))));Log("sun shadow on our snow: strength %.2f",T_shade);}
 return T_shade;
}
static const Kind& kind(IDirect3DPixelShader9* p){          // read once from the shader's own code: does it look into picture 15 with matrix c60, and has it FusionFix's scale in it
 auto it=kinds.find(p);if(it!=kinds.end())return it->second;if(kinds.size()>4000)kinds.clear();
 Kind q;UINT n=0;
 if(SUCCEEDED(p->GetFunction(nullptr,&n))&&n>8&&n<(1u<<20)){std::vector<DWORD> w(n/4+1);
  if(SUCCEEDED(p->GetFunction(w.data(),&n))){
   bool looks=false,matrix=false;unsigned ambient=0;const size_t end=n/4;auto type=[](DWORD t){return int((t>>28)&7)|int((t>>8)&0x18);};
   for(size_t i=1;i<end&&(w[i]&0xffff)!=0xffff;){
    const DWORD t=w[i];const UINT op=t&0xffff;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}
    const UINT len=(t>>24)&15;if(i+len>=end)break;
    if(op==31&&len>=2){if(type(w[i+2])==10&&(w[i+2]&0x7ff)==15)looks=true;}
    else if(op==81&&len>=5){float v[4];memcpy(v,&w[i+2],16);if((w[i+1]&0x7ff)==139&&v[0]>1e-5f&&v[0]<.01f&&v[1]>.1f&&v[1]<1){q.scale=v[0];q.mid=v[1];}}
    else for(UINT j=2;j<=len;j++)if((w[i+j]&0x80000000u)&&type(w[i+j])==2){
     const UINT reg=w[i+j]&0x7ff;
     if(reg==60)matrix=true;
     if(reg==17||reg==18||reg==37||reg==38)ambient|=reg==17?1u:reg==18?2u:reg==37?4u:8u;
    }
    i+=1+len;}
   q.lights=looks&&matrix;q.hemisphere=ambient==15;
  }}
 return kinds[p]=q;
}
// ---- what of ours is big enough to throw a shadow itself: drawn into the game's own pictures just before the game reads them, so it falls on the game's
// ground, cars and people as well as on our snow. Only solid things that stand still or move slowly; the small decorations stay without.
struct Tall{P at;float r;void (*draw)(IDirect3DDevice9*,int);int what,last;float back;};      // last = the furthest of the four pictures worth it, back = how far behind its own surface the shade starts (m)
static int (*tall)(Tall*,int)=nullptr;static IDirect3DVertexShader9* castV=nullptr;static IDirect3DPixelShader9* castP=nullptr;static IDirect3DSurface9* nothing=nullptr;static int nothingW=0;static bool castBad=false;static int cast_=0,castDraws=0;static double castMs=0;
static const char* const castText[2]={
 "float4 X:register(c0);float4 Y:register(c1);float4 Z:register(c2);float4 T:register(c3);float4 O:register(c4);struct o_{float4 p:POSITION;float2 u:TEXCOORD0;float z:TEXCOORD1;};"
 "o_ main(float3 p:POSITION,float2 u:TEXCOORD0){o_ o;float4 w=float4(T.x*p.x-T.y*p.y+O.x,T.y*p.x+T.x*p.y+O.y,T.z*p.z+O.z,1);o.z=dot(w,Z);o.p=float4(dot(w,X),dot(w,Y),T.w>.5?o.z:.5,1);o.u=u;return o;}",
 "sampler2D skin:register(s0);float4 k:register(c0);float4 main(float2 u:TEXCOORD0,float z:TEXCOORD1):COLOR0{clip(tex2D(skin,u).a-k.x);return z;}"};
static bool castProgram(IDirect3DDevice9* d){               // without a device: only compile (loading thread)
 if(castV&&castP)return true;if(castBad)return false;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;bool good=true;
 for(int i=0;i<2&&good;i++){ID3DBlob *b=nullptr,*e=nullptr;good=SUCCEEDED(cc(castText[i],strlen(castText[i]),"cast",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&b,&e))&&b;if(e)e->Release();
  if(good&&d)good=SUCCEEDED(i?d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&castP):d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&castV));if(b)b->Release();}
 if(!good){castBad=true;Log("sun shadow of the plaza: shader refused");}FreeLibrary(lib);return good;
}
static void cast(IDirect3DDevice9* d,const D3DSURFACE_DESC& s,const float* third){
 if(!tall||castBad||T_cast<.5f||bright.x+bright.y+bright.z<.03f||sunAbove<.05f)return;
 Tall t[4];const int n=tall(t,4);if(!n)return;
 // which of the four pictures sees which of them
 struct Tile{float x[4],y[4],metre;};Tile tile[4];int see[4]={},all=0;double wx=0,wy=0;for(int j=0;j<3;j++){wx+=double(k[1][j])*k[0][j];wy+=double(k[2][j])*k[0][j];}wx=k[1][3]-wx;wy=k[2][3]-wy;
 const float lx=sqrtf(k[1][0]*k[1][0]+k[1][1]*k[1][1]+k[1][2]*k[1][2]);float sx=0,sy=0,ox=0,oy=0;
 for(int i=0;i<4;i++){sx+=k[6][i];sy+=k[7][i];ox+=k[8][i];oy+=k[9][i];Tile& q=tile[i];if(!(fabsf(sx)>1e-7f))continue;q.metre=1/(fabsf(sx)*std::max(1e-6f,lx)*s.Width);
  for(int j=0;j<3;j++){q.x[j]=k[1][j]*sx*8;q.y[j]=k[2][j]*sy*-2;}q.x[3]=float((wx*sx+ox-.25*i)*8-1-1./s.Height);q.y[3]=float(1-2*(wy*sy+oy)+1./s.Height);
  for(int a=0;a<n;a++){const P c=t[a].at;const float u=q.x[0]*c.x+q.x[1]*c.y+q.x[2]*c.z+q.x[3],v=q.y[0]*c.x+q.y[1]*c.y+q.y[2]*c.z+q.y[3],r=t[a].r*2/(q.metre*s.Height);if(i<=t[a].last&&fabsf(u)<1+r&&fabsf(v)<1+r){see[i]|=1<<a;all++;}}}
 if(!all||!castProgram(d))return;const double t0=nowMs();
 if(way==2&&(!nothing||nothingW!=int(s.Width))){if(nothing)nothing->Release();nothing=nullptr;nothingW=int(s.Width);if(FAILED(Raw::of(d)->CreateRenderTarget(s.Width,s.Height,(D3DFORMAT)MAKEFOURCC('N','U','L','L'),D3DMULTISAMPLE_NONE,0,FALSE,&nothing,nullptr))||!nothing){castBad=true;nothing=nullptr;Log("sun shadow of the plaza: no empty target");return;}}
 IDirect3DSurface9 *rt[4]={},*ds=nullptr,*to=nullptr;if(FAILED(map->GetSurfaceLevel(0,&to))||!to)return;
 static const D3DRENDERSTATETYPE rs[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ZFUNC,D3DRS_ALPHABLENDENABLE,D3DRS_BLENDOP,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_CULLMODE,D3DRS_COLORWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_FILLMODE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE,D3DRS_DEPTHBIAS,D3DRS_SLOPESCALEDEPTHBIAS};
 const DWORD want[]={DWORD(way==2),DWORD(way==2),D3DCMP_LESSEQUAL,DWORD(way!=2),DWORD(way==1?D3DBLENDOP_MIN:D3DBLENDOP_MAX),D3DBLEND_ONE,D3DBLEND_ONE,0,0,D3DCULL_NONE,15,0,0,D3DFILL_SOLID,0,0,0,0};
 static const D3DSAMPLERSTATETYPE ss[]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE};static const DWORD sw[]={D3DTADDRESS_CLAMP,D3DTADDRESS_CLAMP,D3DTEXF_LINEAR,D3DTEXF_LINEAR,D3DTEXF_LINEAR,0};
 constexpr int Nr=sizeof rs/sizeof *rs,Ns=6;DWORD r0[Nr],s0[Ns];float vc[5][4],pc[4];D3DVIEWPORT9 vp0;IDirect3DVertexShader9* v0=nullptr;IDirect3DPixelShader9* p0=nullptr;IDirect3DVertexDeclaration9* e0=nullptr;IDirect3DVertexBuffer9* b0=nullptr;IDirect3DIndexBuffer9* i0=nullptr;IDirect3DBaseTexture9 *x0=nullptr,*x15=nullptr;UINT off=0,stride=0;
 for(int i=0;i<4;i++)d->GetRenderTarget(i,&rt[i]);d->GetDepthStencilSurface(&ds);d->GetViewport(&vp0);for(int i=0;i<Nr;i++)d->GetRenderState(rs[i],&r0[i]);for(int i=0;i<Ns;i++)d->GetSamplerState(0,ss[i],&s0[i]);d->GetVertexShaderConstantF(0,vc[0],5);d->GetPixelShaderConstantF(0,pc,1);
 d->GetVertexShader(&v0);d->GetPixelShader(&p0);d->GetVertexDeclaration(&e0);d->GetStreamSource(0,&b0,&off,&stride);d->GetIndices(&i0);d->GetTexture(0,&x0);d->GetTexture(15,&x15);
 d->SetTexture(15,nullptr);for(int i=1;i<4;i++)if(rt[i])d->SetRenderTarget(i,nullptr);
 if(way==2){d->SetDepthStencilSurface(nullptr);d->SetRenderTarget(0,nothing);d->SetDepthStencilSurface(to);}else{d->SetDepthStencilSurface(nullptr);d->SetRenderTarget(0,to);}
 for(int i=0;i<Nr;i++)if(r0[i]!=want[i])d->SetRenderState(rs[i],want[i]);for(int i=0;i<Ns;i++)if(s0[i]!=sw[i])d->SetSamplerState(0,ss[i],sw[i]);d->SetVertexShader(castV);d->SetPixelShader(castP);
 // height as the picture keeps it, a little lower than the thing is
 double high[4];const double a=way==1?-now.scale:way==2?-1:1;{const float* from=way==2?third:k[3];double w=0;for(int j=0;j<3;j++){high[j]=(way==2?double(third[j]):double(k[3][j]))*a;w+=double(k[3][j])*k[0][j];}high[3]=way==2?1-double(third[3]):(double(k[3][3])-w)*a+(way==1?now.mid:0);(void)from;}
 const double unit=sqrt(high[0]*high[0]+high[1]*high[1]+high[2]*high[2])*(way?1:-1);castDraws=0;
 for(int i=0;i<4;i++)if(see[i]){D3DVIEWPORT9 v={DWORD(i*s.Height),0,s.Height,s.Height,0,1};d->SetViewport(&v);d->SetVertexShaderConstantF(0,tile[i].x,1);d->SetVertexShaderConstantF(1,tile[i].y,1);
  for(int q=0;q<n;q++)if(see[i]>>q&1){const float z[4]={float(high[0]),float(high[1]),float(high[2]),float(high[3]+unit*(t[q].back+tile[i].metre))};d->SetVertexShaderConstantF(2,z,1);t[q].draw(d,t[q].what);}}
 d->SetRenderTarget(0,rt[0]);for(int i=1;i<4;i++)if(rt[i])d->SetRenderTarget(i,rt[i]);d->SetDepthStencilSurface(ds);d->SetViewport(&vp0);for(int i=0;i<Nr;i++)if(r0[i]!=want[i])d->SetRenderState(rs[i],r0[i]);for(int i=0;i<Ns;i++)if(s0[i]!=sw[i])d->SetSamplerState(0,ss[i],s0[i]);
 d->SetVertexShaderConstantF(0,vc[0],5);d->SetPixelShaderConstantF(0,pc,1);d->SetVertexShader(v0);d->SetPixelShader(p0);d->SetVertexDeclaration(e0);d->SetStreamSource(0,b0,off,stride);d->SetIndices(i0);d->SetTexture(0,x0);d->SetTexture(15,x15);
 for(int i=0;i<4;i++)if(rt[i])rt[i]->Release();for(IUnknown* u:{(IUnknown*)ds,(IUnknown*)to,(IUnknown*)v0,(IUnknown*)p0,(IUnknown*)e0,(IUnknown*)b0,(IUnknown*)i0,(IUnknown*)x0,(IUnknown*)x15})if(u)u->Release();
 castMs+=nowMs()-t0;cast_++;static DWORD told=0;if(GetTickCount()-told>20000){told=GetTickCount();Log("sun shadow of the plaza: %d things in the pictures %d%d%d%d, %d draws, %.3f ms a frame",n,see[0],see[1],see[2],see[3],castDraws,castMs/cast_);castMs=0;cast_=0;}
}
// The render thread, before each full-screen draw of the game. One of them a frame lights the world with the sun.
static void colours(const float* L,const float* S,const float* A,const float* B){
 const P n={-L[0],-L[1],-L[2]};
 if(!(fabsf(n.dot(n)-1)<.03f&&S[3]>=0&&S[3]<500))return;
 for(int j=0;j<3;j++)if(!(A[j]>=0&&A[j]<500&&S[j]>=0&&S[j]<500))return;
 bright={S[0]*S[3],S[1]*S[3],S[2]*S[3]};sky={A[0],A[1],A[2]};lower={B[0],B[1],B[2]};
 keyDirection=n.unit();colourAt=g_presents;
}
// Under a closed snow sky the sun throws hardly a shadow: its light comes from the whole sky. For this one draw a share of the sun goes over to the light from above, so that open
// ground stays exactly as light as it was, and the edge gets wider; the game's shader and our snow (which reads the same numbers right after) agree. back() puts everything back
// before the next draw. VIWinter.ini SunCloud = 1 / 0, winter_tune sunw= (what is left of the sun, 1 = as before; beside open snow of 205 the shadow lies at 190 with .35, 121 with 1: Snow1550, about 160 with .73), suns= (width of the edge in texels of the shadow picture).
static float cloud=0;static bool softened=false,fix=false;static float was18[4],was37[4],was218[4];
static void soften(IDirect3DDevice9* d,const Kind& q){
 if(softened||T_suncloud<.5f||cloud<.02f)return;float L[2][4],A[4];if(FAILED(d->GetPixelShaderConstantF(17,L[0],2))||FAILED(d->GetPixelShaderConstantF(37,A,1)))return;
 const float len=L[0][0]*L[0][0]+L[0][1]*L[0][1]+L[0][2]*L[0][2];if(!(fabsf(len-1)<.03f)||!(L[1][3]>=0&&L[1][3]<500))return;
 float ff[3][4]={};fix=q.lights&&q.scale>0&&SUCCEEDED(d->GetPixelShaderConstantF(218,ff[0],3));
 const float left=1+(T_sunw-1)*cloud,facing=fix&&ff[2][2]>.2f?sat(-L[0][2]*ff[2][2]+ff[2][3]):sat((-L[0][2]-.25f)*1.3333f);
 memcpy(was18,L[1],16);memcpy(was37,A,16);for(int i=0;i<3;i++)A[i]+=std::max(0.f,L[1][i])*L[1][3]*(1-left)*facing;L[1][3]*=left;
 d->SetPixelShaderConstantF(18,L[1],1);d->SetPixelShaderConstantF(37,A,1);
 if(fix){memcpy(was218,ff[0],16);if(fabsf(ff[0][2])<.5f){const float wide=std::max(fabsf(ff[0][0]),T_suns);ff[0][0]=fabsf(ff[0][0])+(wide-fabsf(ff[0][0]))*cloud;ff[0][1]=fabsf(ff[0][1])+(std::max(fabsf(ff[0][1]),1.7f+2.1f*wide)-fabsf(ff[0][1]))*cloud;d->SetPixelShaderConstantF(218,ff[0],1);}}      // a wider look needs more distance from its own surface
 softened=true;
}
static void back(IDirect3DDevice9* d){if(!softened)return;softened=false;d->SetPixelShaderConstantF(18,was18,1);d->SetPixelShaderConstantF(37,was37,1);if(fix)d->SetPixelShaderConstantF(218,was218,1);}
static void look(IDirect3DDevice9* d){
 if(at==g_presents||bad||sampled!=g_presents||!stamp||dead||T_off>.5f||wanted()<.01f)return;
 IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return;const Kind& q=kind(p);p->Release();
 if(q.lights||q.hemisphere)soften(d,q);
 // Quality zero omits the cascades. Still take the light from the deferred
 // draw when it uses both ambient registers and a validated unit direction.
 if(!q.lights){
  if(q.hemisphere&&colourAt!=g_presents){
   float v[22][4];if(SUCCEEDED(d->GetPixelShaderConstantF(17,v[0],22)))colours(v[0],v[1],v[20],v[21]);
  }
  return;
 }
 IDirect3DBaseTexture9* b=nullptr;if(FAILED(d->GetTexture(15,&b))||!b)return;
 D3DSURFACE_DESC s={};IDirect3DTexture9* t=b->GetType()==D3DRTYPE_TEXTURE?static_cast<IDirect3DTexture9*>(b):nullptr;if(t)t->GetLevelDesc(0,&s);
 const bool deep=s.Format==D3DFMT_D24X8||s.Format==D3DFMT_D24S8||s.Format==D3DFMT_D16;if(!t||(s.Format!=D3DFMT_R32F&&!deep)||s.Width!=s.Height*4||s.Height<64){static int said=0;if(said++<3)Log("sun shadow on our snow: the shadow picture is %ux%u format %d: not one we can read",s.Width,s.Height,int(s.Format));b->Release();return;}
 float c[52][4],ff[6][4]={};if(FAILED(d->GetPixelShaderConstantF(12,c[0],52))){b->Release();return;}if(q.scale>0)d->GetPixelShaderConstantF(218,ff[0],6);
 auto r=[&](int i)->const float*{return c[i-12];};const float* e=r(15),*ax=r(14);
 const float range=r(53)[3],len=ax[0]*ax[0]+ax[1]*ax[1]+ax[2]*ax[2];if(!(fabsf(len-1)<.02f)||!(range>20)||!(range<5000)){b->Release();return;}
 if(map)map->Release();map=t;at=g_presents;now=q;taken++;way=deep?2:q.scale>0?1:0;
 k[0][0]=e[0];k[0][1]=e[1];k[0][2]=e[2];k[0][3]=1;
 const int column[3]={0,1,way==2?2:3};                    // the game takes height towards the sun from the fourth column, the depth texture has it in the third
 for(int i=0;i<3;i++){double w=r(63)[column[i]];for(int j=0;j<3;j++){k[1+i][j]=r(60+j)[column[i]];w+=double(e[j])*k[1+i][j];}k[1+i][3]=float(w);}
 float third[4]={};if(way==2){for(int j=0;j<3;j++)third[j]=r(60+j)[2];third[3]=r(63)[2];for(int j=0;j<3;j++)k[3][j]=-k[3][j];k[3][3]=1-k[3][3];}
 const double along=double(ax[0])*e[0]+double(ax[1])*e[1]+double(ax[2])*e[2];for(int i=0;i<3;i++)k[4][i]=float(r(54)[i]+along);k[4][3]=.5f/s.Width;
 k[5][0]=ax[0];k[5][1]=ax[1];k[5][2]=ax[2];k[5][3]=1/range;
 static const int tiles[4]={57,58,59,56};for(int i=0;i<4;i++)memcpy(k[6+i],r(tiles[i]),16);
 // how far the place is moved out of the surface before it is looked up: 5 cm, or with FusionFix's shaders so many texels, more the further away
 for(int i=0;i<4;i++)k[10][i]=k[13][i]=0;k[10][0]=.05f;const float grain=r(53)[2]>1e-5f&&r(53)[2]<.02f?r(53)[2]:1.f/s.Height,wide=ff[5][1]>.2f&&ff[5][1]<8?ff[5][1]:1;
 if(q.scale>0){float end[5];for(int i=0;i<4;i++)end[i]=i<3?range-r(54)[3]+r(54)[i]:range;end[4]=end[3];const float unit=std::min(40.f,fabsf(ff[0][1]))*grain*wide;float a0=0,b0=0;
  for(int i=0;i<4;i++){const float from=i?end[i-1]:0,b=(end[i+1]-end[i])/std::max(.1f,end[i]-from)*unit,a=end[i]*unit-b*from;k[10][i]=a-a0;k[13][i]=b-b0;a0=a;b0=b;}}
 // With the game's own shaders 5 cm for all four pictures is too little in the last one: a texel is 12 cm wide there and we look three by three, so roofs and
 // streets beyond 85 m threw a shadow on themselves, in stripes and blocks that ran when the camera moved. As far out as the looks reach, by how low the sun is.
 if(!(q.scale>0)){const float lx=sqrtf(k[1][0]*k[1][0]+k[1][1]*k[1][1]+k[1][2]*k[1][2]),low=std::max(.4f,sqrtf(std::max(0.f,1-r(17)[2]*r(17)[2])));float sx=0,a0=0;
  const float reach_=2*std::max(1.f,std::min(2.5f,r(53)[1]*s.Height*(2/3.f)));for(int i=0;i<4;i++){sx+=k[6][i];const float a=fabsf(sx)*lx>1e-9f?std::max(.05f,std::min(.6f,reach_*low/(fabsf(sx)*lx*s.Width))):.05f;k[10][i]=a-a0;a0=a;}}
 constexpr float sharp=200;                              // the edge between lit and not is 5 mm of height wide
 {const float v[3][3]={{-sharp,sharp,1},{q.scale>0?sharp/q.scale:0,sharp,q.scale>0?1-q.mid/q.scale*sharp:0},{1,0,0}};for(int i=0;i<3;i++)k[14][i]=v[way][i];k[14][3]=way?1.f:1.5f;}
 soft=(q.scale>0?std::max(.5f,std::min(6.f,fabsf(ff[0][0])))*grain:r(53)[1])*s.Height;const float step=std::max(1.f,std::min(4.f,soft*(2/3.f)));k[12][0]=s.Width/step;k[12][1]=s.Height/step;k[12][2]=step/s.Width;k[12][3]=step/s.Height;
 // the share of the sun in the light that falls on open ground, colour by colour, as the game's own shader adds it up
 const float *L=r(17),*S=r(18),*A=r(37);towards={-L[0],-L[1],-L[2]};sunAbove=-L[2];const float facing=q.scale>0&&ff[2][2]>.2f?sat(-L[2]*ff[2][2]+ff[2][3]):sat((-L[2]-.25f)*1.3333f);float* o=k[11];
 for(int i=0;i<3;i++){const float a=std::max(0.f,A[i]),g=std::max(0.f,S[i]*S[3])*facing;o[i]=1-T_shade*(1-(a+g>1e-5f?a/(a+g):1));o[i]=std::max(.08f,o[i]);
  // By night this is the moon, 8.4 bright against a sky of 2.3: a quarter of the light was left in its shadow, on the glow of the city too, which has no shadow. So the yellow lamp alone lit the snow there:
  // brown mud with a hard edge to white snow (Snow1550 s61 s62). More than half of what the shadow takes away stays.
  o[i]=moonlit(o[i]);}o[3]=0;
 {const float e=.72f*sat(f.night),l=o[0]*.3f+o[1]*.59f+o[2]*.11f;static const float cool[3]={.97f,1,1.05f};for(int i=0;i<3;i++)o[i]+=(l*cool[i]-o[i])*e;}      // the shadow of the moon and of the lamps on snow was ink blue: nearly grey, a little cool
 {const float e=.72f*Daylight::dusk(),l=o[0]*.3f+o[1]*.59f+o[2]*.11f;const float cool[3]={.965f,1,1.055f};if(e>0)for(int i=0;i<3;i++)o[i]+=(l*cool[i]-o[i])*e;}      // the low sun of the file is yellow, its sky cyan: the shade came out violet. Under snow clouds it is grey, a little cool
 colours(L,S,A,r(38));
 static DWORD told=0;static int first=0;if(first<2||GetTickCount()-told>20000){first++;told=GetTickCount();
  static const char* const how[3]={"height","height, FusionFix 5.1","depth texture"};
  Log("sun shadow on our snow: picture %ux%u kept as %s, soft %.2f texels, steps %.2f, moved out %.3f m near .. %.3f m at the end, reach %.0f m, sun %.2f high %.3f %.3f %.3f, sky %.3f %.3f %.3f, shade %.2f %.2f %.2f, c53 %.5f %.5f %.5f, FusionFix %.2f %.2f %.0f / %.2f",s.Width,s.Height,how[way],soft,step,k[10][0],k[10][0]+k[10][1]+k[10][2]+k[10][3]+(k[13][0]+k[13][1]+k[13][2]+k[13][3])*range,range,sunAbove,bright.x,bright.y,bright.z,sky.x,sky.y,sky.z,o[0],o[1],o[2],r(53)[0],r(53)[1],r(53)[2],ff[0][0],ff[0][1],ff[0][2],ff[5][1]);}
 cast(d,s,third);
}
// The sun and the sky of the game, made into numbers for snow. Open ground keeps its brightness (the game's exposure is set for it), what changes is where the light comes from, how much of it is sun,
// and both colours: long blue shade and warm crests in the evening, soft and even under a closed sky. VIWinter.ini SnowLight = 0: as before.
static float T_snowlight=-1;
static void snowLight(){
 static P way_={-.446f,.603f,.661f},hueS={1,1,1},hueA={1,1,1};static float ka=1,kk=1,low=0;static bool first=true;
 if(T_snowlight<0){char s[16]="";GetPrivateProfileStringA("Winter","SnowLight","1",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());T_snowlight=std::max(0.f,std::min(1.f,float(atof(s))));}
 P d={-.446f,.603f,.661f},s={1,1,1},a={1,1,1};float wa=1,wk=1,wl=0;auto lum=[](P p){return p.x*.3f+p.y*.59f+p.z*.11f;};
 const float g=lum(bright),b=lum(sky);
 if(T_snowlight>.01f&&colourAt>0&&g_presents-colourAt<200&&keyDirection.z>.03f&&g+b>.01f){
  d=keyDirection;d.z=std::max(d.z,.14f);d=d.unit();const float wrap=(d.z+.30f)/1.30f,share=std::max(.10f,std::min(.80f,g*wrap/(g*wrap+b+1e-5f))),flat=.866f;
  wa=std::max(.45f,(1-share)*flat/.470f);wk=std::min(1.95f,share*flat/(.541f*wrap));wl=(1-std::min(1.f,keyDirection.z*1.25f))*share;
  auto hue=[&](P c,float l,float much){P o={1,1,1};if(l>1e-4f){o={c.x/l,c.y/l,c.z/l};o.x=1+(std::max(.55f,std::min(1.55f,o.x))-1)*much;o.y=1+(std::max(.55f,std::min(1.55f,o.y))-1)*much;o.z=1+(std::max(.55f,std::min(1.55f,o.z))-1)*much;}return o;};
  // By day the game's sun is a strong yellow (blue .66 of its brightness) for stone and brick: on white it was butter. Only near the horizon the sun is warm on snow; the shade belongs to the blue sky.
  const float warm=.22f+.63f*std::max(0.f,std::min(1.f,(.55f-keyDirection.z)/.40f));s=hue(bright,g,warm);a=hue(sky,b,.60f);
  a.x=std::min(a.x,.965f);a.y=std::min(a.y,1.f);a.z=std::max(a.z,1.07f);
  const float t=T_snowlight;wa=1+(wa-1)*t;wk=1+(wk-1)*t;wl*=t;const P one={1,1,1};s=one+(s-one)*t;a=one+(a-one)*t;
 }
 const float q=first||d.dot(way_)<.5f?1.f:.04f;first=false;way_=(way_+(d-way_)*q).unit();hueS=hueS+(s-hueS)*q;hueA=hueA+(a-hueA)*q;ka+=(wa-ka)*q;kk+=(wk-kk)*q;low+=(wl-low)*q;
 const float v[3][4]={{way_.x,way_.y,way_.z,kk},{hueS.x,hueS.y,hueS.z,ka},{hueA.x,hueA.y,hueA.z,low}};memcpy(k[15],v,sizeof v);
 static DWORD told=0;if(GetTickCount()-told>20000){told=GetTickCount();Log("light on the snow: sun %.2f %.2f %.2f x %.2f colour %.2f %.2f %.2f, sky x %.2f colour %.2f %.2f %.2f, low %.2f",v[0][0],v[0][1],v[0][2],kk,hueS.x,hueS.y,hueS.z,ka,hueA.x,hueA.y,hueA.z,low);}
}
// once, before anything of ours is drawn in this frame
static void bind(IDirect3DDevice9* d){
 const bool on=map&&!bad&&T_shade>.01f&&g_presents-at<=2;k[0][3]=on?1.f:0.f;k[11][3]=(T_wsnow-1)*Daylight::white*(1-Daylight::dusk());      // sunShade.w: how much lighter snow is by day (ground, ice, roofs, cars)
 snowLight();d->SetPixelShaderConstantF(R,k[0],Rn);if(!on){if(map&&g_presents-at>600){map->Release();map=nullptr;}return;}
 d->SetTexture(15,map);for(auto s:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(15,s,D3DTADDRESS_CLAMP);for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})d->SetSamplerState(15,s,way==2?D3DTEXF_LINEAR:D3DTEXF_POINT);      // a depth texture answers with the lit share of four texels
 d->SetSamplerState(15,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(15,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(15,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(15,D3DSAMP_MAXMIPLEVEL,0);
}
static void lose(){if(map)map->Release();map=nullptr;at=colourAt=-9;kinds.clear();if(castV)castV->Release();if(castP)castP->Release();if(nothing)nothing->Release();castV=nullptr;castP=nullptr;nothing=nullptr;castBad=false;}      // before a device reset: the game makes picture and shaders anew
}
