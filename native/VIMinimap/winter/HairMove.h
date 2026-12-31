// Hair that moves in the game (FusionFix and the bare renderer): the four nearest people with single hairs. Their guide hairs (TressHair.h) are reckoned on a thread of their own while the game draws the rest of the
// picture; what they do goes to the card as one small picture, a row for each person, and the vertex shader of HairPass.h bends every hair by it.
// ask() right after the game has lit its scene: who, where, how much wind. take() before the hairs are drawn: whatever is ready by then. Nobody waits: a table that comes a picture late still fits, it is in the space of the head.
// Off: HairPhysics=0 in VIWinter.ini, then nothing here runs and every hair stays as it was cut. Tests: winter_tune.txt hmove 0 / 1 (-1 asks the ini).
namespace HairMove {
constexpr int Rows=6,Near=4;      // more rows than people: who is no longer among the nearest comes to rest first
static bool dead=false;
static bool on(){if(T_hmove<0)T_hmove=float(GetPrivateProfileIntA("Winter","HairPhysics",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str()));return T_hmove>.5f&&!dead;}
static Tress::Style style;static float swings=9;      // metres: farther away the hair does not move
// ---- the thread
struct Task{int row=0;uint32_t who=0;std::shared_ptr<const Tress::Guides> g;std::shared_ptr<const Tress::Skull> coat;Tress::Pose head,chest;Tress::Weather air;float dt=0;};
struct Sew{uint64_t shape=0;std::vector<BYTE> v;std::vector<WORD> ix;std::shared_ptr<Tress::Skull> c;int bone=-1;};
struct Desk{Tress::State sim;std::shared_ptr<const Tress::Guides> g;uint32_t who=0,made=0;};      // the thread's own, and the drawing thread's while state is 0
static Desk desk[Rows];static Task tasks[Rows];static int many=0;static std::atomic<int> state{0};static HANDLE bell=nullptr;static double cost=0;      // state 1: the thread has tasks and desks
static std::mutex gate;static std::deque<Sew> sew,sewn;static bool ready=false;
static void reckon(){const double t=nowMs();for(int i=0;i<many;i++){Task& k=tasks[i];Desk& o=desk[k.row];if(o.who!=k.who||!o.g||o.g->mark!=k.g->mark){o.sim=Tress::State();o.who=k.who;}      /* somebody else sits here now */ o.g=k.g;Tress::wears(*k.g,o.sim,k.coat);Tress::frame(*k.g,o.sim,k.head,k.chest,k.dt,k.air,style);o.made=k.who;k.g.reset();k.coat.reset();}cost+=nowMs()-t;}
static void work(){
 _mm_setcsr(_mm_getcsr()|0x8040);for(;;){WaitForSingleObject(bell,INFINITE);
  if(state.load(std::memory_order_acquire)==1){try{reckon();}catch(const std::bad_alloc&){dead=true;Short::hit("hair that moves");}state.store(0,std::memory_order_release);}
  for(;;){Sew q;{std::lock_guard<std::mutex> l(gate);if(sew.empty())break;q=std::move(sew.front());sew.pop_front();}if(state.load(std::memory_order_acquire)==1)SetEvent(bell);try{q.c=Tress::coat(q.v.data(),uint32_t(q.v.size()/60),q.ix.data(),q.ix.size(),&q.bone);}catch(const std::bad_alloc&){q.c.reset();Short::hit("coat under the hair");}q.v=std::vector<BYTE>();q.ix=std::vector<WORD>();
   {std::lock_guard<std::mutex> l(gate);sewn.push_back(std::move(q));}if(state.load(std::memory_order_acquire)==1){SetEvent(bell);break;}}}
}
static void go(){static bool runs=false;if(!runs){runs=true;bell=CreateEventA(nullptr,FALSE,FALSE,nullptr);std::thread(work).detach();}SetEvent(bell);}
// ---- a bone of a person as a place in the world. world: four rows, bones: 3 x 4 each, as in the game's vertex shader
static Tress::Pose pose(const float* world,const float* bones,int bone){
 Tress::Pose o;const float* B=bones+bone*12;double m[3][3];for(int r=0;r<3;r++){for(int c=0;c<3;c++){m[r][c]=0;for(int k=0;k<3;k++)m[r][c]+=double(world[4*k+r])*B[k*4+c];}o.t[r]=world[12+r];for(int k=0;k<3;k++)o.t[r]+=double(world[4*k+r])*B[k*4+3];}
 double a=0,b=0,d=0;for(int r=0;r<3;r++)a+=m[r][0]*m[r][0];a=1/sqrt(std::max(1e-12,a));for(int r=0;r<3;r++){m[r][0]*=a;d+=m[r][0]*m[r][1];}for(int r=0;r<3;r++){m[r][1]-=d*m[r][0];b+=m[r][1]*m[r][1];}b=1/sqrt(std::max(1e-12,b));for(int r=0;r<3;r++)m[r][1]*=b;      // straight and of length one, whatever the animation does
 for(int r=0;r<3;r++)m[r][2]=m[(r+1)%3][0]*m[(r+2)%3][1]-m[(r+2)%3][0]*m[(r+1)%3][1];for(int r=0;r<3;r++)for(int c=0;c<3;c++)o.m[r][c]=float(m[r][c]);return o;
}
// ---- what people wear around the neck: told by NpcLive.h for every piece of a person near the camera that is neither head nor hair
struct Coat{std::shared_ptr<Tress::Skull> c;int bone=-1,state=0;LONG used=0;};static std::unordered_map<uint64_t,Coat> coats;      // state 0 not seen as corners, 1 being made, 2 there, -1 no upper body
struct Worn{uint64_t shape=0;float at[3]={};Tress::Pose chest;LONG frame=-9;};static Worn worn[24];
static float apart2(const float* a,const float* b){const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return x*x+y*y+z*z;}
// corners: gives them away when they are wanted. world, bones: as for pose()
template<class Get> static void wearing(uint64_t shape,Get corners,const float* world,const float* bones){
 auto& q=coats[shape];q.used=g_presents;if(!q.state){std::vector<BYTE> v;std::vector<WORD> ix;if(!corners(v,ix)||v.empty())return;float top=-9,left=9,right=-9;const size_t n=v.size()/60;for(size_t i=0;i<n;i++){float z;memcpy(&z,&v[i*60+8],4);top=std::max(top,z);}for(size_t i=0;i<n;i++){float p[3];memcpy(p,&v[i*60],12);if(p[2]>top-.17f){left=std::min(left,p[0]);right=std::max(right,p[0]);}}
  if(top<.36f||top>.68f||right-left<.26f){q.state=-1;return;}      // trousers, shoes, something carried
  q.state=1;Sew j;j.shape=shape;j.v.swap(v);j.ix.swap(ix);{std::lock_guard<std::mutex> l(gate);sew.push_back(std::move(j));}go();return;}
 if(q.state!=2)return;const float* p=world+12;Worn* o=&worn[0];for(auto& w:worn){if(g_presents-w.frame<=2&&w.shape==shape&&apart2(w.at,p)<.0225f){o=&w;break;}if(w.frame<o->frame)o=&w;}o->shape=shape;memcpy(o->at,p,12);o->frame=g_presents;o->chest=pose(world,bones,std::min(47,q.bone));
}
// ---- the air: the storm's wind, less under a roof, none in a car, and what a passing car pushes aside and drags along
struct Car{UINT id;P at,v,a,b,z;double time;};static std::vector<Car> cars;static LONG carsAt=-1;
static void traffic(){
 if(carsAt==g_presents)return;carsAt=g_presents;const double t=nowMs()/1000;static std::vector<Car> was;was.swap(cars);cars.clear();for(int i=0;i<n&&cars.size()<24;i++)if(f.list[i].k==8){const auto& r=f.list[i];if((r.a-f.cam).len()>22)continue;Car c;c.id=(UINT)r.w+((UINT)r.h<<16);c.at=r.a;c.a=r.b;c.b={r.alpha,r.meta,r.last};c.z=c.a.cross(c.b);c.v={};c.time=t;for(auto& q:was)if(q.id==c.id){const float dt=float(t-q.time);if(dt<1e-4f){c.v=q.v;c.time=q.time;}else if(dt<.3f){const P v=(c.at-q.at)*(1/dt);if(v.len()<90)c.v=q.v+(v-q.v)*std::min(1.f,dt*12);}break;}cars.push_back(c);}
}
static Tress::Weather air(const float* m){
 const P at={m[0],m[1],m[2]};float calm=1;P push={};for(auto& c:cars){const P d=at-c.at;const float x=d.dot(c.a),y=d.dot(c.b),z=d.dot(c.z);if(fabsf(x)<.95f&&fabsf(y)<2.2f&&z>-.6f&&z<.80f){calm=0;push={};break;}      // sits in it
  const float v=c.v.len();if(v<3||v>90)continue;const P to=c.v*(1/v);const float along=d.dot(to);const P out=d-to*along;const float side=std::max(0.f,P{out.x,out.y,0}.len()-1);if(side>4||along>3.5f||along<-14)continue;
  const float near_=exp(-side*.8f),behind=along>-2?sat((3.5f-along)*.35f):exp((along+2)*.22f);push=push+(to*.42f+out*(.20f/std::max(.3f,out.len())*(along>-2.5f?1.f:-.6f)))*(v*near_*behind);}      // beside it the air is pushed out, behind it sucked in and taken along
 const float roof=Storm::roofs.cover(at);const P w=Storm::w.wind*(calm*(1-.7f*roof))+push;Tress::Weather o;o.wind={w.x,w.y,w.z};o.gusts=.25f+.35f*Storm::w.gust;return o;
}
// ---- who moves
struct Person{uint64_t key=0;uint32_t who=0;float at[3]={},v[3]={},k=0;double when=0;LONG seen=-999;double time=0;bool wanted=false,taken=false,shown=false;std::vector<float> table;};static Person people[Rows];static uint32_t serial=0;
// how far (squared) a head is from where this one would be by now, 99 if it cannot be the same head. In a crowd people stand a metre apart and change places in the order of nearness: a row handed on to the
// neighbour looked like a leap of a metre, and the hair stood out sideways (Snow1363). Somebody new begins with a row of their own, from the hair at rest
static float same(const Person& p,const float* at,double t){const float dt=float(std::min(.1,std::max(0.,t-p.when)));float d=0,v=0;for(int k=0;k<3;k++){const float e=at[k]-p.at[k]-p.v[k]*dt;d+=e*e;v+=p.v[k]*p.v[k];}const float lim=std::min(1.5f,.12f+(6+.5f*sqrtf(v))*dt);return d<lim*lim?d:99.f;}
static int rowOf[32];static size_t asked=0;static LONG askedAt=-1;static bool fresh=false;static IDirect3DTexture9* table=nullptr;static long frames=0,heads=0,late=0;static double drawing=0;static int resets=0,broken=0;
struct Ask{std::shared_ptr<const Tress::Guides> guides;const float *world=nullptr,*bones=nullptr;int bone=0;float at[3]={},dist=99;bool leave=false;};      // at: middle of the head in the world; leave: comes to rest although near (Remix: somebody else is the nearest now)
static void collect(){      // state is 0: the desks are ours
 if(!fresh)return;fresh=false;for(int i=0;i<many;i++){const int r=tasks[i].row;auto& p=people[r];const auto& o=desk[r];if(o.made==p.who&&p.key){p.table=o.sim.now;p.shown=true;resets+=o.sim.resets;broken+=o.sim.broken;desk[r].sim.resets=desk[r].sim.broken=0;}}ready=true;}
static void ask(const std::vector<Ask>& now){
 const double t0=nowMs();const bool ours=state.load(std::memory_order_acquire)==0;if(ours)collect();
 {std::deque<Sew> in;{std::lock_guard<std::mutex> l(gate);in.swap(sewn);}for(auto& q:in){auto& c=coats[q.shape];c.c=q.c;c.bone=q.bone;c.state=q.c?2:-1;}if((g_presents&1023)==0)for(auto i=coats.begin();i!=coats.end();)if(i->second.state!=1&&g_presents-i->second.used>3600)i=coats.erase(i);else ++i;}
 traffic();askedAt=g_presents;asked=std::min<size_t>(32,now.size());for(auto& p:people)p.wanted=p.taken=false;for(int& r:rowOf)r=-1;
 // whom we know: the same hair, nearest to where it was
 const double t=nowMs()/1000;struct Pair{float d;int i,r;};std::vector<Pair> pairs;for(size_t i=0;i<asked;i++)if(now[i].guides)for(int r=0;r<Rows;r++){auto& p=people[r];if(p.key!=now[i].guides->mark||g_presents-p.seen>240)continue;const float d=same(p,now[i].at,t);if(d<90)pairs.push_back({d,int(i),r});}
 std::sort(pairs.begin(),pairs.end(),[](const Pair& a,const Pair& b){return a.d<b.d;});for(auto& q:pairs)if(rowOf[q.i]<0&&!people[q.r].taken){rowOf[q.i]=q.r;people[q.r].taken=true;}
 std::vector<std::pair<float,int>> order;for(size_t i=0;i<asked;i++){const auto& a=now[i];if(!a.guides)continue;const int best=rowOf[i];if(a.dist<swings&&!a.leave)order.push_back({a.dist*(best>=0&&people[best].k>0?.85f:1.f),int(i)});}
 std::sort(order.begin(),order.end());if(order.size()>Near)order.resize(Near);
 for(auto& o:order){const auto& a=now[o.second];int r=rowOf[o.second];if(r<0){for(int k=0;k<Rows;k++)if(!people[k].taken&&(!people[k].key||g_presents-people[k].seen>3||people[k].k<=0)&&(r<0||people[k].seen<people[r].seen))r=k;if(r<0)continue;auto& p=people[r];p=Person();p.key=a.guides->mark;p.who=++serial;p.taken=true;p.time=p.when=t;memcpy(p.at,a.at,12);rowOf[o.second]=r;}people[r].wanted=true;}
 late+=!ours;int m=0;for(size_t i=0;i<asked;i++){const int r=rowOf[i];if(r<0)continue;const auto& a=now[i];auto& p=people[r];const float dt=float(std::min(1.,std::max(0.,t-p.time)));if(const float w=float(t-p.when);w>1e-4f){for(int k_=0;k_<3;k_++){const float v=(a.at[k_]-p.at[k_])/w;p.v[k_]+=(v-p.v[k_])*.5f;}p.when=t;}memcpy(p.at,a.at,12);p.seen=g_presents;const float goal=p.wanted?sat((swings-a.dist)*.7f):0;const float step=std::min(.05f,dt)*2.5f;if(p.shown||goal<p.k)p.k+=std::min(step,std::max(-step,goal-p.k));
  if(!p.wanted&&p.k<=0){p.key=0;p.shown=false;rowOf[i]=-1;continue;}if(!ours)continue;p.time=t;
  auto& q=tasks[m++];q.row=r;q.who=p.who;q.g=a.guides;q.head=pose(a.world,a.bones,a.bone);q.dt=dt;q.air=air(a.at);q.coat.reset();const Worn* w=nullptr;for(auto& c:worn)if(g_presents-c.frame<=2&&apart2(c.at,a.world+12)<.0225f)w=&c;
  if(w){auto c=coats.find(w->shape);if(c!=coats.end())q.coat=c->second.c;q.chest=w->chest;}else q.chest=pose(a.world,a.bones,std::min(47,a.guides->below));}
 if(ours&&m){many=m;fresh=true;state.store(1,std::memory_order_release);go();}drawing+=nowMs()-t0;heads+=m;
}
static void tell(){if(++frames>=600){Log("hair that moves: %.1f heads a frame, its thread %.3f ms, drawing thread %.3f ms a frame; %ld frames without a new table, set back %d times, %d broken, %zu coats",double(heads)/frames,cost/frames,drawing/frames,late,resets,broken,coats.size());frames=heads=late=0;cost=drawing=0;resets=broken=0;}}
// For Remix (NpcRtx.h), which draws one person after the other: the table of the hair with these guides at this place as it was after the last frame, nullptr if it does not move. much: how far it counts
static const float* of(uint64_t mark,const float* at,float& much){if(state.load(std::memory_order_acquire)==0)collect();const Person* b=nullptr;float d=90;const double t=nowMs()/1000;for(auto& p:people)if(p.key==mark&&p.shown&&p.k>0&&!p.table.empty()&&g_presents-p.seen<=3){const float l=same(p,at,t);if(l<d){d=l;b=&p;}}if(!b)return nullptr;much=b->k;return b->table.data();}
// before the hairs are drawn. true: at least one head moves; turns() says how for the i-th of those asked for
static bool take(IDirect3DDevice9* mk){
 if(askedAt!=g_presents)return false;const double t0=nowMs();if(state.load(std::memory_order_acquire)==0)collect();bool any=false;for(auto& p:people)any|=p.shown&&p.k>0;
 tell();
 if(!any)return false;if(!table&&FAILED(mk->CreateTexture(1024,Rows,1,D3DUSAGE_DYNAMIC,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,&table,nullptr))){table=nullptr;return false;}
 D3DLOCKED_RECT q;if(FAILED(table->LockRect(0,&q,nullptr,D3DLOCK_DISCARD)))return false;for(int r=0;r<Rows;r++){auto& p=people[r];if(!p.shown||p.k<=0||p.table.empty())continue;float* o=(float*)((BYTE*)q.pBits+r*q.Pitch);const size_t m=std::min<size_t>(4096,p.table.size());if(p.k>=1){memcpy(o,p.table.data(),m*4);continue;}      /* somebody who has just come near, or goes away, moves less */ const __m128 k=_mm_set1_ps(p.k),one=_mm_setr_ps(0,0,0,1);for(size_t i=0;i+3<m;i+=4)_mm_storeu_ps(o+i,_mm_add_ps(one,_mm_mul_ps(_mm_sub_ps(_mm_loadu_ps(&p.table[i]),one),k)));}
 table->UnlockRect(0);drawing+=nowMs()-t0;return true;
}
static HairPass::Turns turns(size_t i,const HairPass::Card& c){HairPass::Turns o;if(askedAt!=g_presents||i>=asked||rowOf[i]<0||!table)return o;const auto& p=people[rowOf[i]];if(!p.shown||p.k<=0||!c.guides||c.guides->mark!=p.key)return o;o.t=table;o.row=(rowOf[i]+.5f)/Rows;return o;}
static void lost(){if(table){table->Release();table=nullptr;}}
}
