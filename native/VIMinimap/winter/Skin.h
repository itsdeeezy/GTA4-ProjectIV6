// Dirt, road salt and driven snow are a part of the car's own paint (FusionFix). They were bodies of their own once, a millimetre in front of the metal, and
// one saw them as such: a second, half clear car that slipped off the real one. Now the pixel shader the game draws a car with is taken as it is, and a piece of ours
// is spliced to its end: it changes the colour and the gloss that go into the picture of materials, nothing else. So there is no second surface. The layer has the
// matrices, the bones and the dents of the metal because it is the metal, open doors and swinging parts carry it with them, and the game's own sun, shadows and lamps light it.
// What lies where comes from two small pictures of the car's sides, front and tail, printed from the same data as before (Grime.h: one per model; Stuck.h: one per car).
// winter_tune.txt carskin=0: the old bodies (drawn with the game's own matrices now). carred=1: everything of the winter on cars in red.
namespace Bounce{static void wheeled(IDirect3DDevice9* d);}
namespace Skin {
static bool wanted(){return T_carskin>.5f&&!IsRemix();}
// ---- the pictures: upper quarter the left side, below it the right one, lower half the tail and the front
struct Atlas{int n=0;std::vector<WORD> px;float box[4]={},wide=1;};
struct Print{IDirect3DTexture9* t=nullptr;int n=0;float box[4]={},wide=1;UINT used=0;};
struct Cell{float a=0,b=0,w=0;};
static void close(std::vector<Cell>& c,int w,int h){      // where no metal was printed: what lies round about
 if(w<=1&&h<=1)return;const int W=(w+1)/2,H=(h+1)/2;std::vector<Cell> up(size_t(W)*H);
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){const Cell& s=c[size_t(y)*w+x];if(s.w<=0)continue;Cell& o=up[size_t(y/2)*W+x/2];o.a+=s.a*s.w;o.b+=s.b*s.w;o.w+=s.w;}
 for(auto& o:up)if(o.w>0){o.a/=o.w;o.b/=o.w;o.w=std::min(1.f,o.w);}
 close(up,W,H);
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){Cell& s=c[size_t(y)*w+x];if(s.w>0)continue;const float fx=std::max(0.f,std::min(W-1.f,(x-.5f)*.5f)),fy=std::max(0.f,std::min(H-1.f,(y-.5f)*.5f));const int i=int(fx),j=int(fy),i2=std::min(W-1,i+1),j2=std::min(H-1,j+1);const float p=fx-i,q=fy-j;
  const Cell &A=up[size_t(j)*W+i],&B=up[size_t(j)*W+i2],&C=up[size_t(j2)*W+i],&D=up[size_t(j2)*W+i2];s.a=(A.a*(1-p)+B.a*p)*(1-q)+(C.a*(1-p)+D.a*p)*q;s.b=(A.b*(1-p)+B.b*p)*(1-q)+(C.b*(1-p)+D.b*p)*q;s.w=1e-6f;}
}
static void soft(std::vector<Cell>& c,int w,int h,bool fine){      // the amounts were known at the corners of the metal only: no edge of a triangle may show on a door
 static const float K2[2][5]={{1/9.f,2/9.f,3/9.f,2/9.f,1/9.f},{0,.22f,.56f,.22f,0}};const float* const K=K2[fine];std::vector<Cell> t(c.size());
 for(int turn=0;turn<2;turn++){for(int y=0;y<h;y++)for(int x=0;x<w;x++){Cell o;for(int k=-2;k<=2;k++){const Cell& q=turn?c[size_t(std::max(0,std::min(h-1,y+k)))*w+x]:c[size_t(y)*w+std::max(0,std::min(w-1,x+k))];o.a+=q.a*K[k+2];o.b+=q.b*K[k+2];}t[size_t(y)*w+x]=o;}c.swap(t);}
}
// Corners with a place, a normal and two amounts in the colour (red, green). reach: so many points beyond the last metal the first amount is gone; 0: it goes on.
template<class V> static void lay(Atlas& A,int N,const std::vector<V>& v,const std::vector<UINT>& f,float reach=0){
 A.n=0;if(v.empty()||f.size()<3)return;float y0=99,y1=-99,z0=99,z1=-99,x1=.2f;for(auto& q:v){y0=std::min(y0,q.p.y);y1=std::max(y1,q.p.y);z0=std::min(z0,q.p.z);z1=std::max(z1,q.p.z);x1=std::max(x1,fabsf(q.p.x));}
 const float ly=std::max(.1f,y1-y0),lz=std::max(.1f,z1-z0);A.box[0]=y0;A.box[1]=1/ly;A.box[2]=z0;A.box[3]=1/lz;A.wide=.5f/x1;A.px.assign(size_t(N)*N,0);
 for(int view=0;view<4;view++){      // left, right, tail, front
  const bool side=view<2;const int w=side?N:N/2,h=side?N/4:N/2;std::vector<Cell> c(size_t(w)*h);
  for(size_t t=0;t+2<f.size();t+=3){const V *q[3]={&v[f[t]],&v[f[t+1]],&v[f[t+2]]};const P n=q[0]->n+q[1]->n+q[2]->n;const float l=n.len();if(l<1e-4f)continue;const float look=(view==0?-n.x:view==1?n.x:view==2?-n.y:n.y)/l;if(look<.25f)continue;
   float X[3],Y[3],a[3],b[3];for(int k=0;k<3;k++){X[k]=(side?(q[k]->p.y-y0)/ly:q[k]->p.x*A.wide+.5f)*(w-1);Y[k]=(q[k]->p.z-z0)/lz*(h-1);a[k]=((q[k]->c>>16)&255)/255.f;b[k]=((q[k]->c>>8)&255)/255.f;}
   auto put=[&](int x,int y,float u,float s,float g){if(x<0||y<0||x>=w||y>=h)return;const float r=1-u-s;Cell& o=c[size_t(y)*w+x];o.a+=g*(a[0]*r+a[1]*u+a[2]*s);o.b+=g*(b[0]*r+b[1]*u+b[2]*s);o.w+=g;};
   for(int k=0;k<3;k++)put(int(X[k]+.5f),int(Y[k]+.5f),k==1?1.f:0.f,k==2?1.f:0.f,.04f*look);
   const float d=(X[1]-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(Y[1]-Y[0]);if(fabsf(d)<.02f)continue;
   const int xa=std::max(0,int(ceilf(std::min(X[0],std::min(X[1],X[2]))))),xb=std::min(w-1,int(std::max(X[0],std::max(X[1],X[2])))),ya=std::max(0,int(ceilf(std::min(Y[0],std::min(Y[1],Y[2]))))),yb=std::min(h-1,int(std::max(Y[0],std::max(Y[1],Y[2]))));
   for(int y=ya;y<=yb;y++)for(int x=xa;x<=xb;x++){const float u=((x-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(y-Y[0]))/d,s=((X[1]-X[0])*(y-Y[0])-(x-X[0])*(Y[1]-Y[0]))/d;if(u>=-.001f&&s>=-.001f&&u+s<=1.001f)put(x,y,u,s,look);}}
  for(auto& o:c)if(o.w>0){o.a/=o.w;o.b/=o.w;o.w=1;}
  std::vector<float> far1;if(reach>0){far1.assign(c.size(),1e3f);for(size_t i=0;i<c.size();i++)if(c[i].w>0)far1[i]=0;auto step=[&](int x,int y,int i,int j,float l){if(i>=0&&j>=0&&i<w&&j<h)far1[size_t(y)*w+x]=std::min(far1[size_t(y)*w+x],far1[size_t(j)*w+i]+l);};
   for(int y=0;y<h;y++)for(int x=0;x<w;x++){step(x,y,x-1,y,1);step(x,y,x,y-1,1);step(x,y,x-1,y-1,1.4f);step(x,y,x+1,y-1,1.4f);}for(int y=h-1;y>=0;y--)for(int x=w-1;x>=0;x--){step(x,y,x+1,y,1);step(x,y,x,y+1,1);step(x,y,x+1,y+1,1.4f);step(x,y,x-1,y+1,1.4f);}}
  close(c,w,h);if(reach>0)for(size_t i=0;i<c.size();i++)c[i].a*=sat(1-(far1[i]-1)/reach);soft(c,w,h,reach>0);const int ox=view==3?N/2:0,oy=view==0?0:view==1?N/4:N/2;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){const Cell& o=c[size_t(y)*w+x];A.px[size_t(oy+y)*N+ox+x]=WORD(int(sat(o.a)*255+.5f)|int(sat(o.b)*255+.5f)<<8);}
 }
 A.n=N;
}
static void let(Print& p){if(p.t)p.t->Release();p=Print{};}
static bool make(IDirect3DDevice9* d,Print& p,const Atlas& a){
 if(!a.n){let(p);return false;}if(p.t&&p.n!=a.n)let(p);if(!p.t&&FAILED(Raw::of(d)->CreateTexture(a.n,a.n,1,0,D3DFMT_A8L8,D3DPOOL_MANAGED,&p.t,nullptr))){p.t=nullptr;return false;}
 D3DLOCKED_RECT r;if(FAILED(p.t->LockRect(0,&r,nullptr,0))){let(p);return false;}for(int y=0;y<a.n;y++)memcpy((char*)r.pBits+y*r.Pitch,&a.px[size_t(y)*a.n],size_t(a.n)*2);p.t->UnlockRect(0);p.n=a.n;memcpy(p.box,a.box,16);p.wide=a.wide;return true;
}
// ---- what each car carries, told while the winter's own picture is made and used in the game's next one
struct Look{const Print *g=nullptr,*s=nullptr;float gl=0,sl=0,gu=0,gv=0,su=0,sv=0;LONG gAt=-9,sAt=-9;};static std::unordered_map<int,Look> cars;static IDirect3DTexture9 *grit=nullptr,*road=nullptr;
static void soil(int car,const Print* p,float level,float u,float v){Look& k=cars[car];k.g=p;k.gl=level;k.gu=u;k.gv=v;k.gAt=g_presents;}
static void hold(int car,const Print* p,float level,float u,float v){Look& k=cars[car];k.s=p;k.sl=level;k.su=u;k.sv=v;k.sAt=g_presents;}
// ---- the piece of shader. COLOR of the paint and its gloss come in as TEXCOORD10 and 11, which the splice turns into the game's own registers.
static const char* text=R"(
 sampler2D much:register(s8);sampler2D held:register(s9);sampler2D grit:register(s11);sampler2D road:register(s7);      // s13 and s15 hold the shadow of the sun for everything see-through that comes later

 float4 X:register(c180);float4 Y:register(c181);float4 Z:register(c182);float4 G:register(c183);float4 S:register(c184);float4 E:register(c185);float4 F:register(c186);float4 H:register(c187);float4 M:register(c207);      // M: how much of it stays on this kind of part, written into the code by the splice
 // u, v of one of the two pictures: side (x: which one) and end (y)
 float2 pick(sampler2D m,float3 p,float2 w,float4 box,float wide,float n){
  float t=saturate((p.z-box.z)*box.w),u=saturate((p.y-box.x)*box.y),x=saturate(p.x*wide+.5);
  float2 a=float2(u*(n-1)+.5,(p.x<0?0:n*.25)+t*(n*.25-1)+.5)/n,b=float2((p.y<0?0:n*.5)+x*(n*.5-1)+.5,n*.5+t*(n*.5-1)+.5)/n;
  return tex2Dlod(m,float4(a,0,0)).ra*w.x+tex2Dlod(m,float4(b,0,0)).ra*w.y;}
 struct Out{float4 paint:COLOR0;float4 gloss:COLOR1;};
 #define WHITE float3(1.075,1,.968)      // the game's light turns a grey metal blue; measured against the snow of the street, which is what these grains are
 // The picture of tail and front belongs to the two ends of the car. The turned edge of a door faces forward too: it took the dirt of the bumper and shone as a white line at night (Snow1306 s22).
 #define ENDS saturate((abs((lp.y-(X.w>.01?G.x:S.x))*(X.w>.01?G.y:S.y)-.5)-.31)*14)
 Out main(float3 rel:TEXCOORD6,float3 nw:TEXCOORD1,float4 paint:TEXCOORD10,float4 gloss:TEXCOORD11){
  Out o;float3 lp=float3(dot(rel,X.xyz),dot(rel,Y.xyz),dot(rel,Z.xyz)),n=normalize(float3(dot(nw,X.xyz),dot(nw,Y.xyz),dot(nw,Z.xyz))+.00001);
  // The shell only: upright metal that looks away from the middle of the car.
  float2 way=saturate(n.xy*(lp.xy<0?-1:1))*float2(1,ENDS),w=way*way;float all=w.x+w.y,shell=smoothstep(.05,.24,all)*saturate(1.6-abs(n.z)*.9);w/=max(all,.0001);
  float3 dx=ddx(lp),dy=ddy(lp);float pm=max(length(dx),length(dy)),d=pm*950;float2 g=w.x>w.y?lp.yz:lp.xz,gx=w.x>w.y?dx.yz:dx.xz,gy=w.x>w.y?dy.yz:dy.xz;
  float3 a=paint.rgb;float filmed=0,snow=0,tall=0,lit=1;
  [branch] if(X.w>.01){      // Grime.h
   float2 ink=pick(much,lp,w,G,E.x,H.x);float2 gu=g+F.xy;
   #define R(k,o) tex2Dgrad(road,gu*(k)+(o),gx*(k),gy*(k))
   float lump=(tex2Dlod(road,float4(gu*.9,0,5)).a-.5)+(tex2Dlod(road,float4(gu*.31+.4,0,5)).a-.5)*.8,drawn=R(float2(.23,1.15),.61).a-.5;float4 s2=R(2,0),s3=R(float2(3.1,2.7),.37);
   float want=ink.x*X.w*1.25+lump*.10*saturate(ink.x*X.w*5),mist=smoothstep(.03,1.05,want+drawn*.30*saturate(want*3)),soak=smoothstep(.36,.60,ink.y*X.w*1.2+lump*.40+(s2.a-.5)*.22);
   float drops=saturate(s2.r*.8+s3.r*.6+(R(float2(8.7,9.9),.2).r-.5)*.8*saturate(1.55-d*1.05)),spray=drops*smoothstep(.02,.22,want)*(1-.75*mist),fill=saturate(mist*(.80+.22*(s2.a-.5))+drops*mist*.10+spray*.32);
   // Salt shows light on dark paint and as grey road film on light paint.
   float under=dot(a,float3(.3,.55,.15));
   float3 film=lerp(lerp(float3(.690,.690,.684),float3(.400,.388,.370),max(smoothstep(.40,1.05,want),.85*smoothstep(.34,.60,under)))+drops*.045+drawn*.03,float3(.262,.246,.226)+(s2.a-.5)*.13+drops*.04,soak)*WHITE*H.w;
   filmed=lerp(fill*.90,.97,soak)*shell*M.x;a=lerp(a,film,filmed);}
  [branch] if(Y.w>.004){      // Stuck.h: powder as single grains, closed where it finds shelter
   float2 ink=pick(held,lp,w,S,E.y,H.y);float3 w3=pow(abs(n),4);w3/=w3.x+w3.y+w3.z;float SPREAD=1/sqrt(dot(w3,w3));float2 ua=lp.yz+E.zw,ub=lp.xz+E.wz,uc=lp.xy+E.zw+.5;
   #define T(q,k,o) tex2Dgrad(grit,(q)*(k)+(o),q##x*(k),q##y*(k))
   float2 uax=dx.yz,uay=dy.yz,ubx=dx.xz,uby=dy.xz,ucx=dx.xy,ucy=dy.xy;
   #define LAID(k,o) (.5+SPREAD*(T(ua,k,o)*w3.x+T(ub,k,o)*w3.y+T(uc,k,o)*w3.z-.5))
   float4 k1=LAID(2,0),k2=LAID(2.74,.37),k3=LAID(2,float2(.002,.009)),k4=LAID(.61,.19);
   float cloud=(k1.a-.5)+(k2.a-.5)*.6+(k4.a-.5)*.8,lies=ink.x*3*Y.w*exp2(cloud*lerp(1.5,2.4,saturate(ink.y*1.6))),f=1-exp(-1.5*lies);
   float many=saturate((log2(max(pm*2048,1))-.4)*.5),h=.5+((k1.r-.5)+(k2.r-.5))*.656,cut=.5+.105*log((1-clamp(f,.004,.985))/clamp(f,.004,.985)),grains=smoothstep(cut-.24,cut+.24,h),share=lerp(grains,f,.5+.5*many);      // a soft veil with a little grain in it: hard white specks read as noise (Snow1550 s167)
   float cake=smoothstep(.45,1.45,lies)*(.20+.80*saturate(ink.y*1.5));tall=cake*(1+cloud*.8);
   lit=(.80+.20*cake)*(1+clamp((k1.a-k3.a)*1.5+(k1.r-k3.r)*.55*(1-many),-.30,.18)*cake*saturate(1.4-d*.12));
   snow=saturate(share*lerp(.86,.98,cake)+(1-share)*f*.22)*saturate(ink.x*60)*smoothstep(0,.05,Y.w)*shell*M.y;}
  float2 gz=float2(dx.z,dy.z),gt=float2(ddx(tall),ddy(tall));lit-=clamp(dot(gz,gt)/max(dot(gz,gz),1e-9)*.010,-.16,.26)*.9;a=lerp(a,float3(.925,.925,.925)*WHITE*lit*H.z,snow);      // lit from above along the upper edge of a cake
  float both=max(filmed,snow);if(Z.w>.5)a=lerp(a,float3(1,.02,.02),saturate(both*4));
  o.paint=float4(a,paint.a);o.gloss=float4(gloss.x*(1-.93*both),lerp(gloss.y,gloss.y*.35,both),gloss.zw);return o;})";
