// Local samples on solid paint, with tyre dimensions from the wheel fit data.
struct SaltPoint{P v[3];};
struct SaltFace{P v[3],normal;float u[3],vcoord[3],fade[3];};
struct Underbody{float radius,width,rim,x[2][3];std::vector<SaltFace> salt;};
static std::unordered_map<UINT,Underbody> shoes;static std::unordered_map<int,float> rims;static bool hoopsShown();      // rims: radius of the rim of each car, by its handle (Hoops.h)
static void readShoes(){
 FILE* fp=open("slush.bin");if(!fp)return;
 char name[24];UINT n;
 if(fread(&n,4,1,fp)==1&&n==0x32445649)
 while(shoes.size()<150&&fread(name,24,1,fp)==1&&fread(&n,4,1,fp)==1&&n<=5500){
  UINT h=0;name[23]=0;
  for(char* s=name;*s;s++){h+=*s;h+=h<<10;h^=h>>6;}
  h+=h<<3;h^=h>>11;h+=h<<15;
  float rig[9];
  if(fread(rig,4,9,fp)!=9||rig[0]<.15f||rig[0]>.7f)break;
  auto &w=shoes[h];w.radius=rig[0];w.width=rig[1];w.rim=rig[2];
  memcpy(w.x,rig+3,24);
  std::vector<SaltPoint> raw(n);
  if(fread(raw.data(),sizeof(SaltPoint),n,fp)!=n){shoes.erase(h);break;}
  // Anchor the spray at the rocker height. Clearances vary by model.
  float base=1.f;
  for(auto& tri:raw)for(P p:tri.v)
   if(fabsf(p.x)>.8f*w.x[0][0]&&p.y<w.x[0][1]&&p.y>w.x[1][1])
    base=std::min(base,p.z-w.x[p.y>0?0:1][2]);
  float offset=.24f-.133f*sat((std::min(.07f,base)+.093f)*6.3f);
  if(base==1.f)offset=.184f;
  // Bake local projection and skip faces outside the salt region before rendering.
  for(auto& tri:raw){
   SaltFace face;float minV=1.f;
   for(int i=0;i<3;i++){
    P p=face.v[i]=tri.v[i];float axle=p.y>0?w.x[0][2]:w.x[1][2];
    float dist=std::min(fabsf(p.y-w.x[0][1]+.39f),fabsf(p.y-w.x[1][1]+.39f));
    float fan=sat(1-dist*1.35f);
    float high=(p.z-axle+offset)/(.76f+fan*.57f);
    // Behind a wheel, ease splashes out before the uncoated moving door.
    float gap=std::min(w.x[0][1]-p.y,p.y-w.x[1][1]);
    // The door has no slush of its own, so the fender must be clean where it starts. The sill below runs on.
    face.fade[i]=1.f-(.35f+.65f*sat((high-.10f)*8.f))*Snow::smooth((gap-.20f)*3.6f);
    face.u[i]=sat(.50f+p.y*.105f+p.x*.077f);
    face.vcoord[i]=.005f+.48f*sat(high);
    minV=std::min(minV,face.vcoord[i]);
   }
   if(minV>.453f)continue;
   face.normal=(face.v[1]-face.v[0]).cross(face.v[2]-face.v[0]);
   w.salt.push_back(face);
  }
 }
 fclose(fp);Log("winter slush profiles %u",UINT(shoes.size()));
}
static Mesh brine;static std::vector<WORD> brineI;      // FusionFix: corners used by several triangles are there once, brineI says which (138 KB a car and picture were 39)
static bool grimed=false;      // Grime.h dirties the body of the car that is drawn now: no salt line from here
static bool Land_at(float x,float y,float z,float& road){float f;return Snow::Land::peek(x,y,road,f)&&fabsf(road-z)<.48f;}
static float rollingFit(float fit,float speed){
 return fit+std::max(0.f,-.004f-fit)*Snow::smooth((speed-.20f)*2.f);
}
// The snow on a tyre for the ray tracer. It used to be laid in the world anew in every picture (32 meshes and 16 MB a second, Snow1470), although only the wheel turns:
// one sleeve per tyre size, side and strength now lies in the wheel's own space (x = axle, y = rolling way, z = up) and is only placed. At most two are made in a picture.
static remixapi_MeshHandle upload(int k,const Mesh& b,uint64_t id,bool court,bool shelf);static void place(remixapi_MeshHandle h,int k,const Item& a,const P* basis,unsigned category,bool twoSides);
namespace Sleeves {
struct One{remixapi_MeshHandle h=nullptr;LONG used=0;};static std::unordered_map<uint64_t,One> all;static LONG at=-1;static int fresh=0;static uint32_t serial=0;constexpr int Steps=12;struct Laid{uint64_t k;Item at;P frame[3];};static std::vector<Laid> laid;static bool whole=true;
static uint64_t key(UINT model,int hand,int segments,int step){return uint64_t(model)<<8|uint64_t(hand>0)<<6|uint64_t(segments==40)<<5|uint64_t(step);}
static int stepOf(float alpha){return std::clamp(int(alpha*Steps+.5f),1,Steps);}
static remixapi_MeshHandle get(UINT model,const Underbody& w,const float (*profile)[3],int hand,int segments,float alpha,DWORD tint){
 if(at!=g_presents){at=g_presents;fresh=0;if(all.size()>96)for(auto i=all.begin();i!=all.end();)if(g_presents-i->second.used>600){if(i->second.h)g_rx->DestroyMesh(i->second.h);i=all.erase(i);}else ++i;}
 const int step=stepOf(alpha);auto f=all.find(key(model,hand,segments,step));if(f!=all.end()){f->second.used=g_presents;return f->second.h;}
 if(fresh>=2){for(int n=1;n<Steps;n++)for(int k:{step-n,step+n})if(k>0&&k<=Steps){auto o=all.find(key(model,hand,segments,k));if(o!=all.end()){o->second.used=g_presents;return o->second.h;}}return nullptr;}
 ++fresh;const float side=w.width*.5f,treadDepth=w.radius-w.rim;const DWORD top=DWORD(255.f*step/Steps*.67f+.5f);static Mesh m;m.clear();m.reserve(36*segments);Vtx row[2][7];
 for(int k=0;k<=segments;k++){
  const float t=6.2831853f*k/segments,c=cosf(t),s=sinf(t);Vtx* now=row[k&1];Vtx* last=row[(k+1)&1];
  for(int l=0;l<7;l++){const float r=w.radius+((l==0||l==6)?.001f:.008f)-treadDepth*profile[l][1],lip=(l==0||l==6)?.055f:(l==1||l==5)?.58f:1.f;now[l]={P{hand*(side+.005f)*profile[l][0],r*s,r*c},(tint&0xffffff)|(DWORD(top*lip)<<24),(float)k/segments,.50f+.50f*profile[l][2]};}
  if(k)for(int l=0;l<6;l++){const Vtx A=last[l],B=now[l],C=last[l+1],D=now[l+1];if(hand>0)m.insert(m.end(),{A,C,B,B,C,D});else m.insert(m.end(),{A,B,C,C,B,D});}
 }
 One o;o.h=upload(9,m,0x4956365a80000000ull+(++serial),true,false);o.used=g_presents;if(!o.h)return nullptr;all.emplace(key(model,hand,segments,step),o);return o.h;
}
}
static void underbodyNow(UINT model,P origin,P a,P b,P z,const Record& state,bool rx,float dd,bool own,float driverSpeed,P velocity){
 const bool shared=!rx&&(brine.empty()?fast(2):!brineI.empty());const size_t used=shared?brineI.size():brine.size();      // as many triangles as before are let in
 if(dd>12*12||state.w<.04f||(!own&&used>42000))return;
 size_t initial=brine.size();
 auto it=shoes.find(model);if(it==shoes.end())return;
 auto& w=it->second;
 // Reserve the driver's four full treads and receiver faces as one unit.
 // Keep the traffic admission limit and stay within one FF draw.
 if(own&&used+3*w.salt.size()+5760>60000)return;
 P eye=f.cam-origin;
 P local={a.dot(eye),b.dot(eye),z.dot(eye)};
 auto toWorld=[&](P p){return origin+a*p.x+b*p.y+z*p.z;};
 float amount=sat(state.b.z)*sat(state.w*1.8f)*Snow::smooth((144-dd)/(own?32.f:65.f));
 if(amount<.03f)return;
 float light=rx?1.f:1-.47f*f.night;
 float diffuse=light*(rx?.81f:.71f);
 DWORD body=col(.95f*diffuse,.985f*diffuse,diffuse,amount*(rx?.94f:.75f));
 // Dirt darkens the tread snow. Keep the shoulder and the rim distinct.
 float wet=rx?.78f:1.f;
 DWORD tread=col(.70f*light*wet,.735f*light*wet,.762f*light*wet,amount*(rx?.67f:.75f));
 // Use the car's painted surface as the decal receiver. All adjacent
 // faces share UVs. The texture sets the salt line, never the mesh edge.
 if(!grimed)for(auto& tri:w.salt){
  // The gameplay camera can switch sides before its script pose
  // changes. Keep the complete driver coating through the switch.
  if(!own&&tri.normal.dot(local-tri.v[0])<=0)continue;
  if(shared)for(int i=0;i<3;i++)brineI.push_back(WORD(brine.size()+i));
  for(int i=0;i<3;i++)
   brine.push_back({toWorld(tri.v[i]),(body&0xffffff)|(DWORD((body>>24)*tri.fade[i])<<24),tri.u[i],tri.vcoord[i]});
 }
 // One continuous tyre sleeve. Signed travel rotates the tread pattern.
 // The shoulder tapers under the tyre before the exposed rim begins.
 float cs=cosf(state.last),sn=sinf(state.last);
 const size_t paintEnd=brine.size();
 const int segments=(!own&&dd>90)?20:40;
 float stepCos=segments==40?.98768834f:.95105652f;
 float stepSin=segments==40?.156434465f:.30901699f;
 float phase=state.meta/w.radius;
 float c=cosf(phase),s=sinf(phase);
 float side=w.width*.5f;
 float treadDepth=w.radius-w.rim;
 const float profile[7][3]={
  {-.96f,.69f,.01f},{-.96f,.14f,.122f},{-.75f,0.f,.253f},
  {0,0,.5f},{.75f,0.f,.747f},{.96f,.14f,.878f},{.96f,.69f,.99f}};
 for(int j=0;j<4;j++){
  int rear=j/2;float hand=(j&1)?1.f:-1.f;
  auto t=w.x[rear];
  P hub=origin+a*(t[0]*hand)+b*t[1]+z*t[2];
  float rest=hub.z;
  P axle=(rear?a:a*cs-b*sn)*hand,along=rear?b:b*cs+a*sn;
  P radialUp=z,liveAxis,liveTop;
  bool live=Wheels::place(j,a,b,z,origin,hub,liveAxis,liveTop);
  // Seat a tyre on the collision survey, never on top of the deformable
  // powder. A physics rig can report an unloaded suspension pose during
  // entry. Do not glue jumping cars to the road or snap over curbs.
  int support=-1;
  float fit=0,road=0,rawHub=hub.z,surveySlope=-1;
  float corner[4],unused;bool level=Land_at(hub.x,hub.y,hub.z-w.radius,road);
  for(int k=0;level&&k<4;k++)level=Snow::Land::peek(hub.x+((k&1)?.5f:-.5f),hub.y+((k&2)?.5f:-.5f),corner[k],unused);
  if(level&&z.z>.90f){
   support=0;
   float slope=std::max(std::max(fabsf(corner[1]-corner[0]),fabsf(corner[2]-corner[0])),std::max(fabsf(corner[3]-corner[1]),fabsf(corner[3]-corner[2])));
   surveySlope=slope;
   float delta=road+w.radius-hub.z;
   // A low transient hub would put rubber below the actual pavement.
   // Use the nominal mount as an independent check for that case only.
   // Leave the narrow limit intact for upward travel and airborne cars.
   float trust=Snow::smooth((.125f-fabsf(delta))/.05f);
   if(delta>0.f){
    float expected=road+w.radius-rest;
    // A deep suspension stroke in low-speed reverse can put the entire
    // upper tread inside the fender. Only widen the upward allowance
    // on a slow, grounded, nearly level contact with live suspension.
    float give=own&&live&&expected>0.f?.034f*Snow::smooth((6.f-driverSpeed)*.36f)*Snow::smooth((.058f-slope)*50.f):0.f;
    if(own&&live&&expected>0.f&&delta>0.f){
     // A near-flat survey sometimes sits 11 cm above the nominal
     // mount even at 10 m/s. Keep the tread from falling through.
     give=std::max(give,.028f*Snow::smooth((.022f-slope)*83.f)*Snow::smooth((16.f-driverSpeed)*.24f));
    }
    float mount=Snow::smooth((.153f+give-fabsf(expected))/.063f);
    trust=std::max(trust,mount*Snow::smooth((.29f-delta)/.058f));
   }
   float weight=trust*Snow::smooth((.16f-slope)/.074f);
   if(!own)weight*=Snow::smooth((76.f-dd)/19.f);
   fit=weight*delta;
   // A surveyed road misses small obstacles. When a rolling bone moves
   // above it, let the rubber climb. Pulling it down more than the
   // tread thickness buries the top of the snow inside the rotating tyre.
   if(live && own && fit<-.004f)fit=rollingFit(fit,driverSpeed);
   // A curb can straddle one metre of survey. In that case the
   // rolling skeleton and the bilinear average can both be too low.
   // Recover only missing upward travel within one suspension stroke.
   if(live && own && driverSpeed>.2f && delta>0.f){
    float ramp=Snow::smooth((slope-.055f)*14.f)*Snow::smooth((.34f-slope)*9.f);
    float contact=Snow::smooth((.27f-fabsf(road+w.radius-rest))*8.f);
    // Keep the live contact within an extra 35 mm of travel only
    // where both suspension and survey support the rising tread.
    float stroke=Snow::smooth((.165f-fabsf(road+w.radius-rest))*17.f)*Snow::smooth((.18f-delta)*13.f);
    float reach=std::min(road+w.radius,rest+.024f+.035f*stroke);
    fit+=ramp*contact*std::min(.089f,std::max(0.f,reach-hub.z-fit));
   }
   fit*=Snow::smooth((z.z-.90f)*20.f);
   hub.z+=fit;
  }
  if(j==0&&(own||dd<46)&&model==1390084576u){
   static int qa=GetFileAttributesA("winter_trace.flag")!=INVALID_FILE_ATTRIBUTES;
   static float prevZ=0,oldFit=0,last=-1;
   if(qa&&own&&driverSpeed>.2f)
    Log("BR hub %d t=%.4f raw=%.4f final=%.4f rest=%.4f road=%.4f slope=%.4f live=%d pitch=%.4f speed=%.3f",g_presents,f.time,rawHub,hub.z,rest,road+w.radius,surveySlope,live,b.z,driverSpeed);
   float fz=(hub-origin).dot(z);
   if(qa&&(fabsf(prevZ-fz)>.006f||fabsf(oldFit-fit)>.006f||fabsf(f.time-last)>.21f)){
    Log("AX wheel t=%.3f local=%.4f fit=%.4f live=%d final=%.4f base=%.4f body=%.4f rest=%.4f",f.time,fz,fit,live,hub.z,road,origin.z,rest);
    prevZ=fz;oldFit=fit;last=f.time;
   }
  }
  if(live){
   axle=liveAxis*hand;
   along=z.cross(liveAxis).unit();radialUp=liveAxis.cross(along).unit();
  }
  if(own&&live&&surveySlope>=0.f&&driverSpeed>1.65f&&fabsf(hub.z-road-w.radius)<.067f){
   // The physics tick releases free powder. Fill the moving contact
   // between those emissions from the same interpolated hub as the tread.
   float roll=velocity.dot(along),slip=velocity.dot(axle);
   float speed=fabsf(roll);
   bool leading=(rear==0)==(roll>=0);
   P travel=along*(roll<0?-1.f:1.f);
   P point=hub;point.z=road;
   point=point+axle*(side*.85f);
   auto loose=[](P p){
    float ground,snow;return Snow::bed(p,.21f,ground,snow)?snow:0.f;
   };
   // Smoothed over time below, so each wheel asks the snow every fourth picture, and never waits for a helper.
   static struct{float d=0;UINT at=0,model=0;}ahead9[4];auto& ask=ahead9[j];const UINT pic=UINT(g_presents);float depth;
   if(fast(8)&&ask.model==model&&pic-ask.at<4+UINT(j)%2)depth=ask.d;
   else if(std::unique_lock<std::mutex> probe(Snow::guard,std::try_to_lock);fast(8)&&!probe.owns_lock()&&ask.model==model&&pic-ask.at<40)depth=ask.d;
   else{if(probe.owns_lock())probe.unlock();depth=.50f*loose(point+travel*.21f)+.32f*loose(point+travel*.43f)+.18f*loose(point);ask={depth,pic,model};}
   float feed=Snow::smooth((depth-.009f)*12.f)*Snow::smooth((speed+fabsf(slip)*.52f-1.45f)*.114f);
   // Residual entrained grains dissipate over about one wheel
   // diameter. Keep their density, never the last pose or direction.
   struct Dust{P point,dir;float time,feed,depth;UINT car;};
   static Dust cloud[4]={};
   auto& old=cloud[j];
   float dt=f.time-old.time;
   P delta=point-old.point;
   if(old.car==model&&dt>=0.f&&dt<.106f&&old.dir.dot(travel)>.82f&&delta.dot(delta)<5.76f){
    float decay=std::min(1.f,dt*(feed>old.feed?26.f:13.f)+delta.len()*.29f);
    feed=old.feed+(feed-old.feed)*decay;
    depth=old.depth+(depth-old.depth)*decay;
   }
   old={point,travel,f.time,feed,depth,model};
   float camera=Snow::smooth(((hub-f.cam).dot(f.dir)-1.35f)*.61f);
   float power=feed*camera*(leading?1.f:.65f)*Snow::smooth((z.z-.9f)*20.f);
   if(power>.015f){
    float lift=Snow::smooth((depth-.026f)*7.7f);
    float flow=sat(speed*.066f);
    float intensity=(.86f-.44f*f.night);
    // Expand a low fan into the slipstream. Fixed three lobes per
    // contact, no spawning queue, no persistence after loss of support.
    for(int l=0;l<3;l++){
     float t=(l+.55f)*.333333f;
     float pulse=sinf(phase*2.37f+j*1.85f+l*3.17f);
     float spread=(.20f+.53f*t)*(.55f+.45f*flow);
     float push=(.085f+.36f*t)*(.86f+.38f*lift);
     P p=point-travel*(.054f+t*(.36f+.62f*flow))+axle*(push-slip*(.028f*t));
     float rise=(.095f+.30f*t+.44f*lift*t)*(.72f+.51f*flow);
     p.z=road+std::min(depth,.16f)*.46f+rise*(.84f+.12f*pulse);
     float alpha=power*(1.f-.46f*t)*(.95f+.05f*pulse);
     float value=rx?intensity*alpha*.65f:intensity;
     bill(5,p,spread,rise*1.13f,col(.94f*value,.97f*value,value,(rx?.66f:.56f)*alpha),pulse*.32f);
    }
   }
  }
  if(rx&&T_sleeve>.5f){
   const P U=radialUp*c+along*s,V=along*c-radialUp*s,frame[3]={axle*hand,V,U};
   const Item at{hub,1,0,1,0};if(auto h=Sleeves::get(model,w,profile,int(hand),segments,amount,tread))place(h,9,at,frame,REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING,true);
   const uint64_t want=Sleeves::key(model,int(hand),segments,Sleeves::stepOf(amount));if(Sleeves::all.count(want))Sleeves::laid.push_back({want,at,{frame[0],frame[1],frame[2]}});else Sleeves::whole=false;
   continue;
  }
  if(!rx&&hoopsShown())continue;      // the snow is in the rubber itself (Hoops.h)
  P rel=f.cam-hub;
  // A camera behind a yawing car can see both treads. An absolute
  // lateral cutoff discarded an entire wheel while it was still in view.
  // Use the actual face directions and the existing depth test instead.
  // After a camera cut f.cam can still describe the preceding view.
  // At close range keep a complete sleeve for the depth test. A test
  // based on the angle change itself would fire one frame too late.
  const bool sleeve=own||dd<=56.25f;
  size_t treadStart=brine.size();
  float u=c,v=s;
  // Complete sleeves have a known size. Append the whole ring once.
  Vtx* dst=nullptr;
  if(shared)brine.resize(treadStart+7*(segments+1));
  else if(sleeve){
   brine.resize(treadStart+36*segments);
   dst=brine.data()+treadStart;
  }
  Vtx row[2][7];
  for(int k=0;k<=segments;k++){
   P radial=radialUp*u+along*v;
   float next=stepCos*u-stepSin*v;v=stepCos*v+stepSin*u;u=next;
   Vtx* at=row[k&1];Vtx* last=row[(k+1)&1];
   for(int l=0;l<7;l++){
    float shoulder=profile[l][0],depth=profile[l][1];
    float lift=(l==0||l==6)?.001f:.008f;
    P p=hub+radial*(w.radius+lift-treadDepth*depth)+axle*((side+.005f)*shoulder);
    float lip=(l==0||l==6)?.055f:(l==1||l==5)?.58f:1.f;
    DWORD wax=(tread&0xffffff)|(DWORD((tread>>24)*lip)<<24);
    at[l]={p,wax,(float)k/segments,.50f+.50f*profile[l][2]};
   }
   if(shared)memcpy(&brine[treadStart+7*k],at,sizeof(Vtx)*7);
   if(!k)continue;
   for(int l=0;l<6;l++){
    if(!sleeve){
     P outward=radial;
     if(l<=1||l>=4)outward=radial*(l==0||l==5?.12f:.78f)+axle*(l<2?-1.f:1.f);
     if(outward.dot(rel)<-.2f)continue;
    }
    if(shared){const WORD B=WORD(treadStart+7*k+l),A=WORD(B-7),C=WORD(A+1),D=WORD(B+1);if(hand>0)brineI.insert(brineI.end(),{A,C,B,B,C,D});else brineI.insert(brineI.end(),{A,B,C,C,B,D});continue;}
    Vtx A=last[l],B=at[l],C=last[l+1],D=at[l+1];
    if(dst){
     dst[0]=A;dst[1]=hand>0?C:B;dst[2]=hand>0?B:C;
     dst[3]=dst[2];dst[4]=dst[1];dst[5]=D;dst+=6;
    }
    else if(hand>0)brine.insert(brine.end(),{A,C,B,B,C,D});
    else brine.insert(brine.end(),{A,B,C,C,B,D});
   }
  }
  if(rear&&dd<53.f&&model==1390084576u){
   static int measuring=GetFileAttributesA("winter_trace.flag")!=INVALID_FILE_ATTRIBUTES;
   static float mark[2]={-1,-1};
   if(measuring&&fabsf(f.time-mark[j-2])>=.12f){
    mark[j-2]=f.time;
    Log("BE rear %d t=%.3f side=%.3f long=%.3f tris=%u",j,f.time,rel.dot(axle),rel.dot(along),UINT((brine.size()-treadStart)/3));
   }
  }
 }
 if(own){
  static int diag=GetFileAttributesA("winter_trace.flag")!=INVALID_FILE_ATTRIBUTES;
  if(diag)Log("BI driver %d range=%.3f deposit=%.3f base=%u paint=%u tread=%u end=%u",
    g_presents,sqrtf(dd),amount,UINT(initial),UINT(paintEnd-initial),UINT(brine.size()-paintEnd),UINT(brine.size()));
 }
}
// Ray tracing: a car that stands keeps its block of salt and tyre snow. It was worked out anew in every frame, .10 to .20 ms for six parked cars (Snow1324).
// Made again when the car, its snow or the light changes, or when the eye has moved half a metre: faces turned away are left out, and it fades in by distance.
static int underCar=0;struct Kept{UINT model=0;P o,a,b,z,eye;float s[5]={};UINT seen=0;std::vector<Vtx> v;std::vector<Sleeves::Laid> sleeves;bool whole=false;float sleeve=0;};static std::unordered_map<int,Kept> keptUnder;static int underMade=0,underKept=0;
static void underbody(UINT model,P origin,P a,P b,P z,const Record& state,bool rx,float dd,bool own,float driverSpeed,P velocity){
 if(!rx||!underCar||driverSpeed>.05f||dd>12*12){underbodyNow(model,origin,a,b,z,state,rx,dd,own,driverSpeed,velocity);return;}
 if(keptUnder.size()>40)for(auto i=keptUnder.begin();i!=keptUnder.end();)i=UINT(g_presents)-i->second.seen>300?keptUnder.erase(i):std::next(i);
 Kept& k=keptUnder[underCar];const float s[5]={state.w,state.b.z,state.last,state.meta,f.night};const float step=.5f*sat(sqrtf(dd)*.12f);k.seen=UINT(g_presents);
 bool same=k.model==model&&!k.v.empty()&&(k.o-origin).len()<.002f&&(k.a-a).len()+(k.b-b).len()+(k.z-z).len()<.002f&&(k.eye-f.cam).len()<step;for(int i=0;i<5;i++)same&=fabsf(k.s[i]-s[i])<.012f;
 // The snow on its tyres is placed, not laid in the block: it has to be placed again in every picture, also for a car that only repeats its block.
 same&=k.whole&&k.sleeve==T_sleeve;for(auto& l:k.sleeves)same&=Sleeves::all.count(l.k)>0;
 if(same&&brine.size()+k.v.size()<=60000){for(auto& l:k.sleeves){auto& o=Sleeves::all[l.k];o.used=g_presents;place(o.h,9,l.at,l.frame,REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING,true);}brine.insert(brine.end(),k.v.begin(),k.v.end());underKept++;return;}
 Sleeves::laid.clear();Sleeves::whole=true;const size_t from=brine.size();underbodyNow(model,origin,a,b,z,state,rx,dd,own,driverSpeed,velocity);underMade++;
 k.model=model;k.o=origin;k.a=a;k.b=b;k.z=z;k.eye=f.cam;memcpy(k.s,s,sizeof s);k.v.assign(brine.begin()+from,brine.end());k.sleeves=Sleeves::laid;k.whole=Sleeves::whole;k.sleeve=T_sleeve;
}
