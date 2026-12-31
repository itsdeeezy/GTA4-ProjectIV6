// Window frost. Ice grows on cold glass from the frame inwards, as branching needles, and melts back the same way once the cabin
// is warm. All glass of a car is one mesh (tools/winter/bakeGlass.py), made anew only when the ice has moved a step or a window goes.
namespace Rime {
struct Vert{short x,y,z;unsigned char e,o;signed char n[4];short u,v;};static_assert(sizeof(Vert)==16);
constexpr int STEPS=12;
struct Pane{int window;float wide;std::vector<Vert> v;std::vector<unsigned short> t;};
struct Model{std::vector<Pane> panes;UINT used=0;};
struct Sheet{std::shared_ptr<const Dents::Table> bent;UINT dent=0;Coat::Stay stay;UINT model=0;int key=-1,path=0,f0=-1,f1=-1,hot=-1;UINT seen=0,asked=0,odd=0;float last=0;Coat::Car mesh;Calm calm;int from=0;UINT wish=0;float near1=0;};struct Draw{Sheet* s;P o,a,b,z;float frost,screen;};
static std::unordered_map<UINT,long> where;static std::unordered_map<UINT,Model> models;static std::unordered_map<int,Sheet> sheets;static std::vector<Draw> queue;
static FILE* file=nullptr;static bool tried=false,wasRx=false;static int budget=0,drawn=0,made=0;static volatile int held=0;static remixapi_MaterialHandle ice=nullptr;
static IDirect3DTexture9* needles=nullptr;static IDirect3DPixelShader9* ps=nullptr;
static void index(){
 if(tried)return;tried=true;file=open("glass.bin");if(!file)return;UINT h[2]={};bool ok=fread(h,4,2,file)==2&&h[0]==0x314c4749&&h[1]<1024;
 for(UINT i=0;ok&&i<h[1];i++){UINT c[2];const long at=ftell(file);ok=fread(c,4,2,file)==2&&c[1]&&c[1]<65;
  if(ok&&c[1]==64){UINT o=0;ok=fread(&o,4,1,file)==1&&where.count(o);if(ok)where[c[0]]=where[o];continue;}      // built like that one
  for(UINT j=0;ok&&j<c[1];j++){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;ok=fread(&p,12,1,file)==1&&p.nv&&p.ni%3==0&&p.ni<200000&&!fseek(file,long(p.nv)*16+long(p.ni+(p.ni&1))*2,SEEK_CUR);}
  if(ok)where[c[0]]=at;}
 if(!ok)where.clear();Log("window frost: %u cars, ready %d",UINT(where.size()),ok);
}
static std::mutex shelf;       // the ice is made on another thread, and Grime.h looks up the same glass: whoever calls model() holds this until the panes are copied
static Model* model(UINT id){
 if(!tried)index();auto m=models.find(id);if(m!=models.end()){m->second.used=Coat::tick;return &m->second;}
 auto w=where.find(id);if(w==where.end())return nullptr;
 if(models.size()>=14){auto old=models.begin();for(auto k=models.begin();k!=models.end();++k)if(k->second.used<old->second.used)old=k;if(!Beside::on()&&Coat::tick-old->second.used<30)return nullptr;models.erase(old);}
 UINT c[2];if(fseek(file,w->second,SEEK_SET)||fread(c,4,2,file)!=2){where.erase(w);return nullptr;}
 Model& out=models[id];out.used=Coat::tick;out.panes.resize(c[1]);held=int(models.size());
 for(auto& q:out.panes){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;bool ok=fread(&p,12,1,file)==1;
  if(ok){q.window=p.w;q.wide=p.wide;q.v.resize(p.nv);q.t.resize(p.ni+(p.ni&1));ok=fread(q.v.data(),16,p.nv,file)==p.nv&&fread(q.t.data(),2,q.t.size(),file)==q.t.size();q.t.resize(p.ni);for(auto t:q.t)ok&=t<p.nv;}
  if(!ok){models.erase(id);where.erase(id);return nullptr;}}
 return &out;
}
static bool material(){static bool once=false;if(!once){once=true;ice=Film::make(L"VIWinter\\panes_a.dds",L"VIWinter\\panes_e.dds",0x4956365249454d46ull,.40f,.42f);}return ice!=nullptr;}
// One pane. The ice is one connected film that starts at the bottom edge and the frame and closes over the glass from there (step 0..12);
// melting runs the same way back. Thick ragged ice is only a finger wide, along the frame. wires 0..10: a heated rear window of a running
// car clears along its wires (order and widths from film): first the strip at the end where the wires meet, then the middle lines, then one after
// the other upwards, the lower half last. A line stops at a third to half of the spacing; what is left goes with the ice. The rim stays longest.
static void pour(std::vector<Coat::Out>& V,std::vector<UINT>& F,const Pane& p,int step,int car,int wires,bool rx,const void* blades=nullptr,float swept=0){
 const float A=step/float(STEPS);const UINT first=UINT(V.size());
 float lo=9,hi=-9;for(auto& q:p.v){lo=std::min(lo,q.z*.00025f);hi=std::max(hi,q.z*.00025f);}const float tall=std::max(.05f,hi-lo);
 // Its own piece of ice for every pane of every car: another spot, and the feathers lean another way.
 UINT h=UINT(p.v.size())*2654435761u^UINT(p.window+1)*0x9e3779b1u^UINT(p.wide*8192)*0x85ebca6bu^UINT(car)*0x27d4eb2fu;h^=h>>15;h*=0x2c1b3c6du;h^=h>>13;
 // One of the eight windows of panes.dds, either way round. A small pane shows a corner of it: the crystals keep their size.
 P lo3={9,9,9},hi3={-9,-9,-9};for(auto& q:p.v){const P w={q.x*.00025f,q.y*.00025f,q.z*.00025f};lo3={std::min(lo3.x,w.x),std::min(lo3.y,w.y),0};hi3={std::max(hi3.x,w.x),std::max(hi3.y,w.y),0};}
 const bool lying=hi3.y-lo3.y>hi3.x-lo3.x;const float from0=lying?lo3.y:lo3.x,wide0=std::max(.05f,lying?hi3.y-lo3.y:hi3.x-lo3.x),shareU=std::min(1.f,wide0/.74f)*.492f,shareV=std::min(1.f,tall/.36f)*.242f;const bool flip=h>>31,left=h>>30&1;
 const int cell=blades?(h>>20&1)*3:h>>20&7;const float cu=(cell&1)*.5f+.004f+(left==flip?.492f-shareU:0.f),cv=(cell>>1)*.25f+.004f+(.242f-shareV);
 auto spotU=[&](P at){const float w=((lying?at.y:at.x)-from0)/wide0;return cu+(flip?1-w:w)*shareU;};auto spotV=[&](P at){return cv+(hi-at.z)/tall*shareV;};
 const float off=(h&255)*.37f;
 // How far a spot is from where ice begins: the bottom counts for less than the frame, so the film climbs up the glass.
 const bool roof=!blades&&!wires&&(h>>27&3)==1;      // one pane in four freezes from the top
 auto from=[&](float e,float z){const float up=(roof?hi-z:z-lo)/tall*(p.wide*1.15f)+.004f,in=e*1.12f;return up*in/(up+in)*1.25f+.35f*std::min(up,in);};
 const float turn=((h>>5)&255)/255.f*6.2832f,push=(blades||wires?.25f:1.05f)*(.15f+.85f*((h>>13)&63)/63.f),wild=blades||wires?.20f:.20f+.75f*((h>>7)&63)/63.f,coarse=blades||wires?1.f:.45f+.9f*((h>>21)&31)/31.f,pu=cosf(turn),pv=sinf(turn),more=blades?1.f:.72f+.56f*((h>>19)&63)/63.f;P mid0={0,0,0};for(auto& q:p.v)mid0=mid0+P{q.x*.00025f,q.y*.00025f,q.z*.00025f};mid0=mid0*(1.f/std::max<size_t>(1,p.v.size()));
 auto tilt=[&](P at){return std::max(.25f,1+push*((fabsf(at.y-mid0.y)>fabsf(at.x-mid0.x)*.4f?at.y-mid0.y:at.x-mid0.x)/std::max(.15f,p.wide*1.6f)*pu+(at.z-mid0.z)/std::max(.12f,.5f*tall)*pv));};
 float far1=.02f;for(auto& q:p.v)far1=std::max(far1,from(q.e*.004f,q.z*.00025f));
 const float front=A*A*(3-2*A)*(far1*1.10f+.09f)*(A>.97f?std::max(1.f,more):more);
 // The blades take the ice off as far as they reach. The last hand's width before the edge of their arc they only thin: smears and frost stay there.
 // The corners of the small triangles along the arc belong to six of them each: asked once, kept by their exact place.
 struct Known{P p;float e,open,cover;UINT mark;};static std::vector<Known> known(8192);static UINT mark=0;const bool keeps=blades&&T_panes>.5f;if(++mark==0){for(auto& k:known)k.mark=0;mark=1;}const UINT now=mark;
 auto slot=[&](P at)->Known&{UINT b[3];memcpy(b,&at,12);UINT q=b[0]*2654435761u^b[1]*0x9e3779b1u^b[2]*0x85ebca6bu;q^=q>>15;Known& k=known[q&8191];if(k.mark!=now||memcmp(&k.p,&at,12)){k.p=at;k.mark=now;k.open=k.cover=-1;k.e=-1;}return k;};
 auto openAt=[&](P at)->float{if(!blades)return 1.f;const float r=Coat::bladeField(blades,at,swept)+.012f*Coat::grit(at.x*21+3,at.z*21)+.007f*Coat::grit(at.x*55,at.z*55+7);return .62f*Coat::ease((r+.085f)/.075f)+.38f*Coat::ease((r+.012f)/.03f);};
 auto open=[&](P at)->float{if(!keeps)return openAt(at);Known& k=slot(at);if(k.open<0)k.open=openAt(at);return k.open;};
 auto coverAt=[&](P at,float e)->float{const float cut=open(at);if(cut<.004f)return 0;
  const float s=(at.y+at.x*.4f)*5.5f+off,t=(at.z+at.x*.3f)*5.5f-off,lump=Coat::grit(s*coarse,t*coarse),fine=Coat::grit(s*2.6f+5,t*2.6f);
  // FusionFix stores the whole growth curve. Pane ice and the swept
  // windscreen get independent, continuous levels at draw time.
  if(!rx)return sat(more*1.34f*(1+.30f*wild*lump)*cut/2.5f);
  // RTX: the front closes over a hand's width. Narrower than the corners of the glass lie apart it drew their triangles, a saw along every window (Snow1307 s21, s26).
  return Coat::ease((front*(1+wild*lump*.6f)-from(e,at.z)*(A>.97f?1.f:tilt(at)))/(.115f+.10f*A)+.18f)*(.55f+.45f*A)*(1-.22f*sat(e/std::max(.05f,p.wide)))*(1+.03f*lump)*cut+(blades?.55f*sat(A*2.5f)*cut*(1-cut):0.f);};
 auto cover=[&](P at,float e)->float{if(!keeps)return coverAt(at,e);Known& k=slot(at);if(k.cover<0||k.e!=e){const float w=coverAt(at,e);k.cover=w;k.e=e;}return k.cover;};
 auto put=[&](P at,P n,float u,float v,float a,float edgeDist){Coat::Out o;o.p=at;o.n=n;o.c=rx?Film::tint(1,a):col(p.window==0?1.f:0.f,Coat::ease(1-edgeDist/.055f)*open(at),0,sat(a));o.u=u;o.v=v;V.push_back(o);return UINT(V.size()-1);};
 for(auto& q:p.v){const P at={q.x*.00025f,q.y*.00025f,q.z*.00025f};put(at,P{q.n[0]/127.f,q.n[1]/127.f,q.n[2]/127.f}.unit(),spotU(at),spotV(at),cover(at,q.e*.004f),q.e*.004f);}
 auto edge=[&](UINT i){return p.v[i].e*.004f;};
 if(blades){        // finer where the arc's edge runs
  struct Pt{P p,n;float u,v,e;};auto tri=[&](auto& self,const Pt& a,const Pt& b,const Pt& c,int deep)->void{
   const Pt* q[3]={&a,&b,&c};int k=0;float far2=0;for(int i=0;i<3;i++){const P d=q[(i+1)%3]->p-q[i]->p;const float l=d.dot(d);if(l>far2){far2=l;k=i;}}
   if(deep<8&&far2>.020f*.020f){const float r=Coat::bladeField(blades,(a.p+b.p+c.p)*(1/3.f),swept);if(r>-.11f-sqrtf(far2)*.6f&&r<.03f+sqrtf(far2)*.6f){const Pt &x=*q[k],&y=*q[(k+1)%3],&z=*q[(k+2)%3];const Pt m={(x.p+y.p)*.5f,x.n,(x.u+y.u)*.5f,(x.v+y.v)*.5f,(x.e+y.e)*.5f};self(self,x,m,z,deep+1);self(self,m,y,z,deep+1);return;}}
   float w[3];for(int i=0;i<3;i++)w[i]=cover(q[i]->p,q[i]->e);for(int i=0;i<3;i++)F.push_back(put(q[i]->p,q[i]->n,q[i]->u,q[i]->v,w[i],q[i]->e));};
  for(size_t t=0;t+2<p.t.size();t+=3){Pt c[3];for(int k=0;k<3;k++){const auto& o=V[first+p.t[t+k]];c[k]={o.p,o.n,o.u,o.v,edge(p.t[t+k])};}tri(tri,c[0],c[1],c[2],0);}
 }else if(wires<=0){for(UINT i:p.t)F.push_back(first+i);}
 else{
  // The glass is cut at every wire and halfway between two of them; then both sides draw back from the wire.
  float slope=0;for(auto& q:p.v)slope+=fabsf(q.n[2]/127.f);slope/=p.v.size();const float gap=std::max(.010f,.032f*sqrtf(std::max(.05f,1-slope*slope))),P0=lo+.6f*gap;const float T=wires*.1f;
  float bus=-9;for(auto& q:p.v)bus=std::max(bus,q.x*.00025f);
  struct Pt{P p,n;float u,v,e;};static std::vector<Pt> poly,part;
  for(size_t t=0;t+2<p.t.size();t+=3){
   Pt c[3];float a=9,b=-9;for(int k=0;k<3;k++){const auto& q=p.v[p.t[t+k]];const auto& o=V[first+p.t[t+k]];c[k]={o.p,o.n,o.u,o.v,edge(p.t[t+k])};a=std::min(a,o.p.z);b=std::max(b,o.p.z);(void)q;}
   const int i0=int(floorf((a-P0)/gap*2)),i1=int(floorf((b-P0)/gap*2-1e-4f));
   for(int i=i0;i<=i1;i++){
    poly.assign(c,c+3);for(int s=0;s<2;s++){const float z=P0+(i+s)*gap*.5f,sg=s?-1.f:1.f;part.clear();for(size_t k=0;k<poly.size();k++){const Pt &x=poly[k],&y=poly[(k+1)%poly.size()];const float d0=(x.p.z-z)*sg,d1=(y.p.z-z)*sg;if(d0>=0)part.push_back(x);
      if((d0<0)!=(d1<0)){const float w=d0/(d0-d1);part.push_back({x.p+(y.p-x.p)*w,x.n,x.u+(y.u-x.u)*w,x.v+(y.v-x.v)*w,x.e+(y.e-x.e)*w});}}poly.swap(part);if(poly.size()<3)break;}
    if(poly.size()<3)continue;const int wire=(i+1)>>1;const float zw=P0+wire*gap;      // the nearest wire: the lower rim of an even piece, the upper of an odd one
    const float high=(zw-lo)/tall,order=(high>.45f?.12f+.42f*(high-.45f)/.55f:.56f+.26f*(.45f-high)/.45f)+.05f*hash(UINT(wire)*77u+h),most=.15f+.09f*hash(UINT(wire)*31u+h);UINT id[8];int m=0;
    for(auto& x:poly){if(m>=8)break;const float rim=sat((x.e-.022f)*22.f),w=gap*std::max(most*sat((T-order)*5.f)*(.86f+.24f*Coat::grit(x.p.x*9+wire*3.7f,off)),.5f*sat(T*7)*sat((x.p.x-bus+.085f)*40))*rim;P at=x.p;float a=cover(x.p,x.e);
     if(fabsf(at.z-zw)<gap*.05f&&w>0){at.z+=(i&1?-1.f:1.f)*w;}else if(w>=gap*.44f)a=0;id[m++]=put(at,x.n,x.u,x.v,a,x.e);}
    for(int k=1;k+1<m;k++){F.push_back(id[0]);F.push_back(id[k]);F.push_back(id[k+1]);}
   }
  }
 }
}
// FusionFix: how much ice there is comes in only when it is drawn, so cars of one model whose glass is in the same state (windows, heated wires, wipers) can lie under
// one sheet. It has a handle of its own, below nought, whose last two bits say which of four pictures it wears; a car keeps its picture for good, also when a dent or
// moving wipers give it a sheet of its own.
static int look(int car){UINT h=UINT(car)*2654435761u;return int((h^h>>15)>>7&3);}
static int common(UINT id,UINT state,int which){UINT h=id*2654435761u^state*0x9e3779b1u;h^=h>>15;h*=0x2c1b3c6du;h^=h>>13;return int(0x80000000u|(h&0x1fffffffu)<<2|UINT(which));}
template<class M> static bool stale(M& all,int handle,UINT seen){const UINT idle=Coat::tick-seen;return idle>(handle<0&&all.size()<60?2400u:240u);}
// Nearly all the work is in two panes: the windscreen under the wipers (20 to 27 ms, before RTXSPEED's repair) and the rear window with its wires (.9 ms); a step of the heat made the
// windscreen anew as well. The last ones are kept on the helper, before any dent bends them, and what lies at the same place is one corner: a fifth of it goes to the card.
struct Ready{UINT id=0,state=0,used=0;std::vector<Coat::Out> v;std::vector<UINT> t;};static std::vector<Ready> ready;static UINT asked=0;static int again=0;
static void weld(std::vector<Coat::Out>& V,std::vector<UINT>& F){
 std::vector<UINT> table(1u<<17,~0u),to(V.size());UINT n=0;
 for(UINT i=0;i<V.size();i++){const Coat::Out q=V[i];UINT b[4];memcpy(b,&q.p,12);b[3]=q.c;UINT h=b[0]*2654435761u^b[1]*0x9e3779b1u^b[2]*0x85ebca6bu^b[3]*0x27d4eb2fu;h^=h>>15;
  for(h&=table.size()-1;;h=(h+1)&(table.size()-1)){const UINT k=table[h];if(k==~0u){table[h]=n;V[n]=q;to[i]=n++;break;}const Coat::Out& o=V[k];if(!memcmp(&o.p,&q.p,12)&&o.c==q.c&&fabsf(o.u-q.u)+fabsf(o.v-q.v)<.0005f&&o.n.dot(q.n)>.985f){to[i]=k;break;}}}
 V.resize(n);size_t m=0;for(size_t t=0;t+2<F.size();t+=3){const UINT a=to[F[t]],b=to[F[t+1]],c=to[F[t+2]];if(a==b||b==c||c==a)continue;F[m++]=a;F[m++]=b;F[m++]=c;}F.resize(m);
}
static void pane(std::vector<Coat::Out>& V,std::vector<UINT>& F,const Pane& p,UINT id,int step,int which,int wires,const void* blades,int path,float swept){
 const UINT state=UINT(p.window+1)<<24|UINT(which)<<20|UINT(wires)<<8|UINT(path)<<4|1;Ready* r=nullptr;for(auto& q:ready)if(q.id==id&&q.state==state)r=&q;
 if(r)again++;else{      // windscreens whose wipers are through stay longest, a rear window goes first: it is quickly made
  auto worth=[](const Ready& q){const UINT w=q.state>>24,at=q.state>>4&15;return w==1?(at>=12?2000u:300u):0u;};if(ready.size()<16){ready.emplace_back();r=&ready.back();}else{r=&ready[0];for(auto& q:ready)if(q.used+worth(q)<r->used+worth(*r))r=&q;}
  static std::vector<Coat::Out> v;static std::vector<UINT> t;v.clear();t.clear();r->id=0;pour(v,t,p,step,which+1,wires,false,blades,swept);weld(v,t);r->v=std::vector<Coat::Out>(v.begin(),v.end());r->t=std::vector<UINT>(t.begin(),t.end());r->id=id;r->state=state;}
 r->used=++asked;const UINT first=UINT(V.size());V.insert(V.end(),r->v.begin(),r->v.end());for(UINT i:r->t)F.push_back(first+i);
}
// Beside.h: on its thread (or in place), then on the game's thread
static void cook(Beside::Job& j){
 static std::vector<Pane> glass;{std::lock_guard<std::mutex> hold(shelf);Model* m=model(j.id);if(!m){j.none=where.find(j.id)==where.end();return;}glass=m->panes;}const int seed=j.car<0?(j.car&3)+1:!j.rx&&T_carshare>.5f?look(j.car)+1:j.car;
 for(auto& p:glass){if(p.window<6&&(j.gone>>p.window&1))continue;const int step=p.window==0?j.f0:j.f1;
  if(!j.rx&&T_carshare>.5f&&step>0&&j.v.size()<40000&&(p.window==0?j.path>0:p.window==1&&j.hot>0)){const bool wiped=p.window==0;pane(j.v,j.t,p,j.id,step,(seed-1)&1,wiped?0:j.hot,wiped?j.blades:nullptr,wiped?j.path:0,j.swept);continue;}
  if(step>0&&j.v.size()+p.v.size()<60000)pour(j.v,j.t,p,step,seed,p.window==1?j.hot:0,j.rx,p.window==0&&j.path?j.blades:nullptr,j.swept);}
 if(j.bent)for(auto& v:j.v)j.bent->bend(v.p,v.n);
 if(j.rx)Film::turn(j.t,[&](UINT i){return j.v[i].p;},[&](UINT i){return j.v[i].n;});      // from outside only the side that faces the camera is drawn: the ice of the far side came through the near glass as a black saw
 j.good=true;
}
static void serve(IDirect3DDevice9* d,Beside::Job& j){
 auto it=sheets.find(j.car);if(it==sheets.end()||j.rx!=wasRx)return;Sheet& s=it->second;made++;
 if(j.none){Coat::drop(s.mesh);s.model=j.id;s.key=j.key;s.asked=0;s.dent=j.bent?j.bent->serial:0;return;}      // no glass known for this model
 if(!j.good||!Coat::hand(d,s.mesh,j.rx,j.v,j.t,j.r,j.rx?ice:nullptr))return;s.key=j.key;s.model=j.id;s.asked=0;s.dent=j.bent?j.bent->serial:0;
}
static const bool hired=(Beside::make[0]=cook,Beside::take[0]=serve,true);
// frost 0..1 for the side and rear glass, screen for the windscreen; gone = windows that are broken or stand open (bit = window)
static void add(IDirect3DDevice9* d,int car,UINT id,float frost,float screen,int gone,float heat,P o,P a,P b,P z,bool rx,const void* blades=nullptr,float swept=0){
 if(frost<.03f&&screen<.03f)return;if(rx&&!material())return;
 if(rx!=wasRx){for(auto& s:sheets){Coat::drop(s.second.mesh);s.second.key=-1;}wasRx=rx;}
 Sheet& s=sheets[car];s.seen=Coat::tick;if(s.model!=id)s.f0=s.f1=s.hot=-1;if(rx)RxDents::get(car,o,s.bent);else Dents::of(o,s.bent);const UINT dent=s.bent?s.bent->serial:0;
 const int f1=s.f1=rx?std::min(STEPS,Coat::settle(s.f1,frost*STEPS)):STEPS,f0=s.f0=rx?std::min(STEPS,Coat::settle(s.f0,screen*STEPS)):STEPS,hot=s.hot=f1>0?std::min(10,Coat::settle(s.hot,sat((heat-.12f)*1.35f)*10)):0,now=blades?int(swept*12+.99f):0;
 // Made beside the game a sheet is a frame or two old when it lies on the glass: while a blade is on its way up, it is made for where the blade will be then.
 int path=now;float way=swept;if(blades&&Beside::on()){if(swept>s.last+1e-5f){way=std::min(1.f,swept+.04f);path=int(way*12+.99f);}else if(swept>s.last-1e-3f&&s.path==now+1)path=s.path;}s.last=swept;s.path=path;
 const bool share=!rx&&T_carshare>.5f,same=share&&!dent;if(share&&path)way=path>=12?1.f:(path-.5f)/12;      // a step of the wipers is the same for all
 const int key=f1|f0<<4|(gone&63)<<8|(same&&(o-f.cam).len()>25?hot&~1:hot)<<16|path<<20;
 if(rx)s.from=0;
 if(same){
  if(s.model!=id){Coat::drop(s.mesh);s.from=0;s.key=-1;s.model=id;}      // a handle that belongs to another car now
  const int c=common(id,UINT(key),look(car));Sheet& k=sheets[c];k.seen=Coat::tick;
  if(k.key!=key||k.model!=id){
   const bool beside=Beside::on();static Beside::Job wish;Beside::Job& w=beside?wish:Beside::inlineJob;const float worth=(o-f.cam).len()+(s.from||s.mesh.ni?9.f:0.f)-.22f*(k.asked?Coat::tick-k.asked:0);
   if((beside&&(k.wish!=Coat::tick||worth<k.near1))||(!beside&&(budget>0||!k.mesh.ni))){
    k.wish=Coat::tick;k.near1=worth;w.kind=0;w.car=c;w.key=key;w.id=id;w.rx=false;w.f0=f0;w.f1=f1;w.gone=gone;w.bent=nullptr;w.hot=key>>16&15;w.path=path;w.blades=blades;w.swept=way;
    if(!beside){budget--;Beside::now(d,w);}else{if(!k.asked)k.asked=Coat::tick;w.worth=worth;Beside::order(w);}}
  }
  if(k.key==key&&k.model==id&&s.from!=c){Coat::drop(s.mesh);s.from=c;s.key=-1;}
 }else
 if(s.key!=key||s.model!=id||s.dent!=dent){
  const bool beside=Beside::on();static Beside::Job wish;Beside::Job& w=beside?wish:Beside::inlineJob;
  if(beside||budget>0||s.model!=id){
   w.kind=0;w.car=car;w.key=key;w.id=id;w.rx=rx;w.f0=f0;w.f1=f1;w.gone=gone;w.bent=s.bent;w.hot=hot;w.path=path;w.blades=blades;w.swept=way;
   if(!beside){budget--;Beside::now(d,w);}
   else{if(!s.asked)s.asked=Coat::tick;w.worth=(o-f.cam).len()+(s.mesh.ni&&s.model==id?9.f:0.f)-(path?15.f:0.f)-.22f*(Coat::tick-s.asked);Beside::order(w);}
  }
 }
 if(!same&&s.key==key&&s.model==id&&s.dent==dent)s.from=0;
 if(s.from){      // under a sheet it shares, also while its own next one is being made
  auto k=sheets.find(s.from);if(k==sheets.end()||k->second.model!=id)s.from=0;
  else{Sheet& u=k->second;u.seen=Coat::tick;if(((u.key^key)&(63<<8))==0)s.odd=0;else if(!s.odd)s.odd=Coat::tick;if(u.mesh.ni&&s.stay.keeps(u.dent,dent)&&(T_snowparts<.5f||!(key&~u.key&(63<<8)))&&(!s.odd||Coat::tick-s.odd<12))queue.push_back({&u,o,a,b,z,frost,screen});return;}
 }
 // A door opens or a pane breaks: the last sheet stays for the few frames until the next is made, or all the ice of the car would blink.
 if(((s.key^key)&(63<<8))==0)s.odd=0;else if(!s.odd)s.odd=Coat::tick;
 if(s.mesh.ni&&s.model==id&&s.stay.keeps(s.dent,dent)&&(T_snowparts<.5f||!(key&~s.key&(63<<8)))&&(!s.odd||Coat::tick-s.odd<12))queue.push_back({&s,o,a,b,z,frost,screen});
}
static void lose(){for(auto& s:sheets){Coat::lose(s.second.mesh);s.second.key=-1;}queue.clear();}
static void begin(){queue.clear();budget=2;if((Coat::tick&63)==9)for(auto i=sheets.begin();i!=sheets.end();)if(stale(sheets,i->first,i->second.seen)){Coat::drop(i->second.mesh);i=sheets.erase(i);}else ++i;}
static void placeAll(){const float glow=Film::T_ice*Film::day();for(auto& q:queue){drawn++;
 // Seen from the driver's seat ice lets the day through; Remix gives a film no light from behind, it was black in there.
 const P v=f.cam-q.o;const bool in=fabsf(v.dot(q.a))<1.05f&&fabsf(v.dot(q.b))<2.2f&&v.dot(q.z)>-.5f&&v.dot(q.z)<1.4f;Film::place(q.s->mesh.h,q.o,q.a,q.b,q.z,in?glow*T_icein:glow,q.s->calm.still(q.o,q.a,q.b,q.z),false,false,in);}}
static bool program(IDirect3DDevice9* d){
 static std::atomic<int> phase{0};static ID3DBlob* code=nullptr;static int lost=0;if(phase==3){if(ps&&needles)return true;if(!lost)lost=life;if(lost==life)return false;lost=0;phase=0;}if(phase==1||phase==4||!Coat::program(d))return false;
 if(phase==2){if(code){d->CreatePixelShader((const DWORD*)code->GetBufferPointer(),&ps);code->Release();code=nullptr;}needles=readDDS(d,"panes.dds");Log("window frost shader %p texture %p",ps,needles);phase=3;return ps&&needles;}
 phase=1;static auto compile=[]()->bool{      // beside the game, like the snow's
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 static const std::string whole=std::string(Sun::read)+R"(
 sampler2D ice:register(s0);sampler2D city:register(s1);sampler2D drops:register(s2);float4 eye:register(c0);float4 style:register(c1);float4 level:register(c2);
 float4 main(float4 c:COLOR0,float2 uv:TEXCOORD0,float3 world:TEXCOORD1,float3 n:TEXCOORD2,float2 pixel:VPOS):COLOR0{
  // t: r when the ice gets here, g its relief, a how much light it stops. f: single frozen drops, within arm's reach.
  float4 t=tex2D(ice,uv),f=tex2D(drops,uv*float2(3.8,7.6));float3 v=world-eye.xyz;float d=length(v),night=eye.w,close=saturate(1.5-d*.55);
  float amount=lerp(level.x,level.y,c.r);
  float came=c.a*2.5*smoothstep(0,1,amount)+.38*c.g*saturate(amount*3)-t.r*1.6,body=smoothstep(-.10,.36,came+(f.r-.5)*.14*close);      // its front is a haze that closes, not a cut
  float stops=(saturate((t.a*1.16+(f.r-.5)*.16*close)*body)*.94+.05)*smoothstep(.03,.16,amount)*saturate(c.a*16);
  float3 day=float3(.545,.560,.575)+.14*n.z,dark=float3(.105,.120,.150);float3 light=lerp(day,dark,night)*sunlit(world,n).rgb;float3 through=0;float2 at=(pixel+.5)*style.zw;
  if(style.y>.5){
   // Ice is milk glass: what lies behind it is smeared out, never sharp.
   for(int i=0;i<8;i++){float k=i*.785+.3;through+=tex2Dlod(city,float4(at+float2(cos(k),sin(k)*1.7)*(i%2?.008:.018),0,0)).rgb;}through*=.125;
   float3 s=(tex2D(city,at+float2(.03,.05)).rgb+tex2D(city,at+float2(-.03,.05)).rgb+tex2D(city,at+float2(.0,-.05)).rgb)*.3333;float l=dot(s,float3(.3,.55,.15));light*=1+night*1.6*clamp(l-.12,-.1,.6);light*=1+night*clamp((s-l)*float3(1,.5,1),-.05,.16);}
  float3 o=float3(.90,.93,.96)*light*(1.0+(t.g-.5)*1.15*saturate(1.25-d*.10)+(f.r-.5)*.10*close);
  float glint=frac(52.98*frac(dot(floor(uv*float2(900,1800)),float2(.0671,.00584)))),turn=frac(glint*37.7+dot(normalize(v),float3(3.1,4.7,2.3)));
  o+=smoothstep(.975,1,glint)*smoothstep(.8,1,turn)*(.34-.2*night)*saturate(1-d*.12)*body;
  o=lerp(o,float3(1,.02,.02),level.z);if(style.y<.5)return float4(o,stops);
  // Where hardly any ice is left one sees through the glass, not a smear of the street.
  float held=smoothstep(.03,.30,stops)*.97;return float4(lerp(through*.92,o,saturate(stops/max(held,.01))),held);})";const char* p=whole.c_str();
 ID3DBlob* err=nullptr;if(FAILED(cc(p,strlen(p),"rime",nullptr,nullptr,"main","ps_3_0",0,0,&code,&err)))Log("window frost shader: %s",err?(const char*)err->GetBufferPointer():"?");
 if(err)err->Release();return code!=nullptr;};
 if(Coat::direct||Brew::plenty()){phase=compile()?2:4;return program(d);}
 std::thread([]{Short::guard("shaders",[]{SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);phase=compile()?2:4;});if(phase!=2&&phase!=4)phase=4;}).detach();return false;
}
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back){
 if(queue.empty()||!program(d)||!Coat::program(d))return;      // before the snow: the snow lies on the ice
 d->SetVertexShader(Coat::vsh);d->SetPixelShader(ps);d->SetTexture(0,needles);d->SetTexture(2,Coat::fine);d->SetSamplerState(1,D3DSAMP_ADDRESSU,3);d->SetSamplerState(1,D3DSAMP_ADDRESSV,3);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 float mode[4]={0.f,1.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);d->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 for(auto& q:queue){auto& c=q.s->mesh;if(!c.vb||!c.ib)continue;P v=q.o-f.cam;float front=v.dot(f.dir);if(front<-4.8f||fabsf(v.dot(right))>4.6f+1.45f*std::max(front,0.f))continue;drawn++;
  float m[16]={q.a.x,q.a.y,q.a.z,0,q.b.x,q.b.y,q.b.z,0,q.z.x,q.z.y,q.z.z,0,q.o.x,q.o.y,q.o.z,1};Coat::carMatrix(d,m,q.o,q.a,q.b);float level[4]={q.frost,q.screen,T_carred,0};d->SetPixelShaderConstantF(2,level,1);d->SetStreamSource(0,c.vb,0,36);d->SetIndices(c.ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,c.nv,0,c.ni/3);}
 d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
static void report(){if(drawn)Log("window frost: %d cars drawn, %d rebuilt, %u kept, %u models",drawn,made,UINT(sheets.size()),UINT(held));drawn=made=0;}
}
