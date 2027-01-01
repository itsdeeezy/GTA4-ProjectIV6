// Every moving car within 97 m (TrailsAtOnce = 0: 70 m) presses its own tracks, from the matrices the game draws it with (LivePose). The drawing thread
// only notes how far each wheel has rolled; the builder thread loads the ground there and cuts the snow, so no mark is ever lost.
// A script did this before for the four nearest cars only: their tracks began and ended in the middle of the street.
namespace Rolling {
struct Rig{float fx=.79f,fy=1.38f,rx=.79f,ry=-1.38f,w=.22f;};
static std::mutex gate;static std::unordered_map<int,Rig> rigs;struct Press{Record r;int car=0,wheel=-1;float at=0;};
// What a wheel has just pressed, for the strips the ray tracer shows until the ground there is built anew (Strips.h).
struct Step{P p,d;float half,len,did,load,at,rolled;int car,wheel;float distance9=0;bool joint9=false;};static std::vector<Step> steps;static std::atomic<bool> tell{false};
static std::vector<Press> queue;static int pressed=0,lost=0,late=0;
static void know(int handle,const Rig& r){std::lock_guard<std::mutex> l(gate);// A pool slot has only one live generation. Do not evict a moving bike when traffic churns.
 const int slot=handle>>8;
 static std::unordered_map<int,int> live;
 auto old=live.find(slot);if(old!=live.end()&&old->second!=handle)rigs.erase(old->second);
 live[slot]=handle;rigs[handle]=r;}
struct Car{P last[4];float phase[4];float at=-9,run=0,v=0,moved=-9;bool on=false,back=false,bike=false;};      // v = metres a second, moved = when it last went on
static std::unordered_map<int,Car> cars;
static void follow(bool rx){                               // drawing thread, once a frame
 const auto* s=LivePose::current(rx);if(!s||amount<=0)return;static float asked=0;if(f.time<asked)cars.clear();asked=f.time;
 if(cars.size()>400)for(auto it=cars.begin();it!=cars.end();)it=f.time-it->second.at>3?cars.erase(it):std::next(it);
 std::lock_guard<std::mutex> l(gate);const bool more=T_trails>.01f;const float reach=more?97.f:69.f,tail=more?1.f:0.f;tell=rx&&more;
 for(int i=0;i<s->n;i++){
  const CarRow& c=s->row[i];const P o={c.p[0],c.p[1],c.p[2]},x={c.x[0],c.x[1],c.x[2]},y={c.y[0],c.y[1],c.y[2]};
  Car& q=cars[c.handle];const float gap=f.time-q.at;auto r=rigs.find(c.handle);const Rig g=r==rigs.end()?Rig{}:r->second;
  P now_[4];for(int k=0;k<4;k++)now_[k]=o+x*(k&1?(k<2?g.fx:g.rx):-(k<2?g.fx:g.rx))+y*(k<2?g.fy:g.ry);
  const bool bike=g.fx<.30f&&g.rx<.30f;
  const bool fresh=!q.on||q.bike!=bike||gap>.6f||gap<0||c.z[2]<.55f||(now_[0]-q.last[0]).len()>4.f+gap*60;q.at=f.time;q.bike=bike;q.on=c.z[2]>=.55f;
  if(fresh){q.run=0;for(int k=0;k<4;k++){q.last[k]=now_[k];q.phase[k]=hash(UINT(c.handle)*7u+k);}continue;}
  P go=now_[0]-q.last[0];go.z=0;const float len=go.len();if(len<.42f)continue;{const float took=f.time-q.moved;q.v=took>.001f&&took<.5f?mix(q.v,std::min(90.f,len/took),.5f):0;q.moved=f.time;}
  // The rear wheels run in the tracks of the front ones unless the car turns or slides.
  // A track begins within two metres, far off within ten (a car that has just come into being there), never with a square cut.
  const float ahead=(f.cam-now_[0]).len(),fade=smooth((q.run+.3f+.4f*tail)/(2.f-.6f*tail+(8.f-5.f*tail)*sat((ahead-12)*.06f)))*sat((reach-ahead)/3.5f);const float piece=q.run<1.2f||ahead>reach-5?.36f:.72f;q.run+=len;
  P turn=go*(1/len);const bool straight=fabsf(turn.dot(x))<.045f;const bool back=turn.dot(y)<0;q.back=back;
  for(int k=0;k<4;k+=(bike?2:1)){P d=now_[k]-q.last[k];d.z=0;const float L=d.len();if(L<.05f||L>12){q.last[k]=now_[k];continue;}
   if(!straight||(k<2)!=back){d=d*(1/L);const int parts=std::max(1,int(ceilf(L/piece)));
    for(int j=0;j<parts;j++){const float t=(j+.5f)/parts;P p=q.last[k]+(now_[k]-q.last[k])*t;
     if(queue.size()<6000)queue.push_back({{10,p,d,g.w,L/parts+.02f,.94f*fade,fmodf(q.phase[k]+L*j/(parts*1.23f),1.f),L/(parts*1.23f)},c.handle,k,now});else late++;}
    q.phase[k]=fmodf(q.phase[k]+L/1.23f,1.f);}
   q.last[k]=now_[k];}
 }
}
static void put(const Record& r){std::lock_guard<std::mutex> l(gate);if(queue.size()<6000)queue.push_back({r});}
static bool press(){                                       // builder thread
 static std::vector<Press> list;{std::lock_guard<std::mutex> l(gate);if(queue.empty())return false;list.swap(queue);queue.clear();}static std::vector<Step> did;did.clear();
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);
 for(Press& e:list){Record& r=e.r;
  float z,q;const float R=.75f;bool ok=Land::read(r.a.x,r.a.y,z,q,Land::load);for(int k=0;k<4;k++){float a,b;Land::read(r.a.x+(k&1?R:-R),r.a.y+(k&2?R:-R),a,b,Land::load);}
  if(!ok||(r.k==10&&(r.a.z-z>1.9f||r.a.z-z<-.35f))){lost++;continue;}if(r.k==10)r.a.z=z;
  {Behind lock(1);pressedAt=e.wheel<0?0:e.at;wheelDid=0;cut(r);pressedAt=0;pressed++;}
  if(e.wheel>=0&&tell&&did.size()<4000)did.push_back({r.a,r.b,r.w*.5f,r.h,wheelDid,r.alpha,now,e.at,e.car,e.wheel});
 }
 if(!did.empty()){std::lock_guard<std::mutex> l(gate);if(steps.size()<8000)steps.insert(steps.end(),did.begin(),did.end());}
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);list.clear();return true;
}
// From the wheel to the picture: how many marks came within .1 .2 .5 1 s, how many later, and the longest.
static int came[5]={};static float cameLast=0;static void arrived(float took){if(took<0||took>60)return;came[took<=.1f?0:took<=.2f?1:took<=.5f?2:took<=1?3:4]++;cameLast=std::max(cameLast,took);}
static void report(){int all=0;for(int n:came)all+=n;if(all)Log("trail behind a wheel: %d marks, in the picture within .1 s %.1f %%, .2 s %.1f %%, .5 s %.1f %%, 1 s %.1f %%, longest %.2f s",all,100.*came[0]/all,100.*(came[0]+came[1])/all,100.*(came[0]+came[1]+came[2])/all,100.*(all-came[4])/all,cameLast);memset(came,0,sizeof came);cameLast=0;if(pressed||lost||late)Log("tyre marks: %d pressed, %d off the ground, %d too many",pressed,lost,late);pressed=lost=late=0;}
}
static void later(const Record& r){Rolling::put(r);}
