// The snow on the ground: square chunks that stay on the graphics side until something changes them.
// 1 m (footprints), 2, 4, 8, 16, 32 and 64 m wide, out to where the haze closes the street (290 m). The two outer rings never change. A second thread builds them; this thread only uploads.
#include "GroundShade.h"
#include "TrackMap.h"
static void lap(const char*);
namespace Chunks {
using namespace Snow;
#include "Crumbs.h"
#include "Feet.h"
#include "Footings.h"
static double nowMs(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
struct Out{P p,n;DWORD c,m;float u,v,to,s,a,line;};static_assert(sizeof(Out)==56);     // c = r tone, g road dirt, b loose clods, a cover; m = worn lane, wet, packed, light; to = height of the next coarser ring here, minus z
static constexpr int rings=7;static constexpr float reachOut=290.f;static const float split[rings+1]={0,6.5f,10,21,42,84,160,1e6f};
// The same on its way to the card, 40 bytes: the driver keeps what we give it in the game's own 4 GB. Normal without its z, texture place
// only as far as it differs from the place on the map (steep walls), small values as half floats.
struct Slim{P p;short n[2];DWORD c,m;unsigned short to,line,du,dv;float s,a;};static_assert(sizeof(Slim)==40);
static const D3DVERTEXELEMENT9 slimParts[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_SHORT2N,0,D3DDECLUSAGE_NORMAL,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,20,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,1},
 {0,24,D3DDECLTYPE_FLOAT16_4,0,D3DDECLUSAGE_TEXCOORD,0},{0,32,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,1},D3DDECL_END()};
static IDirect3DVertexDeclaration9* slimLayout=nullptr;
static unsigned short half(float x){UINT u;memcpy(&u,&x,4);const UINT g=u>>16&0x8000;const int e=int(u>>23&255)-112;return (unsigned short)(e<=0?g:e>30?g|0x7bff:g|(((u&0x7fffff)+0x1000+(UINT(e)<<23))>>13));}
static float whole(unsigned short h){const int e=h>>10&31;const float v=e?ldexpf(1+(h&1023)/1024.f,e-15):0;return h&0x8000?-v:v;}
static float place(float o){return o-1024*floorf(o/1024);}                                    // where a piece starts within a kilometre, for its textures
static Slim slim(const Out& q,P o){const float k=1/std::max(.001f,q.n.len());return {q.p,{short(q.n.x*k*32767),short(q.n.y*k*32767)},q.c,q.m,half(q.to),half(q.line),half(q.u*2-place(o.x)-q.p.x),half(q.v*2-place(o.y)-q.p.y),q.s,q.a};}
static Out fat(const Slim& q,P o){const float x=q.n[0]/32767.f,y=q.n[1]/32767.f;return {q.p,{x,y,sqrtf(std::max(0.f,1-x*x-y*y))},q.c,q.m,(place(o.x)+q.p.x+whole(q.du))*.5f,(place(o.y)+q.p.y+whole(q.dv))*.5f,whole(q.to),q.s,q.a,whole(q.line)};}
// What of a piece is on the screen: the height of every point in mm; of every second one each way slush, water, wear, dirt, cover, light.
// Kept only where wheels and feet are at work.
struct Look{unsigned char a[6];};static int alike=0,differ[2]={};static double alikeMs=0;static bool nothingNew=false;      // the builder's answer for the piece in hand
struct Pair{IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;UINT v=0,i=0,at=0;};       // at = the frame it was last drawn or written
// Tune words override the INI only while testing. Include them in the
// existing rebuild key so a stationary camera sees the change too.
static bool postEdges(){return T_postedges<0?Land::postedges:T_postedges>.5f;}
static bool pavingGaps(){return T_pavinggaps<0?Land::pavinggaps:T_pavinggaps>.5f;}
static bool hallCuts(){return T_hallcuts<0?Land::hallcuts:T_hallcuts>.5f;}
struct Chunk {float far9=0;
 Pair next;UINT doneV=0,doneT=0;remixapi_MeshHandle halfway=nullptr;bool half=false;                  // on its way to the card, over several frames
 int lv=0,x=0,y=0,n=32;P o={};                         // o = world position of the local origin
 std::atomic<int> state{0};                            // 0 idle, 1 queued, 2 built
 bool dirty=true,ready=false,alive=false;UINT seen=0;float gave=-9,share=1;float depth=-1,built=0,top=0,bottom=0,drift=0,rate=0;UINT serial=0,asked=0;int parcel=-1;double doneAt=0;bool swift=false,split=false,covered=false;float need=0;int cause=0;float since=0,touchedAt=0,touchedLast=0,waits=0;bool byTouch=false;int same=0;std::atomic<float> want{0};double toned=0;float glaze=0,gloom=0,worn[2]={-1,-1};bool road=false;short skin9[81]={};bool hot=false;std::vector<short> tall;std::vector<Look> look;unsigned char water[64]={};      // how much water stands in each eighth
 int margin()const{return lv?6:12;}
P liveO={};float liveTop=0,liveBottom=0;      // of what is drawn: the builder already writes o, top and bottom of the next one
 UINT nv=0,nt=0,liveV=0,liveT=0;bool ragged=false,marked=false,whole=false,liveWhole=false;float laidAt=0,open=0,put=0;
 remixapi_MeshHandle h=nullptr,edge=nullptr;IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;UINT vcap=0,icap=0;
 UINT drawn=0;float liveAt=-9,liveGloom=-1;int roofN=0;std::vector<short> roof;std::vector<BYTE> roofLit;      // for Strips.h: last frame it was drawn in, when what is drawn was built, its surface (quarters of a mm above o, -32768 = bare) and how bright it is
};
static std::unordered_map<uint64_t,Chunk*> all;
// Memory comes from fixed pools and is used again and again: the game has 4 GB of addresses, and thousands of blocks of all sizes
// both filled them and broke them up. Samples = the survey under a piece, kept while wheels and feet work on it. Bedding = its bed
// without anything live. Parcel = a finished piece on its way to the graphics card. All owned by the builder thread but the parcels.
struct Samples{UINT owner=0,used=0;std::vector<float> z,f,lee,kerb,sure,baseZ;std::vector<unsigned char> exact,border,runout,raised,protectedRoad;std::vector<Lanes::Piece> lanes;};static Samples samples[96];
// Twelve of them were too few: with traffic a hundred near pieces take turns, every one was worked out from nothing (6 to 11 ms) and half the pieces round the eye lagged behind the wheels (Snow1044). Packed to 20 bytes a point.
struct Laid{short h,s;float a,way;unsigned char v[8];};static_assert(sizeof(Laid)==20,"");
struct Bedding{UINT owner=0,used=0;float depth=-1,x=0,y=0,roofs=-1;std::vector<Laid> bed;};static Bedding beddings[200];static constexpr size_t bedRoom=24u<<20;static int bedHits=0,bedNew=0;
struct Parcel{int roofN=0;std::vector<short> roof;std::vector<BYTE> roofLit;std::atomic<bool> taken{false};Chunk* whose=nullptr;std::vector<Slim> v;std::vector<unsigned short> t;std::vector<remixapi_HardcodedVertex> rv;std::vector<UINT> ri;UINT part[18][4]={};};      // part = first vertex, count, first index, count
static constexpr int slotsMost=24;static Parcel parcels[slotsMost];static UINT serials=0,useClock=0;static bool pooled=false;static constexpr int widest=(128+1+24)*(128+1+24);
static std::vector<Out> V;static std::vector<unsigned short> T;static std::vector<remixapi_HardcodedVertex> skin[18];static std::vector<UINT> faceOf[18];      // the builder's bench
static int wide=0;      // see size()
static int samplesKept(){return wide||T_samples<.5f?32:96;}      // FusionFix has pieces a quarter as large: three times as many in the same memory. With 32 a street with traffic worked most of them out anew each time. Tune word samples, 0 = 32
template<class S,int N> static S* slot(S(&pool)[N],UINT owner,bool take,int most=N){
 S* old=pool;for(int i=0;i<most;i++){S& p=pool[i];if(p.owner==owner){p.used=++useClock;return &p;}if(p.used<old->used)old=&p;}if(!take)return nullptr;old->owner=owner;old->used=++useClock;return old;}
static void lay(UINT owner,float depth,const std::vector<Bed>& bed,float x,float y){
 // What is farthest from the eye makes room, and what is farther still is not kept. With the least used making room a busy crossing (240 pieces taking turns, room for 106) threw out each bed just before it was asked for again (Snow1046: 27 of 267).
 const size_t need=bed.size();auto away=[&](float X,float Y){return sq(X-f.cam.x)+sq(Y-f.cam.y);};const float mine=away(x,y);Bedding* k=nullptr;
 for(auto& p:beddings)if(p.owner==owner){k=&p;break;}if(!k)for(auto& p:beddings)if(!p.owner){k=&p;break;}
 auto drop=[](Bedding& p){std::vector<Laid>().swap(p.bed);p.owner=0;p.used=0;p.depth=-1;};if(k&&(k->bed.capacity()<need||k->bed.capacity()>need*2))std::vector<Laid>().swap(k->bed);
 for(;;){size_t sum=need;Bedding* old=nullptr;for(auto& p:beddings)if(&p!=k&&p.owner){sum+=p.bed.capacity();if(!old||away(p.x,p.y)>away(old->x,old->y))old=&p;}
  if(k&&sum*sizeof(Laid)<=bedRoom)break;if(!old||away(old->x,old->y)<=mine){if(k)drop(*k);return;}drop(*old);if(!k)k=old;}
 k->owner=owner;k->used=++useClock;k->x=x;k->y=y;
 if(k->bed.capacity()<need)k->bed.reserve(need);k->bed.resize(need);k->depth=depth;k->roofs=T_roofs;auto q=[](float v){return short(std::min(32000.f,std::max(-32000.f,v+(v<0?-.5f:.5f))));};auto b=[](float v){return (unsigned char)(255*sat(v)+.5f);};
 for(size_t i=0;i<need;i++){const Bed& o=bed[i];k->bed[i]={q(o.h*10000),q(o.s*1000),o.a,o.way,{b(o.slush),b(o.wet),b(o.packed),b(o.dirt),b(o.broken),b(o.line),b(o.foot),b(o.rut)}};}
}
static Bed lift(const Laid& o){Bed b;b.h=o.h*.0001f;b.s=o.s*.001f;b.a=o.a;b.way=o.way;const float k=1/255.f;b.slush=o.v[0]*k;b.wet=o.v[1]*k;b.packed=o.v[2]*k;b.dirt=o.v[3]*k;b.broken=o.v[4]*k;b.line=o.v[5]*k;b.foot=o.v[6]*k;b.rut=o.v[7]*k;return b;}
static void pool(){
 if(pooled)return;pooled=true;V.reserve(40000);T.reserve(130000);const int most=samplesKept();for(int i=0;i<most;i++){auto& p=samples[i];for(auto v:{&p.z,&p.f,&p.lee,&p.kerb})v->reserve(most>32?widest/3:widest);}
}
static size_t pooledBytes(int part){size_t s=0;
 if(part==0){for(auto& p:samples)s+=(p.z.capacity()+p.f.capacity()+p.lee.capacity()+p.kerb.capacity()+p.sure.capacity()+p.baseZ.capacity())*4+p.runout.capacity()+p.raised.capacity()+p.protectedRoad.capacity()+p.lanes.capacity()*sizeof(Lanes::Piece);for(auto& p:beddings)s+=p.bed.capacity()*sizeof(Laid);}
 if(part==1)for(auto& p:parcels)s+=p.v.capacity()*sizeof(Slim)+p.t.capacity()*2+p.rv.capacity()*sizeof(remixapi_HardcodedVertex)+p.ri.capacity()*4;
 if(part==0)for(auto& e:all)s+=e.second->tall.capacity()*2+e.second->look.capacity()*sizeof(Look);
 if(part==2){s=V.capacity()*sizeof(Out)+T.capacity()*2;for(int k=0;k<18;k++)s+=skin[k].capacity()*sizeof(remixapi_HardcodedVertex)+faceOf[k].capacity()*4;}return s;}
static std::vector<Chunk*> shown;static int unseen9=0,gone9=0;
static std::deque<Chunk*> jobs;static std::mutex jobGate;static std::condition_variable jobBell;static bool running=false;
static std::atomic<int> dropped{0};static std::atomic<int> finished{0};static int finishedPeak=0,finishedLow=99;static UINT fullShots=0,allShots=0;static double waitSum=0,waitMost=0;static int waitN=0;
// After a cut the builder stood idle half the time (Snow1715: 110 pieces a second at 50 %): a piece goes to the card in three or four slices, three pictures apart, so ten slots were always taken while the
// time for handing over (.24 ms a picture) was hardly used. A slot is a quarter of a megabyte. Remix takes a piece in one or two pictures and its slots are 2 MB each: ten as before.
static std::atomic<int> finishedMost{10};      // built and not handed over yet: as many as there are parcels, then the builder waits for the drawing thread
// Rows of points worked out side by side: the one builder thread was full from walking pace on (Snow1450: 90 % busy, near pieces 2 to 7 s late, so the coarse version stood in the street 20 m ahead of the car).
// The helpers run below normal like the builder and sleep between two pieces; a PC with four cores has none.
static std::atomic<int> nextRow{0},helping{0};static std::atomic<bool> rowFailed{false};static int rowsOf=0,helpers=-1;static void(*rowTask)(void*,int)=nullptr;static void* rowWith=nullptr;static HANDLE rowBell=nullptr,rowsDone=nullptr;
static int crew=99;static std::atomic<bool> late9{false};      // crew: how many of them help with the piece in hand. All where something is missing or late, one less while the way ahead is made in good time, none for a piece that is drawn already and only gets new marks. Tune word crew, 0 = always all
static void rowsRun(){try{for(int i;(i=nextRow++)<rowsOf;)rowTask(rowWith,i);}catch(const std::bad_alloc&){rowFailed=true;nextRow=1<<20;}}
static DWORD WINAPI helper(void*){for(;;){WaitForSingleObject(rowBell,INFINITE);rowsRun();if(--helping==0)SetEvent(rowsDone);}}
template<class F> static void together(int count,F&& task){
 if(helpers<0){helpers=0;rowBell=CreateSemaphoreA(nullptr,0,16,nullptr);rowsDone=CreateEventA(nullptr,FALSE,FALSE,nullptr);SYSTEM_INFO s={};GetSystemInfo(&s);int most=std::max(0,std::min(3,int(s.dwNumberOfProcessors)/2-2));if(const char* e=getenv("SNOWHELP"))most=std::min(7,atoi(e));
  if(rowBell&&rowsDone)for(int k=0;k<most;k++){HANDLE h=CreateThread(nullptr,256<<10,helper,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);if(!h)break;SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);CloseHandle(h);helpers++;}Log("snow ground: %d helpers beside the builder",helpers);}
 typedef typename std::remove_reference<F>::type Task;rowWith=(void*)&task;rowTask=[](void* p,int i){(*(Task*)p)(i);};rowsOf=count;rowFailed=false;nextRow=0;const int hands=std::min(helpers,crew);const bool all9=hands>0&&T_help>.5f;if(all9){helping=hands;ReleaseSemaphore(rowBell,hands,nullptr);}rowsRun();if(all9)WaitForSingleObject(rowsDone,INFINITE);if(rowFailed)throw std::bad_alloc();}
static std::atomic<bool> hurry{false};static bool rush=false;static P along={};static float jumpedAt=-9;static int lateMany=0;static float lateNear=999;      // hurry: pieces with half the samples; rush: no finest ring; along: m/s of the camera
static float pace=0;                                     // how fast the camera travels, m/s
static double slumpMs=0,slumpMost=0;static int slumps=0;static UINT tick=0,shot9=0;static int uploads=0,rebuilt=0,made=0,ups=0;static double upMs=0,upMost=0,spent=0;static double buildMs=0;
// Ray tracer: every piece is a draw for its one busy thread, so there each is twice as wide with the same spacing of its samples.
static float size(int lv){return float(1<<(lv+wide));}
static const float splitWide[rings+1]={0,3.5f,4,12,27,55,88,1e6f};      // wide pieces hand over sooner: half as many of them
// Ray tracer, rxcrisp (tune word, 0 = as before). While driving, rings 0 to 4 had half the points each way: the car, 7 m before the eye, stood on a point every 12 cm, tracks (they lie in the colour of the points) ran into soft
// smears and all of it was built again each time the car slowed down. Now rings 2 to 4 keep their points at any speed, and from 8 m/s ring 2 reaches up to the eye instead of a halved ring 1 of the same spacing. Each ring reaches a little
// further, as its grain does (upload()), so a piece changes some way ahead of the car, and it changes back a sixth further out: an eye that sways or slows down does not switch it to and fro.
static const float splitCrisp[rings+1]={0,3.5f,4,16,34,60,92,1e6f};static bool crispNow=false,flying=false;      // both set once a picture; flying: above 34 m/s the old way, the builder could not follow
static float edgeOf(int lv){return (!wide?split:crispNow?splitCrisp:splitWide)[lv];}
static bool halved(int lv){return hurry&&lv<5&&!(crispNow&&lv>1&&!flying);}
static bool apron=false;static UINT bodyV=0;                                       // corners from here on are hems and crumbs
static bool skinTest=false;static FILE* skinFile=nullptr;static UINT solidTris=0,raggedTris=0,raggedOf[8]={};static double skinMs=0;      // skinTest: the lab counts what the ray tracer would get
static bool rxNow=false,sampledScene=false;static float horizon=.3f;static IDirect3DDevice9* dev=nullptr;
static uint64_t id(int lv,int x,int y){return (uint64_t(lv)<<48)|(uint64_t(UINT(x)&0xffffff)<<24)|(UINT(y)&0xffffff);}
static float gloom=0;static bool gloomFixed=false;                                    // RTX by night, 0 .5 1: see skins()
static bool sunFixed=false;static float sunlight=0;                                // direct sun, 0..1: only when the storm lets it through. sunFixed: the lab sets it
// Fills narrow hollows of the street up to their edge, on the survey's own raster (12.5 cm): at most a metre wide in one direction and 16 cm deep, and at least 30 cm from the kerb. Wider ones, a gutter, a pothole, stay
// hollow, only their upright edge gets its full height one point further in. A = the survey, C = the road as snow sees it; -1e4 = no street.
static constexpr float hollowG=.125f;static constexpr int hollowR=5;
static void leveled(int I0,int J0,int m9,std::vector<float>& A9,std::vector<float>& C9){
 static std::vector<float> B9;const float g=hollowG;const int R9=hollowR;A9.assign(m9*m9,-1e4f);
 for(int j=0;j<m9;j++)for(int i=0;i<m9;i++){float z,f,k;if(Land::read((I0+i)*g+1e-4f,(J0+j)*g+1e-4f,z,f,Land::load,&k)&&f>.02f&&k>.30f)A9[i+j*m9]=z;}
 B9=A9;for(int j=0;j<m9;j++)for(int i=0;i<m9;i++){const int k=i+j*m9;if(A9[k]<-9e3f)continue;float up=A9[k];
  for(int e=0;e<4;e++){const int di=e==1?0:1,dj=e==0?0:e==3?-1:1;float z[2][R9+1];int n[2]={0,0},edge[2]={99,99};
   for(int q=0;q<2;q++)for(int o=1;o<=R9;o++){const int u=i+(q?-o:o)*di,v=j+(q?-o:o)*dj;if(u<0||v<0||u>=m9||v>=m9)break;const float t=A9[u+v*m9];if(t<-9e3f||fabsf(t-A9[k])>.16f)break;z[q][o]=t;n[q]=o;if(edge[q]>o&&t-(o>1?z[q][o-1]:A9[k])>.017f)edge[q]=o;}      // edge = where it goes up by a step on that side
   if(edge[0]>R9||edge[1]>R9)continue;      // only a hollow with a step on both sides, whatever piece of ground it lies in: neighbours agree along their border
   for(int a=1;a<=n[0];a++)for(int b=1;b<=n[1]&&a+b<=9;b++)up=std::max(up,(z[0][a]*b+z[1][b]*a)/(a+b));}          // a straight line from edge to edge: a ramp and a cambered street stay what they are
  {const float d=up-A9[k];B9[k]+=d*std::min(1.f,d/.015f);}}
 C9=B9;for(int j=1;j<m9-1;j++)for(int i=1;i<m9-1;i++){const int k=i+j*m9;if(B9[k]<-9e3f)continue;for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){const float t=B9[k+a+b*m9]-B9[k],back=B9[k-a-b*m9];if(t>.018f&&t<.16f&&back>-9e3f&&fabsf(B9[k]-back)<.35f*t&&(i+2*a>=0&&j+2*b>=0&&i+2*a<m9&&j+2*b<m9&&B9[k+2*a+2*b*m9]>-9e3f&&B9[k+2*a+2*b*m9]-B9[k]<1.45f*t))C9[k]=std::max(C9[k],B9[k]+t);}}      // an edge: level before and behind it, not a ramp
}
// A patch of paving can be much narrower than a single half-metre survey cell.
// Measure its support on the same world lattice in every ring, including a halo
// beyond the chunk. No connected piece is judged by the fraction in one chunk.
static void borderSurvey(Samples& S,float x0,float y0,int w,int M,float step){
 const int n=w-1-2*M;
 // A coarse test only. The actual exclusion below is per point, so two
 // chunks that share a vertex cannot disagree at the edge of the court.
 bool possible=false;
 const int a0=down((x0-1+2319.75f)/8),b0=down((y0-1+1199.75f)/8);
 const int a1=down((x0+n*step+1+2319.75f)/8),b1=down((y0+n*step+1+1199.75f)/8);
 for(int b=b0;b<=b1&&!possible;b++)for(int a=a0;a<=a1;a++){
  const auto* t=Land::load(Land::cell(a,b));
  if(t&&t->edge<1e8f){possible=true;break;}
 }
 if(!possible)return;
 constexpr int R=4;
 const int pad=R+2,g=int(n*step*8)+1+2*pad;
 struct Point{float z,weight;bool covered;};
 static std::vector<Point> grid;
 grid.resize(g*g);
 bool any=false;
 for(int j=0;j<g;j++)for(int i=0;i<g;i++){
  const float x=x0+(i-pad)*.125f,y=y0+(j-pad)*.125f;
  Point& p=grid[i+j*g];p={-1e4f,0,false};
  float f,k;
  if(!Land::read(x,y,p.z,f,Land::load,&k)||f<=.02f)continue;
  p.weight=smooth((f-.14f)*3.5f);
  if(k>=0)continue;
  const int a=down((x+2319.75f)*2),b=down((y+1199.75f)*2);
  const auto* t=Land::load(Land::cell(a>>4,b>>4));
  if(!t||t->edge>1e8f||p.z>=t->edge-2)continue;
  // Below the eave use only replaced corners. From above, a fine sample of
  // pavement can still be metres below the canopy in the coarse survey.
  for(int d:{0,1,17,18}){
   const int h=(a&15)+17*(b&15)+d;
   const float dz=t->z+.01f*(t->q[h]>>4)-p.z;
   if(((t->underRoof[h>>3]>>(h&7)&1)&&fabsf(dz)<.35f)||
      (!t->below&&k>-90&&(t->q[h]&15)&&dz>2.4f&&dz<12.f)){p.covered=true;any=true;break;}
  }
 }
 if(!any)return;
 static std::vector<float> gain;
 gain.assign(g*g,1.f);
 for(int j=R;j<g-R;j++)for(int i=R;i<g-R;i++){
  const int a=i+j*g;const auto& p=grid[a];
  if(!p.covered)continue;
  float sum=0;
  for(int v=-R;v<=R;v++)for(int u=-R;u<=R;u++){
   const auto& q=grid[a+u+v*g];if(fabsf(q.z-p.z)<.30f)sum+=q.weight;
  }
  // Allow six samples beyond the 32 in half a square metre. A straight edge sweeps
  // nine samples per 12.5 cm. Fade over another 30, with a little drift.
  const float x=x0+(i-pad)*.125f,y=y0+(j-pad)*.125f;
  gain[a]=smooth((sum-38-5*noise(x*1.7f,y*1.7f))/30);
 }
 const int extra=std::min(M,int(.125f/step));
 for(int j=M-extra;j<=M+n+extra;j++)for(int i=M-extra;i<=M+n+extra;i++){
  const int k=i+j*w;if(S.kerb[k]>=0||S.f[k]<=.02f)continue;
  const float x=x0+(i-M)*step,y=y0+(j-M)*step;
  if(x>=-144&&x<=-104&&y>=458&&y<=489)continue;
  const float a=pad+(i-M)*step*8,b=pad+(j-M)*step*8;
  const int h=int(a)+int(b)*g;float sum=0,m=0;
  for(int d=0;d<4;d++){
   const int o=h+(d&1)+(d>>1)*g;
   if(fabsf(grid[o].z-S.z[k])>=.30f)continue;
   const float t=(d&1?a-int(a):1-(a-int(a)))*(d&2?b-int(b):1-(b-int(b)));
   sum+=t*gain[o];m+=t;
  }
  if(m>0&&sum<m){
   if(S.border.empty())S.border.assign(w*w,255);
   S.border[k]=BYTE(255*sat(sum/m)+.5f);
  }
 }
}

