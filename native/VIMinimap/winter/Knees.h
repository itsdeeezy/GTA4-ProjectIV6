// Higher knees in deep snow. GTA IV has no such walk, so while a foot swings forward its thigh, calf and foot bones are turned a little
// further than the animation does. Only in what is drawn: the game's own skeleton, its tasks and its feet stay as they are.
// Which of a mesh's bones belong to a leg, and where hip, knee and ankle are, is read from the mesh itself (rest pose: z up, y forward,
// x to the person's right, origin at the pelvis).
struct Legs{signed char part[48]={},side[48]={};P joint[2][3];int thigh[2]={-1,-1},calf[2]={-1,-1},torso=-1;bool any=false;};      // part 1 thigh, 2 knee, 3 calf, 4 foot
static void survey(const Cloth::Src& s,Legs& l){
 float w[48]={};P c[48]={};for(auto& q:s.v)for(int j=0;j<4;j++)if(q.w[j]&&q.i[j]<48){w[q.i[j]]+=q.w[j];c[q.i[j]]=c[q.i[j]]+q.p*float(q.w[j]);}
 float best=0,most[2][2]={};
 for(int j=0;j<48;j++){if(w[j]<64)continue;const P m=c[j]*(1/w[j]);const float x=fabsf(m.x),z=m.z;
  if(x<.10f&&z>.10f&&z<.48f&&w[j]>best){best=w[j];l.torso=j;}
  if(x<.045f||x>.30f||z>-.06f)continue;const int e=m.x>0;l.side[j]=(signed char)e;l.part[j]=z>-.42f?1:z>-.50f?2:z>-.86f?3:4;l.any=true;
  if(l.part[j]==1&&w[j]>most[e][0]){most[e][0]=w[j];l.thigh[e]=j;}if(l.part[j]==3&&w[j]>most[e][1]){most[e][1]=w[j];l.calf[e]=j;}}
 for(int e=0;e<2;e++){const float x=e?1.f:-1.f;l.joint[e][0]={.095f*x,.0f,-.05f};l.joint[e][1]={.105f*x,.01f,-.46f};l.joint[e][2]={.115f*x,-.03f,-.88f};}
 // a joint lies where the skin belongs to both bones
 for(int e=0;e<2;e++){float n[2]={};P m[2]={};for(auto& q:s.v){float t=0,k=0,f=0;for(int j=0;j<4;j++)if(q.i[j]<48&&l.part[q.i[j]]&&l.side[q.i[j]]==e){const int p=l.part[q.i[j]];(p==1?t:p==3?k:p==4?f:t)+=p==2?0:q.w[j]/255.f;}
   const float a=t*k,b=k*f;n[0]+=a;m[0]=m[0]+q.p*a;n[1]+=b;m[1]=m[1]+q.p*b;}
  if(n[0]>1){const P j=m[0]*(1/n[0]);if(j.z>-.56f&&j.z<-.36f)l.joint[e][1]=j;}if(n[1]>1){const P j=m[1]*(1/n[1]);if(j.z>-1.f&&j.z<-.78f)l.joint[e][2]=j;}}
}
struct Turn{float m[12];};
static P at34(const float* m,P p){return{m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3],m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7],m[8]*p.x+m[9]*p.y+m[10]*p.z+m[11]};}
static Turn turnAbout(P a,float r,P from,P to){                // rotation about the axis a, taking the point from to the point to
 const float c=cosf(r),s=sinf(r),k=1-c;Turn t={{c+a.x*a.x*k,a.x*a.y*k-a.z*s,a.x*a.z*k+a.y*s,0,a.y*a.x*k+a.z*s,c+a.y*a.y*k,a.y*a.z*k-a.x*s,0,a.z*a.x*k-a.y*s,a.z*a.y*k+a.x*s,c+a.z*a.z*k,0}};
 const P q=at34(t.m,from);t.m[3]=to.x-q.x;t.m[7]=to.y-q.y;t.m[11]=to.z-q.z;return t;}
static void join(const float* a,const float* b,float* o){for(int r=0;r<3;r++)for(int c=0;c<4;c++)o[r*4+c]=a[r*4]*b[c]+a[r*4+1]*b[4+c]+a[r*4+2]*b[8+c]+(c==3?a[r*4+3]:0);}
static void lift(P hip,P knee,P ankle,P axis,float s,Turn* t){ // s 0..1: thigh 32 degrees up, calf 53 back, the foot follows and hangs a little
 const float a=.56f*s,b=.92f*s;t[0]=turnAbout(axis,a,hip,hip);const P k=at34(t[0].m,knee);t[1]=turnAbout(axis,a-b*.5f,knee,k);t[2]=turnAbout(axis,a-b,knee,k);t[3]=turnAbout(axis,(a-b)*1.25f,ankle,at34(t[2].m,ankle));}
struct Gait{int id=0;P at={},vel={},ank[2]={};double t=0;LONG frame=-9;float s[2]={};Turn turn[2][4];bool back=false;DWORD used=0;};static Gait gait[16];
static Gait& gaitOf(int id){Gait* o=&gait[0];for(auto& g:gait){if(g.id==id&&id){g.used=GetTickCount();return g;}if(g.used<o->used)o=&g;}*o=Gait{};o->id=id;o->used=GetTickCount();return *o;}
// once a frame for each person, from the first mesh that has both thigh and calf
static void stride(Gait& g,const Legs& l,P at,float knee,double now){
 const float dt=float(now-g.t)*.001f;const bool fresh=g.t>0&&dt>.001f&&dt<.25f&&(at-g.at).len()<3;P v=fresh?(at-g.at)*(1/dt):P{0,0,0};v.z=0;
 if(fresh)g.vel=g.vel+(v-g.vel)*(1-expf(-dt*9));else{g.vel={0,0,0};g.s[0]=g.s[1]=0;}
 const float speed=g.vel.len();const P way=g.vel*(1/std::max(.01f,speed));
 for(int e=0;e<2;e++){if(l.thigh[e]<0||l.calf[e]<0)continue;const float *T=g_vsc[64+3*l.thigh[e]],*C=g_vsc[64+3*l.calf[e]];
  const P h=at34(T,l.joint[e][0]),k=at34(T,l.joint[e][1]),a=at34(C,l.joint[e][2]),x=P{T[0],T[4],T[8]}.unit();
  float to=0;if(fresh&&speed>.45f)to=Cloth::ss(.10f,1.5f,(a-g.ank[e]).dot(way)/dt/speed)*knee*(1-.5f*Cloth::ss(3.f,6.f,speed));      // the standing foot goes back under the body, the swinging one forward
  g.s[e]+=(to-g.s[e])*(fresh?1-expf(-dt*20):1);g.ank[e]=a;lift(h,k,a,x,g.s[e],g.turn[e]);}
 g.at=at;g.t=now;
}
