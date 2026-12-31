// Wind-driven snow on the upright sheet metal of cars. It comes as single grains, a few on open metal, closed where it finds
// shelter: ledges, trims, handles, door gaps, under the windows, arches, tail (tools/winter/bakeSide.py). Lamps stay clear. The side the wind comes from
// gets more. FusionFix draws it with the snow shader (FLANK), RTX gets a soft film with that grain in it and single grains where it is thick.
namespace Stuck {
using Rime::Vert;using Rime::Pane;struct Model{std::vector<Pane> panes;UINT used=0;};struct Sheet{std::shared_ptr<const Dents::Table> bent;UINT dent=0;Coat::Stay stay;UINT model=0;int key=-1,step=-1;UINT seen=0,asked=0,odd=0;P wind={0,0,0};Coat::Car mesh;Skin::Print print;float ou=0,ov=0;Calm calm;int from=0;UINT wish=0;float near1=0;};struct Draw{Sheet* s;P o,a,b,z;float level;};
static float amount(const Record& glass){
 const float tag=glass.b.z-floorf(glass.b.z);
 return tag>=.24f?sat((tag-.25f)*2):(int(glass.last)>>7)*.08f;
}
static std::unordered_map<UINT,long> where;static std::unordered_map<UINT,Model> models;static std::unordered_map<int,Sheet> sheets;static std::vector<Draw> queue;
static FILE* file=nullptr;static bool tried=false,wasRx=false;static int budget=0,drawn=0,made=0;static volatile int held=0;static remixapi_MaterialHandle crust=nullptr;
static void index(){
 if(tried)return;tried=true;file=open("side.bin");if(!file)return;UINT h[2]={};bool ok=fread(h,4,2,file)==2&&h[0]==0x314c4749&&h[1]<1024;
 for(UINT i=0;ok&&i<h[1];i++){UINT c[2];const long at=ftell(file);ok=fread(c,4,2,file)==2&&c[1]&&c[1]<65;
  if(ok&&c[1]==64){UINT o=0;ok=fread(&o,4,1,file)==1&&where.count(o);if(ok)where[c[0]]=where[o];continue;}      // built like that one
  for(UINT j=0;ok&&j<c[1];j++){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;ok=fread(&p,12,1,file)==1&&p.nv&&p.ni%3==0&&p.ni<200000&&!fseek(file,long(p.nv)*16+long(p.ni+(p.ni&1))*2,SEEK_CUR);}
  if(ok)where[c[0]]=at;}
 if(!ok)where.clear();Log("snow on car sides: %u vehicles, ready %d",UINT(where.size()),ok);
}
// Where a car's wheels are: the lines grime.bin has along its arches. Read once beside the loading screen (Early.h), used by RTX only.
struct Arch{float y,r,z;};static std::unordered_map<UINT,std::vector<Arch>> arches;static const std::vector<Arch>* wheels=nullptr;
static void seekArches(){
 static bool sought=false;if(sought)return;sought=true;FILE* g=open("grime.bin");if(!g)return;UINT h[2]={};bool ok=fread(h,4,2,g)==2&&h[0]==0x314c4749&&h[1]<1024;static std::vector<Vert> v;
 for(UINT i=0;ok&&i<h[1];i++){UINT c[2];ok=fread(c,4,2,g)==2&&c[1]&&c[1]<65;
  if(ok&&c[1]==64){UINT o=0;ok=fread(&o,4,1,g)==1;auto k=arches.find(o);if(ok&&k!=arches.end()){const auto same=k->second;arches[c[0]]=same;}continue;}
  for(UINT j=0;ok&&j<c[1];j++){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;ok=fread(&p,12,1,g)==1&&p.nv&&p.ni<300000;if(!ok)break;const long rest=long(p.ni+(p.ni&1))*2;
   if(p.w<30||p.w>39){ok=!fseek(g,long(p.nv)*16+rest,SEEK_CUR);continue;}
   v.resize(p.nv);ok=fread(v.data(),16,p.nv,g)==p.nv&&!fseek(g,rest,SEEK_CUR);if(!ok||v[0].x>0)continue;      // both sides are alike
   float y0=99,y1=-99,z1=-99;for(auto& q:v){y0=std::min(y0,q.y*.00025f);y1=std::max(y1,q.y*.00025f);z1=std::max(z1,q.z*.00025f);}const float r=(y1-y0)*.5f;if(r>.2f&&r<.9f)arches[c[0]].push_back({(y0+y1)*.5f,r,z1-r});}}
 fclose(g);if(!ok)arches.clear();Log("snow behind wheels: %u vehicles",UINT(arches.size()));
}
// A wheel throws its snow back and down: round the arch it lies behind the wheel, uneven, with next to nothing before and above it. The baked shelter is the
// same all round, which gave every arch an even white ring (Snow1561 s57). Away from the wheels: 1.
static float thrown(float y,float z,float hand,float finger){
 float f=1;if(wheels)for(auto& a:*wheels){const float u=(a.y-y)/a.r,v=(z-a.z)/a.r,d=u*u+v*v;if(d>4)continue;const float near1=1-Coat::ease((sqrtf(d)-1.35f)/.65f),back=Coat::ease((u-.9f*std::max(0.f,v)+.10f)/.85f);f*=1-near1*(1-(.07f+.93f*back*sat(.55f+.8f*hand+.45f*finger)));}
 return f;
}
static Model* model(UINT id){
 if(!tried)index();auto m=models.find(id);if(m!=models.end()){m->second.used=Coat::tick;return &m->second;}
 auto w=where.find(id);if(w==where.end())return nullptr;
 if(models.size()>=3){auto old=models.begin();for(auto k=models.begin();k!=models.end();++k)if(k->second.used<old->second.used)old=k;models.erase(old);}
 UINT c[2];if(fseek(file,w->second,SEEK_SET)||fread(c,4,2,file)!=2){where.erase(w);return nullptr;}
 Model& out=models[id];out.used=Coat::tick;out.panes.resize(c[1]);held=int(models.size());
 for(auto& q:out.panes){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;bool ok=fread(&p,12,1,file)==1;
  if(ok){q.window=p.w;q.wide=p.wide;q.v.resize(p.nv);q.t.resize(p.ni+(p.ni&1));ok=fread(q.v.data(),16,p.nv,file)==p.nv&&fread(q.t.data(),2,q.t.size(),file)==q.t.size();q.t.resize(p.ni);for(auto t:q.t)ok&=t<p.nv;}
  if(!ok){models.erase(id);where.erase(id);return nullptr;}}
 return &out;
}
static bool material(){static bool once=false;if(!once){once=true;crust=Film::make(L"VIWinter\\stuck_a.dds",L"VIWinter\\stuck_e.dds",0x4956365354554b31ull,.40f,.85f);}return crust!=nullptr;}
static const bool lent=(Coat::dustFilm=[]()->remixapi_MaterialHandle{return material()?crust:nullptr;},true);
// What the sides look like from afar, in patches of 4.5 x 2.5 cm: how much metal there is, how far it leans back and which way it faces, evened out along the
// car by a hand's width. Across the gaps between doors too: read corner by corner, the turned lips of two doors made the snow end in a ruled line there.
struct Patch{float big,up,x,y;};static std::vector<Patch> patches;static float foot=0,belt=0,py0=0,pz0=0;static int pny=0,pnz=0;
static void survey(const Model& m){
 float y1=-99,z1=-99;py0=pz0=99;for(auto& p:m.panes)for(auto& v:p.v){py0=std::min(py0,v.y*.00025f);y1=std::max(y1,v.y*.00025f);pz0=std::min(pz0,v.z*.00025f);z1=std::max(z1,v.z*.00025f);}
 pny=std::min(400,std::max(2,int((y1-py0)/.045f)+2));pnz=std::min(120,std::max(2,int((z1-pz0)/.025f)+2));static std::vector<Patch> raw;raw.assign(size_t(2*pny*pnz),Patch{0,0,0,0});patches.assign(raw.size(),Patch{0,0,0,0});
 for(auto& p:m.panes)for(size_t t=0;t+2<p.t.size();t+=3){const Vert *c[3]={&p.v[p.t[t]],&p.v[p.t[t+1]],&p.v[p.t[t+2]]};P at[3],n={0,0,0};for(int k=0;k<3;k++){at[k]={c[k]->x*.00025f,c[k]->y*.00025f,c[k]->z*.00025f};n=n+P{c[k]->n[0]/381.f,c[k]->n[1]/381.f,c[k]->n[2]/381.f};}
  const float big=(at[1]-at[0]).cross(at[2]-at[0]).len();const int cuts=big>.02f?6:big>.004f?3:1;      // a large triangle counts wherever it reaches
  for(int i=0;i<cuts;i++)for(int j=0;j<cuts-i;j++){const float u=(i+.333f)/cuts,w=(j+.333f)/cuts;const P o=at[0]*(1-u-w)+at[1]*u+at[2]*w;const int y=int((o.y-py0)/.045f),z=int((o.z-pz0)/.025f);if(y<0||z<0||y>=pny||z>=pnz)continue;auto& b=raw[size_t((o.x<0?0:pny*pnz)+z*pny+y)];b.big+=big;b.up+=big*std::max(0.f,n.z);b.x+=big*n.x;b.y+=big*n.y;}}
 float way[8];for(int k=0;k<8;k++)way[k]=expf(-(k*.315f)*(k*.315f));
 for(int s=0;s<2*pnz;s++)for(int y=0;y<pny;y++){auto& o=patches[size_t(s*pny+y)];for(int k=-7;k<8;k++){if(y+k<0||y+k>=pny)continue;const auto& i=raw[size_t(s*pny+y+k)];const float g=way[k<0?-k:k];o.big+=g*i.big;o.up+=g*i.up;o.x+=g*i.x;o.y+=g*i.y;}}
 // The baked height is a share of every single piece's own height: read that way the snow ended lower on one door than on the next.
 float n=0;foot=belt=0;for(auto& p:m.panes){const Vert *a=nullptr,*b=nullptr;for(auto& v:p.v)if(v.o>8&&v.o<247){if(!a||v.o<a->o)a=&v;if(!b||v.o>b->o)b=&v;}if(!a||b->o-a->o<40)continue;const float h=(a->z-b->z)*.00025f*255/(b->o-a->o);if(h<.1f||h>1.5f)continue;foot+=(a->z*.00025f-h*(1-a->o/255.f))*p.v.size();belt+=h*p.v.size();n+=p.v.size();}
 if(n>0){foot/=n;belt/=n;}
}
constexpr float HOLD=.94f;      // RTX: how much of the metal the film hides where it is closed
static void pour(std::vector<Coat::Out>& V,std::vector<UINT>& F,const Pane& p,float level,P wind,int car,bool rx){
 auto lot=[&](int k){return Frost::hash(UINT(car)*977u+UINT(k)*7919u+5u);};const float off=lot(1)*37.f,offV=lot(2)*11.f,open=.55f+.9f*lot(3),lean=(lot(4)-.5f)*.7f;static std::vector<UINT> to;to.assign(p.v.size()*3,~0u);
 // A shoulder that leans back holds more. It counts for the hand's width of upright metal under it too, here more and there less: cut off at the crease,
 // the snow ended in a ruled line.
 static std::vector<P> hold;hold.resize(p.v.size());      // x, y: which way the side faces here, z: how far it leans back
 for(size_t i=0;i<p.v.size();i++){const Vert& m=p.v[i];const float y=m.y*.00025f,z=m.z*.00025f,down=.055f+.085f*sat(.5f+.8f*Coat::grit(y*2.7f+off,offV)+.4f*Coat::grit(y*7.1f,off+3)),fy=std::max(0.f,std::min(pny-1.001f,(y-py0)/.045f-.5f));const int j=int(fy),k0=int((z-.03f-pz0)/.025f),side=m.x<0?0:pny*pnz;const float t=fy-j;Patch s={1e-9f,0,0,0};
  for(int k=std::max(0,k0);k<std::min(pnz,k0+15);k++){const float dz=(pz0+(k+.5f)*.025f-z)/down,g=expf(-dz*dz);const Patch &a=patches[size_t(side+k*pny+j)],&b=patches[size_t(side+k*pny+j+1)];s.big+=g*(a.big*(1-t)+b.big*t);s.up+=g*(a.up*(1-t)+b.up*t);s.x+=g*(a.x*(1-t)+b.x*t);s.y+=g*(a.y*(1-t)+b.y*t);}
  hold[i]=s.big>1e-7f?P{s.x/s.big,s.y/s.big,s.up/s.big}:P{m.n[0]/127.f,m.n[1]/127.f,std::max(0,int(m.n[2]))/127.f};}
 // How much powder is held at a corner when it snows hard. Open metal: next to nothing in the lee, a thin even dusting to windward. Shelter (baked): closed, but
 // in patches, more on one side of the car than on the other, no two cars alike. Nothing here draws a line: the edge is made of grains.
 auto low=[&](const Vert& q){return belt>0?1-std::max(0.f,std::min(1.f,(q.z*.00025f-foot)/belt)):q.o/255.f;};
 auto held=[&](const Vert& q,P n)->float{const float y=q.y*.00025f,x=q.x*.00025f,z=q.z*.00025f,h=1-low(q),s=q.n[3]/127.f,w=n.x*wind.x+n.y*wind.y;const int sd=fabsf(n.x)>=fabsf(n.y)?(x<0?1:2):n.y<0?3:4;const float g=sd<3?y:x;
  auto side=[&](int k){return Frost::hash(UINT(car)*977u+UINT(sd*31+k)*7919u+11u);};const float o2=side(0)*41.f,o3=side(1)*29.f;
  const float broad=Coat::grit(g*1.15f+o2,z*1.6f+o3),hand=Coat::grit(g*5.1f+o3,z*6.3f+o2),finger=Coat::grit(g*16.f+o2,z*18.f+o3);
  const float bare=(.022f+.21f*powf(std::max(0.f,w+.12f),1.35f))*open*(.30f+.70f*h)*sat(rx?.78f+.22f*broad+.14f*hand:.66f+.80f*broad+.25f*hand)*(1+lean*std::max(-1.f,std::min(1.f,y*.5f)));
  const float kept=powf(s,rx?2.6f:1.35f)*(rx?.55f:1.f)*(1.15f+1.05f*side(2))*sat(rx?.74f+.26f*hand+.18f*finger+.14f*broad:.60f+.75f*hand+.40f*finger+.40f*broad)*std::max(.35f,1+.45f*w)*(.40f+.60f*sat(h*3)),shelf=.85f*std::max(0.f,n.z-.14f)*sat(.55f+.8f*hand+.5f*broad);
  return 1.55f*(bare+(rx?(kept+shelf)*thrown(y,z,hand,finger):kept+shelf))*sat((q.e*.004f+.002f)/.034f);};
 auto corner=[&](UINT i,int face)->UINT{UINT& known=to[size_t(i)*3+face];if(known!=~0u)return known;const auto& q=p.v[i];const P n=P{q.n[0]/127.f,q.n[1]/127.f,q.n[2]/127.f}.unit();const float all=held(q,hold[i]),here=rx?all*level:all*.6f,s=q.n[3]/127.f,cake=Coat::ease((here-.50f)/1.1f)*(.25f+.75f*s);Coat::Out o;
  o.p=P{q.x*.00025f,q.y*.00025f,q.z*.00025f}+n*(.0006f+.0036f*cake);o.n=n;o.u=off;o.v=offV;      // FusionFix lays the grain on from three sides itself (Coat.h FLANK)
  if(!rx)o.c=col(std::min(1.f,all/3),s,1,1);
  else{o.u+=(face==1?q.x:q.y)*.00025f;o.v+=(face==2?q.x:q.z)*.00025f;const float f=1-expf(-1.5f*here);      // a soft film, .4 m a tile; the grains on it are made in serve()
   o.u*=2.5f;o.v*=2.5f;o.c=Film::skin(.93f,HOLD*f*Coat::ease((f-.03f)*4.5f));}
  known=UINT(V.size());V.push_back(o);return known;};
 // The same topology at every load. FusionFix multiplies by the load in the shader.
 // RTX: each triangle takes the pattern from the side it faces, so nothing is drawn out where the metal turns.
 for(size_t t=0;t+2<p.t.size();t+=3){int face=0;if(rx){float n[3]={0,0,0};for(int k=0;k<3;k++)for(int a=0;a<3;a++)n[a]+=p.v[p.t[t+k]].n[a];const float x=fabsf(n[0]),y=fabsf(n[1]),z=fabsf(n[2]);face=z>1.15f*std::max(x,y)?2:y>x?1:0;}for(int k=0;k<3;k++)F.push_back(corner(p.t[t+k],face));}
}
constexpr int INPAINT=1<<30;      // FusionFix: no mesh but a picture for the car's own paint (Skin.h)
static void cook(Beside::Job& j){
 Model* m=model(j.id);if(!m){j.none=where.find(j.id)==where.end();return;}
 survey(*m);wheels=nullptr;if(j.rx){seekArches();auto a=arches.find(j.id);if(a!=arches.end())wheels=&a->second;}
 if(j.key&INPAINT){for(auto& p:m->panes)pour(j.v,j.t,p,j.level,j.wind,j.car,false);Skin::lay(j.atlas,256,j.v,j.t,4);j.v.clear();j.t.clear();j.good=true;return;}
 for(auto& p:m->panes)if(p.window==8||!(j.gone>>(p.window-8)&1))pour(j.v,j.t,p,j.level,j.wind,j.car,j.rx);
 if(j.bent)for(auto& v:j.v)j.bent->bend(v.p,v.n);
 if(j.rx&&j.key&64)Film::turn(j.t,[&](UINT i){return j.v[i].p;},[&](UINT i){return j.v[i].n;});j.good=true;
}
static void serve(IDirect3DDevice9* d,Beside::Job& j){
 auto it=sheets.find(j.car);if(it==sheets.end()||j.rx!=wasRx)return;Sheet& s=it->second;made++;
 if(j.none){Coat::drop(s.mesh);s.model=j.id;s.key=j.key;s.asked=0;s.dent=j.bent?j.bent->serial:0;return;}
 if(j.key&INPAINT){if(!j.good)return;Coat::drop(s.mesh);if(Skin::make(d,s.print,j.atlas)){s.ou=Frost::hash(UINT(j.car)*977u+7924u)*37.f;s.ov=Frost::hash(UINT(j.car)*977u+15843u)*11.f;}s.key=j.key;s.model=j.id;s.dent=j.bent?j.bent->serial:0;s.asked=0;return;}
 if(!j.good||!Coat::hand(d,s.mesh,j.rx,j.v,j.t,j.r,j.rx?crust:nullptr))return;
 if(j.rx&&j.key&64){if(s.mesh.film){Coat::grave.push_back({Coat::tick,s.mesh.film});s.mesh.film=nullptr;}}      // a part of the paint, white where it is caked
 else if(j.rx&&Coat::rim){      // RTX: thin snow is the film alone. Cut out grain by grain it was a handful of hard white dots on every arch and door; such grains lie only where it is caked.
  static std::vector<remixapi_HardcodedVertex> gv;static std::vector<UINT> gf;gv=j.r;gf.clear();static std::vector<unsigned char> has;has.assign(gv.size(),0);
  for(size_t i=0;i<gv.size();i++){const float f=std::min(1.f,(j.v[i].c>>24)/255.f/HOLD),w=Coat::ease((f-.70f)/.28f),g=.80f+.105f*w;int a=int(255*std::min(1.f,.102f/(1-.93f*f))*w+.5f);if(a<=26)a=0;has[i]=a>0;gv[i].texcoord[0]*=.76f;gv[i].texcoord[1]*=.76f;gv[i].color=(col(g*.985f,g*.993f,g,1)&0xffffffu)|UINT(a)<<24;}
  for(size_t t=0;t+2<j.t.size();t+=3)if(has[j.t[t]]||has[j.t[t+1]]||has[j.t[t+2]])for(int k=0;k<3;k++)gf.push_back(j.t[t+k]);
  if(gf.empty()){if(s.mesh.film){Coat::grave.push_back({Coat::tick,s.mesh.film});s.mesh.film=nullptr;}}else Coat::rayMesh(s.mesh.film,gv,gf.data(),gf.size(),Coat::rim);}
 s.key=j.key;s.model=j.id;s.dent=j.bent?j.bent->serial:0;s.asked=0;
}
static const bool hired=(Beside::make[1]=cook,Beside::take[1]=serve,true);
// level 0..1; gone = doors that stand open (bit = window), their snow has dropped off
static void add(IDirect3DDevice9* d,int car,UINT id,float level,int gone,P o,P a,P b,P z,bool rx,P wind={.6f,.6f,0}){
 if(level<=0)return;if(rx){Coat::rxMaterial();if(!material())return;}if(rx!=wasRx){for(auto& s:sheets){Coat::drop(s.second.mesh);s.second.key=-1;}wasRx=rx;}
 Sheet& s=sheets[car];s.seen=Coat::tick;if(rx)RxDents::get(car,o,s.bent);const UINT dent=s.bent?s.bent->serial:0;if(s.model!=id)s.step=-1;if(rx)s.step=Coat::settle(s.step,level*32);
 const bool skin=!rx&&Skin::wanted();const int key=skin?INPAINT:(rx?s.step|(Film::inPaint()?64:0):0)|(gone&508)<<6;
 if(s.model!=id&&!s.asked)s.wind=wind;      // it stuck while the car stood like this; later turns do not move it
 if(skin&&T_carshare>.5f){      // one picture for all of a model on which the snow came from the same side; its grain lies elsewhere on every car
  if(!s.from||s.model!=id){const float l=std::max(.01f,s.wind.len());s.from=Rime::common(id,0x51de0000u|UINT(std::max(0,std::min(2,int((l-.35f)/.45f+.5f))))<<3|(UINT(int(floorf(atan2f(s.wind.y,s.wind.x)/.78539816f+.5f)))&7),0);s.ou=Frost::hash(UINT(car)*977u+7924u)*37.f;s.ov=Frost::hash(UINT(car)*977u+15843u)*11.f;s.model=id;Skin::let(s.print);s.key=-1;}
  Sheet& k=sheets[s.from];k.seen=Coat::tick;
  if(k.key!=key||k.model!=id){
   const bool beside=Beside::on();static Beside::Job wish;Beside::Job& w=beside?wish:Beside::inlineJob;const float worth=(o-f.cam).len()+3-.22f*(k.asked?Coat::tick-k.asked:0);
   if((beside&&(k.wish!=Coat::tick||worth<k.near1))||(!beside&&budget>0)){
    const float l=std::max(.01f,s.wind.len()),q=.35f+.45f*std::max(0,std::min(2,int((l-.35f)/.45f+.5f))),an=.78539816f*floorf(atan2f(s.wind.y,s.wind.x)/.78539816f+.5f);
    k.wish=Coat::tick;k.near1=worth;w.kind=1;w.car=s.from;w.key=key;w.id=id;w.rx=false;w.level=level;w.gone=gone;w.bent=nullptr;w.wind={cosf(an)*q,sinf(an)*q,0};w.blades=nullptr;
    if(!beside){budget--;Beside::now(d,w);}else{if(!k.asked)k.asked=Coat::tick;w.worth=worth;Beside::order(w);}}
  }else if(k.print.t)Skin::hold(car,&k.print,level*sat((34-(o-f.cam).len())/6),s.ou,s.ov);
  return;
 }
 s.from=0;
 if(s.key!=key||s.model!=id||(rx&&s.dent!=dent)){
  const bool beside=Beside::on();static Beside::Job wish;Beside::Job& w=beside?wish:Beside::inlineJob;
  if(beside||budget>0||s.model!=id){
   w.kind=1;w.car=car;w.key=key;w.id=id;w.rx=rx;w.level=rx?(key&63)/32.f:level;w.gone=gone;w.bent=rx?s.bent:nullptr;w.wind=s.wind;w.blades=nullptr;
   if(!beside){budget--;Beside::now(d,w);}
   else{if(!s.asked)s.asked=Coat::tick;w.worth=(o-f.cam).len()+3+((s.mesh.ni||s.print.t)&&s.model==id?9.f:0.f)-.22f*(Coat::tick-s.asked);Beside::order(w);}
  }
 }
 if(skin){if(s.print.t&&s.model==id&&(s.key&INPAINT))Skin::hold(car,&s.print,level*sat((34-(o-f.cam).len())/6),s.ou,s.ov);return;}
 if(((s.key^key)&(508<<6))==0)s.odd=0;else if(!s.odd)s.odd=Coat::tick;      // as in Rime.h
 if(s.mesh.ni&&s.model==id&&s.stay.keeps(s.dent,dent)&&(T_snowparts<.5f||!(key&~s.key&(508<<6)))&&(!s.odd||Coat::tick-s.odd<12))queue.push_back({&s,o,a,b,z,level});
}
static void lose(){for(auto& s:sheets){Coat::lose(s.second.mesh);s.second.key=-1;}queue.clear();}
static void begin(){queue.clear();budget=1;if((Coat::tick&255)==77&&!Beside::on())for(auto i=models.begin();i!=models.end();)if(Coat::tick-i->second.used>200)i=models.erase(i);else ++i;
 if((Coat::tick&63)==21)for(auto i=sheets.begin();i!=sheets.end();)if(Rime::stale(sheets,i->first,i->second.seen)){Coat::drop(i->second.mesh);Skin::let(i->second.print);i=sheets.erase(i);}else ++i;}
static void placeAll(){const float glow=T_softsnow*Film::T_ice*Film::day();for(auto& q:queue){drawn++;const bool still=q.s->calm.still(q.o,q.a,q.b,q.z);Film::place(q.s->mesh.h,q.o,q.a,q.b,q.z,glow,still,false,q.s->key&64);if(q.s->mesh.film){const P ax[3]={q.a,q.b,q.z};Coat::placeOne(q.s->mesh.film,ax,q.o,true,still);}}}
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back){
 if(queue.empty()||!Coat::program(d))return;Lamps::bind(d);{float g[4]={T_lamp,T_carred,0,0};d->SetPixelShaderConstantF(7,g,1);}
 d->SetVertexShader(Coat::vsh);d->SetPixelShader(Coat::flank);d->SetTexture(0,Coat::grain?Coat::grain:tex[2]);Coat::bindDrift(d);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 float mode[4]={0.f,1.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);d->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 for(auto& q:queue){auto& c=q.s->mesh;if(!c.vb||!c.ib)continue;P v=q.o-f.cam;float front=v.dot(f.dir);if(front<-4.8f||fabsf(v.dot(right))>4.6f+1.45f*std::max(front,0.f))continue;drawn++;
  float m[16]={q.a.x,q.a.y,q.a.z,0,q.b.x,q.b.y,q.b.z,0,q.z.x,q.z.y,q.z.z,0,q.o.x,q.o.y,q.o.z,1};Coat::carMatrix(d,m,q.o,q.a,q.b);const float level[4]={q.level,0,0,0};d->SetPixelShaderConstantF(2,level,1);d->SetPixelShaderConstantF(4,m,3);d->SetStreamSource(0,c.vb,0,36);d->SetIndices(c.ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,c.nv,0,c.ni/3);}
 d->SetTexture(7,nullptr);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
static void report(){if(drawn)Log("snow on car sides: %d drawn, %d rebuilt, %u kept, %u models",drawn,made,UINT(sheets.size()),UINT(models.size()));drawn=made=0;}
}