#include "RoadBorders.h"
static void survey(Chunk& c,Samples& S){
 const float x0=c.x*size(c.lv),y0=c.y*size(c.lv);
 // Finer where something cuts sharp edges into the bed: wheel lanes and plough banks.
 c.road=Lanes::nearby(x0,y0,x0+size(c.lv),y0+size(c.lv),S.lanes);bool kerbed=false;
 for(int j=0;j<=4&&!kerbed;j++)for(int i=0;i<=4;i++){float z,f,k;if(Land::read(x0+i*.25f*size(c.lv),y0+j*.25f*size(c.lv),z,f,Land::load,&k)&&fabsf(k)<1.f+.13f*size(c.lv)){kerbed=true;break;}}
 c.swift=halved(c.lv);c.n=((c.lv==0?64:!c.road&&!(kerbed&&c.lv!=4)?32:64)<<wide)>>int(c.swift);      // at speed half the samples: the builder keeps up, and nobody can look that closely
                             // each ring half as fine as the one inside it, or no two of them meet
 const int M=c.margin();const int w=c.n+1+2*M;const float step=size(c.lv)/c.n;
 S.z.assign(w*w,-1e4f);S.f.assign(w*w,0);S.lee.assign(w*w,0);S.kerb.assign(w*w,-99.f);S.sure.assign(w*w,0.f);S.exact.assign(w*w,0);bool alive=false;float low=1e9f;const float water=Waters::over(x0-1,y0-1,x0+size(c.lv)+1,y0+size(c.lv)+1);
 for(int j=0;j<w;j++)for(int i=0;i<w;i++){
  float x=x0+(i-M)*step,y=y0+(j-M)*step,z,f,kerb,sure=0;
  if(!Land::read(x,y,z,f,Land::load,&kerb,&sure))continue;
  if(z<water+3){const float over=Waters::over(x,y,x,y);if(z<over+3){       // a wall at the water ends the snow at its top; down a flat bank it runs on under the ice
   float hi=z,lo=z;const float g=std::max(.5f,step);bool bank=z>over-.30f;for(int e=0;e<8;e++){float q,r;const float a=e*.7854f;if(!Land::read(x+cosf(a)*.5f,y+sinf(a)*.5f,q,r,Land::load))continue;hi=std::max(hi,q);lo=std::min(lo,q);if(!bank&&g>.5f&&Land::read(x+cosf(a)*g*1.42f,y+sinf(a)*g*1.42f,q,r,Land::load))bank=q>over;bank|=q>over;}
   if(lo<over&&hi-lo>.9f)f*=smooth((z-hi+.42f)*5.f);else if(!bank)f=0;}}          // no snow on the bed of a pond
  const int k=i+j*w;S.z[k]=z;S.f[k]=f;S.kerb[k]=kerb;S.sure[k]=sure;S.exact[k]=Land::exact(x,y);low=std::min(low,z);alive|=f>.02f;
 }
 S.border.clear();S.baseZ.clear();S.runout.clear();S.raised.clear();S.protectedRoad.clear();
 if(alive&&Land::softRoadBorders&&Land::eaves>.5f&&step<=.25f){
#ifdef LAB_BORDER_TIME
  auto startBorder=nowMs();
#endif
  Borders::survey(S,x0,y0,w,M,step);
#ifdef LAB_BORDER_TIME
  labSurveyNs.fetch_add(static_cast<long long>((nowMs()-startBorder)*1e6));labSurveyN++;
#endif
 }
 // Shelter changes over half metres: sample it that far apart.
 {const float g=std::max(.5f,step*2);const int m=int(size(c.lv)/g)+4;static std::vector<float> L;L.assign(m*m,0.f);
  auto known=[](float a,float b,float q){float zz,ff;return Land::read(a,b,zz,ff,Land::load)&&ff>0&&zz-q<1.1f;};
  for(int j=0;j<m;j++)for(int i=0;i<m;i++){float z,f,x=x0+(i-1)*g,y=y0+(j-1)*g;if(Land::read(x,y,z,f,Land::load)&&f>0)L[i+j*m]=shelter(x,y,z,known);}
  for(int j=0;j<w;j++)for(int i=0;i<w;i++)if(S.f[i+j*w]>0){float u=(i-M)*step/g+1,v=(j-M)*step/g+1;u=std::min(std::max(u,0.f),m-1.001f);v=std::min(std::max(v,0.f),m-1.001f);const int a=int(u),b=int(v);u-=a;v-=b;
   const float* q=&L[a+b*m];S.lee[i+j*w]=mix(mix(q[0],q[1],u),mix(q[m],q[m+1],u),v);}
 }
 // A heated house keeps a hand's breadth of ground free along its wall: here more, there none.
 if(c.lv<4&&Wet::warm()){const float g=std::max(.5f,step*2);const int m=int(size(c.lv)/g)+4;static std::vector<float> L,Z;L.assign(m*m,0.f);Z.assign(m*m,1e9f);bool any=false;
  auto house=[&](float a,float b,float q){float zz,ff;return Land::read(a,b,zz,ff,Land::load)?zz-q>2.4f:Waters::over(a,b,a,b)<-1e3f;};
  for(int j=0;j<m;j++)for(int i=0;i<m;i++){float z,f,kerb,x=x0+(i-1)*g,y=y0+(j-1)*g;if(!Land::read(x,y,z,f,Land::load,&kerb))continue;Z[i+j*m]=z;if(f<=0||kerb>-.4f||kerb<-90)continue;      // pavements only: beyond the edge of a roof there is nothing either, and that was taken for a warm wall (bare ragged rims on high roofs)
   const float likes=smooth(noise(x*.047f+12,y*.047f-31)*3.4f-.90f);if(likes<.05f)continue;
   for(int e=0;e<8;e++){const float a=e*.7854f,cx=cosf(a),cy=sinf(a);for(float far1:{.25f,.5f,.75f,1.f})if(house(x+cx*far1,y+cy*far1,z)){L[i+j*m]=std::max(L[i+j*m],(1.25f-far1)*likes);any=true;break;}}}
  if(any)for(int j=0;j<w;j++)for(int i=0;i<w;i++)if(S.f[i+j*w]>0){float u=(i-M)*step/g+1,v=(j-M)*step/g+1;u=std::min(std::max(u,0.f),m-1.001f);v=std::min(std::max(v,0.f),m-1.001f);const int a=int(u),b=int(v);u-=a;v-=b;const float x=x0+(i-M)*step,y=y0+(j-M)*step;
   // Only what lies on the same level counts: the points of the grid behind the wall belong to the house.
   float t=0,sum=0;for(int e=0;e<4;e++){const int o=a+(e&1)+(b+(e>>1))*m;if(fabsf(Z[o]-S.z[i+j*w])>1.2f)continue;const float r=((e&1)?u:1-u)*((e>>1)?v:1-v)+.001f;t+=r*L[o];sum+=r;}if(sum>0)t/=sum;
   if(t>.1f)S.f[i+j*w]*=1-smooth((t-.40f-.55f*(noise(x*1.7f+2,y*1.7f)-.5f)-.12f*(noise(x*6.f,y*6.f+4)-.5f))*4.5f+.3f);}
 }
 // unknown samples take the height of a known neighbour, so the mesh sinks there instead of falling into a hole
 for(int pass=0;pass<w;pass++){bool any=false;
  for(int j=0;j<w;j++)for(int i=0;i<w;i++)if(S.z[i+j*w]<-9e3f){
   float s=0;int m=0;for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){int u=i+a,v=j+b;if(u>=0&&v>=0&&u<w&&v<w&&S.z[u+v*w]>-9e3f){s+=S.z[u+v*w];m++;}}
   if(m){S.z[i+j*w]=s/m;any=true;}}
  if(!any)break;}
 // A sunken patch of road has upright edges, the survey (a point every 12.5 cm) makes a slope of them: the upper edge stood 4 cm above it and looked out of the snow, green in FusionFix and white
 // under Remix (-50.7 -212.5: 45 cm wide, 2 m long, 10 cm deep, read from the drawn road). Snow lies across such a hollow, level with its edge. Only where the street has a step at all.
 if(step<.26f&&T_oldground<.5f&&c.road){
  {const float g=hollowG;const int I0=int(floorf((x0-M*step)/g))-hollowR-1,J0=int(floorf((y0-M*step)/g))-hollowR-1,m9=int(ceilf((w-1)*step/g))+2*hollowR+4;static std::vector<float> A9,C9;leveled(I0,J0,m9,A9,C9);
   for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;if(S.kerb[k]<=.3f||S.z[k]<-9e3f)continue;const float u=(x0+(i-M)*step)/g-I0,v=(y0+(j-M)*step)/g-J0;const int a=int(u),b=int(v),q=a+b*m9;if(a<0||b<0||a+1>=m9||b+1>=m9)continue;
    const float z4[4]={C9[q],C9[q+1],C9[q+m9],C9[q+m9+1]};if(std::min(std::min(z4[0],z4[1]),std::min(z4[2],z4[3]))<-9e3f)continue;const float z=mix(mix(z4[0],z4[1],u-a),mix(z4[2],z4[3],u-a),v-b);if(z>S.z[k]&&z<S.z[k]+.17f)S.z[k]=z;}}}
 // The survey counts in whole centimetres: its small steps (tile edges, slopes) would lie across a street as fine lines.
 if(step<.13f){const int g=std::max(1,int(.0625f/step+.5f));static std::vector<float> Z;
  for(int pass=0;pass<std::min(3,M/g);pass++){Z=S.z;
   for(int j=0;j<w;j++)for(int i=0;i<w;i++){const float q=Z[i+j*w];if(q<-9e3f)continue;float s=2*q,m=2;
    for(int e=0;e<4;e++){const int u=i+(e==0?g:e==1?-g:0),v=j+(e==2?g:e==3?-g:0);if(u<0||v<0||u>=w||v>=w)continue;const float t=Z[u+v*w];if(fabsf(t-q)<.022f){s+=t;m++;}}
    S.z[i+j*w]=s/m;}}}
 // A kerb that runs slantwise across the survey's lattice of an eighth of a metre came out as a staircase, three or four points along and one across, and the snow over it as a rope of dimples
 // (1473 -478, Snow1044, Snow1046). So the points where the height changes from street to pavement are put on the line they have in common, and the step is laid along that. All of it on the
 // survey's own lattice and half a metre beyond the piece: two pieces side by side, and two rings, get the same line.
 static const bool line9=!getenv("SNOW_LAXKERB");if(line9&&step<.13f){static constexpr float g=.125f;const int I0=int(floorf((x0-M*step-1.25f)/g)),J0=int(floorf((y0-M*step-1.25f)/g)),m9=int(ceilf(((w-1)*step+2.5f)/g))+2;static std::vector<float> Z9;Z9.assign(m9*m9,-1e4f);
  for(int j=0;j<m9;j++)for(int i=0;i<m9;i++){float z,f,k;if(Land::read((I0+i)*g+1e-4f,(J0+j)*g+1e-4f,z,f,Land::load,&k)&&f>.02f)Z9[i+j*m9]=z;}
  static std::vector<float> mid9;mid9.assign(m9*m9,1e9f);for(int j=2;j<m9-2;j++)for(int i=2;i<m9-2;i++){const int k=i+j*m9;if(Z9[k]<-9e3f)continue;float lo=Z9[k],hi=lo;for(int o:{-2,-1,1,2})for(int d:{1,m9}){const float q=Z9[k+o*d];if(q<-9e3f)continue;lo=std::min(lo,q);hi=std::max(hi,q);}if(hi-lo>.075f&&hi-lo<.34f)mid9[k]=.5f*(lo+hi);}
  struct Stone{float x,y,ux,uy,nx,ny;bool good;float mid,near9;};static std::vector<Stone> stones;stones.clear();      // u: up the step, as first seen; n: the same across the common line
  for(int j=2;j<m9-2;j++)for(int i=2;i<m9-2;i++)for(int e=0;e<2;e++){const int k=i+j*m9,o=k+(e?m9:1);if(mid9[k]>1e8f||mid9[o]>1e8f||fabsf(Z9[o]-Z9[k])<.035f)continue;const float a=Z9[k]-mid9[k],c9=Z9[o]-mid9[o];if((a<0)==(c9<0))continue;const float t=a/(a-c9),up=c9>a?1.f:-1.f;stones.push_back({(I0+i+(e?0:t))*g,(J0+j+(e?t:0))*g,e?0:up,e?up:0,0,0,false,0,0});}
  if(stones.size()>3&&stones.size()<900){static std::vector<Stone> calm9;calm9=stones;
   for(auto& q:calm9){double n9=0,X=0,Y=0,XX=0,XY=0,YY=0,ux=0,uy=0;for(auto& o:stones){const float ex=o.x-q.x,ey=o.y-q.y,r=ex*ex+ey*ey;if(r>.30f)continue;const double a=1-r/.30;n9+=a;X+=a*ex;Y+=a*ey;XX+=a*ex*ex;XY+=a*ex*ey;YY+=a*ey*ey;ux+=a*o.ux;uy+=a*o.uy;}if(n9<2.2)continue;
    X/=n9;Y/=n9;XX=XX/n9-X*X;XY=XY/n9-X*Y;YY=YY/n9-Y*Y;const double h=.5*atan2(2*XY,XX-YY),cx=cos(h),cy=sin(h),wide=XX*cy*cy-2*XY*cx*cy+YY*cx*cx,longs=XX*cx*cx+2*XY*cx*cy+YY*cy*cy;if(wide>.0034||longs<.012)continue;      // a corner is no line
    double nx=-cy,ny=cx;if(nx*ux+ny*uy<0){nx=-nx;ny=-ny;}const double off=X*nx+Y*ny;if(fabs(off)>.10)continue;q.x+=float(nx*off);q.y+=float(ny*off);q.nx=float(nx);q.ny=float(ny);
    // One step alone, level ground below it and above it: no stairs, no planter, no single odd point.
    float z9[4],f,c9;q.good=std::min(fabs(nx),fabs(ny))>.05;static const float at9[4]={-.46f,-.25f,.25f,.46f};for(int e=0;e<4&&q.good;e++)q.good=Land::read(q.x+q.nx*at9[e],q.y+q.ny*at9[e],z9[e],f,Land::load,&c9)&&f>.02f;
    q.good=q.good&&fabsf(z9[0]-z9[1])<.055f&&fabsf(z9[2]-z9[3])<.055f&&z9[2]-z9[1]>.05f&&z9[2]-z9[1]<.34f;
    if(q.good){float z,k9=9;Land::read(q.x,q.y,z,f,Land::load,&k9);q.near9=fabsf(k9);}}
   // It fades out towards the ends of a stretch, or the bank closes round them in a loop.
   for(auto& q:calm9)if(q.good){float before=0,after=0,apart=0,n7=0;for(auto& o:calm9)if(o.good){const float ex=o.x-q.x,ey=o.y-q.y,l=ey*q.nx-ex*q.ny;if(ex*ex+ey*ey>.49f||fabsf(ex*q.nx+ey*q.ny)>.12f)continue;apart+=std::min(o.near9,1.f);n7++;if(l>.03f)after=std::max(after,l);else if(l<-.03f)before=std::max(before,-l);}q.mid=smooth((std::min(before,after)-.10f)/.42f);q.ux=n7>0?smooth((.36f-apart/n7)/.14f):0;}      // ux from here on: how far the bank may follow; in a rounded corner the half metres lie beside the stone, and it would get a second bank
   static std::vector<float> sum9,far9,gx9,gy9,mid7,near7;sum9.assign(w*w,0.f);mid7.assign(w*w,0.f);near7.assign(w*w,0.f);far9.assign(w*w,0.f);gx9.assign(w*w,0.f);gy9.assign(w*w,0.f);const int rad=int(.36f/step)+1;
   for(auto& q:calm9){if(!q.good)continue;const int ci=int((q.x-x0)/step+M+.5f),cj=int((q.y-y0)/step+M+.5f);for(int j=std::max(0,cj-rad);j<=std::min(w-1,cj+rad);j++)for(int i=std::max(0,ci-rad);i<=std::min(w-1,ci+rad);i++){const float ex=x0+(i-M)*step-q.x,ey=y0+(j-M)*step-q.y,r=ex*ex+ey*ey;if(r>.13f)continue;const float a=sq(1-r/.13f)+1e-5f;const int k=i+j*w;sum9[k]+=a;mid7[k]+=a*q.mid;near7[k]+=a*q.ux;far9[k]+=a*(ex*q.nx+ey*q.ny);gx9[k]+=a*q.nx;gy9[k]+=a*q.ny;}}
   for(int k=0;k<w*w;k++){if(sum9[k]<.004f||S.f[k]<=.02f)continue;const float d=far9[k]/sum9[k],l=sqrtf(sq(gx9[k])+sq(gy9[k]));if(fabsf(d)>.34f||l<.8f*sum9[k])continue;const float nx=gx9[k]/l,ny=gy9[k]/l,x=x0+(k%w-M)*step,y=y0+(k/w-M)*step;static constexpr float R=.24f;
    const float slant=std::min(fabsf(nx),fabsf(ny)),on=sat(sum9[k]*6)*mid7[k]/sum9[k]*smooth((slant-.05f)/.07f);if(on<=0)continue;      // along the lattice nothing is wrong
    if(fabsf(d)<R){float lo,hi,f,c9;if(Land::read(x-nx*(d+R),y-ny*(d+R),lo,f,Land::load,&c9)&&f>.02f&&Land::read(x+nx*(R-d),y+ny*(R-d),hi,f,Land::load,&c9)&&f>.02f&&hi-lo>.05f&&hi-lo<.36f)S.z[k]=mix(S.z[k],mix(lo,hi,smooth((d+.18f)/.30f)),on);}
    if(fabsf(S.kerb[k])<1.f)S.kerb[k]=mix(S.kerb[k],-d,on*near7[k]/sum9[k]*smooth((slant-.09f)/.10f)*smooth((.34f-fabsf(d))/.16f));}}}
 // The normal survey can reclassify the kerb. Never move a taper
 // across it, even when an adjacent sample has changed sides.
 if(!S.border.empty())for(int k=0;k<w*w;k++)if(S.f[k]<=.02f||S.kerb[k]>=0)S.border[k]=255;
 if(!S.runout.empty())for(int k=0;k<w*w;k++)if(S.f[k]<=.02f||S.kerb[k]<=0)S.runout[k]=255;
 if(!Land::softRoadBorders&&alive&&Land::softBorders&&Land::eaves>.5f&&step<=.25f)borderSurvey(S,x0,y0,w,M,step);
 c.o={x0,y0,alive?low:0};c.alive=alive;
}
// Under a roof, a bridge or the elevated railway the snow is only what the wind and the wheels carry in. The survey says how much (its rest class falls with the way in); drawn as an ever thinner
// layer that was still white to its last centimetre, and there it ended as a sheet with a straight edge (Snow1138). So it frays: tongues, then patches, then nothing.
static float frayed(float x,float y,float f){
 const float t=f/.64f,n=.52f*noise(x*.47f+3,y*.47f-11)+.31f*noise(x*1.6f-7,y*1.6f+5)+.17f*noise(x*5.1f,y*5.1f+19);
 return smooth((1.55f*t-.92f*n)*1.7f)*(.35f+.65f*t);}
