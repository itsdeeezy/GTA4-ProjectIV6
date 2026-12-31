// Included in Frost after Figures. Only the render thread owns bodies, collision cells and draw poses.
// The script shares one packet per tick. No game entities, references or saved state.
namespace Knock {
using Decor::Spot;
enum Type { Fixed, Cane, Deer, Pot, Snowman, Sleigh, Santa, Gift, Sign, Fence, Hanging, Sled, Tool };
struct Spec {Type type;float kg;P mid,half;};
static Spec kinds[Decor::KINDS];
// Level 0, solid pass. A separate reader never disturbs either renderer's cell cursor.
static bool measured[Decor::KINDS];
static bool measure(int k){
 if(measured[k])return true;
 const auto& t=Decor::kinds[k].part[0][0];
 static FILE* file=open("decor2.bin");
 if(!file||!t.nv||fseek(file,Decor::vertAt+long(t.v*sizeof(Decor::Vert)),SEEK_SET))return false;
 Decor::Vert chunk[512];P lo={1e9f,1e9f,1e9f},hi=lo*(-1);
 for(UINT left=t.nv;left;){
  UINT n=std::min(left,512u);if(fread(chunk,sizeof(*chunk),n,file)!=n)return false;
  for(UINT i=0;i<n;i++){
   const float* p=chunk[i].p;
   lo={std::min(lo.x,p[0]),std::min(lo.y,p[1]),std::min(lo.z,p[2])};
   hi={std::max(hi.x,p[0]),std::max(hi.y,p[1]),std::max(hi.z,p[2])};
  }
  left-=n;
 }
 kinds[k].mid=(lo+hi)*.5f;kinds[k].half=(hi-lo)*.5f;measured[k]=true;return true;
}
struct Axes {
 P x,y,z;
 P world(P v)const{return x*v.x+y*v.y+z*v.z;}
 P local(P v)const{return {x.dot(v),y.dot(v),z.dot(v)};}
 void turn(P w,float dt){
  x=(x+w.cross(x)*dt).unit();z=x.cross(y+w.cross(y)*dt).unit();y=z.cross(x);
 }
};
struct Site {Spot s;UINT id,cell;};
struct Body {
 bool anchored=false;float swayAt=-3;P axis={};
 UINT drawn=0;double cutStart=-1;
 Site site; Spec spec; Figures::Stand display; Axes a; P p,v,spin;float base,quiet,lastHit=-1,age=0,fold=1;UINT crumbs=0;int touching=0;float contactAt=-1;P post={};bool tied=false;bool asleep=false,broken=false;
 P origin()const{return p-a.world(spec.mid);}
 P bound()const{
  const P h=spec.half;
  auto ab=[](P u){return P{fabsf(u.x),fabsf(u.y),fabsf(u.z)};};
  return ab(a.x)*h.x+ab(a.y)*h.y+ab(a.z)*h.z;
 }
};
static bool enabled=false;
static std::unordered_map<UINT,Body> bodies;
static std::vector<UINT> changes;

static UINT revision(UINT cell){return cell<changes.size()?changes[cell]:0;}
static const Body* find(UINT id){
 if(bodies.empty())return nullptr;
 auto it=bodies.find(id);return it==bodies.end()?nullptr:&it->second;
}
static bool moved(UINT id){return find(id)!=nullptr;}
static bool stirring(){for(auto& it:bodies)if(!it.second.asleep&&!it.second.broken)return true;return false;}
static void changed(const Site& t){changes[t.cell]=++epoch;}
static bool pose(UINT id,P& at,P& x,P& y,P& z){
 auto b=find(id);if(!b||b->broken)return false;
 const auto& s=b->site.s;at=b->origin();x=b->a.x*(s.s*s.sx);y=b->a.y*s.s;z=(b->a.z*b->fold+b->a.y*((1-b->fold)*.65f))*s.s;
 return true;
}
// Gather returns a render-only copy for a displaced statue. Both passes and both light
// selectors now see its real position. A broken snowman is represented only by its pieces.
static const Figures::Stand* figure(const Figures::Stand& source){
 if(bodies.empty())return &source;
 auto it=bodies.find(source.spot);if(it==bodies.end())return &source;
 auto& b=it->second;if(b.broken)return nullptr;
 auto& s=b.display;s=source;P p=b.origin();s.x=p.x;s.y=p.y;s.z=p.z;
 s.flags&=~8;s.seed=255;return &s;
}
static void append(std::vector<Decor::Inst> list[][3],const float* nearSq){
 for(auto& it:bodies){
  const Body& b=it.second;const Spot& s=b.site.s;
  if(Decor::off(s)||b.broken)continue;
  P p,x,y,z;if(!pose(it.first,p,x,y,z))continue;
  const P d=p-f.cam;const float dd=d.dot(d);if(dd>48400||d.dot(f.dir)<-4)continue;
  auto& row=list[s.k()][dd<nearSq[s.k()]?0:dd<62*62?1:2];if(row.empty())Decor::touched.push_back(WORD(s.k()*3+(&row-list[s.k()])));
  row.push_back({{x.x,y.x,z.x,p.x},{x.y,y.y,z.y,p.y},{x.z,y.z,z.z,p.z},{float(s.pal&7),b.anchored?s.seed/255.f:-(s.seed+.25f)/255.f,std::max(s.s,.4f),(Decor::finish[s.k()]&&!(s.flags&2)?-1.f:1.f)*(Decor::dayCircuit(s,it.first)?1.f:5.f)}});
 }
}
// A cell and its parent block can overlap during a LOD handoff. Claim the
// placement once, even for awake bodies which bypass Keep.
static struct CutStats {
 double since=0,sum=0,worst=0;UINT count=0;bool predict=false;
 void record(double ms){
  sum+=ms;worst=std::max(worst,ms);++count;
  if(ms>80)predict=true;
 }
 void report(double now){
  if(!since)since=now;
  if(now-since<10000)return;
  if(count)Log("props RTX: %u hits to cut, mean %.2f ms, worst %.2f ms, prediction %d",count,sum/count,worst,int(predict));
  count=0;sum=worst=0;since=now;
 }
} cutsTime;
static Body* claim(UINT id,UINT frame){
 auto i=bodies.find(id);if(i==bodies.end()||i->second.drawn==frame)return nullptr;
 Body& b=i->second;b.drawn=frame;
 if(b.cutStart>=0){cutsTime.record(std::max(0.,nowMs()-b.cutStart));b.cutStart=-1;}
 return &b;
}
static bool torn(UINT id){auto b=find(id);return b&&!b->anchored;}
static void cuts(std::vector<UINT>& ids){
 for(auto& e:bodies)if(!Decor::mine[e.second.site.s.k()])ids.push_back(e.first);
}
// A grid of source cell numbers, then a small cache of just the candidates from the neighbouring cells.
// The render thread never seeks to an individual placement or reads a whole city for contact tests.
static std::unordered_map<UINT,UINT> grid;
static std::unordered_map<UINT,std::vector<Site>> local;
static UINT key(int x,int y){return (UINT(x)<<16)|(UINT(y)&65535);}
static void init(){
 if(!Decor::ready)return;
 enabled=true;
 changes.resize(Decor::cells.size());
 for(UINT i=0;i<Decor::cells.size();i++){auto& c=Decor::cells[i];grid[key(c.x,c.y)]=i;}
 for(UINT k=0;k<Decor::kinds.size();k++){
  const char* n=Decor::kinds[k].name;
  auto is=[&](const char* p){return !strncmp(n,p,strlen(p));};
  Spec& t=kinds[k];
  if(is("can1"))t={Cane,1.5f};
  else if(is("can2"))t={Cane,1.6f};
  else if(is("can3"))t={Cane,3};          // a small lantern post
  else if(is("dee2"))t={Deer,8};
  else if(is("dee3"))t={Deer,8};
  else if(is("nut"))t={Santa,60};           // two metres of painted wood on a base
  else if(is("infl"))t={Santa,7};           // nylon and air
  else if(is("kettle"))t={Sign,14};
  else if(is("lant"))t={Gift,5};
  else if(is("rack"))t={Sleigh,190};        // lumber and six trees
  else if(is("gbul"))t={Sleigh,260};
  else if(is("orn0"))t={Sleigh,700};
  else if(is("meno"))t={Sleigh,230};
  else if(is("potu"))t={Pot,95};            // cast iron
  else if(is("pott"))t={Pot,36};
  else if(is("pot2"))t={Pot,42};
  else if(is("pot3"))t={Pot,38};
  else if(is("pot4"))t={Pot,30};
  else if(is("pot5"))t={Pot,42};
  else if(is("cane")||is("pcan"))t={Cane,2};
  else if(is("dee")||is("rdee"))t={Deer,8};
  else if(is("pot"))t={Pot,40};
  else if(is("snm"))t={Snowman,54};
  else if(is("slei"))t={Sleigh,150};
  else if(is("psan")||is("santa"))t={Santa,15};
  else if(is("gift")||is("present")||is("parcel"))t={Gift,3};
  else if(is("sign")||is("board"))t={Sign,12};
  else if(is("cord")||is("c9s")||is("gar")||is("fence"))t={Fence,3};
  else if(is("sled"))t={Sled,7};
  else if(is("sauc")||is("shov"))t={Tool,3};
  else if(is("spi"))t={Hanging,3};
  else if(is("bow"))t={Hanging,1};
  else t={Fixed,4};
 }
 Log("props: nearby contacts on, %u source cells",UINT(grid.size()));
}
static void gather(P eye){
 static int gx=9999,gy=9999;
 int x=int(floorf(eye.x/Decor::CELL)),y=int(floorf(eye.y/Decor::CELL));
 if(gx==x&&gy==y)return;
 gx=x;gy=y;
 for(auto i=local.begin();i!=local.end();){
  auto& c=Decor::cells[i->first];
  if(abs(c.x-x)>1||abs(c.y-y)>1)i=local.erase(i);else ++i;
 }
 static Decor::Shelf shelf;
 for(int j=y-1;j<=y+1;j++)for(int i=x-1;i<=x+1;i++){
  auto c=grid.find(key(i,j));if(c==grid.end()||local.count(c->second))continue;
  const UINT id=c->second;auto& out=local[id];auto& row=shelf.cell(id);
  for(UINT a=0;a<row.size();a++){
   const Spot& s=row[a];auto t=kinds[s.k()].type;
   if((s.flags&2)||(t!=Fixed&&t!=Hanging))out.push_back({s,Decor::cells[id].first+a,id});
  }
 }
}
static Spec shape(const Site& t){
 auto& s=t.s;if(!measure(s.k()))return {};Spec h=kinds[s.k()];
 if(s.flags&2)h.type=Hanging;
 if(Decor::mine[s.k()]){
  auto i=std::lower_bound(Figures::stands.begin(),Figures::stands.end(),t.id,[](auto& a,UINT id){return a.spot<id;});
  if(i!=Figures::stands.end()&&i->spot==t.id){
   auto& a=Figures::all[i->fig];h.mid={a.mid[0],a.mid[1],a.mid[2]};h.half={a.half[0],a.half[1],a.half[2]};

  }
 }
 h.mid=h.mid*s.s;h.half=h.half*s.s;h.mid.x*=s.sx;h.half.x*=fabsf(s.sx);
 return h;
}
static Body start(const Site& t){
 const Spot& s=t.s;Body b={};b.site=t;b.spec=shape(t);
 P x,y,z;Decor::basis(s,x,y,z);b.a={x.unit(),y.unit(),z.unit()};
 b.p=P{s.x,s.y,s.z}+b.a.world(b.spec.mid);b.base=s.z;
 return b;
}
// One exchange, no game calls for each decoration. The script already samples the street and pedestrians.
// All addresses in the packet are copies. Car handles go back for one tick only, never to game memory here.
struct Actor {int id,kind;P p,way;float width,length,at;};  // 0 on foot, 1 car, 2 fist, 3 shot, 4 blast
struct Reply {int car;float loss;P sound;int hit,close;float time;};
struct Input {P eye;float time;int n;Actor a[224];};
static Input inbox;
static_assert(sizeof(Actor)==44&&sizeof(Reply)==32,"Knock.cs packet");
static Reply out;
static std::mutex gate;
extern "C" __declspec(dllexport) void __cdecl IV6Knock(float x,float y,float z,float time,const Actor* src,int count,Reply* dst){
 if(!dst||!src||count<0||count>224)return;
 std::lock_guard<std::mutex> lock(gate);
 inbox.eye={x,y,z};inbox.time=time;
 // Preserve brief events if two script ticks run before one draw.
 int n=0;for(int i=0;i<inbox.n&&n<16;i++)if(inbox.a[i].kind>=2&&fabsf(inbox.a[i].at-time)<.2f)inbox.a[n++]=inbox.a[i];
 count=std::min(count,224-n);memcpy(inbox.a+n,src,count*sizeof(Actor));inbox.n=n+count;
 *dst=out;out={};
}
static float sq(P p){return p.dot(p);}
static float limit(float x,float lo,float hi){return std::min(hi,std::max(lo,x));}
static P cap(P v,float len){return sq(v)>len*len?v.unit()*len:v;}
static bool ground(P at,float& g){
 float factor;return Snow::Land::peek(at.x,at.y,g,factor)||Snow::Land::under(at.x,at.y,g);
}
// Yard samples the actual pole about once per four presents. Follow its live tilt and
// displacement around the base until the wire comes free, then inherit the tangential speed.
struct Post {P base,at,up;float stamp;};
static Post poles[64];
static void pole(P base,P at,P up){
 if(!enabled||f.decor<=0||sq(up)<.6f)return;
 Post* slot=poles;
 for(auto& a:poles){
  if(sq(a.base-base)<.01f){slot=&a;break;}
  if(a.stamp<slot->stamp)slot=&a;
 }
 *slot={base,at,up.unit(),f.time};
}
static bool follow(Body& b,float dt){
 if(!b.tied)return false;
 for(auto& a:poles)if(sq(a.base-b.post)<.01f&&fabsf(f.time-a.stamp)<.3f){
  P axis=P{-a.up.y,a.up.x,0};float s=axis.len();
  if(s<.01f)break;
  axis=axis.unit();
  auto turn=[&](P v){return v*a.up.z+axis.cross(v)*s+axis*(axis.dot(v)*(1-a.up.z));};
  Body upright=start(b.site);
  P target=a.at+turn(upright.p-a.base);
  // Smooth pool sampling, but never ease through the road when a post is already horizontal.
  float q=std::min(1.f,dt*24);
  b.a.x=(b.a.x*(1-q)+turn(upright.a.x)*q).unit();
  b.a.z=b.a.x.cross(b.a.y*(1-q)+turn(upright.a.y)*q).unit();b.a.y=b.a.z.cross(b.a.x);
  b.p=b.p+(target-b.p)*q;
  b.v=cap(axis.cross(b.p-a.at)*2.1f,7);b.spin=axis*2.1f;
  if(a.up.z>.28f&&b.age<1.6f){b.age+=dt;return true;}
  break;
 }
 b.tied=false;return false;
}
static void breakSnow(Body& b,P v){
 b.broken=b.asleep=true;b.crumbs=Blow::nl;
 for(int i=0;i<18;i++){
  // It breaks into crumbs of a hand's width at most. Whole balls of 45 cm stayed behind like boulders in the track of the car (Snow1571 s31). The powder keeps its size.
  const float dust=i<3?.45f-i*.065f:Blow::rnd(.065f,.23f),r=i<3?.15f-i*.012f:std::min(.13f,dust*.6f);
  P p=b.p+Blow::any()*.25f;
  auto& a=Blow::lump(p,cap(v*.31f,6.f)+Blow::any()*2+P{0,0,2.4f},r,r*.88f,r*.82f,false);
  a.spin=Blow::any()*7;
  Blow::puff(p,v*.09f+Blow::any()+P{0,0,1},{},dust,.95f,.8f,.64f,Blow::SPRAY);
 }
}
// Horizontal support of the oriented body on a moving car's side and front axes.
static float support(const Body& b,P u){
 const P d=b.a.local(u),h=b.spec.half;
 return fabsf(d.x)*h.x+fabsf(d.y)*h.y+fabsf(d.z)*h.z;
}
static bool slab(float p,float d,float r,float& first,float& last){
 if(fabsf(d)<.00001f)return fabsf(p)<=r;
 float a=(-r-p)/d,c=(r-p)/d;if(a>c)std::swap(a,c);
 first=std::max(first,a);last=std::min(last,c);return first<=last;
}
static float ray(const Body& b,P p,P dir,float range){
 P a=b.a.local(p-b.p),d=b.a.local(dir),h=b.spec.half;
 float t=0;
 if(slab(a.x,d.x,h.x,t,range)&&slab(a.y,d.y,h.y,t,range)&&slab(a.z,d.z,h.z,t,range))return t;
 return 1e6f;
}
static Reply feedback;
static float soundAt=-1;
// A brush flexes the mounting around the original foot. Always evaluate from the
// placement, so repeated contacts cannot walk the prop across the pavement.
static void sway(Body& b){
 const auto& s=b.site.s;
 P x,y,z;Decor::basis(s,x,y,z);
 float t=limit((f.time-b.swayAt)/.92f,0.f,1.f);
 float angle=(b.spec.type==Pot?.065f:.133f)*sinf(7.85f*t)*(1-t);
 P axis=b.axis;float c=cosf(angle),sn=sinf(angle);
 auto turn=[&](P v){return v*c+axis.cross(v)*sn+axis*(axis.dot(v)*(1-c));};
 b.a={turn(x.unit()),turn(y.unit()),turn(z.unit())};
 b.p=P{s.x,s.y,s.z}+b.a.world(b.spec.mid);b.asleep=t>=1;
}
static void hit(Body& b,P velocity,P arm,int source,int actor=0,bool falling=false){
 const float speed=velocity.len(),kg=b.spec.kg;
 if(speed<.28f||b.broken)return;
 const bool vehicle=source==1;const int car=vehicle?actor:0;
 const Type type=b.spec.type;
 if(source==0&&!falling&&speed<=2.6f&&(actor!=0||type==Pot)){
  const bool flex=actor==0?type==Pot:type==Cane||type==Deer||type==Sign;
  if(!flex||(!b.anchored&&b.lastHit>=0)||b.tied||f.time-b.swayAt<2)return;
  b.axis=P{-velocity.y,velocity.x,0}.unit();b.swayAt=b.lastHit=f.time;
  b.anchored=true;b.asleep=false;return;
 }
 if(!b.anchored&&source<2&&f.time-b.lastHit<(vehicle?.34f:.43f))return;
 P dir=velocity*(1/speed);
 float push=0;
 switch(source){
 case 0:push=std::min(3.f,speed)*55/(55+kg);break;
 case 1:push=speed*limit(1.32f-kg*.017f,.18f,1.27f);break;
 case 2:push=std::min(8.f,28.f/kg);break;
 case 3:push=std::min(6.f,10.f/kg);break;
 default:push=std::min(22.f,speed*20/(12+kg));break;
 }
 if(source<=1&&dir.dot(b.v)>push*.82f)return;
 b.anchored=false;b.tied=false;b.asleep=false;b.quiet=b.age=0;b.lastHit=f.time;
 if(b.spec.type==Deer&&speed>5&&b.fold==1){
  b.fold=limit(1-speed*.012f,.68f,.94f);
  b.spec.mid.z*=b.fold;b.spec.half.z*=b.fold;
 }
 if(vehicle&&car&&kg>=2&&speed>1){
  float loss=speed*(1.75f*kg/(1100.f+kg));
  if(car==feedback.car||loss>feedback.loss){
   feedback.loss=(feedback.car==car?feedback.loss:0)+loss;feedback.car=car;
  }
 }
 if(f.time>=soundAt&&sq(b.p-f.cam)<32*32){
  feedback.sound=b.p;feedback.hit=int(b.spec.type);soundAt=f.time+.09f;
 }
 if(b.spec.type==Snowman&&(source>=2||speed>1.8f)){breakSnow(b,velocity);return;}
 if(b.spec.type==Fence){float g;if(ground(b.p,g))b.base=g;else b.base-=1.f;}
 float lift=b.spec.type==Cane?.40f:kg>90?.012f:kg>30?.085f:.18f;
 P delta=dir*push;
 if(source<2)delta=delta-dir*std::max(0.f,dir.dot(b.v));
 delta.z+=std::min(6.f,push*lift);
 b.v=cap(b.v+delta,31.f);
 const P h=b.spec.half;
 // A low bumper catches the pot and the feet. Hands and rounds act near their actual contact.
 if(source<2)arm.z=limit((vehicle?.42f:.96f)-h.z,-h.z,h.z);
 if(fabsf(arm.z)<.13f&&source<=2)arm.z=vehicle?-.13f:.13f;
 P j=b.a.local(arm.cross(delta));
 auto inertia=[](float x,float y){return 2.f/std::max(.065f,x*x+y*y);};
 // A pedestrian pushes above the centre of mass. Supply enough rotation to
 // clear the base of light pieces, or the heavy pot on a run or shove.
 if((source==0&&(kg<=15||type==Pot))||(source==2&&type==Pot)){
  P axis=P{-dir.y,dir.x,0}.unit();
  b.spin=axis*(type==Pot?3.8f:5.f);return;
 }
 b.spin=cap(b.spin+b.a.world({j.x*inertia(h.y,h.z),j.y*inertia(h.x,h.z),j.z*inertia(h.x,h.y)}),kg>90?1.1f:kg>30?7.f:15.f);
}
static void step(Body& b,float dt){
 if(b.anchored){sway(b);return;}
 // Semi-implicit integration. Limit travel on the 50 cm street survey, even at 80 km/h.
 const int n=std::max(1,int(ceilf(dt*120)));float h=dt/n;
 for(int i=0;i<n;i++){
  b.v.z-=9.81f*h;b.p=b.p+b.v*h;b.a.turn(b.spin,h);
  b.v=b.v*(1-h*(b.spec.kg<10?.58f:.21f));b.spin=b.spin*(1-.55f*h);
  float floor=b.base,g;
  if(ground(b.p,g)&&g<b.base+.44f&&g>b.base-3.f)b.base=floor=g;
  // Steep height discontinuities and the boundary of the surveyed street are walls.
  const P box=b.bound();
  auto wall=[&](P d,float radius){
   float z;P q=b.p+d*radius;
   if(ground(q,z)?(z>std::max(b.base+.48f,b.p.z-box.z+.28f)):(Snow::Land::here(q.x,q.y)&&ground(b.p,z)&&b.p.z<b.base+2.5f)){
    b.p=b.p-d*(std::max(0.f,d.dot(b.v))*h);
    b.v=b.v-d*(1.23f*d.dot(b.v));b.spin=b.spin*.67f;
   }
  };
  if(fabsf(b.v.x)>.1f)wall({b.v.x<0?-1.f:1.f,0,0},box.x+.07f);
  if(fabsf(b.v.y)>.1f)wall({0,b.v.y<0?-1.f:1.f,0},box.y+.07f);
  if(b.p.z>floor+box.z+.48f)continue;
  float snow=limit(Snow::depth(b.p.x,b.p.y,floor,Snow::amount),0,.42f);
  floor+=snow*limit(.84f-b.spec.kg*.005f,.12f,.81f);
  float pen=floor+box.z-b.p.z;
  if(pen<0){b.quiet=0;continue;}
  b.p.z+=pen;
  // Centre of pressure under the lowest edge. Gravity pulls a tipped object onto a face.
  const P r=b.spec.half;
  auto edge=[](P a,float s){return a*(-s*limit(a.z*22,-1,1));};
  P lever=edge(b.a.x,r.x)+edge(b.a.y,r.y)+edge(b.a.z,r.z);
  b.spin=b.spin+lever.cross({0,0,9.81f*h})*(1.8f/std::max(.09f,sq(r)));
  float impact=std::max(0.f,-b.v.z);
  if(b.v.z<0)b.v.z=impact>1.35f?impact*(snow>.04f?.09f:.19f):0;
  P slide={b.v.x,b.v.y,0};
  float drag=(b.spec.type==Sleigh?.91f:snow>.03f?.48f:.37f)*(impact+3*h);
  slide=slide*std::max(0.f,1-drag/std::max(.001f,slide.len()));b.v.x=slide.x;b.v.y=slide.y;
  b.spin=b.spin*std::max(.2f,1-(b.spec.type==Pot?2.5f:4.f)*h-.1f*impact);
  b.quiet=(sq(slide)<.012f&&impact<.22f&&sq(b.spin)<.13f)?b.quiet+h:0;
  if(b.quiet>.26f||b.age>14.f){b.v=b.spin={};b.asleep=true;break;}
 }
 b.age+=dt;
}
struct Sweep {Actor a;P old,v;};
static std::vector<Sweep> moving;
static Input prev;
static void actors(const Input& in){
 moving.clear();
 for(int i=0;i<in.n;i++){
  const Actor& a=in.a[i];
  if(a.kind>=2){moving.push_back({a,a.p,a.way});continue;}
  if(sq(a.p-in.eye)>45*45)continue;
  for(int j=0;j<prev.n;j++){
   const Actor& q=prev.a[j];if(q.id!=a.id||q.kind!=a.kind)continue;
   float dt=a.at-q.at;if(dt<=.0001f||dt>.45f)break;
   P v=(a.p-q.p)*(1/dt);const float s=sq(v);
   // Passers-by who walk never push a thing over, hit() lets it sway and come back. Under RTX not even that: the first
   // touch of a piece cuts it out of the mesh of its cell, and a full pavement would have cells built again all the time.
   if(a.kind==0&&a.id!=0&&a.way.z>=0&&s<2.3f*2.3f&&IsRemix())break;
   if(s>.08f&&s<(a.kind?70*70:11*11))moving.push_back({a,q.p,v});
   break;
  }
 }
 prev.time=in.time;prev.n=in.n;memcpy(prev.a,in.a,in.n*sizeof(Actor));
}
static Body* detach(const Body& b,bool predicted=false){
 if(bodies.size()>=320)return nullptr;
 auto it=bodies.emplace(b.site.id,b);
 if(it.second){
  changed(b.site);
  if(!predicted&&!Decor::mine[b.site.s.k()])it.first->second.cutStart=nowMs();
 }
 return &it.first->second;
}
// Do not let a camera ray hit a decoration behind a cliff or through a surveyed facade.
static bool clear(P from,P dir,float range){
 for(float d=.5f;d<range-.16f;d+=.45f){
  P p=from+dir*d;float g;if(ground(p,g)&&g>p.z+.1f)return false;
 }
 return true;
}
static bool nearby(const Site& t){
 if(Decor::airy(t.id))return false;
 if(kinds[t.s.k()].type!=Fence)return true;
 float g;return ground({t.s.x,t.s.y,t.s.z},g)&&t.s.z>g-.2f&&t.s.z<g+1.7f;
}
static void collide(const Input& in){
 actors(in);
 static std::vector<const Site*> close;close.clear();
 // Candidate pointers last only for this frame. A sleeping piece can be hit again.
 for(auto& c:local)for(auto& t:c.second){
  P p={t.s.x,t.s.y,t.s.z};
  if(t.s.flags&2){
   if(Decor::fallen.empty()||moved(t.id))continue;
   for(auto base:Decor::fallen){
    P d=p-base;if(d.x*d.x+d.y*d.y>1.7f||d.z<-.5f||d.z>8)continue;
    Body b=start(t);if(!b.spec.kg)continue;b.base=base.z;b.post=base;b.tied=true;P dir={cosf(t.s.yaw),sinf(t.s.yaw),0};
    // Use the striking vehicle when it is still alongside the lamp.
    for(auto& a:moving)if(a.a.kind==1&&sq(a.a.p-base)<36)dir=a.v.unit();
    b.v=dir*2.7f;b.spin=P{-dir.y,dir.x,0}*2.8f;detach(b);break;
   }
   continue;
  }
  if(sq(p-in.eye)>42*42||(revision(t.cell)&&moved(t.id)))continue;
  if(sq(p-in.eye)<6.25f)feedback.close=1;
  if(!moving.empty())close.push_back(&t);
 }
 for(auto& it:bodies)if(!it.second.broken&&sq(it.second.p-in.eye)<42*42){
  if(sq(it.second.p-in.eye)<6.25f)feedback.close=1;
  close.push_back(&it.second.site);
 }
 for(auto& sweep:moving){
  const auto& a=sweep.a;P advance=a.p-sweep.old;
  const bool shot=a.kind==3,blast=a.kind==4;
  const bool forecast=cutsTime.predict&&a.kind==1&&sq(sweep.v)>25;
  const P ahead=forecast?sweep.v*.7f:P{};
  float best=shot?45.f:1e6f;Body target={};P dir=a.way.unit();
  P front=P{dir.x,dir.y,0}.unit(),side={front.y,-front.x,0};
  if(a.kind==0){front={0,1,0};side={1,0,0};}
  for(auto t:close){
   const Body* old=find(t->id);P p=old?old->p:P{t->s.x,t->s.y,t->s.z};
   P gap=p-a.p;float radius=blast?a.width+2:a.length+2.5f;
   if(!shot&&(fabsf(gap.x)>radius+fabsf(advance.x)+fabsf(ahead.x)||fabsf(gap.y)>radius+fabsf(advance.y)+fabsf(ahead.y)||fabsf(gap.z)>(blast?radius:3.5f)))continue;
   if(!old&&(bodies.size()>=320||!nearby(*t)))continue;
   Body b=old?*old:start(*t);if(b.broken||!b.spec.kg)continue;
   if(shot){
    float d=ray(b,a.p,dir,best);if(d<best){best=d;target=b;}continue;
   }
   P v=sweep.v,arm={};
   if(blast){
    P r=b.p-a.p;float force=1-r.len()/std::max(1.f,a.width);
    if(force<=0)continue;v=(r.unit()+P{0,0,.49f})*(force*30);arm={0,0,-.24f};
   }else if(a.kind==2){
    P fist=dir;fist.z=limit(b.p.z-a.p.z,-.52f,.25f);fist=fist.unit();
    float d=ray(b,a.p,fist,1.25f);if(d>1.25f)continue;arm=a.p+fist*d-b.p;
   }else{
    const float w=a.width+support(b,side),l=a.length+support(b,front),h=(a.kind?.64f:.93f)+b.bound().z;
    auto crosses=[&](P r,P travel,float& first){
     float last=1;
     return slab(r.dot(side),travel.dot(side),w,first,last)&&slab(r.dot(front),travel.dot(front),l,first,last)&&slab(r.z,travel.z,h,first,last);
    };
    float first=0;P r=sweep.old-b.p;
    if(!crosses(r,advance,first)){
     float future=0;
     if(forecast&&!old&&!Decor::mine[t->s.k()]&&crosses(a.p-b.p,ahead,future)){
      b.anchored=b.asleep=true;detach(b,true);
     }
     continue;
    }
    // A single pass across a bumper must not apply the braking impulse every third of a second.
    if(a.kind==1&&old&&b.touching==a.id&&f.time-b.contactAt<.18f){
     bodies.at(t->id).contactAt=f.time;continue;
    }
    if(a.kind==1){b.touching=a.id;b.contactAt=f.time;}
    arm=cap(r+advance*first,.32f);
   }
   float before=b.lastHit;hit(b,v,arm,a.kind,a.id,a.kind==0&&a.way.z<0);if(old&&!old->broken&&b.broken)changed(*t);if(before==b.lastHit)continue;
   if(old){
    if(old->anchored&&old->cutStart<0)b.cutStart=nowMs();
    bodies.at(t->id)=b;
   }else detach(b);
  }
  if(shot&&best<45&&clear(a.p,dir,best)){
   hit(target,dir,a.p+dir*best-target.p,3);
   if(moved(target.site.id)){if(find(target.site.id)->anchored&&target.cutStart<0)target.cutStart=nowMs();if(target.broken)changed(target.site);bodies.at(target.site.id)=target;}else detach(target);
  }
 }
}
// Remix normally bakes a whole cell into a static mesh. Cut struck IDs out on the cell worker,
// then share one local-space, unpowered mesh per kind. Never read the live solver on the worker.
static std::mutex meshGate;
struct Loose {unsigned kind;std::vector<remixapi_HardcodedVertex> v;std::vector<UINT> i[3];};
static std::deque<Loose> pending;
static bool prepared[Decor::KINDS];
static remixapi_MeshHandle mesh[Decor::KINDS];
static void prepare(int kind,const Decor::Piece& piece){
 if(prepared[kind]||piece.i.empty())return;
 Loose l={unsigned(kind)};l.v.resize(piece.v.size());// Keep the bulbs on a second surface of the same instance until the mounting breaks.
 for(size_t j=0;j+2<piece.i.size();j+=3){
  const auto& first=piece.v[piece.i[j]];auto& dst=l.i[first.l[3]==1?1:first.l[3]==0&&first.u>=1?2:0];
  dst.insert(dst.end(),piece.i.begin()+j,piece.i.begin()+j+3);
 }
 for(size_t i=0;i<piece.v.size();i++){
  auto& v=piece.v[i];auto& q=l.v[i];
  memcpy(q.position,v.p,12);
  for(int j=0;j<3;j++)q.normal[j]=v.n[j]/127.f;
  q.texcoord[0]=v.l[3]==0&&v.u>=1?v.u-1:v.u;q.texcoord[1]=v.v;
  q.color=v.l[3]==1?0xff454039:v.c|0xff000000;
 }
 std::lock_guard<std::mutex> lock(meshGate);pending.push_back(std::move(l));prepared[kind]=true;
}
static void uploadOne(){
 cutsTime.report(nowMs());
 Loose l;
 {std::lock_guard<std::mutex> lock(meshGate);if(pending.empty())return;l=std::move(pending.front());pending.pop_front();}
 remixapi_MeshInfoSurfaceTriangles parts[3]={};UINT count=0;
 for(int k=0;k<3;k++)if(!l.i[k].empty()){
  auto& t=parts[count++];t.vertices_values=l.v.data();t.vertices_count=UINT(l.v.size());t.indices_values=l.i[k].data();t.indices_count=UINT(l.i[k].size());t.material=Decor::skin[k==2?4:k];
 }
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956364b4e000000ull+l.kind;me.surfaces_count=count;me.surfaces_values=parts;
 if(g_rx->CreateMesh(&me,&mesh[l.kind])!=REMIXAPI_ERROR_CODE_SUCCESS){
  mesh[l.kind]=nullptr;std::lock_guard<std::mutex> lock(meshGate);pending.push_back(std::move(l));
 }
}
static void draw(const std::vector<UINT>& removed){
 for(UINT id:removed){
  auto b=claim(id,Decor::tick);if(!b||b->broken||sq(b->p-f.cam)>220*220)continue;
  auto handle=mesh[b->site.s.k()];if(!handle)continue;
  P p,x,y,z;if(!pose(id,p,x,y,z))continue;
  remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestEnabled=TRUE;bl.alphaTestCompareOp=4;bl.alphaTestReferenceValue=102;
  bl.srcColorBlendFactor=bl.srcAlphaBlendFactor=1;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.writeMask=15;
  remixapi_InstanceInfoD3DOverridesEXT ov={};ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;
  ov.modifierFlags=1;ov.emissiveScale=b->anchored?(.42f+.58f*ceilf(f.night*16)/16)*std::min(1.f,f.decor):0;bl.pNext=&ov;
  remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=handle;ob.doubleSided=TRUE;
  auto& m=ob.transform.matrix;P cols[4]={x,y,z,p};for(int j=0;j<4;j++){m[0][j]=cols[j].x;m[1][j]=cols[j].y;m[2][j]=cols[j].z;}
  Keep::now=b->asleep;if(!Keep::put(ob,bl,&ov))g_rx->DrawInstance(&ob);Keep::now=false;
 }
}
static void tick(){
 if(!enabled)return;
 static Input in;static float last=-1,sampledAt=-1;
 if(f.time<last){
  for(auto& e:bodies)changed(e.second.site);
  bodies.clear();cutsTime={};prev={};moving.clear();for(auto& p:poles)p={};
  soundAt=sampledAt=-1;last=f.time;figureMotion=false;in={};feedback={};
  std::lock_guard<std::mutex> lock(gate);inbox={};out={};return;
 }
 if(f.decor<=0)return;
 double begin=nowMs();
 Decor::posts();
 {std::lock_guard<std::mutex> lock(gate);in.time=inbox.time;in.eye=inbox.eye;in.n=inbox.n;
  memcpy(in.a,inbox.a,in.n*sizeof(Actor));inbox.n=0;}
 float dt=limit(f.time-last,0,.125f);last=f.time;
 feedback={};feedback.time=f.time;
 if(fabsf(f.time-in.time)<.4f&&(in.time!=sampledAt||in.n||!Decor::fallen.empty())){
  sampledAt=in.time;gather(in.eye);collide(in);
 }
 figureMotion=false;
 for(auto i=bodies.begin();i!=bodies.end();){
  Body& b=i->second;auto& s=b.site.s;
  auto unseen=[](P p){P d=p-f.cam;return sq(d)>460*460||(sq(d)>85*85&&d.dot(f.dir)<-6);};
  if(unseen(b.p)&&unseen({s.x,s.y,s.z})&&sq(b.p-in.eye)>85*85&&sq(P{s.x,s.y,s.z}-in.eye)>85*85){changed(b.site);i=bodies.erase(i);continue;}
  if(!b.asleep&&Decor::mine[s.k()])figureMotion=true;
  if(!b.asleep&&dt>0&&!follow(b,dt))step(b,dt);
  // Keep the three big snow remnants until their source leaves. Never claim a recycled particle.
  if(b.broken)for(UINT j=0;j<3;j++){
   UINT index=b.crumbs+j;if(Blow::nl-index>Blow::LUMPS)continue;
   auto& l=Blow::lumps[index%Blow::LUMPS];if(l.down&&l.l>0){l.rest=f.time;l.born=f.time-1;}
  }
  ++i;
 }
 {std::lock_guard<std::mutex> lock(gate);
  if(feedback.hit){out.hit=feedback.hit;out.sound=feedback.sound;}
  if(feedback.car){out.car=feedback.car;out.loss=feedback.loss;out.time=f.time;}
  if(in.n)out.close=feedback.close;
 }
 static double sum=0,worst=0;static int frames=0;
 double ms=nowMs()-begin;sum+=ms;worst=std::max(worst,ms);
 if(++frames==600){Log("props: %.4f ms peak %.3f ms, %u displaced, %u changes",sum/frames,worst,UINT(bodies.size()),epoch);frames=0;sum=worst=0;}
}
}

