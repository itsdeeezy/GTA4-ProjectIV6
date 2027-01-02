// Vehicle snow (replaces CoatAG.h). One LOCAL-space mesh per car, rebuilt only when the car's loss moves a step,
// so Remix keeps a stable handle (motion vectors) and FusionFix draws a static buffer with a world matrix.
// Source: snowcar.bin (tools/winter/bakeSnow.py). The visible edge is the phi = 0 contour of the deposit, cut
// exactly, so it lies on the paint: no alpha test, no floating rim, no stair steps.
namespace Coat {
struct V {short x,y,h,s;unsigned char e,m,d,b,w[4];};
static_assert(sizeof(V)==16);
struct Out {P p,n;DWORD c;float u,v;};
static_assert(sizeof(Out)==36);
struct Entry {UINT at,nv,ni;};
struct Panel {float x0=9,x1=-9,y0=9,y1=-9;};
// The car seen from above in cells of 4 cm (8 cm far away): paint height, distance to the edge, panels, steepness, hollows.
struct Plan {struct Spot {float h=0,e=0,w[4]={},gx=0,gy=0,low=0;bool on=false;};int nx=0,ny=0;float cell=.04f,x0=0,y0=0;std::vector<Spot> at;};
// What has happened to it (record 40, VIWinter Past.cs). wind: where it blows to, radians in the car's own plan view.
// The kinds of car, the same numbers in Past.cs.
enum Kind{PLAIN,DEEP,OWNER,WARM,SCOUR,LAYER,SLAB,LEE,RIDGE,BITES,TREE,THAW,PLATES,SHADE,GONE};
struct Past {UINT seed=1;float age=.3f,dirt=0,wind=0,drift=.2f,brush=0,tree=0,creep=0,hole=0,heat=0,since=0,veil=0;int kind=PLAIN;      // since: metres of new snow that have fallen on it after all that; veil: how far the arc its blades once cut has filled again
 bool like(const Past& o)const{return seed==o.seed&&kind==o.kind&&fabsf(age-o.age)<.12f&&fabsf(dirt-o.dirt)<.12f&&fabsf(drift-o.drift)<.12f&&(drift<.08f||fabsf(sinf((wind-o.wind)*.5f))<.12f)&&fabsf(brush-o.brush)<.06f&&fabsf(tree-o.tree)<.1f&&fabsf(creep-o.creep)<.04f&&fabsf(hole-o.hole)<.05f&&fabsf(heat-o.heat)<.2f&&fabsf(since-o.since)<std::max(.0025f,.12f*o.since)&&fabsf(veil-o.veil)<.13f;}};
struct Source {uint64_t key=0;Plan plan;std::vector<V> v;std::vector<unsigned short> t;UINT used=0;float hw=0,front=-9,back=9;Panel panel[5];};     // the windscreen in plan view
struct Spot {P p,out;float deep=0;};      // where an edge has broken off: car space, the way out, how thick it was
struct Shape {std::vector<Out> verts;std::vector<UINT> faces;UINT solid=0;double field=0;Spot broke[5];int breaks=0;};      // faces: the solid snow, from [solid] on the dust
// A new dent: the last shape is drawn on until the one that fits is there, denthold pictures at most. Without this the snow of a car blinked at every bump.
struct Stay {UINT from=0,of=0;static int bumps,most,blank;bool keeps(UINT shown,UINT wanted);};int Stay::bumps=0,Stay::most=0,Stay::blank=0;
struct Kept;struct Pair {IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;UINT vcap=0,icap=0,since=0;};
struct Car {
 Stay stay;std::shared_ptr<const Dents::Table> dent,bent;      // the dents it has, and those its coat was built for
 std::shared_ptr<const Kept> kept;Pair old;UINT oldV=0,oldI=0,oldSolid=0;double made=0,swap=-9;P at={};UINT went=0;      // old: the last coat, while the new one grows through it
 unsigned edges=0;UINT model=0;int lod=-1;float loss[7]={-1,-1,-1,-1,-1,-1,-1},depth=-1;Past past;P bias={};UINT seen=0,asked=0,solid=0;remixapi_MeshHandle film=nullptr,haze=nullptr;bool skin=false;      // RTX: grain cut out one by one, and the soft film under it