// On a road that runs in under a roof nothing frays: the snow gets thinner evenly to nothing, white, then a grey film the wheels carry in, then the road. No step at its end and no islands.
// inner: 1 in the open .. 0 where nothing comes in. The ray tracer's sheet of asphalt (Floors.h) follows the same height and covers the end.
static float inner(float f){return sat(f/.70f);}static float thinner(float t){return powf(t,1.2f);}
struct Sole{float x,y,dx,dy,side,load;};
// Ray tracer: every triangle has one opaque material, the topmost that covers it completely. Only where two meet does a second one
// lie over it with a mask that eats a ragged edge. skin 0..7 opaque, 8..15 masked: bed, trodden, rolled, soaked, clods, slush in three stages. 16 = the open water of a slush lake, 17 = single crystals.
// Beyond 21 m the finer kinds are colour only, beyond 84 m everything is (slush too: it used to go at 42 m, which drew an edge across the road).
// By night the lamps hang high and close together and the street came out as one flat colour. A camera at night is set for contrast: the same
// relief then turns its slopes twice as far towards or away from a lamp or a headlight, hollows and ruts are darker, wet ones most of all.
// How far a place is rolled by wheels, 0..1, for the ray tracer: lanes of the street and fresh tracks alike, softened over about 8 cm, so the grey of a track fades into the snow beside it.
// A fresh track had no such share: it lay white across the older grey ones and cut them into bars (Snow1045). walked = where people walk: worn by feet, no wheel's grey.
static std::vector<float> rolled9,walked9,shade9,lane9s;      // lane9s = share of the street's lanes, smoothed before anything asks whether it is a track or not: the raw one drew a saw along every rut
static void rolling(const std::vector<Bed>& bed,int w,int M,float step,int lv,bool roadMaps,float x0,float y0,const std::vector<float>& top){
 // Under snow clouds the light comes from everywhere, and what the snow is shaped like was gone in white (Snow1047). So the colour carries a little of it: the side turned to the bright part of
 // the sky (the key light of lit() and of the FusionFix shaders) a shade lighter, the other side and every hollow darker. By night lamps do that themselves.
 shade9.assign(w*w,1.f);if(T_rxrel>.01f&&lv<5){const float turn=.30f*T_rxrel*(1-gloom),deep=.42f*T_rxrel*(1-.55f*gloom);int o9[3],used=0;for(float reach:{.045f,.14f,.36f}){const int o=std::min(std::max(1,M-3),std::max(1,int(reach/step+.5f)));if(!used||o9[used-1]!=o)o9[used++]=o;}
  for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;const float z=top[k];float side=0,low9=0;int m=0;
   for(int e=0;e<used;e++){const int o=o9[e];if(i<o||j<o||i>=w-o||j>=w-o)continue;const float r=o*step,a=top[k-o]-z,b=top[k+o]-z,c=top[k-o*w]-z,d=top[k+o*w]-z,most=.10f+.8f*r;if(std::max(std::max(fabsf(a),fabsf(b)),std::max(fabsf(c),fabsf(d)))>most)continue;      // a wall or a rim is no slope of the snow
    side+=((b-a)*.594f-(d-c)*.804f)/(2*r);low9+=(a+b+c+d)/(4*r);m++;}
   if(m)shade9[k]=std::min(1.045f,std::max(.80f,1+turn*std::min(.45f,std::max(-.45f,side/m))-deep*std::min(.40f,std::max(-.12f,low9/m))));}}
 rolled9.resize(w*w);walked9.resize(w*w);const float gain=roadMaps?lv<3?3.2f:lv<4?4.4f:lv<5?3.2f:2.9f:14.f;      // the wide pieces as bright as the fine ones on the mean (6 made them 15 of 255 darker: a line across the road where one came late)
 
 lane9s.resize(w*w);static std::vector<float> press9;press9.resize(w*w);for(int k=0;k<w*w;k++){const Bed& b=bed[k];walked9[k]=b.foot;lane9s[k]=b.line;press9[k]=b.packed*(1-sat(b.foot*1.6f));}
 static std::vector<float> row;auto mean=[&](std::vector<float>& f,float reach,int passes){const int g=lv<3?std::min(M,int(reach/step+.5f)):0;if(g<1)return;
  for(int pass=0;pass<passes;pass++)for(int way=0;way<2;way++){row=f;const int d=way?w:1;      // a running mean, along and across
   for(int l=0;l<w;l++){const int o=way?l:l*w;float sum=0;int m=0;for(int i=0;i<g;i++){sum+=row[o+i*d];m++;}
    for(int i=0;i<w;i++){if(i+g<w){sum+=row[o+(i+g)*d];m++;}if(i-g-1>=0){sum-=row[o+(i-g-1)*d];m--;}f[o+i*d]=sum/m;}}}};
 mean(lane9s,.050f,2);mean(press9,.030f,2);for(int k=0;k<w*w;k++)rolled9[k]=std::max(sat(lane9s[k]*gain-.55f),.9f*sat(press9[k]*1.8f-.70f));mean(rolled9,.025f,1);
 // The floor is never one flat grey: snow left standing, worn stripes, hand to metre wide.
 for(int j=0;j<w;j++)for(int i=0;i<w;i++){float& q=rolled9[i+j*w];if(q<.01f)continue;const float x=x0+(i-M)*step,y=y0+(j-M)*step;q*=.55f+.50f*noise(x*1.1f+3,y*1.1f-8)+(lv<3?.45f*noise(x*5.3f-6,y*5.3f+2):.225f);}
}
// test word relief: how much steeper the slopes look by night, .9 = as built. It was .9, on top of coarse maps: white scales on mud (Snow1544 s33). See tools/winter/calmPacked.py for the maps.
#include "RxRim.h"
static void skins(Chunk& c,float step){
 const bool roadMaps=GroundShade::roadSurface();
 const float dusk=c.lv<5?c.gloom*(c.lv<3?1.f:c.lv<4?.65f:.3f):0,rut9=std::min(.6f,.15f*T_rxrut*(1-.6f*c.gloom)),relief9=T_relief>=0?T_relief:.15f,turn9=std::max(relief9*dusk,.45f*T_rxrut*(c.lv<4?1.f:.6f));
 static std::vector<int> seat[32];for(auto& s:seat)s.assign(V.size(),-1);
 static const float up[8]={0,0,0,0,.002f,.0024f,.0028f,.0032f};const int lv=c.lv;      // only what lies over another layer is lifted: kinds that meet at a line would gape there
 static const float g3=getenv("G3")?float(atof(getenv("G3"))):4.4f,g4=getenv("G4")?float(atof(getenv("G4"))):6.f;const float lane9=lv<3?3.2f:lv<4?g3:g4;
 const int M9=c.margin(),w9=c.n+1+2*M9;auto place9=[&](const Out& v){return std::max(0,std::min(w9-1,int(v.p.x/step+M9+.5f)))+w9*std::max(0,std::min(w9-1,int(v.p.y/step+M9+.5f)));};
 // The last partial triangle may fail the lane UV test. It is still road
 // brine at the same strength, or alternating triangles get opaque slush.
 auto weigh=[&](const Out& v,bool lane,float* w){const float line9=v.line<-.5f?v.line:lane9s[place9(v)];
  const float runs=lane&&lv<3?smooth((v.n.z/std::max(.01f,v.n.len())-.88f)*9.f):1.f,t0=((v.m>>16)&255)/255.f*runs,t=roadMaps&&(lane||v.to<-.5f)?std::max(0.f,(t0-.24f)*1.30f):t0,wet=((v.m>>8)&255)/255.f,pk=(v.m&255)/255.f;w[0]=(v.c>>24)/255.f;for(int k=1;k<8;k++)w[k]=0;if(v.line<-.5f){w[1]=1;return;}if(w[0]<.5f||lv>3)return;      // from ring 4 on the slush is colour: its masks had the teeth of the grid there
  const float crushed=smooth((v.c&255)/255.f*3.4f-.30f);  if(lv<4){w[2]=!lane?0.f:roadMaps?sat(line9*lane9-.55f):sat(line9*14-.55f);w[1]=(lane||v.to<-.5f)&&roadMaps?0.f:std::max(crushed,lane?0.f:sat(pk*2.4f-.55f)*(1-w[2]));w[3]=lane||v.to<-.5f?0.f:smooth(wet*2.6f-.65f);}
  w[5]=smooth((t-.06f)*7.f);w[6]=smooth((t-.36f)*4.6f);w[7]=smooth((t-.72f)*5.f);};
 bool bloody=false;if(lv<4)for(auto& s:stains)if(s.r>0&&s.p.x+s.r>c.o.x&&s.p.x-s.r<c.o.x+size(lv)&&s.p.y+s.r>c.o.y&&s.p.y-s.r<c.o.y+size(lv)&&shows(s)>.01f)bloody=true;
 auto clean=[&](const Out& v,int k,float w,bool mask){const int at9=place9(v);const float share9=v.line<-.5f?0.f:rolled9[at9],feet9=walked9[at9],line9=v.line<-.5f?v.line:lane9s[at9],even9=v.line<-.5f?0.f:c.gloom*sat(feet9*2.2f);      // even9: where people walk the snow is as bright as beside it by night, only its prints show; a few hundredths darker looked like clouds on the ground
  const float dirt=(1-.85f*even9)*((v.c>>8)&255)/255.f*(roadMaps&&v.line>-.5f?.45f:1.f),wet=((v.m>>8)&255)/255.f*(roadMaps&&v.line>-.5f?.6f:1.f),trod=(1-even9)*std::max(sat((v.m&255)/255.f*1.5f-.12f),sat(v.line*1.5f-.1f)),tone0=std::min(1.f,((v.c>>16)&255)/255.f/(1-.07f*even9*(v.m&255)/255.f)),ref=.955f*T_ground,tone=(dusk>0?std::min(1.f,(1+.08f*dusk)*ref*std::max(powf(std::max(.05f,tone0/ref),1+1.2f*dusk*(1-.8f*feet9)),(1-.15f*dusk)*tone0/ref)):tone0)*(v.line<-.5f?1.f:1-(.07f+.12f*dusk*(1-.9f*feet9))*trod);float a=1;
  if(mask)a=k==0?w:k==1||k==2||k==3?std::min(1.f,w):w<=.004f?0.f:k==4?std::min(1.f,.25f/std::max(.25f,1-w)):std::min(1.f,.25f/(.26f+.74f*(1-sat(w))));
  if(k>4){const float d=dirt*.3f,X9=c.o.x+v.p.x,Y9=c.o.y+v.p.y,blot=roadMaps?mix(.90f,1.f,smooth((.62f*noise(X9*.47f+7,Y9*.47f+7)+.38f*noise(X9*1.9f-3,Y9*1.9f-3))*1.8f-.40f)):1.f,e=(1-.30f*dusk)*blot;     // metres wide: drier here, soaked there
   return col(e*(1-.12f*d),e*(1-.18f*d),e*(1-.25f*d),a);}
  const float g=k==4?1.13f:k==2&&!roadMaps?1.17f:1.f,m=(k==4?wet*.4f:wet)*(1+.8f*dusk);P q={mix(tone,.500f*tone,dirt)*g*(1-.170f*m),mix(tone,.475f*tone,dirt)*g*(1-.145f*m),mix(tone,.450f*tone,dirt)*g*(1-.110f*m)};
  if(k==2||(roadMaps&&k<4&&v.line>-.5f)){const float least=(roadMaps?k==2?.90f:.97f:.70f)*T_ground*g,had=(q.x+q.y+q.z)/3;if(had<least)q=q*(1+.8f*(least/std::max(.05f,had)-1));}     // snow left standing in a rut is lighter than the rut, at night too: it lay there like lumps of tar
  // Past the last piece with relief a track goes on as a soft grey line (its share stands where near pieces keep the crumbs), else all tracks end at one line across the road.
  // A rolled lane fades out at its sides: bed and lane meet at one tone where the picture changes, else single prints lie there like stamps.
  if(lv<4&&roadMaps&&k<4&&line9>.02f){const float roll=sat(line9*lane9-.55f);q=q*(k==2?mix(1.107f,1.f,roll):mix(1.f,.903f,roll));}
  // By day the light comes from everywhere and a white track in white snow could not be read at 20 m (Snow1146). The snow keeps its white, the rolled floor of a track is a soft grey:
  // one figure for all rings and kinds, by the share of the track alone, so nothing shows where they meet.
  if(rut9>0&&k<5&&share9>.004f)q=q*(1-(k==4?.4f:1.f)*rut9*share9);
  if(k<5&&v.line>-.5f)q=q*shade9[at9];
  if(lv>2)q=q*(1-(lv<4?.05f:lv<5?.12f:.11f)*(v.c&255)/255.f);
  // From 27 m on one bed carries all kinds: rolled lanes and thin slush are the mean of their pictures against that of the bed, by the same shares as nearer, so no line shows where the pieces change.
  if(lv>3&&roadMaps&&k<4&&line9>.02f){static const float thin[3]={1.10f,1.04f,1.f};const float roll=sat(line9*lane9-.55f),t=std::max(0.f,(((v.m>>16)&255)/255.f-.24f)*1.30f);
   float g9=mix(1.f,.90f,roll);for(int i=0;i<3;i++)g9=mix(g9,thin[i],smooth(i==0?(t-.06f)*7.f:i==1?(t-.36f)*4.6f:(t-.72f)*5.f));return col(q.x*g9,q.y*g9,q.z*g9,a);}
  if(lv<5)return col(q.x,q.y,q.z,a);
  // Beyond 84 m the three stages of slush are colour only: the mean of each texture against that of the bed, by the same shares as nearer.
  static const float mean3[3][3]={{.629f,.645f,.662f},{.437f,.450f,.464f},{.179f,.177f,.173f}};const float t=((v.m>>16)&255)/255.f,s3[3]={smooth((t-.06f)*7.f),smooth((t-.36f)*4.6f),smooth((t-.72f)*5.f)};
  for(int i=0;i<3;i++){q.x=mix(q.x,mean3[i][0],s3[i]);q.y=mix(q.y,mean3[i][1],s3[i]);q.z=mix(q.z,mean3[i][2],s3[i]);}return col(q.x,q.y,q.z,a);};
 auto paint=[&](const Out& v,int k,float w,bool mask){DWORD p=clean(v,k,w,mask);if(v.to<-.5f)p=RxRim::tint(p,v.to+2);if(!bloody)return p;
  float core;const float red=bloodAt(c.o.x+v.p.x,c.o.y+v.p.y,c.o.z+v.p.z,core);if(red<.01f)return p;const float r=((p>>16)&255)/255.f,g=((p>>8)&255)/255.f,b=(p&255)/255.f;
  return col(r*mix(mix(1,.80f,red),.44f,core),g*mix(mix(1,.21f,red),.09f,core),b*mix(mix(1,.20f,red),.09f,core),(p>>24)/255.f);};
 // lane describes the UVs of a triangle. A wheel or a strip end can put
 // the same vertex on two different triangles and even two materials.
 // At night keep the calm normal on that lane vertex on both pieces.
 const bool joinLight=T_rxnightjoin>.5f&&c.gloom>0;
 auto add=[&](int s,int k,const unsigned short* i,const float (*w)[8],bool mask,bool lane){
  const bool on=lane&&k>4;                                  // slush in a lane is drawn out along it
  for(int e=0;e<3;e++){int& at=seat[s+(on?16:0)][i[e]];
   if(at<0){at=int(skin[s].size());skin[s].push_back(remixapi_HardcodedVertex{});auto& q=skin[s].back();const Out& v=V[i[e]];memcpy(q.position,&v.p,12);if(lv<2)q.position[2]+=up[k];{P nn=v.n;if(turn9>0&&v.line>-.5f){nn=nn.unit();const float g=T_rxcalm>.5f&&roadMaps&&nn.z>.88f&&(joinLight?v.line>.02f:lane||k==2)?mix(1.f,.38f,c.gloom):1+turn9*smooth((nn.z-.55f)*3.5f);nn=P{nn.x*g,nn.y*g,nn.z}.unit();}memcpy(q.normal,&nn,12);}
    if(k==2){q.texcoord[0]=v.s*(roadMaps?.25f:.5f);q.texcoord[1]=v.a*.125f;}else if(on&&!roadMaps){q.texcoord[0]=v.s*1.25f;q.texcoord[1]=v.a*.125f;}else{const float z=s==16?.5f:k>4?(roadMaps?.5f:1.5625f):1.f;q.texcoord[0]=v.u*z;q.texcoord[1]=v.v*z;}
    q.color=paint(v,k,w[e][k],mask);}
   faceOf[s].push_back(UINT(at));}};
 for(size_t t=0;t+2<T.size();t+=3){
  const unsigned short* i=&T[t];const Out *A=&V[i[0]],*B=&V[i[1]],*C=&V[i[2]];float w[3][8];
  const bool lane=std::min(std::min(A->line,B->line),C->line)>.02f&&std::max(fabsf(A->s-B->s),std::max(fabsf(A->s-C->s),fabsf(B->s-C->s)))<3*step&&(!(T_rxjoin>.5f&&roadMaps)||std::max(fabsf(A->a-B->a),std::max(fabsf(A->a-C->a),fabsf(B->a-C->a)))<3*step);
  weigh(*A,lane,w[0]);weigh(*B,lane,w[1]);weigh(*C,lane,w[2]);
  // Kinds of snow differ in grain only and may meet at a line; water, clods and the end of the snow need the mask, and only close by.
  float mean[8],least[8];for(int k=0;k<8;k++){mean[k]=(w[0][k]+w[1][k]+w[2][k])/3;least[k]=std::min(std::min(w[0][k],w[1][k]),w[2][k]);}
  int base=-1;for(int k=7;k>=0&&base<0;k--)if(lv>2||(k>0&&k<4)?mean[k]>.5f:least[k]>(k?.90f:.97f))base=k;
  auto open=[](const Out* q){return ((q->m>>16)&255)>232&&((q->c>>8)&255)>88;};                        // deep, brown, and nothing swims on it
  const int own=base==7&&open(A)&&open(B)&&open(C)?16:base;const bool along=lane&&own<16;
  if(lv>2){if(base>=0)add(own,base,i,w,false,along);continue;}
  if(lv==2&&base<0&&std::min(std::min(w[0][0],w[1][0]),w[2][0])>.97f){for(int k=7;k>0&&base<0;k--)if(mean[k]>.5f)base=k;add(std::max(base,0),std::max(base,0),i,w,false,lane);continue;}   // the mask for slush only at the feet
  if(base>=0)add(own,base,i,w,false,along);else add(8,0,i,w,true,lane);
  for(int k=std::max(base+1,4);k<8&&lv<2;k++)if(std::max(std::max(w[0][k],w[1][k]),w[2][k])>.08f)add(8+k,k,i,w,true,lane);
 }
}
static double lap[7]={},lapAt=0;static void mark(int k){const double t=nowMs();lap[k]+=t-lapAt;lapAt=t;}      // where the builder spends its time: samples, bed, marks, relief, surface, skins, parcel
// what every piece must have been built with: one number for all words that change its look (build() and fresh() used to carry a copy each)
// What the pieces were laid with. Another value: laid again, also under a camera that stands still. The switches have a bit each, far above
// the values before them, one list for asking and for building.
static double tone(){const bool rx=rxNow||skinTest;UINT on=0;for(bool b:{!rx&&T_banklap>.5f,T_softruts>.5f,rx&&T_rxrim>.5f,rx&&T_rxnightjoin>.5f,postEdges(),pavingGaps(),hallCuts()})on=2*on+b;
 return 1048576.*on+(T_rxrut+10*T_ground+100*T_rxrel+1000*T_roofs+10000*(T_nightflat+10*T_nightglow)+5000*(T_rxlamp>.5f)+4*(T_grain>.5f)+.25f*T_rxgrain+.5f*T_rxspeck);}
