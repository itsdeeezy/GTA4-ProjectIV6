// Local powder. All coordinates in metres, Z up. Persistent 6.25 cm cells.
// The script stamps once per swept contact. Rendering may repeat or skip packets.
namespace Snow {
struct Grain {float press,lift,time,rib,sole,melt,wet,tall;};        // read back: time = fresh snow since then (m), rib = how far it has filled in (0..1), tall = the snow around it
struct Packed {
 float time;short press,lift;unsigned char tall,sole,melt,wet;
 Grain open()const{return {press/32000.f,lift/100000.f,time,0,sole/255.f,melt/255.f,wet/255.f,tall*.005f};}
 void put(const Grain& g){
  auto q=[](float v,float k,float lo,float hi){v*=k;return v<lo?lo:v>hi?hi:v;};
  time=g.time;press=short(q(g.press,32000,0,32000));lift=short(q(g.lift,100000,-32000,32000));tall=(unsigned char)(q(g.tall,200,0,255)+.5f);
  sole=(unsigned char)(q(g.sole,255,0,255)+.5f);melt=(unsigned char)(q(g.melt,255,0,255)+.5f);wet=(unsigned char)(q(g.wet,255,0,255)+.5f);
 }
};
static_assert(sizeof(Packed)==12);
struct Patch {Packed g[256];float z,used;long long key;int loose;};      // loose = passes left until thrown snow lies still
static int down(float x){const int i=int(x);return i-(x<float(i));}      // floor without a library call: noise is most of the cost of a chunk
static constexpr unsigned limit=8192;                   // 27 MB: about 8,000 square metres of tracks, what traffic marks within some 80 m of a busy junction. With 5,120 the same squares were put back over and over
static unsigned most9(){return T_field>.5f?limit:5120u;}
static Patch* patches=nullptr;static unsigned char (*ways)[256]=nullptr,wayNow=0;      // which way the last tyre rolled over a grain, half a turn in 1..255, 0 = none: the tread on the track map
static std::unordered_map<long long,unsigned> lookup;
struct Touch{int x,y,top;bool hot;};static void (*changed)(unsigned)=nullptr;                               // a square metre whose shape changed, and the coarsest ring that can show it
static std::vector<Touch> touched;static std::vector<std::pair<int,int>> printedNew;static std::unordered_set<long long> touchedSet;static int touchFar=4;
static void (*lost)(long long)=nullptr;static const std::unordered_set<long long>* only=nullptr;
// Who has to go when the field is full (tune word field, VIWinter.ini SnowFieldOrder = 0: the farthest of 48 at random, as before). Beyond 30 m whatever lies behind the camera goes
// first, the farthest of it before the rest, and a new square metre that would be the next to go does not come in at all: so the field comes to rest, however much has been driven there.
static long long keyOf[limit]={};static bool whole9[limit]={};static unsigned char softEdge[limit]={};      // whole9: everything ever pressed there is in it; softEdge: a side of it was drawn faded
struct Mend{bool on=false;int cx=0,cy=0;unsigned short want[16]={},failed[16]={};bool has(int x,int y)const{return (x>>4)==cx&&(y>>4)==cy&&(want[y&15]>>(x&15)&1);}};static Mend mend9;      // the squares of one 16 m place that are being put back
struct Victim{unsigned ix;long long key;float worth;};static std::vector<Victim> victims;static size_t victimAt=0;static bool (*complete)(int,int)=nullptr;static bool (*leave)(int,int)=nullptr;
static volatile float viewX=0,viewY=0,calmX=0,calmY=0;static int refused9=0,thrown9=0,thrownWrong=0;      // where the camera looks, and where it has looked for the last seconds
      // TrackMemory.h: a square metre that had to make room; the squares that are being put back, no other is written to
static unsigned cursor,strokes,fractures;static volatile float homeX=0,homeY=0;
static float now,amount,fall,laid;                      // laid = metres of fresh snow that have come down since the start; tracks fill in by it
static bool ready;static void (*erase)()=nullptr;
static std::mutex guard;
static bool inSight(float dx,float dy,float d){return viewX*viewX+viewY*viewY<.1f||dx*viewX+dy*viewY>.5f*d||dx*calmX+dy*calmY>.3f*d;}
static float worth(float dx,float dy){const float q=dx*dx+dy*dy;return q<900.f||inSight(dx,dy,sqrtf(q))?q:1e6f+q;}      // the highest goes first
static float worth(long long k){return worth(float((k>>34)-100000)+.5f-homeX,float(((k>>14)&0xfffff)-100000)+.5f-homeY);}
// The drawing thread asks the field how deep the snow lies at every wheel, while a helper presses tracks into it. A Windows lock is not fair: a helper that lets go and takes it again at once
// kept the drawing thread standing for up to 86 ms (Snow1481). So the helper steps back while somebody of the picture waits. VIWinter.ini TracksGiveWay = 0 (tune word giveway): as before.
static std::atomic<int> waitingFront{0};static std::atomic<int> frontTimes{0},frontUs{0},frontMost{0};static std::atomic<int> heldMost[5]={};      // helper: 0 rows of a piece 1 tracks pressed 2 put back 3 searched
static int microseconds(LONG64 from){static const double k=[]{LARGE_INTEGER f;QueryPerformanceFrequency(&f);return 1e6/double(f.QuadPart);}();LARGE_INTEGER t;QueryPerformanceCounter(&t);return int(double(t.QuadPart-from)*k);}
static LONG64 clockNow(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart;}
static void atLeast(std::atomic<int>& a,int v){int w=a.load(std::memory_order_relaxed);while(v>w&&!a.compare_exchange_weak(w,v,std::memory_order_relaxed)){}}
struct Front{      // whoever a picture waits for
 Front(){if(guard.try_lock())return;const LONG64 t=clockNow();waitingFront++;guard.lock();waitingFront--;const int us=microseconds(t);frontTimes++;frontUs+=us;atLeast(frontMost,us);}
 ~Front(){guard.unlock();}Front(const Front&)=delete;Front& operator=(const Front&)=delete;};
struct Behind{      // the helpers
 LONG64 t;int kind;explicit Behind(int k):kind(k){if(T_giveway>.5f&&waitingFront.load()>0){const LONG64 s=clockNow();while(waitingFront.load()>0&&microseconds(s)<3000)SwitchToThread();}guard.lock();t=clockNow();}
 ~Behind(){const int us=microseconds(t);guard.unlock();atLeast(heldMost[kind],us);}Behind(const Behind&)=delete;Behind& operator=(const Behind&)=delete;};
static void lockReport(){const int n=frontTimes.exchange(0),us=frontUs.exchange(0),m=frontMost.exchange(0);int h[5];for(int k=0;k<5;k++)h[k]=heldMost[k].exchange(0);
 Log("snow lock (giveway %.0f): the picture waited %d times, %.2f ms in all, %.2f at most; held by the helper at most: a row %.2f, a track %.2f, put back %.2f, search %.2f, track map %.2f ms",T_giveway,n,us*.001,m*.001,h[0]*.001,h[1]*.001,h[2]*.001,h[3]*.001,h[4]*.001);}
static constexpr float refill=5.5f;                     // laid is in metres: the pace at which old tracks are looked at again
static float left(float gone){gone=sat(gone);return 1-gone*sqrtf(gone);}       // first only the edges go round, then the floor comes up
static float replayAt=-1;static float when(){return replayAt>=0?replayAt:laid;}                                  // a track put back from memory keeps its own time
static float replayTall=0;static void (*noted)(const Record&,float)=nullptr;
// Fresh snow fills a track by the centimetre and not by its share: a print 3 cm deep is gone after five of them, a furrow of 24 cm after
// forty (some 15 minutes of light snowfall leave it nearly as it was). Its floor does not sink while the snow around it grows.
struct Age{float fresh,gone,fade,pit;};
static Age age(const Grain& g){
 const float fresh=std::max(0.f,when()-g.time),tall=std::max(.02f,g.tall),deep=std::max(std::max(tall*.72f*g.press,fabsf(g.lift)),tall*g.melt),gone=sat(.6f*fresh/std::max(.012f,deep)),fade=left(gone);
 return {fresh,gone,fade,fade*tall/(tall+fresh)};
}
static int key(int x,int y){return x*16384+y;}
static long long key3(int x,int y,int z){return ((long long)(x+100000)<<34)|((long long)(y+100000)<<14)|(z+4096);}
static Patch* tile(int x,int y,float z,bool create){
 if(!patches)return nullptr;
 // Floors of a building or a road under a bridge keep separate snow.
 static Patch* last=nullptr;static int lx,ly;
 if(last&&lx==x&&ly==y&&last->key>=0&&fabsf(last->z-z)<.2f)return last;
 const int level=down(z*.5f);Patch* best=nullptr;
 for(int k:{0,1,-1}){
  auto it=lookup.find(key3(x,y,level+k));if(it==lookup.end())continue;Patch* q=patches+it->second;      // of two sheets the nearer one, whatever was asked before
  if(fabsf(q->z-z)<.74f&&(!best||fabsf(q->z-z)<fabsf(best->z-z)))best=q;
 }
 if(best){last=best;lx=x;ly=y;return best;}
 if(!create)return nullptr;
 unsigned ix;long long k=key3(x,y,level);auto it=lookup.find(k);
 // Another sheet has this number already, three quarters of a metre or more away: the newcomer takes the free number of the storey above or below, or finds no place. It emptied the other one before:
 // square white pads one metre wide in a rolled street (Snow1571 s10).
 if(it!=lookup.end()){bool bare=true;for(const auto& g:patches[it->second].g)if(g.press||g.lift||g.melt||g.wet){bare=false;break;}
  if(!bare){bool room=false;for(int o:{1,-1})if(lookup.find(key3(x,y,level+o))==lookup.end()){k=key3(x,y,level+o);room=true;break;}if(!room)return nullptr;it=lookup.end();}}
 if(it!=lookup.end())ix=it->second;
 else{
  if(T_field>.5f&&leave&&!mend9.on&&leave(x,y))return nullptr;      // the card still shows its old tracks as they were, and one new mark alone would wipe them out
  if(cursor<most9())ix=cursor++;
  else if(T_field>.5f){
   const float mine=worth(x+.5f-homeX,y+.5f-homeY);float w=-1;ix=0;bool found=false;
   while(victimAt<victims.size()&&!found){const Victim& v=victims[victimAt];if(keyOf[v.ix]==v.key&&(w=worth(v.key))>=v.worth*.7f){ix=v.ix;found=true;}else victimAt++;}
   if(!found){static unsigned hand=0;w=-1;for(int q=0;q<48;q++){hand=(hand+1)%limit;const float a=worth(keyOf[hand]);if(a>w){w=a;ix=hand;}}}
   if(w<=mine){static long long same=-1;refused9+=same!=k;same=k;if(lost)lost(k);return nullptr;}
   if(found)victimAt++;thrown9++;thrownWrong+=w<1e6f&&mine>=1e6f;if(lost)lost(keyOf[ix]);lookup.erase(patches[ix].key);}
  else{                                                  // the farthest of a few makes room: what lies round the player stays
   static unsigned hand=0;float worst=-1;ix=0;for(int q=0;q<48;q++){hand=(hand+1)%most9();const long long c=patches[hand].key;const float a=c<0?1e6f:float((c>>34)-100000)-homeX,b=c<0?0:float(((c>>14)&0xfffff)-100000)-homeY,d=a*a+b*b;if(d>worst){worst=d;ix=hand;}}
   if(lost&&patches[ix].key>=0)lost(patches[ix].key);lookup.erase(patches[ix].key);}
  lookup[k]=ix;
 }
 auto &p=patches[ix];memset(&p,0,sizeof p);p.z=z;p.key=k;p.used=now;keyOf[ix]=k;whole9[ix]=!complete||complete(x,y);softEdge[ix]=0;last=&p;lx=x;ly=y;return &p;
}
static void store(int x,int y,float z,const Grain& g,bool shows=true,bool again=false){      // again: its shape stays, but a wheel has just been here
 if(only&&!only->count(key3(x>>4,y>>4,0)>>14)||mend9.on&&!mend9.has(x>>4,y>>4))return; Patch* p=tile(x>>4,y>>4,z,true);if(!p)return;
 Grain k=g;if(k.tall<=0)k.tall=std::max(.02f,amount);if(replayAt>=0&&replayTall>0)k.tall=std::min(k.tall,replayTall);
 p->g[(x&15)+16*(y&15)].put(k);if(shows||again)ways[p-patches][(x&15)+16*(y&15)]=wayNow;p->used=now;p->loose=10;
 if(shows&&touchedSet.insert(key3(x>>4,y>>4,touchFar)).second)touched.push_back({x>>4,y>>4,touchFar,g.melt>.02f||g.wet>.02f});
 if((shows||again)&&changed)changed(unsigned(p-patches));      // every time: a mark that came between the copy to the card and the emptying of the list above was missing there until snow had fallen on it
}
static float grounded(P p);                                // the street under a thing whose place is given by its middle
static float smooth(float a){a=sat(a);return a*a*(3-2*a);}
static float mix(float a,float b,float t){return a+(b-a)*t;}
static float sq(float a){return a*a;}
static float noise(float x,float y){
 int i=down(x),j=down(y);UINT k=UINT(i)*7771u+UINT(j);
 float u=smooth(x-i),v=smooth(y-j);
 return mix(mix(hash(k),hash(k+7771),u),mix(hash(k+1),hash(k+7772),u),v);
}
#include "RoofTable.h"
#include "Ground.h"
#include "Waters.h"
static void (*prepare)()=nullptr;
static void start(){
 std::lock_guard<std::mutex> lock(guard);
 Land::init();Waters::init();Lanes::init();Wet::init();if(prepare)prepare();if(!patches){ways=new unsigned char[limit][256]();patches=new Patch[limit]();}ready=true;
}
static float grounded(P p){float z,g;return Land::peek(p.x,p.y,z,g)&&p.z-z>-.4f&&p.z-z<1.9f?z:p.z;}
// Cars and other big things that stand on the snow: no snow comes down beneath them, the wind piles it up behind them.
struct Block{int id;P o,x,y;float half,len,since,seen;bool gone;};
static std::vector<Block> blocks;
// The dry place under a standing car runs out over most of a metre, ragged: a ruler-straight box with round corners stayed behind on the road when a car had left (Snow1137).
static float dryAt(float x,float y,float in){return smooth((.10f-in+.50f*(noise(x*.85f+7,y*.85f-3)-.5f)+.22f*(noise(x*2.9f,y*2.9f+41)-.5f))*1.25f);}
static float around(float px,float py,float z,float h){                  // guard is held
 for(auto& b:blocks){
  const float dx=px-b.o.x,dy=py-b.o.y;if(dx*dx+dy*dy>25||fabsf(z-b.o.z)>1.6f)continue;
  const float s=fabsf(dx*b.x.x+dy*b.x.y)-b.half,a=fabsf(dx*b.y.x+dy*b.y.y)-b.len,in=std::max(s,a),grown=laid-b.since;
  if(h>amount*1.15f)h=mix(h,amount*.95f,smooth((.34f-in)*4.f));                          // the plough went round it: no bank where a car stands
  if(in<.50f)h=std::max(.0f,h-std::min(h*.92f,grown)*dryAt(px,py,in));            // dry strip below
  const P w=WindNow();const float side=(dx*w.x+dy*w.y);const float out=std::max(0.f,in);
  if(climate.eroded>.001f&&in>-.1f)h+=std::min(.22f,climate.eroded*5.f)*sat(grown*40)*(side>0?1.f:.35f)*smooth(1-fabsf(out-.35f)/.95f);
 }
 return h;
}
// The lanes round a place, by squares of four metres. The script asks for the wheels of eight cars, for people and for drifting snow over thirty metres in turn: with one list that
// moved along with the question nearly every question made it anew (7 to 12 us). Same answers (760,000 places on lanes.bin, 25 Dec).
struct NearLanes{int i=INT_MIN,j=0;std::vector<Lanes::Piece> list;};
static const std::vector<Lanes::Piece>& lanesAt(float x,float y){
 static thread_local NearLanes held[64];const int i=down(x*.25f),j=down(y*.25f);NearLanes& n=held[(i&7)+8*(j&7)];
 if(n.i!=i||n.j!=j){Lanes::nearby(i*4.f,j*4.f,i*4.f+4,j*4.f+4,n.list);n.j=j;n.i=Lanes::all.empty()?INT_MIN:i;}return n.list;
}
static Bed whole(P p,float scale){
 float z,f,kerb,sure=0;if(!Land::peek(p.x,p.y,z,f,&kerb,&sure)||fabsf(z-p.z)>.62f)return {};
 static thread_local std::vector<Lanes::Piece> one;static thread_local float x0=1e9f,y0=1e9f;const bool lanes=kerb>-3.1f||kerb<-90,by=T_lanelists>.5f;
 if(lanes&&!by&&(p.x<x0||p.y<y0||p.x>x0+4||p.y>y0+4)){x0=p.x-2;y0=p.y-2;Lanes::nearby(x0,y0,x0+4,y0+4,one);}
 const std::vector<Lanes::Piece>& list=lanes&&by?lanesAt(p.x,p.y):one;
 float lee=0;if(climate.eroded>.0005f)lee=shelter(p.x,p.y,z,[](float a,float b,float c){float q,g;return Land::peek(a,b,q,g)&&g>0;});
 Lanes::Roll r=kerb>-1.9f||kerb<-90?Lanes::at(p.x,p.y,z,.0625f,list):Lanes::Roll{};if(kerb>-3.1f&&kerb<2.7f)r.road=sure*Lanes::beside(p.x,p.y,z,list);
 Bed b=street(p.x,p.y,blanket(p.x,p.y,scale,f,lee,z),scale,kerb<-90&&r.cover+r.churn>0?9.f:kerb,r,.0625f);b.h=around(p.x,p.y,z,b.h);return b;
}
static float base(P p,float scale){return whole(p,scale).h;}
static Grain sample(int x,int y,float z){
 Patch* p=tile(x>>4,y>>4,z,false);if(!p)return {};
 const Grain a=p->g[(x&15)+16*(y&15)].open();if(a.press<=0&&a.lift==0&&a.melt<=0&&a.wet<=0)return {};
 const Age q=age(a);return {a.press*q.pit,a.lift*q.fade,q.fresh,q.gone,a.sole*q.pit,a.melt*q.pit,a.wet*sat(1-q.fresh*22),a.tall+q.fresh};
}
// Cells nobody has touched have no age of their own.
static void blend(Grain& r,const Grain& g,float w,float& m){
 r.press+=w*g.press;r.lift+=w*g.lift;r.sole+=w*g.sole;r.melt+=w*g.melt;r.wet+=w*g.wet;if(g.tall>0){m+=w;r.time+=w*g.time;r.rib+=w*g.rib;r.tall+=w*g.tall;}
}
static void aged(Grain& r,float m){if(m>0){m=1/m;r.time*=m;r.rib*=m;r.tall*=m;}}
static Grain change(P p){
 float x=p.x*16,y=p.y*16;int i=down(x),j=down(y);x-=i;y-=j;
 const Grain g[4]={sample(i,j,p.z),sample(i+1,j,p.z),sample(i,j+1,p.z),sample(i+1,j+1,p.z)};
 const float w[4]={(1-x)*(1-y),x*(1-y),(1-x)*y,x*y};Grain r={};float m=0;
 for(int k=0;k<4;k++)blend(r,g[k],w[k],m);
 aged(r,m);return r;
}
static float displaced(float h,Grain g){
 // Packed snow fills the void below the tyre and does not pass through the road.
 // Fresh powder goes down to a quarter, the older bed below it to little more than half.
 const float share=std::min(.45f,.20f+.26f*sat(1-climate.loose/std::max(.01f,amount)));
 return std::max(0.f,(mix(h,h*share,g.press)+g.lift*(1-g.press))*(1-g.melt));
}
// 20.8 mm local relief. Replace only triangles that actually carry a
// recent foot load. Outer vertices are interpolated on the existing
// shared edges. No coplanar layer and no geometry outside the survey.
struct Contact {P p,dir;float sign,at,load,deep;};
static Contact contacts[320];static unsigned nextContact=0;
struct Stroke{P p,dir;float half,w,phase,span,at,load;};static Stroke strokesSeen[768];static unsigned nextStroke=0;
static void roll(const Record& r){             // a piece of a fresh tyre track: its tread is drawn close to the camera
 if(r.w<.1f||r.w>.6f)return;strokesSeen[nextStroke++%768]={r.a,r.b,r.h*.5f,r.w*.5f,r.meta,r.last,when(),r.alpha};
 for(int j=-1;j<=1;j++)printedNew.push_back({down(r.a.x+j*r.b.x*r.h*.5f),down(r.a.y+j*r.b.y*r.h*.5f)});
}
static void remember(const Record& r,float h){
 if(!(r.h>.26f&&r.h<.5f&&r.k==9&&r.alpha>.04f))return;
 contacts[nextContact++%320]={r.a,r.b,r.meta,when(),r.alpha,h>.17f?.045f:std::max(.012f,.72f*h)};
 for(int j=-1;j<=1;j+=2)for(int i=-1;i<=1;i+=2)printedNew.push_back({down(r.a.x+i*.2f),down(r.a.y+j*.2f)});
}
// A wheel: a flat packed floor as wide as the tyre, a clean wall on each side, and on top of it what was squeezed out.
// Measured (34 vehicle tests, 4 to 23 cm of snow): a wheel goes down three quarters of the depth, as wide as the tyre, clean walls
// and nothing thrown up in light snow; only settled or wet snow breaks up along the edge, 3 cm high in lumps. On a driven street
// the loose snow is never deeper than traffic leaves it, so the same rule makes a shallow band there.
// In deep snow the side of a rut leans back to 45 degrees at most (wider = how much further out it begins than in shallow snow; nothing on a road). It rose within 12 cm whatever the depth:
// walls of 75 degrees, and torn needles wherever a coarser piece of ground stood in (Snow1571 s31).
static float pressedAt=0;                               // when the wheel stood there whose mark is being pressed now (0 = no wheel)
static float wheelDid=0;                                // by how much the last wheel changed the ground under its middle, m
static void wheel(const Record& r,float h,bool road){
 wheelDid=0;struct Way{~Way(){wayNow=0;}}way9;{float t=atan2f(r.b.y,r.b.x)/3.14159265f;t-=floorf(t);wayNow=r.w<.34f?(unsigned char)(1+int(t*254+.5f)):0;}      // a wheel that slides or ploughs leaves a wide mark without a tread
 const float half=r.h*.5f,w=r.w*.5f,cell=.0625f,chord=std::min(.22f,sqrtf(h*.62f)),before9=road?.150f:.125f;const P p=r.a;++strokes;
 const float share=std::min(.45f,.20f+.26f*sat(1-climate.loose/std::max(.01f,amount))),down3=.75f*(road?std::min(h,.052f+.12f*std::max(0.f,h-.052f)):h),most=std::min(.97f,down3/std::max(.01f,h*(1-share))),soft=std::max(before9,1.5f*most*h*(1-share)),wider=soft-before9,reach=w+.26f+wider,stiff=smooth((1-climate.loose/std::max(.01f,amount))*2.5f-1.1f);
 const float dx=fabsf(r.b.x)*(half+chord)+fabsf(r.b.y)*reach,dy=fabsf(r.b.y)*(half+chord)+fabsf(r.b.x)*reach,load=sat(r.alpha);
 for(int y=down((p.y-dy)*16);y<=(p.y+dy)*16;y++)
 for(int x=down((p.x-dx)*16);x<=(p.x+dx)*16;x++){
  const float u=x*cell-p.x,v=y*cell-p.y,a=u*r.b.x+v*r.b.y,s=fabsf(u*r.b.y-v*r.b.x),ends=fabsf(a)-half;
  if(ends>chord)continue;
  const float along=sat(1-std::max(0.f,ends)/(chord+.01f)),jag=(road?.060f:.075f)*(noise(x*.83f,y*.83f)-.5f)+(road?.045f*(noise(x*.11f+7,y*.11f)-.5f):.030f*(noise(x*.33f+5,y*.33f)-.5f));
  const float in=(road?smooth((w+.5f*before9+wider-s+jag)/soft):smooth((w+.45f*before9+wider-s+jag)/soft))*smooth(along*1.6f),rim=sat(1-fabsf(s-w-wider-.095f)/(road?.105f:.095f))*along*(1-in)*(road?1.f:smooth(noise(x*.14f+3,y*.14f)*2.8f-.50f));
  if(in+rim<=.01f)continue;
  Grain g=sample(x,y,p.z);const float was=displaced(h,g);
  const float crumb=1.25f*ragged(x*cell,y*cell);
  g.press=std::max(g.press,in*load*most);g.sole*=1-in;g.rib=0;
  if(in>.5f)g.lift*=1-in*load;
  g.lift=std::min(.12f,std::max(g.lift,std::min(road?.013f:.055f,h*(road?.13f:.36f))*(road?stiff:.55f+.45f*stiff)*rim*crumb*load*(1-g.press)));
  const float did=fabsf(displaced(h,g)-was);if(in>.5f)wheelDid=std::max(wheelDid,did);const bool again=T_trails>.01f&&in>.4f&&g.time>.0006f;
  g.time=when();g.tall=h;store(x,y,p.z,g,did>.006f,again);          // the next car in the same rut changes nothing of its shape, only the snow that had fallen into it is pressed again
 }
}
static void furrow(P a,P b,float load){
 const P d={b.x-a.x,b.y-a.y,0};const float L=d.len();if(L<.2f)return;const P t=d*(1/L);
 struct Far{Far(){touchFar=4;}~Far(){touchFar=2;}}far_;
 for(int y=down((std::min(a.y,b.y)-.32f)*16);y<=(std::max(a.y,b.y)+.32f)*16;y++)for(int x=down((std::min(a.x,b.x)-.32f)*16);x<=(std::max(a.x,b.x)+.32f)*16;x++){
  const float u=x*.0625f-a.x,v=y*.0625f-a.y,go=u*t.x+v*t.y,s=fabsf(u*t.y-v*t.x)+.045f*(noise(x*.7f,y*.7f)-.5f);if(go<-.12f||go>L+.12f||s>.30f)continue;
  const float h=base({x*.0625f,y*.0625f,b.z},amount),deep=smooth((h-.16f)/.09f);if(deep<.02f)continue;
  const float ends=smooth((std::min(go,L-go)+.12f)/.10f),in=smooth((.165f-s)/.075f)*ends*deep*load,mid=1-.16f*sinf(3.14159f*sat(go/L)),rim=sat(1-fabsf(s-.21f)/.075f)*ends*deep*load*(1-in)*smooth(noise(x*.17f+9,y*.17f)*2.6f-.5f);
  if(in+rim<.02f)continue;Grain g=sample(x,y,b.z);const float was=displaced(h,g);
  const float floor1=in*mid*(.64f+.10f*(noise(x*.31f,y*.31f)-.5f));g.press=std::max(g.press,floor1);g.sole=std::min(g.sole,g.press-floor1);if(in>.5f)g.lift*=1-in;g.lift=std::max(g.lift,std::min(.050f,h*.13f)*rim*(.6f+.8f*noise(x*.8f,y*.8f)));g.rib*=1-in;
  if(fabsf(displaced(h,g)-was)>.004f){g.time=when();g.tall=h;store(x,y,b.z,g);}
 }
}
// Snow that has been trodden before never goes flat where it lies deep: the boots break it into plates and lumps of 15 to 30 cm, some low,
// some tilted, and every new step lowers its own spot and lifts what is beside it by a few centimetres.
static float lump(float x,float y){
 x*=4.4f;y*=4.4f;const int i=down(x),j=down(y);float a=9,b=9,ox=0,oy=0;UINT id=0;
 for(int v=-1;v<2;v++)for(int u=-1;u<2;u++){const UINT k=UINT(i+u)*73856093u^UINT(j+v)*19349663u;const float X=i+u+.15f+.7f*hash(k)-x,Y=j+v+.15f+.7f*hash(k+1)-y,d=X*X+Y*Y;if(d<a){b=a;a=d;id=k;ox=X;oy=Y;}else if(d<b)b=d;}
 return sat(.10f+.90f*hash(id+2)+.9f*(ox*(hash(id+3)-.5f)+oy*(hash(id+4)-.5f)))*smooth((sqrtf(b)-sqrtf(a))*3.2f+.12f);
}
static bool again(P p,P d){float most=0;for(float t:{-.08f,.02f,.12f})most=std::max(most,change({p.x+d.x*t,p.y+d.y*t,p.z}).press);return most>.34f;}
static void trample(P b,const Record& r,float high){
 P a=b;{const P want=b-r.b*1.1f;float best=1.1f;for(auto& s:contacts)if(s.sign*r.meta>0&&s.load>0&&fabsf(s.p.z-b.z)<.5f){const float d=(P{s.p.x-want.x,s.p.y-want.y,0}).len(),l=(P{s.p.x-b.x,s.p.y-b.y,0}).len();if(d<best&&l>.25f&&l<1.6f){best=d;a=s.p;}}}
 P t=b-a;t.z=0;const float L=t.len(),load=sat(r.alpha),share=std::min(.45f,.20f+.26f*sat(1-climate.loose/std::max(.01f,amount)));t=L>.05f?t*(1/L):r.b;++strokes;
 for(int y=down((std::min(a.y,b.y)-.44f)*16);y<=(std::max(a.y,b.y)+.44f)*16;y++)for(int x=down((std::min(a.x,b.x)-.44f)*16);x<=(std::max(a.x,b.x)+.44f)*16;x++){
  const float X=x*.0625f,Y=y*.0625f,u=X-a.x,v=Y-a.y,go=std::min(L,std::max(0.f,u*t.x+v*t.y)),d=sqrtf(sq(u-go*t.x)+sq(v-go*t.y))+.06f*(noise(x*.7f,y*.7f)-.5f);if(d>.40f)continue;
  const float h=base({X,Y,b.z},amount),deep=smooth((h-.16f)/.06f);if(deep<.02f)continue;
  Grain g=sample(x,y,b.z);const float was=displaced(h,g),along=(X-b.x)*r.b.x+(Y-b.y)*r.b.y,side=(X-b.x)*r.b.y-(Y-b.y)*r.b.x,foot=smooth((1.3f-sqrtf(sq(along/.17f)+sq(side/.08f)))*3);
  float stays=.25f+.40f*lump(X,Y);stays=mix(stays,std::max(.20f,stays-.14f),foot);
  const float in=smooth((.25f-d)/.10f)*deep*load,ring=smooth(1-fabsf(d-.30f)/.10f)*deep*load*sat(g.press*3-.9f);
  g.press=sat(mix(g.press,sat((1-stays)/(1-share)),in*(g.press>.3f?.75f:1.f))-ring*(1-in)*.07f*noise(x*.5f+3,y*.5f)/std::max(.2f,h)*(1/(1-share)));
  g.sole*=1-in;g.lift*=1-in;if(fabsf(displaced(h,g)-was)>.004f){g.time=when();g.tall=h;store(x,y,b.z,g);}
 }
}
namespace Scrape{static void run(const Record&);}      // Scrape.h: shovels and ploughs, record 29
static void later(const Record& r);                      // Rolling.h: the builder thread loads the ground there and cuts then
static void cut(const Record& r){
 bool boot=r.k==9,plow=r.k==11;
 P p=r.a;if(!Land::here(p.x,p.y)){later(r);return;}
 float half=r.h*.5f,w=r.w*.5f;
 float h=base(p,amount);
 if(h<=0||r.h>5||r.w>3||r.w<=0)return;
 if(noted)noted(r,h);
 if(boot&&r.h>=.5f&&fabsf(r.w-.52f)<.006f)w=.5f*std::min(.78f,.52f+.9f*std::max(0.f,h-.15f));     // crouched: the deeper it lies, the wider knees and shins sweep
 if(plow&&h<.165f)return;
 if(boot){
  if(h>.20f&&r.h>.26f&&r.h<.5f&&again(p,r.b)){trample(p,r,h);remember(r,h);return;}
  // From some 20 cm on a leg no longer steps over the snow but pushes through it: the print runs into the one this foot made before.
  if(h>.17f&&r.h>.26f&&r.h<.5f){const P want=p-r.b*1.1f;const Contact* from=nullptr;float best=1.1f;
   for(auto& s:contacts)if(s.sign*r.meta>0&&s.load>0&&fabsf(s.p.z-p.z)<.5f){const float d=(P{s.p.x-want.x,s.p.y-want.y,0}).len(),l=(P{s.p.x-p.x,s.p.y-p.y,0}).len();if(d<best&&l>.25f){best=d;from=&s;}}
   if(from)furrow(P{from->p.x,from->p.y,p.z},p,sat(r.alpha));}
  remember(r,h);}
 const bool tyre=!boot&&!plow;if(tyre){if(replayAt<0)roll(r);float z,f,kerb=-99;Land::peek(p.x,p.y,z,f,&kerb);wheel(r,h,kerb>0);return;}
 struct Near{Near(int k){touchFar=k;}~Near(){touchFar=4;}}near_(boot?2:4);
 float slump=boot?0.f:smooth((h-.049f)*6.9f);
 float edge=boot?.082f:(plow?.32f:.24f)+slump*(.126f+(plow?.62f*std::min(.40f,std::max(0.f,h-.16f)):0.f));
 const bool shaped=boot&&r.h>.26f&&r.h<.5f,wide=boot&&!shaped;if(wide){half=std::max(0.f,half-w*.6f);edge+=.05f;}      // knees and bodies: round ends, no ruler's edge; only a boot is drawn from its own shape later
 float dx=fabsf(r.b.x)*half+fabsf(r.b.y)*w+edge+(wide?w:0.f);
 float dy=fabsf(r.b.y)*half+fabsf(r.b.x)*w+edge+(wide?w:0.f);

 float impulse=sat(r.alpha);
 ++strokes;if(h>.176f&&!boot)++fractures;
 for(int y=down((p.y-dy)*16);y<=(p.y+dy)*16;y++)
 for(int x=down((p.x-dx)*16);x<=(p.x+dx)*16;x++){
  float u=x*.0625f-p.x,v=y*.0625f-p.y;
  float a=u*r.b.x+v*r.b.y,s=u*r.b.y-v*r.b.x;
  float ends=std::max(0.f,fabsf(a)-half);
  // Heel and toe carry most of the load. Leave an arch on the instep,
  // with mirrored left/right offset. Short contacts also cover snowballs.
  float dist=sqrtf(s*s+ends*ends)-w;
  float lug=0,available=h;if(wide)dist+=.11f*(noise(x*.21f+4,y*.21f)-.5f)+.05f*(noise(x*.6f,y*.6f+7)-.5f);
  if(boot){
   available=base({x*.0625f,y*.0625f,p.z},amount);
   if(available<=.011f)continue;
   if(r.h>.26f&&r.h<.5f){
    float toe=sqrtf(sq(s-.006f*r.meta)+sq(.65f*(a-.054f)))-w;
    float heel=sqrtf(sq(s+.003f*r.meta)+sq(.86f*(a+.095f)))-.84f*w;
    float arch=sqrtf(sq(s-.022f*r.meta)+sq(.49f*(a+.026f)))-.54f*w;
    dist=std::min(std::min(toe,heel),arch);
    lug=smooth((fabsf(a+.027f)-.017f)*44.f);
   }
  }
  // Pack more firmly in the centre. Leave a little natural variation
  // in the edge where the blocks break the surface, stable in world space.
  float scatter=boot?0.f:noise(x*.22f,y*.22f)-.5f;
  float spread=slump*((plow?.117f+.55f*std::min(.40f,std::max(0.f,h-.16f)):.117f)+.048f*scatter);
  float path=dist+(.035f+.051f*slump)*scatter;
  float strength=boot?smooth(.52f-14.5f*dist)*(.79f+.21f*lug):smooth((.059f+.63f*spread-path)/(.102f+spread));
  float lip=smooth(1-fabsf(dist/edge-.45f)*1.91f);
  if((strength+lip)<=0)continue;
  auto g=sample(x,y,p.z);
  float load=plow?sat(1-.097f/h):impulse;
  if(boot){
   load*=smooth((available-.011f)*53.f);
   if(load<=0.f)continue;
  }
  if(!shaped)g.sole*=1.f-strength*load;
  float initial=g.press;
  // Multiple adjacent stamps must not turn the side of a rut into
  // a wall. Only the central strip can reach full compaction.
  float room=1.f-slump*(1.f-strength)*.84f;
  if(wide)g.press=std::max(g.press,strength*load*(.86f+.28f*noise(x*.27f,y*.27f+5)));               // dragged along: one band, no bars where two pieces overlap
  else g.press+=strength*load*std::max(0.f,room-g.press);
  if(shaped)g.sole=std::min(g.press,g.sole+(g.press-initial));
  // Neighbouring grains share a low-frequency ridge. Avoid a row of
  // independent spikes along an otherwise continuous compressed rut.
  float rough=.76f+.31f*(boot?noise(x*.22f,y*.22f):scatter+.5f)+.12f*hash(UINT(x)*2717u+UINT(y));
  float ridge=std::min(plow?.127f:.064f,available*(boot?.112f*(1.f-g.press):plow?.34f:.31f))*lip*rough;
  float bias=1.f+(s<0?-1:1)*(plow?r.meta:0.f);
  ridge*=1.f-.62f*slump*smooth(strength*1.45f);
  if(boot){g.rib*=1-strength*load;
  }
  g.lift=std::min(.16f,std::max(g.lift*(1-strength*load),ridge*bias*load));
  if(g.press>initial||g.lift>0){
   g.time=when();g.tall=available;store(x,y,p.z,g);
  }
 }
}
// Bounded surface transport, from an exposed patch to a downwind patch.
// Deposit only what could be removed. Packed tracks resist entrainment.
static void blow(const Record& r){
 P d=r.b*r.h;
 int x0=int(roundf(r.a.x*16)),y0=int(roundf(r.a.y*16));
 int dx=int(roundf(d.x*16)),dy=int(roundf(d.y*16));
 float h=base(r.a,amount),z=r.a.z;
 for(int y=-3;y<=3;y++)for(int x=-3;x<=3;x++){
  float w=sat(1-(x*x+y*y)/11.f);if(w<=0)continue;
  int i=x+x0,j=y+y0,u=i+dx,v=j+dy;
  auto a=sample(i,j,z),b=sample(u,v,z);
  float share=std::min(.0038f*w*r.alpha*(1-a.press),
     std::min(.095f-b.lift,.36f*h+a.lift));
  if(share<=0||b.press>.45f||a.press>.45f)continue;
  a.lift-=share;b.lift+=share;a.time=b.time=laid;
  store(i,j,z,a);store(u,v,z,b);
 }
}
// Heat (fire, exhaust, warm water) and blasts. a = place, w = radius, alpha = how much melts in this step, last = 1 for a blast.
static void react(const Record& r){
 const bool blast=r.last>.5f;const float reach=r.w*(blast?2.1f:1.f)+.12f;
 for(int y=down((r.a.y-reach)*16);y<=(r.a.y+reach)*16;y++)
 for(int x=down((r.a.x-reach)*16);x<=(r.a.x+reach)*16;x++){
  const float X=x*.0625f-r.a.x,Y=y*.0625f-r.a.y,d=sqrtf(X*X+Y*Y),angle=atan2f(Y,X);
  // The rim follows the ground noise and, in a blast, the rays of thrown snow.
  float q=d/std::max(.05f,r.w)+.22f*(noise(x*.31f,y*.31f)-.5f)+.10f*(noise(x*.9f,y*.9f)-.5f);
  if(blast)q+=.20f*(noise(angle*4.5f+40,r.w*9)-.5f);
  if(q>(blast?2.1f:1.f))continue;
  Grain g=sample(x,y,r.a.z);const float in=smooth((1.f-q)*(blast?4.5f:2.6f));
  if(blast){
   g.melt=std::max(g.melt,in*.97f);g.wet=std::max(g.wet,.55f*in);g.press*=1-in;g.rib*=1-in;g.sole*=1-in;
   const float ring=smooth((q-.86f)*5)*smooth((2.1f-q)*1.1f);
   g.lift=std::min(.16f,g.lift+ring*r.h*(.55f+.9f*noise(x*.45f,y*.45f))/std::max(1.f,q*q*q));
  }else{
   g.melt=sat(g.melt+r.alpha*in);g.wet=std::max(g.wet,smooth((1.05f-q)*3.2f));
   if(q>.72f)g.press=std::max(g.press,.35f*smooth((1-q)*6));                // the shrinking edge sags
  }
  g.time=when();store(x,y,r.a.z,g);
 }
}
// 27 = a thing that stands still: a = place, b = forward, w = half width, h = half length, last = its handle
static void stand(const Record& r){
 const int id=int(r.last);for(auto& b:blocks)if(b.id==id){if((b.o-r.a).len()<.35f){b.seen=now;return;}b.seen=-9;}
 if(blocks.size()>=48)return;P y=r.b;y.z=0;y=y.unit();blocks.push_back({id,r.a,{y.y,-y.x,0},y,r.w,r.h,laid,now,false});
}
static void vacate(const Block& b){
 const float grown=.7f*(laid-b.since);if(grown<.010f)return;const float R=b.half+b.len;
 for(int y=down((b.o.y-R)*16);y<=(b.o.y+R)*16;y++)for(int x=down((b.o.x-R)*16);x<=(b.o.x+R)*16;x++){
  const float dx=x*.0625f-b.o.x,dy=y*.0625f-b.o.y,in=std::max(fabsf(dx*b.x.x+dy*b.x.y)-b.half,fabsf(dx*b.y.x+dy*b.y.y)-b.len);if(in>.5f)continue;
  const float z=grounded({x*.0625f,y*.0625f,b.o.z});Grain g=sample(x,y,z);g.lift-=std::min(.09f,grown)*dryAt(x*.0625f,y*.0625f,in);g.time=laid;store(x,y,z,g);
 }
}
// Water and slush: soaks and settles the snow without baring the street at once.
static void soak(const Record& r){
 const float reach=r.w+.1f;
 for(int y=down((r.a.y-reach)*16);y<=(r.a.y+reach)*16;y++)
 for(int x=down((r.a.x-reach)*16);x<=(r.a.x+reach)*16;x++){
  const float X=x*.0625f-r.a.x,Y=y*.0625f-r.a.y;const float q=sqrtf(X*X+Y*Y)/std::max(.05f,r.w)+.3f*(noise(x*.4f,y*.4f)-.5f);
  if(q>1)continue;Grain g=sample(x,y,r.a.z);const float in=smooth((1-q)*2.4f)*r.alpha;
  g.wet=sat(g.wet+in);g.press=std::max(g.press,g.press+(.86f-g.press)*in);g.melt=sat(g.melt+.16f*in);g.lift*=1-in;g.time=laid;store(x,y,r.a.z,g);
 }
}
// Thrown and piled snow slides until it lies at rest: loose heaps at 38 degrees, cut walls hold up to about 65.
static bool slump(){
 Behind lock(0);static unsigned turn=0;
 for(unsigned k=0;k<cursor;k++){
  Patch& p=patches[(turn+k)%cursor];if(p.loose<=0||p.key<0)continue;turn=(turn+k+1)%cursor;p.loose--;
  float H[256];const int X=int((p.key>>34)-100000)*16,Y=int(((p.key>>14)&0xfffff)-100000)*16;bool moved=false;
  for(int i=0;i<256;i++)H[i]=(fabsf(p.g[i].lift/100000.f)>.004f||p.g[i].press>600||p.g[i].melt>6)?1.f:0.f;
  bool any=false;for(float v:H)any|=v>0;if(!any){p.loose=0;return true;}
  for(int i=0;i<256;i++){P at={(X+(i&15))*.0625f,(Y+(i>>4))*.0625f,p.z};H[i]=displaced(base(at,amount),sample(X+(i&15),Y+(i>>4),p.z));}
  static const int dx[]={1,0},dy[]={0,1};
  for(int j=0;j<16;j++)for(int i=0;i<16;i++)for(int q=0;q<2;q++){
   const int u=i+dx[q],v=j+dy[q];if(u>15||v>15)continue;int a=i+16*j,b=u+16*v;if(H[a]<H[b])std::swap(a,b);
   const float diff=H[a]-H[b],up=std::max(0.f,p.g[a].lift/100000.f),steep=up>.006f?.055f:.25f;if(diff<=steep)continue;
   const float go=std::min(.24f*(diff-steep),up>.006f?up:.012f);if(go<.0008f)continue;
   Grain A=p.g[a].open(),B=p.g[b].open();if(B.tall<=0){B.tall=A.tall;B.time=A.time;}A.lift-=go;B.lift=std::min(.16f,B.lift+go/std::max(.25f,1-B.press));p.g[a].put(A);p.g[b].put(B);H[a]-=go;H[b]+=go;moved=true;
  }
  if(!moved)p.loose=0;if(!p.loose||(p.loose&3)==0){if(touchedSet.insert(key3(X>>4,Y>>4,2)).second)touched.push_back({X>>4,Y>>4,2,false});if(changed)changed(unsigned(&p-patches));}
  return true;
 }
 return false;
}
// Blood: the game puts its own stain on the street, under the snow. Here it soaks into the snow instead: a joined patch with a dark
// middle, drops around it, a little sunk in. Three centimetres of new snow cover it. The last 64 are kept, wherever they are.
struct Stain{P p;float r,load,at;};static Stain stains[64];static unsigned stainNext=0;
static float shows(const Stain& s){return s.load*sat(1.1f-(laid-s.at)*36);}
static void bleed(const Record& r){
 Stain* s=nullptr;for(auto& o:stains)if(o.r>0&&sq(o.p.x-r.a.x)+sq(o.p.y-r.a.y)<.16f&&fabsf(o.p.z-r.a.z)<.7f)s=&o;
 if(s&&s->r>=r.w-.01f&&s->load>=r.alpha-.02f&&laid-s->at<.002f)return;
 if(!s){s=&stains[stainNext++%64];*s={r.a,0,0,laid};}
 s->r=std::max(s->r,std::min(1.2f,r.w));s->load=std::max(shows(*s),sat(r.alpha));s->at=laid;
 const float reach=s->r*.55f;
 for(int y=down((s->p.y-reach)*16);y<=(s->p.y+reach)*16;y++)for(int x=down((s->p.x-reach)*16);x<=(s->p.x+reach)*16;x++){
  const float q=sqrtf(sq(x*.0625f-s->p.x)+sq(y*.0625f-s->p.y))/reach+.5f*(noise(x*.4f,y*.4f)-.5f);if(q>1)continue;
  Grain g=sample(x,y,s->p.z);const float in=smooth((1-q)*1.8f)*s->load;g.melt=std::max(g.melt,.14f*in);g.wet=std::max(g.wet,.30f*in);g.time=when();store(x,y,s->p.z,g);}
 for(int y=down(s->p.y-s->r);y<=down(s->p.y+s->r);y++)for(int x=down(s->p.x-s->r);x<=down(s->p.x+s->r);x++)if(touchedSet.insert(key3(x,y,down(s->p.z)*8+3)).second)touched.push_back({x,y,3,false});
}
// How red it is here (0..1) and how much of that is the dark middle.
static float bloodAt(float x,float y,float z,float& core){
 float red=0;core=0;for(auto& s:stains){if(s.r<=0||fabsf(s.p.z-z)>.9f)continue;const float dx=x-s.p.x,dy=y-s.p.y,q=dx*dx+dy*dy;if(q>s.r*s.r)continue;const float show=shows(s);if(show<=.01f)continue;
  const float d=sqrtf(q)/s.r,a=noise(x*6.1f,y*6.1f)-.5f,b=noise(x*17.f,y*17.f);
  red=std::max(red,show*smooth((.56f+.50f*a+.14f*(b-.5f)-d)*2.3f));red=std::max(red,.26f*show*smooth((.90f+.4f*a-d)*1.6f));core=std::max(core,show*smooth((.30f+.35f*a-d)*3.f));
  const float seed=s.p.x*3.7f+s.p.y*5.3f;for(int j=0;j<4;j++){const float t=6.283f*noise(seed+j*7.7f,3.f),far1=s.r*(.58f+.38f*noise(seed+j*3.1f,9.f)),big=.016f+.030f*sq(noise(seed+j*5.9f,17.f)),e=sqrtf(sq(dx-far1*cosf(t))+sq(dy-far1*sinf(t)));red=std::max(red,.85f*show*smooth((big*1.5f-e)/big));}}
 return red;
}
static void apply(const Packet& q,int size){
 Front lock;const Record* bed=nullptr;
 for(int j=0;j<size;j++)if(q.list[j].k==12){bed=&q.list[j];break;}
 const bool counted=bed&&bed->last>0;                                   // the script sends the snowfall sum itself
 if(q.time<now){nextContact=nextStroke=0;memset(contacts,0,sizeof contacts);memset(strokesSeen,0,sizeof strokesSeen);blocks.clear();memset(stains,0,sizeof stains);for(unsigned i=0;i<cursor;i++)patches[i].key=-1;lookup.clear();cursor=strokes=fractures=0;laid=0;if(erase)erase();}
 else if(!counted)laid+=std::min(1.f,q.time-now)*std::max(0.f,q.fall)*.000208f;
 const float dt=std::min(1.f,std::max(0.f,q.time-now));
 now=q.time;fall=q.fall;amount=bed?bed->w:0;
 // A sum that jumps (a game loaded, weather set by hand) is no snow that fell beside the cars that stand there: every one of them left a box as deep as the whole winter.
 if(counted){if(bed->last-laid>.012f)for(auto& b:blocks)b.since+=bed->last-laid;laid=std::max(laid,bed->last);climate.loose=bed->h;climate.rate=bed->alpha;climate.eroded=bed->meta;}
 climate.open=sat(climate.open+(climate.rate<.00002f?dt/300.f*(.6f+.8f*wetness()):-climate.rate*dt/.022f));          // five dry minutes open the streets, two centimetres of new snow close them
 // Worn wet streets freeze over after dark and thaw in the morning: one step each way, every piece is built again once.
 if(!Wet::ice()||q.night<.35f||climate.rate>.0010f)climate.glaze=0;else if(q.night>.75f&&climate.rate<.0004f)climate.glaze=1;
 for(int j=0;j<size;j++)if(q.list[j].k==14){const P a=q.list[j].a;const float k=std::min(1.f,dt*.05f);climate.wind=climate.wind+(a-climate.wind)*k;if(q.list[j].h>=1)climate.open=sat(q.list[j].h-1);break;}
 if(!ready||amount<=0)return;

 for(int j=0;j<size;j++){Record r=q.list[j];      // 28 without a load is no blood but a car that shakes the bushes (Shed.h), told at the height of its body
  // Heat and water are told with the height of the engine or the pipe: their marks belong to the street below, not to a second sheet over it.
  if(r.k==25||r.k==26)r.a.z=grounded(r.a);
  if(r.k>=9&&r.k<=11)cut(r);else if(r.k==15)blow(r);else if(r.k==25){if(noted)noted(r,amount);react(r);}else if(r.k==26)soak(r);
  else if(r.k==27)stand(r);else if(r.k==28){if(r.alpha>0)bleed(r);}else if(r.k==29)Scrape::run(r);
 }
 // Something that has left leaves its dry print behind; it fills in like any other.
 for(size_t i=0;i<blocks.size();){Block& b=blocks[i];if(now-b.seen<4.f){i++;continue;}vacate(b);blocks[i]=blocks.back();blocks.pop_back();}
}
static float depth(float x,float y,float z,float scale){
 Front lock;
 if(!ready)return scale;
 P p={x,y,z};return displaced(base(p,scale),change(p));
}
// Snow above the street at a point near the given height, and the street itself.
static bool bed(P p,float reach,float& road,float& snow){
 float f;if(!Land::peek(p.x,p.y,road,f)||fabsf(road-p.z)>reach)return false;
 p.z=road;Front lock;snow=displaced(base(p,amount),change(p));return true;
}
// Panels on roofs and ledges (Exterior.h) share this buffer.
static Mesh verts;static std::vector<UINT> faces;
static void face(int a,int b,int c,int d){faces.insert(faces.end(),{UINT(a),UINT(b),UINT(c),UINT(c),UINT(b),UINT(d)});}
static float uv(float x){return .015f+.97f*fabsf(x*.41f-2*floorf(.205f*x)-1);}
}