 UINT nv=0,ni=0,vcap=0,icap=0;IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;
 remixapi_MeshHandle h=nullptr;Calm calm;Spot broke[5];int breaks=0;UINT put=0;
};
struct Draw {Car* car;P o,a,b,z;bool fixed=false;Calm* calm=nullptr;bool air=false;};      // fixed: one car, one mesh - may be left standing in the ray tracer
static std::unordered_map<uint64_t,Entry> index;
static std::unordered_map<uint64_t,std::shared_ptr<Source>> cache;static std::mutex shelf;      // the builder reads the sources, Blowoff.h looks at them
static std::unordered_map<int,Car> cars;
static std::vector<Draw> queue,bladesBehind;
static FILE* file=nullptr;
static double spent=0,worst=0,growing=0,grown=0,handing=0,handed=0,making=0,handedMade=0,handedWork=0;static UINT tick=0,serial=0;static int budget=0,builds=0;static bool direct=false;      // direct: build where it is asked for (lab)
bool Stay::keeps(UINT shown,UINT wanted){
 if(T_dentseat<.5f||shown==wanted){from=0;return true;}
 if(!from||of!=shown){from=std::max(1u,tick);of=shown;bumps++;}      // a shape in between has come meanwhile: it counts anew
 most=std::max(most,int(tick-from));if(tick-from<=UINT(T_denthold))return true;blank++;return false;
}
static std::vector<std::pair<UINT,remixapi_MeshHandle>> grave;       // the ray tracer may still hold last frame's mesh
static float ease(float x){x=sat(x);return x*x*(3-2*x);}
// A level in whole steps that does not swing between two of them.
static int settle(int had,float x){return had>=0&&fabsf(x-had)<.80f?had:int(x+.5f);}
static bool read(){
 file=open("snowcar.bin");if(!file)return false;
 UINT head[2]={},row[5];bool ok=fread(head,4,2,file)==2&&head[0]==0x32435649&&head[1]<=2048;
 for(UINT i=0;ok&&i<head[1];i++){
  ok=fread(row,4,5,file)==5&&row[1]<2&&row[3]&&row[3]<65000&&row[4]&&row[4]%3==0&&row[4]<400000;
  if(ok)index[(uint64_t(row[1])<<32)|row[0]]={row[2],row[3],row[4]};
 }
 if(!ok){index.clear();fclose(file);file=nullptr;}
 Log("car snow: %u meshes, ready %d",UINT(index.size()),ok);
 return ok;
}
static bool has(UINT model){return index.count(model)!=0;}
static void survey(Source& s,int lod);
// What is at hand, without reading anything: for the powder that comes off.
static std::shared_ptr<const Source> peek(UINT model,int lod){
 std::lock_guard<std::mutex> hold(shelf);for(int k=0;k<2;k++){auto c=cache.find((uint64_t(lod^k)<<32)|model);if(c!=cache.end()&&!c->second->v.empty())return c->second;}return nullptr;
}
static std::shared_ptr<const Source> source(UINT model,int lod){
 const uint64_t key=(uint64_t(lod)<<32)|model;
 {std::lock_guard<std::mutex> hold(shelf);auto c=cache.find(key);if(c!=cache.end()){c->second->used=tick;return c->second->v.empty()?nullptr:c->second;}}
 auto i=index.find(key);if(i==index.end())return nullptr;
 auto fresh=std::make_shared<Source>();Source& s=*fresh;s.key=key;s.used=tick;s.v.resize(i->second.nv);s.t.resize(i->second.ni);
 if(fseek(file,i->second.at,SEEK_SET)||fread(s.v.data(),16,s.v.size(),file)!=s.v.size()||fread(s.t.data(),2,s.t.size(),file)!=s.t.size()||
    *std::max_element(s.t.begin(),s.t.end())>=s.v.size()){s.v.clear();s.t.clear();}
 else{
  for(auto& q:s.v)if(q.w[3]>170&&q.y>0){float x=fabsf(q.x*.00025f),y=q.y*.00025f;s.hw=std::max(s.hw,x);s.front=std::max(s.front,y);s.back=std::min(s.back,y);}
  for(auto& q:s.v){int k=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[k])k=j;Panel& b=s.panel[k==3&&q.y<0?4:k];const float x=q.x*.00025f,y=q.y*.00025f;if(fabsf(x)>.95f&&s.hw>.3f)continue;b.x0=std::min(b.x0,x);b.x1=std::max(b.x1,x);b.y0=std::min(b.y0,y);b.y1=std::max(b.y1,y);}
  survey(s,lod);
 }
 // Six megabytes of them at most: the plan of a near car is as large as its mesh.
 std::lock_guard<std::mutex> hold(shelf);auto size=[](const Source& q){return q.v.size()*16+q.t.size()*2+q.plan.at.size()*sizeof(Plan::Spot);};size_t all=size(s);for(auto& c:cache)all+=size(*c.second);
 while(all>6000000&&!cache.empty()){auto old=cache.begin();for(auto k=cache.begin();k!=cache.end();++k)if(k->second->used<old->second->used)old=k;all-=size(*old->second);cache.erase(old);}
 cache[key]=fresh;return s.v.empty()?nullptr:fresh;
}
// The deposit. phi is a distance in metres to where snow ends: the panel edge or the melt line, whichever is nearer
// (smooth minimum). Thickness is a quarter ellipse over phi, so every edge is a rounded lip of packed snow.
static std::vector<Out> verts;static std::vector<UINT> faces;
static float grit(float x,float y){                // smooth noise, -1..1, from a table of random numbers
 static float lot[128*128];static bool dealt=false;if(!dealt){for(int k=0;k<128*128;k++)lot[k]=Frost::hash(UINT(k)*73856093u+11)*2-1;dealt=true;}
 const int i=int(x+65536.f)-65536,j=int(y+65536.f)-65536;x-=i;y-=j;x=x*x*(3-2*x);y=y*y*(3-2*y);const float *p=lot+((j&127)<<7),*q=lot+(((j+1)&127)<<7);const int a=i&127,b=(i+1)&127;
 const float u=p[a]+(p[b]-p[a])*x,v=q[a]+(q[b]-q[a])*x;return u+(v-u)*y;
}
static float (*bladeField)(const void*,P,float)=nullptr;       // Wipers.h: metres to the part of the glass its blades have swept
// Metres to the arc the blades keep free; without real blades two ellipses in plan view, for the glass leans back.
static float swept(const Source& s,const void* blades,float x,float y,float h,float wipe){
 if(blades&&bladeField)return bladeField(blades,{x,y,h},wipe);
 const float rx=.78f*s.hw,ry=.90f*(s.front-s.back);float r=9;for(int k=0;k<2;k++){const float u=(x-(k?.10f:-.70f)*s.hw)/rx,v=(y-s.front)/ry;r=std::min(r,sqrtf(u*u+v*v));}return(r-wipe)*std::min(rx,ry);
}
#include "Shape.h"
// For the powder that comes off (Blowoff.h) only: roughly the order in which a panel gives up its snow, 0 first .. 1 last. In still air that is the bake's own order (rims and warm middle first);
// the more the wind drove it (bias), the more the snow goes from the windward edge backwards, in bays and tongues of a forearm's length.
static float order(const Source& s,const V& q,P bias){
 const float m=q.m/255.f,drive=.62f*std::min(1.f,fabsf(bias.x)+fabsf(bias.y));if(drive<.02f)return m;
 int k=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[k])k=j;const Panel& b=s.panel[k==3&&q.y<0?4:k];const float x=q.x*.00025f,y=q.y*.00025f,X=std::max(.3f,b.x1-b.x0),Y=std::max(.3f,b.y1-b.y0);
 const float down=(bias.x*(x-.5f*(b.x0+b.x1))/X+bias.y*(y-.5f*(b.y0+b.y1))/Y)/std::max(.3f,fabsf(bias.x)+fabsf(bias.y));      // -.5 windward .. .5 lee
 const float bay=.12f*grit(x*2.6f+11,y*1.5f+q.h*.0004f)+.022f*grit(x*7.f,y*4.2f+5);
 return m+(sat(.5f+down+bay)-m)*drive;
}
static thread_local float strokeEnd=0;      // set by it: 1 where the nearest edge is where a blade turns round, 0 along the arc its tip draws
// loss[6]: how far the roof's blanket has slid forward over the windscreen, 0..1. Colours: r light, g crust (0 fresh powder .. 1 old), b dirt,
// a .5..1 = solid snow from its edge inwards, 0...5 = dust that lets the paint through.
// Pass these flags in the job so a QA toggle cannot split one build.
constexpr unsigned SEAT=8, PARTS=16;
namespace Panels {
struct PanelRow {uint64_t key;UINT count,start,num;};
struct PanelSpan {unsigned short first,count;BYTE bits;};
#include "SnowParts.inc"
// Sparse spans refer to the surveyed vertices, including the mirror islands.
// A broken pane by itself does not mean the entire door has fallen off.
static void mark(const Source& s,unsigned missing,std::vector<BYTE>& bare){
 const auto row=std::lower_bound(std::begin(rows),std::end(rows),s.key,
  [](const PanelRow& r,uint64_t k){return r.key<k;});
 if(row!=std::end(rows)&&row->key==s.key&&row->count==s.v.size()){
  for(UINT j=0;j<row->num;j++){
   const auto& a=spans[row->start+j];
   if(a.bits&missing)std::fill_n(bare.begin()+a.first,a.count,1);
  }
 }
 // Screen weights and fallback for vehicles outside this survey.
 for(size_t i=0;i<s.v.size();i++){
  const V& q=s.v[i];
  if(((missing&64)&&q.w[1]>112)||((missing&128)&&q.w[2]>112)||
     ((missing&(q.y<0?2:1))&&q.w[3]>112))bare[i]=1;
 }
}
static unsigned flags(const float* loss,unsigned doors){
 return PARTS|((doors|(loss[1]<0?64:0)|(loss[2]<0?128:0)|
                 (loss[3]<0?1:0)|(loss[4]<0?2:0))<<8);
}
static bool lost(unsigned prev,unsigned now){return (now&~prev)>>8;}
}
static void deposit(Shape& to,const Source& s,const float* loss,float depth,P bias,const void* blades,const Past& past,const Kept* was=nullptr,Kept* now=nullptr,unsigned edges=0){
 auto& verts=to.verts;auto& faces=to.faces;size_t dustAt=0,dustEnd=0;static std::vector<float> bulk,keen,cliff,stand;to.breaks=0;
 auto lift=[](float deep,float over,float sharp){const float k=1-(.32f+.42f*sharp)*over;return deep*sqrtf(std::max(0.f,1-k*k));};      // how high the lip still is right at the edge
 {const double t0=LivePose::seconds();grow(s,loss,depth,bias,past,blades,was,now);to.field=1000*(LivePose::seconds()-t0);}static std::vector<float> phi,dust,lean;static std::vector<UINT> asDust,film;film.clear();
 const float o1=20+(past.seed%977)*.37f,o2=20+(past.seed%613)*.53f,toX=past.kind==OWNER||past.kind==RIDGE?.995f:cosf(past.wind),toY=past.kind==OWNER||past.kind==RIDGE?.10f:sinf(past.wind),crust=past.age*(1-sat(past.since/.022f)*.85f),dirt=past.dirt*(1-sat(past.since/.018f));      // what lies on top: new snow is white
 static std::unordered_map<UINT,UINT> cut;
 if(!blades)strokeEnd=0;
 // One translation per column, including its dust, cut edge and skirt.
 // The game samples the paint. Sampling again 10 cm above it left a
 // different dent in the top of the blanket. Derive normals after bending.
 const bool seat=(edges&SEAT)&&dented;
 static std::vector<P> shift;
 static std::vector<BYTE> bare;
 const size_t n=s.v.size();
 if(seat)shift.resize(n);
 const unsigned missing=edges>>8;
 const bool trim=seat||missing;
 if(trim)bare.assign(n,0);
 if(missing)Panels::mark(s,missing,bare);
 verts.resize(n);phi.resize(n);faces.clear();cut.clear();
 static std::vector<float> dropBy,hang,deep;dropBy.resize(n);hang.resize(n);deep.resize(n);dust.assign(n,0);lean.assign(n,0);bulk.assign(n,0);keen.assign(n,0);cliff.assign(n,0);stand.assign(n,0);asDust.assign(n,~0u);
 struct Seg{UINT a,b;};static std::vector<Seg> rim,shore;shore.clear();static std::vector<P> out;rim.clear();out.assign(n,P{0,0,0});
 // Two wiper arms: each clears an arc of the screen (an ellipse in plan view, the glass leans back).
 const float wipe=loss[5],ry=.90f*(s.front-s.back);const bool arms=wipe>.004f&&s.hw>.3f&&ry>.15f&&past.veil<.02f;
 // The grain is laid along the car's own outline, not from straight above: that drew it out into fur where bonnet and screens slope.
 constexpr int BINS=180;static float mean[BINS],ruler[BINS+1];static int count[BINS];memset(mean,0,sizeof mean);memset(count,0,sizeof count);
 for(auto& q:s.v)if(abs(q.x)<2200){const int b=std::min(BINS-1,std::max(0,int((q.y*.00025f+4.5f)*20.f)));mean[b]+=q.h*.00025f;count[b]++;}
 {float lastZ=0;bool any=false;for(int b=0;b<BINS;b++){if(count[b]){mean[b]/=count[b];if(!any)for(int c=0;c<b;c++)mean[c]=mean[b];any=true;lastZ=mean[b];}else mean[b]=lastZ;}
  ruler[0]=0;for(int b=0;b<BINS;b++){const float dz=std::min(.09f,fabsf(mean[std::min(BINS-1,b+1)]-mean[std::max(0,b-1)])*.5f);ruler[b+1]=ruler[b]+sqrtf(.0025f+dz*dz);}}
 auto along=[&](float y){const float t=std::min(BINS-1e-3f,std::max(0.f,(y+4.5f)*20.f));const int b=int(t);return ruler[b]+(ruler[b+1]-ruler[b])*(t-b);};
 for(size_t i=0;i<n;i++){
  const V& q=s.v[i];
  float x=q.x*.00025f,y=q.y*.00025f,h=q.h*.00025f,e=q.e*.00125f-.05f;
  // Snow does not end in a drawn line: it breaks along lumps of a hand's width and crumbs of a few centimetres. Whole, it is smooth.
  const bool screen=q.w[3]>40&&y>0;
  const float lump=grit(x*7.3f+o1,(y+.8f*h)*7.3f),crumb=grit(x*17.f+o2,(y+.8f*h)*17.f+9);
  // The cells of the field never show: it is read a finger beside the place, each time another way.
  const Cell c=look(s.plan,x+.013f*crumb+.012f*grit(x*9.f+o1,y*9.f),y+.013f*lump+.012f*grit(x*9.f,y*9.f+o2));const float torn=1-ease((c.f-.02f)/.17f),lee=(x*toX+y*toY*.45f)*past.drift,sharp=past.kind==PLATES?1.f:sat((.95f*grit(x*1.15f+o1+40,(y+h)*1.15f+o2)+.45f*lee+.38f*crust+(past.kind==OWNER||past.kind==RIDGE||past.kind==BITES||past.kind==PLATES||past.kind==SLAB?.42f:past.kind==DEEP?-.10f:.06f))*2.1f)*sat((c.T-.028f)/.03f);
  keen[i]=sharp;cliff[i]=q.b/255.f;
  const float plain=past.kind==PLATES?.25f:past.kind==RIDGE||past.kind==OWNER?.6f:1.f;float melt=c.f+plain*torn*(.030f*lump+.011f*crumb+.015f*sharp*(.62f-1.9f*fabsf(grit(x*10.5f+o2,(y+.8f*h)*10.5f+o1))))*(1-.6f*q.w[3]/255.f);
  const float k=.035f;float t=sat(.5f+.5f*(melt-e)/k);
  float f0=melt+(e-melt)*t-k*t*(1-t);
  if(seat){
   const P d=shift[i]=dented->at({x,y,h});
   // Even the fresh layer and the dust film must let go at a hard hit.
   // Fracture the margin along the same clumps as the melt line.
   const float crack=.070f+.009f*lump+.004f*crumb;
   if(d.dot(d)>crack*crack)bare[i]=1;
  }
  if(trim&&bare[i])f0=std::min(f0,-.35f);
  float ridge=0,limit=melt,cut=0;
  if(arms&&q.w[3]>40&&y>0){
   float outside;
   outside=swept(s,blades,x,y,h,wipe)+(blades?.004f*lump+.005f*crumb:0.f);
   const float g=sat(.5f+.5f*(outside-f0)/.02f);f0=outside+(f0-outside)*g-.02f*g*(1-g);limit=std::min(limit,outside);cut=1-ease((outside-e+.02f)/.05f);
   // A blade cuts a clean arc. What it pushed along lies as a small ragged ridge where it turns round, hardly any beside the arc.
   ridge=sat(1-fabsf(outside-.035f)/.045f)*(.10f+(blades?strokeEnd:.3f)*(.25f+.75f*sat(.35f+.9f*crumb+.5f*lump)));
  }
  // Out past the cabin: a mirror carries a small cap of its own, a wing ends at its edge. Neither grows a curtain.
  const float aside=s.hw>.3f?sat((fabsf(x)-s.hw-.015f)/.04f):0.f;const bool mirror=y<s.front+.02f&&y>s.back-.2f;
  const float D=std::max(mirror&&aside>0?std::min(c.T,c.T+(.050f-c.T)*aside):c.T,.003f),warm=past.heat*q.w[1]/255.f;float thin=1-ease((D-.012f)/.026f),R=(.016f+.46f*D+.022f*thin)*(1-(.24f+.58f*sharp)*torn*(1-warm)*(1-thin))*(1-.55f*sharp)+warm*torn*.55f*D,over=0;      // where it melts it ends as a wedge, where it broke as a wall
  R+=(.012f+.20f*D-R)*cut;      // the lip is round, half as wide as the blanket is thick; a blade leaves a wall
  // Settled snow does not stop at a panel edge: it grows out over it and hangs down the side in lobes, some deep, some hardly there.
  if(f0<R)over=sat((limit-e-.012f)/.05f)*sat((D-.030f)/.06f)*sat(.74f+.68f*grit(x*2.3f+o1,(y+.7f*h)*2.3f+o2)+.16f*grit(x*8.f+o2,(y+h)*8.f))*(1-(mirror?1.f:.62f)*aside)*(arms&&screen?1-q.w[3]/255.f:1.f)*(1-.85f*sat(8*loss[0]-.4f)*sat(q.w[0]/160.f));      // no curtain down the pillar beside a wiped screen; the wind of the drive takes what hangs out over the roof first: a thin lip stays
  // Thick snow that ends on a panel stands there as a wall too, only it does not hang.
  {const float st=std::max(sat(sharp*2.2f),.85f*sat((D-.09f)/.07f))*sat((D-.045f)/.045f)*(1-cut)*(1-sat(warm*1.6f))*(mirror?1-aside:1.f)*(f0<R+.04f?1.f:0.f);stand[i]=st*(1-over);over=std::max(over,st);}
  // A standing skirt is opaque all the way down and its foot is buried
  // in the panel. Run the arch down to the ice instead, including on rear panes.
  const float wet=(edges&1)?ease(q.w[3]/100.f):0.f;
  if(trim&&bare[i])over=stand[i]=0;
  if(wet>0){over*=1-wet;stand[i]*=1-wet;}
  hang[i]=over;deep[i]=D;const float u=sat(f0/R+(.32f+.42f*sharp)*over);
  // Untouched powder is smooth; old snow has settled into lumps, and a broken edge is rough for a hand's width.
  const float round=sqrtf(std::max(0.f,1-(1-u)*(1-u))),arch=round+(ease(u)-round)*.8f*thin,hump=(.55f*grit(x*8.6f+o2,(y+.6f*h)*8.6f+o1)+.45f*grit(x*13.7f+o1,(y+.6f*h)*13.7f+o2))*(.62f+.60f*grit(x*1.5f+o2,y*1.5f)),even=ease((D-.018f)/.030f)*(1-.6f*torn),full=std::max(.4f*D,D+(c.top-h-D)*ease((D-.02f)/.05f)*(1-.6f*aside));
  const float bank=full*arch*(1+.55f*ridge+plain*((.045f*crust+.12f*torn)*lump+(.022f*crust+.045f*torn)*crumb))+(.0004f+.0014f*std::max(torn,crust))*(crumb+lump)*u+.0062f*hump*even*u;
  // A near-vertical lip hides its own contact when viewed up a sloping pane.
  // Limit the first rise in plan space. Keep the full bank and any hanging wall.
  const float thick=(edges&4)&&q.w[3]>40&&over==0
   ?bank-ease((q.w[3]-40)/100.f)*std::max(0.f,bank-.62f*std::max(0.f,f0)):bank;
  const float z=h+thick+.0068f*q.w[3]/255.f*(1-ease(thick/.022f));      // above the ice on the glass
  lean[i]=q.w[0]/255.f;bulk[i]=q.d/170.f;dust[i]=(1-cut)*c.dust*sat((e+.002f)/.022f)*(1-ease(f0/.024f));
  phi[i]=f0;dropBy[i]=full-thick;      // how far the lip hangs below the top of the blanket here
  // The last centimetre lets the light through and is wet; a hollow is darker.
  float tone=.905f+.052f*hump*even-.130f*std::max(0.f,c.ao)-.03f*std::min(0.f,c.ao)-.022f*torn+.014f*torn*crumb-.055f*(1-ease(f0/.022f))*(1-over)*(1-thin);
  // Dirt does not colour a blanket evenly: melting leaves it in the hollows and carries it to the lower edge. Where the crust broke out, it is white.
  const float chip=dirt<.12f?0.f:ease((grit(x*1.9f+o1+7,y*1.9f+o2)+.42f*grit(x*6.1f+o2,y*6.1f+o1)-.50f)/.10f)*ease((f0-.03f)/.05f),
   soil=dirt*sat(.13f+.90f*(1-ease(f0/(.10f+.10f*sat(.5f+grit(x*2.9f+o1,y*2.9f+o2)))))+.55f*std::max(0.f,c.ao)+.20f*sat(-y*.6f)+.42f*grit(x*2.3f+o2,y*2.3f+o1)+.22f*grit(x*7.9f+o1,y*7.9f+o2))*(1-.25f*q.w[0]/255.f)*(1-.93f*chip);
  if(chip>0){tone+=.035f*chip;}
  verts[i]={{x,y,z-std::min(.009f,.4f*thick)*chip},{0,0,0},col(tone,sat(crust+.30f*torn)*(1-.7f*chip),soil,.503f+.497f*std::max(sat(f0/(.05f+.05f*wet)),sat(over*8))),x,along(y)};
 }
 auto edge=[&](UINT i,UINT j)->UINT{
  UINT a=std::min(i,j),b=std::max(i,j),key=(a<<16)|b;auto it=cut.find(key);if(it!=cut.end())return it->second;
  float t=phi[i]/(phi[i]-phi[j]);const V &p=s.v[i],&q=s.v[j];
  auto mix=[&](short l,short r){return(l+(r-l)*t)*.00025f;};
  P at={mix(p.x,q.x),mix(p.y,q.y),mix(p.h,q.h)};
  if(seat)shift.push_back(shift[i]+(shift[j]-shift[i])*t);
  const float ov=hang[i]+(hang[j]-hang[i])*t,dp=deep[i]+(deep[j]-deep[i])*t,kn=keen[i]+(keen[j]-keen[i])*t,rise=lift(dp,ov,kn),flat=1-ease((dp-.012f)/.026f),pane=(p.w[3]+(q.w[3]-p.w[3])*t)/255.f,light=.835f+.050f*sat(ov*6)+.055f*flat*(1-sat(ov*6));
  // On glass .497 per 100 mm reaches the BODY alpha floor (.05) in 10 mm.
  // A thick edge is sunk into the paint; a thin one ends on it, and on glass above the ice, or it shows as a dark line and as saw teeth.
  at.z+=rise-.005f*(1-flat)*(1-pane)+.0010f*flat+.0068f*pane*(1-ease(rise/.022f));
  UINT id=UINT(verts.size());verts.push_back({at,{0,0,0},col(light,sat(crust+.2f),dirt*(.75f+.25f*sat(.5f+grit(at.x*6.f+o1,at.y*6.f+o2))),.503f+.497f*sat(ov*8)),at.x,along(at.y)});bulk.push_back(bulk[i]+(bulk[j]-bulk[i])*t);keen.push_back(kn);cliff.push_back(cliff[i]+(cliff[j]-cliff[i])*t);stand.push_back(stand[i]+(stand[j]-stand[i])*t);lean.push_back(lean[i]+(lean[j]-lean[i])*t);
  dropBy.push_back(dropBy[i]+(dropBy[j]-dropBy[i])*t);hang.push_back(ov);deep.push_back(dp);out.push_back({0,0,0});return cut[key]=id;
 };
 // Dust lies on the paint itself, up to the foot of the solid snow.
 auto soft=[&](UINT i)->UINT{if(asDust[i]!=~0u)return asDust[i];const V& q=s.v[i];const float x=q.x*.00025f,y=q.y*.00025f;asDust[i]=UINT(verts.size());const bool broom=!stands.empty();const float ga=broom?along(y):x*toX+along(y)*toY,gb=broom?around(x,y):along(y)*toX-x*toY;      // laid along the wind, or round the man with the broom
  if(seat)shift.push_back(shift[i]);
  verts.push_back({{x,y,q.h*.00025f+.0012f+.002f*dust[i]+.0055f*q.w[3]/255.f},{0,0,0},col(.885f,crust,dirt*.7f,(127.f/255)*sat(dust[i])),ga,gb});dropBy.push_back(0);hang.push_back(0);deep.push_back(0);lean.push_back(0);bulk.push_back(0);keen.push_back(0);cliff.push_back(0);stand.push_back(0);out.push_back({0,0,0});return asDust[i];};
 for(size_t t=0;t<s.t.size();t+=3){
  UINT v[3]={s.t[t],s.t[t+1],s.t[t+2]},poly[4];int c=0;
  for(int a=0;a<3;a++){
   UINT i=v[a],j=v[(a+1)%3];
   if(phi[i]>0)poly[c++]=i;
   if((phi[i]>0)!=(phi[j]>0)&&c<4)poly[c++]=edge(i,j);
  }
  // Never remove a visible dust triangle when its last corner crosses
  // the deposit contour. Depth hides the film under the solid blanket.
  if((!trim||!(bare[v[0]]|bare[v[1]]|bare[v[2]]))&&std::max(dust[v[0]],std::max(dust[v[1]],dust[v[2]]))>0)for(UINT q:v)film.push_back(soft(q));
  for(int a=1;a+1<c;a++){faces.push_back(poly[0]);faces.push_back(poly[a]);faces.push_back(poly[a+1]);}
  UINT ends[2];int e2=0;for(int a=0;a<c&&e2<2;a++)if(poly[a]>=n)ends[e2++]=poly[a];
  if(e2==2&&ends[0]!=ends[1])shore.push_back({ends[0],ends[1]});
  if(e2==2&&ends[0]!=ends[1]&&hang[ends[0]]+hang[ends[1]]>.10f){
   const V &A=s.v[v[0]],&B=s.v[v[1]],&C=s.v[v[2]];const float x1=float(B.x-A.x),y1=float(B.y-A.y),x2=float(C.x-A.x),y2=float(C.y-A.y),f1=phi[v[1]]-phi[v[0]],f2=phi[v[2]]-phi[v[0]],det=x1*y2-x2*y1;
   if(fabsf(det)>1){P g={-(f1*y2-f2*y1)/det,-(f2*x1-f1*x2)/det,0};g=(g+P{0,0,0}).unit();rim.push_back({ends[0],ends[1]});out[ends[0]]=out[ends[0]]+g;out[ends[1]]=out[ends[1]]+g;}
  }
 }
 // The edge runs in curves, not from cell to cell.
 {static std::vector<P> at;static std::vector<unsigned char> links;at.resize(verts.size());links.assign(verts.size(),0);for(auto& e:shore){links[e.a]++;links[e.b]++;}
  for(int pass=0;pass<4;pass++){for(auto& e:shore)at[e.a]=at[e.b]=P{0,0,0};for(auto& e:shore){at[e.a]=at[e.a]+verts[e.b].p;at[e.b]=at[e.b]+verts[e.a].p;}for(auto& e:shore)for(UINT q:{e.a,e.b})if(links[q]==2){verts[q].p=verts[q].p*.40f+at[q]*.30f;links[q]=6;}for(auto& e:shore)for(UINT q:{e.a,e.b})if(links[q]==6)links[q]=2;}}
 // Prints of a bird or a cat: small dents laid on the blanket, dark in the middle, as light as the snow at their rim.
 if(!prints.empty()&&n>4000&&s.plan.cell<.07f){static std::vector<UINT> about;
  for(auto& q:prints){const Cell c=look(s.plan,q.x,q.y);if(c.f<.05f||c.T<.022f)continue;about.clear();for(size_t t=0;t<faces.size();t+=3){const P &a=verts[faces[t]].p,&b=verts[faces[t+1]].p,&d=verts[faces[t+2]].p;if(std::max(a.x,std::max(b.x,d.x))>q.x-.045f&&std::min(a.x,std::min(b.x,d.x))<q.x+.045f&&std::max(a.y,std::max(b.y,d.y))>q.y-.045f&&std::min(a.y,std::min(b.y,d.y))<q.y+.045f)about.push_back(UINT(t));}
   const float ca=cosf(q.at),sa=sinf(q.at);
   auto dot=[&](float u,float v,float tone)->UINT{const float x=q.x+u*ca-v*sa,y=q.y+u*sa+v*ca;float z=-9,au=0,av=0;P delta={};for(UINT t:about){const Out &a=verts[faces[t]],&b=verts[faces[t+1]],&d=verts[faces[t+2]];const float x1=b.p.x-a.p.x,y1=b.p.y-a.p.y,x2=d.p.x-a.p.x,y2=d.p.y-a.p.y,det=x1*y2-x2*y1;if(fabsf(det)<1e-9f)continue;const float px=x-a.p.x,py=y-a.p.y,f1=(px*y2-x2*py)/det,f2=(x1*py-px*y1)/det;if(f1<-.001f||f2<-.001f||f1+f2>1.002f)continue;const float h=a.p.z+(b.p.z-a.p.z)*f1+(d.p.z-a.p.z)*f2;if(h>z){if(seat)delta=shift[faces[t]]*(1-f1-f2)+shift[faces[t+1]]*f1+shift[faces[t+2]]*f2;z=h;au=a.u+(b.u-a.u)*f1+(d.u-a.u)*f2;av=a.v+(b.v-a.v)*f1+(d.v-a.v)*f2;}}
    if(z<-8)return ~0u;if(seat)shift.push_back(delta);verts.push_back({{x,y,z+.0014f},{0,0,0},col(tone,crust,0,1),au,av});dropBy.push_back(0);hang.push_back(0);deep.push_back(0);lean.push_back(0);bulk.push_back(0);keen.push_back(0);cliff.push_back(0);stand.push_back(0);out.push_back({0,0,0});return UINT(verts.size()-1);};
   const size_t own=faces.size();auto dent=[&](float u,float v,float at,float L,float W,int sides,float deep2){const UINT m=dot(u,v,deep2);UINT rim2[8];bool ok=m!=~0u;for(int k=0;k<sides;k++){const float w=k*6.2832f/sides,a=L*cosf(w),b=W*sinf(w);rim2[k]=dot(u+a*cosf(at)-b*sinf(at),v+a*sinf(at)+b*cosf(at),.84f);ok&=rim2[k]!=~0u;}if(ok)for(int k=0;k<sides;k++){faces.push_back(m);faces.push_back(rim2[k]);faces.push_back(rim2[(k+1)%sides]);}};
   if(q.cat){dent(0,0,0,.015f,.018f,6,.52f);for(int k=0;k<4;k++){const float w=(k-1.5f)*.50f;dent(.0225f*cosf(w),.0245f*sinf(w),w*.5f,.0072f,.0058f,4,.56f);}}
   else for(int k=0;k<4;k++){const float w=k==3?3.14f:(k-1)*.62f,l=k==1?.021f:k==3?.013f:.018f;dent(l*cosf(w),l*sinf(w),w,l,.0042f,4,.50f);}
   (void)own;}}
 dustAt=faces.size();faces.insert(faces.end(),film.begin(),film.end());dustEnd=faces.size();const size_t flat=faces.size();struct Bow{UINT first;P second;float sharp;};static std::vector<Bow> drawn;drawn.clear();static std::vector<UINT> owner;owner.clear();      // the curtain is a known curve: its light comes from the curve, not from its uneven columns
 if(!rim.empty()){
  static std::vector<P> soft;for(int pass=0;pass<7;pass++){soft=out;for(auto& e:rim){soft[e.a]=soft[e.a]+out[e.b]*.5f;soft[e.b]=soft[e.b]+out[e.a]*.5f;}for(auto& e:rim)for(UINT q:{e.a,e.b})out[q]=(soft[q]+P{0,0,1e-9f}).unit();}
  // How far it hangs: long soft waves with a deep sag here and there, evened out along the edge so that nothing runs down like a drip.
  const float drape=.25f+1.5f*Frost::hash(past.seed*31+7);static std::vector<float> fallBy,even;static std::vector<UINT> links;fallBy.assign(verts.size(),0);links.assign(verts.size(),0);
  for(auto& e:rim)for(UINT q:{e.a,e.b}){const P& t=verts[q].p;const float at=t.y+t.z,sag=grit(t.x*1.5f+o2,at*1.5f+o1),lobe=sat(.42f+.95f*grit(t.x*1.1f+o1,at*1.35f+o2)+.40f*grit(t.x*3.7f,at*3.9f+o1)),side=1+past.drift*1.1f*(out[q].x*toX+out[q].y*toY);
   fallBy[q]=std::min((.16f+.14f*lean[q])*(1-.50f*std::max(0.f,out[q].y)*(1-lean[q])),hang[q]*deep[q]*(.20f+.35f*sat(sag*1.35f-.12f)+drape*lobe*lobe*ease((deep[q]-.05f)/.09f)*std::max(0.f,side)));}
  for(auto& e:rim){links[e.a]++;links[e.b]++;}
  {static std::vector<float> e2;static std::vector<P> at;for(int pass=0;pass<5;pass++){even.assign(verts.size(),0);e2.assign(verts.size(),0);if(pass<3){at.assign(verts.size(),P{0,0,0});for(auto& e:rim){at[e.a]=at[e.a]+verts[e.b].p;at[e.b]=at[e.b]+verts[e.a].p;}for(size_t q=n;q<verts.size();q++)if(links[q]==2)verts[q].p=verts[q].p*.45f+at[q]*.275f;}for(auto& e:rim){even[e.a]+=deep[e.b];even[e.b]+=deep[e.a];e2[e.a]+=hang[e.b];e2[e.b]+=hang[e.a];}for(size_t q=n;q<verts.size();q++)if(links[q]&&links[q]<3){auto up=[&]{return lift(deep[q],hang[q],keen[q]);};const float was=up();deep[q]=.4f*deep[q]+.6f*even[q]/links[q];hang[q]=.4f*hang[q]+.6f*e2[q]/links[q];verts[q].p.z+=up()-was;}}}
  for(int pass=0;pass<9;pass++){even.assign(verts.size(),0);for(auto& e:rim){even[e.a]+=fallBy[e.b];even[e.b]+=fallBy[e.a];}for(size_t q=n;q<verts.size();q++)if(links[q])fallBy[q]=.4f*fallBy[q]+.6f*even[q]/links[q];}
  for(int pass=0;pass<4;pass++){even.assign(verts.size(),0);for(auto& e:rim){even[e.a]=std::max(even[e.a],bulk[e.b]);even[e.b]=std::max(even[e.b],bulk[e.a]);}for(auto& e:rim)for(UINT q:{e.a,e.b})bulk[q]=std::max(bulk[q],.5f*bulk[q]+.5f*even[q]);}      // the widest place counts for its neighbours too
  for(size_t q=n;q<verts.size();q++)if(links[q]){fallBy[q]*=1-.65f*sat((bulk[q]-.55f)/.8f);
   const float rest=sat((bulk[q]-.18f)/.35f)*(1-.8f*cliff[q]),most=deep[q]*(.30f+.45f*rest+.16f*(1-cliff[q]))+.004f;fallBy[q]=most*(1-expf(-fallBy[q]/std::max(.004f,most)))*(1-sat(stand[q]*1.4f));}
  // Some of what hung there has come down: a few places, the thickest first by chance.
  for(size_t g=0;g<rim.size();g++){const UINT q=rim[g].a;if(deep[q]<.05f||hang[q]<.5f||stand[q]>.4f||keen[q]*cliff[q]<.35f)continue;const float chance=Frost::hash(past.seed*131u+UINT(g)*7919u);if(chance>.05f+.10f*past.age)continue;
   if(to.breaks<5)to.broke[to.breaks++]={seat?verts[q].p+shift[q]:verts[q].p,out[q],deep[q]};}
  // Rows down the wall: a low edge needs few, a high one enough for its layers.
  static std::vector<UINT> row;row.assign(verts.size(),0);auto rows=[&](UINT q)->int{const float D=deep[q];return n>4000?(D<.05f?3:D<.10f?4:D<.17f?5:7):(D<.07f?3:4);};
  // Every snowfall is a layer of its own and breaks off at its own depth, so the wall steps and overhangs along level lines. Chunks as big as a fist
  // or a loaf have dropped out at one height only: nothing runs from the top to the bottom. Metres outwards; up = height over the metal.
  auto broke=[&](float x,float y,float up,float D,float down)->float{
   const float thick=.034f+.022f*Frost::hash(past.seed*7+3),L=(up+.013f*grit(x*2.3f+o1,y*2.3f+o2)+.006f*grit(x*7+o2,y*7))/thick+40,M=(up+.03f*grit(x*1.7f+o2,y*1.7f))/.085f+40;const int i=int(L),j=int(M);
   auto layer=[&](int k){return .50f*grit(x*4.9f+k*17.3f+o1,y*4.9f+k*9.7f)+.42f*grit(x*12.f+k*7.9f,y*12.f+k*23.1f+o2)+.42f*(Frost::hash(past.seed*31u+UINT(k)*7919u)*2-1);};
   auto chunk=[&](int k){return ease((grit(x*4.1f+k*31.7f+o2,y*4.1f+k*13.1f)+.35f*grit(x*11.f+k*5.3f,y*11.f+k*3.7f+o1)-.02f)/.52f);};
   const float a=layer(i),b=layer(i+1),e=chunk(j),g=chunk(j+1),l=a+(b-a)*ease((L-i-.62f)/.38f),h=e+(g-e)*ease(M-j);
   return (std::min(.046f,.006f+.18f*D)*l-std::min(.055f,.26f*D)*h)*ease(down*7)+.0050f*grit(x*31+up*170,y*31-up*230);};
  auto skirt=[&](UINT q)->UINT{
   if(row[q])return row[q];
   const Out top=verts[q];const P o=out[q];const float ov=hang[q],D=deep[q],sharp=keen[q],rise=lift(D,ov,sharp),jag=std::max(ease((sharp-.12f)/.5f),std::min(.75f,.75f*stand[q])),fine=.6f*grit(top.p.x*7+3,(top.p.y+top.p.z)*7)+.4f*grit(top.p.x*16+3,(top.p.y+top.p.z)*16);
   const float fall=fallBy[q]*(1+.17f*fine)+.004f,wide=std::min(ov*D*.22f+.10f*fallBy[q],.045f)*(1+.04f*fine)+.002f,away=std::max(.22f*lean[q]*o.x*o.x+.10f,std::min(1.6f,bulk[q]*1.06f+.05f))*(1-sat(stand[q]*1.4f));const UINT at=UINT(verts.size());float run=0,px=0,pz=rise,ax=0,az=0;const int K=rows(q);
   // Where the panel goes on below, the snow rests on it: a foot that ended in the air let the rays under the blanket, black teeth all along its edge (Challenger, Snow1324).
   auto paintAt=[&](float x,float y,float& h)->bool{const Plan& g=s.plan;const float u=(x-g.x0)/g.cell,v=(y-g.y0)/g.cell;const int i=int(floorf(u)),j=int(floorf(v));if(i<0||j<0||i+1>=g.nx||j+1>=g.ny)return false;float sum=0,w=0;for(int k=0;k<4;k++){const auto& c=g.at[size_t((j+(k>>1))*g.nx+i+(k&1))];if(!c.on)continue;const float m=((k&1)?u-i:1-u+i)*((k>>1)?v-j:1-v+j);sum+=c.h*m;w+=m;}if(w<.35f)return false;h=sum/w;return true;};
   for(int k=1;k<=K;k++){
    // Straight down it is a round lip. Where the body goes on outwards below, it is one bow from the blanket to its foot: never inside the metal, no fold.
    const float a=.80f+(3.14159f-.80f)*k/K,z0=rise-(rise+fall)*(.6967f-cosf(a))/1.6967f,x0=(a<1.5708f?(sinf(a)-.7174f)/.2826f*wide:sinf(a)*wide)+away*std::max(0.f,-z0),
     t=float(k)/K,foot=away*fall+.004f,x1=2*t*(1-t)*(foot*.86f+wide*.9f)+t*t*foot,z1=(1-t)*(1-t)*rise+2*t*(1-t)*(rise*.80f)-t*t*fall,bow=ease((away-.16f)/.26f),xr=x0+(x1-x0)*bow,zr=z0+(z1-z0)*bow,
     // Broken: a steep rough face down to a ragged foot, the last row back in under it.
     tear=fall*(.62f+.55f*grit(top.p.x*15+o1,(top.p.y+top.p.z)*15)),step=k==K?0:.30f/K*grit(top.p.x*13+k*11.f,(top.p.y+top.p.z)*13+k*5.f),down=k==K?1.f:std::min(1.f,(k+step)/(K-1.f)),face=broke(top.p.x,top.p.y+top.p.z,(1-down)*(rise+tear),D,k==K?1.f:down),
     xs=(k<K?.007f+.30f*wide*sinf(down*3.0f)+face:std::min(0.f,face)-.006f-.25f*wide)+away*std::max(0.f,down*(rise+tear)-rise),zs=rise-(rise+tear)*down+(k==K?.006f:0.f),
     sx=xr+(xs-xr)*jag,sz0=zr+(zs-zr)*jag;float sz=sz0;
    if(k+1>=K){float h;if(paintAt(top.p.x+o.x*sx,top.p.y+o.y*sx,h)){const float gap=top.p.z-rise+sz-h;if(gap<.13f&&gap>-.02f)sz-=k==K?gap+.006f:std::max(0.f,gap-.010f);}}
    run+=sqrtf((sx-px)*(sx-px)+(sz-pz)*(sz-pz));ax=sx-px;az=sz-pz;px=sx;pz=sz;if(k>1){auto& w=drawn.back().second;w=w+P{-o.x*az,-o.y*az,ax};}if(k==1)drawn.push_back({q,P{-o.x*az*(1-.6f*sharp),-o.y*az*(1-.6f*sharp),ax+(.5f+1.2f*sharp)*fabsf(az)},.35f*sharp});drawn.push_back({UINT(verts.size()),P{-o.x*az,-o.y*az,ax},.96f*jag});      // starts at the slope the blanket has there: no crease
    float tone=.888f-.04f*k/K-.16f*ease((t-.62f)/.38f)*(1-.6f*bow)-1.6f*jag*sat(-face);      // the underside sees only the ground
    const float under=past.since>.012f&&D>.035f?ease((1-past.since/D-(sz+D-rise)/D)*7+.5f):0,line=past.since>.012f&&D>.035f?sat(1-fabsf(1-past.since/D-(sz+D-rise)/D)*9):0;
    tone-=.085f*under+.11f*line;
    if(seat)shift.push_back(shift[q]);
    verts.push_back({{top.p.x+o.x*sx,top.p.y+o.y*sx,top.p.z-rise+sz},{0,0,0},col(tone,sat(std::max(crust+(past.age-crust)*under+.15f,.80f*jag)),dirt*.80f+(past.dirt-dirt)*.55f*under,1),top.u+o.x*run,top.v+o.y*run});
    dropBy.push_back(0);}
   return row[q]=at;};
  const size_t firstWall=verts.size();
  for(size_t g=0,m=rim.size();g<m;g++){
   const UINT a=rim[g].a,b=rim[g].b,ra=skirt(a),rb=skirt(b);const int ka=rows(a),kb=rows(b);
   for(int k=0,K=std::max(ka,kb);k<K;k++){const UINT a0=k?ra+std::min(k,ka)-1:a,b0=k?rb+std::min(k,kb)-1:b,a1=ra+std::min(k,ka-1),b1=rb+std::min(k,kb-1);if(b0!=b1)for(UINT q:{a0,b0,b1})faces.push_back(q);if(a0!=a1)for(UINT q:{a0,b1,a1})faces.push_back(q);}
   while(owner.size()<(faces.size()-flat)/3)owner.push_back(UINT(g));
  }
  if(edges&2){
   // Smooth along each layer. Match rows from the foot so that a change
   // in column count never averages a buried foot with an exposed face.
   static std::vector<P> delta;
   delta.assign(verts.size()-firstWall,P{});
   for(const auto& e:rim){
    const int a=rows(e.a),b=rows(e.b);
    for(int k=0;k<std::min(a,b);++k){
     const UINT i=row[e.a]+a-1-k,j=row[e.b]+b-1-k;
     const P move=(verts[j].p-verts[i].p)*(k?.23f:.12f);
     delta[i-firstWall]=delta[i-firstWall]+move;
     delta[j-firstWall]=delta[j-firstWall]-move;
    }
   }
   for(size_t i=firstWall;i<verts.size();++i){
    const P m=delta[i-firstWall];
    verts[i].p=verts[i].p+m*std::min(1.f,.006f/std::max(.0001f,m.len()));
   }
  }
 }
 if(seat)for(size_t i=0;i<verts.size();i++)verts[i].p=verts[i].p+shift[i];
 for(size_t t=0;t<faces.size();t+=3){
  Out &a=verts[faces[t]],&b=verts[faces[t+1]],&c=verts[faces[t+2]];
  P w=(b.p-a.p).cross(c.p-a.p);
  bool turn=w.z<0;if(t>=flat){const auto& e=rim[owner[(t-flat)/3]];const P o=out[e.a];const float mid=verts[e.a].p.z-deep[e.a]*hang[e.a]*.6f,up=(a.p.z+b.p.z+c.p.z)/3-mid;turn=w.x*o.x+w.y*o.y+w.z*(up>0?1.f:-1.f)*.7f<0;}
  if(turn){w=w*-1.f;std::swap(faces[t+1],faces[t+2]);}
  a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;
 }
 for(auto& w:drawn){P& m=verts[w.first].n;const float len=m.len();m=((w.second+P{0,0,1e-9f}).unit()*(1-w.sharp)+(m+P{0,0,1e-12f}).unit()*w.sharp)*len;}
 // The outermost ring of the mesh is cut at any distance from the last whole corner: even its light out, or the roll of the edge looks combed.
 {static std::vector<unsigned char> band;band.assign(verts.size(),0);for(size_t i=0;i<verts.size();i++)band[i]=i<n&&phi[i]<.10f;
  // The phi buffer ends at n. Cut vertices come after it, interleaved
  // with dust. Only mark the solid contour and the connected wall.
  if(edges&2){
   for(const auto& e:shore)band[e.a]=band[e.b]=1;
   for(size_t t=flat;t<faces.size();++t)band[faces[t]]=1;
  }
  static std::vector<UINT> ring;ring.clear();
  for(size_t t=0;t<faces.size();t+=3)if((t<dustAt||t>=dustEnd)&&(band[faces[t]]||band[faces[t+1]]||band[faces[t+2]]))ring.push_back(UINT(t));
  for(auto& v:verts)v.n=(v.n+P{0,0,1e-9f}).unit();static std::vector<P> soft2;soft2.resize(verts.size());
  for(int pass=0;pass<3;pass++){for(UINT t:ring)for(int k=0;k<3;k++)soft2[faces[t+k]]=verts[faces[t+k]].n*.6f;for(UINT t:ring){const P m=verts[faces[t]].n+verts[faces[t+1]].n+verts[faces[t+2]].n;for(int k=0;k<3;k++)soft2[faces[t+k]]=soft2[faces[t+k]]+m*.34f;}for(UINT t:ring)for(int k=0;k<3;k++){const UINT q=faces[t+k];if(band[q]){const float k=q<n?.75f*keen[q]:0.f;verts[q].n=(soft2[q]*(1-k)+verts[q].n*k+P{0,0,1e-9f}).unit();}}}}
 // Drop vertices no face uses, so a nearly bare car costs almost nothing.
 static std::vector<UINT> remap;remap.assign(verts.size(),~0u);UINT used=0;
 for(UINT& i:faces){if(remap[i]==~0u)remap[i]=used++;}
 static std::vector<Out> packed;packed.resize(used);
 for(size_t i=0;i<verts.size();i++)if(remap[i]!=~0u){packed[remap[i]]=verts[i];auto& o=packed[remap[i]];o.n=(o.n+P{0,0,1e-9f}).unit();}
 for(UINT& i:faces)i=remap[i];
 if(dustEnd>dustAt)std::rotate(faces.begin()+dustAt,faces.begin()+dustEnd,faces.end());to.solid=UINT(faces.size()-(dustEnd-dustAt));
 // A flat projection stretches into streaks down the lip: carry the grain on over the edge, outward by as much as it drops.
 for(size_t i=0;i<dropBy.size();i++)if(remap[i]!=~0u){auto& o=packed[remap[i]];float h=sqrtf(o.n.x*o.n.x+o.n.y*o.n.y);if(h>.05f&&dropBy[i]>0){o.u+=o.n.x/h*dropBy[i]*ease(h*1.6f);o.v+=o.n.y/h*dropBy[i]*ease(h*1.6f);}}
 verts.swap(packed);
}
static remixapi_MaterialHandle snow=nullptr,powder=nullptr,rim=nullptr;      // old crust, fresh powder, the loose grain round the edge of either
// rays: see bakeGrain.py. Grain in colour and relief, no form between one and twenty centimetres: light evens that out inside real snow, and the
// bridge from 32 to 64 bit passes no scattering on. loose: cut out grain by grain where cover x grain height stays under one tenth.
static remixapi_MaterialHandle rxMake(bool old,bool loose,float deep,uint64_t hash){
 static wchar_t name[3][4][MAX_PATH*2];static int made=0;if(made>2)return nullptr;auto& w=name[made++];const std::wstring kind=old?L"VIWinter\\crust_":L"VIWinter\\powder_";
 // File textures, not the game-texture extension: that one rebuilds the material and drops roughness and normals.
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;
 op.roughnessTexture=SnowStuff::file(w[0],(kind+L"r.dds").c_str());op.metallicTexture=op.heightTexture=L"";op.albedoConstant={.995f,.998f,1.f};op.opacityConstant=1;op.roughnessConstant=.90f;
 if(!loose)SnowStuff::apply(op,SnowStuff::file(w[1],(kind+L"h.dds").c_str()),deep);
 op.useDrawCallAlphaState=loose;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=hash;
 mi.albedoTexture=SnowStuff::file(w[2],(kind+L"a.dds").c_str());mi.tangentTexture=mi.emissiveTexture=L"";mi.normalTexture=SnowStuff::file(w[3],(kind+L"n.dds").c_str());mi.emissiveColorConstant={0,0,0};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 remixapi_MaterialHandle h=nullptr;auto e=g_rx->CreateMaterial(&mi,&h);Log("car snow material %d",int(e));return e==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
static bool rxMaterial(){
 static bool tried=false;if(!tried){tried=true;snow=rxMake(true,false,.0050f,0x4956365743415255ull);powder=rxMake(false,false,.0030f,0x4956365743415256ull);if(!powder)powder=snow;rim=rxMake(false,true,0,0x4956365743415257ull);}
 return snow!=nullptr;
}
// RTX knows one colour per corner: what Coat's pixel shader makes of light, crust and dirt is worked out here.
static void paint(const Shape& s,std::vector<remixapi_HardcodedVertex>& vv,std::vector<UINT>& vf,std::vector<remixapi_HardcodedVertex>& fv,std::vector<UINT>& ff,std::vector<remixapi_HardcodedVertex>& gv,std::vector<UINT>& gf,bool film){
 gv.clear();gf.clear();vv.clear();vf.clear();fv.clear();ff.clear();static std::vector<remixapi_HardcodedVertex> one;one.assign(s.verts.size(),remixapi_HardcodedVertex{});
 auto put=[](remixapi_HardcodedVertex& o,const Out& v){memcpy(o.position,&v.p,12);memcpy(o.normal,&v.n,12);o.texcoord[0]=v.u;o.texcoord[1]=v.v;};
 // Light comes out of snow a few centimetres from where it went in: every corner takes most of its light from its neighbours, walls some of the sky's.
 // A crust or a broken face keeps more of its own, or it turns to dough.
 static std::vector<P> about,was;about.resize(s.verts.size());was.resize(s.verts.size());for(size_t i=0;i<s.verts.size();i++)was[i]=s.verts[i].n;
 for(int pass=0;pass<2;pass++){for(auto& q:about)q=P{0,0,0};
  for(size_t t=0;t<s.solid;t+=3){const UINT a=s.faces[t],b=s.faces[t+1],c=s.faces[t+2];const P m=was[a]+was[b]+was[c];about[a]=about[a]+m;about[b]=about[b]+m;about[c]=about[c]+m;}
  for(size_t i=0;i<was.size();i++){const float l=about[i].len();if(l>1e-5f){const float own=.30f+.42f*((s.verts[i].c>>8)&255)/255.f;was[i]=(was[i]*own+about[i]*((1-own)/l)).unit();}}}
 for(size_t i=0;i<s.verts.size();i++){const Out& v=s.verts[i];auto& o=one[i];put(o,v);const P in=(was[i]+P{0,0,.16f*(1-fabsf(was[i].z))}).unit();memcpy(o.normal,&in,12);
  const float tone=((v.c>>16)&255)/255.f,dirt=(v.c&255)/255.f,a=(v.c>>24)/255.f,k=sat(((.5f-.40f*grit(v.p.x*13.f,(v.p.y+v.p.z)*13.f)-.36f*grit(v.p.x*37.f,(v.p.y+v.p.z)*37.f))-(1.06f-1.02f*dirt))*1.1f)*.72f+.26f*ease((dirt-.12f)/.78f),rim=a<.5f?0.f:(1-sat((a-.503f)*3.4f))*.45f*(1-dirt);
  o.color=col(tone*(1-.50f*k)*(1-.12f*rim),tone*(1-.525f*k)*(1-.06f*rim),std::min(1.f,tone*1.012f)*(1-.560f*k),1);}
 // Where two pieces of a body meet, and along the brink of every wall, the steps of the grid stand out. The soft FusionFix light hides them, a ray casts
 // their shadow: such a corner goes halfway to the middle of its neighbours, so the brink slumps; never the foot of a wall.
 {static std::vector<unsigned char> stands;static std::vector<float> count;stands.assign(s.verts.size(),0);bool any=false;
  for(size_t t=0;t+2<s.solid;t+=3){const UINT *q=&s.faces[t];const P g=(s.verts[q[1]].p-s.verts[q[0]].p).cross(s.verts[q[2]].p-s.verts[q[0]].p),m=was[q[0]]+was[q[1]]+was[q[2]];const float l=g.len()*m.len();
   if(l>1e-9f&&fabsf(g.dot(m))<.80f*l)for(int k=0;k<3;k++)if((s.verts[q[k]].c>>24)>142){stands[q[k]]=1;any=true;}}
  if(any){count.assign(s.verts.size(),0);for(auto& q:about)q=P{0,0,0};
   for(size_t t=0;t+2<s.solid;t+=3){const UINT *q=&s.faces[t];if(!stands[q[0]]&&!stands[q[1]]&&!stands[q[2]])continue;const P m=s.verts[q[0]].p+s.verts[q[1]].p+s.verts[q[2]].p;for(int k=0;k<3;k++){about[q[k]]=about[q[k]]+(m-s.verts[q[k]].p)*.5f;count[q[k]]++;}}
   for(size_t i=0;i<stands.size();i++)if(stands[i]&&count[i]>2){const P p=s.verts[i].p*.5f+about[i]*(.5f/count[i]);memcpy(one[i].position,&p,12);}}}
 // The grain is laid on from above, from the front or from the side, whichever a triangle faces: half a metre a tile, too fine for a seam to show, and
 // nothing is drawn out or squeezed where the blanket turns down. All triangles turn the way their light does, or single dark ones stand in a wall.
 static std::vector<UINT> laid[3];for(auto& l:laid)l.assign(s.verts.size(),~0u);
 for(size_t t=0;t+2<s.solid;t+=3){UINT q[3]={s.faces[t],s.faces[t+1],s.faces[t+2]};const P &a=s.verts[q[0]].p,g=(s.verts[q[1]].p-a).cross(s.verts[q[2]].p-a);const float big=g.len();if(big<2e-8f)continue;
  if(g.dot(was[q[0]]+was[q[1]]+was[q[2]])<0)std::swap(q[1],q[2]);
  const float x=fabsf(g.x),y=fabsf(g.y),z=fabsf(g.z);const int side=z*1.15f>=std::max(x,y)?0:y>=x?1:2;
  for(UINT i:q){UINT& to=laid[side][i];if(to==~0u){to=UINT(vv.size());auto o=one[i];const P& p=s.verts[i].p;o.texcoord[0]=(side==2?p.y+.13f:p.x)*2;o.texcoord[1]=(side==0?p.y:p.z+.21f)*2;vv.push_back(o);}vf.push_back(to);}}
 if(film&&s.faces.size()>s.solid){static std::vector<UINT> to;to.assign(s.verts.size(),~0u);
  for(size_t t=s.solid;t+2<s.faces.size();t+=3){
   // Under a seventh of the fade nothing passes the cut of the film (.102): such a face is not seen and costs the rays as much as a full one.
   {UINT most=0;for(int k=0;k<3;k++)most=std::max<UINT>(most,s.verts[s.faces[t+k]].c>>24);if(most<(rim?9u:2u))continue;}
   for(int k=0;k<3;k++){const UINT i=s.faces[t+k];if(to[i]==~0u){to[i]=UINT(fv.size());const Out& v=s.verts[i];remixapi_HardcodedVertex o={};put(o,v);const float q=std::min(1.f,(v.c>>24)/127.5f);
     if(rim){const float dirt=(v.c&255)/255.f,g=.905f*(1-.30f*dirt);
      // A soft film from the paint to the blanket; single grains only in the last third before the blanket. Grains alone ended in hard white flakes on every bonnet (Snow1038 s02).
      auto h=o;h.texcoord[0]=v.p.x*2.5f;h.texcoord[1]=v.p.y*2.5f;h.color=Film::skin(.93f*(1-.30f*dirt),.92f*ease(q*1.1f));gv.push_back(h);
      const float w=ease((q-.55f)/.45f);o.texcoord[0]=v.u*1.9f;o.texcoord[1]=v.v*2.6f;o.color=col(g,g*(1-.012f*dirt),g*(1.01f-.04f*dirt),w*std::min(1.f,.102f/(1-.90f*ease(q*1.08f))));}
     else{o.texcoord[0]=v.u*3.6f;o.texcoord[1]=v.v*10.f;o.color=Film::tint(.93f,std::min(.92f,q));}
     fv.push_back(o);}ff.push_back(to[i]);}}
  if(rim){gf=ff;ff.clear();
   if(Film::inPaint())Film::turn(gf,[&](UINT i){return P{gv[i].position[0],gv[i].position[1],gv[i].position[2]};},[&](UINT i){return P{gv[i].normal[0],gv[i].normal[1],gv[i].normal[2]};});      // white enough by itself: no cut-out grains on it
   else for(size_t t=0;t+2<gf.size();t+=3)if((fv[gf[t]].color>>24)>26||(fv[gf[t+1]].color>>24)>26||(fv[gf[t+2]].color>>24)>26)for(int k=0;k<3;k++)ff.push_back(gf[t+k]);}}
}
static std::unordered_map<remixapi_MeshHandle,UINT> raySize;static UINT rayBytes=0;      // what the snow meshes on cars take on the card under RTX, without the acceleration structures
static bool rayMesh(remixapi_MeshHandle& h,const std::vector<remixapi_HardcodedVertex>& v,const UINT* idx,size_t n,remixapi_MaterialHandle with){
 remixapi_MeshHandle made=nullptr;if(n&&with){remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=v.data();tri.indices_values=idx;tri.vertices_count=v.size();tri.indices_count=n;tri.material=with;
  remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365800000000ull+0x80000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&tri;
  if(g_rx->CreateMesh(&me,&made)!=REMIXAPI_ERROR_CODE_SUCCESS)return false;rayBytes+=raySize[made]=UINT(v.size()*sizeof(v[0])+n*4);}
 if(h)grave.push_back({tick,h});h=made;return true;
}
// Buffers live on the graphics card only (the managed pool keeps a second copy in the game's own memory). None is let go in a frame that may
// still draw it: the driver reads on in a thread of its own (crash of Snow288). It is laid aside and goes to the next car that needs that size.
static std::vector<Pair> spare;static std::vector<std::pair<UINT,IUnknown*>> bin;static UINT cardBytes=0;static int failed=0;
static void leave(Car& c){if(c.old.vb||c.old.ib){c.old.since=tick;spare.push_back(c.old);}c.old=Pair{};}
static void away(Car& c){if(c.vb||c.ib)spare.push_back({c.vb,c.ib,c.vcap,c.icap,tick});c.vb=nullptr;c.ib=nullptr;c.vcap=c.icap=0;}
static void letGo(Pair& p){if(p.vb)p.vb->Release();if(p.ib)p.ib->Release();cardBytes-=p.vcap*36+p.icap*2;p=Pair{};}
static void sweep(){
 UINT idle=0;for(auto& p:spare)idle+=p.vcap*36+p.icap*2;
 for(size_t i=0;i<spare.size();){const UINT age=tick-spare[i].since;if(age>=4&&(age>300||idle>3000000)){idle-=spare[i].vcap*36+spare[i].icap*2;letGo(spare[i]);spare.erase(spare.begin()+i);}else i++;}
 for(size_t i=0;i<bin.size();)if(tick-bin[i].first>=4){bin[i].second->Release();bin[i]=bin.back();bin.pop_back();}else i++;
}
static bool buffers(IDirect3DDevice9* d,Car& c,const std::vector<Out>& verts,const std::vector<UINT>& faces){
 const UINT nv=UINT(verts.size()),ni=UINT(faces.size());if(!nv||!ni||nv>65535||failed>60)return false;
 size_t best=~size_t(0);for(size_t i=0;i<spare.size();i++){const Pair& p=spare[i];if(tick-p.since>=4&&p.vb&&p.ib&&p.vcap>=nv&&p.icap>=ni&&p.vcap<=nv*2+1024&&p.icap<=ni*2+6144&&(best==~size_t(0)||p.vcap<spare[best].vcap))best=i;}
 Pair p;if(best!=~size_t(0)){p=spare[best];spare.erase(spare.begin()+best);}
 else{
  const double t0=LivePose::seconds();struct Clock{double t;~Clock(){making+=1000*(LivePose::seconds()-t);}}clock{t0};
  p.vcap=(nv+1023)&~1023u;p.icap=(ni+3071)/3072*3072;cardBytes+=p.vcap*36+p.icap*2;
  if(FAILED(Raw::of(d)->CreateVertexBuffer(p.vcap*36,D3DUSAGE_WRITEONLY,D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1,D3DPOOL_DEFAULT,&p.vb,nullptr))||
     FAILED(Raw::of(d)->CreateIndexBuffer(p.icap*2,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&p.ib,nullptr))){letGo(p);if(!failed++)Log("car snow: no buffer for %u corners",nv);return false;}
 }
 void* m=nullptr;bool ok=SUCCEEDED(p.vb->Lock(0,nv*36,&m,anew()));if(ok){memcpy(m,verts.data(),nv*36);ok=SUCCEEDED(p.vb->Unlock())&&SUCCEEDED(p.ib->Lock(0,ni*2,&m,anew()));if(ok){for(UINT i=0;i<ni;i++)((WORD*)m)[i]=WORD(faces[i]);ok=SUCCEEDED(p.ib->Unlock());}}
 // Publish only a complete pair. A failed upload must not clear a
 // previously visible coat or leave its indices pointing at a new VB.
 if(!ok){letGo(p);return false;}
 away(c);c.vb=p.vb;c.ib=p.ib;c.vcap=p.vcap;c.icap=p.icap;return true;
}
// The device is about to be reset: everything of ours on the card goes at once, and is made anew when it is next asked for.
static bool lose(Car& c){if(c.old.vb||c.old.ib)letGo(c.old);c.old=Pair{};if(!c.vb&&!c.ib)return false;Pair p{c.vb,c.ib,c.vcap,c.icap,0};letGo(p);c.vb=nullptr;c.ib=nullptr;c.vcap=c.icap=c.nv=c.ni=c.solid=0;c.model=0;c.lod=-1;return true;}
static void lose(){for(auto& c:cars){lose(c.second);c.second.model=0;c.second.lod=-1;c.second.asked=0;}for(auto& p:spare)letGo(p);spare.clear();for(auto& b:bin)b.second->Release();bin.clear();queue.clear();bladesBehind.clear();failed=0;}
// For the others who draw with this code (Rime, Stuck, Wipers, Blowoff): what stands in verts and faces.
static void dress(const std::vector<Out>& verts,std::vector<remixapi_HardcodedVertex>& vv,bool solid=false){
 vv.assign(verts.size(),remixapi_HardcodedVertex{});
 for(size_t i=0;i<verts.size();i++){auto& o=vv[i];const Out& v=verts[i];memcpy(o.position,&v.p,12);memcpy(o.normal,&v.n,12);o.texcoord[0]=v.u*(solid?2:1);o.texcoord[1]=v.v*(solid?2:1);o.color=v.c;if(!solid)continue;
  // Light, crust and dirt, as in paint(): handed over as they stand they were a colour, and every slab and crumb off a car flew red under RTX (Snow1096).
  const float tone=((v.c>>16)&255)/255.f,dirt=(v.c&255)/255.f,k=sat(((.5f-.40f*grit(v.p.x*13.f,(v.p.y+v.p.z)*13.f)-.36f*grit(v.p.x*37.f,(v.p.y+v.p.z)*37.f))-(1.06f-1.02f*dirt))*1.1f)*.72f+.26f*ease((dirt-.12f)/.78f);
  o.color=col(tone*(1-.50f*k),tone*(1-.525f*k),std::min(1.f,tone*1.012f)*(1-.560f*k),1);}
}
// The ray tracer pays for a clear triangle as for a white one, and gets a new mesh at each level anyway: those with less than a hundredth on them stay out.
// test word filmtest 128: films keep the triangles on which nothing lies
static void sheer(const std::vector<Out>& verts,std::vector<UINT>& faces,size_t from=0){if(int(T_filmtest)&128)return;
 size_t to=from;for(size_t t=from;t+2<faces.size();t+=3){const UINT a=faces[t],b=faces[t+1],c=faces[t+2];if(std::max(verts[a].c>>24,std::max(verts[b].c>>24,verts[c].c>>24))<3)continue;faces[to++]=a;faces[to++]=b;faces[to++]=c;}faces.resize(to);
}
static bool hand(IDirect3DDevice9* d,Car& c,bool rx,const std::vector<Out>& verts,const std::vector<UINT>& faces,const std::vector<remixapi_HardcodedVertex>& vv,remixapi_MaterialHandle with){
 if(faces.empty()){c.ni=0;if(c.h){grave.push_back({tick,c.h});c.h=nullptr;}return true;}
 if(rx?!rayMesh(c.h,vv,faces.data(),faces.size(),with):!buffers(d,c,verts,faces))return false;
 c.nv=UINT(verts.size());c.ni=c.solid=UINT(faces.size());return true;
}
static bool upload(IDirect3DDevice9* d,Car& c,bool rx,remixapi_MaterialHandle other=nullptr){
 static std::vector<remixapi_HardcodedVertex> vv;if(rx&&!faces.empty()){if(!other&&!rxMaterial())return false;dress(verts,vv,!other);}
 return hand(d,c,rx,verts,faces,vv,other?other:snow);
}
static void drop(Car& c){leave(c);away(c);for(auto h:{c.h,c.film,c.haze})if(h)grave.push_back({tick,h});c=Car{};}
// One car's snow is three milliseconds of work, so it is built beside the game: a thread of its own with two places. The game's thread
// only says which cars need it most and takes over one finished coat per frame.
struct Order {unsigned edges=0;int id=0;UINT model=0;int lod=0;float loss[7]={},depth=0,worth=1e9f;P bias={};const void* blades=nullptr;Past past;bool rx=false,keep=false;std::shared_ptr<const Kept> was;std::shared_ptr<const Dents::Table> dent;};
struct Job {int state=0;UINT turn=0;Order o;Shape shape;std::vector<remixapi_HardcodedVertex> vv,fv,gv;std::vector<UINT> ff,vf,gf;double ms=0;bool good=false,skin=false;std::shared_ptr<Kept> kept;};      // 0 free, 1 waits, 2 is being built, 3 finished
static Job jobs[2];static Order wants[2];static std::mutex gate;static std::condition_variable bell;static bool awake=false;static UINT turns=0;
static remixapi_MaterialHandle (*dustFilm)()=nullptr;      // Stuck.h: the grain that lies on doors lies here too
static void build(Job& j){
 const double t0=LivePose::seconds();j.good=false;j.skin=Film::inPaint();
 try{const auto s=source(j.o.model,j.o.lod);if(s){j.kept=j.o.keep?std::make_shared<Kept>():nullptr;dented=j.o.dent.get();deposit(j.shape,*s,j.o.loss,j.o.depth,j.o.bias,j.o.blades,j.o.past,j.o.was.get(),j.kept.get(),j.o.edges);if(j.o.dent&&!(j.o.edges&SEAT))for(auto& q:j.shape.verts)j.o.dent->bend(q.p,q.n);if(j.o.rx)paint(j.shape,j.vv,j.vf,j.fv,j.ff,j.gv,j.gf,j.o.lod==0);j.good=true;}}catch(...){}
 j.ms=1000*(LivePose::seconds()-t0);
}
// Ice, door snow and coats have two helpers. On a drive both were at work at once and took two of the cores the game runs on: over 10 m/s they take turns.
static std::timed_mutex single;static std::atomic<int> driving{0};
struct Turn{std::unique_lock<std::timed_mutex> hold;Turn():hold(single,std::defer_lock){if(driving)(void)hold.try_lock_for(std::chrono::milliseconds(60));}};      // never for good: a helper that fell over must not stop the other
static void pace(){static P was={};static double at=0;static float mean=0;const double t=LivePose::seconds();const float s=float(t-at);if(s<.004f)return;const float v=(f.cam-was).len()/s;was=f.cam;at=t;if(s<.5f&&v<120)mean+=(v-mean)*std::min(1.f,s*3);driving=T_carcalm>.5f&&mean>(driving?8.f:10.f);}
static void (*oddJob)()=nullptr;static int oddState=0;      // Grime.h; the same states, guarded by gate
static void work(){Short::guard("snow on cars",[]{
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);bool turn=false;
 for(;;){Job* j=nullptr;{std::unique_lock<std::mutex> hold(gate);bell.wait(hold,[&]{j=nullptr;for(auto& q:jobs)if(q.state==1&&(!j||q.turn<j->turn))j=&q;return j||oddState==1;});if(oddState==1&&(turn||!j)){j=nullptr;oddState=2;}else j->state=2;}
  if(!j){turn=false;oddJob();std::lock_guard<std::mutex> hold(gate);oddState=3;continue;}
  turn=true;{Turn wait;build(*j);}std::lock_guard<std::mutex> hold(gate);j->state=3;}
});}
static void wake(){if(!awake){awake=true;grit(1,1);std::thread(work).detach();}bell.notify_one();}
static float fading=.30f;      // seconds; below nothing (lab): stands still at that share
// False: the rest comes with the next frame. Three new things in one frame are a jolt to the ray tracer (RTXSPEED counted up to five, half a megabyte each).
static bool take(IDirect3DDevice9* d,Job& j){
 static remixapi_MeshHandle first=nullptr;static const Job* half=nullptr;static UINT halfTurn=0;
 if(half==&j&&halfTurn!=j.turn){if(first)grave.push_back({tick,first});first=nullptr;half=nullptr;}
 if(j.o.rx&&j.good&&!direct&&!j.shape.faces.empty()&&!half&&cars.count(j.o.id)&&rxMaterial()){
  if(rayMesh(first,j.vv,j.vf.data(),j.vf.size(),j.o.past.age>.52f?snow:powder)){half=&j;halfTurn=j.turn;return false;}first=nullptr;}
 remixapi_MeshHandle ready=half==&j?first:nullptr;const bool begun=half==&j;if(begun){half=nullptr;first=nullptr;}
 auto it=cars.find(j.o.id);builds++;spent+=j.ms;worst=std::max(worst,j.ms);growing+=j.shape.field;if(it==cars.end()){if(ready)grave.push_back({tick,ready});return true;}Car& c=it->second;const double t0=LivePose::seconds();ULONG64 y0=0,y1=0;QueryThreadCycleTime(GetCurrentThread(),&y0);const ULONG64 s0=__rdtsc();making=0;bool up=j.good;
 if(up&&j.shape.faces.empty()){c.nv=c.ni=c.solid=0;for(auto h:{&c.h,&c.film,&c.haze})if(*h){grave.push_back({tick,*h});*h=nullptr;}}
 else if(up){
  if(j.o.rx){
   remixapi_MeshHandle solid=ready,film=nullptr,haze=nullptr;
   up=rxMaterial()&&(begun||rayMesh(solid,j.vv,j.vf.data(),j.vf.size(),j.o.past.age>.52f?snow:powder))&&rayMesh(film,j.fv,j.ff.data(),j.ff.size(),rim?rim:dustFilm?dustFilm():nullptr)&&rayMesh(haze,j.gv,j.gf.data(),j.gf.size(),dustFilm?dustFilm():nullptr);
   if(up){std::swap(c.h,solid);std::swap(c.film,film);std::swap(c.haze,haze);c.skin=j.skin;}
   for(auto h:{solid,film,haze})if(h)grave.push_back({tick,h});
  }
  else{
   // The last coat stays until the new one has grown through it, grain by grain: no contour jumps. Not behind a wiper blade, that cuts at once.
   const bool slow=!Panels::lost(c.edges,j.o.edges)&&(!(j.o.edges&SEAT)||c.bent==j.o.dent)&&(!direct||fading<0)&&c.vb&&c.ni&&c.model==j.o.model&&tick-c.put<3&&fabsf(c.loss[5]-j.o.loss[5])<.004f&&fabsf(c.loss[6]-j.o.loss[6])<.004f;
   Pair last{c.vb,c.ib,c.vcap,c.icap,0};const UINT v=c.nv,i=c.ni,s=c.solid;if(slow){c.vb=nullptr;c.ib=nullptr;c.vcap=c.icap=0;}
   up=buffers(d,c,j.shape.verts,j.shape.faces);
   if(slow&&up){leave(c);c.old=last;c.oldV=v;c.oldI=i;c.oldSolid=s;c.swap=t0;}
   else if(slow){c.vb=last.vb;c.ib=last.ib;c.vcap=last.vcap;c.icap=last.icap;}
   else if(up)leave(c);
  }
  if(up){c.breaks=j.shape.breaks;memcpy(c.broke,j.shape.broke,sizeof c.broke);c.nv=UINT(j.shape.verts.size());c.ni=UINT(j.shape.faces.size());c.solid=j.shape.solid;}}
 if(!up&&c.model==j.o.model&&c.ni){c.asked=0;return true;}
 if(!up&&j.good&&failed<60){c.model=0;c.asked=0;return true;}      // no room on the card just now: asked for again
 c.edges=j.o.edges;c.model=j.o.model;c.lod=j.o.lod;memcpy(c.loss,j.o.loss,sizeof c.loss);c.depth=j.o.depth;c.bias=j.o.bias;c.past=j.o.past;c.bent=j.o.dent;c.asked=0;c.made=t0;c.kept=std::move(j.kept);j.kept=nullptr;j.o.was=nullptr;const double ms=1000*(LivePose::seconds()-t0);handing+=ms;if(ms>handed){QueryThreadCycleTime(GetCurrentThread(),&y1);handed=ms;handedMade=making;handedWork=ms*double(y1-y0)/std::max<double>(1.,double(__rdtsc()-s0));}
 return true;
}
static void begin(IDirect3DDevice9* d=nullptr){
 tick++;queue.clear();bladesBehind.clear();budget=3;sweep();pace();
 if(failed>=60&&tick%600==0){failed=0;for(auto& c:cars)if(!c.second.vb)c.second.model=0;}      // the card or the game had no memory left: ask again later, not never
 if(g_rx)for(size_t i=0;i<grave.size();)if(tick-grave[i].first>3){const auto z=raySize.find(grave[i].second);if(z!=raySize.end()){rayBytes-=z->second;raySize.erase(z);}g_rx->DestroyMesh(grave[i].second);grave[i]=grave.back();grave.pop_back();}else i++;
 if((tick&63)==0)for(auto it=cars.begin();it!=cars.end();)if(tick-it->second.seen>400){drop(it->second);it=cars.erase(it);}else ++it;
 if(!d)return;Job* done=nullptr;{std::lock_guard<std::mutex> hold(gate);for(auto& q:jobs)if(q.state==3&&(!done||q.turn<done->turn))done=&q;}
 if(done&&!take(d,*done))done=nullptr;      // nobody else touches a finished one
 bool any=false;{std::lock_guard<std::mutex> hold(gate);if(done)done->state=0;
  for(auto& w:wants){if(w.worth>1e8f)continue;bool busy=false;Job* place=nullptr;for(auto& q:jobs)if(q.state)busy|=q.o.id==w.id;else place=&q;if(!busy&&place){place->o=w;place->turn=++turns;place->state=1;any=true;}w.worth=1e9f;}}
 if(any)wake();
}
// loss: what is left on roof, bonnet, boot, windscreen, rear glass (0..1), then how far the wipers have swept
static void add(IDirect3DDevice9* d,int id,UINT model,int lod,const float* loss,float depth,P bias,P o,P a,P b,P z,bool rx,bool own,const void* blades=nullptr,const Past& past=Past{},unsigned doors=0){
 float all=0;for(int k=0;k<5;k++)all+=std::max(0.f,loss[k]);const bool gone=(all<.02f||depth<.012f)&&past.since<.0006f&&past.brush<.03f;if(gone&&cars.find(id)==cars.end())return;
 Car& c=cars[id];if(c.put==tick&&c.model==model)return;      // the traffic list and the parked row can both name a car: once a frame is enough
 c.seen=tick;if(c.model!=model)c.ni=0;
 if(c.old.vb&&fading>0&&LivePose::seconds()-c.swap>fading)leave(c);
 {const P d2=o-c.at;if(d2.dot(d2)>.0004f&&c.at.dot(c.at)>0)c.went=tick;c.at=o;}const bool moves=c.went&&tick-c.went<90;
 float move=0;for(int k=0;k<7;k++)move=std::max(move,fabsf(c.loss[k]-loss[k]));
 if(gone&&c.model==model&&!c.ni)return;
 unsigned edges=rx?0u:(unsigned(T_wetrim>.5f)|(unsigned(T_roofroll>.5f)<<1)|(unsigned(T_glasslope>.5f)<<2));
 if(T_dentseat>.5f)edges|=SEAT;
 if(T_snowparts>.5f)edges|=Panels::flags(loss,doors);
 bool stale=c.edges!=edges||c.model!=model||c.lod!=lod||move>(!own?.04f:rx&&moves&&T_carhold<.5f?.035f:.015f)||fabsf(c.depth-depth)>(!own||rx&&moves&&T_carhold<.5f?.045f:.02f)||!c.past.like(past)||(rx&&c.ni&&c.skin!=Film::inPaint());
 if(c.model!=model)c.dent=c.bent=nullptr;if(rx)RxDents::get(id,o,c.dent);else Dents::of(o,c.dent);stale|=c.dent!=c.bent;
 // A new coat is a new thing to the ray tracer, it loses its memory of where it was. So while a car drives it gets one at most about once a second there
 // and two or three times in FusionFix; blades, a lid that opens and a slab that goes are never kept waiting.
 const bool changed=Panels::lost(c.edges,edges)||((edges&SEAT)&&c.dent!=c.bent);
 if(stale&&!changed&&c.model==model&&c.ni&&move<.06f&&fabsf(c.loss[5]-loss[5])<.01f&&fabsf(c.loss[6]-loss[6])<.01f&&LivePose::seconds()-c.made<(rx&&moves?1.1:.40)&&!direct)stale=false;
 if(stale){
  Order w;w.edges=edges;w.id=id;w.model=model;w.lod=lod;memcpy(w.loss,loss,sizeof w.loss);w.depth=depth;w.bias=bias;w.blades=blades;w.past=past;w.rx=rx;w.keep=own||moves||lod==0;w.was=c.model==model&&c.lod==lod?c.kept:nullptr;w.dent=c.dent;
  if(direct){static Job j;j.o=w;build(j);take(d,j);}
  else{
   // Nearest first, a bare car before one that only changes; who has waited moves up.
   if(!c.asked)c.asked=tick;w.worth=(o-f.cam).len()+(c.ni?9.f:0.f)-(own?25.f:0.f)-.22f*(tick-c.asked);
   if(w.worth<wants[0].worth){wants[1]=wants[0];wants[0]=w;}else if(w.worth<wants[1].worth)wants[1]=w;
  }
 }
 if(c.ni&&!Panels::lost(c.edges,edges)&&c.stay.keeps(c.bent?c.bent->serial:0,c.dent?c.dent->serial:0)){c.put=tick;queue.push_back({&c,o,a,b,z,true});}
}
static void placeOne(remixapi_MeshHandle h,const P* ax,P at,bool cutOut,bool still){
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;
 bl.alphaTestEnabled=cutOut;bl.alphaTestCompareOp=cutOut?4:7;bl.alphaTestReferenceValue=cutOut?26:0;bl.srcColorBlendFactor=1;bl.dstColorBlendFactor=0;bl.srcAlphaBlendFactor=1;bl.dstAlphaBlendFactor=0;
 bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;NightTint::on(bl);if(T_carred>.5f){bl.isTextureFactorBlend=TRUE;bl.tFactor=0xffff0808;}          // the lamp colour taken out of the street's snow goes out of the car's too
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=h;ob.doubleSided=TRUE;ob.categoryFlags=REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING;
 auto& t=ob.transform.matrix;for(int i=0;i<3;i++){t[0][i]=ax[i].x;t[1][i]=ax[i].y;t[2][i]=ax[i].z;}t[0][3]=at.x;t[1][3]=at.y;t[2][3]=at.z;
 Keep::now=still;const bool kept=Keep::put(ob,bl,nullptr);Keep::now=false;if(!kept)g_rx->DrawInstance(&ob);
}
static void placeAll(){
 for(auto& q:queue){Car& c=*q.car;if(!c.h&&!c.film&&!c.haze)continue;const P ax[3]={q.a,q.b,q.z};const bool still=q.calm?q.calm->still(q.o,q.a,q.b,q.z):(q.fixed||!c.h)&&c.calm.still(q.o,q.a,q.b,q.z);
  if(c.h)placeOne(c.h,ax,q.o,false,still);
  if(c.film){if(rim)placeOne(c.film,ax,q.o,true,still);else Film::place(c.film,q.o,q.a,q.b,q.z,Film::T_ice*Film::day(),still);}
  if(c.haze)Film::place(c.haze,q.o,q.a,q.b,q.z,T_softsnow*Film::T_ice*Film::day(),still,false,c.skin);}
}
static IDirect3DVertexShader9* vsh=nullptr;static IDirect3DPixelShader9 *psh=nullptr,*body=nullptr,*flank=nullptr,*soiled=nullptr;static IDirect3DTexture9 *grain=nullptr,*fine=nullptr,*drive=nullptr,*drift=nullptr;      // fine: millimetre grain (r) and streaks along u (a), half a metre a tile
static bool program(IDirect3DDevice9* d){
 // Compiling takes a quarter of a second: beside the game. 0 not begun, 1 at it, 2 compiled, 3 ready, 4 failed.
 static std::atomic<int> phase{0};static ID3DBlob* codes[5]={};if(phase==3)return true;static int lost=0;if(phase==4){if(!lost)lost=life;if(lost!=life){lost=0;phase=0;}}if(phase==1||phase==4)return false;
 if(phase==2){bool ok=true;for(int i=0;i<5;i++){auto q=(const DWORD*)codes[i]->GetBufferPointer();ok&=SUCCEEDED(i==4?d->CreatePixelShader(q,&soiled):i?Brew::snow(d,q,codes[i]->GetBufferSize(),i==3?&flank:i==2?&body:&psh):d->CreateVertexShader(q,&vsh));codes[i]->Release();codes[i]=nullptr;}
  grain=readDDS(d,"clump_ff.dds");if(!fine)fine=readDDS(d,"grit.dds");drive=readDDS(d,"drive.dds");drift=readDDS(d,"drift.dds");Log("car snow shader ready %d grain %p",ok,grain);phase=ok?3:4;return ok;}
 phase=1;static auto compile=[]()->bool{
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* v=R"(
 row_major float4x4 VP:register(c0);row_major float4x4 LocalVP:register(c8);float4 X:register(c4);float4 Y:register(c5);float4 Z:register(c6);float4 O:register(c7);
 struct Out{float4 p:POSITION;float4 c:COLOR0;float2 uv:TEXCOORD0;float3 world:TEXCOORD1;float3 n:TEXCOORD2;float3 lp:TEXCOORD3;float3 ln:TEXCOORD4;};
 Out main(float4 p:POSITION,float3 n:NORMAL,float4 c:COLOR0,float2 uv:TEXCOORD0){
  Out o;float3 w=O.xyz+X.xyz*p.x+Y.xyz*p.y+Z.xyz*p.z;o.p=mul(float4(w,1),VP);
  if(X.w>.5){
   o.p=mul(float4(p.xyz,1),LocalVP);
   float dist=max(o.p.w,.05),B=abs(Z.w);
   if(X.w>1.5)o.p.z=Y.w*o.p.w+Z.w;
   // Pull toward the camera along the ray. About 1 mm at the bumper,
   // plus two D24 bins at range. No expansion of the silhouette.
   float lift=min(.012,.00085+.00012*dist+.00000012*dist*dist/max(.001,B));
   o.p.z-=B*lift/dist;
  }
  o.c=c;o.uv=uv;o.world=w;o.n=X.xyz*n.x+Y.xyz*n.y+Z.xyz*n.z;o.lp=p.xyz*float3(length(X.xyz),length(Y.xyz),length(Z.xyz));o.ln=n;return o;})";
 static const std::string whole=std::string(Lamps::read)+Sun::read+R"(
 sampler2D grain:register(s0);sampler2D city:register(s1);sampler2D grit:register(s2);
 float4 eye:register(c0);float4 style:register(c1);float4 X:register(c4);float4 Y:register(c5);float4 Z:register(c6);float4 shine:register(c7);float4 soil:register(c2);
 // What lies here now, for the rays of the 64-bit renderer (COLOR1 to 3: own colour, direction, shine; kept only where it asks for them). Without it they took the snow for the asphalt below it.
 struct So{float4 a:COLOR0,b:COLOR1,c:COLOR2,d:COLOR3;};
 static float3 gbN=float3(0,0,1);static float gbA=.95,gbK=1,gbW=0;
 So snowSo(float4 o){So q;float k=o.a*gbK;q.a=o;q.b=float4(float3(.935,.945,.957)*clamp(gbA,.25,1)*(1-.55*gbW),k);q.c=float4(gbN*.5+.5,k);q.d=float4(.02+.6*gbW,.10+.6*gbW,.502,k);return q;}
 float4 snowShade(float4 c,float2 uv,float3 world,float3 n,float3 lp,float3 ln,float2 pixel){
  float4 ink=c;
#if defined(BODY) && !defined(FLANK) && !defined(GRIME)
  // One coat gives way to the next grain by grain, seen from above. The new one lies there whole, so there is never a hole in it.
  if(soil.y!=0){float h=frac(sin(dot(floor(lp.xy*260),float2(12.9898,78.233)))*43758.5453);clip((soil.x-h)*soil.y);}
#endif
#ifdef BODY
  float crust=c.g,dirt=c.b*.62;
#ifdef FLANK
  crust=.35;dirt=0;
#endif
  c.rgb=c.r;
#endif
  float3 v=world-eye.xyz;float d=length(v),night=eye.w;
  // Relief at two scales. Fades with distance so it never crawls.
  float near=saturate(1.2-d*.034),close=saturate(1.15-d*.09);
#ifdef BODY
  // Seen from three sides: a flat projection is drawn out into combed streaks wherever the blanket turns down.
  float3 w3=pow(abs(normalize(ln)),4);w3/=w3.x+w3.y+w3.z;
  float4 tz=tex2D(grain,lp.xy),ty=tex2D(grain,lp.xz+.31),tx=tex2D(grain,lp.yz+.67),sz=tex2D(grain,lp.yx*4.25+.37),sy=tex2D(grain,lp.zx*4.25+.11),sx=tex2D(grain,lp.zy*4.25+.53);
  float4 g0=tz*w3.z+ty*w3.y+tx*w3.x,g1=sz*w3.z+sy*w3.y+sx*w3.x;
  // Snow on a car is even: whatever in this relief is wider than a hand (bz..) stays a whisper, or the blanket looks cloudy.
  float4 bz=tex2Dlod(grain,float4(lp.xy,0,5.4)),by=tex2Dlod(grain,float4(lp.xz+.31,0,5.4)),bx=tex2Dlod(grain,float4(lp.yz+.67,0,5.4));
  float2 az=(tz-bz).ag*.95*near+(bz.ag*2-1)*.04+(sz.ga*2-1)*.23*close,ay=(ty-by).ag*.95*near+(by.ag*2-1)*.04+(sy.ga*2-1)*.23*close,ax=(tx-bx).ag*.95*near+(bx.ag*2-1)*.04+(sx.ga*2-1)*.23*close;
  float big=dot(float3(bz.r,by.r,bx.r),float3(w3.z,w3.y,w3.x))-.5;
  // A tuft shades the crease behind it: look a little towards the light and compare heights.
  float over=max(tex2D(grain,lp.xy+float2(-.006,.008)).r,tex2D(grain,lp.xy+float2(-.013,.018)).r-.12)-tz.r;
  float3 bend=X.xyz*(az.x*w3.z+ay.x*w3.y)+Y.xyz*(az.y*w3.z+ax.x*w3.x)+Z.xyz*(ay.y*w3.y+ax.y*w3.x);
#else
  float4 g0=tex2Dbias(grain,float4(uv,0,.585)),g1=tex2Dbias(grain,float4(uv*4.25+.37,0,.585));
  float2 r=(g0.ag*2-1)*.62*near+(g1.ag*2-1)*.50*close;float3 bend=X.xyz*r.x+Y.xyz*r.y;
#endif
#ifdef BODY
  float relief=(g0.r-.5-big)*near*.55+(g1.r-.5)*close*.30+big*.04;
#else
  float relief=(g0.r-.5)*near*.65+(g1.r-.5)*close*.35;
#endif
#ifdef BODY
  // Fresh powder has hardly any relief of its own, its form is all there is. Old snow is a crust with small melt pits.
  float rough=lerp(.05,.62,crust*crust*(3-2*crust))+.40*dirt;
#if !defined(FLANK) && !defined(GRIME)
  float wall=saturate((.60-abs(normalize(ln).z))*2.8)*smoothstep(.30,.65,crust);float2 la=float2(lp.y*1.7,lp.z*3.1),lb=float2(lp.x*1.7+.4,lp.z*3.1),up2=float2(0,.026);
  float l0=lerp(tex2D(grain,la).r,tex2D(grain,lb).r,w3.y/(w3.x+w3.y+.001)),l1=lerp(tex2D(grain,la+up2).r,tex2D(grain,lb+up2).r,w3.y/(w3.x+w3.y+.001));float ledge=(l0-l1)*wall*near;
  bend*=1+wall*.9;relief=relief*(1+wall*.8)+(l0-.5)*wall*.55*near;bend+=Z.xyz*ledge*1.6;
#endif
  bend*=rough;relief*=rough*.6;over*=rough*.7;
#endif
  n=normalize(normalize(n)+bend);
  float3 L=snowSun.xyz;const float3 keyed=snowSun.w*snowSunC.rgb*snowOn(normalize(v)),skied=snowSunC.w*snowSkyC.rgb;
  // Light runs round the tufts inside the snow: the lit side bleeds into the shade, the shade is blue.
  float sky=.5+.5*n.z,sun=saturate((dot(n,L)+.22)/1.22);
#ifdef BODY
  sun*=1-.24*saturate(over*2.6)*near*w3.z*.3;
#endif
  // Neutral daylight: sky fill plus a soft key. Shade turns slightly blue, never green.
  float3 day=lerp(float3(.40,.44,.51),float3(.56,.59,.635),sky)*skied+sun*float3(.42,.405,.375)*keyed;
#ifdef BODY
  // The thick body is read by its shape: bright where it faces the sky, clearly darker and bluer down its sides and under the lip.
  float up=n.z*.5+.5;day=lerp(lerp(float3(.330,.358,.405),float3(.485,.505,.540),soil.w),float3(.560,.583,.618),up*up*(3-2*up))*skied+saturate((dot(n,L)+.15)/1.15)*(1-.24*saturate(over*2.6)*near*w3.z)*float3(.335,.325,.300)*keyed;
#endif
#if defined(BODY) && !defined(FLANK) && !defined(GRIME)
  day=lerp(day,max(day,float3(.670,.685,.710)+.09*up),soil.w);      // a piece in the air has the white street below it: light from all sides, not a grey stone (Snow1445 d_100_side)
#endif
  float3 dark=lerp(float3(.108,.120,.140),float3(.188,.201,.223),sky)+sun*float3(.115,.114,.110);dark*=lerp(float3(.97,1.07,1.20),1.91,lampAt.z);
#if defined(BODY) && !defined(FLANK) && !defined(GRIME)
  dark*=1+.45*soil.w*(1-up);
#endif
  float4 shone=sunlit(world,n);day=snowTop(day*shone.rgb*(1+sunShade.w));dark*=shone.rgb;
#if defined(BODY) && !defined(FLANK) && !defined(GRIME)
  // Snow lets light through at its rim: without it the low wall round a hole was a black line, as if cut out with scissors (Snow1445 n_100_behind).
  dark=max(dark,float3(.150,.165,.190));float4 lamp=snowLamp(world,normalize(n+float3(0,0,.75*saturate(1.1-n.z))),shine.x,night);
#else
  float4 lamp=snowLamp(world,n,shine.x,night);          // the curve of the street's snow (Lamps.h)
#endif
  float3 light=lerp(day,dark+lamp.rgb*lamp.w,night);
  if(style.y>.5){
   // Local lamps: brightness from a wide tap of the scene, hue only as a small warm shift.
   float2 at=(pixel+.5)*style.zw;
   float3 s=(tex2D(city,at+float2(.03,.05)).rgb+tex2D(city,at+float2(-.03,.05)).rgb+tex2D(city,at+float2(.0,-.05)).rgb)*.3333;
   float l=dot(s,float3(.3,.55,.15));
   light*=1+lerp(.10*clamp(l-.45,-.4,.4),.95*clamp(l-.16,-.10,.55),night)*(1-lamp.w);
   light*=1+night*clamp((s-l)*float3(1,.5,1),-.05,.16)*(1-lamp.w);
  }
  // Hollows between grains and lumps: less light, bluer.
  light*=1+clamp(relief,-.5,.35)*float3(.27,.235,.18);
#ifdef FLANK
  c.rgb=.885;
#endif
#ifdef GRIME
  // Grime.h. ink: r how much of the road's dirt comes to this spot, g how much of it is wet; soil.x how dirty this car is, soil.yz its own piece of the pattern.
  float2 gu=uv+soil.yz;float lump=(tex2Dlod(grain,float4(gu*.9,0,5)).r-.5)+(tex2Dlod(grain,float4(gu*.31+.4,0,5)).r-.5)*.8;
  float4 s2=tex2D(grit,gu*2),s3=tex2D(grit,gu*float2(3.1,2.7)+.37);float drawn=tex2D(grit,gu*float2(.23,1.15)+.61).a-.5;      // the wind draws it out towards the back
  float share=ink.r;
  // On the windscreen b is the distance to what the blades sweep: clear inside, a thin bank of what they pushed along the end of their arc.
  if(ink.a<.5){float r=(ink.b-.5)*.125+lump*.010+(s2.a-.5)*.006;share=share*smoothstep(-.012,.010,r)+.30*exp2(-(r-.014)*(r-.014)*6500)+.035;}
  float want=share*soil.x*1.25+lump*.10*saturate(share*soil.x*5),mist=smoothstep(.03,1.05,want+drawn*.30*saturate(want*3));
  float soak=smoothstep(.36,.60,ink.g*soil.x*1.2+lump*.40+(s2.a-.5)*.22);
  // Dried salt is an even matt veil. Single drops stand clear of it only where it runs out.
  float drops=saturate(s2.r*.8+s3.r*.6+(tex2D(grit,gu*float2(8.7,9.9)+.2).r-.5)*.8*saturate(1.55-d*1.05)),spray=drops*smoothstep(.02,.22,want)*(1-.75*mist),fill=saturate(mist*(.80+.22*(s2.a-.5))+drops*mist*.10+spray*.32);
  // Salt shows light on dark paint and as grey road film on light paint: look at what lies under it.
  float under=dot(tex2D(city,(pixel+.5)*style.zw).rgb,float3(.3,.55,.15))/max(.05,dot(light,float3(.3,.55,.15)));
  c.rgb=lerp(lerp(float3(.690,.690,.684),float3(.400,.388,.370),max(smoothstep(.40,1.05,want),.85*smoothstep(.34,.60,under)))+drops*.045+drawn*.03,float3(.262,.246,.226)+(s2.a-.5)*.13+drops*.04,soak);
  float filmed=lerp(fill*.90,.97,soak);
#endif
  gbN=n;gbA=dot(c.rgb,float3(.3,.55,.15));
  float3 o=c.rgb*light*float3(1.094,1.084,1.065);
#ifndef BODY
  // Continuous glints on the same filtered material as the snow. A
  // discontinuous view-angle hash made a crystal blink as the car turned.
  float2 cells=uv*(style.x>.5?640:320);
  float foot=max(length(ddx(cells)),length(ddy(cells)));
  float glint=smoothstep(.74,.96,g1.r)*smoothstep(.51,.78,g0.r);
  float turn=saturate(dot(n,normalize(L-v/max(.001,d)+float3(0,0,.001))));
  o+=glint*pow(turn,12)*.30*(1-night)*dot(c.rgb,.3333)*saturate(1-d*.085)*(1-smoothstep(.30,.665,foot));
#endif
#ifdef BODY
  // Three sizes of grain, each turned another way: no tile shows.
  float2 uv2=float2(uv.x*.80-uv.y*.60,uv.x*.60+uv.y*.80),uv3=float2(uv.x*.34+uv.y*.94,-uv.x*.94+uv.y*.34);
  float grain1=(tex2D(grain,uv2*2.3+.2).r-.5)*.40+(tex2D(grain,uv3*6.1+.6).r-.5)*.48+(tex2D(grain,uv*15.7+.1).r-.5)*.40;
  // What the road threw up lies in the melt pits; the crust between them stays pale until there is a great deal of it.
  float pit=.5-(g0.r-.5)*.55-(g1.r-.5)*.95-grain1*1.0,sunk=saturate((pit-(1.06-dirt*1.02))*1.10);
  o*=lerp(float3(1,1,1),float3(.80,.80,.795),smoothstep(.12,.90,dirt))*lerp(float3(1,1,1),lerp(float3(.86,.86,.855),float3(.66,.655,.645),smoothstep(.25,.80,dirt)),sunk*(1.7-.7*sunk))*(1-.34*sunk*saturate(pit*2.4-1.35)*smoothstep(.30,.80,dirt));
  // The thin rim lets the light through from below: a little darker, a little blue.
  float rim=ink.a<.5?0:1-saturate((ink.a-.503)*3.4);o*=lerp(float3(1,1,1),float3(.86,.93,1.0),rim*.55*(1-dirt));
#endif
  float haze=1-exp2(-max(0,d-6)*(.010+.006*night));
  o=lerp(o,lerp(float3(.60,.64,.68),float3(.125,.145,.180),night),haze);o=lerp(o,float3(1,.02,.02),shine.y);      // test word carred
  if(style.x>.5){
   // Ground: cover against a height mask, so a thin edge breaks into patches instead of turning to glass.
   float cut=c.a*1.7+(g0.r-.5)*(1-c.a)*2-.62;
   return float4(o,saturate(cut/max(.02,1.5*fwidth(cut))+.5));
  }
#ifdef GRIME
  return float4(o,filmed);
#elif defined(FLANK)
  // Powder on upright metal. ink.r: how much of it is held here when it snows hard (Stuck.h), ink.g: how well sheltered. uv in metres. It is a share of
  // grains, never a tint: few single ones on the open door, closed and a few millimetres thick on ledges. Beyond two metres a pixel holds many grains
  // and shows the share itself.
  // The grain lies on from the side, from the front and from above, as on the blanket: from the side alone it was drawn out into torn strips on every wing and
  // bumper corner. uv = this car's own piece of the pattern. Three patterns laid over each other go flat, SPREAD gives them their contrast back.
  float SPREAD=1/sqrt(dot(w3,w3));float2 ua=lp.yz+uv,ub=lp.xz+uv.yx,uc=lp.xy+uv+.5;
  #define LAID(M) (.5+SPREAD*(tex2D(grit,M(ua))*w3.x+tex2D(grit,M(ub))*w3.y+tex2D(grit,M(uc))*w3.z-.5))
  #define M1(q) (q)*2
  #define M2(q) float2((q).x*.6-(q).y*.8,(q).x*.8+(q).y*.6)*2.74+.37
  #define M3(q) (q)*2+float2(.002,.009)
  #define M4(q) (q)*.61+.19
  float4 k1=LAID(M1),k2=LAID(M2),k3=LAID(M3),k4=LAID(M4);
  float cloud=(k1.a-.5)+(k2.a-.5)*.6+(k4.a-.5)*.8,held=ink.r*3*soil.x*exp2(cloud*lerp(2.4,3.6,saturate(ink.g*1.6))),f=1-exp(-1.5*held);
  float px=max(length(ddx(lp)),length(ddy(lp)))*2048,many=saturate((log2(max(px,1))-.4)*.5);
  float h=.5+((k1.r-.5)+(k2.r-.5)*.7)*.82,cut=.5+.105*log((1-clamp(f,.004,.985))/clamp(f,.004,.985)),grains=smoothstep(cut-.07,cut+.07,h),share=lerp(grains,f,many);
  // Thick only where it is caked: lit from above along its upper edge, in its own shade below, lumpy in between.
  float cake=smoothstep(.45,1.45,held)*(.20+.80*saturate(ink.g*1.5)),tall=cake*(1+cloud*.8);float2 gz=float2(ddx(lp.z),ddy(lp.z)),gt=float2(ddx(tall),ddy(tall));float lean=dot(gz,gt)/max(dot(gz,gz),1e-9);
  o*=(.80+.20*cake)*(1+clamp((k1.a-k3.a)*1.5+(k1.r-k3.r)*.55*(1-many),-.30,.18)*cake*saturate(1.4-d*.12)-clamp(lean*.010,-.16,.26));
  return float4(o,saturate(share*lerp(.86,.98,cake)+(1-share)*f*.22)*saturate(ink.r*60)*smoothstep(0,.05,soil.x));
#endif
#ifdef BODY
  // Below one half it is dust: single grains that close up as it gets thicker.
  if(ink.a<.5){
   float2 g2=tex2Dbias(grit,float4(uv*2,0,.585)).ra-.5,g3=tex2Dbias(grit,float4(uv*float2(.83,3.1)+.37,0,.585)).ra-.5;float q=ink.a*2,wide=lerp(.48,.17+.16*saturate(d*.12),smoothstep(.08,.6,q)),k=g2.x*1.0+g2.y*.85+g3.y*.5+grain1*.22;
   return float4(o,.95*saturate(q*12)*smoothstep(.5-wide,.5+wide,q*1.12-.06+k*1.35*(1-.7*q)*smoothstep(.04,.40,q)));}
  // Alpha byte 128 is the contact line. Feather through at least a pixel
  // or 5 mm of the local contour. A clear edge must not depth-mask dust.
  float edgeAlpha=saturate((ink.a-128.0/255)/max(1.5*fwidth(ink.a),.05));
  clip(edgeAlpha-.001);
  return float4(o,edgeAlpha);
#else
  return float4(o,saturate(c.a/max(1.5*fwidth(c.a),.0005)));
#endif
 }
 So main(float4 c:COLOR0,float2 uv:TEXCOORD0,float3 world:TEXCOORD1,float3 n:TEXCOORD2,float3 lp:TEXCOORD3,float3 ln:TEXCOORD4,float2 pixel:VPOS){return snowSo(snowShade(c,uv,world,n,lp,ln,pixel));
 })";const char* p=whole.c_str();
 const std::string onCar=std::string("#define BODY\n")+p,onSide="#define FLANK\n"+onCar,onRoad="#define GRIME\n"+onSide;
 for(int i=0;i<5;i++){
  ID3DBlob* err=nullptr;const char* s=i==4?onRoad.c_str():i==3?onSide.c_str():i==2?onCar.c_str():i?p:v;
  if(FAILED(cc(s,strlen(s),"coat",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&codes[i],&err))){Log("car snow shader: %s",err?(const char*)err->GetBufferPointer():"?");if(err)err->Release();return false;}
  if(err)err->Release();
 }
 Skin::brew(cc);Hoops::brew(cc);return true;};
 if(direct||Brew::plenty()){phase=compile()?2:4;return program(d);}      // ready made: nothing to wait for
 std::thread([]{Short::guard("shaders",[]{SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);phase=compile()?2:4;});if(phase!=2&&phase!=4)phase=4;}).detach();return false;
}
static void bindGrit(IDirect3DDevice9* d){d->SetTexture(2,fine?fine:tex[2]);d->SetSamplerState(2,D3DSAMP_ADDRESSU,1);d->SetSamplerState(2,D3DSAMP_ADDRESSV,1);d->SetSamplerState(2,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);d->SetSamplerState(2,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);d->SetSamplerState(2,D3DSAMP_MIPFILTER,D3DTEXF_LINEAR);}
// Upright metal is looked at from half a metre: its own picture (makeDrive.py), four times as fine as the one that lies on roofs.
static void bindDrive(IDirect3DDevice9* d){bindGrit(d);if(drive)d->SetTexture(2,drive);}
static void bindDrift(IDirect3DDevice9* d){bindDrive(d);if(drift)d->SetTexture(2,drift);}      // powder: grains and clouds of them, no lines (makeDrift.py)
// X.w is zero for the shared ground shader. For cars c8..11 is local to
// clip, from the actual draw when available. Falling back to CPU doubles
// avoids cancelling kilometres of world translation at the vertex shader.
static bool convertedDepth();
static void carMatrix(IDirect3DDevice9* d,const float* m,P o,P a,P b){
 float k[32];memcpy(k,m,64);
 const float* local=LivePose::projection(o,a,b);
 if(local)memcpy(k+16,local,64);
 else for(int i=0;i<4;i++)for(int j=0;j<4;j++){
  double t=0;for(int q=0;q<4;q++)t+=double(m[i*4+q])*vp[q*4+j];k[16+i*4+j]=float(t);
 }
 // Identical A and B to SceneDepth::take. With official FF we test its
 // converted D24 surface, so reconstruct z from w instead of subtracting
 // two large clip coordinates independently at each vertex.
 k[3]=convertedDepth()?2.f:1.f;
 k[7]=vp[2]*vp[3]+vp[6]*vp[7]+vp[10]*vp[11];k[11]=vp[14]-k[7]*vp[15];
 d->SetVertexShaderConstantF(4,k,8);
}
// FusionFix: after the ground, before the particles. The caller holds the state block and the shared constants.
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back,const std::vector<Draw>& list=queue){
 if(list.empty()||!program(d))return;
 Lamps::bind(d);{float g[4]={T_lamp,T_carred,0,0};d->SetPixelShaderConstantF(7,g,1);}
 d->SetVertexShader(vsh);d->SetPixelShader(body);d->SetTexture(0,grain?grain:tex[2]);bindGrit(d);
 d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);d->SetSamplerState(1,D3DSAMP_ADDRESSU,3);d->SetSamplerState(1,D3DSAMP_ADDRESSV,3);      // the scene must not wrap from the bottom edge to the sky
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 float mode[4]={0.f,1.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);
 d->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 for(auto& q:list){
  if(!q.car->vb||!q.car->ib)continue;
  P v=q.o-f.cam;float front=v.dot(f.dir);
  if(front<-4.8f||fabsf(v.dot(right))>4.6f+1.45f*std::max(front,0.f)||fabsf(v.dot(up))>4.5f+std::max(front,0.f))continue;
  float m[16]={q.a.x,q.a.y,q.a.z,0,q.b.x,q.b.y,q.b.z,0,q.z.x,q.z.y,q.z.z,0,q.o.x,q.o.y,q.o.z,1};
  carMatrix(d,m,q.o,q.a,q.b);d->SetPixelShaderConstantF(4,m,3);auto& c=*q.car;
  const bool both=c.old.vb&&c.old.ib;
  float k[4]={both?(fading<0?-fading:ease(float((LivePose::seconds()-c.swap)/fading))):0.f,0,0,q.air?1.f:0.f};
  // A partially covered solid pixel still writes full depth. Put the powder
  // behind it first so coverage blends against the same surface on both sides.
  auto layers=[&](UINT nv,UINT ni,UINT solid,bool old){
   k[1]=old?-1.f:0.f;d->SetPixelShaderConstantF(2,k,1);
   auto blanket=[&]{
    if(!solid)return;

    d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,nv,0,solid/3);
   };
   auto powder=[&]{
    if(ni<=solid)return;
    if(both&&!old){k[1]=1;d->SetPixelShaderConstantF(2,k,1);}
    d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
    d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,nv,solid,(ni-solid)/3);
    d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);
    if(both&&!old&&T_powderfirst>.5f){k[1]=0;d->SetPixelShaderConstantF(2,k,1);}
   };
   if(T_powderfirst>.5f){powder();blanket();}else{blanket();powder();}
  };
  if(both){d->SetStreamSource(0,c.old.vb,0,36);d->SetIndices(c.old.ib);layers(c.oldV,c.oldI,c.oldSolid,true);}
  d->SetStreamSource(0,c.vb,0,36);d->SetIndices(c.ib);layers(c.nv,c.ni,c.solid,false);
 }
 d->SetTexture(7,nullptr);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