static void build(Chunk& c){
 const double began=nowMs();lapAt=began;
 Samples* held=slot(samples,c.serial,false,samplesKept());if(!held||c.swift!=halved(c.lv)){held=held?held:slot(samples,c.serial,true,samplesKept());survey(c,*held);}Samples& S=*held;
 mark(0);
 V.clear();T.clear();for(int s=0;s<18;s++){skin[s].clear();faceOf[s].clear();}c.depth=amount;c.built=now;c.laidAt=laid;c.gloom=rxNow||skinTest?gloom:0;c.toned=tone();memset(c.water,0,sizeof(c.water));
 if(!c.alive){
  c.nv=c.nt=0;
  // Empty results also consume one finished slot. If the camera leaves
  // before upload, deliver() can reclaim only results attached to parcels.
  if(T_snowparcel>.5f){
   nothingNew=false;
   for(int k=0;k<finishedMost;k++)if(!parcels[k].taken){
    Parcel& p=parcels[k];c.parcel=k;p.roofN=0;p.whose=&c;p.taken=true;break;
   }
  }
  return;
 }
 const int M=c.margin();const int n=c.n,w=n+1+2*M;const float step=size(c.lv)/n,x0=c.x*size(c.lv),y0=c.y*size(c.lv),depth=amount;
 static std::vector<float> H,fade,wet,melt,press;static std::vector<Bed> bed;H.assign(w*w,0);bed.assign(w*w,Bed{});fade.assign(w*w,0);wet.assign(w*w,0);melt.assign(w*w,0);press.assign(w*w,0);
 static std::vector<Sole> soles;soles.clear();static std::vector<Stroke> treads;treads.clear();
 const bool more9=!rxNow&&!skinTest&&c.lv<TrackMap::ring;static std::vector<float> deep9,down9s,press9,lift9;if(more9){deep9.assign(w*w,0.f);down9s.assign(w*w,0.f);press9.assign(w*w,0.f);lift9.assign(w*w,0.f);}      // how deep it lay before the marks, how far they have lowered it, and the marks as the map on the card shows them here: the shader adds what is newer
 // The bed without anything live on it. Kept for a few seconds where wheels and feet are at work: they change it many times a second.
 // Far roofs keep the snow their models have. This sheet ends up to some metres before their edges: from across the street a white shape lay on every flat roof.
 if(c.lv>=5&&!rxNow&&!skinTest&&T_roofs>.5f)for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;if(S.f[k]>0&&Roofs::at(x0+(i-M)*step,y0+(j-M)*step,S.z[k])>=0)S.f[k]=0;}
 const bool borders=!S.runout.empty()||(!S.border.empty()&&Land::softRoadBorders);
 Bedding* kept=slot(beddings,c.serial,false);const bool same=kept&&(!borders||!S.protectedRoad.empty())&&int(kept->bed.size())==w*w&&fabsf(kept->depth-depth)<.002f&&kept->roofs==T_roofs&&fabsf(c.drift-climate.eroded)<.0012f&&fabsf(c.rate-climate.rate)<.0001f&&fabsf(c.open-climate.open)<.03f&&c.glaze==climate.glaze;
 if(same){bedHits++;for(int k=0;k<w*w;k++){bed[k]=lift(kept->bed[k]);H[k]=bed[k].h;press[k]=bed[k].packed;}}
 else{
  // The cached bed does not contain the lane extent or bank test.
  // Keep their veto with the survey until the bed changes.
  if(borders)S.protectedRoad.assign(w*w,0);
  bedNew++;c.drift=climate.eroded;c.rate=climate.rate;c.open=climate.open;c.glaze=climate.glaze;
 // Knee-deep lawns and the shallow strip along a wall or a path met within a hand's breadth, in steps across the survey's grid: a row of dark dents.
 // Up to the lawn the undisturbed bed rises by some 45 cm a metre, from whatever lies lowest nearby on the same level (no gentler: it must end within the margin of a piece, or two pieces disagree). Wheels and feet come after that.
 static std::vector<float> laid9;laid9.assign(w*w,0.f);bool lawns=false;for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;if(S.f[k]<=0)continue;laid9[k]=blanket(x0+(i-M)*step,y0+(j-M)*step,depth,S.f[k],S.lee[k],S.z[k]);lawns|=S.f[k]>1.17f;}
 if(lawns&&step<.6f){const float up1=.45f*step;auto calm=[&](int k,int o,float far1){if(S.f[k]>1.17f&&laid9[k]>laid9[o]+up1*far1&&S.f[o]>.8f&&fabsf(S.z[k]-S.z[o])<.30f)laid9[k]=laid9[o]+up1*far1;};
  for(int j=1;j<w-1;j++)for(int i=1;i<w-1;i++){const int k=i+j*w;calm(k,k-1,1);calm(k,k-w,1);calm(k,k-w-1,1.414f);calm(k,k-w+1,1.414f);}
  for(int j=w-2;j>0;j--)for(int i=w-2;i>0;i--){const int k=i+j*w;calm(k,k+1,1);calm(k,k+w,1);calm(k,k+w+1,1.414f);calm(k,k+w-1,1.414f);}
  static std::vector<float> was9;for(int t=int(.3f/step+.5f);t>0;t--){was9=laid9;for(int j=1;j<w-1;j++)for(int i=1;i<w-1;i++){const int k=i+j*w;if(S.f[k]<=1.12f)continue;float a=2*was9[k],m=2;for(int o:{-1,1,-w,w})if(S.f[k+o]>.8f&&fabsf(S.z[k]-S.z[k+o])<.30f){a+=was9[k+o];m++;}laid9[k]=a/m;}}}
 static constexpr int T=8;
 together((w+T-1)/T,[&](int row9){const int tj=row9*T;Wet::Near road;static thread_local std::vector<Lanes::Piece> few,kerbs;for(int ti=0;ti<w;ti+=T){bool edge9=false;for(int j=tj;j<std::min(w,tj+T)&&!edge9;j++)for(int i=ti;i<std::min(w,ti+T);i++){const float q=S.kerb[i+j*w];if(q>-3.f-1.2f*step&&q<2.6f+step&&S.f[i+j*w]>0){edge9=true;break;}}
  kerbs.clear();if(edge9)Lanes::pick(S.lanes,x0+(ti-M)*step,y0+(tj-M)*step,x0+(ti+T-1-M)*step,y0+(tj+T-1-M)*step,kerbs,true);
  Lanes::pick(S.lanes,x0+(ti-M)*step,y0+(tj-M)*step,x0+(ti+T-1-M)*step,y0+(tj+T-1-M)*step,few);
 for(int j=tj;j<std::min(w,tj+T);j++)for(int i=ti;i<std::min(w,ti+T);i++){
  const int k=i+j*w;if(S.f[k]<=0)continue;const float x=x0+(i-M)*step,y=y0+(j-M)*step;
  Lanes::Roll r=(S.kerb[k]>-1.9f||S.kerb[k]<-90)&&!few.empty()?Lanes::at(x,y,S.z[k],step,few,(rxNow||skinTest)&&T_rxtaper>.5f):Lanes::Roll{};if(edge9&&S.kerb[k]>-3.f-1.2f*step&&S.kerb[k]<2.6f+step)r.road=S.sure[k]*Lanes::beside(x,y,S.z[k],kerbs);
  BYTE* protect=borders&&((!S.runout.empty()&&S.runout[k]<255)||(!S.border.empty()&&S.border[k]<255))?&S.protectedRoad[k]:nullptr;
  if(protect){
   // A sign change inherited from the canopy several metres above a
   // flat fine patch is not a kerb. Preserve actual changes in grade.
   bool kerb=S.kerb[k]>=0&&S.kerb[k]<(S.exact[k]?.08f:.50f);
   if(kerb&&S.exact[k]&&S.kerb[k]>0&&r.in<=-9){
    const int d=std::min(M,std::max(1,int(.25f/step)));
    bool flat=true,roof=false;
    if(i>=d&&j>=d&&i<w-d&&j<w-d)for(int o:{-d,d,-d*w,d*w,d*w+d,d*w-d,-d*w+d,-d*w-d}){
     float dz=S.z[k+o]-S.z[k];roof|=dz>2;flat&=dz>2||fabsf(dz)<.04f;
    }
    if(flat&&roof)kerb=false;
   }
   const bool canopy=!S.raised.empty()&&S.raised[k]&&r.in<=-9;
   *protect=canopy||r.drive>=0||r.in>=0||r.cover>0||r.cross>0||r.area>0||r.line>0||kerb;
  }
  bed[k]=street(x,y,laid9[k],depth,r.cover+r.churn>0&&S.kerb[k]<-90?9.f:S.kerb[k],r,step,S.kerb[k]>0?Wet::hollow(x,y,road)*sat(S.kerb[k]*3.2f):0.f,S.kerb[k]>0?sat(S.kerb[k]*3.2f)*Wet::hollow(x+1.1f*(noise(x*.8f+5,y*.8f)-.5f)+.4f*(noise(x*2.9f,y*2.9f+7)-.5f),y+1.1f*(noise(x*.8f-9,y*.8f+31)-.5f)+.4f*(noise(x*2.9f+17,y*2.9f)-.5f),road):0.f,protect);
  // Samples a metre or two apart fall between the ruts: where a wide piece stands in for a late one near the eye, the road was a white plate (Snow1480 s01, lab). So such a sample is the mean of several, each as fine as those of ring 4.
  if(step>.6f&&!few.empty()&&r.in>-.7f*step&&r.in<90){const int n9=step>1.2f?3:2;const float s9=step/n9;Bed m9={};for(int e=0;e<n9*n9;e++){const float X9=x+(e%n9-.5f*(n9-1))*s9,Y9=y+(e/n9-.5f*(n9-1))*s9;const auto q=Lanes::at(X9,Y9,S.z[k],s9,few,(rxNow||skinTest)&&T_rxtaper>.5f);const Bed b9=street(X9,Y9,laid9[k],depth,q.cover+q.churn>0&&S.kerb[k]<-90?9.f:S.kerb[k],q,s9,0.f,0.f);m9.h+=b9.h;m9.slush+=b9.slush;m9.wet+=b9.wet;m9.packed+=b9.packed;m9.dirt+=b9.dirt;m9.broken+=b9.broken;m9.line+=b9.line;m9.rut+=b9.rut;}
   const float w9=1.f/(n9*n9);bed[k].h=m9.h*w9;bed[k].slush=m9.slush*w9;bed[k].wet=m9.wet*w9;bed[k].packed=m9.packed*w9;bed[k].dirt=m9.dirt*w9;bed[k].broken=m9.broken*w9;bed[k].line=m9.line*w9;bed[k].rut=m9.rut*w9;}
  if(S.f[k]<.70f&&S.kerb[k]>0&&T_bare<.5f){Bed& b9=bed[k];const float in9=inner(S.f[k]),keep9=sat(in9*1.5f),lane9=sat(b9.line*2.5f+b9.packed),end9=smooth((.85f-in9)*1.9f)*sat(in9*7);
   b9.h*=thinner(in9);b9.packed*=keep9;b9.broken*=keep9*keep9;b9.rut*=keep9;b9.line*=sat(in9*3);b9.dirt*=keep9;b9.slush=std::max(b9.slush*keep9,end9*(.10f+.18f*lane9));b9.wet=std::max(b9.wet*keep9,end9*(.35f+.55f*lane9));}
  else if(S.f[k]<.64f){Bed& b9=bed[k];const float left9=frayed(x,y,S.f[k]),all9=sat(left9*1.6f);b9.h*=left9;b9.packed*=all9;b9.slush*=all9;b9.broken*=all9;b9.line*=all9;b9.rut*=all9;b9.wet*=all9;}      // What is pressed ends as ragged as the loose snow: a rolled lane stopped on a straight line in the tunnel (Snow1482 s09)
  H[k]=bed[k].h;press[k]=bed[k].packed;
 }}});
  if(c.lv<3&&(c.marked||c.hot||(c.road&&c.lv<2)))lay(c.serial,depth,bed,x0+.5f*size(c.lv),y0+.5f*size(c.lv));else if(kept)kept->bed.clear();
 }
 static std::vector<BYTE> protectedNow;
 protectedNow=S.protectedRoad;
 c.marked=false;mark(1);static std::vector<float> side,track;side.assign(w*w,0.f);track.assign(w*w,0.f);
 {
  // The drawing thread wants this lock too: held for a row at a time, and never by a thread the system may put aside meanwhile.
  struct Brisk{Brisk(){SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);}~Brisk(){SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);}}brisk;
  const float X=x0+.5f*size(c.lv),Y=y0+.5f*size(c.lv),R=.71f*size(c.lv)+4;bool close=false;
  {Behind lock(0);for(auto& b:blocks)close|=sq(b.o.x-X)+sq(b.o.y-Y)<R*R;}
  // Ground without a mark: each of its points asked the field in four square metres and on three floors, with the lock taken once a row. Now the piece asks once which square metres hold any marks at all;
  // everywhere else nothing changes the bed, and a row without marks takes no lock. The same numbers come out. Tune word blank, 0 = as before.
  static std::vector<unsigned char> has9;const int hx=down(x0-M*step)-1,hy=down(y0-M*step)-1,hn=down(x0+(n+M)*step)+2-hx+1;const bool blank9=T_blank>.5f&&!close;
  if(blank9){has9.assign(hn*hn,0);Behind lock(0);for(unsigned i=0;i<cursor;i++){const long long q=keyOf[i];if(q<=0)continue;const int X9=int(q>>34)-100000-hx,Y9=int((q>>14)&0xfffff)-100000-hy;if(X9>=0&&Y9>=0&&X9<hn&&Y9<hn)has9[X9+Y9*hn]=1;}}
  const float far9=.32f;      // the widest look round a point: a quarter of a metre
  auto none9=[&](float x,float y){const int a=down(x-far9)-hx,b=down(x+far9)-hx,e=down(y-far9)-hy,g=down(y+far9)-hy;return !(has9[a+e*hn]|has9[b+e*hn]|has9[a+g*hn]|has9[b+g*hn]);};
  for(int j=0;j<w;j++){std::unique_ptr<Behind> lock;if(!blank9)lock.reset(new Behind(0));for(int i=0;i<w;i++){
   const int k=i+j*w;if(H[k]<=0)continue;
   if(blank9){if(none9(x0+(i-M)*step,y0+(j-M)*step)){if(more9)deep9[k]=H[k]*((1-.9f*sat(std::max(bed[k].slush*1.3f,-.2f)))*(1-smooth(bed[k].slush*7-5.8f)));continue;}if(!lock)lock.reset(new Behind(0));}
   P p={x0+(i-M)*step,y0+(j-M)*step,S.z[k]};
   if(close)H[k]=around(p.x,p.y,p.z,H[k]);
   float trail=0;Grain g;if(step<.06f)g=change(p);else if(step<.10f)g=sample(down(p.x*16+.5f),down(p.y*16+.5f),p.z);else{                 // a coarse sample stands for all the snow around it
    const int m=std::min(rxNow?6:4,int(step*16+.5f)),X=down(p.x*16+.5f)-m/2,Y=down(p.y*16+.5f)-m/2;g={};float old=0,most=0;const float q=1.f/(m*m);
    if(tile(X>>4,Y>>4,p.z,false)||tile((X+m-1)>>4,Y>>4,p.z,false)||tile(X>>4,(Y+m-1)>>4,p.z,false)||tile((X+m-1)>>4,(Y+m-1)>>4,p.z,false)){
     for(int b=0;b<m;b++)for(int a=0;a<m;a++){const Grain e=sample(X+a,Y+b,p.z);blend(g,e,q,old);most=std::max(most,e.press);}aged(g,old);
     // The ray tracer has no track map: out there the trail is one row of points wide, so it takes the deepest of what lies around.
     if((rxNow||skinTest)&&c.lv>=3&&most>.05f){g.press=mix(g.press,most,.6f);trail=g.press*sat(1.2f-22*g.time);}}}
   track[k]=trail;
   if(!protectedNow.empty()&&(g.press>0||g.lift!=0||g.sole>0||g.rib!=0))protectedNow[k]=1;
   if(c.lv>=TrackMap::ring&&TrackMap::on)g.press=g.lift=g.sole=g.rib=0;               // the shader takes them from the track map
   // Slush keeps no shape: it runs back behind the wheel, so nothing is cut into it and no rim stands on it.
   const float runs=(1-.9f*sat(std::max(bed[k].slush*1.3f,g.wet*1.2f-.2f)))*(1-smooth(bed[k].slush*7-5.8f)),solid=(c.lv?g.press:std::max(0.f,g.press-g.sole))*runs;
   const float loose=sat(1.1f-18*g.time);                                             // six centimetres of new snow bury the crumbs
   if(step<.045f&&g.lift>.004f)H[k]+=crumbs(p.x,p.y,step)*sat(g.lift*55)*(1-g.press)*runs*loose;
   if(g.press>.02f||g.melt>.02f||fabsf(g.lift)>.004f){c.marked=true;fade[k]=g.rib;}
   // The rim lies beside the foot. Under a sole, which is cut out further down, it stood up as teeth.
   const float before9=H[k];H[k]=displaced(H[k],{solid,g.lift*runs*(solid<.99f?(1-g.press*runs)/(1-solid):1.f),0,0,0,g.melt,0});if(more9){deep9[k]=before9*runs*(1-g.melt);down9s[k]=before9*(1-g.melt)-H[k];TrackMap::seen(p,c.lv>1,press9[k],lift9[k]);}
   if(g.lift>.004f)bed[k].broken=std::max(bed[k].broken,sat(g.lift*38)*(1-solid)*runs*loose);
   if(solid>.05f&&solid<.95f)bed[k].broken=std::max(bed[k].broken,1.6f*solid*(1-solid)*runs*loose);
   // Its shape stays until its own depth has filled up; what one sees in it, the packed floor and the dirt, goes white under the first
   // two centimetres of new snow, grain by grain.
   const float seen=solid*sat(1.15f-46*g.time);
   // FusionFix: a wheel leaves the same rolled snow as the lanes that lie there already, not a smooth grey band beside them.
   if(seen>bed[k].packed){const bool street=!rxNow&&!skinTest&&S.kerb[k]>0&&bed[k].a!=0&&g.sole<.02f;bed[k].line=std::max(bed[k].line*(1-seen),street?.74f*seen:0.f);bed[k].packed=seen;if(S.kerb[k]>0)bed[k].dirt=std::max(bed[k].dirt,(street?.05f:.09f)*seen);}
   // Ray tracer: behind a plough (Scrape.h writes sole .04) one scraped layer lies over what was there: the path people had worn stood white across it and the old lanes took another picture.
   if((rxNow||skinTest)&&seen>.05f&&g.press>.5f&&g.sole>.03f&&g.sole<.05f){const float over=sat(seen*1.45f);bed[k].foot*=1-over;bed[k].line*=1-over;bed[k].packed=mix(bed[k].packed,seen,over);}
   // A print in soaked snow fills with the water that stands in it. An old rut is only damp (up to .56) and is not taken for soaked.
   if(solid>.3f&&bed[k].wet>.62f&&S.kerb[k]>0&&T_bare>.5f){const float fills=smooth((solid-.3f)*2.6f)*smooth((bed[k].wet-.62f)*4);bed[k].slush=std::max(bed[k].slush,.96f*fills);bed[k].dirt=std::max(bed[k].dirt,.40f*fills);bed[k].packed*=1-fills;}
   // A cut in snow reads by its walls: dark and crumbled, between a light floor and a lighter rim.
   if(g.melt>.03f&&g.melt<.97f)bed[k].broken=std::max(bed[k].broken,sat(4.4f*g.melt*(1-g.melt))*loose);else if(g.melt>=.97f&&g.wet>.3f)bed[k].broken=std::max(bed[k].broken,.34f);
   side[k]=(4*solid*(1-solid)*(step<.1f?1.f:.6f)*(.62f+.76f*noise(p.x*16.f,p.y*16.f))-1.1f*sat(g.lift*26)*(1-solid))*sat(1.2f-22*g.time)+1.5f*trail;press[k]=std::max(press[k],solid);wet[k]=g.wet;melt[k]=g.melt;
  }}
  // Warm air out of a manhole or a grate keeps a ragged circle of ground bare and wet, with soaked snow round it.
  static std::vector<Wet::Spot> warm;if(c.lv<5){Wet::spotsIn(x0,y0,x0+size(c.lv),y0+size(c.lv),warm);
   // A drain in the gutter thaws the street up to the kerb; the pavement behind the stone is another slab and stays covered (its edge crossed the hole like a plank).
   for(auto& q:warm){float z9,f9,edge=-99;Land::read(q.x,q.y,z9,f9,Land::load,&edge);const float side=edge<-90||fabsf(edge)>2.2f*q.r?0.f:edge>-.6f*q.r?1.f:-1.f;
    float street=1e9f;if(side>0)for(int e=0;e<8;e++){float a9,b9;if(Land::read(q.x+q.r*cosf(e*.7854f),q.y+q.r*sinf(e*.7854f),a9,b9,Land::load)&&fabsf(a9-z9)<.4f)street=std::min(street,a9);}
    for(int j=std::max(0,down((q.y-2.5f*q.r-y0)/step)+M);j<std::min(w,down((q.y+2.5f*q.r-y0)/step)+M+2);j++)for(int i=std::max(0,down((q.x-2.5f*q.r-x0)/step)+M);i<std::min(w,down((q.x+2.5f*q.r-x0)/step)+M+2);i++){
    const int k=i+j*w;if(H[k]<=0||fabsf(S.z[k]-q.z)>.8f)continue;const float x=x0+(i-M)*step,y=y0+(j-M)*step,far1=sqrtf(sq(x-q.x)+sq(y-q.y))/q.r+.38f*(noise(x*1.9f+4,y*1.9f)-.5f)+(step<.13f?.10f*(noise(x*5.3f,y*5.3f+6)-.5f):0)+(side!=0&&S.kerb[k]>-90?5.f*std::max(0.f,.16f-side*S.kerb[k]):0.f)+22.f*std::max(0.f,S.z[k]-street-.065f+.06f*(noise(x*2.3f+8,y*2.3f-3)-.5f));
    // Closed snow over every lid. An opening showed the street's own snow picture: teal by day, a glowing plate by night (Snow1570 s30, s48). Only a little lower, a shade greyer, without an edge.
    const float soft=smooth((1.70f-far1)*.75f);H[k]*=1-.18f*soft;wet[k]=std::max(wet[k],.16f*soft);bed[k].packed=std::max(bed[k].packed,.45f*soft);press[k]*=1-.5f*soft;}}}
  if(c.lv==0){Behind lock(0);
   for(auto& s:contacts)if(s.load>0&&s.p.x>x0-.4f&&s.p.x<x0+size(0)+.4f&&s.p.y>y0-.4f&&s.p.y<y0+size(0)+.4f&&fabsf(s.p.z-c.o.z)<1.2f)
    soles.push_back({s.p.x,s.p.y,s.dir.x,s.dir.y,s.sign,sat(s.load)*left(.6f*(laid-s.at)/s.deep)});
   if(!(T_rxcalm>.5f&&(rxNow||skinTest)&&T_trails>.01f))for(auto& s:strokesSeen)if(s.load>0&&laid-s.at<.017f&&s.p.x>x0-.7f&&s.p.x<x0+size(0)+.7f&&s.p.y>y0-.7f&&s.p.y<y0+size(0)+.7f&&fabsf(s.p.z-c.o.z)<1.2f)treads.push_back(s);
  }
 }
 static std::vector<float> beside;beside.assign(w*w,0.f);
 if(c.lv<4){static std::vector<Feet::Foot> stand;Feet::in(x0-M*step,y0-M*step,x0+(n+M)*step,y0+(n+M)*step,stand);const P wind=WindNow();
  for(auto& q:stand){const float r=std::max(q.l,q.w)*.001f*1.42f+1.f;
   for(int j=std::max(0,down((q.y-r-y0)/step)+M);j<std::min(w,down((q.y+r-y0)/step)+M+2);j++)for(int i=std::max(0,down((q.x-r-x0)/step)+M);i<std::min(w,down((q.x+r-x0)/step)+M+2);i++){
    const int k=i+j*w;if(H[k]<=.004f||fabsf(S.z[k]-q.z)>.42f)continue;const float up=Feet::rise(q,x0+(i-M)*step,y0+(j-M)*step,H[k],depth,wind,step,beside[k])*(1-.75f*press[k]*(1-bed[k].packed))*(1-sat(bed[k].slush*2))*(1-sat(melt[k]*1.5f));
    H[k]=std::max(.3f*H[k],up>0?std::max(H[k],std::min(H[k]+up,depth*1.4f+.15f)):H[k]+up);if(up>.01f){const float a=sat(up*22);bed[k].packed*=1-a;bed[k].dirt*=1-.7f*a;press[k]*=1-a;}}}}
 mark(2);
 // Snow that has come down since softens the edges of a track before it hides it.
 if(c.marked&&step<.26f){
  static std::vector<float> G;G=H;
  for(int j=1;j<w-1;j++)for(int i=1;i<w-1;i++){const int k=i+j*w;const float a=fade[k];if(a<=.02f)continue;
   H[k]=mix(G[k],(2*G[k]+G[k-1]+G[k+1]+G[k-w]+G[k+w]+.5f*(G[k-1-w]+G[k+1-w]+G[k-1+w]+G[k+1+w]))/8.f,std::min(1.f,a*3.2f));}
 }
 // The tread of a fresh track: chevron blocks and a centre groove.
 for(auto& s:treads)for(int j=0;j<w;j++)for(int i=0;i<w;i++){
  const float X=x0+(i-M)*step-s.p.x,Y=y0+(j-M)*step-s.p.y,a=X*s.dir.x+Y*s.dir.y,b=X*s.dir.y-Y*s.dir.x;if(fabsf(a)>s.half||fabsf(b)>s.w)continue;
  const int k=i+j*w;if(H[k]<=.004f)continue;
  const float ph=22.f*(s.phase+(.5f+.5f*a/s.half)*s.span)+1.1f*fabsf(b)/s.w,groove=smooth((.21f-fabsf(ph-floorf(ph)-.5f))*9.f)*smooth((.93f-fabsf(b)/s.w)*7)+.8f*smooth(1-fabsf(b)/.012f);
  H[k]+=.0075f*std::min(1.f,groove)*s.load*sat(1-(laid-s.at)*60);
 }
 // Footprints from the shape of the boot itself: a flat packed floor, a heel, an arch, lugs, a crumbled rim.
 for(auto& s:soles)for(int j=0;j<w;j++)for(int i=0;i<w;i++){
  float X=x0+(i-M)*step-s.x,Y=y0+(j-M)*step-s.y;if(X*X+Y*Y>.09f)continue;
  float a=X*s.dx+Y*s.dy,b=(X*s.dy-Y*s.dx)*s.side;
  float toe=sqrtf(sq(b-.006f)+sq(.62f*(a-.058f)))-.053f,heel=sqrtf(sq(b+.003f)+sq(.86f*(a+.098f)))-.041f,arch=sqrtf(sq(b-.016f)+sq(.44f*(a+.024f)))-.030f;
  float grit=noise((X+s.x)*41.f,(Y+s.y)*41.f)-.5f,d=std::min(std::min(toe,heel),arch)+.008f*grit;
  const int k=i+j*w;float h=H[k];if(h<=.006f)continue;
  float in=smooth(.5f-d/std::max(.022f,1.05f*step))*s.load,lug=smooth((fabsf(a*31.f-floorf(a*31.f)-.5f)-.20f)*6.f);
  float floorH=std::min(h,mix(h*.30f+.006f,std::max(h*.5f,h-.035f),sat(press[k]*2)));      // in a furrow the sole only marks the floor
  H[k]=mix(h,floorH+.0035f*lug,in)+s.load*std::min(.013f,h*.13f)*(1.f+1.6f*grit)*smooth(1.f-fabsf(d-std::max(.020f,.8f*step))/std::max(.024f,1.25f*step))*(1-in);
  press[k]=std::max(press[k],in*.7f);
 }
 // Untouched snow is smooth: long soft waves and nothing else (48 hours of blizzard, filmed). Only wind that has moved snow leaves low ripples, here and there in the open.
 if(step<.13f&&climate.eroded>.0008f){const P wind=WindNow();const float storm=(.35f+.65f*sat(climate.blizzard))*sat(climate.eroded*55);
  for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;const float soft=sat(H[k]*30)*(1-sat(bed[k].packed*1.15f))*(1-sat(bed[k].slush*3))*(1-sat(wet[k]*2));if(soft<.05f)continue;
   const float x=x0+(i-M)*step,y=y0+(j-M)*step,here=smooth(noise(x*.27f+19,y*.27f-33)*2.6f-.9f);float up=0;
   if(here>.02f){const float t=(x*wind.x+y*wind.y+.42f*noise(x*.8f,y*.8f+7)+.10f*noise(x*3.1f+2,y*3.1f))/.155f,q=t-floorf(t);up+=.0085f*storm*here*(q<.70f?smooth(q/.70f):smooth((1-q)/.30f))*(.45f+.8f*noise(x*2.3f-6,y*2.3f));}
   H[k]+=up*soft*(T_rxcalm>.5f&&(rxNow||skinTest)&&S.kerb[k]>0?.12f:1.f);}}
 // Under RTX untouched snow needs real shape, no shader draws any: drifts as long as an arm across the wind of the storm, lumps that have settled, holes where snow fell from wires and branches.
 if((rxNow||skinTest)&&T_rxrel>.01f&&c.lv<4&&depth>.02f){const float near9=c.lv<2?1.f:c.lv<3?.8f:.45f;struct Hole{float x,y,r,deep;};static std::vector<Hole> holes9;holes9.clear();
  if(step<.05f){const float cs=.62f;for(int J=down((y0-M*step)/cs)-1;J<=down((y0+(n+M)*step)/cs)+1;J++)for(int I=down((x0-M*step)/cs)-1;I<=down((x0+(n+M)*step)/cs)+1;I++){const UINT id=UINT(I)*7349u+UINT(J)*61403u;const float X=(I+.15f+.7f*hash(id))*cs,Y=(J+.15f+.7f*hash(id+1))*cs;
   if(hash(id+2)>.10f+.55f*smooth(noise(X*.21f-5,Y*.21f+11)*3.f-1.2f))continue;holes9.push_back({X,Y,.016f+.030f*sq(hash(id+3)),.5f+.5f*hash(id+4)});}}
  for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;const float soft=sat(H[k]*25)*(1-sat(bed[k].packed*1.1f))*(1-sat(bed[k].slush*3))*(1-sat(wet[k]*2))*(1-sat(press[k]*1.5f))*(1-sat(bed[k].line*3));if(soft<.04f)continue;
   const float x=x0+(i-M)*step,y=y0+(j-M)*step,u=x*.80f+y*.60f,v=y*.80f-x*.60f,bend=1.5f*noise(x*.43f,y*.43f+5)+.5f*noise(x*1.3f+8,y*1.3f),here=smooth(noise(x*.23f-9,y*.23f+14)*3.4f-1.45f);
   const float ridge=1-fabsf(2*noise(u*.85f+bend,v*2.3f+bend)-1);float up=near9*(.020f*(ridge*ridge-.42f)*here+.020f*(noise(x*1.9f-3,y*1.9f+8)-.5f)+.013f*(noise(x*4.3f+7,y*4.3f-4)-.5f));if(c.lv<3)up+=.006f*(noise(x*7.7f-2,y*7.7f+9)-.5f);if(step<.07f)up+=.006f*(noise(x*12.f,y*12.f+3)-.5f);H[k]=std::max(.4f*H[k],H[k]+std::min(1.f,T_rxrel)*up*soft*(T_rxcalm>.5f&&S.kerb[k]>0?.15f:1.f));}
  for(auto& q:holes9){const float r=q.r*2.2f+step;for(int j=std::max(0,down((q.y-r-y0)/step)+M);j<std::min(w,down((q.y+r-y0)/step)+M+2);j++)for(int i=std::max(0,down((q.x-r-x0)/step)+M);i<std::min(w,down((q.x+r-x0)/step)+M+2);i++){const int k=i+j*w;const float soft=sat(H[k]*25)*(1-sat(bed[k].packed*1.1f))*(1-sat(press[k]*1.5f))*(1-sat(bed[k].slush*3));if(soft<.04f)continue;
    const float d=sqrtf(sq(x0+(i-M)*step-q.x)+sq(y0+(j-M)*step-q.y))/std::max(q.r,.8f*step);H[k]+=soft*q.deep*(-std::min(.020f,.4f*H[k])*smooth(1.25f-d)+.005f*smooth(1-fabsf(d-1.35f)*1.7f));}}}
 // Trodden pavement up close: hundreds of old prints on top of each other.
 if(step<.07f)for(int j=1;j<w-1;j++)for(int i=1;i<w-1;i++){
  const int k=i+j*w;const float t=bed[k].foot;if(t<.08f||H[k]<.012f)continue;
  float gx=bed[k+1].way-bed[k-1].way,gy=bed[k+w].way-bed[k-w].way,gl=sqrtf(gx*gx+gy*gy);if(gl<.02f*step||gl>9){gx=0;gy=1;}else{gx/=gl;gy/=gl;}
  const float x=x0+(i-M)*step,y=y0+(j-M)*step;float in=0;
  for(int q=0;q<2;q++){const float cs=q?.31f:.37f,sx=x/cs+q*7.3f,sy=y/cs-q*3.1f;const int I=down(sx),J=down(sy);
   for(int b=0;b<=1;b++)for(int a=0;a<=1;a++){const int A=I+a-(sx-I<.5f),B=J+b-(sy-J<.5f);const UINT id=UINT(A)*6151u+UINT(B)*92821u+q*31337u;if(hash(id)>.10f+.62f*t)continue;
    const float px=(sx-A-.3f-.4f*hash(id+1))*cs,py=(sy-B-.3f-.4f*hash(id+2))*cs,tw=.5f*(hash(id+3)-.5f)+(hash(id+4)>.5f?3.1416f:0.f),ca=cosf(tw),sa=sinf(tw);
    float al=-px*gy+py*gx,ac=px*gx+py*gy;const float l=al*ca+ac*sa,s=-al*sa+ac*ca;
    const float toe=sqrtf(sq(s)+sq(.62f*(l-.05f)))-.050f,heel=sqrtf(sq(s)+sq(.86f*(l+.095f)))-.038f;in=std::max(in,smooth(.5f-std::min(toe,heel)/.026f)*(.45f+.55f*hash(id+6)));}}
  H[k]=mix(H[k],H[k]*.70f,in*std::min(1.f,.45f+t));press[k]=std::max(press[k],in*.5f);
 }
 mark(3);
 // Towards a free edge the snow comes down over the real distance to it, a hand and more for a deep bank. With its full depth up to the last point of the grid
 // the face behind the edge was now steep, now flat, and a long edge looked like corrugated iron.
 {bool any=false;float deep=0;for(int k=0;k<w*w;k++)if(S.f[k]>.02f){any|=S.exact[k]!=0;deep=std::max(deep,H[k]);}
  const float least=1.45f*step,most=std::min(std::max(.32f,least),std::max(0,M-1)*step);      // never shorter than the grid is wide: a slope that every corner of a cell lies on has no teeth, however the edge runs across the grid
  if(any&&most>step*.5f&&deep>.012f){static std::vector<float> rim;rim.assign(w*w,1e9f);const float same=std::min(.85f,std::max(Land::wall9,1.15f*step)),far1=std::min(most,std::max(least,.95f*deep));const int rad=int(far1/step)+1;
   struct Meet{float x,y,z;};
   auto meet=[&](int i,int j,int di,int dj,Meet& m){const int k=i+j*w,o=k+di+dj*w;if(!(S.exact[k]|S.exact[o]))return false;const bool a=S.f[k]>.02f,b=S.f[o]>.02f;if((!a&&!b)||(a&&b&&fabsf(S.z[k]-S.z[o])<=same))return false;
    const bool first=a&&(!b||S.z[k]>S.z[o]);const float X=x0+(i-M)*step,Y=y0+(j-M)*step;float in=first?0.f:1.f,out=1-in,z=first?S.z[k]:S.z[o];
    for(int r=0;r<5;r++){const float t=.5f*(in+out);float q,f;if(Land::read(X+di*step*t,Y+dj*step*t,q,f,Land::load)&&f>.02f&&fabsf(q-z)<Land::wall9+.01f){in=t;z=q;}else out=t;}
    if(!Land::drop(X+di*step*in,Y+dj*step*in))return false;m={i+di*in,j+dj*in,z};return true;};
   auto stamp=[&](const Meet& p,const Meet& q){const int i0=std::max(0,int(std::min(p.x,q.x))-rad),i1=std::min(w-1,int(std::max(p.x,q.x))+1+rad),j0=std::max(0,int(std::min(p.y,q.y))-rad),j1=std::min(w-1,int(std::max(p.y,q.y))+1+rad);const float ex=q.x-p.x,ey=q.y-p.y,l=ex*ex+ey*ey;
    for(int j=j0;j<=j1;j++)for(int i=i0;i<=i1;i++){const int k=i+j*w;if(S.f[k]<=.02f||fabsf(S.z[k]-p.z)>Land::wall9+.01f)continue;const float t=l>1e-8f?sat(((i-p.x)*ex+(j-p.y)*ey)/l):0,u=i-p.x-t*ex,v=j-p.y-t*ey;rim[k]=std::min(rim[k],u*u+v*v);}};
   static std::vector<Meet> across,down9;static std::vector<BYTE> hx,hy;across.resize(w*w);down9.resize(w*w);hx.assign(w*w,0);hy.assign(w*w,0);
   for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;if(i+1<w)hx[k]=meet(i,j,1,0,across[k]);if(j+1<w)hy[k]=meet(i,j,0,1,down9[k]);}
   // The distance to the edge is stored in steps of 16 mm: along a straight rim the points stagger by that much, and every hollow of it caught a shadow. Points that
   // lie on one line within a hand's breadth go onto it; at a corner they do not, and stay.
   {static std::vector<Meet*> all9;static std::vector<Meet> calm9;all9.clear();for(int k=0;k<w*w;k++){if(hx[k])all9.push_back(&across[k]);if(hy[k])all9.push_back(&down9[k]);}
    const float R9=std::min(.20f/step,float(M)),far9=R9*R9,off9=.022f/step;if(all9.size()<1500&&R9>2.5f){calm9.resize(all9.size());for(size_t a=0;a<all9.size();a++){const Meet& p=*all9[a];calm9[a]=p;double n9=0,X=0,Y=0,XX=0,XY=0,YY=0;
      for(const Meet* q:all9){const float ex=q->x-p.x,ey=q->y-p.y;if(ex*ex+ey*ey>far9||fabsf(q->z-p.z)>Land::wall9+.01f)continue;n9++;X+=ex;Y+=ey;XX+=ex*ex;XY+=ex*ey;YY+=ey*ey;}if(n9<4)continue;
      X/=n9;Y/=n9;XX=XX/n9-X*X;XY=XY/n9-X*Y;YY=YY/n9-Y*Y;const double g=.5*atan2(2*XY,XX-YY),cx=cos(g),cy=sin(g),wide9=XX*cy*cy-2*XY*cx*cy+YY*cx*cx;if(wide9>off9*off9*.35f)continue;const float side9=float(X*-cy+Y*cx);if(fabsf(side9)>off9)continue;      // the line's distance from the point, across it
      calm9[a].x+=float(-cy)*side9;calm9[a].y+=float(cx)*side9;}
     for(size_t a=0;a<all9.size();a++)*all9[a]=calm9[a];}}
   for(int j=0;j+1<w;j++)for(int i=0;i+1<w;i++){const int k=i+j*w;Meet m[4];int c9=0;if(hx[k])m[c9++]=across[k];if(hy[k+1])m[c9++]=down9[k+1];if(hx[k+w])m[c9++]=across[k+w];if(hy[k])m[c9++]=down9[k];if(c9==2)stamp(m[0],m[1]);else for(int e=0;e<c9;e++)stamp(m[e],m[e]);}
   for(int k=0;k<w*w;k++)if(rim[k]<1e8f&&H[k]>0){const float t=sqrtf(rim[k])*step/std::min(most,std::max(least,.95f*H[k]));if(t<1)H[k]=std::max(std::min(H[k],.012f),H[k]*t*(1.6f-.6f*t));}}}
 const float gone=.026f;static std::vector<int> ids;ids.assign((n+1)*(n+1),-1);
 const float thick=smooth(depth/.035f);
 // What lies below decides when it is white: asphalt and paving under half a centimetre, grass only when some six cover its blades.
 static std::vector<float> blade;blade.assign(w*w,0.f);
 if(depth<.085f)for(int j=0;j<w;j++)for(int i=0;i<w;i++){const int k=i+j*w;if(S.f[k]<1.12f||S.kerb[k]>0||H[k]<=0)continue;const float x=x0+(i-M)*step,y=y0+(j-M)*step;
  const float tuft=step<.3f?.6f*noise(x*6.7f,y*6.7f+3)+.4f*noise(x*15.f+9,y*15.f):.5f;blade[k]=sat(S.f[k]*8-8)*(.30f+.95f*tuft);H[k]+=.030f*(tuft-.5f)*(1-smooth((H[k]-.030f)/.040f))*sat(H[k]*60);}
 // On a street the snow stays at least this thick, or the real road stands through it: the table of heights is rounded to a centimetre.
 if(T_bare<.5f){const float least=.012f*sat(depth*20);for(int k=0;k<w*w;k++)if(H[k]>0&&H[k]<least&&S.kerb[k]>0&&S.f[k]>.64f&&melt[k]<.3f)H[k]=least;}
 auto coverOf=[&](int k){const float all=std::max(std::max(sat(1.08f*(1-expf(-std::max(0.f,H[k])/.0034f))),std::max(sat(bed[k].slush*3),sat(press[k]*2)*thick)*(S.f[k]>.1f?1.f:0.f)),sat(melt[k]*1.4f)*sat(S.f[k]*8));return blade[k]>0?all*smooth((H[k]/.055f-blade[k])*2.2f+.5f):all;};
 static std::vector<float> top,over,open9;top.resize(w*w);open9.resize(w*w);      // open9: the surface without what is let in at steps, known to the last row of the margin too
 over.resize(w*w);              // surface height and cover of every sample, read many times below
 // Steps and slanting walls. The survey follows the edges of the steps, so the snow lies a little below them: white treads, the edges dark
 // in between, until some 18 cm make one slope of it. Nothing stays on a face steeper than 45 to 50 degrees.
 static std::vector<float> sink;sink.assign(w*w,0.f);
 static std::vector<unsigned short> paving;paving.clear();
 static_assert(widest<65536);
 {const int o=std::min(M,std::max(1,int(.5f/step+.5f)));// The slope is taken up to the next known edge and not across it: beside a planter flat paving counted as a wall and lay bare in wedges.
  const bool mend=step<=.125f&&pavingGaps();
  auto slope=[&](int k,int way,int o){int a=0,b=0;while(a<o&&!S.exact[k+(a+1)*way])a++;while(b<o&&!S.exact[k-(b+1)*way])b++;return a+b?(S.z[k+a*way]-S.z[k-b*way])/((a+b)*step):0.f;};
  for(int j=o;j<w-o;j++)for(int i=o;i<w-o;i++){const int k=i+j*w;if(H[k]<=0||S.exact[k])continue;const float gx=slope(k,1,o),gy=slope(k,w,o),g=sqrtf(gx*gx+gy*gy);if(g<.42f)continue;
   // A step in a short or one-sided stencil isn't the grade of the
   // paving at its foot. Only relax sink on locally supported paving.
   // Leave continuous grades, stairs, thaw, tracks and tapers alone.
   if(mend&&S.f[k]>=.64f&&H[k]>.025f&&press[k]<.1f&&melt[k]<.1f&&
      (fabsf(S.kerb[k])<.55f||beside[k]>.001f||
       ((S.exact[k-1]||S.exact[k+1]||S.exact[k-w]||S.exact[k+w])&&
        Land::shelteredFloor(x0+(i-M)*step,y0+(j-M)*step,S.z[k])))&&
      (S.border.empty()||S.border[k]==255)&&(S.runout.empty()||S.runout[k]==255)){
    // The third smallest difference needs a flat neighbour on both axes.
    float first=0,second=0;
    for(int d:{-1,1,-w,w}){
     const float dz=S.f[k+d]>.02f?fabsf(S.z[k+d]-S.z[k]):1.f;
     second=std::max(second,std::min(first,dz));first=std::max(first,dz);
    }
    if(second<=.20f*step)paving.push_back((unsigned short)k);
   }
   const float stair=smooth((g-.42f)/.10f),wall=smooth((g-.85f)/.30f),x=x0+(i-M)*step,y=y0+(j-M)*step;
   sink[k]=std::max(stair*(1-smooth((H[k]-.135f)/.05f)),wall)*(H[k]+.030f+.030f*(noise(x*1.9f,y*1.9f)-.5f)+.05f*wall);}}
 static std::vector<float> contactShade;
 const bool feetHere=Footings::press(x0-M*step,y0-M*step,step,w,S.z,H,contactShade);
 // The deeper it lies, the rounder it goes over whatever is below: kerbs and steps vanish under it, only what was pressed keeps its shape.
 static std::vector<float> under;under.resize(w*w);for(int k=0;k<w*w;k++)under[k]=S.z[k];
 {const int turns=std::min(5,int(sq(1.1f*depth/step)*1.6f+.5f));static std::vector<float> was;
  for(int t=0;t<turns;t++){was=under;for(int j=1;j<w-1;j++)for(int i=1;i<w-1;i++){const int k=i+j*w;if(H[k]<.02f)continue;
    float s=0,m=0;for(int o:{-1,1,-w,w}){const float d=was[k+o]-was[k];if(fabsf(d)<.30f&&H[k+o]>.005f){s+=d;m++;}}
    if(m>0&&fabsf(s)>.002f){const float soft=sat(H[k]*9)*(1-sat(press[k]*1.4f))*(1-sat(bed[k].slush*2));under[k]=was[k]+s/std::max(4.f,m+1)*soft;}}}
  if(turns)for(int k=0;k<w*w;k++)under[k]=std::max(under[k],S.z[k]-.45f*H[k]);}
 for(int k=0;k<w*w;k++){float a=coverOf(k);if(!rxNow&&!skinTest&&S.f[k]<.70f&&S.f[k]>.02f&&S.kerb[k]>0&&T_bare<.5f)a=std::min(a,sat(inner(S.f[k])*1.45f));
  const float in=sat(a*5);over[k]=a;top[k]=under[k]+H[k]+.006f*in-gone*(1-in)-sink[k];open9[k]=under[k]+H[k];}
 // Restoring a whole bank on one flat sample can create another tooth.
 // Bridge only an actual gap. Reuse the smoothing buffer for a shallow
 // layer constrained by its neighbours, including unmodified edges.
 if(!paving.empty()){
  under=top;
  const float cap=.105f,climb=1.5f*step;
  for(int k:paving)if(top[k]<S.z[k]+.004f&&over[k]>.5f)
   under[k]=std::min(S.z[k]+.018f,top[k]+std::min(cap,sink[k]));
  // Stops once even the deepest correction can no longer propagate.
  for(int pass=0;pass*climb<cap;pass++){
   bool changed=false;
   for(int k:paving)if(under[k]>top[k]){
    float z=under[k];
    for(int d:{-1,1,-w,w})if(S.f[k+d]>.02f&&fabsf(S.z[k+d]-S.z[k])<.30f)
     z=std::min(z,under[k+d]+climb);
    if(z<under[k]){under[k]=std::max(z,top[k]);changed=true;}
   }
   if(!changed)break;
  }
  for(int k:paving)top[k]=under[k];
 }
 // Taper after smoothing, which must not move neighbouring road vertices.
 // Both pieces use the same unfiltered ground at a joint. Interpolating
 // from the old surface can only reduce their original height difference.
 if(!S.border.empty())for(int k=0;k<w*w;k++)if(S.border[k]<255){
  const float gain=S.border[k]*(1.f/255);
  float z,f;
  if(!S.baseZ.empty())z=S.baseZ[k];
  else if(!Land::read(x0+(k%w-M)*step,y0+(k/w-M)*step,z,f,Land::load))continue;
  over[k]=std::min(over[k],gain);
  top[k]=mix(z-.004f,top[k],gain);open9[k]=mix(z,open9[k],gain);H[k]*=gain;
 }
 const bool rimRx=(rxNow||skinTest)&&T_rxrim>.5f&&Land::softRoadBorders&&Land::eaves>.5f&&step<=.25f;
 if(rimRx)RxRim::shape(S,x0,y0,w,M,step,top,open9);
 // Fraying can leave a few opaque millimetres on a sheltered floor.
 // Reduce only weak, off-road cover, after the existing masks. Don't
 // alter the survey or make new edges for the clipper to follow.
 const bool halls=step<=.25f&&Land::eaves>.5f&&hallCuts();
 auto hall=[&](int k){
  return S.f[k]<.35f&&S.f[k]>.02f&&S.kerb[k]<0&&bed[k].line<=0&&bed[k].rut<=0&&
    track[k]<=0&&Land::shelteredFloor(x0+(k%w-M)*step,y0+(k/w-M)*step,S.z[k]);
 };
 if(halls){
  // Only the fringe adjoining a wall or bare floor. Weak banks out
  // in the middle of an underpass retain their original profile.
  const int r=std::max(1,int(.125f/step));
  for(int j=r;j<w-r;j++)for(int i=r;i<w-r;i++){
   const int k=i+j*w;
   if(S.f[k]>=.35f||over[k]<=0||S.f[k]<=.02f||S.kerb[k]>=0)continue;
   bool edge=false;
   for(int d:{r,-r,r*w,-r*w})
    edge|=fabsf(S.z[k+d]-S.z[k])>.33f||S.f[k+d]<=.02f;
   if(!edge||!hall(k))continue;
   const float gain=smooth((S.f[k]-.15f)*5.f);
   over[k]*=gain;H[k]*=gain;
   top[k]=mix(S.z[k]-.004f,top[k],gain);open9[k]=mix(S.z[k],open9[k],gain);
  }
 }
 const bool posts=step<=.125f&&postEdges();
 auto zOf=[&](int k){return top[k];};
 const float ux=x0-1024*floorf(x0/1024),uy=y0-1024*floorf(y0/1024);
 c.top=-1e9f;c.bottom=1e9f;
 // The key light of the overcast day (Coat.h uses the same direction): what stands in the way of it along the surface.
 static const float lx=-.594f,ly=.804f,rise=1.05f;
 auto lit=[&](int i,int j,float z){
  float worst=0;for(float reach:{.03f,.06f,.11f,.19f,.33f,.60f,1.1f}){const float d=reach/step;if(d<.8f)continue;const float u=i+M+lx*d,v=j+M+ly*d;if(u<0||v<0||u>w-1.01f||v>w-1.01f)break;
   const int a=int(u),b=int(v),k=a+b*w;const float fu=u-a,fv=v-b,zz=mix(mix(zOf(k),zOf(k+1),fu),mix(zOf(k+w),zOf(k+w+1),fu),fv);
   worst=std::max(worst,((zz-z)/reach-rise*.55f)*1.5f);}
  return 1-sat(worst);};
 // Where the next ring will draw this point: halfway between its neighbours for every second row and column.
 auto coarse=[&](int i,int j,float z){
  const int k=i+M+(j+M)*w;const bool a=i&1,b=j&1;if(!a&&!b)return 0.f;
  const int o=a&&b?1-w:a?1:w;const float far9=std::max(.30f,.6f*step);if(fabsf(S.z[k+o]-S.z[k])>far9||fabsf(S.z[k-o]-S.z[k])>far9||fabsf(zOf(k+o)-z)>far9||fabsf(zOf(k-o)-z)>far9)return 0.f;      // one neighbour on the wall, one at its foot: the mean of the two is a place in the air. At every ring border snow shot 40 cm up the wall there and hung down from its rim in teeth (Snow1044, Snow1046)
  const float t=.5f*(zOf(k-o)+zOf(k+o));return std::min(.4f,std::max(-.4f,t-z));};
 const float slide=rxNow?.9f:0;                                         // ray tracer: no triplanar material there, the height shears the mapping instead
 const float lift=c.lv<4||rxNow||skinTest?0.f:c.lv==4?.012f:c.lv==5?.03f:.06f;           // depth precision falls with distance: far rings lie a little higher
 for(int j=0;j<=n;j++)for(int i=0;i<=n;i++){
  const int k=i+M+(j+M)*w;const float cover=over[k],z=top[k];const Bed& b=bed[k];
  // Beyond the edge of a wall lies the street: only what belongs to the same level counts, or the light on a rim follows the lines of the grid.
  auto tilt=[&](int o){if((!S.exact[k]&&!posts)||cover<.02f)return zOf(k-o)-zOf(k+o);const bool a=over[k-o]>.02f&&fabsf(S.z[k-o]-S.z[k])<Land::wall9+.01f,b=over[k+o]>.02f&&fabsf(S.z[k+o]-S.z[k])<Land::wall9+.01f;return a&&b?zOf(k-o)-zOf(k+o):a?2*(zOf(k-o)-z):b?2*(z-zOf(k+o)):0.f;};
  P normal={tilt(1),tilt(w),2*step};normal=normal.unit();
  const float X=x0+i*step,Y=y0+j*step;
  // Hollows see less of the sky.
  // Measured over real distances, so that every ring shades a track alike.
  float hollow=0;for(float reach:{.10f,.32f}){const int o=std::min(M,std::max(1,int(reach/step+.5f)));
   hollow=std::max(hollow,sat((.25f*(H[k-o]+H[k+o]+H[k-o*w]+H[k+o*w])-H[k])/std::max(o*step,reach*.6f)*1.7f));}
  const float tone=(1-.05f*noise(X*.31f+2,Y*.31f)-.03f*noise(X*1.7f,Y*1.7f-8))*(1-.07f*b.packed)*(1-(rxNow?.20f:.04f)*b.rut*(1-b.slush))*(1-(rxNow?.14f:.34f)*beside[k])*(1-.20f*hollow*(1-.65f*press[k]))*(1-(side[k]>0?S.kerb[k]>0?.11f:.15f:.05f)*side[k]);
  const float soaked=sat(wet[k]),shade=tone*(1-.33f*soaked)*(feetHere?1-contactShade[k]:1);
  float rest=0;if(melt[k]>.5f&&S.kerb[k]<=0&&wet[k]>.3f&&step<.13f){const float q=b.foot>.05f?b.way:X*.6f+Y*.8f,l=X+Y;rest=smooth((noise(q*21.f+3,l*.7f)*.6f+noise(q*7.f,l*.5f+9)*.4f-.60f)*7.f)*smooth(noise(X*2.3f,Y*2.3f+5)*3.f-.8f);}
  const float bare=smooth(melt[k]*1.6f-.6f)*(1-sat(H[k]/.02f))*(1-.85f*rest),worn=std::min(T_bare<.5f&&(S.kerb[k]>0||b.a!=0)?.30f:1.f,std::max(std::max(b.slush,.55f*soaked*sat(press[k]*1.5f)),bare));      // on a street no more than a grey film, whatever wetted or melted it: more of it is the bare road with a hard edge
  ids[i+j*(n+1)]=int(V.size());c.top=std::max(c.top,z);c.bottom=std::min(c.bottom,z);
  if(c.lv<3&&i*8%n==0&&j*8%n==0)c.skin9[i*8/n+j*8/n*9]=short(std::max(-32000.f,std::min(32000.f,(z-c.o.z)*1000)));
  if(c.lv<4&&i<n&&j<n){auto& q=c.water[i*8/n+j*8/n*8];q=std::max(q,(unsigned char)(255*sat(worn*1.25f-.35f)*sat(b.wet*1.6f)));}
  // What the shader's own formula makes of the marks this piece was built with, not what they have really done to it: a heap higher than the map can hold
  // (16 cm), slush or the sole of a shoe left a rest there that was no new mark, and the shader moved the bank by it (flat plates and lumps, 24 Dec).
  const float deepM=more9?std::min(deep9[k],std::max(0.f,H[k])+std::max(0.f,down9s[k])):0,downM=more9?TrackMap::lowers(deepM,press9[k],lift9[k]):0;
  V.push_back({{i*step,j*step,z-c.o.z+lift},normal,col(shade*T_ground,sat(b.dirt*(1-bare)),(rxNow||skinTest)&&c.lv>=3?track[k]:std::min(rxNow||skinTest||T_crumbs>.5f?1.f:.46f,sat(b.broken*(1-bare)*(rxNow?1.f:.30f+.70f*smooth((normal.z-.76f)*6)))),cover),col(worn,std::max(std::max(b.wet,soaked),bare),b.packed*(1-bare),lit(i,j,z)),(ux+i*step+(more9?deepM:(rxNow?slide:1)*H[k]))*.5f,(uy+j*step+(more9?downM:slide*H[k]))*.5f,rimRx&&RxRim::crust[k]<255?RxRim::crust[k]*(1.f/255)-2:coarse(i,j,z),b.s,b.a-1024*floorf(x0/1024),b.line});
 }
