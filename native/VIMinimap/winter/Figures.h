// Santas, the sleigh and its reindeer, snowmen and the rest that is more than lamps and greens: real scans and sculptures with their own pictures
// (tools/winter/figures). They stand where decor2.bin places the kinds they replace; Decor.h leaves those out when figures.bin is there.
// VIWinter.ini Figures=0 brings the old ones back. FusionFix: instanced from static buffers. RTX: real materials, registered once (Keep.h).
namespace Figures {
struct Vert{short p[4];BYTE n[4],t[4];short uv[2];};static_assert(sizeof(Vert)==20,"");        // p.w of the snow on top = how thick it lies, in tenths of a metre
struct Part{UINT v,nv,i,ni;};
struct Figure{char name[16];float mid[3],half[3];Part level[3],snow[2];UINT sheet,kind;float tall,lit;};static_assert(sizeof(Figure)==136,"");      // kind 1 made of snow, 2 a lamp inside
struct Rule{char kind[16];UINT by,n,of[8];};
struct Stand{float x,y,z,yaw,pitch,s;UINT spot;BYTE fig,pal,flags,seed;};
struct Cell{int id;UINT first,count;};
static std::vector<Figure> all;static std::vector<Stand> stands;static std::vector<Cell> cells;static UINT vertN=0,faceN=0,sheets=0;static long vertAt=0,faceAt=0;static bool ready=false;
static double spent=0;static int frames=0,shown=0,draws=0;
static bool dead(const Stand& s){return s.seed>232;}             // now and then a bulb has gone
static void files(){
 static bool tried=false;if(tried||!Decor::ready)return;tried=true;bool on=true;
 if(FILE* ini=open("VIWinter.ini")){char line[128];while(fgets(line,128,ini))if(!_strnicmp(line,"Figures=",8))on=atoi(line+8)!=0;fclose(ini);}
 if(!on){Log("figures: off");return;}
 FILE* fp=open("figures.bin");if(!fp){Log("figures: no figures.bin");return;}
 UINT h[6]={};std::vector<Rule> rules;bool ok=fread(h,4,6,fp)==6&&h[0]==0x31474956&&h[1]&&h[1]<200&&h[2]<2000000&&h[3]<6000000&&h[4]<200&&h[5]&&h[5]<=4;
 if(ok){all.resize(h[1]);rules.resize(h[4]);ok=fread(all.data(),sizeof(Figure),h[1],fp)==h[1]&&fread(rules.data(),sizeof(Rule),h[4],fp)==h[4];vertN=h[2];faceN=h[3];sheets=h[5];vertAt=long(24+h[1]*sizeof(Figure)+h[4]*sizeof(Rule));faceAt=vertAt+long(vertN*sizeof(Vert));
  auto fit=[&](const Part& t){return t.v<=vertN&&t.nv<=vertN-t.v&&t.i<=faceN&&t.ni<=faceN-t.i&&t.nv<65536;};
  for(auto& a:all){for(auto& t:a.level)ok=ok&&fit(t);for(auto& t:a.snow)ok=ok&&fit(t);ok=ok&&a.sheet<sheets;}for(auto& r:rules){ok=ok&&r.n&&r.n<=8;for(UINT i=0;ok&&i<r.n;i++)ok=r.of[i]<h[1];}}
 fclose(fp);if(!ok){Log("figures: figures.bin is not right");all.clear();return;}
 int of[Decor::KINDS];for(auto& o:of)o=-1;for(size_t k=0;k<Decor::kinds.size()&&k<size_t(Decor::KINDS);k++)for(size_t r=0;r<rules.size();r++)if(!strncmp(Decor::kinds[k].name,rules[r].kind,16))of[k]=int(r);
 if(FILE* q=open("decor2.bin")){       // where they stand: once through all places
  std::vector<Decor::Spot> row(2048);fseek(q,Decor::spotAt,SEEK_SET);UINT at=0;size_t c=0;
  while(at<Decor::spotN){const UINT n=std::min(2048u,Decor::spotN-at);if(fread(row.data(),sizeof(Decor::Spot),n,q)!=n)break;
   for(UINT i=0;i<n;i++){const auto& s=row[i];if(of[s.k()]<0)continue;const UINT id=at+i;while(c<Decor::cells.size()&&id>=Decor::cells[c].first+Decor::cells[c].count)c++;if(c>=Decor::cells.size())break;
    const Rule& r=rules[of[s.k()]];const UINT pick=r.by?(s.flags&8?1u:0u):UINT(s.seed*2654435761u>>16&0xffff)*r.n>>16;
    if(cells.empty()||cells.back().id!=int(c))cells.push_back({int(c),UINT(stands.size()),0});cells.back().count++;stands.push_back({s.x,s.y,s.z,s.yaw,s.pitch,s.s*s.sx,id,BYTE(r.of[std::min(pick,r.n-1)]),s.pal,s.flags,s.seed});}
   at+=n;}
  fclose(q);
  // Keep the regular decorations visible on an incomplete placement read.
  if(at!=Decor::spotN){stands.clear();cells.clear();Log("figures: incomplete placements");return;}
 }else{Log("figures: placements unavailable");return;}
 stands.shrink_to_fit();cells.shrink_to_fit();
 for(int k=0;k<Decor::KINDS;k++)Decor::mine[k]=of[k]>=0;ready=true;Log("figures: %u kinds of them at %u places, %u points, %u sheets",h[1],UINT(stands.size()),vertN,sheets);
}
static void basis(const Stand& s,P& x,P& y,P& z){P p;if(Knock::pose(s.spot,p,x,y,z))return;const float c=cosf(s.yaw),n=sinf(s.yaw),cp=cosf(s.pitch),sp=sinf(s.pitch);x=P{c*cp,n*cp,sp}*s.s;y=P{-n,c,0}*s.s;z=P{-c*sp,-n*sp,cp}*s.s;}
static float deep(){return std::min(1.f,std::max(0.f,(Snow::amount-.012f)/.12f));}        // how much of the snow on top lies there now
struct Near{const Stand* s;float d;};static std::vector<Near> near_;
static void gather(float reach){
 near_.clear();const float cell=Decor::CELL;
 for(auto& c:cells){
  const auto& q=Decor::cells[c.id];if(fabsf((q.x+.5f)*cell-f.cam.x)>reach+30||fabsf((q.y+.5f)*cell-f.cam.y)>reach+30)continue;
  for(UINT j=0;j<c.count;j++){const auto* live=Knock::figure(stands[c.first+j]);if(!live)continue;const Stand& s=*live;const P v=P{s.x,s.y,s.z}-f.cam;const float dd=v.dot(v);if(dd>reach*reach||Decor::airy(s.spot))continue;near_.push_back({&s,sqrtf(dd)});}
 }
}
static P lampOf(const Stand& s,const Figure& a){P x,y,z;basis(s,x,y,z);const bool ahead=!strncmp(a.name,"rdee",4)||!strncmp(a.name,"sleigh",6);return P{s.x,s.y,s.z}+z*(a.tall*(a.kind&2?.46f:.30f))-(ahead?y:y)*(a.kind&2?.48f:.95f);}
static void lost();
// ---------------------------------------------------------------- FusionFix
struct Inst{float a[4],b[4],c[4],d[4];};
static IDirect3DTexture9* pic[4][3]={};static IDirect3DVertexBuffer9 *vb=nullptr,*ivb=nullptr;static IDirect3DIndexBuffer9* ib=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static IDirect3DVertexShader9* vsh=nullptr;static IDirect3DPixelShader9 *psh=nullptr,*psc=nullptr;static UINT room=0,cursor=0;
// Retry transient texture, buffer and mesh failures after 1, 2, and 4 seconds.
// Each renderer generation has its own attempt budget.
struct Retry {
 int generation=0,attempts=0;DWORD due=0;
 bool take(int current,DWORD now){
  if(current!=generation){generation=current;attempts=0;}
  if(attempts>=4||(attempts&&LONG(now-due)<0))return false;
  due=now+(1000u<<attempts);++attempts;return true;
 }
};
static Retry buffers,materials;
static void lost(){for(auto& p:pic)for(auto& t:p)if(t){t->Release();t=nullptr;}for(auto b:{&vb,&ivb})if(*b){(*b)->Release();*b=nullptr;}if(ib){ib->Release();ib=nullptr;}room=cursor=0;buffers=Retry{};}
static bool stock(IDirect3DDevice9* d){           // from the file straight on to the card, again after a device reset
 if(vb&&ib&&pic[0][0])return true;if(!buffers.take(life,GetTickCount()))return false;
 static const char* part[3]={"a","n","m"};char name[16];for(UINT k=0;k<sheets;k++)for(int i=0;i<3;i++)if(!pic[k][i]){sprintf_s(name,"fig%u_%s.dds",k,part[i]);pic[k][i]=readDDS(d,name,true);if(!pic[k][i]){Log("figures: %s missing",name);return false;}}
 FILE* fp=open("figures.bin");void* to=nullptr;const UINT vs_=vertN*sizeof(Vert),is_=faceN*2;bool ok=fp&&SUCCEEDED(Raw::of(d)->CreateVertexBuffer(vs_,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb,nullptr))&&SUCCEEDED(Raw::of(d)->CreateIndexBuffer(is_,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr));
 auto pour=[&](long at,UINT n,void* o){BYTE b[16384];if(fseek(fp,at,SEEK_SET))return false;for(UINT i=0;i<n;){const UINT k=std::min(16384u,n-i);if(fread(b,1,k,fp)!=k)return false;memcpy((BYTE*)o+i,b,k);i+=k;}return true;};
 if(ok&&SUCCEEDED(vb->Lock(0,vs_,&to,0))){ok=pour(vertAt,vs_,to);vb->Unlock();if(ok&&SUCCEEDED(ib->Lock(0,is_,&to,0))){ok=pour(faceAt,is_,to);ib->Unlock();}else ok=false;}else ok=false;
 if(fp)fclose(fp);if(!ok){const Retry left=buffers;lost();buffers=left;}Log("figures: on the card %d (%u KB)",ok,(vs_+is_)/1024);return ok;
}
static bool program(IDirect3DDevice9* d){
 static int tried=0;if(vsh&&psh&&psc&&decl)return stock(d);if(tried==life)return false;tried=life;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* v=R"(
 row_major float4x4 VP:register(c0);float4 eye:register(c4);float4 mid:register(c8);float4 wide:register(c9);
 struct In{float4 p:POSITION;float4 n:NORMAL;float4 t:TANGENT;float2 uv:TEXCOORD0;float4 a:TEXCOORD1;float4 b:TEXCOORD2;float4 c:TEXCOORD3;float4 d:TEXCOORD4;};
 struct Out{float4 p:POSITION;float2 uv:TEXCOORD0;float4 w:TEXCOORD1;float4 n:TEXCOORD2;float4 t:TEXCOORD3;float4 q:TEXCOORD4;float4 o:TEXCOORD5;};
 Out main(In i){
  Out o;float3 p=mid.xyz+wide.xyz*i.p.xyz;p.z-=i.p.w*.1*(1-i.d.x);float3 n=(i.n.xyz*255-128)/127,t=(i.t.xyz*255-128)/127;float3 w=float3(dot(i.a,float4(p,1)),dot(i.b,float4(p,1)),dot(i.c,float4(p,1)));
  o.n.xyz=normalize(float3(dot(i.a.xyz,n),dot(i.b.xyz,n),dot(i.c.xyz,n)));o.t=float4(normalize(float3(dot(i.a.xyz,t),dot(i.b.xyz,t),dot(i.c.xyz,t))),i.t.w>.5?1:-1);
  o.p=mul(float4(w,1),VP);o.w=float4(w,length(w-eye.xyz));o.uv=i.uv*.5+.5;o.q=i.d;float4 c=mul(float4(i.a.w,i.b.w,i.c.w+mid.z,1),VP);o.n.w=c.x/max(c.w,.3)*.5+.5;o.q.w=.5-c.y/max(c.w,.3)*.5;o.o=float4(p,i.p.w);return o;})";
 // Light as on every other piece of ours (Decor.h), then what makes a material: relief, gloss of sky, sun and street lamps, plastic with a lamp inside.
 static const std::string solid=std::string(Lamps::read)+Sun::read+PropLight::read+R"(
 sampler2D skin:register(s0);sampler2D relief:register(s2);sampler2D matter:register(s3);
 float4 eye:register(c0);float4 style:register(c1);float4 kind:register(c2);float4 lampGain:register(c5);
 float hash(float3 p){p=frac(p*.3183+.1);p*=17;return frac(p.x*p.y*p.z*(p.x+p.y+p.z));}
 float grain(float3 x){float3 i=floor(x),f=frac(x);f=f*f*(3-2*f);return lerp(lerp(lerp(hash(i),hash(i+float3(1,0,0)),f.x),lerp(hash(i+float3(0,1,0)),hash(i+float3(1,1,0)),f.x),f.y),lerp(lerp(hash(i+float3(0,0,1)),hash(i+float3(1,0,1)),f.x),lerp(hash(i+float3(0,1,1)),hash(i+1),f.x),f.y),f.z);}
 float4 main(float2 uv:TEXCOORD0,float4 w:TEXCOORD1,float4 n0:TEXCOORD2,float4 t0:TEXCOORD3,float4 q:TEXCOORD4,float4 own:TEXCOORD5):COLOR0{
  float3 alb=tex2D(skin,uv).rgb;float2 g=tex2D(relief,uv).ag*2-1;float3 mt=tex2D(matter,uv).rgb;
  float night=eye.w,d=w.w;float3 v=normalize(w.xyz-eye.xyz),n=normalize(n0.xyz),t=normalize(t0.xyz-n*dot(n,t0.xyz)),b=cross(n,t)*t0.w;
  float3 m=normalize(t*g.x+b*g.y+n*sqrt(saturate(1-dot(g,g))));
  float rough=clamp(mt.r,.08,1),ao=mt.g,glow=saturate(mt.b*2-1),metal=saturate(mt.b*2.1)*(1-step(.5,mt.b));
  // dust of fresh snow in every fold that looks up, as far as it has snowed. Snowmen: their own snow, grain by grain when near
  float close=saturate(1.6-d*.22),gr=grain(own.xyz*90);float dust=saturate((m.z-.66+.36*(gr-.5))*3)*saturate(q.x*1.4)*.72*(1-kind.x)*(1-.75*glow*night);
  alb=lerp(alb,float3(.90,.925,.96),dust);rough=lerp(rough,.85,dust);metal*=1-dust;
  float white=kind.x*smoothstep(.40,.62,min(alb.r,alb.b));if(white*close>.01){float3 x=own.xyz*75;float g0=grain(x)+.5*grain(x*4);m=normalize(m+white*close*.42*float3(g0-grain(x+float3(.6,0,0))-.5*grain((x+float3(.15,0,0))*4),g0-grain(x+float3(0,.6,0))-.5*grain((x+float3(0,.15,0))*4),g0-grain(x+float3(0,0,.6))-.5*grain((x+float3(0,0,.15))*4)));}
  Incident L=arrive(w.xyz,m,n,float2(n0.w,q.w),style.y,lampGain.y,kind.x*.35);float3 light=L.diffuse;
  rough=lerp(rough,max(.12,rough*.52),metal*bounce.w);
  float hollow=lerp(ao,sqrt(ao),white);float3 o=alb*light*1.12*hollow*(1-metal);
  o+=alb*light*pow(1-saturate(-dot(m,v)),3)*saturate(rough*6-5)*(1-white)*.55;       // cloth and fur catch light along their edge
  // gloss
  float nv=saturate(-dot(m,v));float3 f0=lerp(.040,alb,metal),fr=f0+(max(1-rough,f0)-f0)*pow(1-nv,5);float3 r=reflect(v,m);
  o+=(lerp(bounce.rgb,zenith.rgb,saturate(.5+.5*r.z))+L.local*.42)*fr*ao*(1-.45*rough)*(1-white);
  float e=2/(rough*rough*rough*rough+.002);float hs=saturate(dot(m,normalize(keyDir.xyz-v)));o+=fr*(pow(hs,e)*(e+2)*.10)*L.direct*(1-white);
  float hl=saturate(dot(m,normalize(normalize(float3(-v.xy*.55,.85))-v)));o+=fr*(pow(hl,e)*(e+2)*.09)*L.local*(1-white);
  o+=white*close*step(.985,hash(floor(own.xyz*650)))*pow(saturate(dot(r,normalize(float3(frac(own.x*91)-.5,frac(own.y*83)-.5,.7)))),6)*lerp(.35,.5*dot(L.local,.33),night);
  // the lamp behind the plastic: white shell lets most through, paint only its own colour, black none; hottest where the bulb is near
  float on=q.z*lerp(.045,1,night)*style.x;float3 through=pow(saturate(alb),1.25)*float3(1,.80,.55);o=o*(1-.45*glow*on)+through*glow*on*1.22+glow*glow*glow*on*alb.g*float3(.30,.20,.10);
  return float4(finishProp(o,light,d),1);
 })";
 static const std::string cap=std::string(Lamps::read)+Sun::read+PropLight::read+R"(
 float4 eye:register(c0);float4 style:register(c1);float4 kind:register(c2);float4 lampGain:register(c5);
 float hash(float3 p){p=frac(p*.3183+.1);p*=17;return frac(p.x*p.y*p.z*(p.x+p.y+p.z));}
 float grain(float3 x){float3 i=floor(x),f=frac(x);f=f*f*(3-2*f);return lerp(lerp(lerp(hash(i),hash(i+float3(1,0,0)),f.x),lerp(hash(i+float3(0,1,0)),hash(i+float3(1,1,0)),f.x),f.y),lerp(lerp(hash(i+float3(0,0,1)),hash(i+float3(1,0,1)),f.x),lerp(hash(i+float3(0,1,1)),hash(i+1),f.x),f.y),f.z);}
 float4 main(float2 uv:TEXCOORD0,float4 w:TEXCOORD1,float4 n0:TEXCOORD2,float4 t0:TEXCOORD3,float4 q:TEXCOORD4,float4 own:TEXCOORD5):COLOR0{
  float foot=max(length(ddx(own.xyz)),length(ddy(own.xyz)));
  float micro=1-smoothstep(.30,.665,foot*210),broad=1-smoothstep(.30,.665,foot*85);
  float fringe=.5+(grain(own.xyz*210)-.5)*.6*micro+(grain(own.xyz*85)-.5)*.4*broad;
  float edge=own.w*q.x*.1-.0012-.0062*fringe;
  float alpha=saturate(.5+edge/max(.0004,1.5*fwidth(edge)));
  clip(alpha-.001);
  float night=eye.w,d=w.w,close=saturate(1.5-d*.15)*broad,nigh=saturate(1.5-d*.45)*micro;float3 v=normalize(w.xyz-eye.xyz),n=normalize(n0.xyz),x=own.xyz*70;
  float a=grain(x)+nigh*.55*grain(x*4.3);float3 m=normalize(n+close*.75*float3(a-grain(x+float3(.6,0,0))-nigh*.55*grain((x+float3(.14,0,0))*4.3),a-grain(x+float3(0,.6,0))-nigh*.55*grain((x+float3(0,.14,0))*4.3),a-grain(x+float3(0,0,.6))-nigh*.55*grain((x+float3(0,0,.14))*4.3)));
  Incident L=arrive(w.xyz,m,n,float2(n0.w,q.w),style.y,lampGain.y,kind.x*.35);float3 light=L.diffuse;
  float3 o=float3(.918,.939,.970)*light*1.12*(.86+.14*saturate(own.w*q.x*7))*(.93+.10*fringe);o+=kind.z*night*style.x*q.z*float3(.30,.17,.08)*saturate(1.2-own.w*3);       // the lit plastic shows through where the snow is thin
  o+=micro*smoothstep(.68,.94,fringe)*lerp(.22*L.visibility,.45*dot(L.local,.33),night);
  return float4(finishProp(o,light,d),alpha);
 })";
 const char* src[3]={v,solid.c_str(),cap.c_str()};bool ok=true;
 for(int i=0;i<3&&ok;i++){ID3DBlob *code=nullptr,*err=nullptr;
  if(FAILED(cc(src[i],strlen(src[i]),"figures",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&code,&err))){Log("figures shader %d: %s",i,err?(const char*)err->GetBufferPointer():"?");ok=false;if(err)err->Release();break;}
  if(err)err->Release();auto b=(const DWORD*)code->GetBufferPointer();const HRESULT r=i==0?d->CreateVertexShader(b,&vsh):d->CreatePixelShader(b,i==1?&psh:&psc);ok=SUCCEEDED(r);if(!ok)Log("figures shader %d refused %08lx",i,r);code->Release();}
 FreeLibrary(lib);
 static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_POSITION,0},{0,8,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_NORMAL,0},{0,12,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_TANGENT,0},{0,16,D3DDECLTYPE_SHORT2N,0,D3DDECLUSAGE_TEXCOORD,0},
  {1,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},{1,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,2},{1,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,3},{1,48,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,4},D3DDECL_END()};
 if(ok){const HRESULT r=d->CreateVertexDeclaration(el,&decl);ok=SUCCEEDED(r);if(!ok)Log("figures: vertex layout refused %08lx",r);}Log("figures: standard renderer ready %d",ok);return ok&&stock(d);
}
static void lamps(IDirect3DDevice9*){          // their light on the snow round them (map of Lamps.h)
 if(f.night<.03f)return;int n=0;for(auto& e:near_){if(e.d>45||n>=10)continue;const Figure& a=all[e.s->fig];const bool in=(a.kind&2)!=0;if(in?dead(*e.s):!(e.s->flags&8))continue;Lamps::put(lampOf(*e.s,a),(in?P{.95f,.62f,.36f}:P{.80f,.66f,.48f})*(.75f*std::min(1.f,f.decor)),in?4.6f:5.2f);n++;}
}
static void raster(IDirect3DDevice9* d,bool sampled){
 if(!ready||f.decor<=0||T_fig<.5f)return;const double t0=nowMs();gather(200);frames++;lamps(d);if(near_.empty()||!program(d)){spent+=nowMs()-t0;return;}
 static std::vector<Inst> flat;struct Run{UINT fig,part,at,n;};static std::vector<Run> runs;struct Want{UINT key;const Near* e;};static std::vector<Want> want;flat.clear();runs.clear();want.clear();const float snow=deep();
 for(auto& e:near_){const P v=P{e.s->x,e.s->y,e.s->z+.5f}-f.cam;const float front=v.dot(f.dir);if(front<-1.8f||(e.d>4&&(fabsf(v.dot(right))>2.4f+1.5f*std::max(front,0.f)||fabsf(v.dot(up))>2.4f+1.1f*std::max(front,0.f))))continue;
  const Figure& a=all[e.s->fig];const float k=e.d/std::max(.8f,a.tall*e.s->s);want.push_back({UINT(e.s->fig)<<3|(k<7.5f?0u:k<26?1u:2u),&e});if(snow>0&&k<70&&a.snow[0].ni)want.push_back({UINT(e.s->fig)<<3|(k<13?3u:4u),&e});}
 std::sort(want.begin(),want.end(),[](const Want& a,const Want& b){return (a.key&7)/3!=(b.key&7)/3?(a.key&7)<(b.key&7):a.key!=b.key?a.key<b.key:a.e->d<b.e->d;});
 for(auto& w:want){const Stand& s=*w.e->s;P x,y,z;basis(s,x,y,z);if(runs.empty()||runs.back().fig!=w.key>>3||runs.back().part!=(w.key&7))runs.push_back({w.key>>3,w.key&7,UINT(flat.size()),0});runs.back().n++;
  flat.push_back({{x.x,y.x,z.x,s.x},{x.y,y.y,z.y,s.y},{x.z,y.z,z.z,s.z},{snow,s.seed/255.f,dead(s)?0.f:1.f,0}});}
 const UINT need=UINT(flat.size());if(!need){spent+=nowMs()-t0;return;}
 if(need>room||!ivb){if(ivb){ivb->Release();ivb=nullptr;}cursor=0;room=std::max(512u,need*3);if(FAILED(Raw::of(d)->CreateVertexBuffer(room*sizeof(Inst),D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&ivb,nullptr))){room=0;ivb=nullptr;return;}}
 if(cursor+need>room)cursor=0;void* q=nullptr;if(FAILED(ivb->Lock(cursor*sizeof(Inst),need*sizeof(Inst),&q,cursor?D3DLOCK_NOOVERWRITE:D3DLOCK_DISCARD)))return;memcpy(q,flat.data(),need*sizeof(Inst));ivb->Unlock();
 auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};
 d->SetVertexDeclaration(decl);d->SetVertexShader(vsh);d->SetIndices(ib);rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ALPHABLENDENABLE,FALSE);rs(D3DRS_ZWRITEENABLE,TRUE);rs(D3DRS_ZENABLE,TRUE);rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);rs(D3DRS_CULLMODE,D3DCULL_NONE);
 for(int s:{0,2,3}){d->SetSamplerState(s,D3DSAMP_ADDRESSU,3);d->SetSamplerState(s,D3DSAMP_ADDRESSV,3);d->SetSamplerState(s,D3DSAMP_MINFILTER,s==0?3:2);d->SetSamplerState(s,D3DSAMP_MAGFILTER,2);d->SetSamplerState(s,D3DSAMP_MIPFILTER,2);d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(s,D3DSAMP_MAXMIPLEVEL,0);}d->SetSamplerState(0,D3DSAMP_MAXANISOTROPY,4);
 float eye[4]={f.cam.x,f.cam.y,f.cam.z,f.night},style[4]={std::min(1.f,f.decor),sampled?1.f:0.f,1.f/g_bbW,1.f/g_bbH};d->SetVertexShaderConstantF(0,vp,4);d->SetVertexShaderConstantF(4,eye,1);d->SetPixelShaderConstantF(0,eye,1);d->SetPixelShaderConstantF(1,style,1);Lamps::snow(d);PropLight::bind(d);
 UINT sheet=~0u;int side=-1;
 for(auto& r:runs){const Figure& a=all[r.fig];const Part& t=r.part<3?a.level[r.part]:a.snow[r.part-3];if(!t.ni)continue;const int now=r.part>2;
  if(now!=side){side=now;d->SetPixelShader(now?psc:psh);rs(D3DRS_ALPHABLENDENABLE,now);
   if(now){rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);}}
  if(!now&&a.sheet!=sheet){sheet=a.sheet;d->SetTexture(0,pic[sheet][0]);d->SetTexture(2,pic[sheet][1]);d->SetTexture(3,pic[sheet][2]);}
  const float shape[8]={a.mid[0],a.mid[1],a.mid[2],0,a.half[0],a.half[1],a.half[2],0},kind[4]={a.kind&1?1.f:0.f,float(now),a.kind&2?1.f:0.f,0};d->SetVertexShaderConstantF(8,shape,2);d->SetPixelShaderConstantF(2,kind,1);
  d->SetStreamSource(0,vb,0,sizeof(Vert));d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|r.n);d->SetStreamSource(1,ivb,(cursor+r.at)*sizeof(Inst),sizeof(Inst));d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);
  if(DIP_og)DIP_og(d,D3DPT_TRIANGLELIST,INT(t.v),0,t.nv,t.i,t.ni/3);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,INT(t.v),0,t.nv,t.i,t.ni/3);draws++;}
 rs(D3DRS_ALPHABLENDENABLE,FALSE);
 cursor+=need;shown+=int(need);d->SetStreamSourceFreq(0,1);d->SetStreamSourceFreq(1,1);d->SetStreamSource(1,nullptr,0,0);d->SetTexture(2,nullptr);d->SetTexture(3,nullptr);d->SetSamplerState(0,D3DSAMP_MINFILTER,2);spent+=nowMs()-t0;
}
// ---------------------------------------------------------------- RTX Remix
static remixapi_MaterialHandle skin[4]={},white=nullptr;struct Five{remixapi_MeshHandle h[5];remixapi_MeshHandle& operator[](int i){return h[i];}};static std::vector<Five> mesh;static std::vector<BYTE> built;
struct Attempts{Retry part[5];};
static std::vector<Attempts> buildTries;
static bool skins(){
 if(white&&skin[0]&&mesh.size()==all.size())return true;if(!materials.take(life,GetTickCount()))return false;
 static wchar_t file[5][5][MAX_PATH*2];static const wchar_t* part[5]={L"a",L"n",L"r",L"m",L"e"};
 for(UINT k=0;k<=sheets&&k<5;k++){
  const bool snow=k==sheets;if(snow?white:skin[k])continue;for(int i=0;i<5;i++){wchar_t n[64];if(snow)swprintf_s(n,L"VIWinter\\ground_%s.dds",part[i]);else swprintf_s(n,L"VIWinter\\fig%u_x%s.dds",k,part[i]);SnowStuff::file(file[k][i],n);}
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=file[k][2];op.metallicTexture=snow?L"":file[k][3];op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.6f;
  op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956364649470000ull+k;mi.albedoTexture=file[k][0];mi.normalTexture=file[k][1];mi.tangentTexture=L"";mi.emissiveTexture=snow?L"":file[k][4];mi.emissiveIntensity=snow?0.f:3.2f;mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=snow?1:0;
  remixapi_MaterialHandle result=nullptr;
  if(g_rx->CreateMaterial(&mi,&result)!=REMIXAPI_ERROR_CODE_SUCCESS||!result){Log("figures: material %u refused",k);return false;}
  (snow?white:skin[k])=result;
 }
 mesh.assign(all.size(),Five{});built.assign(all.size(),0);buildTries.assign(all.size(),Attempts{});Log("figures: Remix materials ready");return true;
}
static bool shape(UINT fig,int part){             // one mesh of one figure, made when it is first wanted and kept by the runtime
 const Figure& a=all[fig];const Part& t=part<3?a.level[part]:a.snow[part-3];if(!t.ni){built[fig]|=1<<part;return false;}FILE* fp=open("figures.bin");if(!fp)return false;
 std::vector<Vert> v(t.nv);std::vector<WORD> i(t.ni);bool ok=!fseek(fp,vertAt+long(t.v*sizeof(Vert)),SEEK_SET)&&fread(v.data(),sizeof(Vert),t.nv,fp)==t.nv&&!fseek(fp,faceAt+long(t.i*2),SEEK_SET)&&fread(i.data(),2,t.ni,fp)==t.ni;fclose(fp);if(!ok)return false;
 std::vector<remixapi_HardcodedVertex> w(t.nv);std::vector<uint32_t> n(t.ni);for(UINT k=0;k<t.ni;k++){if(i[k]>=t.nv)return false;n[k]=i[k];}
 for(UINT k=0;k<t.nv;k++){auto& o=w[k];o={};for(int j=0;j<3;j++){o.position[j]=a.mid[j]+a.half[j]*v[k].p[j]/32767.f;o.normal[j]=(v[k].n[j]-128)/127.f;}if(part<3){o.texcoord[0]=v[k].uv[0]/65534.f+.5f;o.texcoord[1]=v[k].uv[1]/65534.f+.5f;}else{o.texcoord[0]=o.position[0]*1.3f+o.position[2]*.4f;o.texcoord[1]=o.position[1]*1.3f+o.position[2]*.4f;}o.color=0xffffffff;}
 remixapi_MeshInfoSurfaceTriangles q={};q.vertices_values=w.data();q.vertices_count=w.size();q.indices_values=n.data();q.indices_count=n.size();q.material=part<3?skin[a.sheet]:white;
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956364649474d00ull+fig*8+part;me.surfaces_count=1;me.surfaces_values=&q;if(g_rx->CreateMesh(&me,&mesh[fig][part])!=REMIXAPI_ERROR_CODE_SUCCESS){mesh[fig][part]=nullptr;return false;}return mesh[fig][part]!=nullptr;
}
static void shine(){         // a small lamp for each that is lit, the nearest eight
 if(!g_rx->CreateLight||!g_rx->DrawLightInstance||!g_rx->DestroyLight)return;struct L{UINT id;remixapi_LightHandle h;int seen;};static std::vector<L> pool;static int turn=0;turn++;static bool dark=false;dark=f.night>(dark?.08f:.14f);
 if(dark){int n=0;for(auto& e:near_){if(n>=8||e.d>40)break;const Figure& a=all[e.s->fig];const bool in=(a.kind&2)!=0;if(in?dead(*e.s):!(e.s->flags&8))continue;n++;L* hit=nullptr;for(auto& l:pool)if(l.id==e.s->spot)hit=&l;
  if(!hit){const P p=lampOf(*e.s,a);remixapi_LightInfoSphereEXT q={};q.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO_SPHERE_EXT;q.position={p.x,p.y,p.z};q.radius=in?.14f:.06f;q.volumetricRadianceScale=.05f;remixapi_LightInfo li={};li.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO;li.pNext=&q;li.hash=0x4956364649000000ull+e.s->spot;const float k=in?3.2f:22.f;li.radiance={k,k*.66f,k*.40f};li.isDynamic=1;L l={e.s->spot,nullptr,turn};if(g_rx->CreateLight(&li,&l.h)!=REMIXAPI_ERROR_CODE_SUCCESS||!l.h)continue;pool.push_back(l);hit=&pool.back();}
  hit->seen=turn;g_rx->DrawLightInstance(hit->h);}}
 for(size_t i=0;i<pool.size();)if(turn-pool[i].seen>30){g_rx->DestroyLight(pool[i].h);pool[i]=pool.back();pool.pop_back();}else i++;
}
static void makeOne(UINT fig,int part,int& makes){
 if(makes||mesh[fig][part]||(built[fig]>>part&1))return;
 if(!buildTries[fig].part[part].take(life,GetTickCount()))return;
 ++makes;
 if(shape(fig,part))built[fig]|=1<<part;
}
static void trace(){
 if(!ready||f.decor<=0||T_fig<.5f)return;const double t0=nowMs();frames++;static P at={1e9f,0,0};static int step=0;static UINT rev=0;if(Knock::figureMotion||rev!=Knock::epoch||(at-f.cam).len()>1.5f||++step>90){rev=Knock::epoch;at=f.cam;step=0;gather(130);std::sort(near_.begin(),near_.end(),[](const Near& a,const Near& b){return a.d<b.d;});}
 if(near_.empty()||!skins()){spent+=nowMs()-t0;return;}int makes=0;const bool snow=deep()>.35f;const float dark=ceilf(f.night*16)/16;
 for(auto& e:near_){const Stand& s=*e.s;const Figure& a=all[s.fig];const P v=P{s.x,s.y,s.z}-f.cam;if(e.d>24&&v.dot(f.dir)<-4)continue;int l=e.d<18?0:e.d<48?1:2;P x,y,z;basis(s,x,y,z);
  for(int k=0;k<2;k++){int p=k?(e.d<24?3:4):l;if(k&&(!snow||e.d>60||!a.snow[0].ni))continue;makeOne(s.fig,p,makes);
   if(!mesh[s.fig][p]){p=-1;for(int j=k?3:0;j<(k?5:3);j++)if(mesh[s.fig][j])p=j;if(p<0)continue;}
   remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestCompareOp=7;bl.srcColorBlendFactor=1;bl.srcAlphaBlendFactor=1;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
   remixapi_InstanceInfoD3DOverridesEXT ov={};if(!k){ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;ov.modifierFlags=1;ov.emissiveScale=dead(s)?0.f:(.045f+.955f*dark)*std::min(1.f,f.decor);bl.pNext=&ov;}
   remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=mesh[s.fig][p];ob.doubleSided=TRUE;auto& t=ob.transform.matrix;const P c[3]={x,y,z};for(int j=0;j<3;j++){t[0][j]=c[j].x;t[1][j]=c[j].y;t[2][j]=c[j].z;}t[0][3]=s.x;t[1][3]=s.y;t[2][3]=s.z;
   Keep::now=!Knock::moved(s.spot);if(!Keep::put(ob,bl,ov.sType?&ov:nullptr))g_rx->DrawInstance(&ob);Keep::now=false;draws++;}
  shown++;}
 shine();spent+=nowMs()-t0;
}
static void report(){if(!frames)return;Log("figures: %.3f ms a frame, %d near, %d draws",spent/frames,shown/frames,draws/frames);spent=0;frames=shown=draws=0;}
}
