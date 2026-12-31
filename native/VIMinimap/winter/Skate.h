#pragma once
#include "SnowCloth.h"
#include <mutex>
// Skating. GTA IV has no such movement. The people on the rink are its own (Plaza.cs makes them, Folk.h says where they go); what is computed here is a
// layer over their bones, in what is drawn: `own` = how much of the game's own movement shows. Falling, fleeing, fighting, getting up: all of it.
// The pose follows from how the person really moves. A foot on the ice is a place in the world that can only run along its own blade, so nothing slides
// sideways; the push is the leg reaching out while the blade runs at an angle. Five kinds of skater (styles), each person a little different.
// Rest pose of the game's people: z up, y forward, x to the person's right, origin 1 m above the soles.
namespace Skate {
enum{Pelvis,Low,Midst,Chest,Neck,Head,ArmL,ArmR,ForeL,ForeR,HandL,HandR,ThighL,ThighR,KneeL,KneeR,CalfL,CalfR,FootL,FootR,BladeL,BladeR,Hat,Bones};
struct Frame{P pel,low,mid_,chest,neck,head,sho,elb,wri,hip,knee,ank,toe;};       // joints of the right side; the left one is the mirror
static const Frame frames[2]={
 {{0,.023f,-.06f},{0,-.011f,.05f},{0,-.012f,.161f},{0,-.012f,.278f},{0,-.006f,.521f},{0,.011f,.615f},{.194f,-.008f,.456f},{.349f,-.009f,.213f},{.491f,.014f,-.012f},{.128f,.023f,-.06f},{.141f,.025f,-.475f},{.153f,.023f,-.879f},{.153f,.148f,-.977f}},
 {{0,.074f,-.095f},{0,.068f,-.02f},{0,.068f,.078f},{0,.068f,.185f},{0,.057f,.44f},{0,.063f,.531f},{.142f,.063f,.383f},{.306f,.065f,.163f},{.454f,.07f,-.035f},{.079f,.074f,-.095f},{.109f,.069f,-.535f},{.134f,.06f,-.939f},{.158f,.187f,-.99f}}};
static P flip(P a,int e){return e?a:P{-a.x,a.y,a.z};}
static const float ankle=.19f,level=8.588f,street=13.7f;                    // the ankle above the ice on a skate; the ice
// how big the head is that a hat goes over (hair and all), and how wide the trousers are where the boot stands in them; both read from the meshes
struct Fit{P lo={-.078f,-.092f,.705f},hi={.078f,.110f,.80f};float leg=0;bool head=false;};
// what one piece of clothing says about it (rest pose; frames.head the joint of the head, frames.ank the ankle)
static const float rimUp=.085f,rimTilt=.35f,crownUp=.175f;
// The hat on this head: it turns about c, is stretched by s and stands at m (rest pose). hats.py knits it over an oval of the same numbers.
struct HatOn{P c,m,s;};static LONG hatsAt=-9;            // hatsAt: the last picture in which hats were drawn
static HatOn hatOn(const Fit& q,int woman){
 const Frame& f=frames[woman];HatOn o;o.c=o.m={0,f.head.y+.0085f,f.head.z+rimUp};o.s={1,1,1};if(!q.head)return o;auto in=[](float v,float a,float b){return std::min(b,std::max(a,v));};
 o.s={in((q.hi.x-q.lo.x)*.5f/.085f,.90f,1.22f),in((q.hi.y-q.lo.y)*.5f/.1035f,.90f,1.13f),in((q.hi.z-o.c.z)/(crownUp-rimUp),.85f,1.45f)};o.m={(q.hi.x+q.lo.x)*.5f,std::max((q.hi.y+q.lo.y)*.5f,q.hi.y-o.s.y*.1035f),o.c.z};return o;      // a bun is pressed in, the hat sits on the forehead
}
// Where a point of head or hair goes under the hat. Above the rim everything stays inside the knit; hair comes out below the rim and falls outward from
// there, as wide as it was a hand's breadth lower. brim: a cap somebody wears already is pushed up into ours.
static P under(const HatOn& o,int woman,P p,bool hair,bool brim){
 const P j=frames[woman].head-P{frames[woman].head.x,0,0};P q={(p.x-o.m.x)/o.s.x,(p.y-o.m.y)/o.s.y+o.c.y-j.y,(p.z-o.m.z)/o.s.z+o.c.z-j.z};const P was=q;constexpr float RX=.085f,RY=.1035f,CY=.0085f;
 auto edge=[](P a){return rimUp+rimTilt*(a.y-.03f);};const float room=hair?.965f:.985f;
 auto fits=[&](P a){const float z0=edge(a),t=(a.z-z0)/(crownUp-.002f-z0);if(t>=1)return false;const float x=a.x/RX,y=(a.y-CY)/RY,e=sqrtf(x*x+y*y);if(t<=0)return e<=room;const float s=powf(t,1.087f),c=powf(sqrtf(std::max(0.f,1-s*s)),.80f);return e<=c*room;};
 if(brim&&q.y>.055f&&q.z<edge(q)+.004f&&q.z>edge(q)-.085f)q.z=edge(q)+.006f;
 if(q.z>edge(q)){if(!fits(q)){const P m={0,CY,edge({0,CY,0})+.012f};float a=0,b=1;for(int i=0;i<9;i++){const float k=(a+b)*.5f;(fits(m+(q-m)*k)?a:b)=k;}q=m+(q-m)*a;}}
 else{const float side=hair?1:1-Cloth::ss(.015f,.065f,q.y);const float deep=edge(q)-q.z,x=q.x/RX,y=(q.y-CY)/RY,e=sqrtf(x*x+y*y),most=room+3.6f*deep;if(e>most&&side>0){const float k=1+(most/e-1)*side;q.x*=k;q.y=CY+(q.y-CY)*k;}}      // most heads have their hair modelled on: then only behind the face
 return p+P{(q.x-was.x)*o.s.x,(q.y-was.y)*o.s.y,(q.z-was.z)*o.s.z};
}
static void measure(const Cloth::Src& s,int woman,const signed char* part,Fit& o){
 const Frame& f=frames[woman];std::vector<float> r;o=Fit{};P lo={9,9,9},hi={-9,-9,-9};
 for(auto& q:s.v){int b=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[b])b=j;const int k=q.i[b]<48?part[q.i[b]]:-1;
  if(k==Head&&q.p.z>f.head.z+rimUp+rimTilt*(q.p.y-f.head.y-.03f)){o.head=true;lo={std::min(lo.x,q.p.x),std::min(lo.y,q.p.y),0};hi={std::max(hi.x,q.p.x),std::max(hi.y,q.p.y),std::max(hi.z,q.p.z)};}
  if((k==CalfL||k==CalfR||k==FootL||k==FootR)&&fabsf(q.p.z-f.ank.z-.07f)<.05f)r.push_back(sqrtf((fabsf(q.p.x)-f.ank.x)*(fabsf(q.p.x)-f.ank.x)+(q.p.y-f.ank.y)*(q.p.y-f.ank.y)));}
 if(o.head){o.lo=lo;o.hi=hi;}if(r.size()>7){std::sort(r.begin(),r.end());const float a=r[r.size()/8],b=r[r.size()/2];o.leg=b<.058f?std::min(1.32f,std::max(1.f,(r[r.size()*4/5]+.007f)/.050f)):std::min(1.f,std::max(.48f,(a-.016f)/.064f));}      // a thin leg stands in the boot, trousers fall over it
}
static void grow(Fit& a,const Fit& b){if(b.leg>0)a.leg=b.leg;if(!b.head)return;if(!a.head){a.lo=b.lo;a.hi=b.hi;a.head=true;return;}a.lo={std::min(a.lo.x,b.lo.x),std::min(a.lo.y,b.lo.y),0};a.hi={std::max(a.hi.x,b.hi.x),std::max(a.hi.y,b.hi.y),std::max(a.hi.z,b.hi.z)};}
// Body regions with useful geometry, independent of how a LOD splits its draws.
enum { TorsoRegion=1, LegsRegion=2, BodyRegions=3 };
static int regions(const Cloth::Src& s){
 // Neck weights can be assigned to Chest and shoes to Calf. Require actual
 // garment vertices at two heights. A head plus boots must never qualify.
 unsigned bands=0;
 for(auto& v:s.v){
  const float z=v.p.z;if(fabsf(v.p.x)>.255f)continue;
  if(z>.09f&&z<.235f)bands|=1;if(z>=.235f&&z<.40f)bands|=2;
  if(z<-.15f&&z>-.42f)bands|=4;if(z<=-.42f&&z>-.70f)bands|=8;
  if(bands==15)break;
 }
 return ((bands&3)==3?TorsoRegion:0)|((bands&12)==12?LegsRegion:0);
}
// ---- what Folk.h asks of a person, once a tick of the script
enum Kind{Quick,Plain,Novice,Couple,Able,Kinds};
enum Arms{Swing,Behind,Wide,Folded,Loose,Talk,Tight,Pocket};           // hanging and swinging, clasped at the back, held out, hands together in front, standing, telling something, close to the chest, in the pockets
struct Want{int id=0,kind=Plain,arms=Swing;float yaw=0,spin=0,push=0,stop=0,cross=0,look=0,own=0,low=0;bool plough=false,looks=false,hold[2]={},rail=false;P hand[2]={};DWORD at=0;};      // yaw and look in the world; hand: what the left or right hand holds, in the world
static Want want[32];static std::mutex wantLock;
static bool wanted(int id,Want& q){std::lock_guard<std::mutex> l(wantLock);for(auto& w:want)if(w.id==id&&id){q=w;return true;}return false;}
struct Foot{P p={};float yaw=0,z=0,pitch=0;bool up=false,set=false,own=false;float s=0;P from={};float fromYaw=0;};      // p, yaw in the world; s: how far a lifted foot has come; own: a small step of its own while standing
struct Who{Fit fit;LONG hatWait=-9;int hatTries=0;LONG observed=-9;int regionsSeen=0;float snow=0;int bare=99;LONG hung=-9;      // bare: pictures of this body since its skates were last drawn with it
 void observe(int bits){if(observed!=g_presents){observed=g_presents;regionsSeen=0;if(bare<99)bare++;}regionsSeen|=bits;if(regionsSeen==BodyRegions)shown=g_presents;}
 LONG shown=-9;int id=0,woman=0,way=0,kind=Plain;P at={},vel={};float yaw=0,phase=0,turn=0,rate=0;double t=0;LONG frame=-9,walked=-9;DWORD used=0;float m[Bones][12]={};
 Foot foot[2];bool striding=false;float push=0,stop=0,cross=0,bow=0,deep=0,gaze=0,down=0,own=0,low=0,load[2]={.5f,.5f},ice=0;P tip={},hip={},hand[2]={};bool handSet=false;
 float finger[2][12][12]={},grip=1,turnIn=.35f,flat[2]={};P grab[2]={},hold[2]={},holdFrom[2]={},holdTo[2]={};float held[2]={},holdS[2]={1,1};bool reach[2]={true,true};      // what the hands hold, in the world      // the bones of the fingers, how far they are bent, how far the palm is turned, laid flat on the rail
 float raw[Bones][12]={};LONG rawAt[Bones]={},wornAt=-9;float lift=0;float put[Bones][12]={};};      // raw: the game's own bones as last drawn; put: what the worn things and the mirrored body stand on, see worn()
