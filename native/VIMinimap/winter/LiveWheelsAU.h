// Read the same wheel transforms that IV6's suspension code uses. Only on
// the script tick. No vehicle pointers or bone pointers reach the renderer.
namespace Wheels {
struct Hub { P at,axle,radial; };
struct Rig { int at; Hub hub[4]; float desired,actual,pedal; };
struct Set { unsigned count; Rig poses[16]; };
static Set pending={},current={};
static const Hub* active=nullptr;
static unsigned hits,tries,used,skips;
static bool read(int handle,P pos,P a,P b,Rig& rig);
// Why a car's wheels could not be read, and the largest scale met. The game draws cars with wheels of their own size through scaled bones.
static unsigned refusedBody=0,refusedPlace=0,refusedSkew=0,scaled=0;static float mostScale=1;
// An idle body rocks on its suspension when a door opens. Grounded
// wheel centres should not follow the body heave. Pin only vertical
// sub-travel at rest, and never carry it into steering or a rolling car.
static void grounded(int handle,const Record& car,P v,float time,Rig& rig){
 struct Rest {int key; float stamp; P origin; P hubs[4];};
 static Rest slots[64]={};
 Rest& state=slots[(unsigned(handle)*2654435769u)>>26];
 P x=car.b,y={car.alpha,car.meta,car.last},z=x.cross(y).unit();
 P gap=car.a-state.origin;
 bool parked=v.dot(v)<.035f*.035f;
 bool hold=parked&&handle==state.key&&time>=state.stamp&&time-state.stamp<.24f&&
  gap.x*gap.x+gap.y*gap.y<.018f*.018f&&fabsf(gap.z)<.058f;
 if(!hold){state.origin=car.a;state.key=parked?handle:-1;}
 state.stamp=time;
 for(int j=0;j<4;j++){
  P& h=rig.hub[j].at;
  P p=car.a+x*h.x+y*h.y+z*h.z;
  P d=state.hubs[j]-p;
  if(hold&&fabsf(d.z)<.064f&&d.x*d.x+d.y*d.y<.0016f){
   h=h+P{x.z,y.z,z.z}*d.z;
  }else state.hubs[j]=p;
 }
}
// The stationary bone follows the previous physics sample. At rest
// the inside front tyre uses the full steering angle and the outside
// uses 75 percent. Keep real bone rotation whenever available.
static void rollingYaw(int handle,float t,P speed,Rig& rig,bool own=false){
 // The player's steering must survive traffic that hashes to the same slot.
 struct Sample {int id;float stamp,angle,shown;};
 static Sample last[65]={};
 auto& prev=last[own?64:((unsigned(handle)*2654435769u)>>26)];
 float angle=rig.actual;
 if(!(fabsf(angle)<.90f && fabsf(rig.desired)<1.1f))return;
 if(prev.id==handle&&t>=prev.stamp&&t-prev.stamp<.080f)
  angle=t==prev.stamp?prev.shown:prev.angle;
 if(prev.id!=handle||prev.stamp!=t)prev={handle,t,rig.actual,angle};
 if(speed.dot(speed)<.0025f||fabsf(angle)<.001f)return;
 for(int j=0;j<2;j++){
  P& axis=rig.hub[j].axle;
  if(fabsf(axis.y)>.0009f||fabsf(axis.x)<.98f)continue;
  float turn=angle*((j==0)==(angle>0.f)?1.f:.75f);
  float length=sqrtf(axis.x*axis.x+axis.y*axis.y)*(axis.x<0.f?-1.f:1.f);
  axis.x=cosf(turn)*length;
  axis.y=sinf(turn)*length;
 }
}
static void capture(const Packet& q,int n){
 pending.count=0;
 // Maximum visible range of the tread material plus a margin for motion.
 for(int i=0;i+2<n&&pending.count<16;i++){
  auto& r=q.list[i];
  if(r.k!=8||q.list[i+1].k!=13||q.list[i+2].k!=22)continue;
  P d=r.a-q.cam;if(d.dot(d)>14*14)continue;
  auto& result=pending.poses[pending.count];
  if(read(int(q.list[i+2].w),r.a,r.b,P{r.alpha,r.meta,r.last},result)){
   grounded(int(q.list[i+2].w),r,q.list[i+2].a,q.time,result);
   rollingYaw(int(q.list[i+2].w),q.time,q.list[i+2].a,result,q.list[i+2].h>.5f);
   result.at=i;++pending.count;
  }
 }
}
static void select(int slot){
 active=nullptr;
 for(unsigned i=0;i<current.count;i++)if(current.poses[i].at==slot){
  active=current.poses[i].hub;break;
 }
}
static bool place(int wheel,P axis,P forward,P up,P origin,P& center,P& axle,P& radial){
 tries++;
 if(!active)return false;
 const Hub& h=active[wheel];
 auto world=[&](P s){return axis*s.x+forward*s.y+up*s.z;};
 P q=world(h.at)+origin;P offset=q-center;
 if(!(offset.dot(offset)<.29f*.29f)||!(fabsf(h.axle.x)>.7f)){skips++;return false;}
 center=q;axle=world(h.axle).unit();
 if(axle.dot(axis)<0)axle=axle*(-1);
 radial=world(h.radial).unit();
 hits++;return true;
}
static void report(){
 Log("winter wheel bones %u/%u axle mismatches %u",hits,tries,skips);
 hits=tries=skips=0;
}
}
