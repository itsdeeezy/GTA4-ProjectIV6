// The light of living skin and wet eyes in the game (FusionFix and the bare renderer; Remix has its own: NpcRtx.h). NpcLit.h does the work, this file finds its place in the picture.
// Place: the game lights its world in one full-screen draw, then adds its lamps one by one, then goes on to glass, glow and grading. see() keeps what the first draw had in its hands,
// next() looks at every draw after it: a lamp is written down, the first draw that is no lamp waits until the nearest heads (NpcLive::litHeads) have got our light.
// Later is too late: after the grading the picture divided by the colour is no light any more. Everything the game had set is put back.
// Off: BetterHeads=0 (then there are no heads), winter_tune.txt npclit 0. Any failure = litBlack goes back to nothing and the heads keep the game's light, as before.
namespace NpcLitShow {
// Shadow quality 0 (Deezy's own setting): the game lights the world without shadow pictures, then so do we. A picture that is missing for once costs that frame, never the light for good:
// after 120 frames in a row the heads get the game's light and gloss back for 600 frames, then it is tried again.
static bool bad=false;      // switch: T_npclit in Winter.h (word npclit); g_litWant (VIMinimap.cpp): the light is done, the lamps are being added
static LONG at=-9,ran=-9;static NpcLit::Kit kit;static IDirect3DTexture9 *shot=nullptr,*dist=nullptr;static IDirect3DSurface9 *shotS=nullptr,*distS=nullptr;static D3DFORMAT shotF=D3DFMT_UNKNOWN;
static IDirect3DPixelShader9* farP=nullptr;static IDirect3DVertexShader9* farV=nullptr;static int W=0,H=0;
static IDirect3DTexture9 *colour=nullptr,*normal=nullptr,*deep=nullptr;static IDirect3DSurface9* scene=nullptr;static float sunC[2][4]={},skyC[2][4]={};static bool logs=false;
struct Lamp{float p[4],c[4],d[4],k;};static Lamp lamp[NpcLit::LAMPS];static int lamps=0,seen=0;static long frames=0,heads=0,missed=0;static double spent=0;static bool bare=false;static long row=0;static LONG again=0;
static void let(){for(auto t:{&colour,&normal,&deep}){if(*t)(*t)->Release();*t=nullptr;}if(scene)scene->Release();scene=nullptr;g_litWant=false;}
static bool wants(){return T_npclit>.5f&&!bad&&!dead&&NpcLive::litBlack!=nullptr;}
static bool skins(){return NpcLive::litAt==g_presents&&!NpcLive::litHeads.empty();}static bool somebody(){return skins()||HeadShow::any();}
// is this the shader of one lamp: place c66, way c72, reach c73, cone c74 c75, colour c76, and the pictures of colour and normal
// The game has four kinds of lamp, and each keeps its numbers at another place (names from deferred_lighting.fxc, the same in FusionFix's): plain from c66, with a pattern from c72, with shadow from c78,
// with both from c79. Read at c66 all alike, the shadow numbers of a headlight became a cyan lamp over every head (Snow1214 to Snow1217). 0 = no lamp, 1 .. 4 = these, 5 = draws that only darken or fill, let through
static int isLamp(IDirect3DPixelShader9* p){
 static std::unordered_map<IDirect3DPixelShader9*,int> known;int top=0;bool log2_=false;auto it=known.find(p);if(it!=known.end())return it->second;if(known.size()>4000)known.clear();unsigned c=0,s=0;UINT n=0;
 if(SUCCEEDED(p->GetFunction(nullptr,&n))&&n>8&&n<(1u<<20)){std::vector<DWORD> w(n/4+1);if(SUCCEEDED(p->GetFunction(w.data(),&n))){const size_t end=n/4;auto type=[](DWORD t){return int((t>>28)&7)|int((t>>8)&0x18);};
  for(size_t i=1;i<end&&(w[i]&0xffff)!=0xffff;){const DWORD t=w[i];const UINT op=t&0xffff;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15;if(i+len>=end)break;
   if(op==31&&len>=2){if(type(w[i+2])==10&&(w[i+2]&0x7ff)<15)s|=1u<<(w[i+2]&0x7ff);}
   else if(op!=81)for(UINT j=op==41||op==45?1:2;j<=len;j++)if((w[i+j]&0x80000000u)&&type(w[i+j])==2){const UINT r=w[i+j]&0x7ff;if(r==209)log2_=true;if(r>=66&&r<=90)top=std::max(top,int(r));if(r==66)c|=1;else if(r>=72&&r<=76)c|=2u<<(r-72);}
   i+=1+len;}}}
 if(log2_)top++;if(c==63&&(s&7)==7)return known[p]=top==80?2:top==85?3:top==87?4:top==78?1:5;return known[p]=(s&3)==3&&(c&3)==3&&n<4000?5:0;
}
// shaders, the picture of our light at half size, the pores, the black gloss. Once; from then on NpcLive.h hands over the heads
static void ready(IDirect3DDevice9* d){
 if(T_npclit<.5f){if(NpcLive::litBlack)NpcLive::litBlack=nullptr;return;}
 if(bad||NpcLive::litBlack||g_bbW<64||g_bbH<64)return;if(kit.black&&kit.half&&kit.gather&&kit.paint){if(g_presents>=again)NpcLive::litBlack=kit.black;return;}bad=true;      // switched off and on again, or after a pause: everything is still there
 auto r=Raw::of(d);HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return;std::string why;
 auto code=[&](const std::string& t,bool pixel)->ID3DBlob*{ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(t.c_str(),t.size(),"npclit",nullptr,nullptr,"main",pixel?"ps_3_0":"vs_3_0",0,0,&b,&e))){why=e?(const char*)e->GetBufferPointer():"?";b=nullptr;}if(e)e->Release();return b;};
 auto V=[&](const std::string& t,IDirect3DVertexShader9*& o){auto b=code(t,false);if(b){r->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&o);b->Release();}return o!=nullptr;};
 auto P=[&](const std::string& t,IDirect3DPixelShader9*& o){auto b=code(t,true);if(b){r->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&o);b->Release();}return o!=nullptr;};
 bool ok=V(NpcLit::vsText,kit.vs)&&P(std::string(Sun::read)+NpcLit::shared()+NpcLit::gatherText,kit.gather)&&P(NpcLit::shared()+NpcLit::paintText,kit.paint)
  &&V("float4 at:register(c0);struct O{float4 p:POSITION;float2 u:TEXCOORD0;};O main(float4 p:POSITION){O o;o.p=p;o.u=float2(p.x*.5+.5,.5-p.y*.5)+at.xy;return o;}",farV)
  &&P("sampler2D z:register(s0);float4 lens:register(c0);float4 lg:register(c1);float4 main(float2 u:TEXCOORD0):COLOR0{float q=tex2D(z,u).r;return lg.z>.5?lg.x*exp2(q*lg.y):1/max((q-lens.x)/lens.y,1e-7);}",farP);
 if(ok)ok=SUCCEEDED(r->CreateVertexBuffer(4,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&kit.free,nullptr));if(ok){void* q=nullptr;if(SUCCEEDED(kit.free->Lock(0,0,&q,0))){memset(q,255,4);kit.free->Unlock();}else ok=false;}
 if(ok)HeadShow::ready(r,cc);
 FreeLibrary(lib);W=int(g_bbW);H=int(g_bbH);kit.w=W/2;kit.h=H/2;
 ok=ok&&SUCCEEDED(r->CreateVertexDeclaration(NpcLit::elements,&kit.decl))&&SUCCEEDED(r->CreateTexture(kit.w,kit.h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A16B16G16R16F,D3DPOOL_DEFAULT,&kit.half,nullptr))&&SUCCEEDED(kit.half->GetSurfaceLevel(0,&kit.to))
  &&SUCCEEDED(r->CreateTexture(W,H,1,D3DUSAGE_RENDERTARGET,D3DFMT_R32F,D3DPOOL_DEFAULT,&dist,nullptr))&&SUCCEEDED(dist->GetSurfaceLevel(0,&distS));
 // a small picture with all its steps, filled here
 auto fill=[&](int n,const std::vector<BYTE>& top,IDirect3DTexture9*& o){std::vector<BYTE> a=top;int levels=1;while(n>>levels)levels++;IDirect3DTexture9* from=nullptr;if(FAILED(r->CreateTexture(n,n,levels,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&from,nullptr)))return false;
  for(int l=0,q=n;l<levels;l++,q=std::max(1,q/2)){D3DLOCKED_RECT k={};if(FAILED(from->LockRect(l,&k,nullptr,0))){from->Release();return false;}for(int y=0;y<q;y++)memcpy((BYTE*)k.pBits+size_t(y)*k.Pitch,&a[size_t(y)*q*4],size_t(q)*4);from->UnlockRect(l);
   if(q>1){const int h=q/2;std::vector<BYTE> b(size_t(h)*h*4);for(int y=0;y<h;y++)for(int x=0;x<h;x++)for(int c=0;c<4;c++)b[(size_t(y)*h+x)*4+c]=BYTE((a[(size_t(y*2)*q+x*2)*4+c]+a[(size_t(y*2)*q+x*2+1)*4+c]+a[(size_t(y*2+1)*q+x*2)*4+c]+a[(size_t(y*2+1)*q+x*2+1)*4+c]+2)/4);a.swap(b);}}
  const bool good=SUCCEEDED(r->CreateTexture(n,n,levels,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&o,nullptr))&&SUCCEEDED(r->UpdateTexture(from,o));from->Release();return good;};
 if(ok){std::vector<BYTE> b;NpcLit::pores(b);ok=fill(512,b,kit.pores)&&fill(4,std::vector<BYTE>(64,0),kit.black);}
 bad=!ok;Log("light of skin and eyes: ready %d%s%s",ok,why.empty()?"":" ",why.c_str());if(ok){NpcLit::dip=DIP_og;NpcLive::litBlack=kit.black;}
}
static void lost(){
 let();NpcLive::litBlack=nullptr;for(auto t:{&shot,&dist,&kit.half,&kit.pores,&kit.black}){if(*t)(*t)->Release();*t=nullptr;}for(auto s:{&shotS,&distS,&kit.to}){if(*s)(*s)->Release();*s=nullptr;}
 for(auto p:{&farP,&kit.gather,&kit.paint}){if(*p)(*p)->Release();*p=nullptr;}for(auto v:{&farV,&kit.vs}){if(*v)(*v)->Release();*v=nullptr;}if(kit.decl)kit.decl->Release();if(kit.free)kit.free->Release();kit.free=nullptr;kit.decl=nullptr;bad=false;HeadShow::lost();shotF=D3DFMT_UNKNOWN;at=ran=-9;row=0;again=0;
}
// right after a full-screen draw of the game: was it the light of the world, then keep what it was made of
static void see(IDirect3DDevice9* d){
 if(!wants()||at==g_presents||sampled!=g_presents||!somebody())return;IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return;const auto k=Bounce::kind(p);const bool looks=Sun::kind(p).lights;p->Release();if(!k.lights)return;
 {IDirect3DBaseTexture9* t=nullptr;if(looks)d->GetTexture(15,&t);bare=!t;if(t)t->Release();}      // did this very draw have shadows of the sun?
 let();D3DSURFACE_DESC q={};if(FAILED(d->GetRenderTarget(0,&scene))||!scene||FAILED(scene->GetDesc(&q))||int(q.Width)!=W||int(q.Height)!=H){let();return;}
 auto take=[&](int slot,IDirect3DTexture9*& o){IDirect3DBaseTexture9* t=nullptr;if(FAILED(d->GetTexture(slot,&t))||!t)return false;if(t->GetType()==D3DRTYPE_TEXTURE)o=(IDirect3DTexture9*)t;else t->Release();return o!=nullptr;};
 if(!take(0,colour)||!take(1,normal)||!take(4,deep)||FAILED(d->GetPixelShaderConstantF(17,sunC[0],2))||FAILED(d->GetPixelShaderConstantF(37,skyC[0],2))){let();return;}
 at=g_presents;logs=k.logs;lamps=seen=0;g_litWant=true;
}
static void note(IDirect3DDevice9* d,int kind_){      // one lamp of the game: the three that do most to the nearest head are kept
 float c[11][4],eye[4],raw[20][4];const int at_=kind_==1?66:kind_==2?72:kind_==3?78:79;if(FAILED(d->GetPixelShaderConstantF(66,raw[0],20)))return;{auto put=[&](int to,int from){memcpy(c[to],raw[from-66],16);};
  if(kind_==1){put(0,66);put(6,72);put(7,73);put(8,74);put(9,75);put(10,76);}else{put(0,at_);put(6,at_+1);const int j=kind_==3?at_+2:at_+3;put(7,j);put(8,j+1);put(9,j+2);put(10,j+3);}}
 if(FAILED(d->GetPixelShaderConstantF(15,eye,1)))return;seen++;NpcLit::Head h;if(skins()){const auto& q=NpcLive::litHeads[0];memcpy(h.at,q.at,64);memcpy(h.bone,q.bone,48);h.bones=q.bones;}else{const auto& q=NpcLive::curly[0];memcpy(h.at,q.world,64);memcpy(h.bone,q.bones,48);h.bones=48;}
 float m[3]={0,0,.68f};if(h.bones)for(int r=0;r<3;r++)m[r]=h.bone[r*4+2]*.68f+h.bone[r*4+3];      // about where the head is; near enough to choose lamps
float w[3];for(int r=0;r<3;r++)w[r]=m[0]*h.at[0][r]+m[1]*h.at[1][r]+m[2]*h.at[2][r]+h.at[3][r];
 float e2=0;for(int k=0;k<3;k++)e2+=(c[0][k]-w[k])*(c[0][k]-w[k]);const float near_=1-e2*c[7][0],light=std::max(0.f,near_*near_-.3333f)*(near_>0?1.f:0.f)*c[10][3]*(c[10][0]*.3f+c[10][1]*.59f+c[10][2]*.11f);if(!(light>.002f)||!(light<1e6f))return;
 Lamp l;l.k=light;for(int k=0;k<3;k++){l.p[k]=c[0][k]-eye[k];l.c[k]=c[10][k]*c[10][3];l.d[k]=c[6][k];}l.p[3]=c[7][0];l.c[3]=c[9][0];l.d[3]=c[8][0];
 int i=lamps<NpcLit::LAMPS?lamps++:NpcLit::LAMPS;if(i==NpcLit::LAMPS){if(lamp[i-1].k>=light)return;i--;}for(;i>0&&lamp[i-1].k<light;i--)lamp[i]=lamp[i-1];lamp[i]=l;
}
static const D3DRENDERSTATETYPE rs[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CULLMODE,D3DRS_COLORWRITEENABLE,D3DRS_FILLMODE,D3DRS_CLIPPLANEENABLE,D3DRS_ZFUNC,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_ALPHAFUNC,D3DRS_ALPHAREF};constexpr int RS=18;
static const D3DSAMPLERSTATETYPE ss[]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE,D3DSAMP_MIPMAPLODBIAS,D3DSAMP_MAXMIPLEVEL,D3DSAMP_MAXANISOTROPY};static const int slot[]={0,1,2,3,4,5,6,7,8,9,15,10,11,12,D3DVERTEXTEXTURESAMPLER0,D3DVERTEXTEXTURESAMPLER1,D3DVERTEXTEXTURESAMPLER2,D3DVERTEXTEXTURESAMPLER3};constexpr int SL=18;
// Where the processor time of the light goes, a section each. Taking the whole state of the game and giving it back is .01 ms of it
static double lap_=0,part[7]={};static long parts_=0;static void lap(int k){const double t=nowMs();part[k]+=t-lap_;lap_=t;}
struct Kept{      // everything we touch, taken from the game and given back
 IDirect3DDevice9* d;DWORD r[RS],s[SL][9];IDirect3DBaseTexture9* t[SL]={};IDirect3DVertexBuffer9* vb1=nullptr;UINT off1=0,step1=0;IDirect3DVertexShader9* vs=nullptr;IDirect3DPixelShader9* ps=nullptr;IDirect3DVertexDeclaration9* decl=nullptr;IDirect3DVertexBuffer9* vb=nullptr;UINT off=0,step=0;IDirect3DIndexBuffer9* ib=nullptr;IDirect3DSurface9 *rt[4]={},*z=nullptr;D3DVIEWPORT9 view={};float v[256][4],p[56][4];
 explicit Kept(IDirect3DDevice9* q):d(q){d->GetStreamSource(1,&vb1,&off1,&step1);for(int i=0;i<RS;i++)d->GetRenderState(rs[i],&r[i]);for(int i=0;i<SL;i++){d->GetTexture(slot[i],&t[i]);for(int k=0;k<9;k++)d->GetSamplerState(slot[i],ss[k],&s[i][k]);}d->GetVertexShader(&vs);d->GetPixelShader(&ps);d->GetVertexDeclaration(&decl);d->GetStreamSource(0,&vb,&off,&step);d->GetIndices(&ib);for(int i=0;i<4;i++)if(FAILED(d->GetRenderTarget(i,&rt[i])))rt[i]=nullptr;d->GetDepthStencilSurface(&z);d->GetViewport(&view);d->GetVertexShaderConstantF(0,v[0],256);d->GetPixelShaderConstantF(0,p[0],56);for(int i=1;i<4;i++)if(rt[i])d->SetRenderTarget(i,nullptr);}
 ~Kept(){d->SetStreamSource(1,vb1,off1,step1);if(vb1)vb1->Release();for(int i=0;i<SL;i++){d->SetTexture(slot[i],t[i]);if(t[i])t[i]->Release();for(int k=0;k<9;k++)d->SetSamplerState(slot[i],ss[k],s[i][k]);}d->SetVertexShader(vs);d->SetPixelShader(ps);d->SetVertexDeclaration(decl);d->SetStreamSource(0,vb,off,step);d->SetIndices(ib);for(int i=0;i<4;i++){if(rt[i]){d->SetRenderTarget(i,rt[i]);rt[i]->Release();}}d->SetDepthStencilSurface(z);d->SetViewport(&view);d->SetVertexShaderConstantF(0,v[0],256);d->SetPixelShaderConstantF(0,p[0],56);for(int i=0;i<RS;i++)d->SetRenderState(rs[i],r[i]);
  if(vs)vs->Release();if(ps)ps->Release();if(decl)decl->Release();if(vb)vb->Release();if(ib)ib->Release();if(z)z->Release();}
};
static bool go(IDirect3DDevice9* d){
 auto& hs=NpcLive::litHeads;if(!somebody())return false;D3DSURFACE_DESC q={};if(FAILED(scene->GetDesc(&q)))return false;
 if(!shot||shotF!=q.Format){if(shotS)shotS->Release();if(shot)shot->Release();shotS=nullptr;shot=nullptr;shotF=q.Format;if(FAILED(Raw::of(d)->CreateTexture(W,H,1,D3DUSAGE_RENDERTARGET,q.Format,D3DPOOL_DEFAULT,&shot,nullptr))||FAILED(shot->GetSurfaceLevel(0,&shotS)))return false;}
 const int cost=NpcLive::Strands::from(d,2);if(FAILED(d->StretchRect(scene,nullptr,shotS,nullptr,D3DTEXF_NONE)))return false;
 NpcLit::Light l;l.eye[0]=f.cam.x;l.eye[1]=f.cam.y;l.eye[2]=f.cam.z;l.scr[2]=.5f*H*sqrtf(vp[1]*vp[1]+vp[5]*vp[5]+vp[9]*vp[9]);
 for(int k=0;k<3;k++){l.sun[k]=std::max(0.f,sunC[1][k]*sunC[1][3]);l.sky[k]=std::max(0.f,skyC[0][k]);l.low[k]=std::max(0.f,skyC[1][k]);}NpcLit::snowed=Bounce::wanted()>0;if(NpcLit::snowed&&g_presents-Bounce::onSkinAt<=1)for(int k=0;k<3;k++)l.low[k]=std::max(0.f,skyC[1][k]+Bounce::onSkin[k]);const float bright=l.sun[0]*.3f+l.sun[1]*.59f+l.sun[2]*.11f,n=sqrtf(sunC[0][0]*sunC[0][0]+sunC[0][1]*sunC[0][1]+sunC[0][2]*sunC[0][2]);
 for(int j=0;j<lamps;j++){memcpy(l.lampP[j],lamp[j].p,16);memcpy(l.lampC[j],lamp[j].c,16);memcpy(l.lampD[j],lamp[j].d,16);}
 if(bright>.02f&&n>.5f){if(!bare&&(!Sun::map||Sun::bad||T_shade<=.01f||g_presents-Sun::at>2))return false;for(int k=0;k<3;k++)l.key[k]=-sunC[0][k]/n;l.key[3]=1;}      // the game drew shadows and we cannot read them: then we do not know who stands in the sun. It drew none: everybody does, Sun::bind then answers 1
 else if(lamps){float e=0;for(int k=0;k<3;k++)l.key[k]=l.lampP[0][k];for(float k:l.key)e+=k*k;e=1/sqrtf(std::max(e,1e-6f));for(int k=0;k<3;k++)l.key[k]*=e;l.key[3]=2;}
 lap(0);Kept was(d);lap(1);      // from here on the state is ours; it goes back when this ends
 d->SetDepthStencilSurface(nullptr);const float A=vp[2]*vp[3]+vp[6]*vp[7]+vp[10]*vp[11],c[2][4]={{A,vp[14]-A*vp[15],0,0},{SceneDepth::logNear,SceneDepth::logSpan,logs?1.f:0.f,0}},half[4]={.5f/W,.5f/H,0,0};if(logs&&SceneDepth::logSpan<=0)return false;
 for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE})d->SetRenderState(s,0);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
 if(FAILED(d->SetRenderTarget(0,distS)))return false;d->SetTexture(0,deep);for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})d->SetSamplerState(0,s,D3DTEXF_POINT);d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,0);for(auto s:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(0,s,D3DTADDRESS_CLAMP);
 d->SetVertexShader(farV);d->SetPixelShader(farP);d->SetVertexShaderConstantF(0,half,1);d->SetPixelShaderConstantF(0,c[0],2);d->SetFVF(D3DFVF_XYZW);static const float quad[16]={-1,-1,.5f,1,1,-1,.5f,1,-1,1,.5f,1,1,1,.5f,1};if(FAILED(DPUP_og(d,D3DPT_TRIANGLESTRIP,2,quad,16)))return false;
 NpcLive::Strands::to(cost);lap(2);{NpcLive::Strands::Span cost_(d,3);HeadShow::shadows(d,kit,l);}lap(3);
 for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE})d->SetRenderState(s,0);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetVertexDeclaration(kit.decl);
 IDirect3DTexture9* const own[3]={shot,colour,normal};if(!skins()){HeadShow::Grade::before(d,scene,distS,l,own);lap(5);return true;}      // only hair, farther away: the skin there keeps the game's light
 heads+=long(hs.size());if(T_bones>.5f){T_bones=0;const auto& h=hs[0];Log("bones of the nearest head: lips open %.2f mm, at %.2f m, picture %d x %d",h.lip[0]*1000,h.far_,W,H);Log("bones place %.6g %.6g %.6g %.6g  %.6g %.6g %.6g %.6g  %.6g %.6g %.6g %.6g  %.6g %.6g %.6g %.6g",h.at[0][0],h.at[0][1],h.at[0][2],h.at[0][3],h.at[1][0],h.at[1][1],h.at[1][2],h.at[1][3],h.at[2][0],h.at[2][1],h.at[2][2],h.at[2][3],h.at[3][0],h.at[3][1],h.at[3][2],h.at[3][3]);Log("bones view %.9g %.9g %.9g %.9g  %.9g %.9g %.9g %.9g  %.9g %.9g %.9g %.9g  %.9g %.9g %.9g %.9g",vp[0],vp[1],vp[2],vp[3],vp[4],vp[5],vp[6],vp[7],vp[8],vp[9],vp[10],vp[11],vp[12],vp[13],vp[14],vp[15]);
  for(int i=0;i<h.bones&&i<48;i++){const float* m=h.bone+i*12;Log("bones %d  %.7g %.7g %.7g %.7g  %.7g %.7g %.7g %.7g  %.7g %.7g %.7g %.7g",i,m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7],m[8],m[9],m[10],m[11]);}}
 NpcLit::keep=T_skinkeep;NpcLit::show=T_mouthshow;const int cost2=NpcLive::Strands::from(d,4);const bool done=NpcLit::run(d,kit,hs,l,vp,shot,colour,normal,dist,scene,W,H,Sun::bind);NpcLive::Strands::to(cost2);lap(4);if(done)HeadShow::Grade::before(d,scene,distS,l,own);lap(5);return done;
}
// before every draw of the game while g_litWant is set. The masks of the lamps (no colour written) and further passes of the same light are let through
static void miss(const char* why){missed++;static int said=0;if(said++<3)Log("light of skin and eyes: not drawn in this frame, %s (shadows of the sun: game %d, ours %d; %d lamps)",why,!bare,Sun::map&&g_presents-Sun::at<=2,lamps);
 if(++row<120)return;row=0;again=g_presents+600;NpcLive::litBlack=nullptr;static int off=0;if(off++<5)Log("light of skin and eyes: 120 times not in a row, the game's light for 600 frames");}