#ifdef LAB_BORDER_TIME
 const auto startRunout=nowMs();
#endif
 // Apply only to the exported vertices. Adjacent lanes keep even their
 // original normals, lighting and coarse-ring offsets.
 if(borders){
  // At a change of survey class the two interpolants can leave one
  // bright row between bare samples. Look across both masks, including
  // the halo of the neighbouring piece, before keeping that row.
  const int probe=std::min(M,int(.125f/step));
  auto thin=[&](int k){
   if(!probe||(!S.exact[k]&&(S.kerb[k]>=0||S.border.empty()||S.border[k]<32||top[k]>S.baseZ[k])))return false;
   auto bare=[&](int o){return S.f[o]<=.02f||fabsf(S.z[o]-S.z[k])>.30f||
     (!S.border.empty()&&S.border[o]<32)||(!S.runout.empty()&&S.runout[o]<32);};
   for(int d:{probe,probe*w,probe*(w+1),probe*(w-1)})if(bare(k-d)&&bare(k+d))return true;
   return false;
  };
  for(int j=0;j<=n;j++)for(int i=0;i<=n;i++){
   const int k=i+M+(j+M)*w;Out& q=V[i+j*(n+1)];
   if(protectedNow[k]||bed[k].line>0||bed[k].rut>0||track[k]>0)continue;
   if(!S.border.empty()&&S.border[k]<255&&(thin(k)||(S.exact[k]&&S.f[k]<.45f&&S.kerb[k]<-90&&(q.c>>24)<=128))){
    q.c&=0xffffff;continue;
   }
   if(S.runout.empty()||S.runout[k]==255)continue;
   const float gain=S.runout[k]&&thin(k)?0:S.runout[k]*(1.f/255);
   if(q.to>=-.5f){q.p.z=mix(S.baseZ[k]-.004f-c.o.z+lift,q.p.z,gain);q.to*=gain;}
   q.c=(q.c&0xffffff)|(DWORD((q.c>>24)*gain+.5f)<<24);
  }
 }
#ifdef LAB_BORDER_TIME
 labRunoutNs.fetch_add(static_cast<long long>((nowMs()-startRunout)*1e6));
