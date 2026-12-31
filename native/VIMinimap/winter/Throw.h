// Snow thrown by the wheels of every moving car near the camera.
// Each wheel works out for itself what it does to what lies under it: how fast its contact point travels, how fast its tread goes over the
// ground there (spinning, locked or sliding sideways), and how much loose, rolled, melted or frozen snow there is. A rolling wheel lifts a
// little behind it, more with speed; a slipping one throws along the way its tread rubs over the ground: backwards when it spins, ahead when
// it is locked, to the outside in a drift. What is fine stays in the air, is dragged along behind the car, goes with the wind and sinks;
// what is coarse flies on its own arc and lands. Everything has a speed of its own in the world, nothing is fixed to a car.
// Sizes after film of real cars (agents/video/FINDINGS.md, 2): walking pace a few crumbs, 30 km/h a skirt as high as the hub, 50 km/h to the
// bumper, a white cloud behind the car from 80 on, in loose snow only; on a rolled street a thin veil; slush flies as heavy drops.
namespace Storm {
namespace Throw {
struct Soil{float loose=0,packed=0,slush=0,ice=0,z=0;bool ok=false;};       // loose: metres of snow that a wheel can lift; the others 0..1
struct Dust{P p,v,way,lamp;float born,life,size,grow,thick,floor;UINT seed;bool cloud,own;};
struct Bit{P p,v;float born,rad,floor,wet;UINT seed;};
struct Wheel{Soil s;P at={};float next=0,due=0,bits=0,wet=0,rest=0,angle=0,slip=0,roll=0,rub=0,went=0,since=0,step=0,raw=0,err=0;bool known=false;};
struct Car{float seen=-9,yaw=0,acc=0,due=0,trust=.6f,ratio=1;bool fresh=true,read=false;P o={},y={},v={};Wheel w[4];};
static std::unordered_map<int,Car> cars;static std::vector<Dust> dust;static std::vector<Bit> bits;
struct Mine{DWORD t=0;float rub=0,slip=0;};static Mine mine;              // the driven car, for the sound of its tyres
static UINT dice=4711;static float rnd(){dice=dice*1664525u+1013904223u;return float(dice>>8)*(1.f/16777216.f);}
static float rnd(float a,float b){return a+(b-a)*rnd();}
static constexpr size_t mostDust=900,mostBits=1500;
static float placeOff=0,placeMost=0;static int placeN=0,placeCars=0;      // test log: start of the powder against the drawn wheel, m
static const float turnStep=.0131f;static float crowd=1;static int active=0,peak=0,peakBits=0;static double spent=0;// Car::trust: do the wheel bones of this car turn with the road. Each car for itself: those the game does not draw keep theirs still.
#ifndef SPRAY_LAB
// How far each wheel has turned, taken with the pose of the car it belongs to (update thread; see LivePose).
struct Turn1{int handle;float angle[4],steer,hub[4],x[4],y[4];};struct Turns{volatile LONG seq;int n;Turn1 one[16];};static Turns ring[8];
static void capture(P eye){
 const LONG seq=LivePose::made;const auto& s=LivePose::ring[seq&7];Turns& t=ring[seq&7];t.seq=0;t.n=0;if(s.seq!=seq)return;
 for(int i=0;i<s.n&&t.n<16;i++){
  const CarRow& c=s.row[i];const P o={c.p[0],c.p[1],c.p[2]},d=o-eye;if(d.dot(d)>38*38)continue;Wheels::Rig rig={};
  if(!Wheels::read(c.handle,o,{c.x[0],c.x[1],c.x[2]},{c.y[0],c.y[1],c.y[2]},rig))continue;
  Turn1& q=t.one[t.n++];q.handle=c.handle;q.steer=fabsf(rig.actual)<.95f?rig.actual:0;for(int k=0;k<4;k++){q.angle[k]=atan2f(rig.hub[k].radial.z,rig.hub[k].radial.y);q.hub[k]=rig.hub[k].at.z;q.x[k]=rig.hub[k].at.x;q.y[k]=rig.hub[k].at.y;}
 }
 InterlockedExchange(&t.seq,seq);
}
static const Turn1* turned(LONG seq,int handle){const Turns& t=ring[seq&7];if(t.seq!=seq)return nullptr;for(int i=0;i<t.n;i++)if(t.one[i].handle==handle)return &t.one[i];return nullptr;}
// What lies at p: the street as traffic left it, with every track that was pressed since.
static bool soil(P p,Soil& s){
 using namespace Snow;float z,f,kerb,sure=0;if(!Land::peek(p.x,p.y,z,f,&kerb,&sure)||fabsf(z-p.z)>1.7f)return false;
 Soil o;o.ok=true;o.z=z;const float open=1-roofs.cover({p.x,p.y,z+.3f});
 if(f<=0||Snow::amount<=.002f||open<.03f){s=o;return true;}
 static std::vector<Lanes::Piece> list;list.clear();Lanes::nearby(p.x-2,p.y-2,p.x+2,p.y+2,list);
 Lanes::Roll r=Lanes::at(p.x,p.y,z,.125f,list);if(kerb>-3.1f&&kerb<2.8f)r.road=sure*Lanes::beside(p.x,p.y,z,list);const Bed b=street(p.x,p.y,blanket(p.x,p.y,Snow::amount,f,0,z),Snow::amount,kerb<-90&&r.cover+r.churn>0?9.f:kerb,r,.125f);
 Grain g={};{std::unique_lock<std::mutex> lock(guard,std::try_to_lock);if(!lock)return false;g=change({p.x,p.y,z});}
 o.ice=climate.glaze>0?std::min(b.slush,b.packed):0;o.slush=std::max(sat(b.slush-o.ice)*(1-g.press*.2f),smooth((Chunks::waterAt(p.x,p.y,p.z)-.08f)*2.3f))*open;
 o.packed=sat(std::max(b.packed*(1-o.ice),.85f*g.press))*(1-g.melt)*sat(b.h*120)*open;
 o.loose=(b.h+.5f*g.lift)*(1-.93f*sat(b.packed*1.1f))*(1-.80f*g.press)*(1-sat(o.slush*1.3f))*(1-o.ice)*(1-g.melt)*open;
 s=o;return true;
}
#else
struct Turn1{int handle;float angle[4],steer,hub[4],x[4],y[4];};static const Turn1* turned(LONG,int);static bool soil(P,Soil&);      // tools/winter/spraylab.cpp
#endif
static Dust* puff(P p,P v,P way,float age,float life,float size,float grow,float thick,float floor,bool cloud,bool own){
 if(dust.size()>=mostDust||thick<.004f)return nullptr;const float far1=way.len();if(far1>.9f)way=way*(.9f/far1);dust.push_back({p,v,way,{0,0,0},f.time-age,life,size,grow,thick,floor,dice,cloud,own});return &dust.back();
}
static void bit(P p,P v,float age,float rad,float floor,float wet){if(bits.size()<mostBits)bits.push_back({p,v,f.time-age,rad,floor,wet,dice});}
static float wrap(float a){return a-6.2831853f*floorf(a/6.2831853f+.5f);}
static void drive(int handle,P o,P x,P y,float zz,const Snow::Rolling::Rig& g,const float* angle,const float* hub,float steer,float half,bool own){
 Car& q=cars[handle];const float gap=f.time-q.seen;const P go=o-q.o;q.seen=f.time;
 if(gap<=0||gap>.35f||go.len()>.4f+80*gap||zz<.5f){q=Car{};q.seen=f.time;q.o=o;q.y=y;return;}
 if(dt<=0)return;
 if(q.fresh){q.fresh=false;q.v=go*(1/dt);}      // just come into sight: already driving, not starting from rest
 q.read=angle!=nullptr;
 const float k=1-expf(-15*dt),along0=q.v.dot(y);const P raw=go*(1/dt);q.v=q.v+(raw-q.v)*k;q.acc+=((q.v.dot(y)-along0)/dt-q.acc)*(1-expf(-6*dt));q.yaw+=((y-q.y).dot(x)/dt-q.yaw)*k;
 q.o=o;q.y=y;const P v=q.v;const float speed=v.len(),dist=(o-f.cam).len();
 const float base=std::max(.8f,g.fy-g.ry),along=v.dot(y);const bool bike=g.fx<.30f;if(!angle)steer=fabsf(along)>1.5f?atanf(std::max(-.7f,std::min(.7f,q.yaw*base/along))):0;
 const float lod=(dist<11?1.f:std::max(.16f,11/dist))*(own?std::max(.7f,crowd):crowd),coarse=1/sqrtf(lod),dry=1-.80f*damp,big=sat((base-2.9f)*.45f),town=.66f+.34f*sat((speed-14)*.12f);      // big: vans to lorries. town: up to 50 km/h it stays below the bumper
 float fluff=0;int down1=0;
 for(int i=0;i<4;i++){
  if(bike&&(i&1))continue;Wheel& w1=q.w[i];const bool front=i<2;const float side=bike?0:i&1?1.f:-1.f,wx=side*(front?g.fx:g.rx),wy=front?g.fy:g.ry,wide=std::max(.10f,g.w);
  const P at=o+x*wx+y*wy;P vc=v+(x*wy-y*wx)*q.yaw;vc.z=0;const float V=vc.len();const P way=V>.3f?vc*(1/V):y;
  const float ca=front?cosf(steer):1,sa=front?sinf(steer):0;P h=y*ca+x*sa;h.z=0;h=h.unit();const P a={h.y,-h.x,0};
  const bool leading=front==(along>=0);
  // how much the tread turns more or less than the road goes by
  // Road and time are added up until the next angle is there, and the last answer holds meanwhile.
  // The game never turns its wheels by less than 1/76 s of road in a frame (measured, Snow1082): at 120 pictures a second they run half as fast again
  // as the road. So the turn is held against the time the game used, not against the time that passed.
  const float roll=vc.dot(h),slide=vc.dot(a);w1.went+=go.dot(h);w1.since+=dt;w1.step+=std::max(dt,turnStep);if(w1.since>.25f){w1.known=false;w1.raw=w1.err=0;}
  if(angle){
   const float R=hub?std::min(.62f,std::max(.25f,o.z+hub[i]-(w1.s.ok?w1.s.z:o.z-.62f))):.33f,by=wrap(angle[i]-w1.angle),must=w1.known&&w1.since>0?w1.went/R*q.ratio*w1.step/w1.since:0;
   if(w1.known){
    const float e0=wrap(-by-must);const bool still=fabsf(by)<.0008f&&fabsf(must)>.008f;
    const float e=e0*R/w1.step;w1.err+=(e-w1.err)*(1-expf(-14*w1.since));
    if(V>3.5f&&V<28&&fabsf(q.acc)<1.6f&&fabsf(slide)<.8f){
     q.trust=std::min(1.f,std::max(0.f,q.trust+(fabsf(w1.err)<.14f*V+.5f?.01f:-.012f)));
     if(q.trust>.5f&&fabsf(must)>.03f)q.ratio=std::min(1.3f,std::max(.77f,q.ratio*(1+.02f*std::max(-.3f,std::min(.3f,e0/must)))));}      // the tyre's true radius
    w1.raw=q.trust>.5f&&!(still&&q.acc>-.8f)?e:0;
    }      // wheels that stand still while the car does not slow down are not locked, only not drawn
   w1.angle=angle[i];w1.known=true;w1.went=w1.since=w1.step=0;}
  float slip=w1.raw;
  if((q.trust<.5f||!angle)&&roll>2&&q.acc<-2.6f)slip=-roll*.65f*sat((-q.acc-2.6f)*.4f);      // no word from the bones: a car that loses speed that quickly has its wheels locked
  w1.slip+=(slip-w1.slip)*(1-expf(-18*dt));slip=w1.slip;w1.roll=roll;
  P u=a*slide-h*slip;const float S=u.len(),rub=std::max(0.f,S-.55f-.045f*V);w1.rub=rub;if(own&&w1.s.ok){static float most=0;if(!i)most=0;most=std::max(most,rub);if(i==3){mine.rub=most;mine.slip=slip;mine.t=GetTickCount();}}if(S>.01f)u=u*(1/S);
  if(V<.35f&&rub<.3f){w1.due=w1.bits=0;continue;}
  // the ground: the leading wheel meets what lies ahead of it, the one behind runs in its rut and touches only the loose edge of it
  P look=leading?at+way*.45f:at+x*(side*(.5f*wide+.10f));look.z=o.z-.55f;
  if(f.time>=w1.next||f.time<w1.next-1||(look-w1.at).len()>1.2f+.11f*dist){Soil s;if(soil(look,s))w1.s=s;else if((look-w1.at).len()>5)w1.s=Soil{};w1.at=look;w1.next=f.time+.09f+.30f*sat(dist*.025f)+.03f*rnd();}
  const Soil& s=w1.s;if(!s.ok)continue;
  const float high=at.z-s.z;w1.rest=w1.rest==0?high:std::min(high,w1.rest+.05f*dt);if(high>w1.rest+.17f)continue;      // in the air
  down1++;
  const float off=base*fabsf(v.dot(x))/std::max(1.f,speed)+.5f*base*base*fabsf(q.yaw)/std::max(2.f,speed),rut=leading?1.f:.60f+.40f*sat(off*3.4f);
  // Even a thin cover of loose snow flies: half a centimetre gives a third of what six centimetres give.
  const float A=std::min(1.7f,1.08f*powf(std::max(0.f,s.loose)*(1/.055f),.62f))*rut,P1=s.packed,tw=std::min(1.7f,wide*(1/.22f))*(1+.35f*big);
  const float load=std::max(.4f,1-side*std::max(-.5f,std::min(.5f,q.yaw*along*.075f))+(front?-1:1)*std::max(-.3f,std::min(.3f,q.acc*.05f)));
  fluff+=A*(1+.35f*Snow::smooth((V-14)/18.f))+(.06f+.52f*Snow::smooth((V-13)/15.f))*P1;      // from 60 km/h on the air under the car tears up rolled snow too, not only what lies loose
  const float g1=Snow::smooth((V-1.9f)/17.5f),lift1=.05f*sat((V-2)*.3f)+.95f*Snow::smooth((V-5.5f)/20.f),liftable=(1-sat(s.slush*1.5f))*dry*T_puff;
  const float mRoll=1.35f*(A+(.11f+.17f*Snow::smooth((V-9)/16.f))*P1+.02f*s.ice)*lift1*tw*liftable,mSlip=(1.1f*A+.36f*P1+.05f*s.ice)*sat(rub*.14f)*tw*load*liftable;
  const P foot={at.x,at.y,s.z+.02f};
  if(dist<56){
   // soft powder. Rate goes with the way covered, so the sheet is even at every speed.
   const float rateR=std::min(95.f,5.4f*V)*lod*sat(mRoll*14),rateS=125*lod*sat(mSlip*11),rate=rateR+rateS;
   w1.due=std::min(9.f,w1.due+rate*dt);
   for(;w1.due>=1&&rate>0;w1.due-=1){
    const float lag=std::min(dt,(w1.due-1)/rate),e=rnd(),e1=rnd(),e2=rnd();const bool slips=rnd()*rate>rateR;P p=foot-vc*lag,kick;float life,size,grow,thick;
    if(!slips){                                             // lifted by the tread, squeezed out at its shoulders
     const float up1=(std::min(V,25.f)+.7f*std::max(0.f,std::min(V,44.f)-25))*(.018f+.085f*e*e1)*(.55f+.45f*sat(A))*town;
     p=p-way*rnd(.05f,.17f)+a*(wide*rnd(-.5f,.5f));p.z+=.02f+.04f*e;
     kick=way*(V*(.04f+.13f*e))+a*((e2-.45f-.10f*side*(e1-.5f))*V*.030f)+P{0,0,.12f+up1};
     life=.34f+.24f*e1+.018f*V;size=.075f+.02f*e+.03f*sat(A);grow=(.06f+.012f*std::min(V,24.f)+.010f*std::max(0.f,std::min(V,44.f)-24))*(.85f+.3f*e1)*(.6f+.4f*sat(A*1.5f));thick=mRoll*(.85f+.30f*e);
    }else{                                                  // torn out along the way the tread rubs over the ground
     const float ahead=std::max(0.f,u.dot(way))*sat(V*.3f),out=std::min(S,15.f)*(.28f+.60f*e),fan=(rnd()+rnd()-1)*(.24f+.18f*sat(V*.14f));P dir=u*cosf(fan)+P{u.y,-u.x,0}*sinf(fan);
     p=p+u*rnd(.02f,.16f)+a*(wide*rnd(-.5f,.5f));p.z+=.03f+.05f*e2;
     kick=dir*out+a*(side*ahead*out*rnd(0,.42f))+P{0,0,.30f+out*(.07f+.26f*e1*e1)*(1-.72f*ahead)*(.52f+.48f*sat((V-8)*.12f))};      // on the spot the wheel arch and the bumper keep it low
     life=.40f+.45f*e2+.02f*S;size=.11f+.07f*e2+.05f*sat(A);grow=(.24f+.026f*std::min(S,15.f))*(.65f+.7f*e1)*(1-.42f*ahead);thick=mSlip*(.55f+.75f*e2)*(1-.45f*ahead)*(.35f+.65f*sat(A*1.6f));
    }
    p=p+kick*lag;puff(p,kick,(vc-kick)*((slips?.75f:1.15f)/rate),lag,life,size*coarse,grow*coarse,thick*(.7f+.3f*coarse),s.z,false,own);
   }
   // crumbs and lumps: at walking pace they fall off the tyre, faster they are thrown
   if(dist<30){
    const float near1=dist<13?1.f:.45f,slow=sat((V-.3f)*.8f)*(1-g1)*4.5f*(sat(A*2)+.5f*P1),quick=V*g1*(2.3f*sat(A)+1.1f*P1+.5f*s.ice),torn=std::min(S,14.f)*sat(rub*.3f)*(5.f*sat(A)+7.f*P1+3.f*s.ice)*load;
    const float rate9=(slow+quick+torn)*near1*(1-.7f*s.slush)*std::min(1.f,T_puff*2);w1.bits=std::min(10.f,w1.bits+rate9*dt);
    for(;w1.bits>=1&&rate9>0;w1.bits-=1){
     const float e=rnd(),e1=rnd(),c=rnd()*rate9/near1,lag=rnd()*dt;P p=foot-vc*lag,kick;float rad=.0016f+.0065f*e*e*e+(rnd()>.93f?.006f*rnd():0);
     if(c<slow){p=p-way*rnd(.12f,.34f)+a*(wide*rnd(-.5f,.5f));p.z+=rnd(.05f,.36f);kick=way*(V*rnd(.05f,.5f))+P{0,0,rnd(-.2f,.3f)};rad=.002f+.009f*e*e;}
     else if(c<slow+quick){p=p-way*rnd(.08f,.24f)+a*(wide*rnd(-.6f,.6f));p.z+=rnd(.02f,.12f);kick=way*(V*rnd(-.04f,.30f))+a*((side!=0?side*rnd(-.3f,1):rnd(-1,1))*V*.085f)+P{0,0,.3f+V*(.02f+.15f*e1*e1)};}
     else{const float fan=(rnd()+rnd()-1)*.5f,out=std::min(S,16.f)*rnd(.35f,1.f);p=p+u*rnd(0,.15f)+a*(wide*rnd(-.5f,.5f));p.z+=rnd(.02f,.08f);kick=(u*cosf(fan)+P{u.y,-u.x,0}*sinf(fan))*out+P{0,0,.3f+out*(.05f+.34f*e1*e1)*(1-.5f*std::max(0.f,u.dot(way))*sat(V*.3f))};if(s.packed>.4f)rad*=1.25f;}
     bit(p,kick,lag,rad*(s.ice>.5f?.55f:1),s.z,0);
    }
    if(s.slush>.06f){                                       // melted: heavy grey drops, low, to the sides and behind, back on the ground at once
     const float rate8=(V*8*g1+V*1.2f+S*4*sat(rub*.3f))*s.slush*near1*std::min(1.f,T_puff*2);w1.wet=std::min(14.f,w1.wet+rate8*dt);
     for(;w1.wet>=1&&rate8>0;w1.wet-=1){const float e=rnd(),lag=rnd()*dt;P p=foot-vc*lag-way*rnd(.0f,.22f)+a*(side*wide*rnd(.2f,.6f));p.z+=.02f;
      const P kick=way*(V*rnd(.06f,.50f))+a*((side!=0?side*rnd(-.15f,1):rnd(-1,1))*V*(.05f+.17f*rnd()))+u*(rub*rnd(0,.7f))+P{0,0,.2f+V*(.02f+.125f*e*e)};bit(p,kick,lag,.0022f+.0075f*e*rnd(),s.z,1);}
    }
   }
  }
 }
 // Test log of the own car: does the tread go faster or slower than the road, and how far sideways does the car go.
 if(own&&T_marks>.5f&&(speed>.3f||fabsf(q.w[0].slip)+fabsf(q.w[2].slip)>.4f)){static float next=0;static int told=0;if((f.time>=next||f.time<next-1)&&told<2400){next=f.time+.1f;told++;const auto& a=q.w;
  Log("own wheels: road %.1f m/s, sideways %.0f deg, yaw %.2f, acc %.1f; tread %.1f/%.1f/%.1f/%.1f, rub %.1f/%.1f/%.1f/%.1f, loose %.3f/%.3f, rolled %.2f/%.2f, %s, trust %.2f, powder %d",along,atan2f(v.dot(x),fabsf(along)+.01f)*57.3f,q.yaw,q.acc,a[0].roll+a[0].slip,a[1].roll+a[1].slip,a[2].roll+a[2].slip,a[3].roll+a[3].slip,a[0].rub,a[1].rub,a[2].rub,a[3].rub,a[0].s.loose,a[2].s.loose,a[0].s.packed,a[2].s.packed,q.read?"bones read":"NO BONES",q.trust,int(dust.size()));}}
 // The fine part is taken along by the air behind the car. In loose snow it closes to a white cloud that stays over the street for seconds,
 // on a rolled one it is a breath of white. By distance, in gusts, like everything loose lies.
 if(!down1||speed<7||dist>75)return;
 const float F=std::min(1.3f,fluff/down1*(bike?.35f:1.f)*(1+.5f*big))*dry*T_puff,fast=Snow::smooth((speed-14.f)/13.f),race=sat((speed-16)/25.f),force=F*fast*(1+1.5f*race);      // race: above 60 km/h it goes on growing, 150 is not 90 (Snow1321, Snow1325)
 if(force<.012f)return;
 const P way=v*(1/speed),cross={way.y,-way.x,0};const float tall=(1+.45f*big)*(1+.75f*race);
 const float each=(bike?1.2f:.55f)*coarse;q.due=std::min(4.f,q.due+speed*dt/each);
 for(;q.due>=1;q.due-=1){
  const float lag=std::min(dt,(q.due-1)*each/speed),e=rnd(),e1=rnd(),puffs=.62f+.62f*breeze(f.time*1.1f,UINT(handle)*31u),first=(.24f+.10f*e1+.16f*fast)*tall*sqrtf(coarse);
  // It closes behind the bumper, not on it: with its middle inside the boot every piece lay over the rear lamps.
  const float tail=(along>=0?-1.f:1.f)*(half+.08f+.80f*first);
  P p=o+y*tail-v*lag+x*(bike?0:rnd(-1,1)*(g.rx+.10f));float z=q.w[2].s.ok?q.w[2].s.z:o.z-.6f;p.z=z+(.10f+(.22f+.42f*race)*e*fast)*tall;
  puff(p,v*rnd(.16f,.42f)+cross*(rnd(-1,1)*(.25f+.030f*speed))+P{0,0,(.12f+(.55f+.60f*race)*e1*sat(F*1.3f))*fast*tall*town},way*(each*1.5f),lag,(.55f+(2.9f+1.1f*race)*fast*sat(F*1.25f))*rnd(.65f,1.15f),first,(.25f+1.05f*fast*sat(F+.2f))*rnd(.7f,1.25f)*tall*town,force*.80f*puffs,z,true,own);
 }
}
// Air behind and beside a moving car takes powder along; inside the body there is none.
struct Push{P o,x,y,v;float half,wide;};static std::vector<Push> pushes;
static void move(){
 if(dt<=0)return;const P wind={w.wind.x,w.wind.y,0};static UINT turn=0;++turn;
 for(size_t i=0;i<dust.size();){
  Dust& q=dust[i];const float t=f.time-q.born;if(t>=q.life||t<-.1f){q=dust.back();dust.pop_back();continue;}
  const float h=q.p.z-q.floor,k=1-expf(-(q.cloud?1.35f:3.9f)*dt),blow=q.cloud?std::min(.85f,.42f+.22f*h):std::min(.6f,.25f+.4f*h);
  q.v.x+=(wind.x*blow-q.v.x)*k;q.v.y+=(wind.y*blow-q.v.y)*k;q.v.z+=((q.cloud?-.16f-.7f*damp:-.62f-1.2f*damp)-q.v.z)*k*(q.cloud?.8f:1.f);
  if(((q.seed>>8)+turn&3)==0){
   if(q.cloud){const float s=dt*4*.55f;q.v=q.v+P{wave(q.p.y*1.1f+clock*1.3f+(q.seed&7)),wave(q.p.x*1.0f-clock*1.1f+(q.seed&7)*2.f),.5f*wave(q.p.x*.8f+q.p.y*.9f+clock)}*s;float z,g;if(Snow::Land::peek(q.p.x,q.p.y,z,g)&&fabsf(z-q.floor)<.9f)q.floor=z;}
   if(t>.22f)for(const auto& c:pushes){const P d=q.p-c.o;if(fabsf(d.x)+fabsf(d.y)>9)continue;const float b=d.dot(c.x),a=d.dot(c.y);if(fabsf(b)>c.wide+1.1f||a>c.half+.6f||a<-c.half-3.5f||fabsf(d.z)>2)continue;
     const float in=sat((c.wide+1.1f-fabsf(b)))*sat((a+c.half+3.5f)*.5f)*std::min(1.f,dt*4*3.2f);q.v=q.v+(P{c.v.x*.42f,c.v.y*.42f,q.v.z}-q.v)*in;if(fabsf(a)<c.half&&fabsf(b)<c.wide)q.v=q.v+c.x*((b<0?-1.f:1.f)*dt*4*(q.cloud?7.f:2.f*sat(h*4-.8f)));}
   if(f.night>.02f&&g_rx)q.lamp=lampAt(q.p-f.cam);      // FusionFix asks the lamp map at every point of the picture (PS_PUFF)
  }
  q.p=q.p+q.v*dt;if(q.p.z<q.floor+.02f){q.p.z=q.floor+.02f;if(q.v.z<0)q.v.z=0;}++i;
 }
 for(size_t i=0;i<bits.size();){
  Bit& q=bits[i];const float drag=(q.wet>.5f?.45f:1.05f)*(q.rad<.003f?1.7f:1.f),k=1-expf(-drag*dt);
  q.v.x+=(wind.x*.3f-q.v.x)*k;q.v.y+=(wind.y*.3f-q.v.y)*k;q.v.z+=(-9.81f/drag-q.v.z)*k;q.p=q.p+q.v*dt;if(q.p.z<q.floor+.008f||f.time-q.born>2||f.time<q.born-.1f){q=bits.back();bits.pop_back();continue;}++i;
 }
}
static void draw(float px){
 for(auto& q:dust){
  const float t=f.time-q.born,u=t/q.life;if(t<0||u>=1)continue;const P r=q.p-f.cam;const float e=r.dot(f.dir);const float open=1-expf(-(q.cloud?1.15f:2.7f)*t);float s=q.size+q.grow*open+(q.cloud?.07f*t:0);
  if(e<.35f||fabsf(r.dot(right))>s+1.4f*e||fabsf(r.dot(up))>s+1.2f*e)continue;const float dist=r.len();
  // as it spreads it thins: what one looks through is the same snow over a larger place
  const float thin=q.thick*(q.cloud?3.6f:3.8f)*powf(q.size/s,q.cloud?.85f:1.35f),fade=std::min(1.f,(q.cloud?.22f:.10f)+t*(q.cloud?5.5f:15.f))*(1-u)*(q.cloud?1.f:.55f+.45f*(1-u))*(q.cloud?sqrtf(1-u):1.f);
  float a=(1-expf(-thin*(g_rx?T_pbodyr:T_pbody)))*fade*sat((dist-.9f)*(q.cloud?.45f:.7f))*sat((q.cloud?78-dist:60-dist)*.08f);if(q.cloud&&q.own)a*=.93f;if(a<.006f)continue;
  // Young powder is a sheet, not balls: each piece is drawn out to the next one along the way it was laid down.
  const P w0=q.way*expf(-(q.cloud?.9f:1.1f)*t),m=w0-f.dir*w0.dot(f.dir);const float ml=m.len(),joined=sat(ml/(.45f*s)-.25f);
  const float lean=((hashf(q.seed)-.5f)*(q.cloud?.45f:1.6f)+(hashf(q.seed+1)-.5f)*(q.cloud?.35f:.9f)*t)*(1-.85f*joined),c=cosf(lean),n1=sinf(lean);
  P X=right;if(joined>0){P d=m*(1/ml);if(d.dot(right)<0)d=d*-1.f;X=(right*(1-joined)+d*joined).unit();}P Y=X.cross(f.dir);{const P A=X*c+Y*n1,B=Y*c-X*n1;X=A;Y=B;}
  // The plume is a long low veil: it widens over its lane and goes on behind the car, it does not grow into a ball three metres high. Looked at along the street many lie behind one another, so each is thinner there.
  float flat=q.cloud?.80f:.76f,wide=s;if(q.cloud){const float high=.78f+.12f*t+.30f*hashf(q.seed+5),up1=fabsf(Y.z);flat*=1+(std::min(1.f,high/(s*flat))-1)*up1;wide=std::min(s,1.55f+.30f*t);a*=1-.50f*sat(fabsf(q.way.dot(f.dir))/(q.way.len()+.001f)*1.6f-.6f);}
  X=X*((wide+ml)*(q.seed&512?-1.f:1.f));Y=Y*(s*flat);
  P p=q.p;const float reach=fabsf(X.z)+fabsf(Y.z);p.z=std::max(p.z,q.floor+.52f*reach);
  // FusionFix: white powder before a white street shows by its own shadow, so it is darker near the road and lit from above. The ray tracer has light of its own.
  const float shade=g_rx?.93f+.10f*sat((p.z-q.floor)*1.1f)-.03f*sat(thin*.25f)+.03f*(hashf(q.seed+3)-.5f):.93f+.12f*sat((p.z-q.floor)*1.4f)-(1-f.night)*(T_pshade*(1-sat((p.z-q.floor)*1.7f))+.03f)+.02f*(hashf(q.seed+3)-.5f),gz=g_rx?.12f:.12f+.10f*(1-f.night);const UINT kind=q.seed>>10&1;
  const float U=.5f*(kind&1)+(g_rx?0.f:float((q.seed>>11&31)+(q.cloud?64:32)));auto tone=[&](float k){return dress(shade+gz*k,q.lamp,a);};const float zx=X.z/(wide+ml),zy=Y.z/(s*flat)*.8f;
  powder.push_back({p-X-Y,tone(-zx-zy),U+.008f,.008f});powder.push_back({p+X-Y,tone(zx-zy),U+.492f,.008f});powder.push_back({p+X+Y,tone(zx+zy),U+.492f,.492f});powder.push_back({p-X+Y,tone(-zx+zy),U+.008f,.492f});
 }
 for(auto& q:bits){const P d=q.p-f.cam;const float e=d.dot(f.dir);if(e<.35f||fabsf(d.dot(right))>.3f+1.4f*e)continue;grain(q.p,q.v,q.rad,.96f,q.seed,px,q.wet);}
}
static void clear(){cars.clear();dust.clear();bits.clear();}
static void step(bool rx,float px){
 const double began=nowMs();static float last=-1;if(f.time<last-.5f)clear();last=f.time;active=0;pushes.clear();
 if(dt>0&&Snow::amount>.002f){
  if(cars.size()>160)for(auto it=cars.begin();it!=cars.end();)it=f.time-it->second.seen>2?cars.erase(it):std::next(it);
  int own=-1;static float half[2][64];static int id[64];int m=0;for(int i=0;i+2<n&&m<64;i++)if(f.list[i].k==8&&f.list[i+2].k==22){const Record& r=f.list[i+2];id[m]=int(r.w);half[0][m]=r.meta;half[1][m++]=r.alpha;if(r.h>.5f)own=int(r.w);i+=2;}
  if(const auto* s=LivePose::current(rx)){
   std::lock_guard<std::mutex> l(Snow::Rolling::gate);
   for(int i=0;i<s->n;i++){
    const CarRow& c=s->row[i];const P o={c.p[0],c.p[1],c.p[2]},d=o-f.cam;if(d.dot(d)>75*75)continue;auto r=Snow::Rolling::rigs.find(c.handle);const Snow::Rolling::Rig g=r==Snow::Rolling::rigs.end()?Snow::Rolling::Rig{}:r->second;
    float len=std::max(g.fy,-g.ry)+.95f,wide=g.fx+.16f;for(int j=0;j<m;j++)if(id[j]==c.handle){if(half[0][j]>1)len=half[0][j];if(half[1][j]>.3f)wide=half[1][j];break;}
    const P x={c.x[0],c.x[1],c.x[2]},y={c.y[0],c.y[1],c.y[2]};const Turn1* t=turned(s->seq,c.handle);
    if(t)for(int k=0;k<4;k++){const float ax=(k&1?1.f:-1.f)*(k<2?g.fx:g.rx)-t->x[k],ay=(k<2?g.fy:g.ry)-t->y[k],e=sqrtf(ax*ax+ay*ay);placeOff+=e;placeN++;if(e>placeMost){placeMost=e;if(e>.05f&&placeCars<12){placeCars++;Log("powder against the drawn wheel: car %d wheel %d, %.3f beside, %.3f along (rig %.2f %.2f, bone %.2f %.2f)",c.handle,k,ax,ay,(k&1?1.f:-1.f)*(k<2?g.fx:g.rx),k<2?g.fy:g.ry,t->x[k],t->y[k]);}}}
    drive(c.handle,o,x,y,c.z[2],g,t?t->angle:nullptr,t?t->hub:nullptr,t?t->steer:0,len,c.handle==own);
    const Car& q=cars[c.handle];if(q.v.dot(q.v)>16){active++;if(pushes.size()<14&&d.dot(d)<50*50)pushes.push_back({o,x,y,q.v,len,wide});}
   }
  }
 }
 crowd+=((dust.size()>mostDust*.55f?.25f:1.f)-crowd)*(1-expf(-(dust.size()>mostDust*.55f?3.f:.8f)*std::max(0.f,dt)));
 move();draw(px);peak=std::max(peak,int(dust.size()));peakBits=std::max(peakBits,int(bits.size()));spent+=nowMs()-began;
}
static void report(int frames){
 float most=0;const Car* c=nullptr;for(auto& q:cars)if(f.time-q.second.seen<.5f&&q.second.v.len()>most){most=q.second.v.len();c=&q.second;}
 int good=0,near1=0;for(auto& q:cars)if(f.time-q.second.seen<.5f&&q.second.read&&q.second.v.len()>4){near1++;good+=q.second.trust>.5f;}
 Log("wheel spray %.3f ms, %d moving cars, powder %d of %d at most, grains %d of %d, wheel bones trusted for %d of %d cars near",spent/std::max(1,frames),active,int(dust.size()),peak,int(bits.size()),peakBits,good,near1);
 if(c)Log("wheel spray, fastest car: %.1f m/s, acc %.1f, yaw %.2f; loose %.3f/%.3f/%.3f/%.3f rolled %.2f/%.2f slush %.2f/%.2f ice %.2f slip %.1f/%.1f rub %.1f/%.1f trust %.2f ratio %.2f",most,c->acc,c->yaw,c->w[0].s.loose,c->w[1].s.loose,c->w[2].s.loose,c->w[3].s.loose,c->w[0].s.packed,c->w[2].s.packed,c->w[0].s.slush,c->w[2].s.slush,c->w[0].s.ice,c->w[0].slip,c->w[2].slip,c->w[0].rub,c->w[2].rub,c->trust,c->ratio);
 if(placeN){Log("powder against the drawn wheel: %.3f m off on average, %.3f at most, %d wheels",placeOff/placeN,placeMost,placeN);placeOff=placeMost=0;placeN=0;}
 if(Wheels::refusedBody+Wheels::refusedPlace+Wheels::refusedSkew+Wheels::scaled)Log("wheel bones: scaled %u (up to %.3f), refused for the body %u, the place %u, the skew %u",Wheels::scaled,Wheels::mostScale,Wheels::refusedBody,Wheels::refusedPlace,Wheels::refusedSkew);
 Wheels::refusedBody=Wheels::refusedPlace=Wheels::refusedSkew=Wheels::scaled=0;Wheels::mostScale=1;
 spent=0;peak=peakBits=0;
}
}
}
