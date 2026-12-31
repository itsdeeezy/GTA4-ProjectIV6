// Work for a thread of its own: ice on glass (Rime.h) and snow on doors (Stuck.h). With wipers going the ice of a windscreen is made anew at every
// step of the blades, 6 to 19 ms each time, and that was the longest frame of a drive. The game's thread now only says what it needs, nearest
// first, and takes over one finished sheet a frame; until then the last one stays. VIWinter.ini SideWork = 0: made where it is needed, as before.
namespace Beside {
struct Job{int state=0;UINT turn=0;int kind=0,car=0,key=0;UINT id=0;bool rx=false,good=false,none=false;float worth=1e9f;double ms=0;      // 0 free, 1 waits, 2 is being made, 3 finished
 int f0=0,f1=0,gone=0,hot=0,path=0;const void* blades=nullptr;float swept=0,level=0;P wind={};std::shared_ptr<const Dents::Table> bent;
 Skin::Atlas atlas;std::vector<Coat::Out> v;std::vector<UINT> t;std::vector<remixapi_HardcodedVertex> r;};
static Job jobs[2],wants[2],inlineJob;static std::mutex gate;static std::condition_variable bell;static bool awake=false;static UINT turns=0;static int builds=0;static double spent=0,worst=0,handed=0;
static void (*make[2])(Job&)={};static void (*take[2])(IDirect3DDevice9*,Job&)={};
static bool on(){static int is=-1;if(is<0)is=GetPrivateProfileIntA("Winter","SideWork",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;return is==1&&!Coat::direct;}
static void build(Job& j){
 const double t0=LivePose::seconds();j.good=false;j.none=false;j.v.clear();j.t.clear();
 try{make[j.kind](j);if(j.good&&j.rx){Coat::sheer(j.v,j.t);Coat::dress(j.v,j.r);}}catch(...){j.good=false;}j.ms=1000*(LivePose::seconds()-t0);
}
static void work(){Short::guard("snow of moving parts",[]{
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 for(;;){Job* j=nullptr;{std::unique_lock<std::mutex> hold(gate);bell.wait(hold,[&]{j=nullptr;for(auto& q:jobs)if(q.state==1&&(!j||q.turn<j->turn))j=&q;return j!=nullptr;});j->state=2;}
  {Coat::Turn wait;build(*j);}std::lock_guard<std::mutex> hold(gate);j->state=3;}
});}
static void order(const Job& w){                             // copies the wish, not the lists
 auto put=[](Job& to,const Job& w){to.kind=w.kind;to.car=w.car;to.key=w.key;to.id=w.id;to.rx=w.rx;to.worth=w.worth;to.f0=w.f0;to.f1=w.f1;to.gone=w.gone;to.hot=w.hot;to.path=w.path;to.blades=w.blades;to.swept=w.swept;to.level=w.level;to.wind=w.wind;if(T_bentice>.5f)to.bent=w.bent;else to.bent.reset();};      // the dents too: without them a sheet never carried the number of its car's dents, so every dented car had its ice made anew in every picture, 140 a second (Snow1590)
 if(w.worth<wants[0].worth){put(wants[1],wants[0]);put(wants[0],w);}else if(w.worth<wants[1].worth)put(wants[1],w);
}
static void begin(IDirect3DDevice9* d){
 Job* done=nullptr;{std::lock_guard<std::mutex> hold(gate);for(auto& q:jobs)if(q.state==3&&(!done||q.turn<done->turn))done=&q;}
 if(done){const double t0=LivePose::seconds();take[done->kind](d,*done);handed=std::max(handed,1000*(LivePose::seconds()-t0));builds++;spent+=done->ms;worst=std::max(worst,done->ms);      // nobody else touches a finished one
  if(done->v.capacity()>30000){std::vector<Coat::Out>().swap(done->v);std::vector<UINT>().swap(done->t);std::vector<remixapi_HardcodedVertex>().swap(done->r);}}
 bool any=false;{std::lock_guard<std::mutex> hold(gate);if(done)done->state=0;
  for(auto& w:wants){if(w.worth>1e8f)continue;bool busy=false;Job* place=nullptr;for(auto& q:jobs)if(q.state)busy|=q.kind==w.kind&&q.car==w.car;else place=&q;
   if(!busy&&place){Job& p=*place;p.kind=w.kind;p.car=w.car;p.key=w.key;p.id=w.id;p.rx=w.rx;p.f0=w.f0;p.f1=w.f1;p.gone=w.gone;p.hot=w.hot;p.path=w.path;p.blades=w.blades;p.swept=w.swept;p.level=w.level;p.wind=w.wind;p.bent=w.bent;p.turn=++turns;p.state=1;any=true;}w.worth=1e9f;}}
 if(any){if(!awake){awake=true;Coat::grit(1,1);std::thread(work).detach();}bell.notify_one();}
}
static void now(IDirect3DDevice9* d,Job& j){build(j);take[j.kind](d,j);}
static void report(){if(builds)Log("ice and door snow beside the game: %d made, %.2f ms each, worst %.2f; on the game's thread at most %.3f ms",builds,spent/builds,worst,handed);builds=0;spent=worst=handed=0;}
}