#endif
 // A wheel in a finished rut, a heap that has come to rest: the shape is worked out anew and is the old one. Then what is drawn stays, and the ray
 // tracer gets nothing to build. Measured against the drawn piece and not against the last look, so small steps add up until they show.
 // worn: the night and the switches the drawn piece was dressed for. Shape and marks do not know them, and a piece beside a wheel track kept its day look all night, next to one that had changed.
 const bool dressed=c.worn[0]==c.gloom&&c.worn[1]==c.toned;c.worn[0]=c.gloom;c.worn[1]=c.toned;
 nothingNew=false;if(c.hot&&T_alike>.5f){static std::vector<short> tall;static std::vector<Look> next;tall.resize(V.size());next.clear();
  for(size_t k=0;k<V.size();k++)tall[k]=short(std::max(-32000.f,std::min(32000.f,V[k].p.z*1000)));
  for(int j=0;j<=n;j+=2)for(int i=0;i<=n;i+=2){const Out& q=V[i+j*(n+1)];next.push_back({{(unsigned char)(q.m>>16),(unsigned char)(q.m>>8),(unsigned char)q.m,(unsigned char)(q.c>>8),(unsigned char)(q.c>>24),(unsigned char)(q.c>>16)}});}
  if(c.ready&&c.tall.size()==tall.size()&&c.look.size()==next.size()){const int high=int(3.5f+10*step);int worst=0,tint=0;
   for(size_t k=0;k<tall.size();k++)if(V[k].c>>24)worst=std::max(worst,abs(tall[k]-c.tall[k]));
   for(size_t k=0;k<next.size();k++){const Look &a=c.look[k],&b=next[k];if(a.a[4]|b.a[4])for(int e=0;e<6;e++)tint=std::max(tint,abs(int(a.a[e])-int(b.a[e]))*(e==5?2:1));}
   if(dressed&&worst<=high&&tint<=26){nothingNew=true;alike++;alikeMs+=nowMs()-began;return;}
   if(worst>high)differ[0]++;else differ[1]++;}
  c.tall.assign(tall.begin(),tall.end());c.look.assign(next.begin(),next.end());}
 // The crease of a square follows the shape: no saw teeth where a track crosses the grid at a small angle.
 auto quad=[&](int a,int b,int d,int e){
  int six[6]={a,b,d,d,b,e};if(fabsf(V[a].p.z-V[e].p.z)<fabsf(V[b].p.z-V[d].p.z)){const int other[6]={a,b,e,a,e,d};memcpy(six,other,sizeof(six));}
  const UINT m=((V[a].c>>24)|(V[b].c>>24)|(V[d].c>>24)|(V[e].c>>24));if(!m)return;
  for(int q:six)T.push_back((unsigned short)q);
 };
 // Where real heights are known the snow ends on the real edge, not on the next line of the grid: what is cut goes along the crossing points, so an edge
 // that runs across the grid has no teeth. Two levels in one square are two pieces of snow.
 static std::unordered_map<uint64_t,int> crossings;crossings.clear();
 // Snow that is banked up against a wall goes on rising (or falling) up to it. With the depth of the last grid point the edge jumped by what the bank rises
 // within one square, up and down from square to square: a saw along the foot of every wall and kerb that runs across the grid.
 auto rise9=[&](int k,int di,int dj){const int o=k-di-dj*w;if(S.f[o]<=.02f||fabsf(S.z[o]-S.z[k])>Land::wall9+.01f||over[o]<.02f||over[k]<.02f)return 0.f;const float d=top[k]-S.z[k],g=d-(top[o]-S.z[o]);return std::max(-.45f*std::max(0.f,d),std::min(.9f*step,g));};
 auto crossing=[&](int from,int to){                      // both are places in ids; the last point of the snow on the way from one to the other
  const uint64_t key=uint64_t(from)<<32|UINT(to);const auto it=crossings.find(key);if(it!=crossings.end())return it->second;
  const int I=from%(n+1),J=from/(n+1),k=I+M+(J+M)*w,k2=to%(n+1)+M+(to/(n+1)+M)*w;const float ax=x0+I*step,ay=y0+J*step,dx=(to%(n+1)-I)*step,dy=(to/(n+1)-J)*step;float in=0,out=1,z=S.z[k];
  for(int r=0;r<6;r++){const float t=.5f*(in+out);float q,f;if(Land::read(ax+dx*t,ay+dy*t,q,f,Land::load)&&f>.02f&&fabsf(q-z)<Land::wall9+.01f){in=t;z=q;}else out=t;}
  Out q=V[ids[from]];q.p.x+=dx*in;q.p.y+=dy*in;q.u+=dx*in*.5f;q.v+=dy*in*.5f;bool wall=S.f[k2]>.02f&&S.z[k2]>z+.15f;
  // meet() already excludes walls from its free-edge taper. If the
  // column itself has no snow sample, dropping full depth in the last
  // fraction of a cell makes a tooth. Use the same fitted face here.
  if(posts&&!wall&&S.f[k2]<=.02f&&S.exact[k]&&S.f[k]>=.64f&&
     over[k]>.95f&&top[k]>S.z[k]+.02f&&S.kerb[k]<0&&
     (S.border.empty()||S.border[k]==255)){
   const float x=ax+dx*in,y=ay+dy*in;
   wall=Land::rimType(x,y)>0;
  }      // against a higher step it keeps its depth, at a free edge it comes down to it
  q.p.z=(wall?z+top[k]-S.z[k]+rise9(k,to%(n+1)-I,to/(n+1)-J)*in:z+std::min(.004f,top[k]-S.z[k]))-c.o.z+lift;q.to=0;q.c=(q.c&0xffffff)|std::max(q.c>>24,wall?0u:DWORD(230))<<24;if(!wall){const P n9=q.n.unit();P out9{n9.x,n9.y,0};const float l9=out9.len();out9=l9>.12f?out9*(1/l9):P{dx,dy,0}*(1/std::max(.001f,step));q.n=(n9+out9*.7f).unit();}
  // A cut must never turn a faded corner back into an opaque white triangle.
  if(!wall&&!S.border.empty()&&S.border[k]<255){q.c&=0xffffff;q.p.z=z-c.o.z+lift;}
  if(Land::softRoadBorders&&!S.border.empty()&&S.border[k]<255&&!(V[ids[from]].c>>24))q.c&=0xffffff;
  // Generated free cuts have no lane sample of their own. Keep the
  // lane endpoint, and let the final triangle reach zero at the cut.
  if(!S.runout.empty()&&S.runout[k]<255&&
     ((!protectedNow[k]&&bed[k].line<=0&&bed[k].rut<=0&&track[k]<=0)||
      (!wall&&S.f[k2]<=.02f&&S.f[k]<.35f&&S.kerb[k]>.08f&&(S.raised.empty()||!S.raised[k])))){
   q.c&=0xffffff;q.p.z=z-c.o.z+lift;
  }
  // A clipped corner can still come from a completely bare floor.
  // The free-edge minimum (230) must not bring back that white fleck.
  if(halls&&!wall&&(q.c>>24)>(V[ids[from]].c>>24)&&hall(k)){
   q.c=V[ids[from]].c;
   if(!(q.c>>24))q.p.z=z-.004f-c.o.z+lift;
  }
  if(V[ids[from]].to<-.5f){q.to=-2;if(!wall)q.p.z=z-c.o.z;}
  const int id=int(V.size());V.push_back(q);crossings[key]=id;return id;};
 // Below an overhang the lower snow goes on to the wall, as far as the two heights are known: it ended under the rim of every planter, with bare ground in wedges behind it.
 static std::vector<int> beneath;static std::vector<float> beneathZ;beneath.assign((n+1)*(n+1),-1);beneathZ.assign((n+1)*(n+1),0.f);
 {static std::vector<int> open9;open9.clear();for(int j=0;j<=n;j++)for(int i=0;i<=n;i++){const int k=i+M+(j+M)*w;float q;if(S.exact[k]&&S.z[k]>-1e3f&&Land::below(x0+i*step,y0+j*step,S.z[k],q)){beneathZ[i+j*(n+1)]=q;open9.push_back(i+j*(n+1));}}
  for(int turn=0;turn<5&&!open9.empty();turn++){static std::vector<std::pair<int,int>> found;found.clear();
   for(int a:open9){const int i=a%(n+1),j=a/(n+1);int best=-1,from=-1;for(int e=0;e<8&&best<0;e++){static const int ex[8]={1,-1,0,0,1,1,-1,-1},ey[8]={0,0,1,-1,1,-1,1,-1};const int u=i+ex[e],v=j+ey[e];if(u<0||v<0||u>n||v>n)continue;const int o=u+v*(n+1),k=u+M+(v+M)*w;
     if(S.f[k]>.02f&&fabsf(S.z[k]-beneathZ[a])<.30f){best=ids[o];from=o;}else if(beneath[o]>=0&&fabsf(beneathZ[o]-beneathZ[a])<.30f){best=beneath[o];from=o;}}
    if(best<0)continue;const float was=beneath[from]>=0&&best==beneath[from]?beneathZ[from]:S.z[from%(n+1)+M+(from/(n+1)+M)*w];Out q=V[best];const float dx=(i-from%(n+1))*step,dy=(j-from/(n+1))*step;q.p.x+=dx;q.p.y+=dy;q.u+=dx*.5f;q.v+=dy*.5f;q.p.z+=beneathZ[a]-was;if(beneath[from]<0){const int di=i-from%(n+1),dj=j-from/(n+1),k9=from%(n+1)+M+(from/(n+1)+M)*w;q.p.z+=.7f*rise9(k9,di,dj);}q.to=q.to<-.5f?-2.f:0.f;found.push_back({a,int(V.size())});V.push_back(q);}
   if(found.empty())break;for(auto& p:found)beneath[p.first]=p.second;open9.erase(std::remove_if(open9.begin(),open9.end(),[&](int a){return beneath[a]>=0;}),open9.end());}}
 auto cut=[&](int i,int j){                               // true: this square is done
  const int c4[4]={i+j*(n+1),i+1+j*(n+1),i+1+(j+1)*(n+1),i+(j+1)*(n+1)};int k4[4];bool on[4];int count=0;bool exact=false;float hi=-1e9f;
  for(int e=0;e<4;e++){k4[e]=c4[e]%(n+1)+M+(c4[e]/(n+1)+M)*w;exact|=S.exact[k4[e]]!=0;on[e]=S.f[k4[e]]>.02f;if(on[e]){count++;hi=std::max(hi,S.z[k4[e]]);}}
  if(!exact||!count)return exact&&!count;
  const float same=std::min(.85f,std::max(Land::wall9,1.15f*step));int level[4]={},levels=0;      // up to four heights in one square (a wall, its ledge, the pavement): each its own piece. Two of them taken together made sheets as high as a house
  for(int left=count;left>0&&levels<4;){float up=-1e9f;for(int e=0;e<4;e++)if(on[e]&&!level[e])up=std::max(up,S.z[k4[e]]);levels++;for(int e=0;e<4;e++)if(on[e]&&!level[e]&&up-S.z[k4[e]]<same){level[e]=levels;left--;}}
  int deep9=0;for(int e=0;e<4;e++)deep9+=beneath[c4[e]]>=0;
  if(deep9){float at=1e9f;for(int e=0;e<4;e++)if(beneath[c4[e]]>=0)at=std::min(at,beneathZ[c4[e]]);bool own=false;for(int L=1;L<=levels;L++){float z=-1e9f;for(int e=0;e<4;e++)if(level[e]==L)z=std::max(z,S.z[k4[e]]);own|=fabsf(z-at)<same;}
   if(!own&&deep9>2){int p[4],m=0;for(int e=0;e<4;e++)if(beneath[c4[e]]>=0)p[m++]=beneath[c4[e]];for(int e=1;e+1<m;e++){T.push_back((unsigned short)p[0]);T.push_back((unsigned short)p[e]);T.push_back((unsigned short)p[e+1]);}}}
  if(count==4&&levels==1)return false;
  for(int L=1;L<=levels;L++){int poly[8],m=0;float mine=-1e9f;for(int e=0;e<4;e++)if(level[e]==L)mine=std::max(mine,S.z[k4[e]]);bool low9[4];for(int e=0;e<4;e++)low9[e]=level[e]!=L&&beneath[c4[e]]>=0&&fabsf(beneathZ[c4[e]]-mine)<same;
   for(int e=0;e<4;e++){const int o=(e+1)&3;if(level[e]==L)poly[m++]=ids[c4[e]];else if(low9[e])poly[m++]=beneath[c4[e]];if((level[e]==L)!=(level[o]==L)&&!low9[e]&&!low9[o]){const bool here9=level[e]==L;poly[m++]=crossing(here9?c4[e]:c4[o],here9?c4[o]:c4[e]);}}
   if(m<3)continue;const bool saddle=m==6&&level[0]==level[2]&&level[1]==level[3]&&!low9[0]&&!low9[1]&&!low9[2]&&!low9[3];
   auto put=[&](int a,int b,int d){if(((V[a].c|V[b].c|V[d].c)>>24)==0)return;T.push_back((unsigned short)a);T.push_back((unsigned short)b);T.push_back((unsigned short)d);};
   if(saddle){if(level[0]==L){put(poly[5],poly[0],poly[1]);put(poly[2],poly[3],poly[4]);}else{put(poly[0],poly[1],poly[2]);put(poly[3],poly[4],poly[5]);}}
   else for(int e=1;e+1<m;e++)put(poly[0],poly[e],poly[e+1]);}
  return true;};
 for(int j=0;j<n;j++)for(int i=0;i<n;i++){
  int a=ids[i+j*(n+1)],b=a+1,d=a+n+1,e=d+1;if(cut(i,j))continue;
  // no sheet of snow up a wall or down a ledge
  float lo=std::min(std::min(S.z[i+M+(j+M)*w],S.z[i+M+1+(j+M)*w]),std::min(S.z[i+M+(j+M+1)*w],S.z[i+M+1+(j+M+1)*w]));
  float hi=std::max(std::max(S.z[i+M+(j+M)*w],S.z[i+M+1+(j+M)*w]),std::max(S.z[i+M+(j+M+1)*w],S.z[i+M+1+(j+M+1)*w]));
  if(hi-lo>(S.exact[i+M+(j+M)*w]|S.exact[i+M+1+(j+M+1)*w]?std::min(.85f,std::max(Land::wall9,1.15f*step)):std::min(.85f,std::max(.30f,1.3f*step))))continue;
  quad(a,b,d,e);
 }
 // A hem down to the street closes the gap between two pieces: the track next door may be cut deeper, or be drawn coarser. In FusionFix the shader leads one ring over into the next;
 // the ray tracer has no such thing, and the wall of 2 or 3 cm that stood across a rut there was a black slit behind the car, its back to the tail lights (Snow1146). There an apron
 // goes out over the seam first, one down on three: where the neighbour is lower it is a soft ramp, where it is higher nothing shows.
 auto hem=[&](int from,int advance,float ox,float oy){
  const float out9=c.lv>3?.27f:std::min(.09f,.33f*size(c.lv));const bool wide9=rxNow||apron||skinTest;      // the wide ones know no ruts and stand up to 9 cm above those of a fine neighbour: a longer ramp, no black slit
  const int go9=std::min(M,std::max(1,int(out9/step+.5f)));      /* on along its own snow */int prev=-1,over9=-1;for(int i=0;i<=n;i++){const int id=from+i*advance,k9=id%(n+1)+M+(id/(n+1)+M)*w,k8=i?(id-advance)%(n+1)+M+((id-advance)/(n+1)+M)*w:k9;const auto top9=V[id];int rim=id;
   auto split9=[&](int a,int b){return S.f[b]<=.02f||fabsf(S.z[a]-S.z[b])>std::min(.85f,S.exact[a]|S.exact[b]?std::max(Land::wall9,1.15f*step):std::max(.30f,1.3f*step));};
   const int k7=i<n?(id+advance)%(n+1)+M+((id+advance)/(n+1)+M)*w:k9;const bool apart9=i&&fabsf(S.z[k9]-S.z[k8])>std::min(.85f,S.exact[k9]|S.exact[k8]?std::max(Land::wall9,1.15f*step):std::max(.30f,1.3f*step)),rim9=(i&&split9(k9,k8))||(i<n&&split9(k9,k7));      // one on the wall, one at its foot: the hem between them stood out of the wall as a spike, one at every seam; at the rim itself it hung down as a tooth

   // FusionFix: at the end of a raised strip the six-millimetre hem
   // can miss the coarser neighbour. Carry the bank across only while
   // both sides of the tile boundary are supported at the same level.
   if(!wide9&&T_banklap>.5f&&c.lv<=2&&S.exact[k9]&&S.f[k9]>.02f&&H[k9]>.012f){
    const int along=advance==1?1:w,across=ox>0?1:ox<0?-1:oy>0?w:-w;
    const int reach=std::min(M,std::max(1,int(.14f/step)));
    bool brink=false;
    for(int sign:{-1,1}){
     int a=k9+sign*reach*along;
     brink|=S.f[a]<=.02f||S.z[k9]-S.z[a]>.25f;
    }
    if(brink&&S.f[k9+across]>.02f&&S.f[k9-across]>.02f&&
       fabsf(S.z[k9+across]-S.z[k9])<.012f&&fabsf(S.z[k9-across]-S.z[k9])<.012f){
     auto q=top9;const float reach9=.028f;
     q.p.x+=ox*reach9;q.p.y+=oy*reach9;q.u+=ox*reach9*.5f;q.v+=oy*reach9*.5f;
     q.p.z-=std::min(.026f,.8f*H[k9]);rim=int(V.size());V.push_back(q);
    }
   }
   if(wide9){auto q=top9;q.p.x+=ox*out9;q.p.y+=oy*out9;q.u+=ox*out9*.5f;q.v+=oy*out9*.5f;const int far9=k9+(ox>0?go9:ox<0?-go9:0)+(oy>0?go9*w:oy<0?-go9*w:0);if(S.f[far9]>.02f&&fabsf(S.z[far9]-S.z[k9])<.35f)q.p.z+=(top[far9]-top[k9])*out9/(go9*step);q.p.z-=.33f*out9;rim=int(V.size());V.push_back(q);}
   auto q=V[rim];q.p.z-=rim9?.006f:std::max(.045f+.09f*std::min(1.f,step),H[k9]+.01f);const int at=int(V.size());V.push_back(q);
   if(prev>=0&&!apart9&&!(S.exact[k9]&&(S.f[k9]<=.02f||S.f[k8]<=.02f))){if(over9!=id-advance&&rim!=id)quad(id-advance,id,over9,rim);
    else if(over9!=id-advance||rim!=id){
     T.push_back((unsigned short)(id-advance));T.push_back((unsigned short)id);T.push_back((unsigned short)(rim==id?over9:rim));
    }
    quad(over9,rim,prev,at);}prev=at;over9=rim;}
 };
 bodyV=UINT(V.size());hem(0,1,0,-1);hem(n*(n+1),1,0,1);hem(0,n+1,-1,0);hem(n,n+1,1,0);
 // Pieces thrown out of the lanes and off the bank: soft crumbs of 1 to 4 cm, half sunk into the bed, each a small body of its own.
 // Off (winter_tune.txt crumbs=1 brings them back), and with them the clods the FusionFix shader draws from .47 looseness on (heap): white, angular, without shade, like bits of paper.
 if(T_crumbs>.5f&&step<.13f&&depth>.02f){Crumbs::make();
  const float g=.062f;const int i0=down(x0/g)+1,i1=down((x0+n*step)/g),j0=down(y0/g)+1,j1=down((y0+n*step)/g);
  for(int j=j0;j<=j1;j++)for(int i=i0;i<=i1&&V.size()<48000;i++){
   const UINT q=UINT(i)*73856093u^UINT(j)*19349663u;const float X=(i+.1f+.8f*hash(q))*g-x0,Y=(j+.1f+.8f*hash(q+1))*g-y0;if(X<0||Y<0||X>=n*step||Y>=n*step)continue;
   const float u=X/step+M,v=Y/step+M;const int a=int(u),b=int(v),k=a+b*w;const Bed& B=bed[k];if(over[k]<.5f||(melt[k]>.2f&&wet[k]<.3f))continue;
   const float chance=.22f*smooth(B.broken*1.75f-.38f)*smooth(noise((x0+X)*1.9f+31,(y0+Y)*1.9f)*.6f+noise((x0+X)*5.3f,(y0+Y)*5.3f+77)*1.5f-.45f);if(chance<.004f||hash(q+2)>chance)continue;
   const float big=hash(q+3),r=(hash(q+4)<.03f?.014f+.007f*big:.0045f+.0085f*big*sqrtf(big))*std::min(1.f,.35f+depth*7);if(r<step*(c.lv<2?.12f:.40f))continue;
   const float fu=u-a,fv=v-b,Z=mix(mix(top[k],top[k+1],fu),mix(top[k+w],top[k+w+1],fu),fv),turn=6.283f*hash(q+5);
   const auto& piece=Crumbs::shape[c.lv>1?1:2][int(hash(q+7)*(Crumbs::KINDS-.01f))];
   const float cs=cosf(turn),sn=sinf(turn),tip=.9f*(hash(q+8)-.5f),ct=cosf(tip),st=sinf(tip),deep=(.12f+.30f*hash(q+9))*r,wide1=r;const DWORD bedc=V[(a-M)+(b-M)*(n+1)].c;
   const UINT first=UINT(V.size());const float white=std::min(1.f,std::max(((bedc>>16)&255)/255.f,.72f*T_ground));const DWORD what=col(0,.10f*sat(B.wet+B.slush),0,1);
   for(size_t e=0;e<piece.v.size();e++){                   // sunk in; its foot stands in its own shade
    auto put=[&](P m){m={m.x*ct+m.z*st,m.y,m.z*ct-m.x*st};return P{m.x*cs-m.y*sn,m.x*sn+m.y*cs,m.z};};const P m=put(piece.v[e])*wide1,no=(put(piece.n[e])+P{0,0,.12f}).unit();const float foot=.74f+.26f*smooth((m.z-deep)/(.75f*r));const float flat9=sqrtf(m.x*m.x+m.y*m.y),roll9=1+std::max(0.f,.20f*r-m.z)/std::max(.35f*r,flat9);
    V.push_back({{X+m.x,Y+m.y,Z-c.o.z+lift+m.z-deep},no,col(white*foot,0,.12f,1),what,(ux+X+m.x*roll9)*.5f,(uy+Y+m.y*roll9)*.5f,0,0,0,-1});c.top=std::max(c.top,Z+m.z);}      // line -1 = a piece's own body
   for(size_t e=0;e<piece.t.size();e++)T.push_back((unsigned short)(first+piece.t[e]));
  }
 }
 mark(4);
 c.whole=true;for(auto q:T)if((V[q].c>>24)<250){c.whole=false;break;}
 c.nv=UINT(V.size());c.nt=UINT(T.size());if(rxNow||skinTest){const double t0=nowMs();rolling(bed,w,M,step,c.lv,GroundShade::roadSurface(),x0,y0,open9);skins(c,step);skinMs+=nowMs()-t0;c.ragged=false;for(int s=0;s<8;s++)c.ragged|=!faceOf[8+s].empty();for(int s=0;s<8;s++){solidTris+=UINT(faceOf[s].size()/3);raggedTris+=UINT(faceOf[8+s].size()/3);raggedOf[s]+=UINT(faceOf[8+s].size()/3);}}
 // Single crystals: flat bits of ice, 3 to 5 mm, each turned its own way, that do nothing but reflect. So one flashes when it throws the sun or a
 // lamp into the eye, never in the shade of a house, and nothing has to be worked out while one looks at them.
 if((rxNow||skinTest)&&c.lv<3&&Wet::glitter()&&depth>.02f){
  const float g=.18f;const int i0=down(x0/g)+1,i1=down((x0+n*step)/g),j0=down(y0/g)+1,j1=down((y0+n*step)/g);auto& sv=skin[17];auto& st=faceOf[17];
  for(int j=j0;j<=j1;j++)for(int i=i0;i<=i1;i++){
   const UINT q=UINT(i)*83492791u^UINT(j)*73856093u;const float X=(i+.95f*hash(q))*g-x0,Y=(j+.95f*hash(q+1))*g-y0;if(X<0||Y<0||X>=n*step||Y>=n*step)continue;
   const float u=X/step+M,v=Y/step+M;const int a=int(u),b=int(v),k=a+b*w;if(over[k]<.95f||over[k+1]<.95f||over[k+w]<.95f||melt[k]>.1f||wet[k]>.3f||bed[k].slush>.12f||std::max(bed[k].packed,press[k])>.5f||bed[k].dirt>.35f)continue;
   const float fu=u-a,fv=v-b,Z=mix(mix(top[k],top[k+1],fu),mix(top[k+w],top[k+w+1],fu),fv)-c.o.z+.0022f,tilt=.46f*sqrtf(hash(q+2)),az=6.283f*hash(q+3),ts=sinf(tilt);
   const P no={ts*cosf(az)-(top[k+1]-top[k])/step*.5f,ts*sinf(az)-(top[k+w]-top[k])/step*.5f,cosf(tilt)},nn=no.unit(),e1=nn.cross(P{0,1,.2f}).unit(),e2=nn.cross(e1);const float r=.0019f+.0011f*hash(q+4),turn=6.283f*hash(q+5);
   for(int e=0;e<3;e++){const float t=turn+2.094f*e;const P m=P{X,Y,Z}+e1*(r*cosf(t))+e2*(r*sinf(t));remixapi_HardcodedVertex h={};memcpy(h.position,&m,12);memcpy(h.normal,&nn,12);h.color=0xffffffff;st.push_back(UINT(sv.size()));sv.push_back(h);}
  }}
 if(skinFile)for(int s=0;s<18;s++)if(!faceOf[s].empty()){const UINT h[4]={UINT(s),UINT(skin[s].size()),UINT(faceOf[s].size()),UINT(c.lv)};fwrite(h,4,4,skinFile);fwrite(&c.o,4,3,skinFile);for(auto& q:skin[s]){fwrite(q.position,4,3,skinFile);fwrite(q.normal,4,3,skinFile);fwrite(q.texcoord,4,2,skinFile);fwrite(&q.color,4,1,skinFile);}fwrite(faceOf[s].data(),4,faceOf[s].size(),skinFile);}      // the lab's path tracer
 mark(5);
 // Into the parcel, in one go and at its exact size.
 Parcel* p=nullptr;for(int k=0;k<finishedMost&&!p;k++)if(!parcels[k].taken){p=&parcels[k];c.parcel=k;}
 p->roofN=0;if((rxNow||skinTest)&&T_trails>.01f&&c.lv<5){const bool roadMaps=GroundShade::roadSurface();const float rut9=std::min(.6f,.15f*T_rxrut*(1-.6f*c.gloom));const int by=std::max(1,int(.03125f/step+.5f)),m=n/by;p->roofN=m;p->roof.resize((m+1)*(m+1));p->roofLit.resize(p->roof.size());
  for(int j=0;j<=m;j++)for(int i=0;i<=m;i++){const Out& q=V[i*by+j*by*(n+1)];const float z4=q.p.z*4000;p->roof[i+j*(m+1)]=(q.c>>24)<90||fabsf(z4)>32000?short(-32768):short(z4);
   const float dirt=((q.c>>8)&255)/255.f*(roadMaps?.45f:1.f),wet=((q.m>>8)&255)/255.f*(roadMaps?.6f:1.f),thin=sat((((q.m>>16)&255)/255.f-.24f)*1.3f);      // as clean() below makes its colour, near enough
   const int at9=(i*by+M)+(j*by+M)*w;float lit9=((q.c>>16)&255)/255.f*(1-.07f*sat((q.m&255)/255.f*1.5f-.12f))*(1-.525f*dirt)*(1-.145f*wet);const float least=.97f*T_ground;
   if(roadMaps&&q.line>-.5f){if(lit9<least)lit9*=1+.8f*(least/std::max(.05f,lit9)-1);if(c.lv<4)lit9*=1-.097f*sat(lane9s[at9]*(c.lv<3?3.2f:4.4f)-.55f);}
   p->roofLit[i+j*(m+1)]=BYTE(255*sat(lit9*(1-.26f*thin)*(1-rut9*rolled9[at9])));}}p->whose=&c;p->taken=true;p->v.clear();p->t.clear();p->rv.clear();p->ri.clear();
 if(rxNow){size_t a=0,b=0;for(int k=0;k<18;k++){a+=skin[k].size();b+=faceOf[k].size();}p->rv.reserve(a);p->ri.reserve(b);
  for(int k=0;k<18;k++){UINT* q=p->part[k];q[0]=UINT(p->rv.size());q[1]=UINT(skin[k].size());q[2]=UINT(p->ri.size());q[3]=UINT(faceOf[k].size());p->rv.insert(p->rv.end(),skin[k].begin(),skin[k].end());p->ri.insert(p->ri.end(),faceOf[k].begin(),faceOf[k].end());}}
 else{p->v.reserve(V.size());for(auto& q:V)p->v.push_back(slim(q,c.o));p->t.assign(T.begin(),T.end());}
 mark(6);buildMs+=nowMs()-began;rebuilt++;
}
static DWORD WINAPI work(void*){Short::guard("snow ground",[]{
 Chunk* c=nullptr;
 for(;;)try{
  c=nullptr;Short::hold();Land::fetch();const bool rolled=Rolling::press()|TrackMemory::restore();if(finished>=finishedMost){Sleep(rolled?0:2);continue;}
  {std::unique_lock<std::mutex> l(jobGate);jobBell.wait_for(l,std::chrono::milliseconds(rolled?0:25),[]{return !jobs.empty();});if(!jobs.empty()){      // what is nearest goes first, holes before refinements
    auto best=jobs.begin();for(auto it=jobs.begin();it!=jobs.end();++it)if((*it)->want<(*best)->want)best=it;c=*best;if(c->ready&&finished>=finishedMost-4)c=nullptr;else jobs.erase(best);}}
  if(!c&&finished>=finishedMost-4){Sleep(1);continue;}      // new shapes of what is drawn already leave four parcels free for what is missing
  if(!c){Land::tick++;const double t0=nowMs();if(slump()){const double t=nowMs()-t0;slumpMs+=t;slumpMost=std::max(slumpMost,t);slumps++;}continue;}
  if(tick-c->asked>24){dropped++;c->dirty=true;c->state=0;continue;}                 // the camera has left it behind meanwhile
  Land::tick++;pool();crew=99;if(T_crew>.5f&&!wide){if(c->ready&&c->cause==1)crew=0;else if(!late9&&helpers>1){std::lock_guard<std::mutex> l(jobGate);if(jobs.size()<8)crew=helpers-1;}}build(*c);if(nothingNew){c->liveAt=c->built;c->same=std::min(2,c->same+1);c->state=0;continue;}c->same=0;c->doneAt=nowMs();finishedPeak=std::max(finishedPeak,int(++finished));c->state=2;
 }catch(const std::bad_alloc&){
  if(c){if(c->parcel>=0)parcels[c->parcel].taken=false;c->parcel=-1;c->dirty=true;c->tall.clear();c->state=0;}
  for(auto& p:beddings){std::vector<Laid>().swap(p.bed);p.owner=0;p.depth=-1;}Short::hit("snow ground");
 }
});return 0;}
static bool inView(const Chunk* c);
// Missing pieces: bare ground in view first, nearest first, the coarse one before the fine; bare ground behind the camera after what is looked at; then what a coarser piece stands in for, by how many metres it is late or still has to go (need), in view before beside and behind.
static float missing9(const Chunk* c,float dist){return c->covered&&T_ahead>.5f?c->need-100+(inView(c)?0.f:30.f):dist-200-40*c->lv+(inView(c)||T_ahead<.5f?0.f:300.f);}
static void ask(Chunk* c,bool urgent,float dist){
 c->want=!c->ready?missing9(c,dist):c->dirty?dist*.5f:dist+(urgent?14.f:40.f);      // ground without snow before anything else: fresh tracks of a busy street would keep the builder for themselves
 if(c->state!=0)return;c->since=now;c->waits=c->touchedAt;c->state=1;c->dirty=false;c->byTouch=false;
 {std::lock_guard<std::mutex> l(jobGate);if(urgent)jobs.push_front(c);else jobs.push_back(c);}jobBell.notify_one();
}
static std::vector<Pair> spare;
static void undo(Chunk* c){                                 // a piece that was only half handed over
 if(c->next.vb){c->next.at=shot9;spare.push_back(c->next);c->next=Pair{};}if(c->half){if(c->halfway)Coat::grave.push_back({Coat::tick,c->halfway});c->halfway=nullptr;c->half=false;}c->doneV=c->doneT=0;
}
static void unpack(Chunk* c){undo(c);if(c->parcel>=0)parcels[c->parcel].taken=false;c->parcel=-1;finished--;}
static void release(Chunk* c){undo(c);
 for(auto h:{c->h,c->edge})if(h)Coat::grave.push_back({Coat::tick,h});c->h=c->edge=nullptr;if(c->vb&&c->ib){spare.push_back({c->vb,c->ib,c->vcap,c->icap,shot9});for(size_t sum=0,k=spare.size();k-->0;){sum+=spare[k].v*size_t(sizeof(Slim))+spare[k].i*2ull;if(sum>40u<<20){spare[k].vb->Release();spare[k].ib->Release();spare.erase(spare.begin()+k);}}}c->vb=nullptr;c->ib=nullptr;c->vcap=c->icap=0;
}
static D3DPOOL bufferPool=D3DPOOL_DEFAULT;static DWORD bufferUse=D3DUSAGE_WRITEONLY;      // the managed pool keeps a second copy in the game's own 4 GB
// 0 = failed, 1 = drawn from now on, 2 = goes on in a later frame, 3 = the same, and nothing was done this time. Nothing is written into a buffer the card may still read (that wait cost up to 35 ms),
// a new pair of buffers takes a frame of its own, and no frame copies more than 192 KB.
static int upload(IDirect3DDevice9* d,Chunk& c,bool rx){
 auto live=[&]{c.liveGloom=c.gloom;c.liveO=c.o;c.liveTop=c.top;c.liveBottom=c.bottom;c.liveV=c.nv;c.liveT=c.nt;c.liveWhole=c.whole;c.put=float(tick);c.liveAt=c.built;c.roofN=0;if(rx&&c.parcel>=0&&parcels[c.parcel].roofN){c.roofN=parcels[c.parcel].roofN;c.roof.assign(parcels[c.parcel].roof.begin(),parcels[c.parcel].roof.end());c.roofLit.assign(parcels[c.parcel].roofLit.begin(),parcels[c.parcel].roofLit.end());}return 1;};
 if(!c.nt){for(auto h:{c.h,c.edge})if(h)Coat::grave.push_back({Coat::tick,h});c.h=c.edge=nullptr;return live();}
 Parcel& box=parcels[c.parcel];
 if(rx){
  if(!GroundShade::materials())return 0;
  static const int kind[8]={0,2,3,7,4,1,5,6};static UINT serial=0;const int far9=T_grain>.5f?c.lv-1:c.lv,plain=far9<2?0:8;const bool half9=far9==2;      // the grain one ring further out than before (tune word grain, 0 = as before): full height to 16 m, half to 34. The chase camera looks at what lies 4 to 30 m away
        // relief only within ten metres. None on the ragged layers: they lie 2 mm over the snow and their relief sank 13 mm, so what was seen of them lay in the dark under it: black holes and rims like torn paper (Snow1481 s30 s40)
  auto cast=[&](int from,remixapi_MeshHandle& h){
   remixapi_MeshInfoSurfaceTriangles tri[10]={};UINT parts=0;
   for(int k=0;k<(from?8:10);k++){const UINT* q=box.part[k<8?from+k:8+k];if(!q[3])continue;auto& t=tri[parts++];t.vertices_values=box.rv.data()+q[0];t.indices_values=box.ri.data()+q[2];t.vertices_count=q[1];t.indices_count=q[3];const int m9=k>7?0:k==0&&T_rxrel>.01f?half9?26:plain?17:16:kind[k]+(from?8:half9?18:plain);t.material=k<8?(c.gloom>.9f&&(T_nightflat>.5f||T_nightglow>0)?GroundShade::forNight(m9):GroundShade::mat[m9]):k==8?GroundShade::lake:GroundShade::glint;}
   h=nullptr;if(!parts)return true;
   remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365b00000000ull+(uint64_t(c.lv)<<28)+(++serial&0xfffffff);me.surfaces_count=parts;me.surfaces_values=tri;return g_rx->CreateMesh(&me,&h)==REMIXAPI_ERROR_CODE_SUCCESS;};
  if(!c.half){if(!cast(0,c.halfway)){c.halfway=nullptr;return 0;}c.half=true;for(int k=8;k<16;k++)if(box.part[k][3])return 2;}
  remixapi_MeshHandle ragged=nullptr;if(!cast(8,ragged))return 0;
  for(auto h:{c.h,c.edge})if(h)Coat::grave.push_back({Coat::tick,h});c.h=c.halfway;c.edge=ragged;c.halfway=nullptr;c.half=false;return live();
 }
 Pair& to=c.next;
 if(!to.vb){                                               // a pair some other piece has left some frames ago, or a new one of a round size
  int best=-1;for(int k=0;k<int(spare.size());k++)if(shot9-spare[k].at>3&&spare[k].v>=c.nv&&spare[k].i>=c.nt&&spare[k].v<=c.nv*3+4000&&(best<0||spare[k].v<spare[best].v))best=k;
  c.doneV=c.doneT=0;
  if(best>=0){to=spare[best];spare[best]=spare.back();spare.pop_back();to.at=shot9-3;}
  else{UINT a=1024,b=3072;while(a<c.nv)a+=std::max(1024u,a/4&~1023u);while(b<c.nt)b+=std::max(1024u,b/4&~1023u);
   if(FAILED(Raw::of(d)->CreateVertexBuffer(a*sizeof(Slim),bufferUse,0,bufferPool,&to.vb,nullptr))){to=Pair{};return 0;}if(FAILED(Raw::of(d)->CreateIndexBuffer(b*2,bufferUse,D3DFMT_INDEX16,bufferPool,&to.ib,nullptr))){to.vb->Release();to=Pair{};return 0;}to.v=a;to.i=b;to.at=shot9-2;return 2;}
 }
 if(shot9-to.at<3)return 3;                                 // the last slice may still be on its way to the card
 UINT room=192u<<10;void* p=nullptr;to.at=shot9;
 if(c.doneV<c.nv){const UINT k=std::min(c.nv-c.doneV,UINT(room/sizeof(Slim)));if(FAILED(to.vb->Lock(c.doneV*sizeof(Slim),k*sizeof(Slim),&p,anew(c.doneV))))return 0;memcpy(p,box.v.data()+c.doneV,k*sizeof(Slim));to.vb->Unlock();c.doneV+=k;room-=k*sizeof(Slim);if(c.doneV<c.nv)return 2;}
 if(c.doneT<c.nt){const UINT k=std::min(c.nt-c.doneT,room/2);if(k){if(FAILED(to.ib->Lock(c.doneT*2,k*2,&p,anew(c.doneT))))return 0;memcpy(p,box.t.data()+c.doneT,k*2);to.ib->Unlock();c.doneT+=k;}if(c.doneT<c.nt)return 2;}
 if(c.vb)spare.push_back({c.vb,c.ib,c.vcap,c.icap,shot9});
 c.vb=to.vb;c.ib=to.ib;c.vcap=to.v;c.icap=to.i;to=Pair{};c.doneV=c.doneT=0;return live();
}
static Chunk* get(int lv,int x,int y){
 Chunk*& c=all[id(lv,x,y)];if(!c){c=new Chunk;c->serial=++serials;c->lv=lv;c->x=x;c->y=y;c->n=lv?32:64;made++;}
 return c;
}
// Snowfall lifts a finished piece as it is (place, no new mesh); a new one is made when that has come to a step one can see.
static float rise(const Chunk* c){return amount>0&&c->depth>0?.003f*floorf(.7f*std::min(.045f,std::max(0.f,amount-c->depth))/.003f):0.f;}       // in steps: a piece that moves is registered with the ray tracer anew
static int why[6]={};static std::vector<std::pair<float,Chunk*>> waiting;static bool held9=false;
// The track map draws a new mark in the same picture, in near pieces too: a mesh made anew only gives it finer edges. In a street with traffic each near piece was made again for every wheel, up to
// four times a second, and more than half of them came out as they were drawn already (Snow1602: 673 asked for in five seconds, 403 of them for nothing). Now a piece waits until the wheels have gone, and one that came out
// alike waits twice as long the next time, six seconds at most. The finest ring near the eye, where a boot shows its sole, goes on as before. Tune word calmer, 0 = as before.
static int by9[2][rings]={},rested9=0;      // marks that asked for a new mesh: of a piece drawn already, of one that comes in for a coarser one
static bool resting(const Chunk* c,float dist){
 if(T_calmer<.5f||rxNow||skinTest||!c->byTouch||!c->ready||!TrackMap::on||T_trails<=.01f)return false;
 const float quiet=now-c->touchedLast,first=now-c->touchedAt,age=now-c->built;if(quiet<0||first<0||age<0)return false;
 if(dist<9){if(c->lv==0)return age<.15f*(1+std::min(c->same,1));return age<.4f*(1<<std::min(c->same,2))||(quiet<.2f&&first<.6f);}
 const float k=float(1<<c->same);return age<1.5f*k||(quiet<.5f&&first<2*k);
}
// The builder has already changed c.gloom while the old mesh is still
// visible. Only upload() knows whether both parts made it onto the card.
// On a failed handover the queued value can even be current indefinitely.
static bool wrongLight(const Chunk* c){
 return rxNow&&T_rxnightjoin>.5f&&c->ready&&c->liveT&&c->lv<5&&c->liveGloom!=gloom;
}
static bool fresh(Chunk* c,float dist,bool soon=false){            // keep it up to date; true when it can be drawn
 if(tick-c->asked>2)c->touchedAt=c->waits=now;c->seen=c->asked=tick;
 if(c->state==2)waiting.push_back({c->ready?1000+dist:dist,c});
 else if(c->state==1&&c->ready&&c->cause==1)c->want=dist*.5f-8*std::max(0.f,now-c->since);      // whoever waits moves up: the pieces next to the eye, touched again and again, kept those seven metres on waiting
 else if(c->state==1&&!c->ready)c->want=missing9(c,dist);
 if(c->state)return c->ready;
 static const float often[2][rings]={{0,0,.1f,.4f,1.2f,6,12},{.12f,.22f,.5f,1.2f,3,20,30}};                 // the ray tracer builds its own structures from every new mesh
 // FusionFix: the track map shows a new mark at once, the piece built anew only makes it finer. While a wheel ran through it a near piece was made
 // again as soon as the last one lay there, five to ten times for one car. Now it waits a moment (tune word often, 0 = as before).
 static const float calm[3]={.15f,.25f,.25f};
 const int lv=c->lv;const bool none=(amount<=0)!=(c->depth<=0);const float age=now-c->built,least=std::max(often[rxNow||skinTest][lv],lv<3&&!rxNow&&!skinTest&&TrackMap::on&&T_trails>.01f?calm[lv]*T_often:0.f);int r=-1;
 if(!c->ready)r=0;else if(none)r=3;else if(age>=0&&age<least)return true;
 else if(!soon&&c->dirty&&resting(c,dist)){rested9++;return true;}
 else if(c->dirty&&!(rxNow&&rush))r=1;else if(c->marked&&laid-c->laidAt>.012f)r=2;
 else if(fabsf(c->depth-amount)>(lv<3?.015f:lv<4?.025f:.042f))r=3;
 else if(fabsf(climate.eroded-c->drift)>(lv<3?.008f:lv<5?.016f:.030f))r=4;else if(lv<5&&fabsf(climate.rate-c->rate)>.0006f)r=5;
 else if(c->toned!=tone())r=5;
 else if(wrongLight(c))r=5;
 else if(c->swift&&!halved(lv))r=3;                           // the player has slowed down: now the fine samples
 else if(fabsf(c->open-climate.open)>.16f||(climate.open<=0&&c->open>.02f)||(c->road&&lv<6&&c->glaze!=climate.glaze)||((rxNow||skinTest)&&lv<5&&c->gloom!=gloom))r=5;
 if(r>=0){why[r]++;if(r==1)by9[soon][lv]++;c->cause=r;if(r==1)c->hot=true;ask(c,dist<14||(!c->ready&&lv>=3),dist);}
 return c->ready;
}
// Finished pieces go to the graphics card nearest first, one a frame (FusionFix three: a piece takes four frames, .025 ms each, and on a bridge full of cars seventy a second are renewed: they waited 11 s, Snow1480); missing ones may go together while they stay under .3 ms.
static void deliver(){
 finishedMost=rxNow||skinTest?10:std::max(10,std::min(slotsMost,int(T_slots)));{const int f9=finished;finishedLow=std::min(finishedLow,f9);allShots++;fullShots+=f9>=finishedMost;}
 std::sort(waiting.begin(),waiting.end(),[](auto& a,auto& b){return a.first<b.first;});int n=0;
 for(auto& w:waiting){
  if(n&&((w.first>=1000&&(rxNow||T_ahead<.5f||n>=3))||n>=(!rxNow?8:T_ahead<.5f?4:now-jumpedAt>2?2:8)||spent>(finished>5?.45:.24)))break;Chunk* c=w.second;n++;
  const double t0=nowMs();const int went=upload(dev,*c,rxNow);const double took=nowMs()-t0;upMs+=took;spent+=took;upMost=std::max(upMost,took);ups++;
  if(went==3)n--;if(went>1)continue;                                     // the rest in a later frame; until then the old piece is drawn
  if(went)c->ready=true;else c->tall.clear();if(c->doneAt>0){const double w9=nowMs()-c->doneAt;waitSum+=w9;waitMost=std::max(waitMost,w9);waitN++;c->doneAt=0;}unpack(c);c->state=0;}
 if(held9)waiting.erase(std::remove_if(waiting.begin(),waiting.end(),[](auto& w){return w.second->state!=2;}),waiting.end());else waiting.clear();      // the rest goes on in the next picture
 // A finished piece nobody has asked for lately lies behind the camera or out of reach by now: its parcel is needed elsewhere.
 for(auto& p:parcels){Chunk* c=p.taken?p.whose:nullptr;if(c&&c->state==2&&tick-c->asked>2){unpack(c);c->dirty=true;c->tall.clear();c->state=0;dropped++;}}
}
// All rings stay built; only what can be seen or lights what is seen is handed over: close by a few metres behind the eye, further out
// a wide wedge, and looking down only what lies below.
static bool inView(const Chunk* c){
 P d=f.dir;d.z=0;const float flat=d.len(),s=size(c->lv),r=.72f*s,x=(c->x+.5f)*s-f.cam.x,y=(c->y+.5f)*s-f.cam.y;
 if(flat<.5f)return sqrtf(x*x+y*y)-r<12+3.2f*std::max(0.f,f.cam.z-(c->ready?c->liveBottom:f.cam.z));
 d=d*(1/flat);const float front=x*d.x+y*d.y,side=fabsf(x*d.y-y*d.x);
 return front>-r-4&&(c->lv<2||side<r*1.6f+4+1.75f*std::max(0.f,front+4));
}
static float stale=0;static long staleMany=0;                      // near pieces drawn as they were before a wheel or a foot: the longest wait, and how many longer than .4 s
static int holes=0,looks=0,lateAt[7]={};static float holeNear=999;                              // places in view where nothing could be drawn yet
static std::unordered_set<uint64_t> printed;            // 1 m squares that hold footprints
// The way the camera is going is made ready before it is needed: whatever will be taken apart within three seconds gets its finer pieces now, unseen, one ring after the other.
static void ahead(int lv,int x,int y){
 if(lv<2||(lv==2&&crispNow&&rush))return;const float s=size(lv),edge=edgeOf(lv)*T_reach,mx=(x+.5f)*s-f.cam.x,my=(y+.5f)*s-f.cam.y;float t=-1;
 for(int i=1;i<=8&&t<0;i++){const float q=i*.375f,dx=std::max(0.f,fabsf(mx-along.x*q)-.5f*s),dy=std::max(0.f,fabsf(my-along.y*q)-.5f*s);if(dx*dx+dy*dy<edge*edge)t=q;}
 if(t<0)return;bool ok=true;Chunk* k[4];
 for(int i=0;i<4;i++){k[i]=get(lv-1,2*x+(i&1),2*y+(i>>1));k[i]->seen=tick;if(!k[i]->ready){k[i]->covered=true;k[i]->need=t*pace;fresh(k[i],edge+t*pace);ok=false;}}
 if(ok)for(int i=0;i<4;i++)if(k[i]->alive)ahead(lv-1,2*x+(i&1),2*y+(i>>1));
}
static int lateRing=0;static float lateFrom=0;           // the lab: pieces of this ring from that distance on stay as they are, as if the finer ones were late
// FusionFix: where four finer pieces take the place of one, the new ones lie there whole at once and the old one fades out over them within half a second (glow.z in GroundShade.h). They shared the pixels by a pattern before: dots like a screen door on every bank:
// no edge runs through the snow and nothing jumps. blend9 = how far the newcomers are, for all that lies under the piece that gives way.
static std::vector<Chunk*> leaving;static float blend9=1;static float halfway=-1;      // halfway: the lab holds every change of ring there
static void visit(int lv,int x,int y){
 const float s=size(lv);P mid={(x+.5f)*s-f.cam.x,(y+.5f)*s-f.cam.y,0};
 float dx=std::max(0.f,fabsf(mid.x)-.5f*s),dy=std::max(0.f,fabsf(mid.y)-.5f*s);
 Chunk* c=get(lv,x,y);c->seen=tick;
 float up=c->ready&&c->alive&&c->liveT?std::max(0.f,std::max(c->liveBottom-f.cam.z,f.cam.z-c->liveTop)-4.f):0;
 float dist=sqrtf(dx*dx+dy*dy+up*up);if(dist>reachOut)return;
 if(c->ready&&!c->alive)return;
 // behind the camera only a margin is needed (light and shadow in the ray tracer)
 float flat=sqrtf(f.dir.x*f.dir.x+f.dir.y*f.dir.y);
 if(flat>.35f&&(mid.x*f.dir.x+mid.y*f.dir.y)/flat<-(rxNow?18.f:4.f)-.75f*s){if(lv>=5)fresh(c,dist);return;}      // the coarse rings stay built all round: turning the camera finds snow
 // Once taken apart it stays so a little beyond the edge: with an eye that only breathes, a piece on the edge went from one ring to the other and back.
 const float edge=edgeOf(lv)*(lv>1?T_reach:1)*(c->split?crispNow?1.16f:1.05f:1.f);
 bool deeper=lv>1?dist<edge&&!(lv==2&&crispNow&&rush):lv==1&&!rush&&dist<edge&&(printed.count(id(0,2*x,2*y))||printed.count(id(0,2*x+1,2*y))||printed.count(id(0,2*x,2*y+1))||printed.count(id(0,2*x+1,2*y+1)));
 // The finest pieces and the ones they stand in for change places only when the newcomer is up to date. A square metre of a rut lay there untouched, with a torn edge before and
 // behind it (Snow1152): its fine piece had been built when the first wheel came, or the coarse one was from before the car, and each was shown the moment it was wanted.
 if(lateRing==lv&&lv&&dist>lateFrom)deeper=false;
 const bool was=c->split;auto settled=[](const Chunk* q){return q->ready&&!q->dirty&&q->state==0;};
 // Hold the last complete set for at most three metres while a cached
 // parent changes light. Never hold it for missing or outdated children.
 if(was&&!deeper&&dist<edge+3&&wrongLight(c)&&lv>0){
  bool four=true;
  for(int i=0;i<4;i++){
   auto it=all.find(id(lv-1,2*x+(i&1),2*y+(i>>1)));
   if(it==all.end()||!it->second->ready||wrongLight(it->second)){four=false;break;}
  }
  if(four){fresh(c,dist,true);deeper=true;}
 }
 if(was&&!deeper&&lv==1&&dist<edge+3&&!settled(c)){bool four=true;for(int i=0;i<4;i++)four&=get(0,2*x+(i&1),2*y+(i>>1))->ready;if(four){fresh(c,dist,true);deeper=true;}}
 c->split=false;
 if(deeper){
  Chunk* k[4];bool ok=true;
  for(int i=0;i<4;i++){k[i]=get(lv-1,2*x+(i&1),2*y+(i>>1));k[i]->seen=tick;k[i]->covered=c->ready;k[i]->need=dist-edge;const bool wait9=!was&&c->ready&&((lv==1&&!settled(k[i]))||
    (c->liveT&&lv<5&&!wrongLight(c)&&wrongLight(k[i])));if(!k[i]->ready||wait9){if(!fresh(k[i],dist,wait9)||wait9)ok=false;}}
  if(ok){c->split=true;if(!was&&!rxNow&&c->drawn+1==tick)c->gave=now;const float had=blend9,t=halfway>=0&&c->gave>-9?halfway:T_blend>.01f?(now-c->gave)/T_blend:1;
   if(t>=0&&t<1&&!rxNow&&c->ready&&c->liveT){blend9=std::min(blend9,std::max(.02f,t));c->share=-std::max(.02f,t);leaving.push_back(c);}
   for(int i=0;i<4;i++)visit(lv-1,2*x+(i&1),2*y+(i>>1));blend9=had;return;}
  if(lv>1&&c->ready&&dist<40&&inView(c)){lateMany++;lateAt[lv]++;lateNear=std::min(lateNear,dist);}
 }else if(lv>1&&pace>2&&T_ahead>.5f)ahead(lv,x,y);
 if(fresh(c,dist)&&c->liveT){c->share=blend9;shown.push_back(c);}
 else if(!c->ready){int any=0;if(lv>1)for(int i=0;i<4;i++){Chunk* q=get(lv-1,2*x+(i&1),2*y+(i>>1));q->seen=tick;any+=q->ready;if(q->ready&&q->liveT){q->share=blend9;shown.push_back(q);}}
  if(any<4&&inView(c)){holes++;holeNear=std::min(holeNear,dist);}}
}
static void lose(){                                      // the device is reset: buffers of the default pool have to go first, the pieces are built anew
 TrackMap::lose();
 for(auto& e:all){Chunk* c=e.second;if(c->next.vb){c->next.vb->Release();c->next.ib->Release();c->next=Pair{};c->doneV=c->doneT=0;}if(c->vb)c->vb->Release();if(c->ib)c->ib->Release();if(c->vb||c->ib){c->ready=false;c->liveT=c->liveV=0;}c->vb=nullptr;c->ib=nullptr;c->vcap=c->icap=0;}for(auto& p:spare){p.vb->Release();p.ib->Release();}spare.clear();shown.clear();leaving.clear();
}
#include "Strips.h"
#include "Floors.h"
static void update(IDirect3DDevice9* d,bool rx){
 {static bool read9=false;if(!read9){read9=true;const std::string ini=g_dir+"..\\VIWinter\\VIWinter.ini";struct{const char* k;float* t;}s9[]={{"ClearJunctions",&T_keep},{"TracksGiveWay",&T_giveway},{"SnowFieldOrder",&T_field},{"LaneLists",&T_lanelists},{"SnowHelpers",&T_help},{"SnowAhead",&T_ahead},{"SnowParcel",&T_snowparcel},{"RxRoadRim",&T_rxrim},{"RxNightJoins",&T_rxnightjoin},{"RxStripsReset",&T_rxreset},{"OwnTrack",&T_own}};for(auto& s:s9)if(!GetPrivateProfileIntA("Winter",s.k,1,ini.c_str()))*s.t=0;
   Log("snow ground: junctions kept clear %d, helpers %d, ahead %d, own track %d",int(T_keep),int(T_help),int(T_ahead),int(T_own));}}
 if(Decor::ready&&f.decor>0)Standing::step();
 Footings::enabled.store(Decor::ready&&f.decor>0&&(int(T_parts)&16),std::memory_order_relaxed);
 if(!gloomFixed){const float q=rx?f.night*T_nrel:0;if(q>gloom+.33f)gloom=std::min(1.f,gloom+.5f);else if(q<gloom-.33f)gloom=std::max(0.f,gloom-.5f);}
 // From 80 pictures a second on the pieces are chosen in every second picture and the track map goes on in those between: a car at 20 m/s moves 13 cm meanwhile, and
 // every piece is drawn from the same list with the camera of its own picture. A jump, a fast turn or a slow picture chooses at once.
 static double lastAt=0;static bool keep9=false,mapped=false;static P eye9,dir9;const double t9=nowMs();const bool swift9=fast(16)&&!rx&&!skinTest&&t9-lastAt<12.5;lastAt=t9;shot9++;
 // While the eye has hardly moved since the last choice they are chosen in every fourth picture only (tune word choose, 2 = in every second as before); as long as one piece fades into another, in every second.
 static int kept9=0;keep9=swift9&&kept9<(leaving.empty()?std::max(1,int(T_choose)-1):1)&&!shown.empty()&&amount>0&&(f.cam-eye9).len()<.6f&&f.dir.dot(dir9)>.9986f;kept9=keep9?kept9+1:0;const bool map9=!swift9||(keep9&&T_choose<3)||!mapped;mapped=map9;held9=swift9;
 Rolling::follow(rx);if(rx||skinTest)TrackMap::on=false;else{changed=TrackMap::touch;Frost::lap("rolled lanes");if(map9)TrackMap::step(d);Frost::lap("track map");}
 {static P was={};static float at=0;const float dt=f.time-at;if(dt>.02f||dt<0){if(dt<0)jumpedAt=f.time;const float v=(f.cam-was).len()/std::max(.02f,dt);if(v<90&&dt>0){pace+=(v-pace)*std::min(1.f,dt*2.5f);along=along+((f.cam-was)*(1/std::max(.02f,dt))-along)*std::min(1.f,dt*2.5f);}else if(v>=90){along={};jumpedAt=now;}const bool soon=(rx||skinTest)&&T_ahead>.5f;hurry=hurry?pace>(soon?3.f:T_ahead>.5f?5.5f:7.f):pace>(soon?6.f:T_ahead>.5f?8.f:11.f);rush=T_ahead>.5f&&pace>(rush?6.f:8.f);crispNow=(rx||skinTest)&&T_rxcrisp>.5f;flying=pace>(flying?30.f:T_rxcrisp>1.5f?1e6f:34.f);was=f.cam;at=f.time;}}
 Land::eyeX=homeX=f.cam.x;Land::eyeY=homeY=f.cam.y;Land::eyeZ=f.cam.z;{const float l9=sqrtf(f.dir.x*f.dir.x+f.dir.y*f.dir.y),i9=l9>.3f?1/l9:0.f;viewX=f.dir.x*i9;viewY=f.dir.y*i9;}if(keep9){spent=0;deliver();Frost::lap("ground uploads");return;}eye9=f.cam;dir9=f.dir;shown.clear();leaving.clear();blend9=1;tick++;spent=0;waiting.clear();rxNow=rx;if(all.empty())wide=rx||skinTest;dev=d;if(!Land::file||(amount<=0&&all.empty()))return;
 if(!running){running=true;HANDLE h=CreateThread(nullptr,0,work,nullptr,0,nullptr);if(h){SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);CloseHandle(h);}}
 {
  static std::vector<Touch> list;list.clear();
  if(std::unique_lock<std::mutex> l(guard,std::try_to_lock);l.owns_lock()){list.swap(touched);touchedSet.clear();              // each place once until it is collected here, none is ever dropped
   for(auto k:printedNew)printed.insert(id(0,k.first>>wide,k.second>>wide));printedNew.clear();
   if((tick&255)==0){printed.clear();for(auto& s:contacts)if(s.load>0&&.6f*(laid-s.at)<s.deep)for(int j=-1;j<=1;j+=2)for(int i=-1;i<=1;i+=2)printed.insert(id(0,down(s.p.x+i*.2f)>>wide,down(s.p.y+j*.2f)>>wide));}}
  for(auto& p:list)for(int lv=0;lv<=(TrackMap::on&&!p.hot?std::min(p.top,TrackMap::ring-1):p.top);lv++){
   int x0=(p.x*16-2)>>(4+lv+wide),x1=(p.x*16+17)>>(4+lv+wide),y0=(p.y*16-2)>>(4+lv+wide),y1=(p.y*16+17)>>(4+lv+wide);
   for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){auto it=all.find(id(lv,x,y));if(it!=all.end()){Chunk* q=it->second;if(!q->dirty){q->touchedAt=now;q->byTouch=true;}q->touchedLast=now;q->dirty=true;}}
  }
 }
 {static float was9=0;if(T_oldground!=was9){was9=T_oldground;for(auto& e:all){e.second->dirty=true;e.second->byTouch=false;}Log("test: the ground is built as %s",was9>.5f?"before":"now");}}          // test word oldground
 // Streets and roofs that changed places under a cornice (Land::ledge): once, when the eye passes the height of that edge.
 if(!Land::flipped.empty()){static std::vector<int> turned;turned.clear();if(std::unique_lock<std::mutex> l(Land::gate,std::try_to_lock);l.owns_lock())turned.swap(Land::flipped);
  if(!turned.empty()){static std::vector<BYTE> hit;hit.assign(660*425,0);for(int id:turned)hit[id]=1;int n=0;
   for(auto& e:all){Chunk& c=*e.second;const float s=size(c.lv);const int i0=std::max(0,down((c.x*s+2319.75f)/8)),i1=std::min(659,down(((c.x+1)*s+2319.75f)/8)),j0=std::max(0,down((c.y*s+1199.75f)/8)),j1=std::min(424,down(((c.y+1)*s+1199.75f)/8));
    bool any=false;for(int j=j0;j<=j1&&!any;j++)for(int i=i0;i<=i1&&!any;i++)any=hit[i+660*j]!=0;if(any){c.dirty=true;c.byTouch=false;n++;}}
   static int told=0;if(told++<20)Log("cornices: %d tiles changed sides, %d pieces built again",int(turned.size()),n);}}
 // The real heights arrived after the piece was built (a jump across the map): the spikes of the half-metre grid stayed until the eye moved on. Far rings are built anew on the way here anyway.
 if(!Land::fitted.empty()){static std::vector<int> late;late.clear();if(std::unique_lock<std::mutex> l(Land::gate,std::try_to_lock);l.owns_lock())late.swap(Land::fitted);
  if(!late.empty()){static std::vector<BYTE> hit;hit.assign(660*425,0);for(int id:late)hit[id]=1;int n=0;
   for(auto& e:all){Chunk& c=*e.second;if(c.lv>4)continue;const float s=size(c.lv);const int i0=std::max(0,down((c.x*s+2319.75f)/8)),i1=std::min(659,down(((c.x+1)*s+2319.75f)/8)),j0=std::max(0,down((c.y*s+1199.75f)/8)),j1=std::min(424,down(((c.y+1)*s+1199.75f)/8));
    bool any=false;for(int j=j0;j<=j1&&!any;j++)for(int i=i0;i<=i1&&!any;i++)any=hit[i+660*j]!=0;if(any){c.dirty=true;c.byTouch=false;n++;}}
   static int told=0;if(n&&told++<20)Log("real heights: %d tiles, %d pieces near the eye built again",int(late.size()),n);}}
 if(amount>0){
  const float big=size(rings-1);const int bx=down(f.cam.x/big),by=down(f.cam.y/big),most=int(reachOut/big)+1;
  for(int r=0;r<=most;r++)for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++)if(std::max(abs(i),abs(j))==r)visit(rings-1,bx+i,by+j);
 }
 for(auto c:shown)c->drawn=tick;
 {static int was9=0,none9=0;late9=lateMany!=was9||holes!=none9;was9=lateMany;none9=holes;}
 looks++;for(auto c:shown)if(c->lv<3&&(c->state||(c->dirty&&!(rxNow&&rush)&&(T_calmer<.5f||!c->byTouch)))&&c->cause==1){const float old=now-(c->state?c->waits:c->touchedAt);if(old<60){stale=std::max(stale,old);staleMany+=old>.4f;}}
 Frost::lap("ground pieces chosen");deliver();if(rx)stripsStep();Frost::lap("ground uploads");
 // What lies outside the reach of its ring goes within a second, the rest a while after it was last seen.
 // Not more than 16 in a frame: after a jump across the city all 660 went at once, 16 ms.
 static bool more=false;
 if((tick&15)==0||more){
  more=false;int left=0;for(auto it=all.begin();it!=all.end();){Chunk* c=it->second;const float s=size(c->lv),dx=std::max(0.f,fabsf((c->x+.5f)*s-f.cam.x)-.5f*s),dy=std::max(0.f,fabsf((c->y+.5f)*s-f.cam.y)-.5f*s),d=sqrtf(dx*dx+dy*dy);
   const bool outside=d>(c->lv>=rings-1?reachOut+20:edgeOf(c->lv+1)*T_reach*1.25f+4);
   if(c->hot&&c->state==0&&now-c->built>25){c->hot=false;std::vector<short>().swap(c->tall);std::vector<Look>().swap(c->look);}
   if(tick-c->seen>(outside?20u:400u)&&c->state!=1){if(left++==16){more=true;break;}if(c->ready&&c->alive&&!c->drawn)unseen9++;gone9++;if(c->state==2)unpack(c);release(c);delete c;it=all.erase(it);continue;}
   ++it;}
 }
}
static float drop(const Chunk* c){float s=size(c->lv),x=(c->x+.5f)*s-f.cam.x,y=(c->y+.5f)*s-f.cam.y;return rxNow?.02f*floorf(17.f*smooth((sqrtf(x*x+y*y)-reachOut+70)/60)):0.f;}
// Wheels that go through standing water and mush throw it: heavy drops to the side and back, a little mist at speed.
static float waterAt(float x,float y,float z){
 for(int lv=0;lv<4;lv++){const float g=size(lv);const int a=down(x/g),b=down(y/g);auto it=all.find(id(lv,a,b));if(it==all.end()||!it->second->ready||it->second->state!=0)continue;
  const Chunk& c=*it->second;if(z<c.liveBottom-1.2f||z>c.liveTop+1.4f)return 0;return c.water[std::min(7,int((x/g-a)*8))+8*std::min(7,int((y/g-b)*8))]/255.f;}
 return 0;
}
// Through a slush lake a wheel throws a sheet to the side and pushes rings over the water: the last four of them, for the shader.
struct Ring{P p;float at,hard;};static Ring rings4[4]={{{},-99,0},{{},-99,0},{{},-99,0},{{},-99,0}};static int ringNext=0;
static void rings5(IDirect3DDevice9* d){float c[4][4];for(int i=0;i<4;i++){const Ring& q=rings4[i];const float age=f.time-q.at;const bool on=age>=0&&age<3.2f;c[i][0]=q.p.x;c[i][1]=q.p.y;c[i][2]=on?.25f+1.5f*age:-9;c[i][3]=on?q.hard*sq(1-age/3.2f):0;}d->SetPixelShaderConstantF(6,c[0],4);}
// Height of the finished snow at a place close by; false where water stands or nothing is built yet.
static bool surface(float x,float y,float near_,float& z){
 for(int lv=0;lv<3;lv++){const float g=size(lv);const int a=down(x/g),b=down(y/g);auto it=all.find(id(lv,a,b));if(it==all.end()||!it->second->ready||it->second->state!=0)continue;const Chunk& c=*it->second;
  const float u=(x/g-a)*8,v=(y/g-b)*8;const int i=std::min(7,int(u)),j=std::min(7,int(v));if(c.water[i+8*j]>60)return false;const short* q=c.skin9+i+9*j;z=c.o.z+.001f*mix(mix(q[0],q[1],u-i),mix(q[9],q[10],u-i),v-j);return fabsf(z-near_)<2.5f;}
 return false;
}
static void splash(bool rx){
 struct Was{P p;float at,owed;};static std::unordered_map<int,Was> was;static float asked=0;
 const auto* s=LivePose::current(rx);if(!s||amount<=0||wetness()<.1f)return;if(f.time-asked>20||f.time<asked){asked=f.time;was.clear();}
 for(int i=0;i<s->n;i++){
  const CarRow& c=s->row[i];const P o={c.p[0],c.p[1],c.p[2]},x={c.x[0],c.x[1],c.x[2]},y={c.y[0],c.y[1],c.y[2]};const P off=o-f.cam;if(off.dot(off)>38*38||c.z[2]<.6f)continue;
  auto it=was.find(c.handle);if(it==was.end()){was[c.handle]={o,f.time,0};continue;}
  Was& w=it->second;const float dt=f.time-w.at;if(dt<.004f)continue;P v=(o-w.p)*(1/dt);w.p=o;w.at=f.time;const float go=v.len();if(dt>.25f||go<2.5f||go>75){w.owed=0;continue;}
  static Wet::Near road;const float damp=wetness(),miss=Wet::missing(damp,smooth(climate.open*2.4f-.5f)*smooth(damp*2.2f));const bool lakes=Wet::lakes();float sheet=0,deep[4]={};
  float rate=0;P at[4];float wet[4];
  for(int k=0;k<4;k++){at[k]=o+x*(k&1?.80f:-.80f)+y*(k&2?1.38f:-1.38f);at[k].z-=.45f;wet[k]=waterAt(at[k].x,at[k].y,o.z);rate+=wet[k];if(lakes&&wet[k]>.5f){deep[k]=sat((Wet::hollow(at[k].x,at[k].y,road)-miss)*.22f);sheet+=deep[k];}}
  if(rate<.15f){w.owed=0;continue;}
  if(sheet>.2f&&f.time-rings4[(ringNext+3)&3].at>.16f){int k=0;for(int e=1;e<4;e++)if(deep[e]>deep[k])k=e;rings4[ringNext]={at[k],f.time,std::min(1.f,.25f+go*.06f)*deep[k]};ringNext=(ringNext+1)&3;}
  w.owed=std::min(sheet>.2f?26.f:14.f,w.owed+dt*(rate*std::min(150.f,go*9.f)+sheet*std::min(260.f,go*17.f)));
  for(;w.owed>=1;w.owed-=1){
   int k=int(Blow::rnd()*4)&3;if(wet[k]<Blow::rnd()*.8f)continue;const float side=k&1?1.f:-1.f,hard=std::min(1.f,go/16);
   P from=at[k]+x*(side*Blow::rnd(.06f,.16f))+y*Blow::rnd(-.25f,.10f);
   P kick=v*Blow::rnd(.18f,.62f)+x*(side*go*Blow::rnd(.04f,.20f))+P{0,0,Blow::rnd(.4f,1.1f)+hard*Blow::rnd(.2f,1.9f)};
   if(deep[k]>Blow::rnd()){                             // a fan of water, low and wide, highest at speed
    kick=v*Blow::rnd(.22f,.66f)+x*(side*(.6f+go*Blow::rnd(.12f,.40f)))+P{0,0,Blow::rnd(.6f,1.3f)+hard*Blow::rnd(.4f,3.2f)};
    Blow::puff(from,kick,{0,0,0},Blow::rnd(.009f,.027f),0,Blow::rnd(.40f,.95f),.85f,Blow::DROP);continue;}
   Blow::puff(from,kick,{0,0,0},Blow::rnd(.005f,.016f),0,Blow::rnd(.30f,.75f),.82f,Blow::DROP);}
 }
}
static UINT placed=0,frames=0;
static void placeAll(){
 const unsigned kind=REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP;frames++;Keep::now=true;
 for(auto c:shown){if(!inView(c))continue;
  const Item at{{c->liveO.x,c->liveO.y,c->liveO.z+.002f*floorf(500*rise(c)+.5f)-.02f*floorf(50*drop(c)+.5f)},1,0,1,0};placed+=(c->h!=nullptr)+(c->edge!=nullptr);
  g_solidMesh=true;if(c->h)place(c->h,7,at,nullptr,kind);g_solidMesh=false;if(c->edge)place(c->edge,7,at,nullptr,kind);}
 Keep::now=false;placeStrips();placeFloors();
}
static int wouldPlace(){int n=0;for(auto c:shown)if(inView(c))n+=1+c->ragged;return n;}       // the lab has no ray tracer to ask
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back,void (*shelves)(IDirect3DDevice9*)=nullptr){
 if((shown.empty()&&!shelves)||!GroundShade::program(d))return;
 GroundShade::turn(d);
 Lamps::bind(d);{float g[4]={T_lamp,Wet::glitter()?0.f:1.f,0,0};d->SetPixelShaderConstantF(4,g,1);}
 TrackMap::bind(d);d->SetVertexShader(GroundShade::vsh);d->SetVertexShaderConstantF(10,Steady::depth(),1);d->SetPixelShader(GroundShade::psh);d->SetTexture(0,GroundShade::snow);d->SetTexture(2,GroundShade::lane);d->SetTexture(3,GroundShade::laneN);d->SetTexture(4,GroundShade::pack);
 d->SetTexture(5,GroundShade::clods);d->SetTexture(6,GroundShade::rolled);
 for(int s:{0,2,3,4,5,6}){d->SetSamplerState(s,D3DSAMP_ADDRESSU,1);d->SetSamplerState(s,D3DSAMP_ADDRESSV,1);d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(s,D3DSAMP_MAXMIPLEVEL,0);
  d->SetSamplerState(s,D3DSAMP_MAXANISOTROPY,DWORD(std::max(1.f,T_gaf)));d->SetSamplerState(s,D3DSAMP_MINFILTER,T_gaf>1?3:2);d->SetSamplerState(s,D3DSAMP_MAGFILTER,2);d->SetSamplerState(s,D3DSAMP_MIPFILTER,2);}
 const int test=int(T_gtest);const bool open9=test!=2;d->SetRenderState(D3DRS_ALPHABLENDENABLE,open9);d->SetRenderState(D3DRS_ALPHATESTENABLE,open9);d->SetRenderState(D3DRS_ALPHAREF,8);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 {float cam[4]={f.cam.x,f.cam.y,f.cam.z,0};d->SetVertexShaderConstantF(8,cam,1);P h=f.dir;h.z=0;h=f.cam+h.unit()*2000.f;const float hy=h.x*vp[1]+h.y*vp[5]+h.z*vp[9]+vp[13],hw=h.x*vp[3]+h.y*vp[7]+h.z*vp[11]+vp[15];horizon=hw>1?.5f-.5f*hy/hw:.3f;float hz[4]={horizon,reachOut,1-smooth((amount-.028f)/.030f),fmodf(f.time,2000.f)};d->SetPixelShaderConstantF(2,hz,1);}rings5(d);
 if(!sunFixed)sunlight=Wet::glitter()?sat(1.15f-2.3f*Storm::skyShut()):0;
 float mode[4]={sunlight,sampledScene?1.f:0.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);
 {float red[9][4]={};int n=0;for(auto& s:stains)if(s.r>0&&n<8&&(s.p-f.cam).len()<45){const float show=shows(s);if(show<=.01f)continue;red[++n][0]=s.p.x;red[n][1]=s.p.y;red[n][2]=s.r;red[n][3]=show;}red[0][0]=float(n);d->SetPixelShaderConstantF(20,red[0],9);}
 if(!slimLayout&&FAILED(d->CreateVertexDeclaration(slimParts,&slimLayout)))return;d->SetVertexDeclaration(slimLayout);
 float m[4]={0,0,0,1};
 // The list of the cars can miss for a frame (its marker comes late): the last one stands in, or every shade under a car would go out and on.
 static const LivePose::Snap* held=nullptr;static LONG heldSeq=0;static int heldFor=0;const LivePose::Snap* seen=LivePose::current(false);
 if(seen){held=seen;heldSeq=seen->seq;heldFor=0;}else if(held&&held->seq==heldSeq&&++heldFor<5){seen=held;if(SnowMarks::on())SnowMarks::put("U cars late");}
 // The four nearest to the eye count where there are more: in the order of the game's own list they changed places from frame to frame.
 static int order[128];static float away[128];const int cars9=seen?std::min(seen->n,128):0;for(int i=0;i<cars9;i++){order[i]=i;away[i]=sq(seen->row[i].p[0]-f.cam.x)+sq(seen->row[i].p[1]-f.cam.y);}std::sort(order,order+cars9,[](int a,int b){return away[a]<away[b];});
 // The snow compositor used the same four-metre rectangle for every vehicle.
 // Copy each rig once per frame. Marking a parked bike does not require wheel motion.
 struct Footprint{float half,wide,shift;};
 auto footprint=[](const Rolling::Rig& g)->Footprint{
  if(!(g.fx<.30f && g.rx<.30f))return {2.f,.78f,0.f};
  const float span=g.fy-g.ry;
  if(!(span>.65f && span<3.f && fabsf(g.fy)<2.4f && fabsf(g.ry)<2.4f))return {.74f,.09f,0.f};
  // GroundShade adds a soft .30 m falloff. Keep the core narrow enough to
  // attenuate the occlusion under an open frame and end it at the two axles.
  return {span*.5f,std::max(.065f,std::min(.14f,.60f*g.w)),.5f*(g.fy+g.ry)};
 };
 Footprint contactBox[128];
 if(cars9){
  std::lock_guard<std::mutex> lock(Rolling::gate);
  for(int k=0;k<cars9;k++){
   const auto it=Rolling::rigs.find(seen->row[k].handle);
   contactBox[k]=it==Rolling::rigs.end()?Footprint{2.f,.78f,0.f}:footprint(it->second);
  }
 }
 bool plain=true;float share9=1;const bool straight=fast(32)&&DIP_og&&SetVSCF_og;
 // Which shader a piece needs: how near it begins, and whether any lamp counts (GroundShade.h, LEAN). One second after the start all of them have been drawn once, a pixel each: the driver finishes a shader at its first use.
 const int how=GroundShade::old9?0:int(T_gshade);const bool day=how&2&&f.night==0;IDirect3DPixelShader9* bound=GroundShade::psh;int by[4]={};
 auto near_=[&](const Chunk* c){const float s=size(c->lv),dx=std::max(0.f,fabsf(c->liveO.x+.5f*s-f.cam.x)-.5f*s-1),dy=std::max(0.f,fabsf(c->liveO.y+.5f*s-f.cam.y)-.5f*s-1);return dx*dx+dy*dy;};
 auto shader9=[&](int zone,bool cars){IDirect3DPixelShader9* p=how?GroundShade::lean[(how&1?zone:0)*4+(day?2:0)+cars]:nullptr;return p?p:cars?GroundShade::pshCars:GroundShade::psh;};
 static std::vector<Chunk*> sorted;sorted.assign(shown.begin(),shown.end());if(T_gsort>.5f){for(auto c:sorted)c->far9=near_(c);std::sort(sorted.begin(),sorted.end(),[](Chunk* a,Chunk* b){return a->far9<b->far9;});}sorted.insert(sorted.end(),leaving.rbegin(),leaving.rend());bool over9=false;      // after all whole ones, the coarsest last
 RECT old9={};if(test==1){d->GetScissorRect(&old9);const RECT one={0,0,1,1};d->SetScissorRect(&one);d->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);}
 for(auto c:sorted){
  if(!c->vb||!c->ib)continue;
  // The middle of the snow it carries, not its origin: that lies at the lowest ground of the square, and a street on a bridge 26 m above the
  // shore was taken for something far below the picture and left out, a hole 8 m wide in the snow of the bridge.
  const float s=size(c->lv),tall=std::max(0.f,.5f*(c->liveTop-c->liveBottom));P v=P{c->liveO.x+.5f*s,c->liveO.y+.5f*s,.5f*(c->liveTop+c->liveBottom)}-f.cam;const float front=v.dot(f.dir),r=.72f*s+1+tall;
  if(front<-r||fabsf(v.dot(right))>r*1.3f+1.45f*std::max(front,0.f)||fabsf(v.dot(up))>r*1.3f+std::max(front,0.f))continue;
  m[0]=c->liveO.x;m[1]=c->liveO.y;m[2]=c->liveO.z-drop(c)+rise(c); m[3]=edgeOf(std::min(rings,c->lv+1))*(c->lv?T_reach:1);{const float at[4]={place(c->o.x),place(c->o.y),!TrackMap::on||c->lv>5?0.f:c->lv>=TrackMap::ring?1.f:T_trails>.01f?2.f:0.f,float(c->lv-1)};
   if(straight){const float all9[12]={m[0],m[1],m[2],m[3],f.cam.x,f.cam.y,f.cam.z,0,at[0],at[1],at[2],at[3]};SetVSCF_og(d,7,all9,3);}      // place, eye and sheet in one call, past our own hooks
   else{d->SetVertexShaderConstantF(9,at,1);d->SetVertexShaderConstantF(7,m,1);}}
  // Cars over this piece: the closest four. Their underside keeps the sky off the snow.
  int got=0;float box[8][4];
  if(seen&&c->lv<6)for(int i9=0;i9<cars9&&got<4;i9++){const CarRow& q=seen->row[order[i9]];const float dx=std::max(0.f,fabsf(q.p[0]-c->o.x-.5f*s)-.5f*s),dy=std::max(0.f,fabsf(q.p[1]-c->o.y-.5f*s)-.5f*s);
   if(dx*dx+dy*dy>10||q.z[2]<.5f||q.p[2]<c->liveBottom-1||q.p[2]>c->liveTop+2.5f)continue;
   const Footprint &fp=contactBox[order[i9]];
   box[got][0]=q.p[0]+q.y[0]*fp.shift;box[got][1]=q.p[1]+q.y[1]*fp.shift;box[got][2]=q.p[2]+q.y[2]*fp.shift;box[got][3]=fp.half;
   box[4+got][0]=q.y[0];box[4+got][1]=q.y[1];box[4+got][2]=fp.wide;box[4+got][3]=0;got++;}
  if(got||!plain){for(int i=got;i<4;i++){memset(box[i],0,16);memset(box[4+i],0,16);box[i][2]=-9e3f;}d->SetPixelShaderConstantF(10,box[0],8);plain=!got;}
  const float dd=near_(c);const int zone=dd>93*93?3:dd>60*60?2:dd>22*22?1:0;if((test==3&&zone)||(test==4&&!zone))continue;by[zone]++;
  if(auto want=shader9(zone,got>0);want!=bound)d->SetPixelShader(bound=want);
  if(SnowMarks::on())SnowMarks::piece(c->serial,c->lv,c->x,c->y,c->put,c->cause,int(floorf((rise(c)-drop(c))*1000+.5f)),got);
  const float gives=c->share<0?c->share:1;if(gives!=share9){share9=gives;float g[4]={T_lamp,Wet::glitter()?0.f:1.f,share9>=1?0.f:share9,T_ffprint>.5f?1.f:0.f};d->SetPixelShaderConstantF(4,g,1);}
  // Tested 4 mm nearer for each metre of distance, or the two surfaces, all but one there, would fight for the pixels. It leaves no depth behind.
  if((gives<0)!=over9){over9=gives<0;const float* z9=Steady::depth();const float near9[4]={z9[0],over9?z9[1]/(1-.004f):z9[1],0,0};d->SetVertexShaderConstantF(10,near9,1);d->SetRenderState(D3DRS_ZWRITEENABLE,!over9);}
  d->SetStreamSource(0,c->vb,0,sizeof(Slim));d->SetIndices(c->ib);if(straight)DIP_og(d,D3DPT_TRIANGLELIST,0,0,c->liveV,0,c->liveT/3);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,c->liveV,0,c->liveT/3);
  if(GroundShade::warmed<16&&!test&&how){      // two in each of the first frames, with this very piece and one pixel
   RECT was={};d->GetScissorRect(&was);const RECT one={0,0,1,1};d->SetScissorRect(&one);d->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);
   for(int i=0;i<2&&GroundShade::warmed<16;i++)if(auto p=GroundShade::lean[GroundShade::warmed++]){d->SetPixelShader(bound=p);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,c->liveV,0,c->liveT/3);}
   d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);d->SetScissorRect(&was);}
 }
 if(test==1){d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);d->SetScissorRect(&old9);}if(test==2){d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,TRUE);}
 static const bool qa9=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(qa9){static DWORD said=0;if(GetTickCount()-said>10000){said=GetTickCount();size_t t9=0;for(auto c:shown)t9+=c->liveT/3;Log("ground on the card: pieces by distance %d %d %d %d, %u triangles in all pieces, shaders %d day %d, sharpness %.0f, test %d, near first %.0f",by[0],by[1],by[2],by[3],UINT(t9),how,int(day),T_gaf,test,T_gsort);}}
 if(SnowMarks::on()){SnowMarks::value(0,"U night",f.night,.01f);SnowMarks::value(1,"U sun",sunlight,.02f);SnowMarks::value(2,"U snow",amount,.002f);SnowMarks::value(3,"U scene",sampledScene?1.f:0.f,.5f);SnowMarks::value(4,"U sheets",TrackMap::on?1.f:0.f,.5f);SnowMarks::close();}
 // Same shader, samplers, sun, lamp field, scene haze and depth surface.
 if(over9){d->SetVertexShaderConstantF(10,Steady::depth(),1);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);}
 if(share9<1){float g[4]={T_lamp,Wet::glitter()?0.f:1.f,0,0};d->SetPixelShaderConstantF(4,g,1);}
 if(shelves){d->SetPixelShader(GroundShade::psh);shelves(d);}
 d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ALPHAREF,65);
 d->SetTexture(2,nullptr);d->SetTexture(3,nullptr);for(int s:{4,5,6,7})d->SetTexture(s,nullptr);d->SetSamplerState(0,D3DSAMP_MINFILTER,2);
 TrackMap::unbind(d);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
