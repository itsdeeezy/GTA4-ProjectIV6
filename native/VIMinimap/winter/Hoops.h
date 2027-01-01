// Snow on the wheels (FusionFix), a part of the rubber and the rim like the salt in the paint (Skin.h). The game hands every wheel its own centre, axle and
// turn (c64 to c67), so what sticks to it turns with it and the game's own lamps and shadows light it: nothing shines at night. Packed snow fills the grooves
// of the tread (the game's own dirt picture of a tyre knows them), breaks up over the shoulder and the side wall, and lies as powder in the corners of the rim.
// winter_tune.txt wheelsnow=0: none. carred=1: all of it in red.
namespace Hoops {
static const char* head=R"(
 sampler2D dirt:register(s1);sampler2D grit:register(s11);
 float4 C:register(c180);float4 A:register(c181);float4 B:register(c182);float4 D:register(c183);float4 E:register(c184);      // centre, how much | axle, how fast it spins | the two ways across it, red | radius of the rim, shift of the grain
 struct Out{float4 paint:COLOR0;float4 gloss:COLOR1;};
 #define WHITE float3(1.075,1,.968)
 Out main(float3 rel:TEXCOORD6,float3 nw:TEXCOORD1,float2 uv:TEXCOORD0,float4 paint:TEXCOORD10,float4 gloss:TEXCOORD11){
  Out o;float3 p=rel-C.xyz,n=normalize(nw+.00001);float x=dot(p,A.xyz),flat1=abs(dot(n,A.xyz));float2 q=float2(dot(p,B.xyz),dot(p,D.xyz)),m=float2(dot(n,B.xyz),dot(n,D.xyz));float r=length(q);
  float pm=max(length(ddx(p)),length(ddy(p))),far1=max(saturate((log2(max(pm*2600,1))-.6)*.45),A.w);
  float3 w=float3(flat1*flat1,m.x*m.x,m.y*m.y);w*=w;w/=w.x+w.y+w.z+1e-4;float3 dx=float3(ddx(x),ddx(q)),dy=float3(ddy(x),ddy(q));float2 s=E.yz;
  #define T(kk,oo) (tex2Dgrad(grit,q*(kk)+s+(oo),dx.yz*(kk),dy.yz*(kk))*w.x+tex2Dgrad(grit,float2(x,q.y)*(kk)+s+(oo),dx.xz*(kk),dy.xz*(kk))*w.y+tex2Dgrad(grit,float2(x,q.x)*(kk)+s+(oo),dx.xy*(kk),dy.xy*(kk))*w.z)
  float4 k1=T(3.3,0),k2=T(7.1,.37),k3=T(1.3,.19);float cloud=(k1.a-.5)*1.1+(k3.a-.5)*.9+(k2.a-.5)*.5,grain=(k1.r-.5)*.6+(k2.r-.5)*.8;float lies,shade;
)";
static const char* tyre=R"(
  // t: 0 where the rubber meets the rim, 1 at the shoulder
  float t=saturate((length(uv-.5)*2-.73)/.25),wall=smoothstep(.55,.85,flat1),groove=saturate((tex2D(dirt,uv).r-.36)*1.9);
  float side=.10+.16*smoothstep(.12,.0,t)+.66*smoothstep(.35,1.,t)+.14*groove,tread=.30+.70*groove;
  lies=lerp(tread,side,wall);shade=lerp(lerp(.60,.80,groove),.84,wall);
)";
static const char* rim=R"(
  // powder blown in from behind: in the corners between the spokes and along the outer lip, only a breath of it on the faces
  float away=saturate(r/E.x),corner=1-smoothstep(.45,.95,flat1);
  lies=.14+.30*corner+.42*smoothstep(.70,1.02,away)+.10*smoothstep(.45,.1,away)*corner;shade=.84-.16*corner;
)";
static const char* tail=R"(
  lies*=C.w;float soft=.13+.10*far1,cut=lies+cloud*.62*(1-.55*A.w)+grain*.34*(1-far1);float cover=smoothstep(.5-soft,.5+soft,cut);cover=lerp(cover,smoothstep(.02,1.,lies),.75*far1);
  float veil=saturate(lies*.55+cloud*.25)*.30*C.w;cover=saturate(max(cover*.93,veil));
  float3 a=WHITE*shade*(1+clamp((k1.a-.5)*.5+(k2.r-.5)*.35*(1-far1),-.22,.16));a=lerp(paint.rgb,a,cover);if(B.w>.5)a=lerp(a,float3(1,.02,.02),cover);
  o.paint=float4(a,paint.a);o.gloss=float4(gloss.x*(1-.93*cover),lerp(gloss.y,gloss.y*.35,cover),gloss.zw);return o;})";
