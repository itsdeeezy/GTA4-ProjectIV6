// Christmas decorations of the whole city: garlands, lights, wreaths, lamp-post pieces, lit windows, street arches.
// decor2.bin holds the models (three levels) and every placement, measured offline on the game's own render models
// (tools/winter/city). FusionFix: hardware instancing from static buffers. RTX: one merged static mesh per 48 m cell and
// level near the camera, per 96 m block beyond, built on a worker thread. Nothing is transformed on the render thread in either path.
#include "Rooms.h"
#include <emmintrin.h>
namespace Knock {static bool stirring();}                // is a piece that was knocked over still on its way?
namespace Decor {
struct Vert{float p[3];signed char n[4];BYTE l[4];DWORD c;float u,v;};static_assert(sizeof(Vert)==32,"");
struct Part{UINT v,nv,i,ni;};
struct Kind{char name[16];Part part[3][2];float reach;};
struct Spot{float x,y,z,yaw,pitch,sx,s;BYTE kind_,pal,flags,seed;int k()const{return kind_|(flags&192)<<2;}};static_assert(sizeof(Spot)==32,"");static const int KINDS=1024;   // flags 1 far, 2 lamp post, 4 window, 8 light source, 16 window frost and sill snow, 32 keeps its own colours (tools only), 64 and 128 the kind from 256 on
struct CellRow{int x,y;UINT first,count;float lo,hi;};
struct Inst{float a[4],b[4],c[4],d[4];};
static std::vector<Kind> kinds;static std::vector<CellRow> cells;
// The game has 4 GB for everything, so models and placements stay in the file: a cell is read when it is packed or built.
static UINT vertN=0,faceN=0,spotN=0;static long vertAt=0,faceAt=0,spotAt=0;
struct Shelf{
 FILE* fp=nullptr;int at=-1;std::vector<Spot> row;
 const std::vector<Spot>& cell(int id){
  if(at==id)return row;const CellRow& c=cells[id];row.resize(c.count);if(!fp)fp=open("decor2.bin");
  if(!fp||fseek(fp,spotAt+long(c.first*sizeof(Spot)),SEEK_SET)||fread(row.data(),sizeof(Spot),c.count,fp)!=c.count)row.clear();
  for(auto& s:row)if(s.k()>=kinds.size()){row.clear();break;}
  at=id;return row;
 }
};
// Only standalone trim receives wear and finish changes. Do not reinterpret the
// high palette bits of windows or move an anchor shared with physics.
static bool strings[KINDS]={},finish[KINDS]={},botanical[KINDS]={},lies[KINDS]={};
// Lanterns, parcels, sledges and pots: somebody puts them down on the snow, they are not snowed in. Pressed in by a tenth.
static float raised(const Spot& s){return lies[s.k()]?std::max(0.f,std::min(.45f,Snow::depth(s.x,s.y,s.z,Snow::amount))*.9f-.01f):0.f;}
static float overcast=1;  // set after Storm::begin
// A circuit belongs to the owner, never to a single metre of cord.
// Entries without a building use a stable street segment.
static bool dayCircuit(const Spot& s,UINT id){
 UINT k=id<Standing::spots.size()?Standing::spots[id]:0;
 if(!k)k=UINT(int(floorf(s.x/16)))*73856093u^UINT(int(floorf(s.y/16)))*19349663u;
 k^=k>>16;k*=0x7feb352du;k^=k>>15;k*=0x846ca68bu;k^=k>>16;
 return k%5<3;
}
static Shelf shelf;                       // the render thread's; the worker has its own
static bool ready=false,frostOn=true,roomsOn=true;static std::atomic<bool> deco{true},showFigures{true};static IDirect3DTexture9 *sheet=nullptr,*ice=nullptr,*inside[3]={};static IDirect3DTexture9 *relief=nullptr,*sheet3=nullptr,*relief3=nullptr;      // rooms, things in them, their own light (RTX: one sheet of finished windows)
static int paneK=-1,roomK=-1;
// Weather and Christmas have their own switches: BuildingFrost and Christmas in VIWinter.ini
static bool figures[KINDS]={},mine[KINDS]={};                 // kinds that Figures.h draws
static bool off(const Spot& s){return mine[s.k()]||(figures[s.k()]&&!showFigures)||(s.flags&16?!frostOn:!deco);}
static bool icy(int k){return kinds[k].name[0]=='f'&&kinds[k].name[1]=='r';}
static const float CELL=48.f;
// lamp colours, a set per district (tools/winter/city/character.py): many colours, warm white, red-white-green, ice blue, red and gold, old big bulbs,
// candy red and white, blue-white-red
static const float PAL[8][8][3]={
 {{1,.09,.05},{.10,.86,.20},{1,.52,.10},{.13,.33,1},{1,.78,.48},{.93,.15,.60},{.78,.89,1},{1,.66,.30}},
 {{1,.70,.34},{1,.74,.40},{1,.66,.30},{1,.72,.36},{1,.78,.46},{1,.68,.32},{1,.80,.50},{1,.66,.30}},
 {{1,.09,.05},{.10,.86,.20},{1,.80,.52},{1,.09,.05},{1,.80,.52},{.10,.86,.20},{1,.86,.66},{1,.66,.30}},
 {{.74,.87,1},{.30,.52,1},{.80,.90,1},{.74,.87,1},{.92,.96,1},{.22,.44,1},{.78,.89,1},{.92,.96,1}},
 {{1,.07,.03},{1,.60,.14},{1,.07,.03},{1,.66,.18},{1,.07,.03},{1,.54,.10},{1,.70,.26},{1,.60,.14}},
 {{1,.22,.05},{.12,.62,.16},{1,.44,.07},{.16,.26,.84},{1,.60,.16},{1,.12,.06},{1,.74,.42},{1,.50,.12}},
 {{1,.06,.05},{.96,.94,.90},{1,.06,.05},{.96,.94,.90},{1,.06,.05},{.96,.94,.90},{.92,.95,1},{1,.62,.40}},
 {{.12,.28,1},{.90,.94,1},{1,.08,.06},{.12,.28,1},{.90,.94,1},{1,.08,.06},{.88,.94,1},{.90,.94,1}}};
static bool wantRooms=false;static int roomTries=0;
static DWORD retryAt=0;
static int retries=0;
static void pictures(IDirect3DDevice9* d,bool retry=false){
 if(!ready)return;
 if(!retry)retries=0;
 if(!sheet)sheet=readDDS(d,"decor2.dds");
 if(!relief&&!g_rx)relief=readDDS(d,"decor2n.dds");
 if(!ice)ice=readDDS(d,"frost.dds");
 // The extended atlas is optional. A lost device must not count as a permanent absence.
 static bool hasExtra=false;
 if(!hasExtra&&!retry){if(FILE* q=open("decor3.dds")){fclose(q);hasExtra=true;}}
 if(hasExtra){
  if(!sheet3)sheet3=readDDS(d,"decor3.dds");
  if(!g_rx&&!relief3)relief3=readDDS(d,"decor3n.dds");
 }
 if(wantRooms&&!roomsOn&&roomTries<6){      // all of them or none: without the pictures the game keeps its own windows
  roomTries++;static const char* n[3]={"rooms.dds","things.dds","glow.dds"};bool all=true;for(int i=0;i<(g_rx?1:3);i++){if(!inside[i])inside[i]=readDDS(d,g_rx?"rooms_rx.dds":n[i]);all=all&&inside[i];}
  roomsOn=all;
 }
 const bool missing=!sheet||!ice||(!g_rx&&!relief)||(hasExtra&&(!sheet3||(!g_rx&&!relief3)));
 if(missing&&retries<3){++retries;retryAt=GetTickCount()+2000;}else retries=0;
}
static void retryPictures(IDirect3DDevice9* d){
 if(retries&&LONG(GetTickCount()-retryAt)>=0)pictures(d,true);
}
static UINT counts[3]={};
static void files(){
 static bool tried=false;if(tried)return;tried=true;
 FILE* fp=open("decor2.bin");if(!fp){Log("decor: no decor2.bin");return;}
 UINT h[6]={};bool ok=fread(h,4,6,fp)==6&&h[0]==0x32445649&&h[1]<=UINT(KINDS)&&h[2]<4000000&&h[3]<8000000&&h[4]<1000000&&h[5]<20000;
 if(ok){kinds.resize(h[1]);cells.resize(h[5]);vertN=h[2];faceN=h[3];spotN=h[4];vertAt=long(24+h[1]*sizeof(Kind));faceAt=vertAt+long(h[2]*sizeof(Vert));spotAt=faceAt+long(h[3]*2);
  ok=fread(kinds.data(),sizeof(Kind),h[1],fp)==h[1]&&!fseek(fp,spotAt+long(h[4]*sizeof(Spot)),SEEK_SET)&&fread(cells.data(),sizeof(CellRow),h[5],fp)==h[5];
  for(auto& k:kinds)for(auto& l:k.part)for(auto& t:l)ok=ok&&t.v<=vertN&&t.nv<=vertN-t.v&&t.i<=faceN&&t.ni<=faceN-t.i;for(auto& c:cells)ok=ok&&c.first<=spotN&&c.count<=spotN-c.first;}
 fclose(fp);ready=ok;counts[0]=h[1];counts[1]=h[4];counts[2]=h[5];
 if(FILE* ini=open("VIWinter.ini")){char line[128];while(fgets(line,128,ini)){if(!_strnicmp(line,"BuildingFrost=",14))frostOn=atoi(line+14)!=0;if(!_strnicmp(line,"WindowRooms=",12))roomsOn=atoi(line+12)!=0;}fclose(ini);}
 for(size_t k=0;k<kinds.size();k++){const char* name=kinds[k].name;figures[k]=!strcmp(name,"psan")||!strcmp(name,"slei")||!strcmp(name,"rdee")||!strncmp(name,"snm",3);
  for(auto prefix:{"pot","spi","wre","gar","bow","w_","wbo","swa","ska"})
   if(!strncmp(name,prefix,strlen(prefix)))botanical[k]=true;
  for(auto prefix:{"pot","can","dee","gar","wre","bow","cord","ice1","c9s"})
   if(!strncmp(name,prefix,strlen(prefix)))finish[k]=true;
  for(const char* prefix:{"lant","gift","sled","pot"})if(!strncmp(name,prefix,strlen(prefix)))lies[k]=true;
  for(const char* prefix:{"tw","cord","c9s"})if(!strncmp(name,prefix,strlen(prefix)))strings[k]=true;if(!strcmp(kinds[k].name,"win"))paneK=int(k);if(!strcmp(kinds[k].name,"room"))roomK=int(k);}
 wantRooms=roomsOn&&roomK>=0;roomsOn=false;
}
static void load(IDirect3DDevice9* d){
 static bool tried=false;if(tried)return;tried=true;files();if(!counts[0])return;
 pictures(d);
 Log("decor: %u models, %u placements, %u cells, sheet %p, ready %d, window frost %d, rooms behind windows %d",counts[0],counts[1],counts[2],sheet,ready,frostOn,roomsOn);
}
static void basis(const Spot& s,P& x,P& y,P& z){
 const float c=cosf(s.yaw),n=sinf(s.yaw),tilt=s.pitch>=15?0:s.pitch,cp=cosf(tilt),sp=sinf(tilt);      // a room keeps its numbers in pitch
 x=P{c*cp,n*cp,sp}*(s.sx*s.s);y=P{-n,c,0}*s.s;z=P{-c*sp,-n*sp,cp}*s.s;
}
// The old loader leaves these to us.
static bool replaces(const char* s){
 if(!ready)return false;static const char* old[]={"wrap","wreath","flake","star","porch","swag","strand","garland","lantern","nutcracker","ornament","frostAK","orangeAK","chimeAK","pineAK"};
 for(auto o:old)if(!strncmp(s,o,strlen(o)))return true;return false;
}
// posts that were knocked over: hide what hung on them
static std::vector<P> fallen;static UINT fallenKey=0;
static bool hidden(const Spot& s){if(!(s.flags&2))return false;for(auto& p:fallen){float x=s.x-p.x,y=s.y-p.y;if(x*x+y*y<1.7f&&s.z>p.z-.5f&&s.z<p.z+8)return true;}return false;}
static void posts(){
 fallen.clear();UINT key=0;
 for(int i=0;i<Frost::n;i++)if(f.list[i].k==23){fallen.push_back(f.list[i].a);key=key*31+UINT(f.list[i].w)+1;}
 fallenKey=key;
}
// What the state of a cell depends on: knocked-over posts, and which of its buildings the game has loaded.
struct Block{int x,y;std::vector<int> in;float lo=1e9f,hi=-1e9f;};static std::vector<Block> blocks;static const int BLOCK=1<<20;
static bool airy(UINT spot){return spot<Standing::spots.size()&&!Standing::there[Standing::spots[spot]];}
static std::vector<std::pair<DWORD,UINT>> stateAt;static std::vector<WORD> touched;      // touched: rows of the list below with something in them
static UINT stateKey(int id){
 // Visibility is baked into both the instance packs and the Remix worker meshes.
 const UINT visibility=(deco?0x4db39e61u:0u)^(showFigures?0xad372541u:0u)^(g_rx&&::RealWindows::RoomsRx::glassUp()?0x5bd1e995u:0u);
 static std::vector<std::vector<unsigned short>> need;if(need.empty()){need.resize(cells.size());stateAt.resize(cells.size());}
 auto& l=stateAt[id];if(l.first&&Standing::now-l.first<500)return l.second^fallenKey*31^visibility;
 auto& n=need[id];const CellRow& c=cells[id];
 if(n.empty()&&!Standing::spots.empty()){for(UINT j=0;j<c.count&&c.first+j<Standing::spots.size();j++)n.push_back(Standing::spots[c.first+j]);std::sort(n.begin(),n.end());n.erase(std::unique(n.begin(),n.end()),n.end());}
 UINT k=2166136261u;for(auto o:n)k=(k^(Standing::ok(o)?1u:0u))*16777619u;l={(Standing::now-(id*37&127))|1,k};return k^fallenKey*31^visibility;
}
static float cellDist(const CellRow& c){
 float x=std::max(0.f,fabsf((c.x+.5f)*CELL-f.cam.x)-CELL*.5f),y=std::max(0.f,fabsf((c.y+.5f)*CELL-f.cam.y)-CELL*.5f),z=std::max(0.f,std::max(c.lo-f.cam.z,f.cam.z-c.hi));
 return sqrtf(x*x+y*y+z*z);
}
static bool cellSeen(const CellRow& c){
 P v=P{(c.x+.5f)*CELL,(c.y+.5f)*CELL,.5f*(c.lo+c.hi)}-f.cam;const float r=.5f*sqrtf(2*CELL*CELL+(c.hi-c.lo)*(c.hi-c.lo))+2;
 const float front=v.dot(f.dir);return front>-r&&fabsf(v.dot(right))<r*1.8f+1.5f*std::max(front,0.f)&&fabsf(v.dot(up))<r*1.5f+1.05f*std::max(front,0.f);
}
static double spent=0;static int frames=0,drawnInst=0,drawnCells=0,draws=0,builds=0,sent=0;
// QA runs only: what the graphics card spends on the decorations (all passes of raster). The answers are read a few frames later, never waited for.
struct CardClock{IDirect3DQuery9 *a=nullptr,*b=nullptr,*f=nullptr,*j=nullptr;int state=0;};
static CardClock cards[8];static int cardTurn=0,cardN=0;static double cardMs=0;
struct Timed{
 CardClock* c=nullptr;
 explicit Timed(IDirect3DDevice9* d){
  static int qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(!qa||g_rx||T_mute>.5f)return;
  static UINT ask=0;if(T_dfast<.5f||(ask++&15)==8)for(auto& k:cards)if(k.state==1){UINT64 x=0,y=0,hz=0;BOOL bad=TRUE;if(k.j->GetData(&bad,sizeof bad,0)==S_OK&&k.f->GetData(&hz,8,0)==S_OK&&k.a->GetData(&x,8,0)==S_OK&&k.b->GetData(&y,8,0)==S_OK){if(!bad&&hz&&y>=x){cardMs+=1000.*double(y-x)/double(hz);cardN++;}k.state=0;}}
  static UINT rest=0;if(T_dfast>.5f&&(rest++&15))return;
  CardClock& k=cards[cardTurn++&7];if(k.state)return;
  if(!k.a&&(FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMP,&k.a))||FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMP,&k.b))||FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ,&k.f))||FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT,&k.j)))){qa=0;return;}
  k.j->Issue(D3DISSUE_BEGIN);k.a->Issue(D3DISSUE_END);c=&k;
 }
 ~Timed(){if(!c)return;c->b->Issue(D3DISSUE_END);c->f->Issue(D3DISSUE_END);c->j->Issue(D3DISSUE_END);c->state=1;}
};
static void report(){if(cardN)Log("decor: card %.3f ms a frame (%d frames)",cardMs/cardN,cardN);cardMs=0;cardN=0;if(!frames)return;Log("decor: %.3f ms a frame, %d cells, %d pieces, %d draws (%d sent anew), %d cell builds",spent/frames,drawnCells/frames,drawnInst/frames,draws/frames,sent/frames,builds);spent=0;frames=drawnInst=drawnCells=draws=builds=sent=0;}
// ---------------------------------------------------------------- FusionFix
static IDirect3DVertexBuffer9 *vb=nullptr,*ivb=nullptr;static IDirect3DIndexBuffer9* ib=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;
static IDirect3DVertexShader9 *vsh=nullptr,*vsr=nullptr;static IDirect3DPixelShader9 *psr=nullptr,*psh=nullptr,*psg=nullptr,*psw=nullptr,*psi=nullptr;static UINT room=0,cursor=0;
static int noRoom=0;static float nearSq[KINDS];      // where the full model ends: small pieces earlier than big ones
static void lost(){for(auto& k:cards){for(auto q:{&k.a,&k.b,&k.f,&k.j})if(*q){(*q)->Release();*q=nullptr;}k.state=0;}for(auto b:{&vb,&ivb})if(*b){(*b)->Release();*b=nullptr;}if(ib){ib->Release();ib=nullptr;}room=cursor=noRoom=0;}
static bool models(IDirect3DDevice9* d){          // straight from the file into video memory; read again after a device reset
 if(noRoom>3)return false;if(vb){vb->Release();vb=nullptr;}if(ib){ib->Release();ib=nullptr;}
 const UINT vs_=vertN*32,is_=faceN*2;void* to=nullptr;FILE* fp=open("decor2.bin");
 bool ok=fp&&SUCCEEDED(Raw::of(d)->CreateVertexBuffer(vs_,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb,nullptr))&&SUCCEEDED(Raw::of(d)->CreateIndexBuffer(is_,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr));
 if(ok&&SUCCEEDED(vb->Lock(0,vs_,&to,0))){
  // signed normals travel as unsigned bytes: every card reads those
  Vert part[512];Vert* o=(Vert*)to;fseek(fp,vertAt,SEEK_SET);
  for(UINT i=0;i<vertN&&ok;){const UINT n=std::min(512u,vertN-i);ok=fread(part,32,n,fp)==n;for(UINT j=0;j<n;j++)for(int k=0;k<3;k++)part[j].n[k]=(signed char)(BYTE)(int(part[j].n[k])+128);memcpy(o+i,part,n*32);i+=n;}
  vb->Unlock();if(ok&&SUCCEEDED(ib->Lock(0,is_,&to,0))){BYTE b[8192];for(UINT i=0;i<is_&&ok;){const UINT n=std::min(8192u,is_-i);ok=fread(b,1,n,fp)==n;memcpy((BYTE*)to+i,b,n);i+=n;}ib->Unlock();}else ok=false;
 }else ok=false;
 if(fp)fclose(fp);Log("decor: models in video memory %d (%u KB)",ok,(vs_+is_)/1024);if(!ok){noRoom++;if(ib){ib->Release();ib=nullptr;}}return ok;
}
static bool program(IDirect3DDevice9* d){
 static int tried=0;if(vsh&&psh&&psg&&psw&&psi&&decl)return (vb&&ib)||models(d);if(tried==life)return false;tried=life;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* v=R"(
 row_major float4x4 VP:register(c0);float4 eye:register(c4);float4 side:register(c5);float4 upv:register(c6);float4 mode:register(c7);float4 pal[64]:register(c10);
 struct In{float3 p:POSITION;float4 n:NORMAL;float4 l:COLOR1;float4 c:COLOR0;float2 uv:TEXCOORD0;float4 a:TEXCOORD1;float4 b:TEXCOORD2;float4 z:TEXCOORD3;float4 q:TEXCOORD4;};
 struct Out{float4 p:POSITION;float4 c:COLOR0;float4 e:COLOR1;float2 uv:TEXCOORD0;float4 w:TEXCOORD1;float4 n:TEXCOORD2;float3 r:TEXCOORD3;float2 fade:TEXCOORD4;};
 Out main(In i){
  Out o;o.r=float3(dot(i.a.xyz,i.p)+(i.a.w-eye.x),dot(i.b.xyz,i.p)+(i.b.w-eye.y),dot(i.z.xyz,i.p)+(i.z.w-eye.z));      // from the eye: exact enough for slopes
  i.n.xyz=(i.n.xyz*255-128)/127;float3 w=float3(dot(i.a,float4(i.p,1)),dot(i.b,float4(i.p,1)),dot(i.z,float4(i.p,1)));
  float kind=floor(i.l.w*255+.5),bulb=floor(i.l.y*255+.5);
  float trim=i.q.w<0,pattern=floor(abs(i.q.y)*255+.5);      // below 0: knocked over, its lead pulled out
  float shift=trim*(pattern-6*floor(pattern/6));
  float index=bulb<6?bulb+shift-6*step(6,bulb+shift):min(bulb,7);
  float hue=floor(i.q.x);float3 lamp=pal[hue*8+index].rgb;
  // Sets on posts keep their original order. A broken run has a cold half,
  // including the halos and the baked spill, even at the far level.
  float failed=trim*step(pattern,hue==5?28:9)*step(0,i.p.x);
  float3 dye=.91+.09*frac((pattern+.5)*float3(.618034,.414214,.732051));
  float snow=(mode.x<.5&&kind<.5&&i.n.w>.49);
  w.z-=snow*(1-mode.z)*.023*i.q.z;
  float d=length(w-eye.xyz);float seed=frac(bulb*.37+i.q.y*7.13+i.p.x*3.7+i.p.z*2.3);
  // A few lamps breathe slowly. The rest burn steadily.
  float burn=1-.55*step(.86,seed)*(.5+.5*sin(mode.y*(1.1+seed)+seed*40));
  if(mode.x>.5&&kind>2.5){o.n=float4(0,0,0,3);}
  else if(mode.x>.5){
   float r=i.n.w*5.1*i.q.z;r=max(max(r,lerp(r,.105,saturate((d-9)*.04))),.0019*d);      // small and crisp at hand, a glow in the air down the street
   float3 to=normalize(eye.xyz-w);
   w+=(side.xyz*i.uv.x+upv.xyz*i.uv.y)*r+to*min(.12,d*.05);o.n=float4(0,0,0,0);
  }else{float3 n=float3(dot(i.a.xyz,i.n.xyz),dot(i.b.xyz,i.n.xyz),dot(i.z.xyz,i.n.xyz));o.n=float4(normalize(n+float3(0,0,1e-4)),kind);}
  o.p=mul(float4(w,1),VP);o.w=float4(w,d);o.uv=i.uv;o.c=float4(i.c.rgb,i.l.z);o.e=float4(lamp*burn,i.l.x);
  if(snow>.5&&mode.z<.035)o.p=float4(0,0,-1,1);
  if(kind<.5&&snow<.5)o.c.rgb*=lerp(1,dye,trim);
  o.fade=float2(abs(i.q.w)-4*step(4,abs(i.q.w))-1,2*(i.q.x-hue));      // y: hangs under a roof or an awning
  float circuit=lerp(step(abs(i.q.w),3)*mode.w,1,saturate(eye.w*12));
  if(kind==1){o.c.g*=(1-failed)*circuit;o.c.r=hue==1;}
  o.e.a*=(1-failed)*circuit;
  if(mode.x>.5&&i.n.w*5.1*i.q.z>.24)o.e.a*=saturate((d-10)*.06);      // the haze of light round a whole piece: only from a distance, near by it would be cut by what stands in it
  if(kind>2.5)o.e=float4(frac(i.q.y*3.77),frac(i.q.y*9.31),step(6.5,i.q.x),1);
  if(kind>4.5){       // frost keeps its true size on every pane: corners of the glass plus metres inward
   float3 X=float3(i.a.x,i.b.x,i.z.x),Z=float3(i.a.z,i.b.z,i.z.z);float2 half_=float2(length(X),length(Z));
   float r1=frac(i.q.y*17.31),r2=frac(i.q.y*41.7),r3=frac(i.q.y*7.13);        // every pane its own frost: how far, how thick, which way
   float2 m=i.p.xz*half_+i.uv*(.65+.6*r1)*min(1,min(half_.x,half_.y)/.34);w=float3(i.a.w,i.b.w,i.z.w)+X/half_.x*m.x+Z/half_.y*m.y;d=length(w-eye.xyz);
   float ca=cos(r3*6.283),sa=sin(r3*6.283);float2 u=m/.6*(.88+.25*r2);o.uv=float2((u.x*ca-u.y*sa)*(r1>.5?1:-1),u.x*sa+u.y*ca)+float2(r1,r2)*5;
   o.p=mul(float4(w,1),VP);o.w=float4(w,d);o.n=float4(m*4+float2(r1,r3)*31,frac(i.q.y*91.3),0);o.c=float4(saturate(i.c.r*(.72+.5*r2)),i.c.g,0,saturate((50-d)*.07));
  }
  if(i.q.y<0){o.e=0;o.n.w=0;if(mode.x>.5)o.p=float4(0,0,-1,1);} // disconnected lead
  return o;})";
 static const std::string solid=std::string(Lamps::read)+Sun::read+PropLight::read+R"(
 sampler2D sheet:register(s0);sampler2D relief:register(s4);sampler2D sheet3:register(s5);sampler2D relief3:register(s6);
 float4 eye:register(c0);float4 style:register(c1);float4 lay:register(c2);float4 lampGain:register(c5);
 float4 main(float4 c:COLOR0,float4 e:COLOR1,float2 uv:TEXCOORD0,float4 w:TEXCOORD1,float4 n:TEXCOORD2,float3 from:TEXCOORD3,float2 fade_:TEXCOORD4,float2 pixel:VPOS):COLOR0{
  float fade=fade_.x;
  // The two LODs own complementary samples for the last metre.
  float rank=frac(52.982*frac(dot(floor(pixel),float2(.06711056,.00583715))));
  clip(fade<0?(-fade-rank):rank-fade);
  // pieces of the third round have their pictures in a sheet of their own, u from 1 to 2 (decor3.dds; decor3n.dds: a and g the relief, r metal, b 0 dull, half varnish, 1 needles)
  float2 ux=ddx(uv),uy=ddy(uv);bool third=uv.x>=1&&n.w<.5&&lay.z>.5;float4 t,stuff=0;
  [branch]if(third){uv.x-=1;t=tex2Dgrad(sheet3,uv,ux,uy);stuff=tex2Dgrad(relief3,uv,ux,uy);}else t=tex2Dgrad(sheet,uv,ux,uy);
  float3 dx=ddx(from),dy=ddy(from),v=normalize(from);
  // a picture of a shoot seen from its edge would be a comb: it thins out
  float flat_=abs(dot(normalize(cross(dx,dy)),v)),cut=.4+((third?stuff.b>.75:uv.y>.625&&uv.y<.875)?saturate(.22-flat_)*3:0);clip(t.a-cut);
  float night=eye.w,d=w.w;float3 m=normalize(n.xyz);if(dot(m,v)>.2)m=-m;
  float2 at=(pixel+.5)*style.zw;
  float3 face=m;
  [branch]if(lay.y>.5&&n.w<.5&&d<25){
   float2 b=(third?stuff:tex2Dlod(relief,float4(uv,0,0))).ag*2-1;
   b*=saturate(1.25-d*.05);float3 A=cross(dy,m),B=cross(m,dx),T=A*ux.x+B*uy.x,U=A*ux.y+B*uy.y;
   float q=rsqrt(max(max(dot(T,T),dot(U,U)),1e-24));q*=dot(dx,A)<0?-1:1;m=normalize(T*q*b.x-U*q*b.y+m*max(.25,sqrt(saturate(1-dot(b,b)))));
  }
  float2 a=uv*2048;
  float needle=step(1280,a.y)*(1-step(1792,a.y));
  float cloth=(a.x>=1536&&a.x<1792&&a.y<256)||(a.y>=1792&&a.x<768);
  float metal=(a.x>=1792&&a.y<256)||(a.x>=1536&&a.x<1792&&a.y>=256&&a.y<512);
  float varnish=(a.x>=1408&&a.x<1536&&a.y>=512&&a.y<896)||(a.x>=1920&&a.y>=512&&a.y<896);
  [flatten]if(third){needle=saturate(stuff.b*4-3);cloth=0;metal=stuff.r;varnish=saturate(1-abs(stuff.b-.5)*4);}
  // Beyond 12 m a garland, a wreath and a wound post are pictures of themselves: those are needles too, their upper side is the upper edge of the picture
  float4 far=third?0:float4(step(512,a.x)*step(a.x,1536)*step(a.y,320),step(1152,a.x)*step(896,a.y)*step(a.y,1216),step(a.x,768)*step(512,a.y)*step(a.y,1280),step(a.x,512)*step(a.y,512));
  float flatPic=max(max(far.x,far.y),max(far.z,far.w));needle=max(needle,flatPic);
  float within=dot(far,float4(a.y/320,(a.y-896)/320,(a.y-512)/768,a.y/512));
  float rise=(ux.x*ddy(w.z)-uy.x*ddx(w.z))/((ux.x*uy.y-uy.x*ux.y)<0?-1:1);within=rise<0?1-within:within;
  Incident L=arrive(w.xyz,m,face,at,style.y,lampGain.y,needle*.24);
  float3 near_=style.y*lay.w>0?around(at,d)*lay.w:0;L.diffuse=max(L.diffuse,near_*(.86+.14*m.z));L.local=max(L.local,near_*.6);
  float edge=saturate(dot(m,-v)),rim=1-edge;
  float3 o;
  [branch]if(n.w>.5){
   // Coloured glass with a glowing wire in it: uv.x runs from the neck to the tip. The wire shows where the glass faces the eye; to the rim the way through
   // the glass is longer and its colour deeper; outside lies a small sharp reflection of the sky.
   float h=saturate((uv.x*2048-776)/48),near=saturate(1.6-d*.10);float3 hue=e.rgb,deep=hue*hue;
   float tip=smoothstep(.62,.95,h),wire=max(exp2(-30*(h-.40)*(h-.40))*pow(edge,9),tip*pow(edge,6)*.85),body=max(exp2(-7*(h-.42)*(h-.42)),tip);
   float3 glass=lerp(deep*.50,hue*.86,edge*edge*body)+(hue*.45+float3(.62,.50,.34))*wire*1.15;
   float3 ref=reflect(v,m);
   float3 shell=(hue*.42+.08)*L.diffuse+.14*saturate(ref.z)*L.sky+L.direct*pow(saturate(dot(ref,keyDir.xyz)),48);
   // switched off, a warm white lamp is clear glass: grey, thin in the middle, bright at the rim, the wire a dark thread
   float clear_=c.r*(1-night);shell=lerp(shell,(.10+.20*rim)*L.diffuse+L.sky*(.12+.62*pow(rim,2.5))*saturate(ref.z*.5+.6)+L.direct*pow(saturate(dot(ref,keyDir.xyz)),48)-.05*exp2(-60*(h-.40)*(h-.40))*edge,clear_);
   // from ten metres on such a lamp is one pixel: a mean of its dark middle and its bright rim, never a black speck beside a white trunk
   shell=lerp(shell,L.diffuse*.40+L.sky*.34,clear_*saturate((d-5)*.12));
   glass=lerp(hue*(.62+.38*edge)+pow(edge,3)*.42,glass,near);
   float on=c.g*lerp(lerp(.44,.10,c.r),1,night)*style.x;
   o=shell*(1-on*.68)+glass*(on*1.17);
  }else{
   float3 own=t.rgb*c.rgb;
   // Snow lies on whatever faces up, in clumps with green between them; hours of snow cover about a third of a garland, a roof above keeps most of it off.
   float lump=clump(w.xyz,d)-.5,grain=saturate(1.3-d*.10)*(clump(w.xyz*2.7+3.1,d*.5)-.5),tip=(dot(t.rgb,float3(.30,.55,.15))-.17)*saturate(1.4-d*.08);
   float cover=needle>.5?(flatPic>.5?smoothstep(.64,.92,within+lump*.60)*smoothstep(.45,.70,c.a):smoothstep(.16,.52,face.z-.24+lump*.14+grain*.18+tip*3.2)*smoothstep(.30,.75,c.a)):smoothstep(.55,.86,face.z+lump*.34)*.85;
   // near by: the picture of the same twig with snow on it, wherever the twig faces up a little. No patch of its own shape
   [branch]if(!third&&uv.x<.375&&needle>.5&&flatPic<.5){float2 su=uv;su.x+=.375+.125*step(.5,frac(dot(n.xy,float2(7.3,3.1))))-min(2,floor(uv.x*8+.0001))*.125;float4 fir=tex2Dgrad(sheet,su,ux,uy);
    cover=smoothstep(.30,.62,min(fir.r,fir.b))*smoothstep(.10,.66,face.z+lump*.30)*fir.a*.72;}          // a dusting: what lies there as snow is geometry (roundsnow.py)
   float powder=saturate(cover*zenith.w*(1-.8*saturate(fade_.y))*(1-.5*e.a)*lay.x)*.94;
   powder*=lerp(1,smoothstep(-.15,.38,face.z),needle*(1-flatPic));          // not on needle tips that face sideways or down; the snow follows the needles of the picture, no round patches on the buried core
   own=lerp(own,lerp(float3(.93,.885,.875),float3(.91,.92,.94),night)*(flatPic>.5?lerp(.80,.92,night):1),powder);
   own*=lerp(1,float3(.74,.63,.50),(!third&&a.x>=1792&&a.y<256)*(1-night)*(1-powder));          // old brass gives back half of a bright sky: by day the bells were lemon yellow
   float shade=lerp(c.a,.28+.72*c.a,needle);          // the depth of a wreath is dark green, not black
   float3 light=L.diffuse*lerp(shade,1,.65*powder);
   // Backlit shoots gather diffuse sky even on their undersides.
   light+=needle*(.17*zenith.xyz+.42*L.direct*saturate(-dot(face,keyDir.xyz)))*sqrt(c.a);
   // the snowy ground lights everything in the open from below
   light+=zenith.xyz*(zenith.w*(1-night)*(1-saturate(fade_.y))*.26*saturate(.6-.5*m.z));
   light+=e.rgb*e.a*(1.05*night)*(1-.48*needle*night)*(1-.75*metal)*style.x;          // a bauble mirrors the lamps, it is none
   float rough=lerp(.63,.26,varnish)-metal*(.31+.14*bounce.w)+.26*cloth;
   rough=lerp(rough,.9,powder);
   float3 H=normalize(keyDir.xyz-v);float peak=pow(saturate(dot(m,H)),2/(rough*rough+.002));
   float3 spec=L.direct*peak+L.sky*(.09+.23*pow(rim,4))*saturate(reflect(v,m).z+.25)+L.local*.34;
   o=own*light*(1+cloth*(.72*rim*rim*rim-.09));
   // A polished bauble reflects the cloud strip above the roof line even
   // under overcast skies, where the directional highlight nearly vanishes.
   // The sky, skyline and snow line curve around blown glass. A small
   // clear-coat reflection remains untinted on top of the silver backing.
   float3 R=reflect(v,m);
   float cloud=smoothstep(.08,.31,R.z),snowline=smoothstep(.21,.57,-R.z);
   float glint=pow(saturate(dot(R,normalize(float3(-.36,-.72,.59)))),65);
   float3 env=L.sky*(.13+.91*cloud+.48*snowline)+L.local*.75;
   // blown glass is mostly mirror: dark street in the lower half, sky above, deep colour towards the rim
   o*=1-metal*(.74+.12*rim);
   o+=metal*(1-powder)*(env*lerp(own,dot(own,.333),.18)*(.40+.95*cloud*cloud)+env*(.07+.45*pow(rim,4))+glint*L.sky*1.1);
   spec+=metal*env*.17;
   o+=spec*(1-rough)*lerp(.18,own,metal)*c.a;
   // Snow on a piece in the open is as white as the snow on the ground beside it (the same light as GroundShade::snowDay). Before, it took the light of the
   // dark lawn behind it (the small picture has no winter in it) and lay grey-blue on a candy cane in front of white snow.
   float heap=!third&&a.x>=1024&&a.x<1408&&a.y>=512&&a.y<896;
   float3 white=(lerp(float3(.330,.352,.392),float3(.448,.464,.492),.5+.5*m.z)+saturate((dot(m,keyDir.xyz)+.30)/1.30)*.94*float3(.590,.576,.548))*L.shade*lerp(.84,1.06,c.a);
   o=lerp(o,max(o,white),max(heap,powder)*(1-night)*(1-.65*saturate(fade_.y)));
  }
  return float4(finishProp(o,L.diffuse,d),saturate((t.a-cut)/max(fwidth(t.a),.02)+.5));
 })";
 const char* g=R"(
 float4 eye:register(c0);float4 style:register(c1);float4 mist:register(c14);
 float4 main(float4 c:COLOR0,float4 e:COLOR1,float2 uv:TEXCOORD0,float4 w:TEXCOORD1,float2 fade_:TEXCOORD4):COLOR0{
  float fade=fade_.x;float q=dot(uv,uv);clip(1-q);float hot=exp2(-26*q),halo=exp2(-6.5*q)*(1-q);
  float far=saturate((w.w-25)*.018);
  float k=(.50+.12*far)*saturate((eye.w-.03)/.97)*exp2(-max(0,w.w-5)*mist.w)*style.x*(fade<0?-fade:1-fade);
  return float4((e.rgb*halo*k*1.25+(e.rgb*.6+.4)*hot*k*(.5+.9*far)*step(.7,e.a))*e.a,1);
 })";
 // Lamps behind the glass: the window's own picture is multiplied up, then a little warm light is laid over it.
 const char* q=R"(
 float4 eye:register(c0);float4 style:register(c1);float4 lay:register(c2);
 float4 main(float4 c:COLOR0,float4 e:COLOR1,float2 uv:TEXCOORD0,float4 w:TEXCOORD1):COLOR0{
  float2 a=abs(uv);float edge=smoothstep(1.,.90,a.x)*smoothstep(1.,.90,a.y);
  // behind the glass: curtains to both sides, a blind half way down, a net, or nothing (Room below is the same for Remix). A shop front (palette 7) is always bare
  float room=max(.30+.72*frac(e.r*2.7+e.g*6.1),.8*e.b),type=max(frac(e.r*5.3+e.g*2.1),.9*e.b),cw=1-(.26+.34*e.g),low=.85-1.35*e.r,near=1-saturate(w.w*.03);
  float ceiling=.62+.38*smoothstep(-1.,.8,uv.y);
  float cloth=type<.42?lerp(1,.40+.10*near*sin(uv.x*41+e.r*9),smoothstep(cw-.025,cw+.025,a.x)):type<.70?lerp(1,.44+.05*near*sin(uv.y*75),smoothstep(low-.02,low+.02,uv.y)):type<.80?.62+.05*near*sin(uv.x*33):1;
  float k=edge*(1-.42*a.x*a.x*a.x*a.x)*(1-.30*a.y*a.y*a.y*a.y)*room*ceiling*cloth*style.x*exp2(-max(0,w.w-20)*.006);
  float3 warm=frac(e.g*7.7+e.r)<.06?float3(.52,.70,1):lerp(float3(1,.68,.36),float3(1,.87,.66),e.g);
  return float4(lay.x>.5?saturate(warm*1.3)*k*lerp(.55,lerp(.60,1.25,e.b),eye.w):warm*k*lerp(.10,lerp(.34,.13,e.b),eye.w),1);      // a shop shows its goods: more of its own picture, less haze
 })";
 // Frost, same ice as on the cars (Rime.h): an even grainy skin of ice creeps in from the corners and the lower edge, the glass behind is smeared like milk glass and stays lit.
 const char* fr=R"(
 sampler2D ice:register(s0);sampler2D city:register(s1);
 float4 eye:register(c0);float4 style:register(c1);
 float4 main(float4 c:COLOR0,float4 e:COLOR1,float2 uv:TEXCOORD0,float4 w:TEXCOORD1,float4 n:TEXCOORD2,float2 pixel:VPOS):COLOR0{
  float4 t=tex2D(ice,uv),f=tex2D(ice,uv*2.7+.4);float d=w.w,night=eye.w,g=c.r;
  float wave=sin(n.x+1.7*sin(n.y*.7))*.5+sin(n.y*1.9+n.x*.6)*.3+sin(n.x*3.1-n.y*2.3)*.2;g=saturate(g+wave*.55*g*(1-g));g=max(0,g-.11)*1.12*(.50+.60*n.z);      // as under RTX: every window its own amount, never an even border
  float body=saturate(g*2.1+(t.a-.42)*1.7*(1-g)-.18)*smoothstep(.02,.16,g);body*=body*(3-2*body)*.35+.65;
  float stops=saturate(t.a*(.62+.62*g)+.05+(f.a-.4)*.10*saturate(1.2-d*.2));
  float3 light=lerp(float3(.50,.535,.575),float3(.105,.120,.150),night);      // no lamp light painted into the ice: a dark window wore a yellow frame (Deezy 12-23). What shines behind it comes through below
  if(style.y<.5)return float4(t.rgb*light*1.1*(.72+.46*t.a),body*stops*c.a);
  float2 at=(pixel+.5)*style.zw;float3 through=0;float wide=saturate(6/max(d,1));
  for(int i=0;i<8;i++){float k=i*.785+.3;through+=tex2Dlod(city,float4(at+float2(cos(k),sin(k)*1.7)*(i%2?.007:.015)*wide,0,0)).rgb;}through*=.125;
  float3 back=through*night*(.45+.4*t.a);      // ice passes on what really shines behind it, and nothing where the room is dark
  float3 s=(tex2D(city,at+float2(.03,.05)).rgb+tex2D(city,at+float2(-.03,.05)).rgb+tex2D(city,at+float2(.0,-.05)).rgb)*.3333;float l=dot(s,float3(.3,.55,.15));
  light*=1+night*1.6*clamp(l-.12,-.1,.6);light*=lerp(clamp(.55+l*1.1,.6,1.1),1,night);
  float3 o=t.rgb*light*1.10*(.72+.46*t.a)+back;
  return float4(lerp(through*.94,o,stops*.86),body*.95*c.a);
 })";
 const char* src[7]={v,solid.c_str(),g,q,fr,Rooms::vertex,Rooms::pixel};bool ok=true;
 for(int i=0;i<(wantRooms?7:5)&&ok;i++){
  ID3DBlob *code=nullptr,*err=nullptr;
  if(FAILED(cc(src[i],strlen(src[i]),"decor",nullptr,nullptr,"main",i&&i!=5?"ps_3_0":"vs_3_0",0,0,&code,&err))){Log("decor shader %d: %s",i,err?(const char*)err->GetBufferPointer():"?");ok=false;if(err)err->Release();break;}
  if(err)err->Release();auto b=(const DWORD*)code->GetBufferPointer();
  ok=SUCCEEDED(i==0||i==5?d->CreateVertexShader(b,i?&vsr:&vsh):d->CreatePixelShader(b,i==1?&psh:i==2?&psg:i==3?&psw:i==4?&psi:&psr));code->Release();
 }
 FreeLibrary(lib);
 static const D3DVERTEXELEMENT9 el[]={{0,0,2,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_NORMAL,0},{0,16,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_COLOR,1},{0,20,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,24,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},
  {1,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},{1,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,2},{1,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,3},{1,48,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,4},D3DDECL_END()};
 ok=ok&&SUCCEEDED(d->CreateVertexDeclaration(el,&decl));Log("decor: standard renderer ready %d",ok);return ok&&models(d);
}
// Lane: four places side by side (x, y, z, how far they are drawn, squared), in the order of the pack, hidden ones left out.
struct Lane{std::vector<float> at;std::vector<WORD> of;UINT n=0;
 void add(float x,float y,float z,float far_,WORD j){if(!(n&3)){at.resize(at.size()+16,0.f);for(int k=12;k<16;k++)at[at.size()-16+k]=-1.f;}float* q=&at[(n>>2)*16+(n&3)];q[0]=x;q[4]=y;q[8]=z;q[12]=far_;of.push_back(j);n++;}
 void clear(){at.clear();of.clear();n=0;}};