static std::vector<DWORD> piece;static volatile LONG brewed=0;
static bool brew(pD3DCompile cc){      // with the other shaders of the car's snow (Coat.h)
 ID3DBlob *code=nullptr,*err=nullptr;const HRESULT hr=cc(text,strlen(text),"skin",nullptr,nullptr,"main","ps_3_0",0,0,&code,&err);if(FAILED(hr)||!code){Log("car paint shader: %s",err?(const char*)err->GetBufferPointer():"?");if(err)err->Release();return false;}
 if(err)err->Release();piece.assign((const DWORD*)code->GetBufferPointer(),(const DWORD*)code->GetBufferPointer()+code->GetBufferSize()/4);code->Release();InterlockedExchange(&brewed,1);return true;
}
// ---- the splice, on the finished code of shader model 3: a list of words, each instruction with its length
static UINT kind(DWORD t){return (t>>28&7)|(t>>8&24);}      // 0 temporary, 1 input, 2 constant, 8 colour out, 10 sampler
static DWORD turned(DWORD t,UINT k,UINT reg){return (t&~0x70001FFFu)|reg|(k&7)<<28|(k&24)<<8;}
struct Word{DWORD op;const DWORD* a;int n;UINT code()const{return op&0xffff;}bool declares()const{return code()==31||code()==81||code()==48||code()==47;}};
static bool read(const std::vector<DWORD>& c,DWORD head,std::vector<Word>& o){
 o.clear();if(c.size()<3||c[0]!=head)return false;size_t i=1;
 while(i<c.size()){const DWORD t=c[i];if(t==0xffff)return true;if((t&0xffff)==0xfffe){i+=1+(t>>16&0x7fff);continue;}const int n=t>>24&15;if(t>>31||i+1+n>=c.size())return false;o.push_back({t,&c[i+1],n});i+=1+n;}
 return false;
}
// Whatever the game itself can get dirty is the car's outside: those shaders ask for its dirt (c73). Lamps and glass do too, they stay clear.
static bool ourOwn(UINT c){return c>=160&&c<208&&c!=200&&c!=201;}
static const char* splice(const std::vector<DWORD>& game,const std::vector<DWORD>& ours,std::vector<DWORD>& out){
 std::vector<Word> g,q;if(!read(game,0xffff0300,g)||!read(ours,0xffff0300,q))return "not shader model 3";
 UINT PAINT=30,GLOSS=31,busy=0;bool dirt=false,lamp=false,paint=false;UINT outs=0,taken=0,have=0;int input[2]={-1,-1},uv=-1;UINT samp=0;size_t where[2]={};
 for(auto& w:g){
  if(w.code()==31){const UINT k=kind(w.a[1]),r=w.a[1]&0x7ff,use=w.a[0]&31,at=w.a[0]>>16&15;if(k==1){taken|=1u<<r;if(use==5)have|=1u<<at;if(use==5&&!at)uv=int(r);}if(k==10)samp|=1u<<r;if(k==10&&(r==7||r==8||r==9||r==11))return "its samplers are taken";continue;}
  if(w.declares()){if(w.code()==81&&ourOwn(w.a[0]&0x7ff))return "its constants are taken";continue;}
  for(int i=0;i<w.n;i++){const UINT k=kind(w.a[i]),r=w.a[i]&0x7ff;if(k==0&&r<32)busy|=1u<<r;if(k==2&&ourOwn(r))return "its constants are taken";if(k==2&&r==80&&i)paint=true;if(k==8&&i==0)outs|=1u<<r;if(k==2&&r==73&&w.code()==41)dirt=true;if(k==2&&r==39&&w.code()==1&&kind(w.a[0])==8&&(w.a[0]&0x7ff)==2)lamp=true;}
 }
 if((outs&7)!=7)return "not the picture of materials";if(!dirt)return "nothing the game makes dirty";if(lamp||((have&0x80)&&!(have&0x18)))return "lamp or glass";
 // Colour and gloss wait in two registers the game's shader leaves alone. IV6 Fix works in r19 and r29 to r31 and in c200, c201: with fixed places not one car
 // had salt or snow on its sides there (Snow1482). Where our own piece works in those two, it takes 30 and 31 instead: the game's part is over by then.
 {UINT r=32;for(UINT* to:{&GLOSS,&PAINT}){while(r--&&busy>>r&1);if(r>31)return "no register left";*to=r;}}
 std::vector<DWORD> head,body,tail;DWORD wide[2]={7u<<16,7u<<16};
 for(auto& w:g){auto& to=w.declares()?head:body;to.push_back(w.op);for(int i=0;i<w.n;i++){DWORD t=w.a[i];if(!w.declares()&&kind(t)==8&&((t&0x7ff)==0||(t&0x7ff)==2))t=turned(t,0,(t&0x7ff)?GLOSS:PAINT);to.push_back(t);}
  if(w.code()==31&&kind(w.a[1])==1&&(w.a[0]&31)==5)for(int k=0;k<2;k++)if((w.a[0]>>16&15)==(k?1u:6u)){input[k]=int(w.a[1]&0x7ff);where[k]=head.size()-1;head.back()|=wide[k];}}
 // Painted metal has a colour of its own (c80 and on). What is not painted, plates, grilles, trim, keeps its face: open meshes catch no film and a plate can be read.
 const float stays[4]={paint?1.f:.30f,paint?1.f:.55f,0,0};
 int from[5]={-1,-1,-1,-1,-1};std::unordered_map<UINT,UINT> fixed;UINT next=160;std::vector<DWORD> heads2={0x05000051,0xA00F0000|207};{DWORD f[4];memcpy(f,stays,16);heads2.insert(heads2.end(),f,f+4);}
 for(auto& w:q){
  if(w.code()==31){const UINT k=kind(w.a[1]),r=w.a[1]&0x7ff,at=w.a[0]>>16&15;if(k==10&&r<32&&(samp>>r&1))continue;if(k!=1){heads2.push_back(w.op);for(int i=0;i<w.n;i++)heads2.push_back(w.a[i]);continue;}
   const int s=at==6?0:at==1?1:at==10?2:at==11?3:at==0?4:-1;if(s<0||r>=32)return "our own input";from[s]=int(r);if(s==4&&uv<0)return "no place on its picture";
   if(s<2&&input[s]<0){UINT f=0;while(f<10&&(taken>>f&1))f++;if(f>9)return "no input left";taken|=1u<<f;input[s]=int(f);heads2.push_back(w.op);heads2.push_back(w.a[0]);heads2.push_back(turned(w.a[1]|7u<<16,1,f));}
   continue;}
  if(w.declares()){if(w.code()!=81)return "our own constants";if(next==180)next=188;if(next==200)next=202;if(next>=207)return "too many constants";fixed[w.a[0]&0x7ff]=next;heads2.push_back(w.op);heads2.push_back(turned(w.a[0],2,next++));for(int i=1;i<w.n;i++)heads2.push_back(w.a[i]);continue;}
  tail.push_back(w.op);for(int i=0;i<w.n;i++){DWORD t=w.a[i];const UINT k=kind(t),r=t&0x7ff;
   if(k==1){int s=-1;for(int j=0;j<5;j++)if(from[j]==int(r))s=j;if(s<0)return "our own input";t=s==4?turned(t,1,UINT(uv)):s<2?turned(t,1,UINT(input[s])):turned(t,0,s==2?PAINT:GLOSS);}
   else if(k==2){auto f=fixed.find(r);if(f!=fixed.end())t=turned(t,2,f->second);}
   else if(k==0){if(r>=30)return "we need too many registers";if(r==PAINT)t=turned(t,0,30);else if(r==GLOSS)t=turned(t,0,31);}
   else if(k==8&&i==0)t=turned(t,8,r?2:0);
   tail.push_back(t);}
 }
 out.assign(1,0xffff0300);for(auto* v:{&head,&heads2,&body,&tail})out.insert(out.end(),v->begin(),v->end());out.push_back(0xffff);return nullptr;
}
struct Twin{IDirect3DPixelShader9 *game=nullptr,*ours=nullptr;};static Twin twins[256];static int twinN=0;struct Bend{IDirect3DVertexShader9* v=nullptr;bool ok=false;};static Bend bends[256];static int bendN=0;static int spliced=0,drawn=0,seenCars=0,idle=0;static bool failed=false;
template<class S> static bool codeOf(S* s,std::vector<DWORD>& c){UINT n=0;if(FAILED(s->GetFunction(nullptr,&n))||n<12||n>200000)return false;c.assign((n+3)/4,0);return SUCCEEDED(s->GetFunction(c.data(),&n));}
static IDirect3DPixelShader9* twin(IDirect3DDevice9* d,IDirect3DPixelShader9* p){
 static int last=0;if(last<twinN&&twins[last].game==p)return twins[last].ours;for(int i=0;i<twinN;i++)if(twins[i].game==p){last=i;return twins[i].ours;}
 if(twinN>=256)return nullptr;Twin& t=twins[twinN];t.game=p;p->AddRef();std::vector<DWORD> c,o;const char* why="unreadable";if(codeOf(p,c)){why=splice(c,piece,o);if(!why&&(FAILED(d->CreatePixelShader(o.data(),&t.ours))||!t.ours)){t.ours=nullptr;why="refused by the card";failed=true;}}
 if(!why)spliced++;Log("car paint: shader %p, %u words: %s",(void*)p,UINT(c.size()),why?why:"snow and dirt are part of it now");last=twinN++;return t.ours;
}
// The vertex shader has to hand over the place (TEXCOORD6) and the normal, bend with dents and turn with bones: then it is the body of a car, no wheel.
static bool body(IDirect3DDevice9* d){
 IDirect3DVertexShader9* v=nullptr;if(FAILED(d->GetVertexShader(&v))||!v)return false;static int last=0;v->Release();if(last<bendN&&bends[last].v==v)return bends[last].ok;for(int i=0;i<bendN;i++)if(bends[i].v==v){last=i;return bends[i].ok;}
 if(bendN>=256)return false;Bend& b=bends[bendN];b.v=v;v->AddRef();std::vector<DWORD> c;std::vector<Word> w;UINT has=0;bool dents=false,bones=false;
 if(codeOf(v,c)&&read(c,0xfffe0300,w))for(auto& q:w){if(q.code()==31){const UINT k=kind(q.a[1]);if(k==6&&(q.a[0]&31)==5)has|=1u<<(q.a[0]>>16&15);if(k==10)dents=true;}else if(!q.declares())for(int i=0;i<q.n;i++)if(kind(q.a[i])==2&&(q.a[i]>>13&1)&&(q.a[i]&0x7ff)==64)bones=true;}
 b.ok=(has&0x42)==0x42&&dents&&bones;last=bendN++;return b.ok;
}
// What the game had in our four places comes back after the last car: its last picture (rage_postfx) reads s7 itself.
static const DWORD places[4]={8,9,11,7};static const D3DSAMPLERSTATETYPE ways[8]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE,D3DSAMP_MIPMAPLODBIAS,D3DSAMP_MAXMIPLEVEL};
static DWORD hers[4][8];static IDirect3DBaseTexture9* hersT=nullptr;static bool lent=false;
static void lend(IDirect3DDevice9* d){if(lent)return;lent=true;for(int i=0;i<4;i++)for(int j=0;j<8;j++)d->GetSamplerState(places[i],ways[j],&hers[i][j]);hersT=nullptr;d->GetTexture(7,&hersT);}
static void giveBack(IDirect3DDevice9* d){if(!lent)return;lent=false;for(int i=0;i<4;i++){for(int j=0;j<8;j++)d->SetSamplerState(places[i],ways[j],hers[i][j]);d->SetTexture(places[i],i==3?hersT:nullptr);}if(hersT)hersT->Release();hersT=nullptr;}
static LONG setAt=-1;      // the picture in which the four places have our ways of reading
static void ways11(IDirect3DDevice9* d){d->SetTexture(11,grit);if(setAt==g_presents)return;const DWORD v2[]={D3DTADDRESS_WRAP,D3DTADDRESS_WRAP,D3DTEXF_LINEAR,D3DTEXF_LINEAR,D3DTEXF_LINEAR,0,0,0};for(int j=0;j<8;j++)d->SetSamplerState(11,ways[j],v2[j]);}
static IDirect3DPixelShader9* was=nullptr;static LONG scene=-1;static int bound=-1;
static bool on(IDirect3DDevice9* d){
 const int c=LivePose::cur;if(c<0||LivePose::scene!=g_presents||!brewed)return false;
 if(scene!=g_presents){scene=g_presents;bound=-1;}static int none=-1;static LONG noneAt=-1;if(noneAt==g_presents&&none==c)return false;
 const auto& s=LivePose::seen[c];auto it=cars.find(s.id);const bool g=it!=cars.end()&&it->second.g&&it->second.g->t&&g_presents-it->second.gAt<3&&it->second.gl>.01f&&road,h=it!=cars.end()&&it->second.s&&it->second.s->t&&g_presents-it->second.sAt<3&&it->second.sl>.004f&&grit;
 if(!g&&!h){none=c;noneAt=g_presents;return false;}
 IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return false;p->Release();IDirect3DPixelShader9* mine=twin(d,p);if(!mine||!body(d))return false;
 if(bound!=c){
  const Look& k=it->second;static const Print empty={};const Print &a=g?*k.g:empty,&b=h?*k.s:empty;
  const float v[32]={s.x.x,s.x.y,s.x.z,g?k.gl:0,s.y.x,s.y.y,s.y.z,h?k.sl:0,s.z.x,s.z.y,s.z.z,T_carred,a.box[0],a.box[1],a.box[2],a.box[3],b.box[0],b.box[1],b.box[2],b.box[3],a.wide,b.wide,k.su,k.sv,k.gu,k.gv,0,0,float(std::max(1,a.n)),float(std::max(1,b.n)),T_skinsnow,T_skinsalt};
  d->SetPixelShaderConstantF(180,v,8);IDirect3DTexture9* const t[4]={g?a.t:nullptr,h?b.t:nullptr,grit,road};lend(d);
  for(int i=0;i<4;i++)d->SetTexture(places[i],t[i]);
  if(setAt!=g_presents)for(int i=0;i<4;i++){const DWORD wrap=i<2?D3DTADDRESS_CLAMP:D3DTADDRESS_WRAP;   const DWORD v2[]={wrap,wrap,D3DTEXF_LINEAR,D3DTEXF_LINEAR,i<2?DWORD(D3DTEXF_NONE):DWORD(D3DTEXF_LINEAR),0,0,0};for(int j=0;j<8;j++)d->SetSamplerState(places[i],ways[j],v2[j]);}
  bound=c;setAt=g_presents;seenCars++;}
 Bounce::wheeled(d);was=p;d->SetPixelShader(mine);drawn++;return true;
}
static void off(IDirect3DDevice9* d){d->SetPixelShader(was);}
static void end(IDirect3DDevice9* d){      // our picture begins: nothing of ours stays bound; and does it work at all?
 giveBack(d);bound=-1;setAt=-1;
 if(cars.size()>300)cars.clear();
}
static void lose(){if(hersT)hersT->Release();hersT=nullptr;lent=false;cars.clear();bound=-1;setAt=-1;}
static void report(){if(drawn||spliced)Log("car paint: %d of the game's draws carried dirt and driven snow, %d cars; %d shaders of the game continued%s",drawn,seenCars,spliced,failed?", some REFUSED by the card":"");drawn=seenCars=0;}
}
