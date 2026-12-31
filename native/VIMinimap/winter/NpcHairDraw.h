// The locks of hair over a head, FusionFix side: drawn right after the head with the game's own vertex shader, so bones, camera and depth are the game's.
// Twice into the game's picture for its light: first what is solid (with depth), then the soft rest, mixed into the colour only. No dither, no single pixels.
// Included by NpcLive.h. Corner: colour = the hair's own, alpha = how much, u above 1.5 = a lock that stands up (seen only against the sky).
namespace Strands {
static IDirect3DPixelShader9 *pix=nullptr,*pixLog=nullptr;static IDirect3DTexture9* atlas=nullptr;static bool tried=false;static float reach=15,second=6;static int draws=0;static long long tris=0;static double ms=0;
// tests only (winter_tune.txt hairtime 1): the card's own clock around the locks (kind 0) and around the whole head or piece with them (kind 1), and the processor's. 2 to 8: the parts of one person near by, names in `parts`. To the log every 300 frames.
struct Clock{IDirect3DQuery9 *a[96]={},*b[96]={},*dis=nullptr,*freq=nullptr;int kind[96]={},n=0;bool open=false,wait=false;};static Clock clk[4];static int ck=0,heads_=0;constexpr int Kinds=9;static double card[Kinds]={},hand[Kinds]={},since[96]={},cpu=0;static const char* const parts[Kinds]={"all hair","head","copies for the light","shadow of head and hair","light of the skin","light for each hair","drawing the hairs","smoothing","physics"};static long timed=0,frames_=0;static double far_=0;
static int from(IDirect3DDevice9*,int kind){Clock& c=clk[ck];if(T_hairtime<.5f||!c.open||c.n>=96)return -1;c.kind[c.n]=kind;c.a[c.n]->Issue(D3DISSUE_END);since[c.n]=nowMs();return c.n++;}
static void to(int i){if(i>=0){hand[clk[ck].kind[i]]+=nowMs()-since[i];clk[ck].b[i]->Issue(D3DISSUE_END);}}
struct Span{int i;Span(IDirect3DDevice9* d,int kind):i(from(d,kind)){}~Span(){to(i);}};
static void clock(IDirect3DDevice9* d){
 for(auto& c:clk)if(c.wait){BOOL dj=TRUE;UINT64 f=0;if(c.dis->GetData(&dj,sizeof dj,0)!=S_OK||c.freq->GetData(&f,8,0)!=S_OK)continue;double t[Kinds]={};bool all=true;for(int i=0;i<c.n&&all;i++){UINT64 x=0,y=0;if(c.a[i]->GetData(&x,8,0)!=S_OK||c.b[i]->GetData(&y,8,0)!=S_OK)all=false;else t[c.kind[i]]+=double(y-x);}if(!all)continue;c.wait=false;if(!dj&&f){for(int k=0;k<Kinds;k++)card[k]+=t[k]*1000./double(f);timed++;}}
 Clock& o=clk[ck];if(o.open){o.dis->Issue(D3DISSUE_END);o.freq->Issue(D3DISSUE_END);o.open=false;o.wait=true;ck=(ck+1)%4;}if(T_hairtime<.5f)return;frames_++;
 if(frames_>=300){Log("hair cost: %.1f heads and pieces a frame, %.1f m away on average; card %.3f ms for the locks, %.3f ms with the head and piece below them; processor %.3f ms",double(heads_)/frames_,heads_?far_/heads_:0,timed?card[0]/timed:0,timed?card[1]/timed:0,cpu/frames_);{char s[700];int n=0;s[0]=0;for(int k=0;k<Kinds;k++)n+=sprintf(s+n,"%s%s %.3f/%.3f",k?", ":"",parts[k],timed?card[k]/timed:0,hand[k]/frames_);Log("people cost, card/processor ms a frame: %s",s);}for(int k=0;k<Kinds;k++)card[k]=hand[k]=0;cpu=far_=0;timed=frames_=heads_=0;}
 Clock& c=clk[ck];if(c.wait)return;if(!c.dis){auto Q=[&](D3DQUERYTYPE t){IDirect3DQuery9* x=nullptr;d->CreateQuery(t,&x);return x;};c.dis=Q(D3DQUERYTYPE_TIMESTAMPDISJOINT);c.freq=Q(D3DQUERYTYPE_TIMESTAMPFREQ);for(int i=0;i<96;i++){c.a[i]=Q(D3DQUERYTYPE_TIMESTAMP);c.b[i]=Q(D3DQUERYTYPE_TIMESTAMP);}if(!c.dis||!c.freq||!c.a[95]||!c.b[95]){T_hairtime=0;Log("hair cost: no clock on this card");return;}}
 c.n=0;c.open=true;c.dis->Issue(D3DISSUE_BEGIN);
}
static bool ready(IDirect3DDevice9* d){
 if(!tried){tried=true;static const char* src=
 "sampler2D A:register(s0);float4 scalars:register(c39),stencil:register(c52),scale:register(c66),k:register(c200),see:register(c201),tone:register(c202),lg:register(c209);\n"
 "struct O{float4 a:COLOR0,n:COLOR1,s:COLOR2,z:COLOR3;};\n"
 "O main(float2 uv:TEXCOORD0,float3 n:TEXCOORD1,float4 c:COLOR0\n#ifdef LOGZ\n,float4 l:TEXCOORD9,out float far:DEPTH\n#endif\n){O o;\n#ifdef LOGZ\nfar=abs(l.y)>0?log2(l.w*lg.x)*lg.y:l.z/l.w;\n#endif\n"
 "float4 t=tex2D(A,uv);n=normalize(n);float e=abs(dot(n,see.xyz)),cov=t.a*c.a*k.y*saturate((1.03-t.r-.30*(1-t.g))*7)*saturate((t.r-.14*frac(t.g*7))*9+.3);if(uv.x>1.5)cov*=smoothstep(.60,.20,e);clip(cov-k.x);\n"
 "const float3 lock=tone.rgb*clamp(c.b*tone.w,.4,2);float m=(.62+.44*smoothstep(0,.55,t.r))*(.70+.62*t.g)*(1-.42*(1-t.b))*1.12;m=sqrt(m);float w=smoothstep(.22,.55,dot(lock,float3(.3,.59,.11)));if(dot(n,see.xyz)<-.2)n=n-2*dot(n,see.xyz)*see.xyz;\n"
 "float3 h=lock*(m<1?float3(pow(m,1-.24*w),m,pow(m,1+.75*w)):m);o.a=float4(h*scale.x,k.z>0?saturate((cov-.03)/.60):scalars.x);\n"
 "float3 p=(n+1)*64,q=floor(p),r=floor(frac(p)*float3(8,8,4));o.n=float4(q*.0078125,dot(r,float3(32,4,1))*.00392156886);\n"
 "o.s=float4(.0015+.007*dot(h,float3(.3,.59,.11)),.08,1,1);o.z=float4(0,1,1,1)*stencil.x;return o;}\n";
  HMODULE m=LoadLibraryA("d3dcompiler_47.dll");pD3DCompile cc=m?Brew::with(m):nullptr;for(int i=0;cc&&i<2;i++){const std::string t=std::string(i?"#define LOGZ\n":"")+src;ID3DBlob *code=nullptr,*e=nullptr;if(SUCCEEDED(cc(t.c_str(),t.size(),"strands",nullptr,nullptr,"main","ps_3_0",0,0,&code,&e))&&code){d->CreatePixelShader((const DWORD*)code->GetBufferPointer(),i?&pixLog:&pix);code->Release();}else if(e)Log("hair shader: %s",(const char*)e->GetBufferPointer());if(e)e->Release();}if(m)FreeLibrary(m);
  Log("better hair: shaders %p %p",pix,pixLog);}
 if(!pix)return false;if(!atlas){static LONG next=0;if(g_presents<next)return false;atlas=readDDS(d,"hair_a.dds");if(!atlas){next=g_presents+600;return false;}}return true;
}
// The game's vertex program for people keeps only blue and alpha of a corner's colour. Red it mixes with its shade, green it multiplies with the light of the place (c40.w): brown locks were violet out of doors (f_y_pbronx_01).
// The makers write red first, so blue is the red of the lock: from it only how bright this lock is (tone[3] = 1 / the mean red), the hue comes from tone, the mean of all locks of the piece.
static void hue(const BYTE* v,size_t nv,const WORD* ix,size_t ni,float* o){double m[3]={},n=0;for(size_t i=0;i<ni;i+=7){if(ix[i]>=nv)continue;const BYTE* q=v+size_t(ix[i])*60+32;n++;for(int k=0;k<3;k++)m[k]+=q[k]/255.;}for(int k=0;k<3;k++)o[k]=n?float(m[k]/n):.1f;o[3]=1/std::max(.004f,o[0]);}
static void draw(IDirect3DDevice9* d,IDirect3DVertexBuffer9* v,IDirect3DIndexBuffer9* i,UINT nv,UINT nt,float far2,UINT ff,UINT fn,const float* tone){      // ff, fn: the second level, where it begins and how many triangles
 if(far2>reach*reach||!ready(d))return;const double t0=nowMs();const float away=sqrtf(far2),part=1-std::max(0.f,(away-reach*.6f)/(reach*.4f));const bool off_=away>second;UINT start=0;if(off_&&fn){start=ff;nt=fn;}else nt=std::min(UINT(nt*std::min(1.f,std::max(.4f,1.25f-away*.11f))),off_?3000u:~0u);/* beyond six metres never more than 3,000, and once instead of twice */      // the locks lie in no order: further off fewer of them do
 static const D3DRENDERSTATETYPE RS[11]={D3DRS_CULLMODE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_ZWRITEENABLE,D3DRS_COLORWRITEENABLE,D3DRS_COLORWRITEENABLE1,D3DRS_COLORWRITEENABLE2,D3DRS_COLORWRITEENABLE3};static const D3DSAMPLERSTATETYPE SS[7]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_MAXANISOTROPY,D3DSAMP_SRGBTEXTURE};static const DWORD SW[7]={D3DTADDRESS_WRAP,D3DTADDRESS_CLAMP,D3DTEXF_ANISOTROPIC,D3DTEXF_LINEAR,D3DTEXF_LINEAR,8,0};
 DWORD rs[11],ss[7];for(int k=0;k<11;k++)d->GetRenderState(RS[k],&rs[k]);for(int k=0;k<7;k++){d->GetSamplerState(0,SS[k],&ss[k]);if(ss[k]!=SW[k])d->SetSamplerState(0,SS[k],SW[k]);}
 IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;IDirect3DPixelShader9* ps=nullptr;IDirect3DBaseTexture9* tx=nullptr;UINT off=0,st=0;float old[12];d->GetStreamSource(0,&vb,&off,&st);d->GetIndices(&ib);d->GetPixelShader(&ps);d->GetTexture(0,&tx);d->GetPixelShaderConstantF(200,old,3);d->SetPixelShaderConstantF(202,tone,1);
 float s[3]={g_vsc[15][0]-g_vsc[3][0],g_vsc[15][1]-g_vsc[3][1],g_vsc[15][2]-g_vsc[3][2]-.62f};const float l=1/sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]+1e-6f);float k[8]={off_?.42f:.60f,part,0,0,s[0]*l,s[1]*l,s[2]*l,0};
 d->SetPixelShader(SceneDepth::logs&&pixLog?pixLog:pix);d->SetTexture(0,atlas);d->SetStreamSource(0,v,0,60);d->SetIndices(i);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
 const int q0=Strands::from(d,0);d->SetPixelShaderConstantF(200,k,2);DIP_og(d,D3DPT_TRIANGLELIST,0,0,nv,start,nt);
 if(!off_){
 k[0]=.03f;k[2]=1;d->SetPixelShaderConstantF(200,k,2);d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_COLORWRITEENABLE,7&rs[7]);for(int q=8;q<11;q++)d->SetRenderState(RS[q],0);
 DIP_og(d,D3DPT_TRIANGLELIST,0,0,nv,start,nt);}
 to(q0);
 for(int q=0;q<11;q++)d->SetRenderState(RS[q],rs[q]);for(int q=0;q<7;q++)if(ss[q]!=SW[q])d->SetSamplerState(0,SS[q],ss[q]);d->SetPixelShaderConstantF(200,old,3);d->SetStreamSource(0,vb,off,st);d->SetIndices(ib);d->SetPixelShader(ps);d->SetTexture(0,tx);if(vb)vb->Release();if(ib)ib->Release();if(ps)ps->Release();if(tx)tx->Release();
 draws+=off_?1:2;tris+=off_?nt:nt*2;ms+=nowMs()-t0;
}
static void lost(){for(auto& c:clk){for(int i=0;i<96;i++){if(c.a[i])c.a[i]->Release();if(c.b[i])c.b[i]->Release();}if(c.dis)c.dis->Release();if(c.freq)c.freq->Release();c=Clock{};}if(atlas){atlas->Release();atlas=nullptr;}}
}
