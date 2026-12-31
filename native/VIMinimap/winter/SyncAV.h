// FusionFix may have queued the scene before the next script packet arrived.
// Keep a coherent pair. Never extrapolate a wheel independently from its body.
namespace Sync {
static Packet prior;
static Wheels::Set rigs;
static int num;
static float sampledTime=-1;
static LONG epoch=-1;
static P camera();
// The one place where the script's camera gives way to the picture's. While a scene of the game plays the script reads a camera that stands still (Snow1434: two minutes at one
// spot), so snow, tracks, flakes and light were made around the wrong place. More than 8 m apart: the picture is right, from its first draw on; so there is no way back
// to jump over either, the two simply agree again. At 8 m and less the finer rules of choose() stay. Under RTX the camera comes from RxEye.h: 3 m or 10 degrees there, for it is the picture before. winter_tune eye=0: as before.
static bool own(){
 if(T_eye<.5f)return false;P eye,dir;const bool rx=IsRemix();
 if(rx){RxEye::compare(f.cam,f.dir);if(!RxEye::get(eye,dir))return false;}else{if(sampled!=g_presents)return false;eye=camera();dir=P{vp[3],vp[7],vp[11]}.unit();}
 const P d=eye-f.cam;if(!(d.dot(d)>(rx?9.f:64.f)||(rx&&dir.dot(f.dir)<.985f))||!(d.dot(d)<1e10f))return false;
 static LONG times=0;static DWORD told=0;times++;if(GetTickCount()-told>5000){told=GetTickCount();Log("winter camera: the picture's is %.0f m from the script's, taken (%ld pictures so far): %.1f %.1f %.1f",d.len(),times,eye.x,eye.y,eye.z);}
 f.cam=eye;f.dir=dir;return true;
}
static void begin(){
 if(epoch==g_presents)return;
 std::lock_guard<std::mutex> lock(m);sampledTime=tx.time;epoch=g_presents;own();
}
static void remember(){
 num=count;rigs=Wheels::pending;
 memcpy(&prior,&tx,48+num*sizeof(Record));
}
static P camera(){
 P x={vp[0],vp[4],vp[8]},y={vp[1],vp[5],vp[9]},z={vp[3],vp[7],vp[11]};
 P cyz=y.cross(z);
 float den=x.dot(cyz);
 if(!(fabsf(den)>.00001f))return tx.cam;
 return (cyz*vp[12]+z.cross(x)*vp[13]+x.cross(y)*vp[15])*(-1.f/den);
}
// Script transforms can precede the visible suspension by one update
// during rapid rotation about a nearly stationary pivot. Predict only
// pitch and roll, preserving the common pose for the panels and wheels.
static void angularUpdate(bool qa){
 struct History{P p,x,y;float time,id,model,limit;P side,forward;float interval;};
 static History h={};
 for(int i=0;i+2<n;i++){
  Record& body=f.list[i];
  const Record& car=f.list[i+2];
  if(body.k!=8||car.k!=22||car.h<.5f)continue;
  P x=body.b,y={body.alpha,body.meta,body.last},z=x.cross(y).unit();
  float dt=f.time-h.time;
  bool same=h.id==car.w&&h.model==body.w;
  if(!same||dt!=0.f){
   P gap=body.a-h.p;
   float turn=0;
   P side=x,along=y;
   if(same&&dt>.003f&&dt<.058f&&gap.dot(gap)<.0016f&&car.a.dot(car.a)<.36f&&
      x.dot(h.x)>.996f&&y.dot(h.y)>.996f){
    float r=(x-h.x).dot(z),p=(y-h.y).dot(z);
    float a=sqrtf(r*r+p*p);
    // Reject idle vibration. Bound the lead to one normal frame.
    // The pose sampled at t reflects the preceding simulation step.
    // Its measured arc spans that step's time, not the new step's.
    // Estimate angular speed in seconds to tolerate uneven frame times.
    float priorDt=h.interval>.003f&&h.interval<.058f?h.interval:dt;
    float span=std::min(2.35f,std::max(.35f,dt/priorDt));
    turn=std::min(.034f,a*std::min(1.56f,span))*sat((a/priorDt-.17f)*4.8f);
    turn*=sat((.36f-car.a.dot(car.a))*4.f);
    if(turn>0.f){
     float lead=turn/a;
     side=(x+z*(r*lead)).unit();
     P axis=y+z*(p*lead);
     along=(axis-side*axis.dot(side)).unit();
    }
   }
   h={body.a,x,y,f.time,car.w,body.w,turn,side,along,same?dt:0.f};
  }
  if(h.limit>0.f&&(!same||dt!=0.f)){
   body.b=h.side;body.alpha=h.forward.x;body.meta=h.forward.y;body.last=h.forward.z;
   if(qa)Log("BY angle %d t=%.4f lead=%.4f before=%.5f,%.5f after=%.5f,%.5f",
     g_presents,f.time,h.limit,x.z,y.z,h.side.z,h.forward.z);
  }
  return;
 }
}
static void load(bool rx){
 std::lock_guard<std::mutex> lock(m);
 bool valid=!rx&&sampled==g_presents&&num>0&&prior.detail>0&&tx.detail>0&&
            tx.time>prior.time&&tx.time-prior.time<.101f;
 float a=0,b=0;
 bool older=false;
 if(valid){
  P eye=camera();
  a=(tx.cam-eye).len();b=(prior.cam-eye).len();
  // GET_ROOT_CAM still represents the preceding view when the script
  // reads the new physics pose. The exact match therefore labels an
  // advance over the world being drawn. A stationary camera carries
  // no timing information, so latch the start of the scene there.
  bool movingView=(tx.cam-prior.cam).len()>.008f;
  older=(movingView&&a<.004f)||(sampledTime==prior.time&&(!movingView||a<.008f));
 }
 n=older?num:count;Wheels::current=older?rigs:Wheels::pending;
 memcpy(&f,older?&prior:&tx,48+n*sizeof(Record));
 static int qa=GetFileAttributesA("winter_trace.flag")!=INVALID_FILE_ATTRIBUTES;
 angularUpdate(qa);
 // At an orbit cut the script view may still be on the other side
 // of the car. Use the camera actually drawing this pass for culling.
 if(rx)own();
 if(!rx&&sampled==g_presents){
  own();
  P eye=camera(),direction={vp[3],vp[7],vp[11]};
  P diff=eye-f.cam;
  float gap=diff.dot(diff);
  if(gap<400.f&&(gap>.3025f||direction.dot(f.dir)<.985f)){
   if(qa)Log("BW cull %d gap=%.3f dot=%.3f",g_presents,sqrtf(gap),direction.dot(f.dir));
   f.cam=eye; f.dir=direction.unit();
  }
 }
 if(qa){
  for(unsigned j=0;j<Wheels::current.count;j++){
   auto& rig=Wheels::current.poses[j];
   int index=rig.at;
   if(index+2>=n||f.list[index+2].k!=22||f.list[index+2].h<.5f)continue;
   auto& x=rig.hub[0].axle;
   Log("BK axis %d t=%.4f bone=%.4f,%.4f sim=%.4f steer=%.4f desired=%.4f gas=%.4f speed=%.3f",
     g_presents,f.time,x.x,x.y,f.list[index+1].last,rig.actual,rig.desired,rig.pedal,f.list[index+2].a.len());
   break;
  }
  for(int i=0;i+2<n;i++){
   const Record& k=f.list[i+2];
   if(f.list[i].k!=8||k.k!=22||k.h<.5f||k.a.dot(k.a)<2)continue;
   Wheels::select(i);
   P radial=Wheels::active?Wheels::active[0].radial:P{};
   Log("AV align %d t=%.4f start=%.4f last=%.4f gaps=%.4f,%.4f prior=%d speed=%.3f roll=%.3f radial=%.3f,%.3f",
     g_presents,f.time,sampledTime,tx.time,a,b,older,k.a.len(),f.list[i+1].meta,radial.y,radial.z);
   break;
  }
 }
}
}