static void next(IDirect3DDevice9* d){
 if(!g_litWant)return;if(at!=g_presents){miss("no draw after the lamps");let();return;}IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return;DWORD w=0;d->GetRenderState(D3DRS_COLORWRITEENABLE,&w);const bool same=!w||Bounce::kind(p).lights;const int l=same?0:isLamp(p);p->Release();if(same)return;if(l==5){IDirect3DSurface9* t=nullptr;const bool here=SUCCEEDED(d->GetRenderTarget(0,&t))&&t==scene;if(t)t->Release();if(here)return;}if(l&&l<5){note(d,l);return;}
 g_litWant=false;const double t0=nowMs();lap_=t0;const bool ok=go(d);lap(6);if(++parts_>=250){Log("light of skin and eyes, processor ms a frame: copy %.3f, taking the state %.3f, distances %.3f, shadows %.3f, light %.3f, grading %.3f, giving back %.3f; grading learnt %.2f times a frame, reading %.3f, on the helper %.3f",part[0]/parts_,part[1]/parts_,part[2]/parts_,part[3]/parts_,part[4]/parts_,part[5]/parts_,part[6]/parts_,double(HeadShow::Grade::reads)/parts_,HeadShow::Grade::readMs/parts_,HeadShow::Grade::thinkMs/parts_);HeadShow::Grade::reads=0;HeadShow::Grade::readMs=HeadShow::Grade::thinkMs=0;for(auto& p:part)p=0;parts_=0;}let();if(!ok){miss("refused");return;}
 row=0;ran=g_presents;spent+=nowMs()-t0;if(++frames==1||frames%1200==0)Log("light of skin and eyes: %ld pictures, %.1f pieces each, last with %d of %d lamps, key %s%s, processor %.3f ms, left out %ld",frames,double(heads)/frames,lamps,seen,sunC[1][3]>.02f?"sun":lamps?"lamp":"none",bare?" without shadows":"",spent/frames,missed);
 static DWORD told=0;if(lamps&&GetTickCount()-told>15000){told=GetTickCount();char t[300];int n=0;t[0]=0;for(int j=0;j<lamps;j++)n+=sprintf(t+n,"%s%.1f %.1f %.1f colour %.2f %.2f %.2f reach %.1f",j?" | ":"",lamp[j].p[0]+f.cam.x,lamp[j].p[1]+f.cam.y,lamp[j].p[2]+f.cam.z,lamp[j].c[0],lamp[j].c[1],lamp[j].c[2],lamp[j].p[3]>1e-6f?1/sqrtf(lamp[j].p[3]):0);Log("light of skin and eyes: lamps on the nearest head: %s",t);}
}
}
