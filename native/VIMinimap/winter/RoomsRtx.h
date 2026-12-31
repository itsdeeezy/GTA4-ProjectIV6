// RTX: real rooms behind the painted windows. (The standard renderer has the wall shader of RealWindows.h and RoomMesh.h; under Remix no wall shader runs.)
// Every baked room (RealWindows\NAME.msh, NAME_col.dds, NAME_lit.dds: tools/rooms/packmesh.py) stands far below the map, once for each way it is used: which way round, how high, which lamp.
// In front of the glass of a painted window lies a flat piece of mesh (glass.bin, tools/rooms/glass.py: only where the picture has glass, so painted frames and bars stay). Our Remix (r7) lets
// camera rays that meet it go on somewhere else (shaders/rtx/algorithm/rtx_fork_room_window.slangh): first to a second front of the same houses 600 m lower, where only reveals, curtains and sills
// stand, and from the pane at the back of each of those into its room. So no wall is cut, no room can stick out of a house or into the one next door, and a street of windows is three meshes
// a 64 m square. Rooms and curtains show colour times baked light, weighted by the hour: nothing for the path tracer to do and no noise.
// Which room, which way round, which lamp, which curtain: WindowRooms.h, the same for both renderers.
// With a plan of the houses (plan.bin) a room is a real box of the house: all its windows are panes of one place down there, each with its own part of it. It is put together from pieces of 5 m; rooms that look the same share a place.
// A street has thousands of rooms in sight, so only those within NEAR metres are exact, with their end walls and what stands in them for Christmas, and only within CORNER metres with windows in two walls. Further away
// rooms with the same furniture and the same lamp share one place, and offices look into a row of six bays without ends: the furniture stands where it stood, so nothing jumps.
// Windows round the corner look into a second copy of the room that is turned by a quarter, because the shader knows only "into the house = y".
#pragma once
#include <thread>
#include <mutex>
#include <unordered_set>
#include <memory>
#include "WindowRooms.h"
#include <array>
#include <map>
namespace RealWindows{namespace RoomsRx{
enum{MODIFIER_WINDOW=1<<11,MODIFIER_LIGHT=1<<12,MODIFIER_SCALE=1,TURNED=1024,WIDE=1536,SLOTS=1632,WALLS=-2,CLOTHS=-3,STREET=-4,ROW=-5,BAYS=6};      // REMIX_MODIFIER_FROM_D3D_ROOM_*
static const float T_out=.003f,T_front=.006f,LOWER=600,BACK=.30f,REVEAL=.13f,LIFT=.15f,STEP=.011f;      // pane and glass before the painted wall; depth of the window layer; step of the ceiling's height
static const float NEAR_=34,CORNER=22;static const float SPREAD=.25f;      // step in which side walls stand further out; the rest is made up by the width of the whole piece, 5 % at most
static volatile bool ready=false;static bool off=false;static std::string base;
typedef remixapi_HardcodedVertex V;typedef std::vector<V> Vs;typedef std::vector<uint32_t> Is;
// a room as a mesh: one for every height of its ceiling in use
struct Model{int room,lift,spread=0,gone=0,lod=0;const Rooms::PlanRoom* plan=nullptr;int skin=-1;Vs v;Is i;remixapi_MeshHandle mesh=nullptr;volatile int state=3;UINT seen=0;float mb=0;};      // lod: fineness, 0 to 2. skin: whose pictures. state 0 asked for, 1 read, 2 with Remix, 3 given back because nobody looked, -1 no use. room below 0: made for one planned room (RoomsRtxWall.h). gone: side wall left out, 1 left, 2 right, 3 both
static std::vector<std::unique_ptr<Model>> models;static std::vector<remixapi_MaterialHandle> skinOf;
struct Draw{int model[3],street;float m[4],at[3];};static_assert(sizeof(Draw)==44,"");      // one mesh of a room in its three finenesses: its x and y axes on the level, its place; street: lit by the sky, not by the lamps of the room
struct Spot{std::vector<Draw> part;int lamp;uint64_t key;float burn=1;};      // a place down there with one room. burn: how much stronger its small lamp or its television is than the picture has it. lamp: 0 none, 4 small lamp, 5 television, 6 ceiling light by day, 7 and 8 an open shop by day and by night, ceiling and neon in one, 10 to 15 ceiling lamp of a hue
static const float HUE[6][3]={{.90f,.99f,1.10f},{1.03f,.99f,.90f},{1.14f,.95f,.74f},{1.16f,.96f,.74f},{1.25f,.94f,.60f},{1.36f,.90f,.47f}};      // as in WindowRooms.h: three for offices, three for homes
static int hueOf(const float* h){int b=0;float e=9;for(int i=0;i<6;i++){const float q=fabsf(HUE[i][0]-h[0])+fabsf(HUE[i][2]-h[2]);if(q<e){e=q;b=i;}}return b;}
// Which rooms have a small lamp and a screen that light them at all (light on the walls in rooms.txt). In the others the dice's "only the small lamp" gave a black room behind orange window sills (Snow1005, Snow1006): there the ceiling lamp burns.
static float litBy(const Rooms::Room& r,bool screen){if(r.glow[screen?1:0]<=0)return 0;      // rooms.txt says which lamps a room has
 static const struct{const char* n;float lamp,screen;} T[]={{"flat",1,1},{"hotel",1,1},{"captain",.25f,.4f},{"ward",.25f,.4f},{"fbunk",.25f,0},{"bankhall",.3f,.5f},{"squad",0,.4f},{"oldoffice",0,0},{"reception",0,0}};
 for(const auto& t:T)if(!r.name.compare(0,strlen(t.n),t.n))return std::max(.25f,screen?t.screen:t.lamp);
 const float g=screen?r.wall[6]/.006f:r.wall[5]/.045f;return std::min(1.f,std::max(.25f,g));}      // the light on its walls against that in a flat
static std::vector<std::shared_ptr<const Spot>> spots;static std::unordered_map<uint64_t,int> spotOf;static UINT spotsTurn=0;static volatile UINT stampOf[SLOTS];      // stampOf: when somebody last had a window to it
struct Used{int slot;float p[3];};      // a place some window of a square looks into, and where the room is in the world
// What waits to be handed over is kept small: the game has 4 GB of addresses in all, and whole squares in growing vectors, two or three at once, took 160 MB of them for a moment (Snow1146). A part holds up to PART_ points and is never grown;
// it goes to the game's thread as soon as it is full, which makes one a frame and frees it at once. More than STREAM_ KB of parts or MODELS_ KB of rooms never wait. The square changes when all of it is there.
static const size_t PART_=45000,ROOM_=PART_+12000;static const long STREAM_=6144,MODELS_=6144;static std::atomic<long> partKb{0},modelKb{0},mostKb{0};static std::atomic<bool> busy{false};      // busy: a square is on its way
static void weigh(std::atomic<long>& of,long kb){of+=kb;const long n=partKb+modelKb;if(n>mostKb)mostKb=n;}
struct Part{int kind;Vs v;Is i;uint64_t sign=0;long kb=0;};      // without points: the same as the piece with this sign that stands there
static std::mutex mp;static std::deque<Part> stream;
struct Square{bool bad=false;std::vector<uint64_t> known;UINT parts=0,points[4]={},tris[4]={};Vs v[4];Is i[4];Vs &pane=v[0],&glass=v[1],&cloth=v[2],&net=v[3];Is &pi=i[0],&gi=i[1],&ci=i[2],&ni=i[3];std::vector<Used> used;int id,step,level=0;bool fine=false;float eye[3];UINT windows=0,lit=0,slanted=0,bent=0;int film=0;
 // Panes seen from one side only: a camera ray then meets the plate before the lit pane but not the one behind it, a ray mirrored in our glass the other way round. All face the street but the plate at the back of the lit pane. 1, 2: which way round (rxone, to be measured)
 void face(int one){auto& a=v[0];auto& b=i[0];for(size_t t=0;t+2<b.size();t+=3){const V &p=a[b[t]],&q=a[b[t+1]],&r=a[b[t+2]];const float x1=q.position[0]-p.position[0],y1=q.position[1]-p.position[1],z1=q.position[2]-p.position[2],x2=r.position[0]-p.position[0],y2=r.position[1]-p.position[1],z2=r.position[2]-p.position[2];
  const float s=(y1*z2-z1*y2)*p.normal[0]+(z1*x2-x1*z2)*p.normal[1];if((s>0)!=((p.texcoord[1]<-2.5f)==(one==2)))std::swap(b[t+1],b[t+2]);}}
 void hand(int k){const int one=k?0:int(T_one+.5f);if(one)face(one);Part p;p.kind=k;p.v.swap(v[k]);p.i.swap(i[k]);parts++;points[k]+=UINT(p.v.size());tris[k]+=UINT(p.i.size()/3);uint64_t h=1469598103934665603ull^uint64_t(k)^(k==1?uint64_t(film+1)<<8:uint64_t(one)<<4);const size_t n=p.v.size()*sizeof(V)/8;const uint64_t* q=(const uint64_t*)p.v.data();for(size_t a=0;a<n;a++)h=(h^q[a])*1099511628211ull;p.sign=(h^p.i.size())*1099511628211ull;
  if(std::find(known.begin(),known.end(),p.sign)!=known.end()){Vs().swap(p.v);Is().swap(p.i);}else{p.kb=long((p.v.capacity()*sizeof(V)+p.i.capacity()*4)/1024);while(partKb>STREAM_)Sleep(2);weigh(partKb,p.kb);}
  std::lock_guard<std::mutex> l(mp);stream.push_back(std::move(p));}
 void turn(bool all){for(int k=0;k<4;k++)if(all?!i[k].empty():v[k].size()>PART_)hand(k);
  if(!all)for(int k=2;k<4;k++)if(v[k].capacity()<ROOM_&&v[k].size()>9000){v[k].reserve(ROOM_);i[k].reserve(ROOM_*5);}}};      // level: 1 near, 2 far, curtains in large pieces. fine: only the windows next to the eye, with every fold and slat, on top of the square.
struct Piece{remixapi_MeshHandle h;int kind;uint64_t sign;};      // kind: 0 pane, 1 glass, 2 cloth, 3 net. sign: of what is in it; the same as what stands there: it is not sent again
struct Have{std::vector<Piece> piece;std::vector<Used> used;uint64_t asked=~0ull;UINT seen=0,faced=0;int level=2;};
static const int FINE=1<<24;static const float FINE_=24;      // the fine layer of a square stands in have[] under its number + FINE
static std::unordered_map<int,Have> have;static std::vector<std::pair<UINT,remixapi_MeshHandle>> grave;static UINT tick=0;
static std::mutex m,ms;struct Job{int id,step,level;bool fine;int film;float eye[3];std::vector<uint64_t> sign;};static std::deque<Job> jobs;static std::deque<std::unique_ptr<Square>> done;static HANDLE go=nullptr;static UINT built=0,frames=0;static double spent=0,most=0;
// Order of the layers before a painted window, from the wall out: our pane 3 mm, [the game's lit piece], our glass 14 mm, [the lit piece], plate. Behind the plate camera rays gather nothing see-through for STEP (r9; solid things
// they meet as ever), so that stretch has to end behind the lit piece and before the next thing of ours. Pieces nearer than 21 mm hang where our glass is: there the glass goes out before the plate.
static float behindLit(float f){return f>=.021f?f-.006f:std::max(f-.004f,(f+T_out)*.5f);}
static float glassAt(float f){return f<.005f||f>=.021f?T_front:behindLit(f)+STEP+.004f;}
// how far a lit piece hangs before a window, 0 if it does not
static float litBefore(const Rooms::Frame& b,const Rooms::Frame& k){
 if(b.out[0]*k.out[0]+b.out[1]*k.out[1]<.9f)return 0;const float dx=float(k.c[0]-b.c[0]),dy=float(k.c[1]-b.c[1]),f=dx*b.out[0]+dy*b.out[1];
 return f<.005f||f>.4f||fabsf(dx*b.u[0]+dy*b.u[1])>(k.W+b.W)*.5f-.05f||fabsf(float(k.c[2]-b.c[2]))>(k.H+b.H)*.5f-.05f?0:f;}
// the same for a window in a bent wall: before the glass at that place, not before the plane of the window (round office at -863 822: by night the painted curtains stood before its rooms, Snow1174)
struct G{float x,z,y;};struct Front{Rooms::Frame k;bool any;std::vector<G> bend;};      // bend: corners of its glass, three a triangle
static float litBefore(const Front& w,const Rooms::Frame& k){
 const Rooms::Frame& b=w.k;if(w.bend.empty())return litBefore(b,k);const float dot=b.out[0]*k.out[0]+b.out[1]*k.out[1];if(dot<.5f)return 0;const float dx=float(k.c[0]-b.c[0]),dy=float(k.c[1]-b.c[1]),z=float(k.c[2]-b.c[2]),x=dx*b.u[0]+dy*b.u[1];
 if(fabsf(x)>(k.W*dot+b.W)*.5f-.05f||fabsf(z)>(k.H+b.H)*.5f-.05f)return 0;
 // 25 places of the piece, the middle one counts: at the very middle of a double door there is a bar and no glass (door 18 cm back at -32 -248, Snow1175)
 float at[25];int n=0;const float ux=k.u[0]*b.u[0]+k.u[1]*b.u[1],uo=k.u[0]*b.out[0]+k.u[1]*b.out[1],mid=dx*b.out[0]+dy*b.out[1];
 for(int a=0;a<25;a++){const float s=(a%5-2)*.22f*k.W,px=x+ux*s,pz=z+(a/5-2)*.22f*k.H;
  for(size_t i=0;i+2<w.bend.size();i+=3){const G &p=w.bend[i],&q=w.bend[i+1],&r=w.bend[i+2];const float D=(q.x-p.x)*(r.z-p.z)-(r.x-p.x)*(q.z-p.z);if(fabsf(D)<1e-9f)continue;const float u=((px-p.x)*(r.z-p.z)-(r.x-p.x)*(pz-p.z))/D,v=((q.x-p.x)*(pz-p.z)-(px-p.x)*(q.z-p.z))/D;if(u<-.001f||v<-.001f||u+v>1.001f)continue;
   at[n++]=(mid+uo*s+p.y+u*(q.y-p.y)+v*(r.y-p.y))*dot;break;}}
 if(!n)return 0;std::nth_element(at,at+n/2,at+n);const float f=at[n/2];return f<.005f||f>.4f?0:f;}
// --- the glass stays on the disk, the worker reads the square it needs
static UINT nshape=0,npoint=0;static FILE* fg=nullptr;
#pragma pack(push,1)
struct Shape{DWORD v,i;WORD nv,ni;short lo,hi;};
#pragma pack(pop)
static_assert(sizeof(Shape)==16,"");
template<class T> static bool take(FILE* f,long at,T* to,size_t n){return !fseek(f,at,SEEK_SET)&&fread(to,sizeof(T),n,f)==n;}
static DWORD crcOf(){DWORD T[256];for(DWORD i=0;i<256;i++){DWORD c=i;for(int k=0;k<8;k++)c=c&1?0xedb88320u^(c>>1):c>>1;T[i]=c;}DWORD c=~0u;for(UINT i=0;i<Rooms::count;i++){const BYTE* b=(const BYTE*)&Rooms::place[i];for(int k=0;k<12;k++)c=T[(c^b[k])&255]^(c>>8);}return ~c;}      // of the middles of all windows
static std::vector<Shape> kinds_;      // glass.bin 3: every kind of pane, with how far in from our plane (mm) its wall reaches; each corner knows the depth of its own wall (glassmesh.py), so nothing has to be laid on own.bin any more
static bool glass(){fg=fopen((base+"glass.bin").c_str(),"rb");DWORD g[8];if(!fg||fread(g,4,8,fg)!=8||g[0]!=0x47365649||g[1]!=3||g[2]!=Rooms::count||g[6]!=crcOf())return false;nshape=g[3];npoint=g[4];kinds_.resize(nshape);return take(fg,long(32+4*size_t(Rooms::count)),kinds_.data(),nshape);}
// the game's own lit pieces that hang before windows of ours (litpieces.bin of the rooms agent, 28 bytes each), sorted by square
struct Lit{float x,y,z;short ang;unsigned short w,h;int square;bool solid;};static std::vector<Lit> lits;
static void readLits(){
 FILE* f=fopen((base+"litpieces.bin").c_str(),"rb");DWORD n=0;if(!f||fread(&n,4,1,f)!=1||n>300000){if(f)fclose(f);Log("rooms rtx: no litpieces.bin, by night the game's lit panes hang before the rooms");return;}
 #pragma pack(push,1)
 struct Row{float x,y,z;short ang;unsigned short w,h,front;DWORD row;unsigned short behind,without;};
 #pragma pack(pop)
 static_assert(sizeof(Row)==28,"");std::vector<Row> r(n);const bool ok=fread(r.data(),sizeof(Row),n,f)==n;fclose(f);if(!ok){Log("rooms rtx: litpieces.bin is too short");return;}
 for(const Row& q:r){const int x=int(floorf((q.x-Rooms::X0)/64)),y=int(floorf((q.y-Rooms::Y0)/64));if(q.row>=Rooms::count||x<0||y<0||x>=int(Rooms::nx)||y>=int(Rooms::ny))continue;
  const Rooms::Place& p=Rooms::place[q.row];const int px=int(floorf((p.x-Rooms::X0)/64)),py=int(floorf((p.y-Rooms::Y0)/64));lits.push_back({q.x,q.y,q.z,q.ang,q.w,q.h,py*int(Rooms::nx)+px,(q.behind>>15)!=0});}      // in the square of the window behind it
 std::stable_sort(lits.begin(),lits.end(),[](const Lit& a,const Lit& b){return a.square<b.square;});Log("rooms rtx: %u of %u lit pieces to step over",unsigned(lits.size()),unsigned(n));
}
static bool file(const std::string& name,std::vector<BYTE>& b){FILE* f=fopen((base+name).c_str(),"rb");if(!f)return false;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);b.resize(n>0?n:0);const bool ok=n>48&&fread(b.data(),1,n,f)==size_t(n);fclose(f);
 if(!ok)return false;const DWORD* h=(const DWORD*)b.data();return h[0]==0x4D365649&&h[1]==2&&h[2]&&h[2]<400000&&h[3]&&h[3]<3000000&&h[4]&&h[4]<200&&size_t(n)>=48+size_t(h[4])*64+size_t(h[2])*40+size_t(h[3])*(h[2]>65535?4:2);}
struct PartF{DWORD first,count,flags,lod;char name[48];};struct VertF{float p[3],n[3],u[2],m[2];};
struct Msh{const float* size;const PartF* p;DWORD np,nv,ni;const VertF* v;const BYTE* i;bool wide;DWORD at(DWORD q)const{const DWORD a=wide?((const DWORD*)i)[q]:((const WORD*)i)[q];return a<nv?a:0;}};
static Msh open(const std::vector<BYTE>& b){const DWORD* h=(const DWORD*)b.data();Msh m;m.nv=h[2];m.ni=h[3];m.np=h[4];m.size=(const float*)(h+5);m.p=(const PartF*)(b.data()+48);m.v=(const VertF*)(m.p+m.np);m.i=(const BYTE*)(m.v+m.nv);m.wide=m.nv>65535;return m;}
// --- curtains: middle fineness of curtains.msh; the plain reveal is taken from one of them
struct Cloth{std::vector<VertF> v[2];std::vector<WORD> i[2];};static Cloth cloths[17],plain[3],far_[17],farther[17];static bool curtains=false;      // 16 = nothing but the reveal
// Curtains further away: one point left in every 10 x 25 cm (beyond 24 m), in every 22 x 57 cm (beyond 60 m, and high up). Their folds and their light are in the picture, so nothing is lost at that size, and a street of flats takes a third of the memory.
// Only points of the same part go together, and a part that is hardly broader than one such step or not two of them high stays as it is: slats, rods, shutters, the lath of a roller blind. All in one pot they became long torn triangles (Snow1170, 35 m).
static void coarsen(const Cloth& a,Cloth& o,float wide,float high,float deep){
 for(int net=0;net<2;net++){const auto& v=a.v[net];const auto& f=a.i[net];if(v.empty())continue;
  // parts: points at the same place are one, whatever their picture
  std::vector<DWORD> up(v.size());for(size_t n=0;n<up.size();n++)up[n]=DWORD(n);auto root=[&](DWORD n){while(up[n]!=n)n=up[n]=up[up[n]];return n;};
  {std::map<std::array<int,3>,DWORD> at;for(size_t n=0;n<v.size();n++){std::array<int,3> p;for(int k=0;k<3;k++)p[k]=int(floorf(v[n].p[k]*5000+.5f));auto e=at.emplace(p,DWORD(n));if(!e.second)up[root(DWORD(n))]=root(e.first->second);}for(size_t q=0;q+2<f.size();q+=3){up[root(f[q])]=root(f[q+1]);up[root(f[q+1])]=root(f[q+2]);}}
  struct Box{float lo[3]={9,9,9},hi[3]={-9,-9,-9},step[3];bool keep;DWORD no;};std::unordered_map<DWORD,Box> part;for(size_t n=0;n<v.size();n++){Box& b=part[root(DWORD(n))];for(int k=0;k<3;k++){b.lo[k]=std::min(b.lo[k],v[n].p[k]);b.hi[k]=std::max(b.hi[k],v[n].p[k]);}}
  DWORD count=0;for(auto& e:part){Box& b=e.second;const float w=b.hi[0]-b.lo[0],h=b.hi[2]-b.lo[2];b.keep=w<1.2f*wide||h<2*high;b.no=count++;b.step[0]=w/std::max(1.f,floorf(w/wide+.5f));b.step[1]=deep;b.step[2]=h/std::max(1.f,floorf(h/high+.5f));}      // the outermost points stay: no gap at the edge of the pane
  struct Cell{size_t at;float d;};std::unordered_map<uint64_t,Cell> cell;std::vector<uint64_t> key(v.size());
  for(size_t n=0;n<v.size();n++){const VertF& s=v[n];const Box& b=part[root(DWORD(n))];if(b.keep){key[n]=1ull<<63|n;cell.emplace(key[n],Cell{n,0});continue;}uint64_t q=uint64_t(b.no)*2+(s.n[1]>0?1:0);float d=0;for(int k=0;k<3;k++){const float t=b.step[k]>1e-5f?(s.p[k]-b.lo[k])/b.step[k]:0,r=floorf(t+.5f);q=q*64+uint64_t(std::min(63.f,r));if(k!=1)d+=(t-r)*(t-r);}key[n]=q;auto e=cell.emplace(q,Cell{n,d});if(!e.second&&d<e.first->second.d)e.first->second={n,d};}
  // a slat bent along its middle, six points and four triangles: a flat one
  {std::unordered_map<DWORD,std::vector<DWORD>> slat;std::vector<BYTE> used(v.size());for(WORD n:f)used[n]=BYTE(std::min(200,used[n]+1));for(size_t n=0;n<v.size();n++)if(part[root(DWORD(n))].keep){auto& g=slat[root(DWORD(n))];if(g.size()<7)g.push_back(DWORD(n));}
   for(auto& e:slat){const auto& g=e.second;if(g.size()!=6)continue;int mid=0,all=0;for(DWORD n:g){mid+=used[n]==3;all+=used[n];}if(mid!=2||all!=12)continue;const Box& b=part[e.first];if(b.hi[0]-b.lo[0]<.2f)continue;
    for(DWORD n:g)if(used[n]==3){DWORD best=n;for(DWORD m:g)if(used[m]!=3&&fabsf(v[m].p[0]-v[n].p[0])<.05f&&(best==n||v[m].p[2]>v[best].p[2]))best=m;cell[key[n]].at=best;}}}
  std::unordered_map<size_t,WORD> to;for(size_t q=0;q+2<f.size();q+=3){size_t t[3];for(int k=0;k<3;k++)t[k]=cell[key[f[q+k]]].at;if(t[0]==t[1]||t[1]==t[2]||t[0]==t[2])continue;for(size_t n:t){auto e=to.emplace(n,WORD(o.v[net].size()));if(e.second)o.v[net].push_back(v[n]);o.i[net].push_back(e.first->second);}}}
}
static void readCurtains(){
 std::vector<BYTE> b;if(!file("curtains.msh",b)){Log("rooms rtx: no curtains");return;}const Msh s=open(b);
 for(DWORD k=0;k<s.np;k++){const PartF& p=s.p[k];char* end;const long c=strtol(p.name,&end,10);if(end==p.name||c<0||c>15||p.first+p.count>s.ni)continue;const int net=p.flags&64?1:0;
  auto add=[&](Cloth& o,bool rim){std::unordered_map<DWORD,WORD> to;for(DWORD q=p.first;q+2<p.first+p.count;q+=3){const DWORD t[3]={s.at(q),s.at(q+1),s.at(q+2)};
    if(rim){bool side[4]={true,true,true,true};float deep=0;for(DWORD a:t){const float* w=s.v[a].p;side[0]=side[0]&&w[0]<-.748f;side[1]=side[1]&&w[0]>.748f;side[2]=side[2]&&w[2]<.002f;side[3]=side[3]&&w[2]>1.698f;deep=std::max(deep,w[1]);}if(!(side[0]||side[1]||side[2]||side[3])||deep>REVEAL+.002f)continue;}
    for(DWORD a:t){auto e=to.emplace(a,WORD(o.v[net].size()));if(e.second){if(o.v[net].size()>65000)return;o.v[net].push_back(s.v[a]);}o.i[net].push_back(e.first->second);}}};
  const bool slats=c>=6&&c<=8;if(p.lod==(slats?0u:1u))add(cloths[c],false);if(slats&&p.lod==1)add(plain[c-6],false);                                        // the slats of a venetian blind are few: all of them
  if(c==6&&p.lod==0&&!net)add(cloths[16],true);}
 for(int c=0;c<16;c++)coarsen(c>=6&&c<=8?plain[c-6]:cloths[c],far_[c],.10f,.25f,.06f);far_[16]=cloths[16];for(int c=0;c<17;c++)if(c!=15)coarsen(far_[c],farther[c],.22f,.57f,.30f);{size_t a=0,b=0;for(int c=0;c<6;c++){a+=cloths[c].i[0].size()+cloths[c].i[1].size();b+=far_[c].i[0].size()+far_[c].i[1].size();}size_t e=0;for(int c=0;c<6;c++)e+=farther[c].i[0].size()+farther[c].i[1].size();{std::string t;for(int c=0;c<17;c++){char q[40];sprintf_s(q," %d:%zu/%zu/%zu",c,(cloths[c].i[0].size()+cloths[c].i[1].size())/3,(far_[c].i[0].size()+far_[c].i[1].size())/3,(farther[c].i[0].size()+farther[c].i[1].size())/3);t+=q;}Log("rooms rtx: triangles of every curtain, near, middle, far:%s",t.c_str());}Log("rooms rtx: curtains of homes %u triangles, beyond %.0f m %u, far away %u, slats %u %u %u, reveal %u %u",unsigned(a/18),FINE_,unsigned(b/18),unsigned(e/18),unsigned(cloths[6].i[0].size()/3),unsigned(far_[6].i[0].size()/3),unsigned(farther[6].i[0].size()/3),unsigned(far_[16].i[0].size()/3),unsigned(farther[16].i[0].size()/3));}
 curtains=!cloths[16].i[0].empty();Log("rooms rtx: curtains %d, reveal %u triangles",curtains,unsigned(cloths[16].i[0].size()/3));
}
#include "RoomsRtxWall.h"
// one furnished mesh into a model: at x, the other way round for way < 0
static bool append(Model& o,int room,float x,float way){
 std::vector<BYTE> b;if(!file(Rooms::rooms[room].name+".msh",b)){Log("rooms rtx: %s cannot be used",Rooms::rooms[room].name.c_str());return false;}
 const Msh s=open(b);std::vector<uint32_t> to(s.nv,~0u);size_t points=0,corners=0;const float H=Rooms::rooms[room].H,up=o.lift*LIFT,out=o.room>=0?o.spread*SPREAD:0,edge=s.size[0]*.5f-.02f;const bool sides=((const DWORD*)b.data())[11]==1;DWORD lod=0;for(DWORD k=0;k<s.np;k++)if(s.p[k].count)lod=std::max(lod,s.p[k].lod);lod=std::min(lod,DWORD(o.lod));
 for(DWORD k=0;k<s.np;k++)if(s.p[k].lod==lod&&s.p[k].first+s.p[k].count<=s.ni){corners+=s.p[k].count;for(DWORD q=s.p[k].first;q<s.p[k].first+s.p[k].count;q++){uint32_t& t=to[s.at(q)];if(t==~0u){t=0;points++;}}}
 std::fill(to.begin(),to.end(),~0u);o.v.reserve(o.v.size()+points);o.i.reserve(o.i.size()+corners);
 auto side=[&](const VertF& w){return sides?w.m[0]:w.p[0]>edge?1.f:w.p[0]<-edge?-1.f:0.f;};      // as in RoomMesh.h: which side wall a point goes with, above .75 it goes when the wall goes
 // The walls, floor and ceiling of the old office begin 35 cm behind the window, but a ray enters at 30: through those 5 cm it left the room, a thin line at the edge of the window (12-23). They now begin at 25.
 for(DWORD k=0;k<s.np;k++)if(s.p[k].lod==lod&&s.p[k].first+s.p[k].count<=s.ni)for(DWORD q=s.p[k].first;q+2<s.p[k].first+s.p[k].count;q+=3){
  const DWORD t[3]={s.at(q),s.at(q+1),s.at(q+2)};if(o.room>=0&&o.gone){bool away=false;for(DWORD a:t){const float w=side(s.v[a]);away|=w<-.75f&&(o.gone&1)||w>.75f&&(o.gone&2);}if(away)continue;}
  for(DWORD a:t){if(to[a]==~0u){to[a]=uint32_t(o.v.size());V w={};memcpy(w.position,s.v[a].p,12);if(w.position[1]>.3f&&w.position[1]<.352f&&(fabsf(w.position[0])>s.size[0]*.5f-.004f||w.position[2]<.004f||w.position[2]>H-.004f))w.position[1]=.25f;if(out!=0){const float e=side(s.v[a]);w.position[0]+=e>0?out:e<0?-out:0;}w.position[0]=x+way*w.position[0];if(up>0&&w.position[2]>Rooms::LIFT_FROM)w.position[2]+=up*(w.position[2]-Rooms::LIFT_FROM)/std::max(.1f,H-Rooms::LIFT_FROM);
    memcpy(w.normal,s.v[a].n,12);w.normal[0]*=way;memcpy(w.texcoord,s.v[a].u,8);w.color=0xffffffff;o.v.push_back(w);}o.i.push_back(to[a]);}}
 return true;
}
static void readModel(Model& o){
 if(o.room==WALLS)innerWalls(*o.plan,o.v,o.i);else if(o.room==CLOTHS)innerCloths(*o.plan,o.v,o.i);else if(o.room==STREET)street(o.spread*1.f,o.v,o.i);
 else if(o.room==ROW){const auto& bay=Rooms::kits[o.gone].bay;const int n=int(bay.size()),q=bay[o.spread];for(int i=o.spread;i<BAYS;i+=n)append(o,q<0?-1-q:q,(i-(BAYS-1)*.5f)*5,q<0?-1.f:1.f);
  // and a plain wall at both ends of the row: who looks along a house front at 76 degrees saw past its last bay into nothing (12-23). Its colour is one point of the back wall
  if(!o.spread&&!o.v.empty()){const Rooms::Room& r=Rooms::rooms[q<0?-1-q:q];size_t best=0;float far_=-1;for(size_t k=0;k<o.v.size();k++){const V& w=o.v[k];if(w.normal[1]<-.9f&&w.position[2]>1.2f&&w.position[2]<2.5f&&w.position[1]>far_){far_=w.position[1];best=k;}}
   for(int e=-1;e<2;e+=2){const uint32_t b=uint32_t(o.v.size());for(int k=0;k<4;k++){V w=o.v[best];w.position[0]=e*(BAYS*2.5f-.004f);w.position[1]=k==1||k==2?r.D+.05f:-.05f;w.position[2]=k>1?r.H+o.lift*LIFT+.05f:-.05f;w.normal[0]=float(-e);w.normal[1]=w.normal[2]=0;o.v.push_back(w);}for(uint32_t k:{0u,1u,2u,0u,2u,3u,0u,2u,1u,0u,3u,2u})o.i.push_back(b+k);}}}      // every n-th bay of an endless office
 else append(o,o.room,0,1);
 o.mb=(o.v.size()*sizeof(V)+o.i.size()*4)/1048576.f;if(!o.i.empty())weigh(modelKb,long(o.mb*1024));o.state=o.i.empty()?-1:1;
}
// a mesh; it is read when somebody first wants to see it
static int model(int room,int lift,int spread=0,int gone=0,const Rooms::PlanRoom* plan=nullptr,int lod=0,int skin=-1){static std::unordered_map<uint64_t,int> all;uint64_t h=1469598103934665603ull;const uint64_t k[]={uint64_t(room+16),uint64_t(lift),uint64_t(spread+64),uint64_t(gone),uint64_t(lod),plan?uint64_t(plan-Rooms::planRoom)+1:0};for(uint64_t q:k)h=(h^q)*1099511628211ull;
 auto e=all.find(h);if(e!=all.end())return e->second;std::lock_guard<std::mutex> l(ms);models.emplace_back(new Model());Model& m=*models.back();m.room=room;m.lift=lift;m.spread=spread;m.gone=gone;m.plan=plan;m.lod=lod;m.skin=skin>=0?skin:room;m.seen=tick;return all[h]=int(models.size())-1;}
static Draw drawOf(int room,int lift,int spread,int gone,float way,float x){Draw d={{},0,{way,0,0,1},{x,0,0}};for(int l=0;l<3;l++)d.model[l]=model(room,lift,spread,gone,nullptr,l);return d;}
static Draw onlyOf(int m,int street=0){return {{m,m,m},street,{1,0,0,1},{0,0,0}};}
// Places stand in rows of 32, 32 m by 24 m. From TURNED on: rooms turned by a quarter, as deep as others are wide, two rows each. From WIDE on: rooms too broad for that (up to 90 m), every 128 m, four rows each, turned or not.
static float placeX(int s){return s<WIDE?(s%32)*32.f-496:((s-WIDE)%8)*128.f-448;}static int placeRow(int s){return s<TURNED?s/32:s<WIDE?32+(s-TURNED)/32*2:32+(WIDE-TURNED)/32*2+(s-WIDE)/8*4;}
enum{PLAIN_=0,TURNED_=1,WIDE_=2};
// The place with exactly this room, or a new one; one nobody has looked at for ten seconds goes to the next. -1: all taken
static int spot(std::vector<Draw> part,int lamp,int kind,float burn=1){
 uint64_t h=1469598103934665603ull;auto eat=[&](const void* p,size_t n){for(size_t i=0;i<n;i++)h=(h^((const BYTE*)p)[i])*1099511628211ull;};eat(part.data(),part.size()*sizeof(Draw));eat(&lamp,4);eat(&kind,4);eat(&burn,4);
 std::lock_guard<std::mutex> l(ms);auto e=spotOf.find(h);if(e!=spotOf.end()){stampOf[e->second]=tick;return e->second;}
 if(spots.empty())spots.resize(SLOTS);const int a=kind==WIDE_?WIDE:kind==TURNED_?TURNED:0,b=kind==WIDE_?SLOTS:kind==TURNED_?WIDE:TURNED;int at=-1;for(int i=a;i<b&&at<0;i++)if(!spots[i])at=i;
 if(at<0){UINT old=600;for(int i=a;i<b;i++){const UINT age=tick-stampOf[i];if(age<0x80000000u&&age>old){old=age;at=i;}}if(at<0)return -1;spotOf.erase(spots[at]->key);}
 for(Draw& d:part){d.at[0]+=placeX(at);d.at[1]+=placeRow(at)*24.f;d.at[2]-=300;}auto s=std::make_shared<Spot>();s->part.swap(part);s->lamp=lamp;s->burn=burn;s->key=h;spots[at]=s;spotOf[h]=at;stampOf[at]=tick;spotsTurn++;return at;
}
// Which lamp burns, for a room with this light. glow: how much of it falls on the curtains
static int lampOf(const float* light,const float* hue,const Rooms::Room& size,float& glow){
 int lamp=0;if(light[2]>.1f)lamp=4;else if(light[3]>.1f)lamp=5;else if(light[1]>.7f)lamp=10+hueOf(hue);else if(light[1]>.1f)lamp=6;
 glow=lamp==4||lamp==5?litBy(size,lamp==5):1;if(glow<=0){lamp=10+hueOf(hue);glow=0;}return lamp;}
static void with(std::vector<Draw>& p,int room,int lift,int spread,int gone,bool near_=true){Draw d=p.back();auto add=[&](int w){for(int l=0;l<3;l++)d.model[l]=model(w,lift,spread,gone,nullptr,l);p.push_back(d);};for(short w:Rooms::rooms[room].also)add(w);const int w=Rooms::rooms[room].with_;if(near_&&w>=0)add(w);}      // what stands in this room besides (Christmas things)
// --- a room of the plan as it stands at this hour; at: its places, seen from the street, from the left and from the right end
struct Stand{int at[3]={-2,-2,-2},lamp=0,curtain=-1,blind=-1,row=0,first=0;bool corner=false;float glow=1,burn=1,W=0,D=0,deep=0,H=0,dye[3]={1,1,1},mid[3],ahead=1;std::vector<Draw> part;std::map<int,int> slant;};static std::unordered_map<DWORD,Stand> stands;      // row: number of kinds of bay when the windows look into the endless office, first: kind of its first bay
static Stand& standOf(const Rooms::PlanRoom& r,const Rooms::Hour& t,const float* eye){
 Stand& s=stands[DWORD(&r-Rooms::planRoom)];if(s.W>0)return s;Rooms::PlanRoom q=r;{const Room_ w(r);s.mid[0]=r.x+w.u[0]*w.W*.5f;s.mid[1]=r.y+w.u[1]*w.W*.5f;s.mid[2]=r.z+1.5f;const float a=(s.mid[0]-eye[0])*w.u[0]+(s.mid[1]-eye[1])*w.u[1],b=(s.mid[0]-eye[0])*w.out[0]+(s.mid[1]-eye[1])*w.out[1],x=std::max(0.f,fabsf(a)-w.W*.5f),z=std::max(0.f,fabsf(s.mid[2]-eye[2])-1.5f);s.D=sqrtf(x*x+b*b+z*z);}
 const bool corner=(r.flags&(Rooms::LEFT_OPEN|Rooms::RIGHT_OPEN))!=0&&s.D<CORNER,near_=corner||s.D<(r.use==1&&r.w>1800?14:NEAR_);      // a long office is up to 36 pieces, its endless row two, and only its ends and its Christmas things tell them apart
 if(!corner){q.flags&=~(Rooms::LEFT_OPEN|Rooms::RIGHT_OPEN);q.w=WORD(std::min(60000,(q.w+24)/25*25));}      // up to a quarter of a metre broader than it is: then many rooms are the same
 static Rooms::Inside in;const Room_ w(q);w.look(t,in);s.W=w.W;if(!in.n)return s;const Rooms::Kit& k=Rooms::kitOf(r);const bool tall=!k.tall.empty()&&r.h>420;const auto& bay=tall?k.tall:k.bay;s.D=std::max(r.d*.01f,Rooms::rooms[in.piece[0].room].D);s.deep=Rooms::rooms[in.piece[0].room].D;
 if(in.signs){s.lamp=in.light[1]>.1f?t.lit?8:7:0;s.glow=1;}else s.lamp=lampOf(in.light,in.hue,Rooms::rooms[in.piece[0].room],s.glow);s.burn=s.lamp==4?in.glow[0]:s.lamp==5?in.glow[1]:1;s.curtain=in.curtain;s.blind=in.blind;memcpy(s.dye,in.dye,12);
 // the ceiling: as high as the windows need it. In a corner room as high as the house has it, the walls with windows reach up to it
 float top=0;for(DWORD i=0;i<r.number;i++){const Rooms::Place& p=Rooms::place[Rooms::planList[r.first+i]];top=std::max(top,p.z+p.h*.005f-r.z+.12f);}top=std::min(top,r.h*.01f);const float H=Rooms::rooms[in.piece[0].room].H;const int need=std::min(4*int(ceilf(std::max(0.f,top-H)/(4*LIFT)-.02f)),4*int((7.6f-H)/(4*LIFT)));s.corner=corner;s.H=corner?ceilingOf(in):H+need*LIFT;
 if(!near_&&r.use==1&&!tall&&!bay.empty()&&bay.size()<=2&&&k==&Rooms::kits[1]){      // an office far away
  s.row=int(bay.size());s.first=r.seed%s.row;s.W=5.f*Rooms::baysOf(s.W);for(int i=0;i<s.row;i++){const int q=bay[i];s.part.push_back(onlyOf(model(ROW,need,i,1,nullptr,2,q<0?-1-q:q)));}return s;}
 for(int i=0;i<in.n;i++){const Rooms::Piece& p=in.piece[i];const float half=Rooms::rooms[p.room].W*.5f,x=float(p.at[0]-q.x)*w.u[0]+float(p.at[1]-q.y)*w.u[1]-s.W*.5f;const int n=int(floorf(p.spread/SPREAD+.5f)),lift=corner?liftOf(p.lift):need,gone=p.gone>1.5f?3:p.gone>.5f?2:p.gone<-.5f?1:0;
  const float way=p.right[0]*w.u[0]+p.right[1]*w.u[1]>0?1.f:-1.f;
  if(!corner&&in.n==1&&bay.empty()){const int wide=2*std::max(0,int(ceilf(p.spread*2-.05f)));s.W=Rooms::rooms[p.room].W+wide*SPREAD*2;s.part.push_back(drawOf(p.room,lift,wide,0,way,0));with(s.part,p.room,lift,wide,0,near_);break;}      // one piece: up to a metre broader than the plan says, nothing drawn out, and many are the same
  s.part.push_back(drawOf(p.room,lift,n,gone,way*floorf((half+p.spread)/(half+n*SPREAD)*500+.5f)/500,floorf(x*100+.5f)/100));with(s.part,p.room,lift,n,gone,near_);}
 if(corner){s.part.push_back(onlyOf(model(WALLS,0,0,0,&r)));if(curtains&&(s.curtain>=0||s.blind>=0))s.part.push_back(onlyOf(model(CLOTHS,0,0,0,&r)));
  const float up=-1.1f*std::min<int>(r.floor_,9);auto add=[&](float wide,float a,float b,float c,float d,float x,float y){Draw e=onlyOf(model(STREET,0,int(ceilf(wide*.5f+3.5f))),1);const float m[4]={a,b,c,d};memcpy(e.m,m,16);e.at[0]=x;e.at[1]=y;e.at[2]=up;s.part.push_back(e);};      // houses 14 m away sink by a third of what the eye is higher
  add(s.W,1,0,0,1,0,0);if(r.flags&Rooms::LEFT_OPEN)add(s.D,0,1,-1,0,-s.W*.5f,s.D*.5f);if(r.flags&Rooms::RIGHT_OPEN)add(s.D,0,-1,1,0,s.W*.5f,s.D*.5f);}
 return s;
}
// the place of this room for windows in its front (0), its left (1) or its right end (2)
static int standAt(Stand& s,int side){
 if(s.at[side]!=-2)return s.at[side];if(s.part.empty())return s.at[side]=-1;std::vector<Draw> p=s.part;
 if(side)for(Draw& d:p){const float e=side==1?1.f:-1.f,m[4]={d.m[0],d.m[1],d.m[2],d.m[3]},x=d.at[0],y=d.at[1];d.m[0]=-e*m[2];d.m[1]=-e*m[3];d.m[2]=e*m[0];d.m[3]=e*m[1];d.at[0]=-e*(y-s.D*.5f);d.at[1]=e*x+s.W*.5f;}      // left: x' = D/2 - y, y' = x + W/2. right: x' = y - D/2, y' = W/2 - x
 return s.at[side]=spot(std::move(p),s.lamp,!s.row&&s.W+6>(side?46.f:30.f)?WIDE_:side?TURNED_:PLAIN_,s.burn);      // 6 m: bays run on by up to 5 m on the closed side, and the street outside is 1 m deep
}
// A window that stands at an angle to its room (609 rooms, shop fronts in a shallow V): the room gets a place of its own, turned so that the pane's plane is its open side. mid: the pane's middle along that plane.
// Every pane has to stand inside the room: ahead is how far the outermost edge stands before the front, there the room begins.
static int slantAt(Stand& s,const Rooms::PlanRoom& r,int side,const Rooms::Frame& k,float& mid,float* reach){
 const Room_ w(r);const float e=side==1?1.f:-1.f;float in[2]={-w.out[0],-w.out[1]},u[2]={w.u[0],w.u[1]};
 auto local=[&](double X,double Y,float* q){const float dx=float(X-s.mid[0]),dy=float(Y-s.mid[1]),x=dx*u[0]+dy*u[1],y=dx*in[0]+dy*in[1];if(side){q[0]=-e*(y-s.D*.5f);q[1]=e*x+s.W*.5f;}else{q[0]=x;q[1]=y;}};
 float a[2],b[2],q[2];local(k.c[0]-k.u[0]*.5,k.c[1]-k.u[1]*.5,a);local(k.c[0]+k.u[0]*.5,k.c[1]+k.u[1]*.5,b);local(k.c[0],k.c[1],q);
 const int step=int(floorf(atan2f(b[1]-a[1],b[0]-a[0])*57.29578f*4+.5f));if(abs(step)<8||abs(step)>240)return -2;      // quarters of a degree; under two degrees nobody sees it
 if(!side){if(s.ahead>0){s.ahead=0;for(DWORD i=0;i<r.number;i++){const DWORD no=Rooms::planList[r.first+i];if(Rooms::planWindow[no].front)continue;const Rooms::Frame f=Rooms::frameOf(Rooms::place[no]);for(int z=-1;z<2;z+=2){float v[2];local(f.c[0]+f.u[0]*f.W*.5*z,f.c[1]+f.u[1]*f.W*.5*z,v);s.ahead=std::min(s.ahead,std::max(-2.5f,v[1]));}}}q[1]-=s.ahead;}
 if(q[1]<-.02f||q[1]>(side?s.W:s.D)*.6f||fabsf(q[0])>(side?s.D:s.W)*.5f)return -2;      // the plan puts it beside or behind its room: as if it were in the front
 const float t=step/4.f/57.29578f,c=cosf(t),d=sinf(t);const int off=int(floorf((-q[0]*d+q[1]*c)*100+.5f));mid=q[0]*c+q[1]*d;
 // how far along the plane a ray may begin and still stand between the side walls and behind the open side, at the pane and at the way into the room behind the curtain
 reach[0]=-1e3f;reach[1]=1e3f;const float half=(side?s.D:s.W)*.5f-.012f;for(int b=0;b<2;b++){const float h=off*.01f+b*BACK,front=(.012f-c*h)/d;reach[0]=std::max(reach[0],(-half+d*h)/c);reach[1]=std::min(reach[1],(half+d*h)/c);if(d>0)reach[0]=std::max(reach[0],front);else reach[1]=std::min(reach[1],front);}
 if(reach[1]-reach[0]<.3f)return -2;
 const int key=(step+512)*65536+(off+16384)*4+side;auto z=s.slant.find(key);if(z!=s.slant.end())return z->second;if(s.part.empty())return -1;std::vector<Draw> p=s.part;
 for(Draw& g:p){if(side){const float m[4]={g.m[0],g.m[1],g.m[2],g.m[3]},x=g.at[0],y=g.at[1];g.m[0]=-e*m[2];g.m[1]=-e*m[3];g.m[2]=e*m[0];g.m[3]=e*m[1];g.at[0]=-e*(y-s.D*.5f);g.at[1]=e*x+s.W*.5f;}
  const float m[4]={g.m[0],g.m[1],g.m[2],g.m[3]},x=g.at[0],y=g.at[1];g.m[0]=c*m[0]+d*m[2];g.m[1]=c*m[1]+d*m[3];g.m[2]=c*m[2]-d*m[0];g.m[3]=c*m[3]-d*m[1];g.at[0]=c*x+d*y;g.at[1]=c*y-d*x-off*.01f;}
 return s.slant[key]=spot(std::move(p),s.lamp,s.W+6>30?WIDE_:TURNED_,s.burn);
}
struct Q{float x,z;};
// Walls that are not flat behind their windows (own.bin, 13,748 windows): the grocery's front bends by 22 mm to both sides of our plane, elsewhere the sashes stand 5 to 30 cm back. A flat pane went into the wall there and the painted
// picture came out in front of the room (Snow1172). Four corners of each piece: x along the picture's right, y out of the wall, z up from the pane's middle, in metres.
static std::vector<G> gp;static std::vector<UINT> gi;      // gp, gi: the glass of the window at work, y: how far in from our plane its wall stands
static int clip(Q* a,int n,float x0,float x1,float z0,float z1){      // a convex piece of the pane, cut to x0..x1, z0..z1
 for(int side=0;side<4&&n;side++){Q o[12];int k=0;auto d=[&](const Q& q){return side==0?q.x-x0:side==1?x1-q.x:side==2?q.z-z0:z1-q.z;};
  for(int i=0;i<n;i++){const Q &p=a[i],&q=a[(i+1)%n];const float e=d(p),f=d(q);if(e>=0)o[k++]=p;if((e>=0)!=(f>=0)){const float t=e/(e-f);o[k++]={p.x+(q.x-p.x)*t,p.z+(q.z-p.z)*t};}}
  n=k;memcpy(a,o,sizeof(Q)*k);}
 return n;
}
static float wide3(const Q& a,const Q& b,const Q& c){return (b.x-a.x)*(c.z-a.z)-(c.x-a.x)*(b.z-a.z);}
static void quad(Vs& v,Is& i,const V* q){const uint32_t b=uint32_t(v.size());for(int k=0;k<4;k++)v.push_back(q[k]);for(uint32_t k:{0u,1u,2u,0u,2u,3u})i.push_back(b+k);}
// one 64 m square: its panes, what hangs in the windows and which rooms they show at this hour
static void make(Square& o){
 const DWORD a=Rooms::start_[o.id],n=Rooms::start_[o.id+1]-a;if(!n)return;static std::vector<DWORD> si;static std::vector<short> pt;static std::vector<WORD> co;si.resize(n);if(!take(fg,long(32+4*size_t(a)),si.data(),n))return;
 const long shapesAt=long(32+4*size_t(Rooms::count)),pointsAt=shapesAt+long(nshape)*16,cornersAt=pointsAt+long(npoint)*6;const float ox=Rooms::X0+(o.id%Rooms::nx+.5f)*64,oy=Rooms::Y0+(o.id/Rooms::nx+.5f)*64,hour=o.step*.25f;
 std::vector<Front> fronts;      // the windows of this square and whether they have a room, for the lit panes in front of them
 std::vector<Rooms::Frame> hang;std::vector<char> solid;for(auto z=std::lower_bound(lits.begin(),lits.end(),o.id,[](const Lit& l,int id){return l.square<id;});z!=lits.end()&&z->square==o.id;++z){Rooms::Place p={};p.x=z->x;p.y=z->y;p.z=z->z;p.ang=z->ang;p.w=z->w;p.h=z->h;hang.push_back(Rooms::frameOf(p));solid.push_back(z->solid);}
 const float low=o.fine?2*LOWER:LOWER;float ground=1e9f;for(DWORD w=0;w<n;w++)ground=std::min(ground,Rooms::place[a+w].z);
 // The fine layer hangs 600 m under the coarse one. Its own front pane stands a millimetre behind the first, down there, and sends the ray on: where it stands the coarse curtains are never met, and nothing of the square changes when somebody walks by.
 stands.clear();const Rooms::Hour t={hour,hour<6.25f||hour>19.25f?1.f:0.f,hour>=16.9f||hour<8,0,1};std::unordered_map<unsigned long long,std::vector<std::array<float,4>>> hung;static std::unordered_map<int,std::pair<float,float>> span;span.clear();      // span: what hangs behind a window of several panes hangs there once, so it has to begin before the outermost of them and behind the innermost
 for(DWORD w=0;w<n;w++)if(const int ix=Rooms::place[a+w].ix;ix&&si[w]<nshape){const Shape& h=kinds_[si[w]];if(h.lo||h.hi){auto& q=span.emplace(ix,std::make_pair(0.f,0.f)).first->second;q.first=std::min(q.first,h.lo*.001f);q.second=std::max(q.second,h.hi*.001f);}}
static Rooms::Opening op[Rooms::MOST_OPENINGS];
 for(DWORD w=0;w<n;w++){o.turn(false);
  const Rooms::Place& p=Rooms::place[a+w];if(si[w]>=nshape)continue;if(o.fine){const float x=p.x-o.eye[0],y=p.y-o.eye[1],z=p.z-o.eye[2];if(x*x+y*y+z*z>FINE_*FINE_)continue;}const Rooms::Frame k=Rooms::frameOf(p);fronts.push_back({k,false,{}});int no=1;bool slanted=false;float reach[2]={0,0};const Rooms::PlanRoom* plan=Rooms::roomOf(p);Stand* stand=nullptr;int at=-1;
  if(plan){const Rooms::PlanWindow& q=Rooms::planWindow[a+w];stand=&standOf(*plan,t,o.eye);at=standAt(*stand,stand->corner?q.front:0);if(at<0)continue;
   // the window in metres of its wall, from the middle of the room (of its end, for a window there)
   Rooms::Opening& r=op[0];r=Rooms::Opening{};Rooms::Frame f=k;f.u[0]=-k.out[1];f.u[1]=k.out[0];      // to the right as the house has it. Where the wall wears its picture mirrored (87,323 of 291,650 windows) k.u runs to the left, and the room behind was mirrored with it: BARGAIN CORNER read backwards (Snow1172)
   float mid=q.front==0?q.x*.01f-plan->w*.005f:q.front==1?stand->D*.5f-q.x*.01f:q.x*.01f-stand->D*.5f;
   slanted=false;if(q.front<3&&(!q.front||stand->corner)&&!stand->row){const int to=slantAt(*stand,*plan,q.front,f,mid,reach);if(to>=0){at=to;slanted=true;o.slanted++;}}
   const float whole=mid+float((k.id[0]-k.c[0])*f.u[0]+(k.id[1]-k.c[1])*f.u[1]);
   r.what=Rooms::ROOM;r.at[0]=k.c[0]-f.u[0]*mid;r.at[1]=k.c[1]-f.u[1]*mid;r.at[2]=plan->z;r.right[0]=f.u[0];r.right[1]=f.u[1];r.x0=r.cx0=whole-k.allW*.5f;r.x1=r.cx1=whole+k.allW*.5f;r.z0=r.cz0=float(k.id[2]-plan->z)-k.allH*.5f;r.z1=r.cz1=r.z0+k.allH;
   r.curtain=stand->curtain>=0?stand->curtain:Rooms::blindAt(stand->blind,plan->seed,q.no&63);const Rooms::Dice d={(plan->seed+(q.no&63)*37)%1021};r.curtainTurned=d(5)>.5f;memcpy(r.dye,stand->dye,12);}
  else{no=Rooms::openings(p,k,t,op);if(op[0].what!=Rooms::ROOM)continue;}      // stores, halls, shop fronts: the game's own window
  const Shape h=kinds_[si[w]];if(!h.ni)continue;pt.resize(h.nv*3);co.resize(h.ni);if(!take(fg,pointsAt+long(h.v)*6,pt.data(),h.nv*3)||!take(fg,cornersAt+long(h.i)*2,co.data(),h.ni))continue;
  const float in[2]={-k.out[0],-k.out[1]},rr[2]={in[1],-in[0]};bool any=false,bright=false;
  gp.clear();gi.clear();for(DWORD j=0;j<h.nv;j++)gp.push_back({pt[j*3]*.001f,pt[j*3+1]*.001f,pt[j*3+2]*.001f});for(WORD c:co)gi.push_back(std::min<WORD>(c,h.nv-1));float near_=h.lo*.001f,far_y=h.hi*.001f;if(h.lo||h.hi)o.bent++;if(p.ix){auto q=span.find(p.ix);if(q!=span.end()){near_=std::min(near_,q->second.first);far_y=std::max(far_y,q->second.second);}}      // near_, far_y: the wall's outermost and innermost place behind this glass; what hangs behind the glass begins at the innermost
  for(int e=0;e<no;e++){const Rooms::Opening& r=op[e];int way=1,lamp=0;float glow=1,wx,wz;
   float shift=0;if(plan){lamp=stand->lamp;glow=stand->glow;
    const float c=(r.cx0+r.cx1)*.5f;const int side=Rooms::planWindow[a+w].front;
    if(side&&!stand->corner&&!stand->row){const float lim=std::max(0.f,stand->W*.5f-(r.cx1-r.cx0)*.5f-.1f);shift=std::min(lim,std::max(-lim,c))-c;}      // a window round the corner of a room far away: as if it were in the front
    if(stand->row){const float x=std::max(0.f,c+(side?stand->D:stand->W)*.5f),p=5;const int i=std::max(0,int(x/p)),j=2+(stand->first+i)%stand->row;shift=(j-(BAYS-1)*.5f+x/p-i-.5f)*5-c;}      // the same place in a bay of the same kind
    wx=stand->row?BAYS*2.5f-.012f:(side&&stand->corner?stand->D:stand->W)*.5f-.012f;wz=std::min(stand->H-.012f,7.98f);if(slanted)shift=0;else{reach[0]=-wx;reach[1]=wx;
     if(side&&stand->corner&&!stand->row&&stand->deep<stand->D-.02f){      // the house is deeper than its room: a window of the side wall that lies behind the back wall looks in just before it (it looked into nothing: 1919 511, Snow1177)
      const float half=(r.cx1-r.cx0)*.5f+.05f,end=stand->deep-stand->D*.5f-.02f;if(side==1){reach[0]=-end;shift=std::max(0.f,-end+half-c);}else{reach[1]=end;shift=std::min(0.f,end-half-c);}}}}
   else{const Rooms::Room& size=Rooms::rooms[r.room];const int lift=int(ceilf(r.lift/LIFT-.02f));if(models[model(r.room,lift)]->state<0)continue;lamp=lampOf(r.light,r.hue,size,glow);way=r.right[0]*rr[0]+r.right[1]*rr[1]>0?1:-1;
    std::vector<Draw> part;part.push_back(drawOf(r.room,lift,0,0,float(way),0));with(part,r.room,lift,0,0);at=spot(std::move(part),lamp,PLAIN_,lamp==4?size.glow[0]:lamp==5?size.glow[1]:1);if(at<0)continue;wx=size.W*.5f-.012f;wz=std::min(size.H+lift*LIFT-.012f,7.98f);reach[0]=-wx;reach[1]=wx;}
   {const float q[3]={plan?stand->mid[0]:float(r.at[0]),plan?stand->mid[1]:float(r.at[1]),plan?stand->mid[2]:float(r.at[2])+1.5f};bool there=false;for(size_t i=o.used.size();i-->0&&!there;)there=o.used[i].slot==at&&fabsf(o.used[i].p[0]-q[0])+fabsf(o.used[i].p[1]-q[1])+fabsf(o.used[i].p[2]-q[2])<3;if(!there)o.used.push_back({at,{q[0],q[1],q[2]}});}
   bright=bright||lamp>=10||lamp==4||lamp==8;const float X=placeX(at),R=placeRow(at)*16.f;const double bx=r.at[0]-ox,by=r.at[1]-oy,bz=r.at[2];
   auto put=[&](float x,float y,float z,float down,float nx,float ny){V v={};v.position[0]=float(bx+r.right[0]*x+in[0]*y);v.position[1]=float(by+r.right[1]*x+in[1]*y);v.position[2]=float(bz+z-down);v.normal[0]=nx;v.normal[1]=ny;v.color=0xffffffff;return v;};
   auto into=[&](V v,float x,float z,bool layer){v.texcoord[0]=X+way*std::min(reach[1],std::max(reach[0],x+shift));v.texcoord[1]=R+std::min(wz,std::max(.012f,z))+(layer?8:0);return v;};
   const float gx=float((k.c[0]-r.at[0])*r.right[0]+(k.c[1]-r.at[1])*r.right[1]),gz=float(k.c[2]-r.at[2]),gu=k.u[0]*r.right[0]+k.u[1]*r.right[1];
   const size_t spillFrom=o.pane.size();for(size_t q=0;q+2<gi.size();q+=3){Q c[12];float cy[3];for(int j=0;j<3;j++){const G& s=gp[gi[q+j]];c[j]={gx+gu*s.x,gz+s.z};cy[j]=s.y;if(no==1){c[j].x=std::min(r.cx1-.003f,std::max(r.cx0+.003f,c[j].x));c[j].z=std::min(r.cz1-.003f,std::max(r.cz0+.003f,c[j].z));}}
    const Q c0=c[0],c1=c[1],c2=c[2];const float full=wide3(c0,c1,c2);const int nc=no>1?clip(c,3,r.x0,r.x1,r.z0,r.z1):3;if(nc<3)continue;any=true;const uint32_t b0=uint32_t(o.pane.size());
    for(int j=0;j<nc;j++){const float y=no==1?cy[j]:fabsf(full)<1e-7f?cy[0]:cy[0]+((cy[1]-cy[0])*wide3(c2,c0,c[j])+(cy[2]-cy[0])*wide3(c0,c1,c[j]))/full;V v=put(c[j].x,y+(o.fine?.001f-T_out:-T_out),c[j].z,o.fine?LOWER:0,k.out[0],k.out[1]);if(curtains)v.texcoord[1]=-1;else v=into(v,c[j].x,c[j].z,false);o.pane.push_back(v);}
    for(int j=2;j<nc;j++)for(uint32_t i:{0u,uint32_t(j-1),uint32_t(j)})o.pi.push_back(b0+i);}
   // What all other rays find instead of the room: a pane that glows as the room does, so that a lit window lights the snow on its sill and stands in wet streets and other windows (Snow1007: the sill was darker than without rooms).
   // red: neutral light, blue: warm, alpha: a screen
   {const float g=glow>0?(r.curtain<0?1.f:.7f):.7f;const auto c=[&](float f){return DWORD(std::min(255.f,255*f*g));};const DWORD give=lamp>=13?c(.35f)<<16|c(.65f):lamp>=10?c(1)<<16:lamp==4?c(.45f):lamp==5?c(.35f)<<24:0;for(size_t q=spillFrom;q<o.pane.size();q++)o.pane[q].color=give;}
   if(!curtains)continue;
   // the layer behind the glass, once a window even when several panes look through it
   const unsigned long long key=plan?1ull<<63|(unsigned long long)(Rooms::planWindow[a+w].front&3)<<56|(unsigned long long)(plan-Rooms::planRoom)<<8|(Rooms::planWindow[a+w].no&255):(unsigned long long)(unsigned(int(floor(r.at[0]*50)))&0xfffff)<<42^(unsigned long long)(unsigned(int(floor(r.at[1]*50)))&0xfffff)<<22^(unsigned long long)(unsigned(int(floor(r.at[2]*50)))&0x3fff)<<8^unsigned(int(r.cx0*20)+128)&255;auto& hangs=hung[key];
   {bool there=!plan&&!hangs.empty();for(const auto& h:hangs)there=there||(r.cx0>h[0]-.06f&&r.cx1<h[1]+.06f&&r.cz0>h[2]-.06f&&r.cz1<h[3]+.06f);if(there)continue;hangs.push_back({r.cx0,r.cx1,r.cz0,r.cz1});}      // windows metres apart can have the same number in their room (5,780 of them, Snow1174 lab): the second one had neither curtain nor room, one looked into nothing
   const float x0=r.cx0,x1=r.cx1,z0=r.cz0,z1=r.cz1,sx=(x1-x0)/1.5f,sz=(z1-z0)/1.7f;const int cu=r.curtain<0?16:r.curtain;float dye=0;if(cu<3)dye=r.dye[0]>.9f?8.f:r.dye[0]>.5f?2.f:r.dye[0]<.25f?4.f:6.f;
   const DWORD some=DWORD(255*glow),share=lamp>=10?0x00ffff00:lamp==4?0x00ff0000|some:lamp==5?0x00ff0000|some<<24:lamp==6?0x00ff1000:0x00ff0000;      // red: the day, green: ceiling lamp, blue: small lamp, alpha: television
   for(int net=0;net<2;net++){const Cloth* set=o.fine?cloths:o.level>1||p.z>ground+35?farther:far_;const Cloth& c=set[cu].i[net].empty()&&!net?set[16]:set[cu];if(c.i[net].empty())continue;Vs& to=net?o.net:o.cloth;Is& ti=net?o.ni:o.ci;const uint32_t b0=uint32_t(to.size());
    for(const VertF& s:c.v[net]){const float sx_=r.curtainTurned?-s.p[0]:s.p[0];V v=put(x0+(sx_/1.5f+.5f)*(x1-x0),s.p[1]<.003f?near_-.012f:far_y+s.p[1],z0+s.p[2]*sz,low,k.out[0],k.out[1]);      // the reveal begins before the pane: no gap at its edge
     v.texcoord[0]=s.u[0]+dye;v.texcoord[1]=s.u[1];v.color=share;to.push_back(v);}
    for(WORD i:c.i[net])ti.push_back(b0+i);}
   // behind it the way into the room, a little wider than the opening, with sides so that nothing is seen past it
   // A shop has glass from door to door: there the way in stands right behind the reveal and no wider than the opening. A hand's breadth wider and 30 cm deep, the boxes of both windows stood as dark boards in the open door (Snow1173).
   const bool shop=plan&&plan->use==13&&r.curtain<0;const float back=shop?REVEAL+.012f:BACK,wide=shop?.006f:.2f*sx;
   const float px0=std::max(reach[0]-shift,x0-wide),px1=std::min(reach[1]-shift,x1+wide),pz0=std::max(.012f,z0-.25f*sz),pz1=std::min(wz,z1+.2f*sz);
   {const float c[4][2]={{px0,pz0},{px1,pz0},{px1,pz1},{px0,pz1}};V q[4];for(int j=0;j<4;j++)q[j]=into(put(c[j][0],far_y+back,c[j][1],low,k.out[0],k.out[1]),c[j][0],c[j][1],true);quad(o.pane,o.pi,q);
    const float t=.0015f,d[4][2]={{x0-t,z0-t},{x1+t,z0-t},{x1+t,z1+t},{x0-t,z1+t}};const VertF& paint=cloths[16].v[0][0];
    // the baked reveals have no walls at all on their first 46 mm, those of seven curtains none anywhere: seen from the side the sky under the map stood there as a white line (Snow1002). Our own four walls, a hair outside
    {const auto& g=d;for(int j=0;j<4;j++){const int f=(j+1)&3;V s[4]={put(g[j][0],near_-.012f,g[j][1],low,k.out[0],k.out[1]),put(g[f][0],near_-.012f,g[f][1],low,k.out[0],k.out[1]),put(g[f][0],far_y+REVEAL+.002f,g[f][1],low,k.out[0],k.out[1]),put(g[j][0],far_y+REVEAL+.002f,g[j][1],low,k.out[0],k.out[1])};for(V& v:s){v.texcoord[0]=paint.u[0];v.texcoord[1]=paint.u[1];v.color=share;}quad(o.cloth,o.ci,s);}}
    for(int j=0;j<4;j++){const int f=(j+1)&3;V s[4]={put(d[j][0],far_y+REVEAL,d[j][1],low,k.out[0],k.out[1]),put(d[f][0],far_y+REVEAL,d[f][1],low,k.out[0],k.out[1]),put(c[f][0],far_y+back,c[f][1],low,k.out[0],k.out[1]),put(c[j][0],far_y+back,c[j][1],low,k.out[0],k.out[1])};for(V& v:s){v.texcoord[0]=paint.u[0];v.texcoord[1]=paint.u[1];v.color=share;}quad(o.cloth,o.ci,s);}}
  }
  if(!any)continue;o.windows++;if(o.fine)continue;fronts.back().any=true;if(h.hi-h.lo>10)for(WORD c:gi)fronts.back().bend.push_back(gp[c]);float lit=0;for(const auto& q:hang){const float f=litBefore(fronts.back(),q);if(f>0&&(lit<=0||f<lit))lit=f;}const float gl=glassAt(lit);const uint32_t b0=uint32_t(o.glass.size());float lo[2]={1e9f,1e9f},hi[2]={-1e9f,-1e9f};for(const G& g:gp){lo[0]=std::min(lo[0],g.x);hi[0]=std::max(hi[0],g.x);lo[1]=std::min(lo[1],g.z);hi[1]=std::max(hi[1],g.z);}
  const int cell=std::min(7,int(k.dice(71)*8))+(bright?0:8);const bool turn=k.dice(72)>.5f;      // glass_frost.dds (tools/rooms/frost.py): 4 x 4 whole windows, frost out of the corners; one of the first eight, or its mirror image, for each window; the other eight are the same without lamplight in the film
  for(const G& g:gp){V v={};const float x=g.x,z=g.z,off=gl-g.y;v.position[0]=float(k.c[0]-ox)+k.u[0]*x+k.out[0]*off;v.position[1]=float(k.c[1]-oy)+k.u[1]*x+k.out[1]*off;v.position[2]=float(k.c[2])+z;v.normal[0]=k.out[0];v.normal[1]=k.out[1];v.color=0xffffffff;{const float a=(x-lo[0])/std::max(.05f,hi[0]-lo[0]),b=(hi[1]-z)/std::max(.05f,hi[1]-lo[1]);v.texcoord[0]=(cell%4+.03f+.94f*(turn?1-a:a))*.25f;v.texcoord[1]=(cell/4+.03f+.94f*b)*.25f;}o.glass.push_back(v);}
  for(UINT c:gi)o.gi.push_back(b0+c);
 }
 // The game hangs a lit pane of its own in front of many windows by night: 2 to 12 cm further out, of another size and with other bars (8,621 of them, 12-22). Where a room stands behind it
 // camera rays do not see it (texture coordinate below -1.5, r9), so the painted frame and our pane meet exactly. All other rays still find it: it goes on lighting the street.
 // The plate covers the whole piece (litpieces.py: true outlines): beside the window the painted frame shows, as by day. Only as wide as the window it left bright strips there (Snow1008, flats). Where a window without a room hangs
 // under the same piece, the others get plates of their own, a hand wider than they are. For the crack between frame and brick, through which the sky under the map shone as a white line (Snow1004), a dark strip closes it from behind.
 if(!o.fine)for(const Rooms::Frame& k:hang){o.turn(false);float ahead=0;bool bare=false;static std::vector<const Front*> behind;behind.clear();
  for(const Front& front:fronts){const float f=litBefore(front,k);if(f<=0)continue;if(!front.any){bare=true;continue;}ahead=std::max(ahead,f);behind.push_back(&front);}
  if(ahead<=0)continue;const float hw=k.W*.5f+.04f,hh=k.H*.5f+.04f,out=behindLit(ahead)+STEP-ahead;const bool hard=solid[&k-hang.data()]!=0;o.lit++;
  for(const Front* front:behind){const Rooms::Frame* b=&front->k;const bool bend=!front->bend.empty(),cut=bare&&!bend;V q[4]={};const float du=float((b->c[0]-k.c[0])*k.u[0]+(b->c[1]-k.c[1])*k.u[1]),dz=float(b->c[2]-k.c[2]),x0=cut?std::max(-hw,du-b->W*.5f-.12f):-hw,x1=cut?std::min(hw,du+b->W*.5f+.12f):hw,z0=cut?std::max(-hh,dz-b->H*.5f-.12f):-hh,z1=cut?std::min(hh,dz+b->H*.5f+.12f):hh;if((cut||front==behind[0])&&x1-x0>.05f&&z1-z0>.05f){
   for(int j=0;j<4;j++){const float x=j==1||j==2?x1:x0,z=j>1?z1:z0;V& v=q[j];v.position[0]=float(k.c[0]-ox)+k.u[0]*x+k.out[0]*out;v.position[1]=float(k.c[1]-oy)+k.u[1]*x+k.out[1]*out;v.position[2]=float(k.c[2])+z;
    v.normal[0]=k.out[0];v.normal[1]=k.out[1];v.color=0xffffffff;v.texcoord[0]=hard?out+.0008f:0;v.texcoord[1]=hard?-2.2f:-2;}      // a pane drawn solid (material byte 4, litsolid.py) ends the ray: Remix r14 steps past it
   quad(o.pane,o.pi,q);
   // Its back shone on our glass and on the bars behind it: a second, blurred blind in the room (Snow1002). A plate half a millimetre behind it lets every ray from in there go by: such rays go on 1 mm further, camera rays never see it.
   for(V& v:q){v.position[0]-=k.out[0]*(out+.0005f);v.position[1]-=k.out[1]*(out+.0005f);v.texcoord[0]=0;v.texcoord[1]=-3;}quad(o.pane,o.pi,q);}
   if(curtains&&(k.W>b->W+.06f||k.H>b->H+.06f)){const VertF& paint=cloths[16].v[0][0];const float a0=bend?-k.W*.5f:du-b->W*.5f+.02f,a1=bend?k.W*.5f:du+b->W*.5f-.02f,c0=dz-b->H*.5f+.02f,c1=dz+b->H*.5f-.02f,back=-ahead-.012f;const float XA=std::max(-k.W*.5f,a0-.35f),XB=std::min(k.W*.5f,a1+.35f),ZA=std::max(-k.H*.5f,c0-.35f),ZB=std::min(k.H*.5f,c1+.35f);
    const float in_[4][2]={{a0,c0},{a1,c0},{a1,c1},{a0,c1}},ex[4][2]={{std::min(XA,a0),std::min(ZA,c0)},{std::max(XB,a1),std::min(ZA,c0)},{std::max(XB,a1),std::max(ZB,c1)},{std::min(XA,a0),std::max(ZB,c1)}};
    for(int j=0;j<4;j+=bend?2:1){const int f=(j+1)&3;const float* r[4]={ex[j],ex[f],in_[f],in_[j]};V s[4]={};for(int n=0;n<4;n++){V& v=s[n];v.position[0]=float(k.c[0]-ox)+k.u[0]*r[n][0]+k.out[0]*back;v.position[1]=float(k.c[1]-oy)+k.u[1]*r[n][0]+k.out[1]*back;v.position[2]=float(k.c[2])+r[n][1];v.normal[0]=k.out[0];v.normal[1]=k.out[1];v.texcoord[0]=paint.u[0];v.texcoord[1]=paint.u[1];v.color=0x00300000;}quad(o.cloth,o.ci,s);}}}
 }
 o.turn(true);
}
static void worker(){SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 if(!Rooms::readRooms(base+"rooms.txt")||!Rooms::readPlaces(base+"places.bin")||!glass()){Log("rooms rtx: rooms.txt, places.bin and glass.bin do not fit together, no rooms");return;}
 Rooms::planOn=GetPrivateProfileIntA("RealWindows","SharedRooms",1,(base+"RealWindows.ini").c_str())!=0;Rooms::shopsOn=GetPrivateProfileIntA("RealWindows","Shops",1,(base+"RealWindows.ini").c_str())!=0;const bool plan=Rooms::readPlan(base+"plan.bin");Log("rooms rtx: plan of the houses: %s, %u rooms",!plan?"none":Rooms::planOn?"on":"off",Rooms::planRooms);
 readLits();readCurtains();Log("rooms rtx: %u windows, %u kinds of pane, %u rooms",Rooms::count,nshape,unsigned(Rooms::rooms.size()));ready=true;
 for(;;){WaitForSingleObject(go,1000);for(;;){
  Model* want=nullptr;{std::lock_guard<std::mutex> l(ms);for(auto& o:models)if(o->state==0){want=o.get();break;}}if(want){if(modelKb>MODELS_)Sleep(5);else try{readModel(*want);}catch(const std::bad_alloc&){Vs().swap(want->v);Is().swap(want->i);Frost::Short::hit("furniture of the rooms");}continue;}
  Job j;{std::lock_guard<std::mutex> l(m);if(jobs.empty()||busy)break;busy=true;j=jobs.front();jobs.pop_front();}std::unique_ptr<Square> s(new Square());s->id=j.id;s->fine=j.fine;s->step=j.step;s->level=j.level;s->film=j.film;memcpy(s->eye,j.eye,12);s->known.swap(j.sign);
  try{make(*s);}catch(const std::bad_alloc&){for(auto& q:s->v)Vs().swap(q);for(auto& q:s->i)Is().swap(q);s->used.clear();s->bad=true;Frost::Short::hit("rooms");}
#ifdef RTXLAB
  printf("BUILT %d%s level %d windows %u slanted %u bent %u lit %u tri",s->id,s->fine?"fine":"",s->level,s->windows,s->slanted,s->bent,s->lit);for(UINT t:s->tris)printf(" %u",t);printf(" points");for(UINT t:s->points)printf(" %u",t);printf(" parts %u, most waiting %ld KB",s->parts,long(mostKb));printf("\n");
#endif
  {std::lock_guard<std::mutex> l(m);done.push_back(std::move(s));}}}}
static bool start(){
 static bool tried=false;if(tried)return !off;tried=true;off=true;base=g_dir+"..\\RealWindows\\";const std::string ini=base+"RealWindows.ini";char gone[8];
 if(GetEnvironmentVariableA("IV6_REALWINDOWS_OFF",gone,sizeof gone)||!GetPrivateProfileIntA("RealWindows","Enabled",1,ini.c_str())||!GetPrivateProfileIntA("RealWindows","RealWindows",1,ini.c_str())){Log("rooms rtx: switched off");return false;}
 for(const char* n:{"rooms.txt","places.bin","glass.bin"})if(GetFileAttributesA((base+n).c_str())==INVALID_FILE_ATTRIBUTES){Log("rooms rtx: no %s, off",n);return false;}
 off=false;go=CreateEventA(nullptr,FALSE,FALSE,nullptr);std::thread([]{Frost::Short::guard("rooms",worker);}).detach();return true;
}

// Our glass stands before every window with a room and has its frost in it (glass_frost.dds). An ice film of the decorations on the painted pane then lies behind that glass, and there Remix takes
// anything half transparent for solid (the pass behind glass knows no blending): the room was gone behind a dark sheet with a torn hole where the film was exactly 0 (hotel, Snow1197 to Snow1307). So no film where a glass of ours is.
static bool glassUp(){return !off&&ready&&T_on>.5f&&T_glass>.5f&&requested;}
static bool glazed(const float* p,float nx,float ny,float hw,float hh){      // p: middle of a film, n: its way out, hw hh: half its size
 if(!glassUp())return false;const int x0=int(floorf((p[0]-2-Rooms::X0)/64)),x1=int(floorf((p[0]+2-Rooms::X0)/64)),y0=int(floorf((p[1]-2-Rooms::Y0)/64)),y1=int(floorf((p[1]+2-Rooms::Y0)/64));
 for(int y=std::max(0,y0);y<=std::min(int(Rooms::ny)-1,y1);y++)for(int x=std::max(0,x0);x<=std::min(int(Rooms::nx)-1,x1);x++)for(DWORD i=Rooms::start_[y*Rooms::nx+x];i<Rooms::start_[y*Rooms::nx+x+1];i++){
  const Rooms::Place& q=Rooms::place[i];const float dz=p[2]-q.z;if(fabsf(dz)>hh+q.h*.005f-.03f)continue;const float dx=p[0]-q.x,dy=p[1]-q.y;if(dx*dx+dy*dy>64)continue;const double g=q.ang/32767.*3.14159265358979;const float ox=float(cos(g)),oy=float(sin(g));
  if(ox*nx+oy*ny>.8f&&fabsf(dx*ox+dy*oy)<.35f&&fabsf(dx*oy-dy*ox)<hw+q.w*.005f-.03f)return true;}
 return false;
}

static remixapi_MaterialHandle paneSkin=nullptr,glasses[4]={},clothSkin=nullptr,innerSkin=nullptr;
static std::wstring wide(const std::string& s){wchar_t full[MAX_PATH*2]={};const std::wstring w(s.begin(),s.end());GetFullPathNameW(w.c_str(),MAX_PATH*2,full,nullptr);return full;}
// The four faces of a double pane in one: 1.52 (one face) gave .007 of light against .10 in the room and was not to be seen (Snow1001). Made again under the same number when dusk or the test tool changes it: by day the snow and the sky across the street stood in it like torn film (Snow1007, from below), so it is weaker then.
// Four steps of dusk, each with a glass of its own. Remix goes on with the old one when a material is made anew under the same number (Snow1009: the frost of the day stood in the windows at night), so a new one has a new number,
// and the panes are sent again when the dusk has moved a step: which glass they have is part of their sign. film: step of the dusk + 4 for each change of the tool words
static int film=0;static int duskNow(){return int(floorf(night()*3+.5f));}
static void makeGlass(){static float was[4]={-1,-1,-1,-1};const float now[4]={T_ior,T_iorDay,T_frost,T_one};film=film/4*4+duskNow();if(!memcmp(was,now,16))return;if(was[0]>=0)film+=4;memcpy(was,now,16);
 for(int step=0;step<4;step++){const float dusk=step/3.f,ior=1+(T_ior-1)*(T_iorDay+(1-T_iorDay)*dusk);remixapi_MaterialHandle& glassSkin=glasses[step];if(glassSkin)g_rx->DestroyMaterial(glassSkin);glassSkin=nullptr;remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.normalTexture=mi.tangentTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 remixapi_MaterialInfoTranslucentEXT tr={};tr.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_TRANSLUCENT_EXT;tr.transmittanceTexture=L"";tr.refractiveIndex=ior;tr.transmittanceColor={.93f,.955f,.95f};tr.transmittanceMeasurementDistance=.006f;tr.thinWallThickness_hasvalue=TRUE;tr.thinWallThickness_value=.006f;
 const std::wstring dirt=wide(base+"glass_frost.dds");if(GetPrivateProfileIntA("RealWindows","GlassLook",1,(base+"RealWindows.ini").c_str())&&GetFileAttributesW(dirt.c_str())!=INVALID_FILE_ATTRIBUTES){tr.transmittanceTexture=dirt.c_str();tr.useDiffuseLayer=TRUE;}
 mi.pNext=&tr;mi.hash=0x4956365258510000ull+(film/4*4+step);mi.albedoTexture=mi.emissiveTexture=L"";mi.emissiveIntensity=0;
 // Remix lights such a layer out of the fog's light, at a quarter of what a white film gets: no frost was to be seen (Snow1008). It brings its own, as the curtains do: daylight by day, by night the light of the room, behind lit windows only
 const std::wstring film=wide(base+(dusk<.5f?"glass_frost_day.dds":"glass_frost_night.dds"));if(tr.useDiffuseLayer&&T_frost>0&&GetFileAttributesW(film.c_str())!=INVALID_FILE_ATTRIBUTES){mi.emissiveTexture=film.c_str();mi.emissiveIntensity=T_frost*(dusk<.5f?.11f*(1-dusk):.35f*dusk);mi.emissiveColorConstant={1,1,1};}
 const auto e=g_rx->CreateMaterial(&mi,&glassSkin);if(e!=REMIXAPI_ERROR_CODE_SUCCESS){glassSkin=nullptr;Log("rooms rtx: glass refused %d",int(e));} }
}
static bool skins(){
 static int state=0;if(state)return state>0;state=-1;remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.opacityConstant=1;op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 op.albedoConstant={.03f,.032f,.035f};op.roughnessConstant=.12f;mi.hash=0x4956365258500001ull;const std::wstring even=wide(base+"pane_lit.dds");if(GetFileAttributesW(even.c_str())!=INVALID_FILE_ATTRIBUTES){mi.emissiveTexture=even.c_str();mi.emissiveIntensity=1;mi.emissiveColorConstant={1,1,1};}      // the same light in all four: which of them burns is in the points
 if(g_rx->CreateMaterial(&mi,&paneSkin)!=REMIXAPI_ERROR_CODE_SUCCESS){Log("rooms rtx: the pane was refused");return false;}
 auto baked=[&](const std::string& name,uint64_t id){const std::wstring col=wide(base+name+"_col.dds"),lit=wide(base+name+(GetFileAttributesA((base+name+"_lit7.dds").c_str())!=INVALID_FILE_ATTRIBUTES?"_lit7.dds":"_lit.dds"));op.albedoConstant={1,1,1};op.roughnessConstant=1;op.metallicConstant=1;mi.hash=id;mi.albedoTexture=col.c_str();mi.emissiveTexture=lit.c_str();mi.emissiveIntensity=1;mi.emissiveColorConstant={1,1,1};
  remixapi_MaterialHandle h=nullptr;if(g_rx->CreateMaterial(&mi,&h)!=REMIXAPI_ERROR_CODE_SUCCESS){h=nullptr;Log("rooms rtx: pictures of %s refused",name.c_str());}return h;};
 for(size_t i=0;i<Rooms::rooms.size();i++)skinOf.push_back(baked(Rooms::rooms[i].name,0x4956365258500100ull+i));if(curtains)clothSkin=baked("curtains",0x4956365258500003ull);if(Rooms::planRoom&&GetFileAttributesA((base+"inner_col.dds").c_str())!=INVALID_FILE_ATTRIBUTES)innerSkin=baked("inner",0x4956365258500004ull);
 makeGlass();
 state=1;return true;
}
static remixapi_MeshHandle mesh(const Vs& v,const Is& i,remixapi_MaterialHandle s){
 if(i.empty()||!s)return nullptr;static uint64_t serial=0;remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=v.data();t.vertices_count=v.size();t.indices_values=i.data();t.indices_count=i.size();t.material=s;remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365250000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&t;
 remixapi_MeshHandle h=nullptr;return g_rx->CreateMesh(&me,&h)==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
struct Light{float scale;DWORD code;};
static Light weights(float day,float main,float small_,float tv){const float top=std::max(1.f,std::max(std::max(day,main),std::max(small_,tv))/4);auto c=[&](float w){return DWORD(std::min(255.f,sqrtf(std::max(0.f,w/top))*127.5f+.5f));};return {top,c(day)|c(main)<<8|c(small_)<<16|c(tv)<<24};}
static const float LEVEL[4]={1,0,0,1};
static void show(remixapi_MeshHandle h,const float* at,const float* m,DWORD modifiers,const Light& w,const float* hue,bool blend=false,bool two=true){
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestCompareOp=7;bl.alphaBlendEnabled=blend;bl.srcColorBlendFactor=blend?6:1;bl.dstColorBlendFactor=blend?7:0;bl.srcAlphaBlendFactor=1;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=2;bl.textureAlphaArg2Source=0;bl.writeMask=15;
 remixapi_InstanceInfoD3DOverridesEXT ov={};if(modifiers){ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;ov.modifierFlags=modifiers;ov.emissiveScale=w.scale;ov.packedWetness=w.code;if(hue)memcpy(ov.multiUse,hue,12);bl.pNext=&ov;}
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=h;ob.doubleSided=two;auto& t=ob.transform.matrix;t[0][0]=m[0];t[0][1]=m[1];t[1][0]=m[2];t[1][1]=m[3];t[2][2]=1;t[0][3]=at[0];t[1][3]=at[1];t[2][3]=at[2];
 Frost::Keep::now=true;if(!Frost::Keep::put(ob,bl,modifiers?&ov:nullptr))g_rx->DrawInstance(&ob);Frost::Keep::now=false;
}
// Only camera rays look through a pane, so nobody sees the rooms of a square that lies behind the eye: its panes and curtains stay (their light falls on the street), its rooms are not
// placed. Within ASIDE metres all stay, for a mirror close by. A square just left stays two seconds more, so that looking to and fro costs nothing. VIWinter.ini RtxRoomsBehind=1: all, as before.
static const float ASIDE=40;
static bool ahead(const float* cam,const float* dir,float cx,float cy,float d){
 if(Frost::T_rxback>.5f||d<ASIDE)return true;const float flat=sqrtf(dir[0]*dir[0]+dir[1]*dir[1]);if(!(flat>.5f))return true;
 const float x=cx-cam[0],y=cy-cam[1],front=(x*dir[0]+y*dir[1])/flat,side=fabsf(x*dir[1]-y*dir[0])/flat;return front>-52&&side<85+1.75f*std::max(0.f,front+4);
}
static void trace(const float* cam,const float* dir){
 if(!start()||T_on<.5f||!requested)return;const double t0=Frost::nowMs();tick++;for(size_t i=0;i<grave.size();)if(tick-grave[i].first>4){g_rx->DestroyMesh(grave[i].second);grave[i]=grave.back();grave.pop_back();}else i++;
 if(!ready||!skins())return;makeGlass();const float reach=Frost::T_rxcard<=0||Frost::T_rxcard>=14?T_reach:std::min(T_reach,Frost::T_rxcard<10?90.f:110.f);static std::vector<std::shared_ptr<const Spot>> now;static UINT nowTurn=0;static std::vector<Model*> mod;{std::unique_lock<std::mutex> l(ms,std::try_to_lock);if(l.owns_lock()){if(nowTurn!=spotsTurn){now=spots;nowTurn=spotsTurn;}for(size_t i=mod.size();i<models.size();i++)mod.push_back(models[i].get());}}
 int taken=0;for(auto* o:mod)if(o->state==1){o->mesh=mesh(o->v,o->i,o->skin>=0?skinOf[o->skin]:o->room==CLOTHS?clothSkin:innerSkin);o->seen=tick;Log("rooms rtx: %s %d, ceiling +%.2f m, sides +%.2f m, gone %d, %u triangles, %.1f MB, mesh %p",o->skin>=0?Rooms::rooms[o->skin].name.c_str():o->room==WALLS?"walls with windows":o->room==CLOTHS?"their curtains":"street",o->room==ROW?9:o->lod,o->lift*LIFT,o->spread*SPREAD,o->gone,unsigned(o->i.size()/3),o->mb,o->mesh);Vs().swap(o->v);Is().swap(o->i);weigh(modelKb,-long(o->mb*1024));o->state=o->mesh?2:-1;if((taken+=int(o->mb*1024))>700)break;}      // a large one or a few small ones a frame
 // A square waits until every room it looks into is there in some fineness: no pane ever opens on nothing
 static std::unique_ptr<Square> held;static UINT heldAt=0;std::unique_ptr<Square> b;if(!held){std::unique_lock<std::mutex> l(m,std::try_to_lock);if(l.owns_lock()&&!done.empty()){held=std::move(done.front());done.pop_front();heldAt=tick;}}
 if(held){bool all=true,wake=false;for(const Used& u:held->used){if(size_t(u.slot)>=now.size()||!now[u.slot]){all=false;continue;}for(const Draw& d:now[u.slot]->part){bool one=false,bad=true;for(int k:d.model)if(k<int(mod.size())){one=one||mod[k]->state==2;bad=bad&&mod[k]->state==-1;}else bad=false;if(!one&&!bad){all=false;const int k=d.model[2];if(k<int(mod.size())){mod[k]->seen=tick;if(mod[k]->state==3){mod[k]->state=0;wake=true;}}}}}if(wake)SetEvent(go);if(all||tick-heldAt>900)b=std::move(held);}
 static UINT triangles=0;static std::vector<Piece> next;static bool sent=false;const remixapi_MaterialHandle skin[4]={paneSkin,glasses[b?b->film&3:0],clothSkin,clothSkin};
 // one part a frame, none beside a new room; what is the same as before stays (its handle is taken over at the change)
 for(long kb=0;kb<1536&&!taken;){Part p;{std::unique_lock<std::mutex> l(mp,std::try_to_lock);if(!l.owns_lock()||stream.empty())break;p=std::move(stream.front());stream.pop_front();}
  if(p.v.empty()){next.push_back({nullptr,p.kind,p.sign});continue;}const auto h=mesh(p.v,p.i,skin[p.kind]);triangles+=UINT(p.i.size()/3);kb+=p.kb;weigh(partKb,-p.kb);sent=true;if(h)next.push_back({h,p.kind,p.sign});}
 if(b){bool left;{std::lock_guard<std::mutex> l(mp);left=!stream.empty();}
  if(left){held=std::move(b);}else{Have& h=have[b->id+(b->fine?FINE:0)];bool lost=b->bad;auto old=[&](const Piece& n)->Piece*{for(Piece& q:h.piece)if(q.h&&q.sign==n.sign&&q.kind==n.kind)return &q;return nullptr;};for(const Piece& n:next)lost=lost||(!n.h&&!old(n));
   // asked for twice, and what it counted on has gone meanwhile: what stands there stays whole, it is asked for again
   if(lost){for(Piece& n:next)if(n.h)grave.push_back({tick,n.h});h.asked=~0ull;}else{for(Piece& n:next)if(!n.h){Piece* q=old(n);if(q){n.h=q->h;q->h=nullptr;}}next.erase(std::remove_if(next.begin(),next.end(),[](const Piece& n){return !n.h;}),next.end());for(Piece& q:h.piece)if(q.h)grave.push_back({tick,q.h});h.piece.swap(next);h.used.swap(b->used);}
   next.clear();built+=sent;sent=false;b.reset();busy=false;SetEvent(go);}}
 // where the eye was when the near rooms were last chosen; everything around is looked at again when it has moved on
 static float cell[3]={1e9f,0,0};static UINT cellNo=0;static DWORD cellAt=0;{const float dx=cam[0]-cell[0],dy=cam[1]-cell[1],dz=cam[2]-cell[2],need=GetTickCount()-cellAt<1200?15.f:7.f;if(dx*dx+dy*dy>need*need||fabsf(dz)>need){for(int k=0;k<3;k++)cell[k]=floorf(cam[k]*2+.5f)*.5f;cellNo++;cellAt=GetTickCount();}}
 // day and lamps in steps, so that a standing scene is not sent again
 const float hour=hourNow(),night_=floorf(night()*24+.5f)/24,day=T_day*(1-night_)+.012f,ceiling=.885f*T_lamp,small_=2.2f*T_lamp,tv=.9f*T_lamp;const int step=int(hour*4);static bool used[SLOTS];memset(used,0,sizeof used);static float away[SLOTS];static BYTE fine[SLOTS];static bool begun=false;if(!begun){begun=true;memset(fine,2,sizeof fine);}const bool far_from=(tick&7)==0;if(far_from)for(float& a:away)a=1e9f;UINT squares=0,hidden=0;const float sp=.30f*T_spill*night_;const Light spill=weights(sp,0,sp,sp),cloth=weights(1.8f*T_day*(1-night_)+.012f,ceiling,small_,tv);      // curtains hang in the daylight, the room behind them does not
 static const float WARM[3]={1.01f,.985f,.93f};
 const int x0=std::max(0,int(floorf((cam[0]-reach-Rooms::X0)/64))),x1=std::min(int(Rooms::nx)-1,int(floorf((cam[0]+reach-Rooms::X0)/64))),y0=std::max(0,int(floorf((cam[1]-reach-Rooms::Y0)/64))),y1=std::min(int(Rooms::ny)-1,int(floorf((cam[1]+reach-Rooms::Y0)/64)));
 struct Want{float d;int id;uint64_t key;bool fine;};static std::vector<Want> want;want.clear();
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){const int id=y*Rooms::nx+x;if(Rooms::start_[id]==Rooms::start_[id+1])continue;const float cx=Rooms::X0+(x+.5f)*64,cy=Rooms::Y0+(y+.5f)*64,dx=std::max(0.f,fabsf(cx-cam[0])-32),dy=std::max(0.f,fabsf(cy-cam[1])-32),d=sqrtf(dx*dx+dy*dy);if(d>reach)continue;Have& h=have[id];h.seen=tick;h.level=d<(h.level<2?66.f:54.f)?1:2;const uint64_t key=uint64_t(step*4+h.level)|uint64_t(film)<<10|(d<NEAR_+16?uint64_t(cellNo)<<32:0);if(h.asked!=key)want.push_back({d,id,key,false});
  const float at[3]={cx,cy,0};if(h.piece.empty())continue;squares++;if(ahead(cam,dir,cx,cy,d))h.faced=tick;const bool look=h.faced&&tick-h.faced<120;hidden+=!look;auto mark=[&](const Have& h){if(!look)return;for(const Used& u:h.used){used[u.slot]=true;if(far_from){const float x=u.p[0]-cam[0],y=u.p[1]-cam[1],z=u.p[2]-cam[2];away[u.slot]=std::min(away[u.slot],x*x+y*y+z*z);}}};mark(h);for(const Piece& q:h.piece)if(!q.kind)show(q.h,at,LEVEL,MODIFIER_WINDOW|MODIFIER_LIGHT|MODIFIER_SCALE,spill,nullptr);else if(q.kind>1)show(q.h,at,LEVEL,MODIFIER_LIGHT|MODIFIER_SCALE,cloth,WARM,q.kind==3);else if(T_glass>.5f)show(q.h,at,LEVEL,0,Light{1,0},nullptr);
  if(curtains&&d<FINE_+15){Have& e=have[id+FINE];e.seen=tick;const uint64_t key=uint64_t(cellNo)<<32|step;if(e.asked!=key)want.push_back({d,id,key,true});
   if(!e.piece.empty()){mark(e);for(const Piece& q:e.piece)if(!q.kind)show(q.h,at,LEVEL,MODIFIER_WINDOW,Light{1,0},nullptr,false,T_one<.5f);else if(q.kind>1)show(q.h,at,LEVEL,MODIFIER_LIGHT|MODIFIER_SCALE,cloth,WARM,q.kind==3);}}}
 if(!want.empty()){std::unique_lock<std::mutex> l(m,std::try_to_lock);if(l.owns_lock()&&jobs.size()<3){std::sort(want.begin(),want.end(),[](const Want& a,const Want& b){return a.d!=b.d?a.d<b.d:a.fine<b.fine;});for(size_t i=0;i<want.size()&&jobs.size()<3;i++){Have& h=have[want[i].id+(want[i].fine?FINE:0)];h.asked=want[i].key;Job j={want[i].id,step,h.level,want[i].fine,film};memcpy(j.eye,cell,12);for(const Piece& q:h.piece)j.sign.push_back(q.sign);jobs.push_back(std::move(j));}SetEvent(go);}}
 // fineness of each place by whoever is nearest to one of its rooms, with some slack so that it does not go back and forth
 if(far_from)for(int n=0;n<SLOTS;n++)if(used[n]){const float d=away[n];BYTE& f=fine[n];f=d<(f==0?16.f*16:13.f*13)?0:d<(f<=1?38.f*38:33.f*33)?1:2;}
 UINT standing=0,pieces=0,awake=0;const Light sky=weights(.30f*(1-night_)+.004f,.9f*night_,0,0);static const float LAMPS[3]={1.12f,.80f,.46f};bool wake=false;
 for(size_t n=0;n<now.size();n++)if(used[n]&&now[n]){const Spot& e=*now[n];float hue[3]={1,1,1};if(e.lamp>=10)memcpy(hue,HUE[e.lamp-10],12);standing++;
  const Light li=weights(day,e.lamp>=10?ceiling:e.lamp==8?.6f*ceiling:e.lamp==7?.045f*T_lamp:e.lamp==6?.020f*T_lamp*(1-night_):0,e.lamp==4?small_*std::max(.5f,e.burn):0,e.lamp==5?tv*std::max(.5f,e.burn):0);
  // a mesh of another fineness stands in until the right one is read
  for(const Draw& d:e.part){Model* p=nullptr;for(int l=fine[n],k=0;k<3&&!p;l=(l+1)%3,k++){if(d.model[l]>=int(mod.size()))continue;Model& q=*mod[d.model[l]];if(!k){q.seen=tick;if(q.state==3){q.state=0;wake=true;}}if(q.state==2)p=&q;}if(!p)continue;Model& o=*p;pieces++;o.seen=tick;show(o.mesh,d.at,d.m,MODIFIER_LIGHT|MODIFIER_SCALE,d.street?sky:li,d.street?LAMPS:hue);}}
 if(wake)SetEvent(go);
 // every place somebody still has a window to stays; meshes nobody has looked at for a minute or two are given back
 if((tick&63)==0){for(auto& h:have)for(const Used& u:h.second.used)stampOf[u.slot]=tick;
  // the coarsest pieces of the rooms behind the eye stay in memory, so that a turn of the head never opens on nothing
  for(auto& h:have)for(const Used& u:h.second.used)if(size_t(u.slot)<now.size()&&now[u.slot])for(const Draw& d:now[u.slot]->part)if(d.model[2]<int(mod.size()))mod[d.model[2]]->seen=tick;
  for(Model* o:mod)if(o->state==2&&tick-o->seen>5000){grave.push_back({tick,o->mesh});o->mesh=nullptr;o->state=3;}}
 if((tick&63)==0)for(auto i=have.begin();i!=have.end();)if(tick-i->second.seen>900){for(auto& q:i->second.piece)if(q.h)grave.push_back({tick,q.h});i=have.erase(i);}else ++i;
 const double t=Frost::nowMs()-t0;spent+=t;most=std::max(most,t);frames++;static DWORD at=0;if(GetTickCount()-at>5000){at=GetTickCount();float mb=0;for(Model* o:mod)if(o->state==2){mb+=o->mb;awake++;}Log("rooms rtx: %u squares (%u behind the eye), %u rooms standing in %u pieces, %u meshes of rooms with %.0f MB of %u, %u squares built (%u triangles), %u waiting, at most %ld KB on the way, %.3f ms a frame, most %.2f, hour %.2f",squares,hidden,standing,pieces,awake,mb,unsigned(mod.size()),built,triangles,unsigned(want.size()),long(mostKb),spent/std::max(1u,frames),most,hour);mostKb=0;spent=most=0;frames=built=triangles=0;}
}
}}