#ifdef RINK_LAB
static double labClock=1000;static double clockMs(){return labClock;}            // the lab lives minutes in a second
#else
static double clockMs(){return nowMs();}
#endif
static bool dressedThisFrame(const Who& w){
#ifdef RINK_LAB
 // The stand-alone plaza lab submits its own body draws outside the game hooks.
 if(w.id>0)return w.frame==g_presents;
#else
 // Remix: the things are made at BeginScene for whoever was drawn just before; they are hung on in the game's own order to draw the body (RxFolk.h).
 if(w.id>0&&IsRemix())return g_presents-w.shown<=2;
#endif
 return w.shown==g_presents;
}
static Who all[96];static int posed=0;
// Nobody floats: the pose holds the ankle at the height of a skate (19 cm, a shoe 12 or 6), so whoever has none drawn on the feet comes down onto the soles (RTX, Snow1561 s93: everybody 7 to 13 cm over the ice).
static float sink(const Who& w){return w.bare>3?ankle-(1+frames[w.woman].ank.z):0;}
static void(*dress)(Who&)=nullptr;static int orders=0,seenOrders=0,whole=0,hungs=0;      // Remix: hangs the skates, scarf and hat on a body the moment the game has ordered it (Plaza.h); and what the log says about it
static Who& of(int id,int woman){Who* o=&all[0];for(auto& w:all){if(w.id==id&&id){w.used=GetTickCount();return w;}if(w.used<o->used)o=&w;}*o=Who{};o->id=id;o->woman=woman;o->used=GetTickCount();o->phase=float((unsigned(id)*2654435761u)>>16)/65536.f;return *o;}
static float gap(P q,P a,P b){const P d=b-a;const float t=std::min(1.f,std::max(0.f,(q-a).dot(d)/std::max(1e-6f,d.dot(d))));return (q-a-d*t).len();}
// Which part of the body each bone of a mesh moves: the one its skin lies along.
static void sort(const Cloth::Src& s,int woman,signed char* part){
 const Frame& f=frames[woman];float w[48]={};P c[48]={};for(auto& q:s.v)for(int j=0;j<4;j++)if(q.w[j]&&q.i[j]<48){w[q.i[j]]+=q.w[j];c[q.i[j]]=c[q.i[j]]+q.p*float(q.w[j]);}
 for(int j=0;j<48;j++){part[j]=-1;if(w[j]<1)continue;const P m=c[j]*(1/w[j]);const int e=m.x>0;float best=9;auto is=[&](int k,P a,P b,float r){const float d=gap(m,a,b)-r;if(d<best){best=d;part[j]=(signed char)k;}};
  is(Pelvis,f.pel+P{0,0,-.05f},f.low,.09f);is(Low,f.low,f.mid_,.08f);is(Midst,f.mid_,f.chest,.08f);is(Chest,f.chest,f.neck+P{0,0,-.03f},.10f);is(Chest,flip({.04f,f.sho.y,f.sho.z},e),flip(f.sho,e),.05f);is(Neck,f.neck,f.head,.03f);is(Head,f.head+P{0,.05f,.0f},f.head+P{0,.05f,.16f},.10f);
  const P S=flip(f.sho,e),E=flip(f.elb,e),W=flip(f.wri,e),H=flip(f.hip,e),K=flip(f.knee,e),A=flip(f.ank,e),T=flip(f.toe,e);
  is(ArmL+e,S,E,.03f);is(ForeL+e,E,W,.03f);is(HandL+e,W+(W-E)*.12f,W+(W-E)*.8f,.05f);is(ThighL+e,H+(K-H)*.12f,K,.03f);is(CalfL+e,K,A,.03f);is(FootL+e,A+P{0,0,-.03f},T,.05f);
  if((part[j]==ThighL+e||part[j]==CalfL+e)&&fabsf(m.z-f.knee.z)<.05f)part[j]=(signed char)(KneeL+e);}
}
// Several bones can move one part (spine, fingers): the one with most of its skin speaks for it; of the foot, the one at the ankle.
static void leads(const Cloth::Src& s,const signed char* part,signed char* lead){
 float w[48]={},z[48]={},best[Bones]={};for(auto& q:s.v)for(int j=0;j<4;j++)if(q.w[j]&&q.i[j]<48){w[q.i[j]]+=q.w[j];z[q.i[j]]+=q.w[j]*q.p.z;}for(int b=0;b<Bones;b++)lead[b]=-1;
 for(int j=0;j<48;j++){const int p=part[j];if(p<0||w[j]<1)continue;const float k=p==FootL||p==FootR?3.f+z[j]/w[j]:w[j];if(lead[p]<0||k>best[p]){best[p]=k;lead[p]=(signed char)j;}}
}
// The fingers are bones of their own (thumb, first, second, third, with three joints each) and stand spread and bent back in the game's rest pose. Right hand, man and woman.
static const P digit[2][12]={{{.486f,.033f,-.034f},{.476f,.048f,-.066f},{.468f,.058f,-.093f},{.543f,.049f,-.083f},{.563f,.058f,-.122f},{.574f,.064f,-.144f},{.555f,.026f,-.081f},{.575f,.028f,-.122f},{.589f,.030f,-.152f},{.547f,.001f,-.077f},{.571f,.003f,-.114f},{.586f,.003f,-.141f}},
 {{.459f,.094f,-.056f},{.447f,.119f,-.082f},{.438f,.131f,-.113f},{.492f,.110f,-.102f},{.507f,.116f,-.133f},{.514f,.119f,-.152f},{.495f,.092f,-.102f},{.510f,.095f,-.134f},{.520f,.097f,-.154f},{.493f,.067f,-.100f},{.508f,.065f,-.132f},{.517f,.065f,-.150f}}};