static std::vector<DWORD> piece[2];static volatile LONG brewed=0;static LONG drawnAt=-99;static int drawn=0,spliced=0;      // 0 the tyre, 1 the rim
static bool shown(){return g_presents-drawnAt<3;}      // the grey sleeves round the tyres (SlushAL.h) are not needed then
static bool brew(pD3DCompile cc){
 for(int i=0;i<2;i++){const std::string t=std::string(head)+(i?rim:tyre)+tail;ID3DBlob *code=nullptr,*err=nullptr;const HRESULT hr=cc(t.c_str(),t.size(),"wheel",nullptr,nullptr,"main","ps_3_0",0,0,&code,&err);
  if(FAILED(hr)||!code){Log("wheel snow shader: %s",err?(const char*)err->GetBufferPointer():"?");if(err)err->Release();return false;}if(err)err->Release();piece[i].assign((const DWORD*)code->GetBufferPointer(),(const DWORD*)code->GetBufferPointer()+code->GetBufferSize()/4);code->Release();}
 InterlockedExchange(&brewed,1);return true;
}
struct Twin{IDirect3DPixelShader9 *game=nullptr,*ours=nullptr;};static Twin twins[2][32];static int twinN[2]={};struct Round{IDirect3DVertexShader9* v=nullptr;int what=-1;};static Round rounds[128];static int roundN=0;
// A wheel's vertex shader takes c64 to c67 as they are (no palette of bones) and hands over place and normal; the one of a tyre also knows how flat it is (c69).
static int what(IDirect3DDevice9* d){
 IDirect3DVertexShader9* v=nullptr;if(FAILED(d->GetVertexShader(&v))||!v)return -1;v->Release();for(int i=0;i<roundN;i++)if(rounds[i].v==v)return rounds[i].what;if(roundN>=128)return -1;
 Round& b=rounds[roundN++];b.v=v;v->AddRef();std::vector<DWORD> c;std::vector<Skin::Word> w;UINT has=0,own=0;bool flat=false,bones=false;
 if(Skin::codeOf(v,c)&&Skin::read(c,0xfffe0300,w))for(auto& q:w){if(q.code()==31){if(Skin::kind(q.a[1])==6&&(q.a[0]&31)==5)has|=1u<<(q.a[0]>>16&15);}else if(!q.declares())for(int i=0;i<q.n;i++)if(Skin::kind(q.a[i])==2){const UINT k=q.a[i]&0x7ff;if(q.a[i]>>13&1)bones=true;else if(k>=64&&k<68)own|=1u<<(k-64);else if(k==69)flat=true;}}
 if((has&0x43)==0x43&&own==15&&!bones)b.what=flat?0:1;return b.what;
}
static IDirect3DPixelShader9* twin(IDirect3DDevice9* d,IDirect3DPixelShader9* p,int k){
 for(int i=0;i<twinN[k];i++)if(twins[k][i].game==p)return twins[k][i].ours;if(twinN[k]>=32)return nullptr;
 Twin& t=twins[k][twinN[k]++];t.game=p;p->AddRef();std::vector<DWORD> c,o;const char* why="unreadable";if(Skin::codeOf(p,c)){why=Skin::splice(c,piece[k],o);if(!why&&(FAILED(d->CreatePixelShader(o.data(),&t.ours))||!t.ours)){t.ours=nullptr;why="refused by the card";}}
 if(!why)spliced++;Log("wheel snow: %s shader %p, %u words: %s",k?"rim":"tyre",(void*)p,UINT(c.size()),why?why:"snow is part of it now");return t.ours;
}
struct Spin{int id=0;LONG at=-9;P way;float fast=0;};static Spin spins[256];
// At a draw of the game: is it a wheel? True: our shader is set, Skin::off puts the game's back.
static bool on(IDirect3DDevice9* d){
 const float (*c)[4]=g_vsc+64;if(c[3][3]!=1||c[0][3]!=0||c[1][3]!=0||c[2][3]!=0||!brewed||T_wheelsnow<=0||Snow::amount<=.02f||!Skin::grit)return false;
 const P ax={c[0][0],c[0][1],c[0][2]},by={c[1][0],c[1][1],c[1][2]},dz={c[2][0],c[2][1],c[2][2]},mid={c[3][0],c[3][1],c[3][2]};const float la=ax.len(),lb=by.len(),lc=dz.len();if(!(la>.2f&&la<4&&lb>.2f&&lb<4&&lc>.2f&&lc<4))return false;
 const P at=P{g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]},world=at+mid;const float away=(world-f.cam).len();if(!(away<70))return false;
 const int k=what(d);if(k<0)return false;IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return false;p->Release();IDirect3DPixelShader9* mine=twin(d,p,k);if(!mine)return false;
 int id=0;float best=16,rim9=.24f;P in;for(int i=0;i<LivePose::count&&LivePose::scene==g_presents;i++){const auto& s=LivePose::seen[i];const P e=world-s.o;const float l=e.dot(e);if(l<best){best=l;id=s.id;in={e.dot(s.x),e.dot(s.y),0};}}
 if(id){auto r=rims.find(id);if(r!=rims.end())rim9=r->second;}
 const P b1=by*(1/lb);float fast=0;if(id){const int key=id*4+(in.x>0)+2*(in.y>0);Spin& s=spins[(UINT(key)*2654435769u)>>24];if(s.id!=key){s={key,g_presents,b1,0};}else if(s.at!=g_presents){const float turn=s.at==g_presents-1?acosf(std::clamp(s.way.dot(b1),-1.f,1.f)):0;s.fast+=(Snow::smooth((turn-.10f)*3.3f)-s.fast)*.25f;s.at=g_presents;s.way=b1;}fast=s.fast;}
 const float much=sat(T_wheelsnow)*Snow::smooth(Snow::amount*3)*sat((70-away)*.07f),seed=float(UINT(id)*2654435769u>>20)/4096.f;
 const float v[20]={mid.x,mid.y,mid.z,much,ax.x/la,ax.y/la,ax.z/la,fast,b1.x,b1.y,b1.z,T_carred,dz.x/lc,dz.y/lc,dz.z/lc,0,rim9,seed,seed*.7f+(in.x>0?.31f:0)+(in.y>0?.17f:0),0};
 Skin::lend(d);Skin::ways11(d);d->SetPixelShaderConstantF(180,v,5);Skin::bound=-1;Skin::was=p;d->SetPixelShader(mine);drawn++;drawnAt=g_presents;return true;
}
static void report(){if(drawn)Log("wheel snow: %d draws of tyres and rims carried it, %d shaders of the game continued",drawn,spliced);drawn=0;}
}
static bool hoopsShown(){return Hoops::shown();}