static void report(){TrackMap::report();stripsReport();TrackMemory::report();lockReport();int solid=0;{size_t gpu=0;for(auto& e:all)gpu+=e.second->vcap*sizeof(Slim)+e.second->icap*2;for(auto& p:spare)gpu+=p.v*sizeof(Slim)+p.i*2;const double M=1048576.;const double a=pooledBytes(0)/M,b=pooledBytes(1)/M,c=pooledBytes(2)/M,t=Land::room*sizeof(Land::Tile)/M,p=limit*sizeof(Patch)/M,l=(Lanes::all.capacity()*sizeof(Lanes::Packed)+(Lanes::index.capacity()+Lanes::first.capacity())*4)/M;
  Log("snow holes: %.2f places in view without snow yet, a frame, the nearest %.0f m away",looks?holes/double(looks):0,holes?holeNear:0.f);holeNear=999;Log("snow late: %.2f coarse pieces a frame in view within 40 m where the finer ones were not ready, the nearest %.0f m; stood in for: ring 2 %d, 3 %d, 4 %d, 5 %d",looks?lateMany/double(looks):0,lateMany?lateNear:0.f,lateAt[2],lateAt[3],lateAt[4],lateAt[5]);lateMany=0;memset(lateAt,0,sizeof lateAt);lateNear=999;Log("snow behind wheels and feet: a near piece waited %.2f s at most, %.2f a frame longer than .4 s",stale,looks?staleMany/double(looks):0);stale=0;staleMany=0;holes=looks=0;
  Log("snow memory: %.0f MB = samples %.1f, parcels %.1f (%d of %d in use at most), bench %.1f, survey tiles %.1f, tracks %.1f, lanes %.1f; graphics card %.0f MB; pace %.0f m/s",a+b+c+t+p+l,a,b,finishedPeak,int(finishedMost),c,t,p,l,gpu/M,pace);
  Log("snow waiting for the card: %d pieces, %.0f ms each, %.0f at most; %d to %d of %d slots taken, all of them in %u of %u pictures",waitN,waitN?waitSum/waitN:0.,waitMost,finishedLow>98?0:finishedLow,finishedPeak,int(finishedMost),fullShots,allShots);finishedPeak=0;finishedLow=99;fullShots=allShots=0;waitSum=waitMost=0;waitN=0;}
 Rolling::report();{int by[rings]={};for(auto c:shown)by[c->lv]++;Log("snow pieces shown by ring: %d %d %d %d %d %d %d",by[0],by[1],by[2],by[3],by[4],by[5],by[6]);}for(auto c:shown)solid+=c->liveWhole;Log("snow chunks %u solid %d shown %u rebuilt %d build %.2f ms each, depth %.3f",UINT(all.size()),solid,UINT(shown.size()),rebuilt,rebuilt?buildMs/rebuilt:0,amount);if(rebuilt){Log("snow build, ms a piece: samples %.2f bed %.2f marks %.2f relief %.2f surface %.2f skins %.2f parcel %.2f; %d jobs dropped, out of reach by then",lap[0]/rebuilt,lap[1]/rebuilt,lap[2]/rebuilt,lap[3]/rebuilt,lap[4]/rebuilt,lap[5]/rebuilt,lap[6]/rebuilt,int(dropped));memset(lap,0,sizeof lap);dropped=0;Log("snow beds: %d taken from the cache, %d worked out",bedHits,bedNew);bedHits=bedNew=0;}if(gone9)Log("snow pieces out of reach: %d, %d of them made and never drawn",gone9,unseen9);gone9=unseen9=0;{std::string s9;for(int o=0;o<2;o++){s9+=o?" | coming in":"drawn";for(int k=0;k<5;k++)s9+=" "+std::to_string(by9[o][k]);}Log("snow marks asked for by ring: %s; put off %d times",s9.c_str(),rested9);memset(by9,0,sizeof by9);rested9=0;}if(rebuilt)Log("snow asked: %d missing, %d touched, %d filling, %d deeper, %d wind, %d rate",why[0],why[1],why[2],why[3],why[4],why[5]);;if(alike||differ[0])Log("snow pieces worked out anew that look as they are drawn: %d, %.2f ms each, not handed over; %d had another shape, %d another shade",alike,alike?alikeMs/alike:0,differ[0],differ[1]);alike=0;alikeMs=0;memset(differ,0,sizeof differ);memset(why,0,sizeof(why));if(ups)Log("snow uploads: %d, %.3f ms each, %.3f at most",ups,upMs/ups,upMost);ups=0;upMs=upMost=0;if(slumps)Log("snow slumps: %d, %.3f ms each, %.3f at most",slumps,slumpMs/slumps,slumpMost);slumps=0;slumpMs=slumpMost=0;if(skinTest)Log("snow would place %d instances",wouldPlace());if(frames)Log("snow instances: %.0f a frame",placed/double(frames));placed=frames=0;if(solidTris)Log("snow skins: %u opaque and %u masked triangles built (bed %u trodden %u rolled %u soaked %u clods %u slush %u %u %u), %.2f ms each",solidTris,raggedTris,raggedOf[0],raggedOf[1],raggedOf[2],raggedOf[3],raggedOf[4],raggedOf[5],raggedOf[6],raggedOf[7],rebuilt?skinMs/rebuilt:0);solidTris=raggedTris=0;memset(raggedOf,0,sizeof(raggedOf));skinMs=0;rebuilt=0;buildMs=0;}
}