static P digitEnd(int woman,int k){const P* d=digit[woman];return k%3<2?d[k+1]:d[k]+(d[k]-d[k-1])*.75f;}
static void fingers(const Cloth::Src& s,int woman,const signed char* part,signed char* code){
 float w[48]={};P c[48]={};for(auto& q:s.v)for(int j=0;j<4;j++)if(q.w[j]&&q.i[j]<48){w[q.i[j]]+=q.w[j];c[q.i[j]]=c[q.i[j]]+q.p*float(q.w[j]);}
 for(int j=0;j<48;j++){code[j]=-1;if(w[j]<1||(part[j]!=HandL&&part[j]!=HandR))continue;const P m=flip(c[j]*(1/w[j]),part[j]==HandR),palm=frames[woman].wri*.45f+digit[woman][6]*.55f;float best=(m-palm).len();for(int k=0;k<12;k++){const float d=(m-(digit[woman][k]+digitEnd(woman,k))*.5f).len();if(d<best){best=d;code[j]=(signed char)k;}}}
}
struct M3{P x,y,z;P operator*(P a)const{return x*a.x+y*a.y+z*a.z;}};
static M3 basis(P z,P hint){M3 m;m.z=z.unit();m.x=(hint-m.z*hint.dot(m.z)).unit();m.y=m.z.cross(m.x);return m;}
static M3 carry(const M3& to,const M3& from){auto c=[&](float x,float y,float z){return to*P{from.x.x*x+from.x.y*y+from.x.z*z,from.y.x*x+from.y.y*y+from.y.z*z,from.z.x*x+from.z.y*y+from.z.z*z};};return{c(1,0,0),c(0,1,0),c(0,0,1)};}
static M3 upright(P up,float yaw){M3 m;m.z=up.unit();const P f={-sinf(yaw),cosf(yaw),0};m.x=f.cross(m.z).unit();m.y=m.z.cross(m.x);return m;}
static M3 swing(P a,P b){a=a.unit();b=b.unit();const P v=a.cross(b);const float c=a.dot(b),k=1/std::max(.05f,1+c);auto t=[&](P p){return p*c+v.cross(p)+v*(v.dot(p)*k);};return{t({1,0,0}),t({0,1,0}),t({0,0,1})};}
static M3 twist_(P a,float r){const float c=cosf(r),s=sinf(r);auto t=[&](P p){return p*c+a.cross(p)*s+a*(a.dot(p)*(1-c));};return{t({1,0,0}),t({0,1,0}),t({0,0,1})};}
static M3 both(const M3& a,const M3& b){return{a*b.x,a*b.y,a*b.z};}
#include "Stride.h"
}