struct Sig{UINT a,b,c,d;bool operator==(const Sig& o)const{return a==o.a&&b==o.b&&c==o.c&&d==o.d;}};
struct Pack{std::vector<Inst> in;std::vector<WORD> kind;std::vector<BYTE> flags;UINT key=0,seen=0;bool made=false;Lane all,wide;Sig sig={};DWORD sigAt=0;};
static std::unordered_map<int,Pack> packs;static UINT tick=0;
static const Pack& pack(int id){
 Pack& p=packs[id];const CellRow& c=cells[id];p.seen=tick;
 const UINT key=stateKey(id)^Knock::revision(id)^(UINT(Snow::amount*50)<<20);
 if(!p.made||p.key!=key){
  const auto& row=shelf.cell(id);const UINT n=UINT(row.size());p.in.resize(n);p.kind.resize(n);p.flags.resize(n);p.key=key;p.made=true;
  for(UINT i=0;i<n;i++){const Spot& s=row[i];P x,y,z;basis(s,x,y,z);
   p.in[i]={{x.x,y.x,z.x,s.x},{x.y,y.y,z.y,s.y},{x.z,y.z,z.z,s.z+raised(s)},{float(s.pal&7)+(int(s.k())!=paneK&&int(s.k())!=roomK&&!(s.flags&20)&&s.pal&8?.5f:0.f),s.seed/255.f,std::max(s.s,.4f),int(s.k())==roomK?s.sx:(finish[s.k()]&&!(s.flags&2)?-1.f:1.f)*(dayCircuit(s,c.first+i)?1.f:5.f)}};if(s.flags&4)p.in[i].d[2]=1;if(int(s.k())==roomK){if(roomsOn){p.in[i].d[0]=s.pal;p.in[i].d[2]=s.pitch-16;}else p.in[i].d[0]=0;}p.kind[i]=WORD(s.k());p.flags[i]=(Knock::revision(id)&&Knock::moved(c.first+i))||hidden(s)||off(s)||(int(s.k())==roomK&&s.s<.01f)||airy(c.first+i)?255:s.flags;}
  p.all.clear();p.wide.clear();
  for(UINT i=0;i<n;i++){const BYTE fl=p.flags[i];if(fl==255)continue;const Inst& s=p.in[i];const float far_=fl&16?2500.f:fl&1?193600.f:fl&4?62500.f:48400.f;p.all.add(s.a[3],s.b[3],s.c[3],far_,WORD(i));if(far_>62500.f)p.wide.add(s.a[3],s.b[3],s.c[3],far_,WORD(i));}
 }
 return p;
}
// The bigger light pieces near the camera colour the snow below them (the map of Lamps.h, read again by every snow shader).
// Rooms of the plan (RealWindowsLive.h) say themselves which windows are lit: place on the sill in the world, colour. Fresh once a frame while they are drawn; without them the old rooms of the placements give the light.
struct Sill{float p[3];P c;};static std::vector<Sill> sills;static DWORD sillsAt=0;
static void lit(){
 struct N{float d;P p,c;float r=7.5f;UINT id=~0u;};static std::vector<N> near_;static P at={1e9f,0,0};static UINT step=0;if(f.night<.03f){at.x=1e9f;return;}const bool own=sillsAt&&GetTickCount()-sillsAt<400;static bool was=false;if(own!=was){was=own;at.x=1e9f;}
 if((at-f.cam).len()>2.f||++step>120){
  at=f.cam;step=0;near_.clear();
  for(size_t i=0;i<cells.size();i++){
   const CellRow& c=cells[i];if(fabsf((c.x+.5f)*CELL-f.cam.x)>80||cellDist(c)>56)continue;
   // every 2 m by night all cells within 56 m came from the file again; those few pieces with a light stay here
   static std::unordered_map<int,std::vector<std::pair<Spot,UINT>>> bright;static std::vector<std::pair<Spot,UINT>> once;if(bright.size()>96)bright.clear();
   const auto got=bright.find(int(i));const bool have=T_dfast>.5f&&got!=bright.end();auto& mine_=have?got->second:once;
   if(!have){once.clear();const auto& row=shelf.cell(int(i));for(UINT j=0;j<row.size();j++)if(row[j].flags&8||int(row[j].k())==roomK)once.push_back({row[j],j});if(T_dfast>.5f&&row.size()==c.count)bright[int(i)]=once;}
   for(const auto& e_:mine_){const Spot& s=e_.first;const UINT j=e_.second;const bool pane=int(s.k())==roomK;if(!(s.flags&8||pane)||off(s)||hidden(s)||Knock::torn(c.first+j)||airy(c.first+j))continue;P v=P{s.x,s.y,s.z}-f.cam;const float dd=v.dot(v);if(dd>56*56)continue;
    if(pane){       // a lit room falls out on the snow of its window sill
     if(own||!roomsOn||s.s<.01f||dd>24*24)continue;auto dice=[&](double k){const double v_=sin(((s.seed&31)*7+1)/255.*91.7+k*37.31)*4375.85;return float(v_-floor(v_));};if(dice(2)>=.80f)continue;
     P x,y,z;basis(s,x,y,z);near_.push_back({dd,P{s.x,s.y,s.z}-y.unit()*.30f-z*.92f,P{1.f,.70f,.40f}*(.30f+.45f*dice(3)),1.7f});continue;
    }
    P x,y,z;basis(s,x,y,z);P p=P{s.x,s.y,s.z}-y*(.45f/std::max(s.s,.1f));if(!strncmp(kinds[s.k()].name,"tw",2))p=P{s.x,s.y,s.z+2.9f};P k={0,0,0};const int hue=s.pal&7;for(int n=0;n<6;n++)k=k+P{PAL[hue][n][0],PAL[hue][n][1],PAL[hue][n][2]};
    near_.push_back({dd,p,k*.22f,7.5f,c.first+j});
   }
  }
  std::sort(near_.begin(),near_.end(),[](const N& a,const N& b){return a.d<b.d;});if(near_.size()>44)near_.resize(44);
 }
 if(own)for(auto& e:sills)Lamps::put(P{e.p[0],e.p[1],e.p[2]}-f.cam,e.c*std::min(1.f,f.decor),1.7f);
 for(auto& e:near_)if(!Knock::torn(e.id))Lamps::put(e.p,e.c*std::min(1.f,f.decor),e.r);
}
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back,bool sampled){
 deco=f.decor>0;showFigures=T_fig>.5f;if(!ready||!sheet||(!deco&&!frostOn)||!program(d))return;
 const double t0=nowMs();tick++;Standing::step();posts();
 static std::vector<Inst> list[KINDS][3];static std::vector<Inst> flat;static size_t rated=0;
 static float fullAt=0;if(fullAt!=T_dfull){fullAt=T_dfull;rated=0;Log("decorations: full models to %.0f m",fullAt);}
 if(rated!=kinds.size()){rated=kinds.size();for(size_t k=0;k<rated;k++){const char* n=kinds[k].name;bool small_=strcmp(n,"wre2")!=0;static const char* s_[]={"gar","bow","cord","c9s","ice","wre","spi","snw","sil","can","pcan","dee","fl0","st0","be0","tr0","hs0"};bool any=false;for(auto q:s_)any=any||!strncmp(n,q,strlen(q));nearSq[k]=botanical[k]||any&&small_?12.f*12.f:19.f*19.f;
  // a wreath, a garland or a lamp post figure is 100 points high at 12 m: a flat picture there is seen. Full models to 26 m, the one of the cathedral to 75 m
  for(auto q:{"gar","wre","spi","wbox","w_","fl0","st0","be0","tr0"})if(!strncmp(n,q,strlen(q)))nearSq[k]=T_dfull*T_dfull;if(!strcmp(n,"w_huge"))nearSq[k]=75.f*75.f;}}
 struct Run{int k,l;UINT at,n;};static std::vector<Run> runs;static int cellsSeen=0;
 // What is in view is sorted out anew when the eye has gone 0.6 m (0.1 m while a piece fades from one model to the next) or turned 1.5 degrees, when a
 // piece fell, or after eight frames; in between the last list is drawn as it lies on the card. The margins below cover that much.
 static P eyeAt,eyeDir;static UINT fellThen=0,sorted=0,held=0;static bool decoThen=false,whole=false,fading=false;static IDirect3DVertexBuffer9* heldIn=nullptr;
 const P gone=f.cam-eyeAt;const bool keep=T_dkeep>.5f&&whole&&rated==kinds.size()&&ivb&&heldIn==ivb&&tick-sorted<8&&gone.dot(gone)<(fading?.01f:.36f)&&f.dir.dot(eyeDir)>.99966f&&fellThen==(fallenKey^Knock::epoch)&&decoThen==deco&&!Knock::stirring();
 if(!keep){
 eyeAt=f.cam;eyeDir=f.dir;fellThen=fallenKey^Knock::epoch;decoThen=deco;sorted=tick;whole=fading=false;cellsSeen=0;
 const int way=T_dfast>1.5f?2:T_dfast>.5f?1:0;static int wayWas=-1;static std::vector<Inst> flatWas;static std::vector<Run> runsWas;
 if(way==1&&wayWas==1){for(WORD r:touched)list[r/3][r%3].clear();}else for(size_t k=0;k<kinds.size();k++)for(auto& l:list[k])l.clear();
 wayWas=way;touched.clear();
 auto lay=[&](bool quick){
  flat.clear();runs.clear();auto one=[&](int k,int l){if(!list[k][l].empty()){runs.push_back({k,l,UINT(flat.size()),UINT(list[k][l].size())});flat.insert(flat.end(),list[k][l].begin(),list[k][l].end());}};
  if(quick){std::sort(touched.begin(),touched.end());for(WORD r:touched)one(r/3,r%3);}else for(size_t k=0;k<kinds.size();k++)for(int l=0;l<3;l++)one(int(k),l);};
 double spentOld=0,spentNew=0;
 if(way!=1){const double q0=nowMs();
 for(size_t i=0;i<cells.size();i++){
  const CellRow& c=cells[i];if(fabsf((c.x+.5f)*CELL-f.cam.x)>470||fabsf((c.y+.5f)*CELL-f.cam.y)>470)continue;
  const float dist=cellDist(c);if(dist>440||!cellSeen(c))continue;
  const Pack& p=pack(int(i));cellsSeen++;
  for(size_t j=0;j<p.in.size();j++){
   const BYTE fl=p.flags[j];if(fl==255)continue;if(fl&16&&dist>50)continue;/* not "break": 20,473 of 90,789 other pieces stand after the frost of their cell and were gone beyond 50 m */const Inst& s=p.in[j];
   const float x=s.a[3]-f.cam.x,y=s.b[3]-f.cam.y,z=s.c[3]-f.cam.z,dd=x*x+y*y+z*z;
   if(dd>(fl&16?2500.f:fl&1?193600.f:fl&4?62500.f:48400.f))continue;
   const float front=x*f.dir.x+y*f.dir.y+z*f.dir.z;if(front<-3.7f||(dd>64&&fabsf(x*right.x+y*right.y)>4.3f+1.56f*std::max(front,0.f)))continue;
   const float full=nearSq[p.kind[j]];
   if(dd<full&&botanical[p.kind[j]]&&sqrtf(dd)>sqrtf(full)-1){
    Inst a=s,b=s;fading=true;
    const float fade=std::min(.9999f,std::max(.0001f,sqrtf(dd)-sqrtf(full)+1)),sign=s.d[3]<0?-1.f:1.f;
    a.d[3]+=sign*fade;b.d[3]-=sign*fade;
    list[p.kind[j]][0].push_back(a);list[p.kind[j]][1].push_back(b);
   }else list[p.kind[j]][dd<full?0:dd<62*62?1:2].push_back(s);
  }
 }
 Knock::append(list,nearSq);lay(false);spentOld=nowMs()-q0;
 if(way==2){flatWas=flat;runsWas=runs;for(size_t k=0;k<kinds.size();k++)for(auto& l:list[k])l.clear();touched.clear();cellsSeen=0;}
 }
 // The same choice as above, piece for piece and in the same order: cells from a short list, four places at a time, far cells only with what is drawn that far.
 static std::vector<Pack*> slot;
 if(way){const double q0=nowMs();
  static std::vector<int> about;static P aboutAt={1e9f,0,0};if(slot.size()!=cells.size()){slot.assign(cells.size(),nullptr);aboutAt.x=1e9f;}
  if(fabsf(aboutAt.x-f.cam.x)>24||fabsf(aboutAt.y-f.cam.y)>24){aboutAt=f.cam;about.clear();for(size_t i=0;i<cells.size();i++)if(fabsf((cells[i].x+.5f)*CELL-f.cam.x)<=496&&fabsf((cells[i].y+.5f)*CELL-f.cam.y)<=496)about.push_back(int(i));}
  const Sig sig={(deco?1u:0u)|(showFigures?2u:0u)|(frostOn?4u:0u)|(roomsOn?8u:0u),fallenKey,Knock::epoch,UINT(Snow::amount*50)};
  const __m128 cx=_mm_set1_ps(f.cam.x),cy=_mm_set1_ps(f.cam.y),cz=_mm_set1_ps(f.cam.z),dx=_mm_set1_ps(f.dir.x),dy=_mm_set1_ps(f.dir.y),dz=_mm_set1_ps(f.dir.z),rx=_mm_set1_ps(right.x),ry=_mm_set1_ps(right.y);
  const __m128 behind=_mm_set1_ps(-3.7f),close_=_mm_set1_ps(64.f),slack=_mm_set1_ps(4.3f),wide_=_mm_set1_ps(1.56f),zero=_mm_setzero_ps(),bare=_mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
  for(int i:about){
   const CellRow& c=cells[i];if(fabsf((c.x+.5f)*CELL-f.cam.x)>470||fabsf((c.y+.5f)*CELL-f.cam.y)>470)continue;
   const float dist=cellDist(c);if(dist>440||!cellSeen(c))continue;
   Pack*& q=slot[i];
   if(!q||!q->made||!(q->sig==sig)||!q->sigAt||Standing::now-q->sigAt>=500){pack(i);q=&packs[i];q->sig=sig;q->sigAt=stateAt[i].first;}
   Pack& p=*q;p.seen=tick;cellsSeen++;
   const Lane& w=dist>252.f?p.wide:p.all;
   for(UINT b=0;b<w.n;b+=4){
    const float* m=&w.at[b*4];const __m128 x=_mm_sub_ps(_mm_loadu_ps(m),cx),y=_mm_sub_ps(_mm_loadu_ps(m+4),cy),z=_mm_sub_ps(_mm_loadu_ps(m+8),cz);
    const __m128 dd4=_mm_add_ps(_mm_add_ps(_mm_mul_ps(x,x),_mm_mul_ps(y,y)),_mm_mul_ps(z,z)),front=_mm_add_ps(_mm_add_ps(_mm_mul_ps(x,dx),_mm_mul_ps(y,dy)),_mm_mul_ps(z,dz));
    const __m128 side=_mm_and_ps(_mm_add_ps(_mm_mul_ps(x,rx),_mm_mul_ps(y,ry)),bare),room_=_mm_add_ps(slack,_mm_mul_ps(wide_,_mm_max_ps(front,zero)));
    int in=~_mm_movemask_ps(_mm_or_ps(_mm_or_ps(_mm_cmpgt_ps(dd4,_mm_loadu_ps(m+12)),_mm_cmplt_ps(front,behind)),_mm_and_ps(_mm_cmpgt_ps(dd4,close_),_mm_cmpgt_ps(side,room_))))&15;if(!in)continue;
    float far4[4];_mm_storeu_ps(far4,dd4);
    for(int e=0;e<4;e++)if(in>>e&1){
     const UINT j=w.of[b+e];const Inst& s=p.in[j];const int k=p.kind[j];const float dd=far4[e],full=nearSq[k];if(p.flags[j]&16&&dist>50)continue;
     auto to=[&](int l)->std::vector<Inst>&{auto& o=list[k][l];if(o.empty())touched.push_back(WORD(k*3+l));return o;};
     if(dd<full&&botanical[k]&&sqrtf(dd)>sqrtf(full)-1){
      Inst a=s,b_=s;fading=true;const float fade=std::min(.9999f,std::max(.0001f,sqrtf(dd)-sqrtf(full)+1)),sign=s.d[3]<0?-1.f:1.f;
      a.d[3]+=sign*fade;b_.d[3]-=sign*fade;to(0).push_back(a);to(1).push_back(b_);
     }else to(dd<full?0:dd<62*62?1:2).push_back(s);
    }
   }
  }
  Knock::append(list,nearSq);lay(true);spentNew=nowMs()-q0;
 }
 if(way==2){      // tune word "dfast 2": both ways, compared byte for byte
  static UINT times=0,wrong=0;static double o=0,n=0;times++;o+=spentOld;n+=spentNew;const bool same=flat.size()==flatWas.size()&&runs.size()==runsWas.size()&&(flat.empty()||!memcmp(flat.data(),flatWas.data(),flat.size()*sizeof(Inst)))&&(runs.empty()||!memcmp(runs.data(),runsWas.data(),runs.size()*sizeof(Run)));if(!same)wrong++;
  if(times>=300){Log("decor choice: %u compared, %u not the same, old %.4f ms, new %.4f ms each, %u pieces",times,wrong,o/times,n/times,UINT(flat.size()));times=wrong=0;o=n=0;}
 }
 if((tick&127)==0)for(auto it=packs.begin();it!=packs.end();)if(tick-it->second.seen>900){if(size_t(it->first)<slot.size())slot[it->first]=nullptr;it=packs.erase(it);}else ++it;
 }
 if(!flat.empty()){
  const Timed timed(d);const UINT need=UINT(flat.size());if(!keep){
  if(need>room){if(ivb){ivb->Release();ivb=nullptr;}cursor=0;room=std::max(8192u,need*2);if(FAILED(Raw::of(d)->CreateVertexBuffer(room*sizeof(Inst),D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&ivb,nullptr))){room=0;return;}}
  if(cursor+need>room)cursor=0;void* q=nullptr;
  if(FAILED(ivb->Lock(cursor*sizeof(Inst),need*sizeof(Inst),&q,cursor?D3DLOCK_NOOVERWRITE:D3DLOCK_DISCARD)))return;
  memcpy(q,flat.data(),need*sizeof(Inst));ivb->Unlock();held=cursor;heldIn=ivb;cursor+=need;whole=true;}
  auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};
  d->SetVertexDeclaration(decl);d->SetVertexShader(vsh);d->SetIndices(ib);d->SetTexture(0,sheet);d->SetTexture(4,relief);d->SetTexture(5,sheet3);d->SetTexture(6,relief3);for(DWORD at:{5,6})for(auto q:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_SRGBTEXTURE})d->SetSamplerState(at,q,q==D3DSAMP_SRGBTEXTURE?0:q==D3DSAMP_ADDRESSU||q==D3DSAMP_ADDRESSV?D3DTADDRESS_CLAMP:D3DTEXF_LINEAR);for(auto q:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER})d->SetSamplerState(4,q,D3DTEXF_LINEAR);for(auto q:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(4,q,D3DTADDRESS_CLAMP);
  d->SetSamplerState(0,D3DSAMP_ADDRESSU,3);d->SetSamplerState(0,D3DSAMP_ADDRESSV,3);
  float eye[4]={f.cam.x,f.cam.y,f.cam.z,f.night},sv[8]={right.x,right.y,right.z,0,up.x,up.y,up.z,0},pal[64][4]={};
  for(int a=0;a<8;a++)for(int b=0;b<8;b++)for(int c=0;c<3;c++)pal[a*8+b][c]=PAL[a][b][c];
  d->SetVertexShaderConstantF(4,eye,1);d->SetVertexShaderConstantF(5,sv,2);d->SetVertexShaderConstantF(10,pal[0],64);
  lit();Lamps::snow(d);PropLight::bind(d);float style[4]={std::min(1.f,f.decor)*(1-sat(T_grey)),sampled?1.f:0.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,style,1);d->SetPixelShaderConstantF(0,eye,1);
    // 0 solid pieces, 1 and 2 window light (multiply), 3 window light (add), 4 lamp glow
  const bool brisk=T_dfast>.5f;UINT many=0;
  if(brisk){d->SetStreamSource(0,vb,0,32);d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);}
  auto put=[&](const Run& r,const Part& t){
   if(brisk){if(many!=r.n){many=r.n;d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|r.n);}d->SetStreamSource(1,ivb,(held+r.at)*sizeof(Inst),sizeof(Inst));}else{
   d->SetStreamSource(0,vb,0,32);d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|r.n);d->SetStreamSource(1,ivb,(held+r.at)*sizeof(Inst),sizeof(Inst));d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);}
   if(DIP_og)DIP_og(d,D3DPT_TRIANGLELIST,INT(t.v),0,t.nv,t.i,t.ni/3);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,INT(t.v),0,t.nv,t.i,t.ni/3);draws++;};
  for(int step=0;step<6;step++){
   if(step==1&&roomsOn&&!g_rwOn&&psr&&deco){      // the rooms come right after the solid pieces, day and night, and hide the window the game has painted
    bool any=false;for(auto& r:runs)any=any||r.k==roomK;
    if(any){
     float mode[4]={0,fmodf(f.time,3600.f),0,0};d->SetVertexShaderConstantF(7,mode,1);d->SetVertexShaderConstantF(80,&SASHES[0][0],64);d->SetPixelShaderConstantF(2,mode,1);d->SetVertexShader(vsr);d->SetPixelShader(psr);
     static const int at[3]={0,4,5};for(int i=0;i<3;i++){d->SetTexture(at[i],inside[i]);for(auto q:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER})d->SetSamplerState(at[i],q,D3DTEXF_LINEAR);for(auto q:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(at[i],q,D3DTADDRESS_CLAMP);}
     rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,FALSE);rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
     for(auto& r:runs)if(r.k==roomK)put(r,kinds[r.k].part[r.l][1]);
     d->SetTexture(0,sheet);d->SetTexture(4,nullptr);d->SetTexture(5,nullptr);d->SetVertexShader(vsh);
    }
   }
   const int pass=step<4?step:step-1;const bool cold=step==4;       // frost lies over the lit window, under the lamp glow
   if(brisk&&step&&step<5){bool any=false;for(auto& r:runs)any=any||(cold?icy(r.k):r.k==paneK&&pass!=2);if(!any)continue;}      // no such piece in view: no state for it either
   if(cold){
    if(!frostOn||!ice)continue;d->SetTexture(0,ice);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);
    float mode[4]={};const float plan[4]={sillsAt&&GetTickCount()-sillsAt<400?1.f:0.f,0,0,0};d->SetVertexShaderConstantF(7,mode,1);d->SetPixelShaderConstantF(2,plan,1);d->SetPixelShader(psi);
    rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,FALSE);rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
   }else{
   if(step==5){d->SetTexture(0,sheet);d->SetSamplerState(0,D3DSAMP_ADDRESSU,3);d->SetSamplerState(0,D3DSAMP_ADDRESSV,3);}
   // In daylight the filament is in the solid shader. No additive halo pass.
   if(step==5&&(f.night<=.03f||T_grey>.5f))continue;
   const bool glass=pass>0&&pass<4,mul=pass==1;if(pass==2)continue;
   float mode[4]={pass?1.f:0.f,fmodf(f.time,3600.f),sat((Snow::amount-.008f)*9),overcast},lay[4]={pass?(mul?1.f:0.f):T_nsnow,relief?1.f:0.f,sheet3&&relief3?1.f:0.f,T_around};d->SetVertexShaderConstantF(7,mode,1);d->SetPixelShaderConstantF(2,lay,1);d->SetPixelShader(!pass?psh:glass?psw:psg);
   rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ZWRITEENABLE,pass==0);rs(D3DRS_SRCBLEND,!pass?D3DBLEND_SRCALPHA:mul?D3DBLEND_DESTCOLOR:glass?D3DBLEND_INVDESTCOLOR:D3DBLEND_ONE);rs(D3DRS_DESTBLEND,pass?D3DBLEND_ONE:D3DBLEND_INVSRCALPHA);
   }
   const bool glass=!cold&&pass>0&&pass<4;
   for(auto& r:runs){
    if(icy(r.k)!=cold)continue;
    const Part& t=kinds[r.k].part[r.l][pass&&!cold?1:0];if(!t.ni||r.k==roomK||(pass&&!cold&&(r.k==paneK||r.k==roomK)!=glass))continue;
    put(r,t);
   }
  }
  for(DWORD at:{4,5,6})d->SetTexture(at,nullptr);d->SetStreamSourceFreq(0,1);d->SetStreamSourceFreq(1,1);d->SetStreamSource(1,nullptr,0,0);
  rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);rs(D3DRS_ZWRITEENABLE,TRUE);
  rs(D3DRS_ZWRITEENABLE,TRUE);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
  drawnInst+=int(need);
 }
 drawnCells+=cellsSeen;frames++;spent+=nowMs()-t0;
}
// ---------------------------------------------------------------- RTX Remix
static remixapi_MaterialHandle skin[5]={};      // solid, lamps, rooms, frost (the cars' ice), solid from the second sheet
static int face(int slot){return slot==4||slot==6?1:slot==5?0:slot;}static int coat(int slot){return slot==4||slot==6?1:slot==5?4:slot;}          // 6: warm white lamps, clear glass by day
static bool skins(){
 if(skin[0]&&skin[1]&&skin[2])return true;static int tried=0;if(tried==life)return false;tried=life;
 for(int k_:{0,1,2,4}){
  const bool third=k_==4;if(third&&!sheet3)continue;const int k=third?0:k_;
  remixapi_MaterialInfoGameTexturesEXT gt={};gt.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_GAME_TEXTURES_EXT;gt.colorTexture=third?sheet3:k==2&&roomsOn?inside[0]:sheet;gt.colorIsEmissive=k==1||k==2;
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.pNext=&gt;
  op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=k==0?.62f:k==2&&roomsOn?.07f:.30f;
  op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956364443520000ull+k_;
  if(k==0){
   static wchar_t rough[MAX_PATH*2],metal[MAX_PATH*2];
   if(GetFileAttributesW(SnowStuff::file(rough,third?L"VIWinter\\decor3_rough.dds":L"VIWinter\\decor2_rough.dds"))!=INVALID_FILE_ATTRIBUTES)op.roughnessTexture=rough;
   if(GetFileAttributesW(SnowStuff::file(metal,third?L"VIWinter\\decor3_metal.dds":L"VIWinter\\decor2_metal.dds"))!=INVALID_FILE_ATTRIBUTES)op.metallicTexture=metal;
  }
  static wchar_t folds[MAX_PATH*2];SnowStuff::file(folds,third?L"VIWinter\\decor3_n.dds":L"VIWinter\\decor2_n.dds");
  mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";if(k==0&&GetFileAttributesW(folds)!=INVALID_FILE_ATTRIBUTES)mi.normalTexture=folds;mi.emissiveIntensity=k==1?16.f:k==2?1.5f:0.f;mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=0;
  if(g_rx->CreateMaterial(&mi,&skin[k_])!=REMIXAPI_ERROR_CODE_SUCCESS){Log("decor: material %d refused",k_);if(third){skin[4]=nullptr;continue;}return false;}
 }
 if(frostOn){       // half transparent like the ice on the cars (Film.h). As solid grains it was white dots from a few metres on.
  skin[3]=Film::make(L"VIWinter\\frost_a.dds",L"VIWinter\\frost_e.dds",0x4956364450414e46ull,.40f,.42f);Log("building frost material %d",skin[3]!=nullptr);
 }
 return true;
}
// Slot 4 shares the lamp material. Keeping the circuits separate avoids a
// cell rebuild every time the sky changes or a street comes on at dusk.
// Switched off, a warm white lamp is clear glass, not orange plastic (Lead, 23 Dec). Its colour sits in the mesh; by day the draw takes it out again.
static void glass(remixapi_InstanceInfoBlendEXT& bl){
 const float day=1-sat(ceilf(f.night*16)/16*4);if(day<=0)return;static float was=-1;static DWORD tint=0;bl.isTextureFactorBlend=TRUE;if(was==day){bl.tFactor=tint;return;}was=day;float c[3]={};for(int n=0;n<6;n++)for(int k=0;k<3;k++)c[k]+=powf(PAL[1][n][k],T_rxbulb>.01f?1.05f:.62f)/6;
 const float low=std::max(.02f,std::min(c[0],std::min(c[1],c[2])));float t[3];for(int k=0;k<3;k++)t[k]=1+(std::min(1.f,low/std::max(c[k],.02f)*(k==2?1.f:.97f))-1)*day;bl.tFactor=tint=Frost::col(t[0],t[1],t[2])|0xff000000;
}
struct Built{std::vector<UINT> removed;int id,level;UINT key;std::vector<remixapi_HardcodedVertex> v[7];std::vector<uint32_t> i[7];};
struct Slot{std::vector<UINT> removed;UINT physics=0;BYTE away=0;DWORD since=0;remixapi_MeshHandle h[7]={};int level=-1,asked=-1;UINT key=0,seen=0;};
static std::unordered_map<int,Slot> slots;static std::vector<std::pair<UINT,remixapi_MeshHandle>> grave;
static std::mutex jobM;static std::condition_variable jobC;static std::deque<std::pair<int,int>> jobs;static std::deque<std::unique_ptr<Built>> done;static std::vector<P> jobFallen;static std::vector<UINT> jobCuts;
static P origin(int id){if(id>=BLOCK){auto& k=blocks[id-BLOCK];return {(k.x+.5f)*2*CELL,(k.y+.5f)*2*CELL,k.lo};}const CellRow& c=cells[id];return {(c.x+.5f)*CELL,(c.y+.5f)*CELL,c.lo};}
struct Piece{std::vector<Vert> v;std::vector<WORD> i;};static std::unordered_map<UINT,Piece> pieces;static size_t pieceBytes=0;static Shelf stock;      // worker only
// Under RTX every bulb costs rays, also the ones far smaller than a pixel: from a distance several become one of the same lit area. The grid
// shifts from row to row, so all colours of the chain stay in it.
static void thin(Piece& p,float size,float swell=1,float* had=nullptr){
 const int n=int(p.v.size());std::vector<int> root(n);for(int i=0;i<n;i++)root[i]=i;auto top=[&](int a){while(root[a]!=a){root[a]=root[root[a]];a=root[a];}return a;};
 for(size_t q=0;q+2<p.i.size();q+=3){const int a=top(p.i[q]);root[top(p.i[q+1])]=a;root[top(p.i[q+2])]=a;}
 struct Bulb{P sum={},lo={1e9f,1e9f,1e9f},hi={-1e9f,-1e9f,-1e9f};int n=0,at=-1;bool stay=true;};std::vector<Bulb> all(n);int count=0;float wide=0;
 for(size_t q=0;q+2<p.i.size();q+=3)if(p.v[p.i[q]].l[3]==1){Bulb& b=all[top(p.i[q])];if(b.at<0)b.at=count++;}
 if(!count)return;
 for(int i=0;i<n;i++){Bulb& b=all[top(i)];if(b.at<0)continue;const float* c=p.v[i].p;b.sum=b.sum+P{c[0],c[1],c[2]};b.n++;b.lo={std::min(b.lo.x,c[0]),std::min(b.lo.y,c[1]),std::min(b.lo.z,c[2])};b.hi={std::max(b.hi.x,c[0]),std::max(b.hi.y,c[1]),std::max(b.hi.z,c[2])};}
 for(auto& b:all)if(b.at>=0)wide+=std::max(b.hi.x-b.lo.x,std::max(b.hi.y-b.lo.y,b.hi.z-b.lo.z));wide/=count;if(had)*had=wide;
 const int few=std::min(4,int(size*size/std::max(wide*wide,1e-6f)));if(few<2&&fabsf(swell-1)<.01f)return;const float grow=sqrtf(float(std::max(1,few)))*swell;
 for(auto& b:all)if(b.at>=0)b.stay=few<2||b.at%few==(b.at/few)%few;
 for(int i=0;i<n;i++){Bulb& b=all[top(i)];if(b.at<0||!b.stay)continue;const P m=b.sum*(1.f/b.n);float* c=p.v[i].p;c[0]=m.x+(c[0]-m.x)*grow;c[1]=m.y+(c[1]-m.y)*grow;c[2]=m.z+(c[2]-m.z)*grow;}
 std::vector<WORD> left;left.reserve(p.i.size());for(size_t q=0;q+2<p.i.size();q+=3){const Bulb& b=all[top(p.i[q])];if(b.at<0||b.stay)left.insert(left.end(),{p.i[q],p.i[q+1],p.i[q+2]});}p.i.swap(left);
}
static const Piece& piece(int kind,int level){          // levels 0 to 2 are the file's, 3 is a whole block far away
 auto e=pieces.emplace(UINT(kind*8+level+(T_dthin>.5f?4:0)),Piece{});Piece& p=e.first->second;if(!e.second)return p;
 const Part& t=kinds[kind].part[std::min(level,2)][0];p.v.resize(t.nv);p.i.resize(t.ni);
 if(!stock.fp||fseek(stock.fp,vertAt+long(t.v*sizeof(Vert)),SEEK_SET)||fread(p.v.data(),sizeof(Vert),t.nv,stock.fp)!=t.nv||fseek(stock.fp,faceAt+long(t.i*2),SEEK_SET)||fread(p.i.data(),2,t.ni,stock.fp)!=t.ni)p.i.clear();
 for(auto v:p.i)if(v>=t.nv){p.i.clear();break;}
 if(level&&T_dthin>.5f)thin(p,level==3?.15f:level==2?.075f:.030f,T_rxbulb>.01f?1+(level==1?.7f:1.2f)*T_rxbulb:1.f);else if(!level&&T_rxbulb>.01f)thin(p,1e-4f,1+.25f*T_rxbulb);      // up to 62 m every lamp stays: a garland has twelve to the metre
 pieceBytes+=p.v.size()*sizeof(Vert)+p.i.size()*2;return p;
}
// One lit window for Remix: a small net of points so that curtain and blind have their edge, all of one white spot of the picture.
static void lit(Built& b,const Spot& s,const P& at,const P& ax,const P& ay,const P& az){
 auto fr=[](float x){return x-floorf(x);};const float y=s.seed/255.f,r=fr(y*3.77f),g=fr(y*9.31f),room=(s.pal&7)==7?.40f:.30f+.72f*fr(r*2.7f+g*6.1f),type=(s.pal&7)==7?.9f:fr(r*5.3f+g*2.1f),cw=1-(.26f+.34f*g),low=std::min(.8f,std::max(-.8f,.85f-1.35f*r));const bool tv=fr(g*7.7f+r)<.06f;
 const float X[6]={-1,-cw-.03f,-cw+.03f,cw-.03f,cw+.03f,1},Z[5]={-1,-.6f,low-.03f,low+.03f,1};const int step=b.level>1?1:0;const UINT base=UINT(b.v[2].size());const P m=ay.unit()*-1.f;int nx=0,nz=0;
 for(int j=0;j<5;j++){if(step&&j&&j<4)continue;nz++;nx=0;for(int i=0;i<6;i++){if(step&&i&&i<5)continue;nx++;
  const float x=X[i],z=Z[j],c=type<.42f?(fabsf(x)>cw?.40f:1.f):type<.70f?(z>low?.44f:1.f):type<.80f?.62f:1.f,k=std::min(1.f,(1-.42f*x*x*x*x)*(1-.30f*z*z*z*z)*room*(.62f+.38f*std::min(1.f,(z+1)/1.8f))*c*1.15f);
  remixapi_HardcodedVertex w={};const P p=at+ax*x+az*z;memcpy(w.position,&p,12);memcpy(w.normal,&m,12);if(roomsOn){w.texcoord[0]=4.f/2048;w.texcoord[1]=4.f/1024;}else{w.texcoord[0]=0.390625f;w.texcoord[1]=0.265625f;}
  w.color=tv?Frost::col(k*.52f,k*.70f,k):Frost::col(k,k*(.80f+.13f*g),k*(.54f+.24f*g));b.v[2].push_back(w);}}
 for(int j=0;j+1<nz;j++)for(int i=0;i+1<nx;i++){const UINT a=base+j*nx+i;for(UINT q:{a,a+1,a+nx+1,a,a+nx+1,a+nx})b.i[2].push_back(q);}
}
// A room for Remix: the finished picture of a window (rooms.py rx: 16 of them, taken from 3 m in front with the same shader), laid on the glass so that
// all panes of one window share it. The pane itself is smooth: the street mirrors in it.
static void view(Built& b,const Spot& s,const P& at,const P& ax,const P& ay,const P& az){
 int c=int(s.pitch-16);const int bars=(c>>22)|(s.seed>>5)<<2,thing=c>>19&7,dice=s.seed&31;const float hx=ax.len(),hz=az.len(),dz=(c>>8&63)*.044f,du=((c&255)-128)*.04f,tall=std::max(1.f,(dz+hz)/2.42f),gw=((c>>14&31)*.07f+.1f)/tall;
 const int tile=(s.pal>>3&7)+(thing?8:0);const float flip=dice&1?1.f:-1.f,wide=.80f/std::max(.55f,gw),up=.165f*(3-int(s.pal&7));const UINT base=UINT(b.v[2].size());const P m=ay.unit()*-1.f;const float dim=dice%5?.55f+.45f*fmodf(dice*.37f,1.f):.10f;
 for(int i=0;i<4;i++){const float x=i==1||i==2?1.f:-1.f,z=i>1?1.f:-1.f;remixapi_HardcodedVertex w={};const P p=at+ax*x+az*z;memcpy(w.position,&p,12);memcpy(w.normal,&m,12);
  const float u=.5f+.5f*std::min(1.f,std::max(-1.f,(x*hx+du)/tall*wide*flip/2.1f)),v=.5f-.5f*std::min(1.f,std::max(-1.f,((z*hz+dz)/tall+up-1.35f)/1.411f));w.texcoord[0]=((tile&3)+.004f+.992f*u)*.25f;w.texcoord[1]=((tile>>2)+.008f+.984f*v)*.25f;
  w.color=Frost::col(dim,dim,dim);b.v[2].push_back(w);}
 for(UINT q:{0u,1u,2u,0u,2u,3u})b.i[2].push_back(base+q);
 if(b.level>1)return;       // the window's frame and bars stand 2 cm proud of the glass
 const float* B=SASHES[bars*2];const DWORD paint=Frost::col(sqrtf(B[4]),sqrtf(B[5]),sqrtf(B[6]));const P X=ax.unit(),Y=ay.unit()*-1.f,Z=az.unit();
 auto bar=[&](float x0,float z0,float x1,float z1,float t){     // front and the two long sides
  const bool up_=z1-z0>x1-x0;const P n[3]={Y,up_?X*-1.f:Z*-1.f,up_?X:Z};const P c4[4]={at+X*x0+Z*z0,at+X*x1+Z*z0,at+X*x1+Z*z1,at+X*x0+Z*z1};const int side[2][2]={{up_?3:0,up_?0:1},{up_?1:2,up_?2:3}};
  for(int f_=0;f_<3;f_++){const UINT o=UINT(b.v[0].size());for(int i=0;i<4;i++){remixapi_HardcodedVertex w={};const P p=f_==0?c4[i]+Y*t:c4[side[f_-1][i==1||i==2]]+Y*(i>1?t:0.f);memcpy(w.position,&p,12);memcpy(w.normal,&n[f_],12);w.texcoord[0]=.390625f;w.texcoord[1]=.265625f;w.color=paint;b.v[0].push_back(w);}for(UINT q:{0u,1u,2u,0u,2u,3u})b.i[0].push_back(o+q);}};
 const float w=B[7],h=B[3];bar(-hx,-hz,-hx+w,hz,.03f);bar(hx-w,-hz,hx,hz,.03f);bar(-hx+w,-hz,hx-w,-hz+w,.03f);bar(-hx+w,hz-w,hx-w,hz,.03f);
 for(int i=1;i<int(B[0]);i++){const float x=(2.f*i/B[0]-1)*hx;bar(x-h,-hz+w,x+h,hz-w,.02f);}for(int i=1;i<int(B[1]);i++){const float z=(2.f*i/B[1]-1)*hz;bar(-hx+w,z-h,hx-w,z+h,.02f);}
 if(B[2]>0){const float z=(2*B[2]-1)*hz;bar(-hx+w,z-h*1.5f,hx-w,z+h*1.5f,.025f);}
}
static std::atomic<int> coverStep{0};
static void build(Built& b,const std::vector<P>& gone,const std::vector<UINT>& cuts,int id){
 const int cover=coverStep.load(std::memory_order_relaxed);
 const CellRow& c=cells[id];const P o=origin(b.id);const auto& row=stock.cell(id);
 for(UINT j=0;j<row.size();j++){
  const Spot& s=row[j];if(off(s)||airy(c.first+j)||(b.id>=BLOCK&&s.flags&16))continue;
  if(!cuts.empty()&&std::binary_search(cuts.begin(),cuts.end(),c.first+j)){
   Knock::prepare(s.k(),piece(s.k(),0));b.removed.push_back(c.first+j);continue;
  }
  if(s.flags&2){bool hit=false;for(auto& p:gone){float x=s.x-p.x,y=s.y-p.y;if(x*x+y*y<1.7f&&s.z>p.z-.5f&&s.z<p.z+8)hit=true;}if(hit)continue;}
  P ax,ay,az;basis(s,ax,ay,az);const P at=P{s.x,s.y,s.z+raised(s)}-o;const Piece& t=piece(s.k(),b.level==0&&s.z>c.lo+11?1:b.level);      // upper floors are never as near as the full model needs
  const auto* col=PAL[s.pal&7];
  const int circuit=dayCircuit(s,c.first+j)?1:4;
  const bool trim=finish[s.k()]&&!(s.flags&2);
  const bool half=trim&&s.seed<=((s.pal&7)==5?28:9);
  auto dye=[&](float x){return .91f+.09f*fmodf((s.seed+.5f)*x,1.f);};      // one garland is one green: more than this made every metre another colour
  P tint={dye(.618034f),dye(.414214f),dye(.732051f)};
  if((int(s.k())==roomK&&(s.s<.01f||g_rx))||(int(s.k())==paneK&&g_rx))continue;      // RTX: real rooms (RoomsRtx.h) or, with RealWindows off, the game's own window; never the flat picture again (Deezy, 12-22). The same for the 188 dark panes behind door wreaths: one stood as a black board before an open office door (Snow1174)
  if(int(s.k())==roomK&&roomsOn){view(b,s,at,ax,ay,az);continue;}
  if(int(s.k())==roomK||int(s.k())==paneK){lit(b,s,at,ax,ay,az);continue;}
  if(g_rx&&!strncmp(kinds[s.k()].name,"fr",2)){const float mid[3]={s.x,s.y,s.z};const P out=ay.unit()*-1.f;if(::RealWindows::RoomsRx::glazed(mid,out.x,out.y,ax.len(),az.len()))continue;}      // RTX: that window has our glass, with its own frost
  if(g_rx&&!strncmp(kinds[s.k()].name,"sil",3))continue;      // RTX: no drift on the sill. It is as smooth as ice there and showed the window a second time (Snow1170); the sill has the snow of every other ledge
  static thread_local std::vector<UINT> map;map.assign(t.v.size()*(half?2:1),~0u);const float dim=.45f+.55f*fmodf(s.seed*.0148f,1.f);
  const bool own=b.id<BLOCK&&strings[s.k()]&&T_rxbulb>.01f&&!half;
  for(size_t q=0;q<t.i.size();q++){
   const UINT vi=t.i[q];const Vert& v=t.v[vi];if(own&&v.l[3]==1)continue;      // Strings:: draws them
   const bool snow=v.l[3]==0&&v.n[3]==127;
   if(snow&&!cover)continue;
   // Keep the whole glass in one surface even if it crosses the break.
   const bool failed=half&&v.l[3]==1&&t.v[t.i[q-q%3]].p[0]>=0;
   const int k=v.l[3]==1&&!failed?circuit:v.l[3]==3?2:v.l[3]==5?3:0;
   const int to=k==0&&v.u>=1?5:(k==1||k==4)&&(s.pal&7)==1?6:k;const UINT index=failed?UINT(t.v.size())+vi:vi;
   if(map[index]==~0u){
    remixapi_HardcodedVertex w={};P p=at+ax*v.p[0]+ay*v.p[1]+az*v.p[2],m=(ax*float(v.n[0])+ay*float(v.n[1])+az*float(v.n[2])).unit();
    if(snow)p.z-=(1-cover*.25f)*.023f*s.s;
    memcpy(w.position,&p,12);memcpy(w.normal,&m,12);w.texcoord[0]=to==5?v.u-1:v.u;w.texcoord[1]=v.v;w.color=v.c|0xff000000;
    // Remix draws the snow on the needles from the picture: twigs that face up take the picture of the same twig with snow on it (two of them), under a roof only the topmost
    if(g_rx&&cover&&k==0&&to!=5&&v.v>=.625f&&v.v<.875f&&v.u<.375f&&m.z>(s.pal&8?.90f:b.level?.22f:.55f)){const int was=std::min(2,int(v.u*8+.0001f));w.texcoord[0]+=(.375f+.125f*((v.n[0]^v.n[1])&1))-was*.125f;}
    if(k==0&&failed)w.color=0xff493d32u;
    else if(k==0&&trim&&!snow)w.color=Frost::col((v.c>>16&255)*tint.x/255.f,(v.c>>8&255)*tint.y/255.f,(v.c&255)*tint.z/255.f);
    if(k==1||k==4){auto* r=col[trim&&v.l[1]<6?(v.l[1]+s.seed)%6:v.l[1]&7];const float g=powf((v.c>>8&255)/255.f,.62f);const float deep=T_rxbulb>.01f?1.05f:.62f;w.color=Frost::col(powf(r[0],deep)*g,powf(r[1],deep)*g,powf(r[2],deep)*g);}
    else if(k==2)w.color=Frost::col(dim,dim*.93f,dim*.80f);
    else if(k==3){
     auto fr=[](float x){return x-floorf(x);};const float y=s.seed/255.f,r1=fr(y*17.31f),r2=fr(y*41.7f),r3=fr(y*7.13f)*6.283f,hx=ax.len(),hz=az.len(),q=(.65f+.6f*r1)*std::min(1.f,std::min(hx,hz)/.34f),mx=v.p[0]*hx+v.u*q,mz=v.p[2]*hz+v.v*q;
     p=at+ax*(mx/hx)+az*(mz/hz);m=ay.unit()*-1.f;memcpy(w.position,&p,12);memcpy(w.normal,&m,12);
     const float us=(.88f+.25f*r2)/.6f,ux=mx*us,uz=mz*us;w.texcoord[0]=(ux*cosf(r3)-uz*sinf(r3))*(r1>.5f?1.f:-1.f)+r1*5;w.texcoord[1]=ux*sinf(r3)+uz*cosf(r3)+r2*5;
     const float wx=mx*4+r1*31,wz=mz*4+fr(y*7.13f)*31,wave=sinf(wx+1.7f*sinf(wz*.7f))*.5f+sinf(wz*1.9f+wx*.6f)*.3f;float g=std::min(1.f,(v.c>>16&255)/255.f*(.72f+.5f*r2));g=std::min(1.f,std::max(0.f,g+wave*.55f*g*(1-g)));
     g=std::max(0.f,g-.11f)*1.12f*(.50f+.60f*fr(y*91.3f));      // clear glass in the middle, frost only in from the frame, every window its own amount (Deezy 12-22: far too much)
     const float ice=std::min(1.f,g*1.15f)*std::min(1.f,g*8);w.color=Film::tint(1,ice);
    }
    map[index]=UINT(b.v[to].size());b.v[to].push_back(w);
   }
   b.i[to].push_back(map[index]);
  }
 }
}
static void worker(){Short::guard("decorations",[]{
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 for(;;){
  std::pair<int,int> j;std::vector<P> gone;std::vector<UINT> cuts;{std::unique_lock<std::mutex> l(jobM);jobC.wait(l,[]{return !jobs.empty();});j=jobs.front();jobs.pop_front();gone=jobFallen;cuts=jobCuts;}
  for(;;)try{
  auto b=std::make_unique<Built>();b->id=j.first;b->level=j.second;if(j.first>=BLOCK)for(int id:blocks[j.first-BLOCK].in)build(*b,gone,cuts,id);else build(*b,gone,cuts,j.first);
  if(pieceBytes>4u<<20){std::unordered_map<UINT,Piece>().swap(pieces);pieceBytes=0;}
  std::lock_guard<std::mutex> l(jobM);done.push_back(std::move(b));break;
  }catch(const std::bad_alloc&){std::unordered_map<UINT,Piece>().swap(pieces);pieceBytes=0;Short::hit("decorations");}
 }
});}
static void lamps(){
 // the bigger pieces near the camera light their surroundings
 if(!g_rx->CreateLight||!g_rx->DrawLightInstance||!g_rx->DestroyLight)return;
 struct L{UINT id;remixapi_LightHandle h;UINT seen;};static std::vector<L> pool;struct N{float d;UINT id;Spot s;};static std::vector<N> near_;static P at={1e9f,0,0};static UINT step=0;static bool dark=false;
 dark=f.night>(dark?.08f:.14f);const size_t most=size_t(fabsf(T_dlit));      // by day they show nothing and cost the same. A negative number is the old way, for measuring
 if((!dark&&T_dlit>=0)||(int(T_dec)&1)||!most){near_.clear();at.x=1e9f;}
 else if((at-f.cam).len()>2.f||++step>120){
  at=f.cam;step=0;near_.clear();
  for(size_t i=0;i<cells.size();i++){const CellRow& c=cells[i];if(fabsf((c.x+.5f)*CELL-f.cam.x)>70||cellDist(c)>46)continue;const auto& row=shelf.cell(int(i));for(UINT j=0;j<row.size();j++){auto& s=row[j];if(!(s.flags&8)||off(s)||hidden(s)||Knock::torn(c.first+j)||airy(c.first+j))continue;P v=P{s.x,s.y,s.z}-f.cam;float dd=v.dot(v);if(dd<46*46)near_.push_back({dd,c.first+j,s});}}
  std::sort(near_.begin(),near_.end(),[](const N& a,const N& b){return a.d<b.d;});
  if(T_dlit>0){size_t n=0;for(size_t i=0;i<near_.size()&&n<most;i++){bool taken=false;for(size_t j=0;j<n;j++){const float x=near_[i].s.x-near_[j].s.x,y=near_[i].s.y-near_[j].s.y;if(x*x+y*y<3.2f*3.2f)taken=true;}if(!taken)near_[n++]=near_[i];}near_.resize(n);}      // star, wreath and garland of one post are one light
  else if(near_.size()>most)near_.resize(most);
 }
 for(auto& e:near_){
  if(Knock::torn(e.id))continue;
  L* hit=nullptr;for(auto& l:pool)if(l.id==e.id)hit=&l;
  if(!hit){
   const Spot& s=e.s;P x,y,z;basis(s,x,y,z);P p=P{s.x,s.y,s.z}-y*(.45f/std::max(s.s,.1f));if(!strncmp(kinds[s.k()].name,"tw",2))p=P{s.x,s.y,s.z+2.9f};float ball=.22f;
   // on the ground the ball would cut into the snow, and the snow inside it burns out to a white disc
   if(lies[s.k()]){const bool candle=!strncmp(kinds[s.k()].name,"lant",4);p=P{s.x,s.y,s.z+raised(s)+(candle?.34f:.95f)}-y*((candle?.22f:.5f)/std::max(s.s,.1f));if(candle)ball=.10f;}
   float r=0,g=0,b=0;const int hue=int(s.k())==roomK?1:s.pal&7;for(int k=0;k<6;k++){r+=PAL[hue][k][0];g+=PAL[hue][k][1];b+=PAL[hue][k][2];}
   remixapi_LightInfoSphereEXT q={};q.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO_SPHERE_EXT;q.position={p.x,p.y,p.z};q.radius=ball;q.volumetricRadianceScale=.05f;
   remixapi_LightInfo li={};li.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO;li.pNext=&q;li.hash=0x4956364C00000000ull+e.id;const bool star=!strncmp(kinds[s.k()].name,"st0",3);const float k=(.35f+.65f*f.night)*(star?1.85f:1.15f)*(.22f/ball)*(.22f/ball);      // the star is the brightest thing on a post
   li.radiance={r*k,g*k,b*k};li.isDynamic=1;
   L n={e.id,nullptr,tick};if(g_rx->CreateLight(&li,&n.h)!=REMIXAPI_ERROR_CODE_SUCCESS||!n.h)continue;pool.push_back(n);hit=&pool.back();
  }
  hit->seen=tick;g_rx->DrawLightInstance(hit->h);
 }
 for(size_t i=0;i<pool.size();)if(tick-pool[i].seen>30){g_rx->DestroyLight(pool[i].h);pool[i]=pool.back();pool.pop_back();}else i++;
}
static void dress(int slot,remixapi_InstanceInfoBlendEXT& bl,remixapi_InstanceInfoD3DOverridesEXT& ov){
   const int k=face(slot);
   bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestEnabled=k!=1&&k!=3&&!(int(T_dec)&32);bl.alphaTestCompareOp=k!=1&&k!=3?4:7;bl.alphaTestReferenceValue=102;bl.alphaBlendEnabled=k==3;
   bl.srcColorBlendFactor=k==3?6:1;bl.dstColorBlendFactor=k==3?7:0;bl.srcAlphaBlendFactor=1;bl.dstAlphaBlendFactor=0;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;if(k==0)NightTint::on(bl);if(slot==6)glass(bl);          // snow on the greens like the street's
   if(k){ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;ov.modifierFlags=1;const float dark=ceilf(f.night*16)/16;ov.emissiveScale=k==3?Film::T_ice*Film::day():(k==1?(.095f*overcast*(slot==1?1.f:0.f)*(1-sat(f.night*12))+dark):roomsOn?.03f+.97f*dark:.55f+.45f*dark)*std::min(1.f,f.decor);bl.pNext=&ov;}
}
// The lamps of the strings (tw, cord, c9s) under RTX. In the mesh of their cell they had one size for 48 m: 2 cm at 40 m are half a pixel, the trees along the
// pavement stood dark. Remix takes no shader of ours, so every string gets a mesh of its lamps, shared by all strings of its kind and colours, in sizes a
// quarter apart, by its own distance: about two pixels from 12 m on, with 2 m between growing and shrinking. Nothing is built anew for it, and Keep.h
// replays what stands still. Blocks beyond 64 m have their lamps in their own mesh, as before.
namespace Strings {
struct One{Spot s;UINT id;int n=-1;BYTE slot=1;};struct Mesh{remixapi_MeshHandle h=nullptr;UINT seen=0;};
static std::unordered_map<int,std::vector<One>> rows;static std::unordered_map<UINT,Mesh> made;static float base[KINDS]={};static UINT serial=0,turn_=0;static int left=0;static FILE* fp=nullptr;
static bool read(int kind,int level,Piece& p){
 const Part& t=kinds[kind].part[level][0];p.v.resize(t.nv);p.i.resize(t.ni);if(!fp)fp=open("decor2.bin");
 if(!fp||fseek(fp,vertAt+long(t.v*sizeof(Vert)),SEEK_SET)||fread(p.v.data(),sizeof(Vert),t.nv,fp)!=t.nv||fseek(fp,faceAt+long(t.i*2),SEEK_SET)||fread(p.i.data(),2,t.ni,fp)!=t.ni)return false;
 for(auto v:p.i)if(v>=t.nv)return false;return true;
}
static float width(int kind){float& w=base[kind];if(!w){Piece p;w=.025f;if(read(kind,0,p)){float had=0;thin(p,1e-4f,1,&had);if(had>.002f)w=had*1.25f;}}return w;}
static int size(int kind,float d){const float w=width(kind);return std::min(8,std::max(0,int(ceilf(logf(std::max(.001f,d*.0017f)/w)/.2231436f-.5f))));}
static UINT name(const Spot& s,int n){const bool trim=finish[s.k()]&&!(s.flags&2);return UINT(s.k())<<10|UINT(s.pal&7)<<7|UINT(trim?s.seed%6:7)<<4|UINT(n);}
static Mesh* mesh(const Spot& s,int n){
 auto f_=made.find(name(s,n));if(f_!=made.end()){f_->second.seen=turn_;return f_->second.h?&f_->second:nullptr;}
 if(left<=0||!skin[1])return nullptr;left--;Mesh& m=made[name(s,n)];m.seen=turn_;const int level=n<2?0:1;Piece p;if(!read(s.k(),level,p))return nullptr;
 float had=0;thin(p,1e-4f,1,&had);if(had<=0)return nullptr;thin(p,1e-4f,width(s.k())*powf(1.25f,float(n))*(level?1.12f:1.f)/had);          // four corners cover less than a round one
 const bool trim=finish[s.k()]&&!(s.flags&2);const auto* col=PAL[s.pal&7];const float deep=1.05f;std::vector<UINT> map(p.v.size(),~0u);std::vector<remixapi_HardcodedVertex> g;std::vector<uint32_t> ix;
 for(auto vi:p.i){const Vert& v=p.v[vi];if(v.l[3]!=1)continue;
  if(map[vi]==~0u){remixapi_HardcodedVertex w={};const P q=P{float(v.n[0]),float(v.n[1]),float(v.n[2])}.unit();memcpy(w.position,v.p,12);memcpy(w.normal,&q,12);w.texcoord[0]=v.u;w.texcoord[1]=v.v;
   auto* r=col[trim&&v.l[1]<6?(v.l[1]+s.seed)%6:v.l[1]&7];const float k=powf((v.c>>8&255)/255.f,.62f);w.color=Frost::col(powf(r[0],deep)*k,powf(r[1],deep)*k,powf(r[2],deep)*k);map[vi]=UINT(g.size());g.push_back(w);}
  ix.push_back(map[vi]);}
 if(ix.empty())return nullptr;
 remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=g.data();t.vertices_count=g.size();t.indices_values=ix.data();t.indices_count=ix.size();t.material=skin[1];
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365b00000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&t;
 if(g_rx->CreateMesh(&me,&m.h)!=REMIXAPI_ERROR_CODE_SUCCESS)m.h=nullptr;return m.h?&m:nullptr;
}
static void begin(){turn_++;left=2;if((turn_&63)==0)for(auto i=made.begin();i!=made.end();)if(turn_-i->second.seen>600){if(i->second.h)grave.push_back({tick,i->second.h});i=made.erase(i);}else ++i;}
static void draw(int id,const std::vector<UINT>& cut){
 auto f_=rows.find(id);if(f_==rows.end()){auto& r=rows[id];const CellRow& c=cells[id];const auto& all=shelf.cell(id);for(UINT j=0;j<all.size();j++){const Spot& s=all[j];if(!strings[s.k()])continue;if(finish[s.k()]&&!(s.flags&2)&&s.seed<=((s.pal&7)==5?28:9))continue;One o;o.s=s;o.id=c.first+j;o.slot=(s.pal&7)==1?6:dayCircuit(s,o.id)?1:4;r.push_back(o);}f_=rows.find(id);}
 for(auto& o:f_->second){const Spot& s=o.s;if(off(s)||airy(o.id)||(!cut.empty()&&std::find(cut.begin(),cut.end(),o.id)!=cut.end()))continue;
  if(s.flags&2){bool hit=false;for(auto& p:fallen){const float x=s.x-p.x,y=s.y-p.y;if(x*x+y*y<1.7f&&s.z>p.z-.5f&&s.z<p.z+8)hit=true;}if(hit)continue;}
  const float d=(P{s.x,s.y,s.z}-f.cam).len();const int lo=size(s.k(),d-1),hi=size(s.k(),d+1);const int n=o.n<0?size(s.k(),d):std::min(hi,std::max(lo,o.n));Mesh* m=mesh(s,n);if(m)o.n=n;else if(o.n>=0)m=mesh(s,o.n);if(!m)continue;
  remixapi_InstanceInfoBlendEXT bl={};remixapi_InstanceInfoD3DOverridesEXT ov={};dress(o.slot,bl,ov);remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=m->h;ob.doubleSided=TRUE;
  P x,y,z;basis(s,x,y,z);auto& t=ob.transform.matrix;t[0][0]=x.x;t[1][0]=x.y;t[2][0]=x.z;t[0][1]=y.x;t[1][1]=y.y;t[2][1]=y.z;t[0][2]=z.x;t[1][2]=z.y;t[2][2]=z.z;t[0][3]=s.x;t[1][3]=s.y;t[2][3]=s.z+raised(s);
  Keep::now=true;if(!Keep::put(ob,bl,ov.sType?&ov:nullptr)){g_rx->DrawInstance(&ob);sent++;}Keep::now=false;draws++;}
}
}
static void trace(){
 deco=f.decor>0;showFigures=T_fig>.5f;if(!ready||(!deco&&!frostOn)||!skins())return;
 const double t0=nowMs();tick++;Standing::step();posts();static bool started=false;if(!started){started=true;std::thread(worker).detach();}
 for(size_t i=0;i<grave.size();)if(tick-grave[i].first>4){g_rx->DestroyMesh(grave[i].second);grave[i]=grave.back();grave.pop_back();}else i++;
 std::unique_ptr<Built> b;{std::lock_guard<std::mutex> l(jobM);jobFallen=fallen;static UINT cutAt=0;if(cutAt!=Knock::epoch){cutAt=Knock::epoch;jobCuts.clear();Knock::cuts(jobCuts);std::sort(jobCuts.begin(),jobCuts.end());}if(!done.empty()){b=std::move(done.front());done.pop_front();}}
 if(b){
  Slot& s=slots[b->id];static UINT serial=0;
  if(s.asked==b->level){
   for(auto& h:s.h)if(h){grave.push_back({tick,h});h=nullptr;}
   for(int k=0;k<7;k++)if(!b->i[k].empty()&&skin[coat(k)]){
    remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=b->v[k].data();t.vertices_count=b->v[k].size();t.indices_values=b->i[k].data();t.indices_count=b->i[k].size();t.material=skin[coat(k)];
    remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956364400000000ull+0x80000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&t;
    if(g_rx->CreateMesh(&me,&s.h[k])!=REMIXAPI_ERROR_CODE_SUCCESS)s.h[k]=nullptr;
   }
   s.removed.swap(b->removed);s.level=b->level;builds++;
  }
 }
 // One Remix thread carries every instance, so few and big ones: 96 m blocks of the far level, single cells only near the camera, and
 // nothing behind the camera beyond 24 m.
 if(blocks.empty()){std::unordered_map<long long,int> at;for(size_t i=0;i<cells.size();i++){const CellRow& c=cells[i];const int x=c.x>>1,y=c.y>>1;auto k=at.emplace((long long)x<<32|UINT(y),int(blocks.size()));if(k.second){blocks.push_back({});blocks.back().x=x;blocks.back().y=y;}Block& q=blocks[k.first->second];q.in.push_back(int(i));q.lo=std::min(q.lo,c.lo);q.hi=std::max(q.hi,c.hi);}}
 const int cover=int(sat((Snow::amount-.008f)*9)*4+.5f);
 coverStep.store(cover,std::memory_order_relaxed);
 Strings::begin();
 int asks=0;struct Turn{float d;int id,want;UINT key;bool show;};static std::vector<Turn> order;order.clear();static std::vector<unsigned char> joined;joined.resize(blocks.size());
 for(size_t i=0;i<blocks.size();i++){
  Block& q=blocks[i];const float cx=(q.x+.5f)*2*CELL-f.cam.x,cy=(q.y+.5f)*2*CELL-f.cam.y;if(fabsf(cx)>270||fabsf(cy)>270){joined[i]=0;continue;}
  const float dx=std::max(0.f,fabsf(cx)-CELL),dy=std::max(0.f,fabsf(cy)-CELL),dz=std::max(0.f,std::max(q.lo-f.cam.z,f.cam.z-q.hi)),dd=sqrtf(dx*dx+dy*dy+dz*dz);if(dd>210){joined[i]=0;continue;}
  joined[i]=dd>(joined[i]?64.f:72.f);
  const P v=P{cx,cy,.5f*(q.lo+q.hi)-f.cam.z};const float r=.5f*sqrtf(8*CELL*CELL+(q.hi-q.lo)*(q.hi-q.lo))+2,front=v.dot(f.dir);const bool seen=front>-r&&fabsf(v.dot(right))<r*1.8f+1.5f*std::max(front,0.f);
  bool whole=false;
  if(joined[i]){UINT key=0;for(int c:q.in)key=key*1000003u^stateKey(c);auto have=slots.find(BLOCK+int(i));whole=have!=slots.end()&&have->second.level==3;order.push_back({dd,BLOCK+int(i),3,key,seen});}
  if(whole)continue;                                                    // until the block is built its cells stay
  for(int c:q.in){const float cd=cellDist(cells[c]);if(joined[i]&&!slots.count(c))continue;order.push_back({cd,c,cd<T_dnear?0:cd<T_dmid?1:2,stateKey(c)^(UINT(cover)*7919u),cd<24||cellSeen(cells[c])});}
 }
 std::sort(order.begin(),order.end(),[](const Turn& a,const Turn& b){return a.d<b.d;});
 static float thinned=1;if(thinned!=T_dthin){thinned=T_dthin;for(auto& q:slots)q.second.asked=-1;}
 const float limit[4]={T_dfar,f.night>.14f?1e9f:T_dday,f.night>.14f?1e9f:T_dday,48};
 Knock::uploadOne();
 for(auto& e:order){
  Slot& s=slots[e.id];s.seen=tick;const float dd=e.d;int want=e.want;
  if(e.id<BLOCK&&s.level>=0&&want>s.level&&dd<(s.level==0?T_dnear+8:T_dmid+10))want=s.level;      // no flipping at a border
  UINT rev=0;if(e.id<BLOCK)rev=Knock::revision(e.id);else for(auto id:blocks[e.id-BLOCK].in)rev=std::max(rev,Knock::revision(id));
  if((s.physics!=rev||s.asked!=want||(s.key!=e.key&&Standing::now-s.since>1500))&&asks<2){std::lock_guard<std::mutex> l(jobM);if(jobs.size()<6){if(s.physics!=rev)jobs.push_front({e.id,want});else jobs.push_back({e.id,want});s.physics=rev;jobC.notify_one();s.asked=want;s.key=e.key;s.since=Standing::now;asks++;}}
  if(!s.removed.empty())Knock::draw(s.removed);
  if(!e.show)continue;const P at=origin(e.id);
  for(int slot=0;slot<7;slot++)if(s.h[slot]){
   const int k=face(slot);
   if(!deco&&k!=3)continue; // hide immediately while old cells retire
   if(dd>limit[k]-(s.away>>k&1?6:0)){s.away|=1<<k;continue;}s.away&=~(1<<k);          // greens and snow thinner than two pixels, bulbs in daylight
   if(int(T_dec)>>(k+1)&1)continue;   // test runs: what each kind costs
   remixapi_InstanceInfoBlendEXT bl={};remixapi_InstanceInfoD3DOverridesEXT ov={};dress(slot,bl,ov);
   remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=s.h[slot];ob.doubleSided=TRUE;
   auto& t=ob.transform.matrix;t[0][0]=t[1][1]=t[2][2]=1;t[0][3]=at.x;t[1][3]=at.y;t[2][3]=at.z;Keep::now=true;if(!Keep::put(ob,bl,ov.sType?&ov:nullptr)){g_rx->DrawInstance(&ob);sent++;}Keep::now=false;draws++;
  }
  if(e.id<BLOCK&&s.level>=0&&T_rxbulb>.01f&&T_strings>.5f&&deco&&dd<=limit[1]-3&&!(int(T_dec)>>2&1))Strings::draw(e.id,s.removed);
  drawnInst+=e.id>=BLOCK?0:int(cells[e.id].count);drawnCells++;
 }
 if((tick&63)==0)for(auto it=slots.begin();it!=slots.end();)if(tick-it->second.seen>600){for(auto h:it->second.h)if(h)grave.push_back({tick,h});it=slots.erase(it);}else ++it;
 lamps();frames++;spent+=nowMs()-t0;
}
}
