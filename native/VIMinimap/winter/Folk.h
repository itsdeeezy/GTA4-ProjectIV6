#pragma once
#include "Skate.h"
// Who skates how and where. Everybody on the ice is a person of the game (Plaza.cs): each tick of the script says where they all are, and gets back how fast and
// which way each of them is to go. What a person is (kind, partner, pace) belongs to the place in the row and never changes.
//   quick     big rounds on the outside, round the others, over the foot in the bends, now and then a sharp stop at the rail
//   ordinary  a few pushes, then both feet run on; looks about; breaks at the rail
//   beginner  along the rail with a hand on it, small steps, lets go, comes back, sometimes falls (the game's own fall)
//   couples   side by side hand in hand, or one draws the other
//   able      in the middle: a bend forwards, turned round, backwards, a spin
namespace Folk {
using Skate::Quick;using Skate::Plain;using Skate::Novice;using Skate::Couple;using Skate::Able;using Skate::hold_;using Skate::wrap;
struct Role{int kind,mate,how;};                                   // how: 0 alone, 1 leads, 2 beside the leader, 3 drawn along behind
static const Role roles[24]={{Couple,1,1},{Couple,0,2},{Quick,-1,0},{Plain,-1,0},{Novice,-1,0},{Able,-1,0},{Couple,7,1},{Couple,6,2},{Quick,-1,0},{Plain,11,1},{Plain,-1,0},{Novice,9,3},{Novice,-1,0},{Plain,-1,0},{Quick,-1,0},{Plain,-1,0},
 {Plain,-1,0},{Novice,-1,0},{Quick,-1,0},{Couple,20,1},{Couple,19,2},{Plain,-1,0},{Plain,-1,0},{Able,-1,0}};
enum Mode{Round,Halt,Rest,Rail,Leave,Away,Enter,Show};
struct Man{int id=0,mode=Round,stage=0;P at={},way={};float easy=0,v=0,yaw=0,lane=5,pace=2,sway=0,until=0,burst=0,look=0,lookTill=0,spin=0,spun=0,side=1,fall=0,restYaw=0,low=0;bool push=true,own=false,seen=false;P rest={};int friend_=-1,step=0;};
static Man man[24];static int men=0;static float clock_=0,change=60;static P player={},lens={};
static const float X0=-131.70f,X1=-109.90f,Y0=459.45f,Y1=482.25f,railUp=1.07f;static const P mid={-120.8f,470.9f,0};
static float rnd(){static unsigned h=0x6d2b79f5u;h^=h<<13;h^=h>>17;h^=h<<5;return float(h>>8)/16777216.f;}
static float headOf(P d){return atan2f(-d.x,d.y);}static P along(float y){return{-sinf(y),cosf(y),0};}static float flat(P d){return sqrtf(d.x*d.x+d.y*d.y);}
// the nearest point of the boards; n points from the ice outward
static P board(P a,P& n){const float d[4]={a.x-X0,X1-a.x,a.y-Y0,Y1-a.y};int k=0;for(int i=1;i<4;i++)if(d[i]<d[k])k=i;n=k==0?P{-1,0,0}:k==1?P{1,0,0}:k==2?P{0,-1,0}:P{0,1,0};return k<2?P{k?X1:X0,a.y,0}:P{a.x,k==3?Y1:Y0,0};}
static bool gate(P a){return a.x<-128.6f&&a.y>478.2f||a.x>-112.f&&a.y<464.f;}      // nobody lingers in the two openings
static void born(int i){
 Man& m=man[i];const Role& r=roles[i];m=Man{};m.sway=i*2.3f;m.side=i&1?1.f:-1.f;const float k=(i*7%12)/12.f;
 m.lane=r.kind==Quick?7.6f+.9f*k:r.kind==Couple?4.6f+1.8f*k:r.kind==Able?2.3f:r.kind==Novice?9.6f:4.4f+3.4f*k;m.pace=r.kind==Quick?3.0f+.9f*k:r.kind==Couple?1.45f+.4f*k:r.kind==Able?2.1f:r.kind==Novice?.62f+.25f*k:1.8f+.7f*k;
 const float t=i*2.399963f+.9f,a=std::min(m.lane+.6f,10.2f),b=std::min(m.lane,10.3f);m.at={mid.x+a*cosf(t),mid.y+b*sinf(t),9.56f};m.yaw=headOf({-sinf(t),cosf(t),0});if(r.how>1){const Man& l=man[r.mate];m.at=l.at+P{cosf(l.yaw),sinf(l.yaw),0}*.74f;m.yaw=l.yaw;}
 m.way=along(m.yaw);m.until=8+rnd()*30;m.burst=rnd()*3;m.fall=40+rnd()*90;m.mode=r.kind==Novice&&r.how==0?Rail:r.kind==Able?Show:Round;
}
static void at(int i,float* o){if(!man[i].seen)born(i);o[0]=man[i].at.x;o[1]=man[i].at.y;o[2]=8.6f;o[3]=man[i].yaw*57.29578f;}      // where somebody new is put down
static void rest(Man& m,float for_){m.mode=Rest;m.until=clock_+for_;m.rest=m.at;}
// keeps clear of everybody else: round who is slower, slow behind who is close. w: how far to the left of my way he is
static void shun(int i,P& g,float& want,float room){
 Man& m=man[i];const Role& r=roles[i];auto one=[&](P o,float v,bool lensToo){const P a=o-m.at;const float f=a.x*g.x+a.y*g.y,d=flat(a),far_=1.6f+m.v*.75f;if(f<0||d>far_||d<.01f)return;const float w=a.y*g.x-a.x*g.y,wide=lensToo?1.5f:room;if(fabsf(w)>wide)return;
   float s=w>0?1.f:-1.f;P n;const P b=board(m.at,n);if(flat(b-m.at)<1.1f&&(g.y*s*n.x-g.x*s*n.y)>0)s=-s;const float p=(1-d/far_)*.9f*(1-fabsf(w)/wide*.5f)*s,hx=g.x;g.x+=g.y*p;g.y-=hx*p;if(d<1.0f+.3f*m.v)want=std::min(want,std::max(.35f,v*.92f));};
 for(int j=0;j<men;j++)if(j!=i&&man[j].seen&&j!=r.mate)one(man[j].at,man[j].own?0:man[j].v,false);if(fabsf(player.z-m.at.z)<2)one(player,0,true);if(lens.z>8&&lens.z<11.6f)one(lens,0,true);
}
static void aim(Man& m,P g,float dt,float quick){const float l=flat(g);if(l<.01f)return;g=g*(1/l);m.way=m.way.len()<.1f?g:m.way+(g-m.way)*std::min(1.f,dt*quick);m.way.z=0;m.way=m.way.unit();}
static bool closeBy(const Man& m){return fabsf(player.z-m.at.z)<2&&flat(player-m.at)<4.5f;}
// ---- the way out by the gate in the north-west corner to the free corner behind it, and back
static bool walk(Man& m,int i,bool back,float dt,float& want){
 const P in={-130.4f,480.6f,0},out={-132.9f,480.6f,0},spot={-134.0f-1.05f*(i%2),479.35f+.95f*(i/2%3),0};const P line[3]={in,out,spot};const int k=back?2-m.stage:m.stage;if(m.stage>2)return true;const P g=line[k]-m.at;const float d=flat(g);
 if(d<(k==2?.30f:.65f)){m.stage++;return m.stage>2;}want=k==0&&!back?std::min(m.pace,.8f+d*.5f):1.15f;P h=g*(1/std::max(.01f,d));if(k==0&&!back)shun(i,h,want,.9f);aim(m,h,dt,6);return false;
}
static void tick(int i,float dt,Skate::Want& q){
 Man& m=man[i];const Role& r=roles[i];float want=0,ease=2.0f;P g={};const float t=clock_;q.kind=r.kind;q.arms=Skate::Loose;bool face=true;P n;const P b=board(m.at,n);const float off=flat(b-m.at);
 Man* mate=r.mate>=0&&r.mate<men&&man[r.mate].seen&&!man[r.mate].own&&man[r.mate].mode!=Leave&&man[r.mate].mode!=Away?&man[r.mate]:nullptr;
 // whom he looks at for a moment
 if(t>m.lookTill){m.lookTill=t+1.2f+rnd()*3.5f;m.friend_=rnd()<(m.mode==Rest?.75f:.35f)?int(rnd()*men)%std::max(1,men):-1;if(m.friend_==i)m.friend_=-1;m.look=rnd()<.5f?0:(rnd()-.5f)*1.3f;}
 q.looks=true;q.look=m.yaw+m.look*(r.kind==Quick?.4f:1.f);if(m.friend_>=0&&man[m.friend_].seen)q.look=headOf(man[m.friend_].at-m.at);if(closeBy(m)&&(i*5+int(t*.12f))%3)q.look=headOf(player-m.at);
 const bool follows=r.how>1&&mate&&(mate->mode==Round||mate->mode==Halt||mate->mode==Rest)&&m.mode!=Leave&&m.mode!=Away&&m.mode!=Enter;
 if(follows){                                                       // beside the other or behind on his hand
  const float ly=mate->mode==Round||mate->mode==Halt?headOf(mate->way):mate->yaw;const P f=along(ly),x={cosf(ly),sinf(ly),0};const float s=r.how==2?.74f:.16f,bk=r.how==2?-.04f:-1.02f;P to=mate->at+x*s+f*bk;to.x=hold_(to.x,X0+.42f,X1-.42f);to.y=hold_(to.y,Y0+.42f,Y1-.42f);const P e=to-m.at;
  P v=mate->way*mate->v+e*2.6f;v.z=0;const float l=v.len(),most=mate->v+1.5f;if(l>most)v=v*(most/l);if(e.len()<.12f&&mate->v<.05f)v={};m.v=v.len();if(m.v>.05f)m.way=v.unit();const float to_=mate->v>.25f?ly:mate->mode==Rest&&r.how==2?ly+.9f:ly;m.yaw+=wrap(to_-m.yaw)*(1-expf(-dt*4));
  m.mode=Round;m.push=mate->push;q.push=mate->v>.4f&&r.how==2&&mate->push?.85f:0;q.arms=mate->v>.3f?(r.how==3?Skate::Wide:Skate::Swing):Skate::Talk;const float d=flat(mate->at-m.at);const P h={(mate->at.x+m.at.x)*.5f,(mate->at.y+m.at.y)*.5f,Skate::level+(r.how==3?.98f:.90f)};
  if(d<1.45f&&mate->v>.2f){if(r.how==2){q.hold[0]=true;q.hand[0]=h;}else{q.hold[0]=q.hold[1]=true;q.hand[0]=h-x*.05f;q.hand[1]=h+x*.05f;}}q.yaw=m.yaw;return;
 }
 switch(m.mode){
 case Round:{
  const float lane=std::min(std::min(m.lane,r.how==1?8.2f:m.lane)+.45f*sinf(t*.23f+m.sway)+.2f*sinf(t*.61f+m.sway*2),9.4f),turn=atan2f(m.at.y-mid.y,(m.at.x-mid.x)*lane/(lane+.6f)),a=turn+1.25f/std::max(2.f,lane);g=P{mid.x+(lane+.6f)*cosf(a),mid.y+lane*sinf(a),0}-m.at;g.z=0;g=g.unit();
  // pushes, then running on; the quick hardly rest, a couple in long calm strokes
  if(t>m.burst){m.push=!m.push;m.burst=t+(m.push?(r.kind==Quick?6+rnd()*7:r.kind==Couple?5.f+rnd()*4:2.2f+rnd()*3.2f):(r.kind==Quick?.9f+rnd()*1.2f:r.kind==Couple?.8f+rnd()*.9f:1.2f+rnd()*1.5f));if(m.push&&r.kind==Plain)m.lane=hold_(m.lane+(rnd()-.5f)*2.6f,3.4f,8.4f);if(m.push&&r.kind==Quick)m.lane=hold_(m.lane+(rnd()-.5f)*1.8f,6.6f,9.0f);}
  want=m.pace*(m.push?1.f:.72f);ease=m.push?1.3f:.55f;
  // the round is shared out: who has somebody close before him and nobody behind takes it easier, the other way round he hurries a little. Too many in one place: another lane, and no break there
  {float before=6.2832f,behind=6.2832f;int crowd=0;float in_=0;const float me_=atan2f(m.at.y-mid.y,m.at.x-mid.x);for(int j=0;j<men;j++)if(j!=i&&j!=r.mate&&man[j].seen&&roles[j].how<2&&man[j].mode<Leave){const Man& o=man[j];const float d=flat(o.at-m.at);if(d<3.6f){crowd++;in_+=flat(o.at-mid)-flat(m.at-mid);}if(o.mode!=Round)continue;float a_=atan2f(o.at.y-mid.y,o.at.x-mid.x)-me_;a_-=6.2832f*floorf(a_/6.2832f);before=std::min(before,a_);behind=std::min(behind,6.2832f-a_);}
   m.easy+=((before-behind)/(before+behind)-m.easy)*std::min(1.f,dt*.8f);want*=1+.28f*m.easy;if(crowd>=3){want*=(i&1)?1.16f:.82f;m.lane=hold_(m.lane-(in_>0?1.f:-1.f)*dt*.9f,2.9f,r.kind==Quick?9.2f:8.6f);if(m.until<t+2)m.until=t+2+rnd()*2;}}shun(i,g,want,r.kind==Couple?1.35f:.95f);aim(m,g,dt,r.kind==Quick?3.6f:2.8f);
  const float bend=wrap(headOf(g)-headOf(m.way))*1.2f+m.v/std::max(2.f,lane+.3f);if(r.kind==Quick)q.cross=m.push&&m.v>2.1f?hold_((bend*m.v/9.81f-.075f)/.06f,0,1):0;
  q.push=m.push?1.f:0;q.arms=r.kind==Plain&&i%5==0?Skate::Pocket:r.kind==Plain&&!m.push?(i==13?Skate::Behind:i==3?Skate::Folded:Skate::Swing):Skate::Swing;
  int resting=0;for(int j=0;j<men;j++)resting+=j!=i&&man[j].seen&&(man[j].mode==Halt||man[j].mode==Rest);if(t>m.until&&resting>=(mate?2:3))m.until=t+2+rnd()*3;      // three at most stand still at a time
  if(t>m.until)for(int j=0;j<men;j++)if(j!=i&&j!=r.mate&&man[j].seen&&man[j].mode!=Round&&flat(man[j].at-m.at)<5.2f){m.until=t+1.2f+rnd();break;}      // somebody stands here already: further on
  if(t>m.until){m.mode=Halt;m.side=rnd()<.5f?-1.f:1.f;m.until=t+9;}      // a break
  if(fabsf(player.z-m.at.z)<2){const P p=player-m.at;const float f=p.x*m.way.x+p.y*m.way.y,w=fabsf(p.y*m.way.x-p.x*m.way.y);if(f>0&&f<1.1f+.35f*m.v&&w<.5f){m.mode=Halt;m.until=t+1.5f;m.stage=1;}}
  break;}
 case Halt:{                                                        // out of the way to the boards, then stop: the quick across their way, the others with the toes in
  if(m.stage==0&&r.kind!=Able){P to=b-n*.46f;g=to-m.at;g.z=0;const float d=flat(g);if(gate(b)||d<.12f||t>m.until||off<1.3f&&r.kind==Quick&&d<m.v*m.v/8.5f+.1f)m.stage=1;else{g=(g*(1/std::max(.01f,d))*.9f+m.way*.8f).unit();want=std::max(.7f,std::min(m.v,.6f+d*.8f));shun(i,g,want,.8f);aim(m,g,dt,2.6f);q.push=0;break;}}
  q.stop=hold_(m.v/1.1f,0,1);q.plough=r.kind!=Quick;m.v=std::max(0.f,m.v-dt*(r.kind==Quick?4.6f:1.7f));want=m.v;ease=0;q.arms=r.kind==Quick?Skate::Wide:Skate::Swing;
  if(m.v<.06f){m.v=0;m.stage=0;m.restYaw=off<1.6f?headOf(n)+(rnd()<.45f?(rnd()-.5f)*.9f:3.14159f+(rnd()-.5f)*1.5f):headOf(m.way);rest(m,m.until<t+2&&off>1.6f?1.6f:4+rnd()*6);}
  break;}
 case Rest:{
  m.v=0;ease=0;m.yaw+=wrap(m.restYaw-m.yaw)*(1-expf(-dt*1.6f));face=false;const float o=wrap(headOf(n)-m.yaw);q.arms=(int(t*.11f)+i)%4==3?Skate::Pocket:(int(t*.11f)+i)%3==0?Skate::Folded:(int(t*.11f)+i)%3==1?Skate::Talk:Skate::Loose;
  if(off<.60f&&fabsf(o)<=.5f){q.rail=q.hold[0]=q.hold[1]=true;const P sd={-n.y,n.x,0};q.hand[0]=P{b.x,b.y,Skate::level+railUp}-n*.075f+sd*.20f;q.hand[1]=q.hand[0]-sd*.40f;}      // both hands on the rail, looking out
  else if(off<.62f&&fabsf(o)>.5f&&fabsf(o)<2.7f){const int e=o>0?0:1;q.rail=q.hold[e]=true;q.hand[e]=P{b.x,b.y,Skate::level+railUp}-n*.075f+along(m.yaw)*.06f;}
  if(t>m.until&&!(mate&&closeBy(m)&&t<m.until+4)){m.mode=r.kind==Able?Show:r.kind==Novice&&r.how==0?Rail:Round;m.stage=0;m.until=t+14+rnd()*34;m.push=true;m.burst=t+3+rnd()*3;m.way=off<1.6f?(along(m.yaw)*.2f-n*.7f+P{-(m.at.y-mid.y),m.at.x-mid.x,0}.unit()).unit():along(m.yaw);}
  break;}
 case Rail:{                                                        // round the rink counterclockwise with the right hand on the rail
  if(t>m.until){m.stage=(m.stage+1)%4;m.until=t+(m.stage==2?6+rnd()*6:m.stage==0?9+rnd()*12:2.5f+rnd()*4);}      // 0 along the rail, 1 a pause, 2 lets go and dares it further in, 3 a pause
  const bool dares=m.stage==2,still=m.stage&1;const float gap=dares?2.1f:.42f;const P f={-n.y,n.x,0};P to=b-n*gap+f*.9f;const float room=.75f;      // corners are cut round
  {P c=m.at+f*(gap+room);P n2;const P b2=board({hold_(c.x,X0+.01f,X1-.01f),hold_(c.y,Y0+.01f,Y1-.01f),0},n2);if(fabsf(n2.x-n.x)+fabsf(n2.y-n.y)>.5f&&flat(b2-m.at)<gap+room+.3f)to=m.at+(f*.6f-n*.8f);}
  g=to-m.at;g.z=0;want=still&&!gate(b)?0:m.pace*(dares?1.25f:1.f)*(.80f+.35f*sinf(t*2.3f+m.sway));ease=1.8f;shun(i,g,want,.7f);aim(m,g,dt,2.8f);q.push=want>.1f?1.f:0;q.arms=still?(m.stage==1?Skate::Loose:Skate::Wide):Skate::Wide;
  if(!dares&&off<.66f&&!gate(b)){const float o=wrap(headOf(n)-m.yaw);const int e=o>0?0:1;if(fabsf(o)>.5f){q.rail=q.hold[e]=true;q.hand[e]=P{b.x,b.y,Skate::level+railUp}-n*.075f+along(m.yaw)*.10f;}}
  if(dares&&(m.fall-=dt*4)<0||(m.fall-=dt*.4f)<0){m.fall=70+rnd()*90;m.low=1;}
  break;}
 case Show:{                                                        // the middle belongs to those who can: 0 a bend forwards, 1 turned round, 2 backwards, 3 round again, 4 slower and slower, 5 the spin, 6 stands
  static const float len[7]={4.6f,.75f,3.6f,.75f,1.1f,3.8f,2.6f};if(t>m.until||m.step>6){m.step=m.step>=6?0:m.step+1;if(m.step==5)m.spin=0;m.until=t+len[m.step]*(.85f+.3f*rnd());m.side=m.step==0&&rnd()<.4f?-m.side:m.side;}
  const float rad=2.5f,s=m.side;const P c=mid+P{i<12?0.f:1.8f,i<12?-.6f:1.6f,0};const float turn=atan2f(m.at.y-c.y,m.at.x-c.x),a=turn+s*.75f;g=P{c.x+rad*cosf(a),c.y+rad*sinf(a),0}-m.at;g.z=0;g=g.unit();
  if(m.step<=4){want=m.step==4?.25f:m.pace*(m.step==2?.85f:1.f);ease=m.step==4?2.2f:1.3f;if(m.step<4)shun(i,g,want,.9f);aim(m,g,dt,4);q.push=m.step==4?0:m.step==1||m.step==3?0:.9f;}else{m.v=std::max(0.f,m.v-dt*2.5f);ease=0;}
  const float u=1-hold_((m.until-t)/len[m.step],0,1),back=m.step==1?Cloth::ss(0,1,u):m.step==2?1.f:m.step==3?1-Cloth::ss(0,1,u):0;q.arms=m.step==5?(m.spin>4.2f?Skate::Tight:Skate::Wide):m.step==6?(u<.35f?Skate::Wide:Skate::Loose):Skate::Wide;
  if(m.step==5){const float left=m.until-t,to=left<.8f?0.f:8.2f;m.spin+=(to-m.spin)*(1-expf(-dt*(left<.8f?5.f:1.7f)));m.yaw+=m.spin*s*dt;q.spin=m.spin*s;q.low=m.spin>4?.0f:.4f;q.looks=m.spin<2;face=false;if(left<.1f)m.way=along(m.yaw);}
  else if(m.step==6){face=false;}else{m.yaw+=wrap(headOf(m.way)+s*3.14159f*back-m.yaw)*(1-expf(-dt*9));face=false;}
  if(m.step==0&&m.stage>7){m.stage=0;}break;}
 case Leave:if(walk(m,i,false,dt,want)){m.mode=Away;m.until=t+35+rnd()*50;m.restYaw=headOf(mid-m.at)+(rnd()-.5f)*1.2f;}ease=3;q.push=m.at.x>-131.6f?.8f:0;break;
 case Away:m.v=0;ease=0;m.yaw+=wrap(m.restYaw-m.yaw)*(1-expf(-dt*2));face=false;q.arms=(int(t*.09f)+i)%4==3?Skate::Pocket:(int(t*.09f)+i)%3==0?Skate::Folded:(int(t*.09f)+i)%3==1?Skate::Talk:Skate::Loose;if(t>m.until){m.mode=Enter;m.stage=0;}break;
 case Enter:if(walk(m,i,true,dt,want)){m.mode=r.kind==Novice&&r.how==0?Rail:r.kind==Able?Show:Round;m.stage=0;m.until=t+20+rnd()*30;}ease=3;break;
 }
 if(ease>0)m.v+=(want-m.v)*(1-expf(-dt*ease));if(want<=0&&m.v<.05f)m.v=0;
 if(face){const float y=headOf(m.way)+(m.mode==Halt&&m.stage==1&&r.kind==Quick?1.40f*m.side*hold_(q.stop*1.6f,0,1):0);m.yaw+=wrap(y-m.yaw)*(1-expf(-dt*(m.mode==Halt?7.f:9.f)));}
 if(mate&&r.how==1&&m.v>.2f&&flat(mate->at-m.at)<1.45f){const P x={cosf(m.yaw),sinf(m.yaw),0};const bool draws=roles[r.mate].how==3;q.hold[1]=true;q.hand[1]=P{(mate->at.x+m.at.x)*.5f,(mate->at.y+m.at.y)*.5f,Skate::level+(draws?.98f:.90f)};(void)x;}
 if(q.arms==Skate::Swing&&r.kind==Novice)q.arms=Skate::Wide;q.yaw=m.yaw;
}
// All of it. in: 6 floats a person (handle or 0, x, y, z, 1 = the game has him: fallen, hurt, fighting, running; 1 = a woman). out: 4 (speed x, speed y, heading in degrees, 1 = now he falls)
static void run(const float* in,int n,float* out,float dt){
 dt=std::min(.1f,std::max(0.f,dt));clock_+=dt;men=std::min(n,24);std::lock_guard<std::mutex> l(Skate::wantLock);
 for(int i=0;i<men;i++){const float* a=in+6*i;Man& m=man[i];const int id=int(a[0]);if(!id){m.seen=false;continue;}if(m.id!=id){if(m.seen||m.id)born(i);m.id=id;}m.seen=true;m.at={a[1],a[2],a[3]};const bool own=a[4]>.5f;if(m.own&&!own){m.v=0;m.way={};m.stage=0;m.restYaw=m.yaw;if(m.mode!=Away)rest(m,2+rnd()*2);}m.own=own;}
 for(int i=men;i<24;i++)man[i].seen=false;
 change-=dt;if(change<0&&men>8){change=40+rnd()*45;int out_=0;for(int i=0;i<men;i++)out_+=man[i].seen&&(man[i].mode==Leave||man[i].mode==Away);if(out_<2){const int i=int(rnd()*men)%men;if(man[i].seen&&!man[i].own&&roles[i].how==0&&(man[i].mode==Round||man[i].mode==Rail)){man[i].mode=Leave;man[i].stage=0;}}}
 for(int pass=0;pass<2;pass++)for(int i=0;i<men;i++){Man& m=man[i];if((roles[i].how>1)!=(pass==1))continue;Skate::Want& q=Skate::want[i];const float* a=in+6*i;float* o=out+4*i;if(!m.seen){q.id=0;o[0]=o[1]=o[3]=0;continue;}Skate::Want w;w.id=m.id;w.kind=roles[i].kind;w.yaw=m.yaw;m.low=0;
  if(m.own){w.own=1;w.yaw=m.yaw;}else tick(i,dt,w);w.at=GetTickCount();q=w;o[0]=m.way.x*m.v;o[1]=m.way.y*m.v;o[2]=m.yaw*57.29578f;o[3]=m.low;(void)a;}
 for(int i=men;i<32;i++)Skate::want[i].id=0;
 // Nobody stands in anybody, and nobody goes through the boards: the last word on every speed. Hand in hand they may come closer.
 for(int i=0;i<men;i++){Man& m=man[i];if(!m.seen||m.own)continue;float* o=out+4*i;P v={o[0],o[1],0},push={};for(int j=0;j<men;j++)if(j!=i&&man[j].seen){const P a=m.at-man[j].at;const float d=flat(a),room=j==roles[i].mate?.52f:.95f;if(d<room&&fabsf(a.z)<1.5f){const P u=d>.02f?a*(1/d):P{i<j?1.f:-1.f,0,0};push=push+u*((room-d)*(m.v<.1f?1.2f:2.6f));const float in_=v.x*-u.x+v.y*-u.y;if(in_>0&&d<room*.75f)v=v+P{u.x,u.y,0}*in_*hold_((room*.75f-d)/(room*.25f),0,1);}}
  const float l=push.len();if(l>1.1f)push=push*(1.1f/l);if(l>.12f||m.v>.1f)v=v+P{push.x,push.y,0};
  if(m.at.x>X0&&m.at.y<Y1&&m.mode<Leave){const float e=.34f;const auto stop=[&](float& s,float room,float sign){const float most=std::max(room-e,-.05f)*4.f;if(s*sign>most)s=sign*most;};stop(v.x,m.at.x-X0,-1);stop(v.x,X1-m.at.x,1);stop(v.y,m.at.y-Y0,-1);stop(v.y,Y1-m.at.y,1);}
  o[0]=v.x;o[1]=v.y;}
}
static void gone(){std::lock_guard<std::mutex> l(Skate::wantLock);for(auto& m:man)m=Man{};for(auto& q:Skate::want)q=Skate::Want{};men=0;}
}
extern "C" __declspec(dllexport) void __cdecl IV6RinkFolk(const float* in,int n,float* out,float dt,const float* eyes){using namespace Frost;if(!in||!out||n<0)return;if(!n){Folk::gone();return;}if(eyes){Folk::player={eyes[0],eyes[1],eyes[2]};Folk::lens={eyes[3],eyes[4],eyes[5]};}Folk::run(in,n,out,dt);}
extern "C" __declspec(dllexport) void __cdecl IV6RinkSpot(int i,float* o){if(o&&i>=0&&i<24)Frost::Folk::at(i,o);}