// The ground mesh with real vertex normals, lit exactly like the cars standing on it.
static bool ground(IDirect3DDevice9* d,IDirect3DVertexShader9* back){
 if(!program(d))return false;
 using namespace Snow;static std::vector<Out> v;const size_t n=Snow::verts.size();v.resize(n);
 for(size_t i=0;i<n;i++){
  const Vtx& s=Snow::verts[i];const float g=T_ground;
  v[i]={s.p,{0,0,1e-7f},(s.c&0xff000000)|(DWORD(((s.c>>16)&255)*g)<<16)|(DWORD(((s.c>>8)&255)*g)<<8)|DWORD((s.c&255)*g),s.p.x-256*floorf(f.cam.x/256),s.p.y-256*floorf(f.cam.y/256)};
 }
 for(size_t t=0;t+2<Snow::faces.size();t+=3){
  Out &a=v[Snow::faces[t]],&b=v[Snow::faces[t+1]],&c=v[Snow::faces[t+2]];
  P w=(b.p-a.p).cross(c.p-a.p);if(w.z<0)w=w*-1.f;a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;
 }
 for(auto& o:v)o.n=o.n.unit();
 const float m[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
 d->SetVertexShader(vsh);d->SetPixelShader(psh);d->SetTexture(0,grain?grain:tex[2]);
 d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);
 d->SetVertexShaderConstantF(4,m,4);d->SetPixelShaderConstantF(4,m,2);
 float mode[4]={1.f,1.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);
 d->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,UINT(n),UINT(Snow::faces.size()/3),Snow::faces.data(),D3DFMT_INDEX32,v.data(),sizeof(Out));
 mode[0]=7;d->SetPixelShaderConstantF(1,mode,1);d->SetTexture(0,tex[7]);
 d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);return true;
}
static void report(){Log("car snow and dents: %d pieces waited for their new shape, %d pictures at most; %d times nothing was drawn meanwhile",Stay::bumps,Stay::most,Stay::blank);Stay::bumps=Stay::most=Stay::blank=0;Log("car snow: %u cars, %u drawn, %d rebuilds, %.2f ms each beside the game (field %.2f), worst %.2f; on the game's thread %.3f ms each, worst %.3f (%.3f in the driver's new buffers, %.3f at work, the rest waiting); %.1f MB on the card, %u spare",UINT(cars.size()),UINT(queue.size()),builds,builds?spent/builds:0.,builds?growing/builds:0.,worst,builds?handing/builds:0.,handed,handedMade,handedWork,(cardBytes+rayBytes)/1048576.,UINT(spare.size()));builds=0;spent=worst=growing=handing=handed=0;}
}
