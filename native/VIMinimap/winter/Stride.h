// How somebody on skates moves (part of Skate.h, inside its namespace). step() once a frame: the feet in the world, then pose(): the bones.
// Body frame: x right, y forward. World: forward of a yaw is (-sin, cos).
struct Style{float rate,rateV,ts,wide,reach,lift,knee,bow,sway,swing;};      // strides a second, more with speed; share of a stride on the ice; how far the leg pushes out, trails behind, is lifted; knees, forward, over the standing leg, arms
static const Style styles[Kinds]={
 {.54f,.055f,.61f,.70f,.56f,.16f,.150f,.66f,.140f,1.0f},      // quick: long and low
 {.50f,.055f,.62f,.60f,.42f,.12f,.070f,.20f,.095f,.60f},      // ordinary
 {1.05f,.120f,.66f,.27f,.15f,.075f,.040f,.17f,.085f,.12f},      // beginner: small, stiff
 {.42f,.050f,.64f,.42f,.28f,.09f,.045f,.10f,.075f,.28f},      // hand in hand
 {.40f,.050f,.64f,.52f,.46f,.19f,.065f,.07f,.085f,.45f}};     // who can do it: tall, long lines
static float wrap(float a){return a-6.2831853f*floorf(a/6.2831853f+.5f);}
static float hold_(float v,float a,float b){return std::min(b,std::max(a,v));}
static P toBody(const Who& w,P v){const float c=cosf(w.yaw),s=sinf(w.yaw);return{v.x*c+v.y*s,-v.x*s+v.y*c,v.z};}
static P toWorld(const Who& w,P v){const float c=cosf(w.yaw),s=sinf(w.yaw);return{v.x*c-v.y*s,v.x*s+v.y*c,v.z};}
static float share(const Who& w,int k){return ((unsigned(w.id)*2654435761u)>>(k*7&23)&127)/127.f;}      // what makes one person differ from the next, 0..1
static float drift(const Who& w,float a,float b){const float t=float(w.t)*.001f+w.id*.37f;return .6f*sinf(t*a)+.4f*sinf(t*b+1.7f);}
static bool rubber(P at){return at.x<-131.85f||at.y>482.3f;}      // beside the ice: steps, no gliding
static void set(Who& w,int b,P rest,P at,const M3& r){          // rest -> the world's directions, from the person's place
 const float c=cosf(w.yaw),s=sinf(w.yaw);const P t=at-r*rest;const P k[4]={r.x,r.y,r.z,t};float* m=w.m[b];for(int i=0;i<4;i++){m[i]=k[i].x*c-k[i].y*s;m[4+i]=k[i].x*s+k[i].y*c;m[8+i]=k[i].z;}
}
// ---- the feet
static void feet(Who& w,const Want& q,const Style& k,float dt,bool fresh){
 const P m=toBody(w,w.vel);const float speed=w.vel.len(),big=.82f+.30f*share(w,1),wide=k.wide*big;const bool walk=rubber(w.at),turning=fabsf(q.spin)>2.f;
 // the clock of the strides. It only stops when a foot has just come down: then both run on together.
 const float rate=walk?std::max(.55f,speed/1.05f):(k.rate+k.rateV*speed)*(.90f+.20f*share(w,2)),ts=walk?.60f:k.ts;const bool go=(walk?speed>.15f:w.push>.35f)&&w.stop<.3f&&!turning;
 if(go&&!w.striding&&!w.foot[0].up&&!w.foot[1].up){w.striding=true;w.phase=w.phase<.25f||w.phase>.75f?0.f:.5f;}
 if(w.striding&&fresh){const float was=w.phase;w.phase+=dt*rate;if(!go&&floorf(was*2)!=floorf(w.phase*2)){w.phase=floorf(w.phase*2)*.5f;w.striding=false;}w.phase-=floorf(w.phase);}
 for(int e=0;e<2;e++){
  Foot& o=w.foot[e];Foot& other=w.foot[1-e];const float s=e?1.f:-1.f;float t=w.phase+(e?.5f:0.f);t-=floorf(t);const float outer=s*w.turn>0?1.f:-1.f;      // the leg on the outside of the bend
  const float cr=w.cross;float in=walk?.09f:.060f,out=walk?.10f:wide;if(cr>0){in+=((outer>0?-.13f:.20f)-in)*cr;out+=((outer>0?wide:-.17f)-out)*cr;}
  const float stand=w.kind==Novice?.155f:.105f+.03f*share(w,3);const float ahead=walk?hold_(speed*ts/rate*.5f,0,.34f):(.035f+.05f*k.reach)*(m.y<-.2f?-.6f:1.f)+(cr>0&&outer>0?.13f*cr:0);
  if(!o.set||!fresh){o=Foot{};o.set=true;o.p=w.at+toWorld(w,{s*stand,e?.05f:-.05f,0});o.p.z=0;o.yaw=w.yaw-s*.10f;}
  P r=toBody(w,o.p-w.at);r.z=0;float a=wrap(o.yaw-w.yaw);
  const bool swing=w.striding&&t>ts;
  if(swing&&!o.up){o.up=true;o.own=false;o.from=r;o.fromYaw=a;o.s=0;}
  if(o.up){
   if(!o.own)o.s=w.striding?(t>ts?(t-ts)/(1-ts):1.f):1.f;else o.s+=dt/.36f;
   const float v=std::min(1.f,o.s),i=1-v,back=o.own?.0f:walk?.05f:k.reach*big*(cr>0?1-.6f*cr:1.f);const P to={s*(o.own?stand:in),o.own?(e?.05f:-.05f):ahead,0};
   const P p1={o.from.x+s*(o.own?0:.05f),o.from.y-back*.95f,0},p2={to.x+s*(o.own?0:.05f),to.y-(o.own?0:back*.8f+.05f),0};
   r=o.from*(i*i*i)+p1*(3*i*i*v)+p2*(3*i*v*v)+to*(v*v*v);const float b=v*v*(3-2*v);a=o.fromYaw+wrap((o.own?-s*.10f:cr>.5f?0.f:-s*.09f)-o.fromYaw)*b;
   const float h=sinf(3.14159f*powf(v,.8f));o.z=(o.own?.035f:walk?.06f:k.lift*(.75f+.5f*share(w,4)))*h;o.pitch=o.own?0:(walk?.25f:.35f+1.6f*k.lift)*std::max(0.f,sinf(3.14159f*std::min(1.f,v*1.30f)))*(m.y<-.2f?-.35f:1.f);
   o.p=w.at+toWorld(w,r);o.p.z=0;o.yaw=w.yaw+a;
   if(o.s>=1&&!(w.striding&&t>ts)){o.up=o.own=false;o.z=o.pitch=0;}
   continue;
  }
  o.z=o.pitch=0;if(!fresh)continue;
  if(w.stop>.35f||turning){                                       // scraping to a halt, or turning on the spot: the blades go with the body
   const bool pl=q.plough&&!turning;const P to={s*(turning?.085f+.05f*(1-w.low):pl?.27f:.16f),turning?s*.05f:pl?.02f:.11f*s,0};const float n=1-expf(-dt*(w.stop>.35f||turning?10.f:0.f));r=r+(to-r)*n;a+=wrap((turning?-s*.12f:pl?s*.50f:.05f*s)-a)*n;o.p=w.at+toWorld(w,r);o.p.z=0;o.yaw=w.yaw+a;continue;
  }
  if(walk||speed<.10f){                                          // standing: a foot stays where it is until the body has gone too far from it
   const P to={s*stand,e?.05f:-.05f,0};const float off=(r-to).len(),bend=fabsf(wrap(a+s*.10f));if(!w.striding&&!other.up&&(off>.12f||bend>.55f)){o.up=o.own=true;o.from=r;o.fromYaw=a;o.s=0;}continue;
  }
  // on the ice: the blade runs along itself. Where the leg should be decides at which angle.
  float X=stand,Y=e?.05f:-.05f,tail=0;if(w.striding){const float u=t/ts;const float z=Cloth::ss(.34f,1.0f,u);X=in+(out-in)*z;Y=-9;tail=-(.05f+.32f*k.reach)*z*(m.y<-.2f?-1.f:1.f);}
  const P b={m.x-w.rate*r.y,m.y+w.rate*r.x,0};float U=sqrtf(b.x*b.x+b.y*b.y);const float sg=b.y>=0?1.f:-1.f;if(U<.05f)continue;
  float fx=b.x+s*hold_((X-s*r.x)*8.f,-1.5f,1.7f);const float most=U*(w.striding?.80f:.55f);fx=hold_(fx,-most,most);const float fy=sqrtf(std::max(0.f,U*U-fx*fx));
  const float aim=atan2f(-fx*sg,fy);a+=hold_(wrap(aim-a),-dt*9.f,dt*9.f);const P dir={-sinf(a),cosf(a),0};float along=fx*dir.x+sg*fy*dir.y;if(Y>-8)along+=hold_((Y-r.y)*1.6f,-.30f,.30f);else along+=hold_((ahead+tail-r.y)*3.5f,-.7f,.5f);
  r=r+(dir*along-b)*dt;o.yaw=w.yaw+a;const P go_=toWorld(w,dir*along);o.p=o.p+go_*dt;o.p.z=0;r=toBody(w,o.p-w.at);
  if(!w.striding&&!other.up&&(fabsf(s*r.x-stand)>.24f||fabsf(r.y)>.34f)){o.up=o.own=true;o.from=r;o.fromYaw=a;o.s=0;}      // ran away from under the body: picked up and put down again
 }
}
// ---- the bones
static P armTo(const Who& w,int mode,int e,float leg,const Style& k){      // where the wrist is, from the shoulder, in the chest's own directions. leg: -1..1 how far the opposite leg is out
 const float s=e?1.f:-1.f,t=float(w.t)*.001f+w.id*.61f;
 switch(mode){
 case Behind:return{-s*.205f,-.165f,-.375f+(e?.025f:0)};
 case Wide:return{s*(.33f+.03f*drift(w,2.3f,3.7f)),.13f+.05f*drift(w,1.7f+e,2.9f),-.30f+.07f*drift(w,2.1f+e*.7f,3.3f)};
 case Folded:return{-s*.115f,.25f+.012f*sinf(t*5.1f),-.30f+(e?.03f:0)+.02f*sinf(t*4.3f)};
 case Tight:return{-s*.10f,.23f,-.10f+(e?.05f:0)};
 case Loose:return{s*.085f,.055f+.015f*sinf(t*.7f+e),-.500f};
 case Talk:{const float env=Cloth::ss(-.15f,.35f,sinf(t*.55f+e*2.1f)),q=env*(e==(w.id>>3&1)?1.f:.45f);const P d={s*.085f,.06f,-.50f},g={s*(.05f+.06f*sinf(t*3.1f)),.29f+.03f*sinf(t*2.3f),-.20f+.07f*sinf(t*4.3f+e)};return d+(g-d)*q;}
 case Pocket:return{-s*.012f,.115f,-.395f+.01f*sinf(t*1.3f+e)};
 default:{const float a=k.swing*(.8f+.4f*share(w,5)),u=leg*a;return{s*(.105f-.17f*a*std::max(0.f,u)+.03f*(1-a)),.10f+(u>0?.30f:.35f)*u,-.455f+.13f*std::max(0.f,u)*a-.015f*std::max(0.f,-u)};}
 }
}
static void pose(Who& w,float ice){
 const Frame& f=frames[w.woman];const Style& k=styles[w.kind];const float high=ankle;const float two=6.2831853f*w.phase;
 P o=f.pel+P{w.hip.x,w.hip.y-.19f*w.bow-.10f*w.deep,ice+high-f.ank.z-w.deep};const float twist=w.striding?.24f*k.swing*w.push*sinf(two+.5f):0,roll=w.hip.x*.75f;
 const M3 r0=upright({w.tip.x*.9f+roll*.5f,w.tip.y+w.bow*.86f,1},-twist*.7f),r1=upright({w.tip.x+roll*.7f,w.tip.y+w.bow*.98f,1},0),r2=upright({w.tip.x+roll*.8f,w.tip.y+w.bow*1.08f,1},twist*.6f),r3=upright({w.tip.x*.9f+roll*.6f,w.tip.y*.9f+w.bow*1.15f,1},twist+w.gaze*.12f);
 const M3 r4=upright({w.tip.x*.45f,w.bow*.55f+w.down*.4f,1},w.gaze*.45f),r5=upright({w.tip.x*.15f+.02f*drift(w,.5f,.9f),w.bow*.10f+.03f+w.down,1},w.gaze);
 // legs first: a leg that does not reach pulls the hips down
 struct Leg{P H,A;M3 b;}leg[2];const float l1=(f.knee-f.hip).len(),l2=(f.ank-f.knee).len();
 for(int pass=0;pass<2;pass++)for(int e=0;e<2;e++){
  const Foot& F=w.foot[e];P r=toBody(w,F.p-w.at);const float a=wrap(F.yaw-w.yaw);const P H=o+r0*(flip(f.hip,e)-f.pel),on={r.x,r.y,ice+F.z},ahead={-sinf(a),cosf(a),0};P up=(H-on).unit(),A=on;M3 foot={};
  P z=P{0,0,1}*.45f+up*.55f;z=(z-ahead*z.dot(ahead)).unit();const P x=ahead.cross(z).unit(),y=z.cross(x);      // the blade leans sideways with the leg, never forward: it lies on the ice with its whole length
  foot.x=x;foot.y=y*cosf(F.pitch)-z*sinf(F.pitch);foot.z=z*cosf(F.pitch)+y*sinf(F.pitch);A=on+foot.z*high;
  {static const float under[4][2]={{-.118f,.0008f},{.10f,.0004f},{.170f,.0025f},{.200f,.010f}};float low=1;for(auto& q:under)low=std::min(low,foot.y.z*q[0]+foot.z.z*q[1]);A.z+=std::max(0.f,-.0015f-F.z-low);}      // tipped onto its toe it stands on the toe; it bites a millimetre and a half
  leg[e]={H,A,foot};if(!pass){const float most=(l1+l2)*.992f,dx=H.x-A.x,dy=H.y-A.y,h=dx*dx+dy*dy;const float reach=h<most*most?sqrtf(most*most-h):.2f;if(H.z-A.z>reach)o.z-=H.z-A.z-reach;}
 }
 P j=o;set(w,Pelvis,f.pel,o,r0);j=o+r0*(f.low-f.pel);set(w,Low,f.low,j,r1);j=j+r1*(f.mid_-f.low);set(w,Midst,f.mid_,j,r2);j=j+r2*(f.chest-f.mid_);const P ch=j;set(w,Chest,f.chest,ch,r3);j=ch+r3*(f.neck-f.chest);set(w,Neck,f.neck,j,r4);j=j+r4*(f.head-f.neck);set(w,Head,f.head,j,r5);
 {const HatOn on=hatOn(w.fit,w.woman);const P o_=j+r5*(on.m-f.head);M3 h=r5;h.x=h.x*on.s.x;h.y=h.y*on.s.y;h.z=h.z*on.s.z;set(w,Hat,on.c,o_,h);}
 for(int e=0;e<2;e++){
  const float s=e?1.f:-1.f;const M3& foot=leg[e].b;P H=leg[e].H,A=leg[e].A,K;const float a=wrap(w.foot[e].yaw-w.yaw);const P ahead={-sinf(a),cosf(a),0};
  P d=A-H;float L=d.len();const float most=(l1+l2)*.998f;if(L>most){A=H+d*(most/L);d=A-H;L=most;}const float c=hold_((l1*l1+L*L-l2*l2)/(2*l1*L),-1,1);const P u0=d*(1/L),pole=ahead*.75f+P{s*.08f,.6f,0}+foot.y*.2f,q=(pole-u0*pole.dot(u0)).unit();K=H+u0*(l1*c)+q*(l1*sqrtf(std::max(0.f,1-c*c)));
  const P hip=flip(f.hip,e),knee=flip(f.knee,e),ank=flip(f.ank,e);P u=(K-H).unit(),v=(A-K).unit();P bend=u-v;bend=bend.len()>.02f?bend.unit():ahead;const P across=bend.cross((u+v)*-1.f).unit();
  const M3 R1=carry(basis(u,across),basis(knee-hip,{1,0,0})),R2=carry(basis(v,across),basis(ank-knee,{1,0,0})),Rk=carry(basis(u+v,across),basis(ank-hip,{1,0,0}));
  set(w,ThighL+e,hip,H,R1);set(w,KneeL+e,knee,K,Rk);set(w,CalfL+e,knee,K,R2);M3 F=foot;F.x=F.x*.52f;F.y=F.y*.62f;F.z=F.z*.52f;set(w,FootL+e,ank,A-foot.y*.020f-foot.z*.026f,F);set(w,BladeL+e,ank,A,foot);                       // the shoe shrinks into the skate
  // --- arm: the wrist has a place, the elbow falls outward and back
  const P sh=flip(f.sho,e),el=flip(f.elb,e),wr=flip(f.wri,e);const float b1=(f.elb-f.sho).len(),b2=(f.wri-f.elb).len();const P S=ch+r3*(sh-f.chest);
  P T=r3*(w.hand[e]*((b1+b2)/.554f));const float far_=hold_(T.len(),.16f,(b1+b2)*.988f);T=T.unit();float far2=far_;{P g=toBody(w,w.hold[e]-w.at)-S;const float l=g.len();w.reach[e]=l<(b1+b2)*1.04f;if(w.held[e]>.004f){const float h=w.held[e];P m=T*far_*(1-h)+g*h;far2=hold_(m.len(),.16f,(b1+b2)*.992f);T=m.unit();}}
  const float g=hold_((b1*b1+far2*far2-b2*b2)/(2*b1*far2),-1,1);const P pl=r3*P{s*.75f,-.75f,-.35f},n=(pl-T*pl.dot(T)).unit();
  const P E=S+T*(b1*g)+n*(b1*sqrtf(std::max(0.f,1-g*g))),W=S+T*far2,u2=(W-E).unit();const M3 T1=twist_(u2,-s*.5f*w.turnIn),T2=twist_(u2,-s*w.turnIn),A1=swing(el-sh,E-S),A2=swing(wr-el,W-E);
  set(w,ArmL+e,sh,S,A1);set(w,ForeL+e,el,E,both(T1,A2));
  // the hand hangs in line with the arm, a little towards the palm; on the rail it lies flat with the fingers over it
  const P away=flip({.73f,0,.67f},e),knuckle={0,1,0},point=flip({.67f,.10f,-.73f},e);M3 h=both(T2,both(A2,twist_(knuckle,s*.30f)));
  if(w.flat[e]>.01f){const P to_=toBody(w,w.grab[e]),d=P{to_.x,to_.y,-.25f}.unit();const M3 l=carry(basis(d,{0,0,1}),basis(point,away));const float g_=w.flat[e];P z=h.z*(1-g_)+l.z*g_,x=h.x*(1-g_)+l.x*g_;if(z.len()>.2f&&x.len()>.2f){M3 n_;n_.z=z.unit();n_.x=(x-n_.z*x.dot(n_.z)).unit();n_.y=n_.z.cross(n_.x);h=n_;}}
  set(w,HandL+e,wr,W,h);
  static const float curl_[4][3]={{.16f,.18f,.20f},{.30f,.46f,.30f},{.36f,.52f,.34f},{.44f,.58f,.38f}},shut[4]={0,-.10f,0,.12f};      // each finger a little more than the one before; the spread closes
  for(int k=0;k<4;k++){M3 c=h;P j=digit[w.woman][3*k],at_=W+h*(flip(j,e)-wr);for(int b=0;b<3;b++){const int n=3*k+b;const P r=flip(digit[w.woman][n],e);if(b)at_=at_+c*(r-flip(digit[w.woman][n-1],e));const float g_=(w.grip+(.5f-w.grip)*w.flat[e])*curl_[k][b];c=both(c,twist_(k?knuckle:P{.35f*s,.80f,.45f}.unit(),s*g_));if(!b&&k)c=both(c,twist_(away,s*shut[k]));
    const float q0=cosf(w.yaw),q1=sinf(w.yaw);const P t_=at_-c*r;const P row[4]={c.x,c.y,c.z,t_};float* m=w.finger[e][n];for(int i=0;i<4;i++){m[i]=row[i].x*q0-row[i].y*q1;m[4+i]=row[i].x*q1+row[i].y*q0;m[8+i]=row[i].z;}}}
 }
}
// once a frame for each person: how it moves, and from that the pose
static void step(Who& w,P at,float face,double now){
 const float dt=float(now-w.t)*.001f;const bool fresh=w.t>0&&dt>.0005f&&dt<.3f&&(at-w.at).len()<2;auto near_=[&](float& v,float to,float r){v+=(to-v)*(fresh?1-expf(-dt*r):1);};
 Want q;const bool led=wanted(w.id,q);if(!led)q.yaw=face;w.kind=q.kind;const Style& k=styles[w.kind];const float yaw0=w.yaw;
 if(!fresh){w.yaw=q.yaw;w.vel={0,0,0};w.rate=0;}else{P v=(at-w.at)*(1/dt);v.z=0;const P old=w.vel;w.vel=w.vel+(v-w.vel)*(1-expf(-dt*10));const float s0=old.len(),s1=w.vel.len();
  float tr=0;if(s0>.4f&&s1>.4f)tr=wrap(atan2f(w.vel.y,w.vel.x)-atan2f(old.y,old.x))/dt;near_(w.turn,hold_(tr,-1.6f,1.6f),4);w.yaw+=q.spin*dt;w.yaw+=wrap(q.yaw-w.yaw)*(1-expf(-dt*12));near_(w.rate,hold_(wrap(w.yaw-yaw0)/dt,-12,12),14);}
 const float speed=w.vel.len();const P m=toBody(w,w.vel);w.at=at;w.t=now;
 near_(w.push,q.push,5);near_(w.stop,q.stop,9);near_(w.cross,q.cross,3);near_(w.own,q.own,q.own>w.own?28.f:3.5f);if(w.own>.985f&&q.own>=1)w.own=1;if(w.own<.004f)w.own=0;near_(w.low,q.low,4);
 feet(w,q,k,dt,fresh);
 // over the standing foot; which foot carries comes from the clock
 float side=0,fore=0;for(int e=0;e<2;e++){float t=w.phase+(e?.5f:0.f);t-=floorf(t);const float c=w.foot[e].up?0.f:w.striding?Cloth::ss(-.02f,.10f,t)*(1-Cloth::ss(.42f,.60f,t))+.02f:.5f;near_(w.load[e],c,16);}
 const float sum=std::max(.05f,w.load[0]+w.load[1]);for(int e=0;e<2;e++){const P r=toBody(w,w.foot[e].p-at);side+=w.load[e]/sum*r.x;fore+=w.load[e]/sum*r.y;}
 const float idle=speed<.15f?1.f:0.f;near_(w.hip.x,hold_(side*k.sway*9.f+(idle*.042f+(speed>.3f&&!w.striding?.032f:0))*hold_(drift(w,idle>0?.62f:1.15f,idle>0?.29f:.7f)*2.4f,-1,1),-.19f,.19f),9);near_(w.hip.y,hold_(fore*.45f,-.08f,.08f),7);
 const float mid=w.striding?.74f+.36f*cosf(12.566371f*w.phase-1.9f):.62f;near_(w.deep,.016f+(k.knee*(.8f+.4f*share(w,6)))*(speed>.3f?mid:.12f)+(speed>.3f&&!w.striding?.020f*(1+drift(w,1.9f,1.1f)):0)+.12f*w.stop*(q.plough?.5f:1.f)+.06f*w.low,10);
 near_(w.bow,k.bow*(.85f+.3f*share(w,1))*(speed>.3f?(w.kind==Quick?.80f+.20f*w.push:.50f+.50f*w.push):.18f)+.16f*w.stop,3.5f);
 float slip=w.kind==Novice&&!q.own?std::max(0.f,sinf(float(now)*.00083f+w.id*1.7f)):0;slip*=slip;slip*=slip;slip*=slip;      // now and then the feet run away for a second
 P tip={-w.turn*speed/9.81f,0,0};tip.x*=1-w.stop;if(speed>.1f)tip=tip-m*(w.stop*(q.plough?.10f:.26f)/std::max(1.f,speed));if(w.kind==Novice&&speed>.1f){const float n=.5f+.5f*Cloth::ss(.2f,.8f,sinf(float(now)*.0011f+w.id));tip.x+=.085f*n*drift(w,2.7f,4.3f)+.15f*slip*sinf(float(now)*.0085f);tip.y+=.060f*n*drift(w,2.2f,3.9f)-.13f*slip;}
 near_(w.tip.x,tip.x,6);near_(w.tip.y,tip.y,6);
 near_(w.gaze,q.looks?hold_(wrap(q.look-w.yaw),-1.15f,1.15f):hold_(w.turn*.45f,-.6f,.6f)+.10f*drift(w,.41f,.73f),4.5f);near_(w.down,w.kind==Novice?.14f+.34f*Cloth::ss(-.5f,.1f,sinf(float(now)*.00061f+w.id)):w.kind==Quick&&speed>1?-.02f:.02f,2);
 // arms: each hand goes to where it is wanted, never in a jump
 const Frame& f=frames[w.woman];const M3 r3=upright({w.tip.x*.9f+w.hip.x*.45f,w.tip.y*.9f+w.bow*1.15f,1},0);
 for(int e=0;e<2;e++){const float lg=w.striding?sinf(6.2831853f*(w.phase+(e?0.f:.5f)+.20f)):0;P T=armTo(w,q.arms,e,lg*w.push,k);
  if(slip>.05f&&!(q.hold[e]&&q.rail)){T.z+=.26f*slip+.10f*slip*sinf(float(now)*.011f+e*2.f);T.x+=(e?1.f:-1.f)*.10f*slip;}
  if(!w.handSet)w.hand[e]=T;else w.hand[e]=w.hand[e]+(T-w.hand[e])*(fresh?1-expf(-dt*7.f):1);
  // what a hand holds. On the rail it stays where it lies while the body goes past, then it is lifted and laid down again further on
  float to_=q.hold[e]?1.f:0.f;if(q.hold[e]){P g=q.hand[e];if(q.rail){if(w.held[e]<.02f||!fresh||(w.hold[e]-g).len()>.9f){w.hold[e]=w.holdTo[e]=w.holdFrom[e]=g;w.holdS[e]=1;}if(w.holdS[e]>=1&&(g-w.holdTo[e]).len()>.24f){P d=g-w.holdTo[e];d.z=0;w.holdFrom[e]=w.holdTo[e];w.holdTo[e]=g+d.unit()*.10f;w.holdS[e]=0;}
     if(w.holdS[e]<1){w.holdS[e]=std::min(1.f,w.holdS[e]+dt/.32f);const float s_=w.holdS[e],k_=s_*s_*(3-2*s_);g=w.holdFrom[e]*(1-k_)+w.holdTo[e]*k_;g.z+=.055f*sinf(3.14159f*s_);}else g=w.holdTo[e];}
    w.hold[e]=g;}
  if(!w.reach[e])to_=0;near_(w.held[e],to_,q.hold[e]?9.f:7.f);}
 for(int e=0;e<2;e++)if(q.rail&&q.hold[e]){P d=q.hand[e]-at;d.z=0;w.grab[e]=d.unit();}w.handSet=true;near_(w.grip,q.arms==Wide?.75f:q.arms==Talk?.8f:q.arms==Tight||q.arms==Pocket?1.5f:q.arms==Behind?1.3f:1.1f,4);near_(w.turnIn,q.arms==Wide?.75f:q.arms==Behind?1.5f:q.arms==Talk?.1f:q.arms==Folded||q.arms==Tight?.9f:.38f,4);for(int e=0;e<2;e++)near_(w.flat[e],q.rail&&q.hold[e]&&w.reach[e]?1.f:0.f,6);w.walked=g_presents;w.ice=(rubber(at)?at.z-1.f:level)-at.z;pose(w,w.ice);posed++;
}
// ---- the game's own bones. Joint by joint: both places of the joint are mixed, and both turns.
static void mix(const float* a,const float* b,float k,P joint,float* o){          // a ours, b the game's
 if(k<=0){memmove(o,a,48);return;}if(k>=1){memmove(o,b,48);return;}
 auto row=[](const float* m,int r){return P{m[4*r],m[4*r+1],m[4*r+2]};};auto on=[&](const float* m){return P{row(m,0).dot(joint)+m[3],row(m,1).dot(joint)+m[7],row(m,2).dot(joint)+m[11]};};
 P x=row(a,0)*(1-k)+row(b,0)*k,y=row(a,1)*(1-k)+row(b,1)*k;const float lx=row(a,0).len()*(1-k)+row(b,0).len()*k,ly=row(a,1).len()*(1-k)+row(b,1).len()*k,lz=row(a,2).len()*(1-k)+row(b,2).len()*k;
 if(x.len()<.05f)x=row(b,0);x=x.unit();y=y-x*y.dot(x);if(y.len()<.05f){y=row(b,1);y=y-x*y.dot(x);}y=y.unit();P z=x.cross(y);if(z.dot(row(b,2))<0)z=z*-1.f;const P r[3]={x*lx,y*ly,z*lz},t=on(a)*(1-k)+on(b)*k;const float tt[3]={t.x,t.y,t.z};
 for(int i=0;i<3;i++){o[4*i]=r[i].x;o[4*i+1]=r[i].y;o[4*i+2]=r[i].z;o[4*i+3]=tt[i]-r[i].dot(joint);}
}
static P jointOf(int b,int woman){const Frame& f=frames[woman];switch(b){case Pelvis:return f.pel;case Low:return f.low;case Midst:return f.mid_;case Chest:return f.chest;case Neck:return f.neck;case Head:case Hat:return f.head;case ArmL:case ArmR:return flip(f.sho,b-ArmL);case ForeL:case ForeR:return flip(f.elb,b-ForeL);case HandL:case HandR:return flip(f.wri,b-HandL);case ThighL:case ThighR:return flip(f.hip,b-ThighL);case KneeL:case KneeR:return flip(f.knee,b-KneeL);case CalfL:case CalfR:return flip(f.knee,b-CalfL);default:return flip(f.ank,(b-FootL)&1);}}
// Hat and skates sit on the game's head and feet as far as those show. The skate stands 7 cm higher than the shoe: `lift` raises the whole body by what would be under the ground.
static void worn(Who& w){
 if(w.wornAt==g_presents)return;w.wornAt=g_presents;if(w.own<=0){w.lift=0;memcpy(w.put,w.m,sizeof w.put);return;}const Frame& f=frames[w.woman];float up=0;const float was=w.lift;auto raise=[&](float* m){m[11]+=was*w.own;};
 if(g_presents-w.rawAt[Head]<3){const HatOn on=hatOn(w.fit,w.woman);float g[12];const float* b=w.raw[Head];for(int r=0;r<3;r++){g[4*r]=b[4*r]*on.s.x;g[4*r+1]=b[4*r+1]*on.s.y;g[4*r+2]=b[4*r+2]*on.s.z;g[4*r+3]=b[4*r+3]+b[4*r]*(on.m.x-on.s.x*on.c.x)+b[4*r+1]*(on.m.y-on.s.y*on.c.y)+b[4*r+2]*(on.m.z-on.s.z*on.c.z);}mix(w.m[Hat],g,w.own,f.head,w.m[Hat]);raise(w.m[Hat]);}
 for(int e=0;e<2;e++)if(g_presents-w.rawAt[FootL+e]<3){const float* b=w.raw[FootL+e];const P k=flip(f.ank,e);for(float y:{-.10f,.15f})up=std::max(up,w.ice-(b[8]*k.x+b[9]*(k.y+y)+b[10]*(k.z-ankle)+b[11]));mix(w.m[BladeL+e],b,w.own,k,w.m[BladeL+e]);raise(w.m[BladeL+e]);}
 // Everything else a worn thing hangs on: the scarf on the neck, the shaft of the boot on the shin. Hardly any person of the game has a bone that counts as neck (one of the nine who skate here, the
 // others have it filed under chest or head), so the scarf kept our upright pose in a fall and floated where the neck had been (Snow1721): it goes halfway between chest and head, both are always there.
 auto fresh=[&](int b){return g_presents-w.rawAt[b]<3;};memcpy(w.put,w.m,sizeof w.put);
 for(int b=0;b<BladeL;b++)if(b!=Neck&&fresh(b)){mix(w.m[b],w.raw[b],w.own,jointOf(b,w.woman),w.put[b]);raise(w.put[b]);}
 float n[12];const float* on=fresh(Chest)?w.raw[Chest]:fresh(Head)?w.raw[Head]:fresh(Neck)?w.raw[Neck]:nullptr;if(on){memcpy(n,on,48);if(fresh(Chest)&&fresh(Head))mix(w.raw[Chest],w.raw[Head],.4f,f.neck,n);mix(w.m[Neck],n,w.own,f.neck,w.put[Neck]);raise(w.put[Neck]);}
 // no bone of the game to follow: the thing is drawn in one point inside the body, never left in the air
 auto none=[&](int b){memset(w.put[b],0,48);};if(!on)none(Neck);if(!fresh(Head))none(Hat);for(int e=0;e<2;e++)if(!fresh(FootL+e)){none(BladeL+e);none(CalfL+e);}else if(!fresh(CalfL+e))memcpy(w.put[CalfL+e],w.put[BladeL+e],48);
 up=std::min(.09f,up);w.lift+=(up-w.lift)*.35f;
}
