// Real rooms behind the painted windows, in the game: the standard renderer. (RealWindows.h has the shader, tools/rooms makes the data.)
// RealWindows\windows.bin says for about two thousand wall pictures where glass is and which window a place belongs to; a picture is recognised by the first 4096 bytes
// the game uploads. When the game draws with such a picture and one of its wall shaders, the same draw goes out with the twin of that shader: 8 calls instead of 1.
// Nothing of the game's is written to, nothing is drawn twice. RealWindows\RealWindows.ini: Enabled = 0 leaves everything as the game has it (nothing is loaded, nothing hooked).
#include "RealWindows.h"
#define RM_RAW(d) Raw::of(d)
#define RM_DIPB(d,base,nv,first,tris) DIP_og(d,D3DPT_TRIANGLELIST,base,0,nv,first,tris)
#define RM_TEX(d,s,t) SetTexture_og(d,s,t)
#define RM_VC(d,r,p,n) SetVSCF_og(d,r,p,n)
#define RM_DIP(d,nv,first,tris) DIP_og(d,D3DPT_TRIANGLELIST,0,0,nv,first,tris)
#include "RoomMesh.h"
#include "RoomLit.h"
#include "Homes.h"
namespace RealWindows {
struct Live{IDirect3DTexture9 *mask,*map;DWORD used;};
static std::vector<Live> live;static std::string dir;
static int interiors=1,pixels=12,iniPixels=12,requested=-1;static float lampK=.30f,glassK=1,iniGlass=1;static bool wanted=false;static volatile LONG built=0;static DWORD tuneAt=0;
// --- pictures: which upload is which. One slot per address ever used by a wall-sized picture; a new upload at the same address writes the slot anew.
static const unsigned SLOTS=65536;struct Slot{void* volatile t;volatile int r;};static Slot* slot=nullptr;static volatile LONG spin=0,uploads=0,hits=0;
struct Held{IDirect3DTexture9* t;BYTE* bits;DWORD bytes;WORD w,h;DWORD all;};static Held held[32]={};static int turn=0;
struct Twin{int r;DWORD mid;};static std::vector<Twin> twins;                                             // twins.txt: a window and the same window bricked up start with the same bytes: the middle of the picture decides
static bool ours(int r,const Held& a){bool known=false;for(auto& t:twins)if(t.r==r){if(crc(a.bits+a.all/2,4096)==t.mid)return true;known=true;}return !known;}
static void lock(){while(InterlockedCompareExchange(&spin,1,0)!=0)YieldProcessor();}static void unlock(){InterlockedExchange(&spin,0);}
static void note(void* t,int r){unsigned i=(unsigned(size_t(t))>>4)*2654435761u>>16;for(int k=0;k<200;k++,i=(i+1)&(SLOTS-1)){if(slot[i].t==t){slot[i].r=r;return;}if(!slot[i].t){if(r<0&&k>40)return;slot[i].r=r;slot[i].t=t;return;}}}
static int find(void* t){unsigned i=(unsigned(size_t(t))>>4)*2654435761u>>16;for(int k=0;k<200&&slot[i].t;k++,i=(i+1)&(SLOTS-1))if(slot[i].t==t)return slot[i].r;return -2;}
static void taken(IDirect3DTexture9* t,UINT lv,const D3DLOCKED_RECT* lr,const RECT* rc,DWORD flags){
 if(!wanted||lv||rc||!lr||!lr->pBits||flags&D3DLOCK_READONLY)return;D3DSURFACE_DESC d;if(FAILED(t->GetLevelDesc(0,&d))||d.Width<32||d.Height<32)return;
 const bool one=d.Format==D3DFMT_DXT1;if(!one&&d.Format!=D3DFMT_DXT3&&d.Format!=D3DFMT_DXT5)return;const DWORD row=d.Width/4*(one?8:16),n=row*(d.Height/4);if(lr->Pitch!=LONG(row)||n<4096)return;
 lock();held[turn]={t,(BYTE*)lr->pBits,4096,WORD(d.Width),WORD(d.Height),n};turn=(turn+1)%32;unlock();
}
static void given(IDirect3DTexture9* t,UINT lv){
 if(!wanted||lv)return;Held a={};lock();for(auto& h:held)if(h.t==t){a=h;h={};break;}unlock();if(!a.bits)return;
 int r=-1;__try{r=which(crc(a.bits,a.bytes),a.w,a.h);if(r>=0&&a.all>=8192&&!ours(r,a))r=-1;}__except(EXCEPTION_EXECUTE_HANDLER){}
 lock();note(t,r);unlock();InterlockedIncrement(&uploads);if(r>=0)InterlockedIncrement(&hits);
}
// the game writes into a copy in main memory and has it sent to the picture it draws with (UpdateTexture): the number goes along
static volatile LONG sent=0;
static void moved(IDirect3DBaseTexture9* a,IDirect3DBaseTexture9* b){if(!wanted||!a||!b)return;lock();const int r=find(a);note(b,r<0?-1:r);unlock();if(r>=0)InterlockedIncrement(&sent);}
// --- shaders: every wall shader the game (or FusionFix) has as a file, with its twin; made once, away from the game's threads
struct Code{std::vector<DWORD> was,now;bool ps,lit;int spare;};static std::vector<Code> code;
static std::vector<std::string> slim;static int refused=0;       // the room part once more with fewer temporaries: a wall shader has 32 for itself and us (RW4B: one too many, and no lit window had a room)
static void shaders(const std::string& path,bool lit,const std::vector<std::string>& ours){
 FILE* f=fopen(path.c_str(),"rb");if(!f)return;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<BYTE> b(n>0?n:0);const bool ok=n>0&&fread(b.data(),1,n,f)==size_t(n);fclose(f);if(!ok)return;int np=0;
 for(long i=0;i+16<n;i++){
  if(b[i]!=0||b[i+1]!=3||(b[i+2]!=0xff&&b[i+2]!=0xfe)||b[i+3]!=0xff)continue;const bool ps=b[i+2]==0xff;
  std::vector<DWORD> d;bool end=false;long at=i;auto take=[&](size_t k){while(k--&&at+4<=n){DWORD v;memcpy(&v,&b[at],4);d.push_back(v);at+=4;}};
  take(1);while(at+4<=n&&d.size()<6000){DWORD t;memcpy(&t,&b[at],4);const DWORD op=t&0xffff;if(t==0x0000ffff){take(1);end=true;break;}if(op==0xfffe)take(1+((t>>16)&0x7fff));else if(op>96&&op!=0xfffd)break;else take(1+((t>>24)&15));}
  if(!end)continue;i=at-1;const int k=ps?np++:0;
  if(ps&&lit&&k>1)continue;                                                       // a lit piece in front of the wall: the first two; the others are for mirrors and depth
  bool have=false;for(auto& c:code)if(c.was==d){have=true;break;}if(have)continue;
  if(ps&&!lit){bool g=false;for(auto& l:lines(d.data(),d.size()*4))if(l.find("oC2")!=std::string::npos){g=true;break;}if(!g)continue;}      // walls: the pass that writes colour, normal and gloss
  int spare=0;ID3DBlob* t=ps?twinPixel(d.data(),d.size()*4,ours,&spare):twinVertex(d.data(),d.size()*4);if(!t&&ps)t=twinPixel(d.data(),d.size()*4,slim,&spare);if(!t){if(ps)refused++;continue;}
  Code c;c.spare=spare;c.ps=ps;c.lit=lit;c.now.assign((DWORD*)t->GetBufferPointer(),(DWORD*)((BYTE*)t->GetBufferPointer()+t->GetBufferSize()));t->Release();c.was.swap(d);code.push_back(std::move(c));
 }
}
// a shader the files do not have (another FusionFix, one of ours) gets its twin from what the game has bound; made by the same thread
struct Ask{std::vector<DWORD> was,now;bool ps,lit;int spare;volatile LONG done;};static std::vector<Ask*> asks;static volatile LONG askN=0;static HANDLE askGo=nullptr;
static DWORD WINAPI build(void*){Frost::Short::guard("window shaders",[]()->DWORD{
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);const DWORD t0=GetTickCount();
 HMODULE m=LoadLibraryA("d3dcompiler_47.dll");auto comp=m?(decltype(&D3DCompile))GetProcAddress(m,"D3DCompile"):nullptr;ID3DBlob *c=nullptr,*e=nullptr;
 if(!comp||FAILED(comp(pixel,strlen(pixel),"room",nullptr,nullptr,"main","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&c,&e))){Log("real windows: shader part %s",e?(char*)e->GetBufferPointer():"not compiled");InterlockedExchange(&built,-1);return 0;}
 const auto ours=lines(c->GetBufferPointer(),c->GetBufferSize());c->Release();c=nullptr;if(SUCCEEDED(comp(pixel,strlen(pixel),"room",nullptr,nullptr,"main","ps_3_0",0,0,&c,&e))&&c){slim=lines(c->GetBufferPointer(),c->GetBufferSize());c->Release();}if(!Mesh::compile(comp))Log("real windows: the shader of the near rooms was refused");
 for(const char* root:{"common\\shaders\\","update\\common\\shaders\\"}){WIN32_FIND_DATAA w;HANDLE h=FindFirstFileA((std::string(root)+"win32_30*").c_str(),&w);if(h==INVALID_HANDLE_VALUE)continue;
  do if(w.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)for(const char* n:{"gta_default","gta_spec","gta_normal","gta_normal_spec","gta_emissivenight","gta_emissive","gta_emissivestrong","rage_default"})shaders(std::string(root)+w.cFileName+"\\"+n+".fxc",n[4]=='e',ours);while(FindNextFileA(h,&w));FindClose(h);}
 int np=0;for(auto& k:code)np+=k.ps;Log("real windows: %d pixel and %d vertex shaders have a twin, %d pixel shaders refused, %lu ms",np,int(code.size())-np,refused,GetTickCount()-t0);InterlockedExchange(&built,1);
 for(LONG at=0;;){WaitForSingleObject(askGo,INFINITE);while(at<askN){Ask* k=asks[at++];const auto L=lines(k->was.data(),k->was.size()*4);bool gloss=false,more=false,first=false;for(auto& l:L){if(l.find("oC2")!=std::string::npos)gloss=true;if(l.find("oC1")!=std::string::npos)more=true;}
   if(k->ps&&!gloss&&more){k->done=1;continue;}k->lit=k->ps&&!gloss;ID3DBlob* t=k->ps?twinPixel(k->was.data(),k->was.size()*4,ours,&k->spare):twinVertex(k->was.data(),k->was.size()*4);if(!t&&k->ps)t=twinPixel(k->was.data(),k->was.size()*4,slim,&k->spare);if(t){k->now.assign((DWORD*)t->GetBufferPointer(),(DWORD*)((BYTE*)t->GetBufferPointer()+t->GetBufferSize()));t->Release();}
   Log("real windows: a %s shader of %u words that no file has: %s",k->ps?"pixel":"vertex",unsigned(k->was.size()),t?"twin made":"no twin");InterlockedExchange(&k->done,1);}}
 return 0;});InterlockedCompareExchange(&built,-1,0);return 0;}
struct Pair{void* from;IUnknown* to;bool lit;Ask* ask;int spare;};static Pair ps[1024]={},vs[1024]={};static int nps=0,nvs=0;
template<class T,class F> static Pair* twin(Pair* tab,int& n,T* p,bool isPs,F make){
 unsigned i=(unsigned(size_t(p))>>4)*2654435761u>>22;while(tab[i].from&&tab[i].from!=p)i=(i+1)&1023;if(tab[i].from){Ask* k=tab[i].ask;if(k&&k->done){if(!k->now.empty()){tab[i].to=make(k->now.data());tab[i].lit=k->lit;tab[i].spare=k->spare;}tab[i].ask=nullptr;}return &tab[i];}if(n>900)return nullptr;
 n++;tab[i].from=p;p->AddRef();UINT len=0;if(FAILED(p->GetFunction(nullptr,&len))||len<64||len>65536)return &tab[i];std::vector<DWORD> b(len/4);if(FAILED(p->GetFunction(b.data(),&len)))return &tab[i];
 for(auto& c:code)if(c.ps==isPs&&c.was==b){tab[i].to=make(c.now.data());tab[i].lit=c.lit;tab[i].spare=c.spare;return &tab[i];}
 if(askN<500){Ask* k=new Ask();k->was.swap(b);k->ps=isPs;asks[askN]=k;tab[i].ask=k;InterlockedIncrement(&askN);SetEvent(askGo);}return &tab[i];
}
// --- the rooms: sheets of six (tools/rooms/packfar.py): NAME.dds (DXT5 4096 x 6144: colours, under them the lights small, day, extra, main), NAME_deep.raw (distances, G16R16 1024 x 512).
// far0 is what homes and offices show, shop0.. what shops show. Read when a wall near by wants it, in strips of 1 MB by a thread, to the card one strip a frame; 25 s without a use and it goes. On the card only.
// Beside them the same rooms as geometry (RoomMesh.h), once finished ones exist.
enum{SEEN,DEEP};enum{LAYERS,DISTANCES,COLOURS,LIGHTS,CLOTHS,CLOTHLIGHT,MESH};struct Sort{UINT W,H,rows,block,lv;D3DFORMAT fm;};static const Sort sorts[6]={{4096,6144,256,16,7,D3DFMT_DXT5},{1024,512,256,0,1,D3DFMT_G16R16},{2048,2048,256,8,8,D3DFMT_DXT1},{1024,1024,256,16,8,D3DFMT_DXT5},{1024,1024,256,16,7,D3DFMT_DXT5},{512,512,256,16,6,D3DFMT_DXT5}};
struct Sheet{std::string file;IDirect3DTexture9* t;UINT W,H,lv,at;DWORD used;bool ready,bad;int sort;Mesh::Geo* geo;};struct Set{Sheet s[2];};static std::vector<Set> sets[2];      // homes and offices, shops
struct Solid{Sheet s[3];Mesh::Geo g;};static std::vector<Solid*> solids;static Solid* cloth=nullptr;      // finished rooms as geometry, in the order of rooms.txt, and the curtains: surface colour, light, points
static Sheet* loading=nullptr;static IDirect3DSurface9* strip[6]={};static std::vector<BYTE> chunk;static volatile LONG chunkState=0;static HANDLE readGo=nullptr;static FILE* readF=nullptr;static DWORD chunkN=0;static long madeSheets=0;
struct Shop{int set,room;float x,z,plane;};static std::map<int,Shop> shops;
static DWORD WINAPI reader(void*){SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);for(;;){WaitForSingleObject(readGo,INFINITE);const bool ok=readF&&fread(chunk.data(),1,chunkN,readF)==chunkN;InterlockedExchange(&chunkState,ok?2:3);}}
static bool part(const Sheet& s,UINT k,UINT& l,UINT& y,UINT& w,UINT& h){for(l=0;l<s.lv;l++){const UINT H=std::max(1u,s.H>>l),rows=sorts[s.sort].rows,n=(H+rows-1)/rows;if(k<n){y=k*rows;w=std::max(1u,s.W>>l);h=std::min(rows,H-y);return true;}k-=n;}return false;}
static DWORD bytesOf(const Sheet& s,UINT w,UINT h){return s.sort==DISTANCES?w*h*4:w/4*(h/4)*sorts[s.sort].block;}
static Sheet* wantedNext(DWORD now){auto want=[&](Sheet& s){return !s.ready&&!s.bad&&s.used&&now-s.used<2000;};for(auto& k:sets)for(auto& e:k)for(auto& s:e.s)if(want(s))return &s;if(cloth)for(auto& s:cloth->s)if(want(s))return &s;for(auto* e:solids)for(auto& s:e->s)if(want(s))return &s;return nullptr;}
static void feed(IDirect3DDevice9* d){                         // once a frame
 UINT l,y,w,h;IDirect3DDevice9* raw=Raw::of(d);
 if(!loading){loading=wantedNext(GetTickCount());if(!loading)return;
  Sheet& s=*loading;s.at=0;readF=fopen((dir+s.file).c_str(),"rb");DWORD hd[32]={};bool ok=false;s.lv=0;
  if(readF){if(s.sort==MESH){fseek(readF,0,SEEK_END);const long n=ftell(readF);fseek(readF,0,SEEK_SET);if(n>200&&n<16000000){if(chunk.size()<size_t(n))chunk.resize(n);chunkN=n;InterlockedExchange(&chunkState,1);SetEvent(readGo);return;}}
   else if(s.sort==DISTANCES){ok=fread(hd,4,2,readF)==2&&hd[0]==1024&&hd[1]==512;s.W=hd[0];s.H=hd[1];s.lv=1;}else{const Sort& o=sorts[s.sort];ok=fread(hd,4,32,readF)==32&&hd[0]==0x20534444&&hd[21]==DWORD(o.fm)&&((hd[4]==o.W&&hd[3]==o.H)||(hd[4]>=256&&hd[4]<=o.W&&hd[3]>=256&&hd[3]<=o.H&&!(hd[4]&(hd[4]-1))&&!(hd[3]&(hd[3]-1))))&&hd[7]>=o.lv;/* the ends of rooms and the Christmas things have smaller sheets; far0.dds is 4096 x 6144 (tools/rooms/checkset.py has the same rule) */s.W=hd[4];s.H=hd[3];s.lv=o.lv;}}
  const Sort& o=sorts[s.sort==MESH?0:s.sort];const D3DFORMAT fm=o.fm;if(s.sort==MESH)ok=false;if(ok&&!strip[s.sort])ok=SUCCEEDED(raw->CreateOffscreenPlainSurface(o.W,o.rows,fm,D3DPOOL_SYSTEMMEM,&strip[s.sort],nullptr));
  if(ok&&!s.t)ok=SUCCEEDED(raw->CreateTexture(s.W,s.H,s.lv,0,fm,D3DPOOL_DEFAULT,&s.t,nullptr));
  if(!ok){Log("real windows: %s cannot be used",s.file.c_str());s.bad=true;if(readF)fclose(readF);readF=nullptr;loading=nullptr;return;}
  part(s,0,l,y,w,h);chunkN=bytesOf(s,w,h);InterlockedExchange(&chunkState,1);SetEvent(readGo);return;}
 if(chunkState<2)return;if(loading->sort==MESH){Sheet& m=*loading;const bool ok=chunkState==2&&Mesh::make(raw,chunk.data(),chunkN,*m.geo);fclose(readF);readF=nullptr;loading=nullptr;InterlockedExchange(&chunkState,0);if(ok){m.ready=true;madeSheets++;}else{m.bad=true;Log("real windows: %s cannot be used",m.file.c_str());}if(chunk.size()>(1<<20)){std::vector<BYTE>(1<<20).swap(chunk);}return;}
 Sheet& s=*loading;bool ok=chunkState==2&&s.t&&part(s,s.at,l,y,w,h);D3DLOCKED_RECT q;IDirect3DSurface9* st=strip[s.sort];
 if(ok&&(ok=SUCCEEDED(st->LockRect(&q,nullptr,0)))){const UINT rows=s.sort==DISTANCES?h:h/4,row=chunkN/rows;for(UINT i=0;i<rows;i++)memcpy((BYTE*)q.pBits+i*q.Pitch,&chunk[i*row],row);st->UnlockRect();IDirect3DSurface9* to=nullptr;ok=SUCCEEDED(s.t->GetSurfaceLevel(l,&to));if(ok){const RECT r={0,0,LONG(w),LONG(h)};const POINT p={0,LONG(y)};ok=SUCCEEDED(raw->UpdateSurface(st,&r,to,&p));to->Release();}}
 if(ok&&part(s,++s.at,l,y,w,h)){chunkN=bytesOf(s,w,h);InterlockedExchange(&chunkState,1);SetEvent(readGo);return;}
 fclose(readF);readF=nullptr;loading=nullptr;InterlockedExchange(&chunkState,0);if(ok){s.ready=true;madeSheets++;}else if(s.t){s.t->Release();s.t=nullptr;s.bad=true;Log("real windows: %s broke off at strip %u",s.file.c_str(),s.at);}
}
static IDirect3DVertexBuffer9* ownVb=nullptr;
static void lost(){                                            // before the device is reset: what lives on the card only has to go
 if(!wanted)return;while(chunkState==1)Sleep(1);if(readF)fclose(readF);readF=nullptr;loading=nullptr;InterlockedExchange(&chunkState,0);for(auto& k:sets)for(auto& e:k)for(auto& s:e.s){if(s.t)s.t->Release();s.t=nullptr;s.ready=false;}
 for(size_t i=0;i<=solids.size();i++)if(Solid* e=i<solids.size()?solids[i]:cloth){for(auto& s:e->s){if(s.t)s.t->Release();s.t=nullptr;s.ready=false;}e->g.drop();}
 if(ownVb)ownVb->Release();ownVb=nullptr;Mesh::drop();Lit::drop();
}
static bool there(Set& e){const DWORD now=GetTickCount();bool all=true;for(auto& s:e.s){s.used=now;all=all&&s.ready;}return all;}
static long waiting=0,panes=0,paneDraws=0,drawn=0,looked=0,far_=0,odd=0,madeN=0;static LONG frame=-1;static int madeThis=0;static float eyeAt[4]={};static DWORD litAt=0;
struct Near{float x,y,z;BYTE kind;};static Near nearW[512];static int nearN=0,nearTurn=0;static std::map<unsigned long long,BYTE> ownKind;
static bool WinterIsOn(){return Frost::T_off<.5f&&Frost::stamp&&GetTickCount()-Frost::stamp<4000;}
static float night(){const float hour=g_rwHour;if(hour<0)return GetTickCount()-litAt<1500?1.f:0.f;auto s=[](float a,float b,float x){x=std::min(1.f,std::max(0.f,(x-a)/(b-a)));return x*x*(3-2*x);};return std::max(1-s(5.5f,7.f,hour),s(18.5f,20.f,hour));}
static float hourNow(){const float hour=g_rwHour.load();return hour>=0?hour:GetTickCount()-litAt<1500?21.f:12.f;}
static void start(){
 dir=g_dir+"..\\RealWindows\\";const std::string ini=dir+"RealWindows.ini";char gone[8];
 if(IsRemix()||GetEnvironmentVariableA("IV6_REALWINDOWS_OFF",gone,sizeof gone)||!GetPrivateProfileIntA("RealWindows","Enabled",1,ini.c_str())){Log("real windows: off");return;}
 if(GetFileAttributesA((dir+"windows.bin").c_str())==INVALID_FILE_ATTRIBUTES)return;readRecords(dir+"windows.bin");if(!readPanes(dir))Log("real windows: panes.bin absent or stale, using room outline");if(!Lit::load(dir+"lit.bin"))Log("real windows: no lit.bin, lit pieces stay as the game has them");
 if(rec.empty()){Log("real windows: windows.bin not as expected, off");return;}
 interiors=GetPrivateProfileIntA("RealWindows","RealWindows",1,ini.c_str())!=0;iniGlass=GetPrivateProfileIntA("RealWindows","GlassLook",1,ini.c_str())?1.f:0.f;glassK*=iniGlass;pixels=std::min(60,std::max(6,(int)GetPrivateProfileIntA("RealWindows","SmallestPixels",12,ini.c_str())));iniPixels=pixels;live.assign(rec.size(),Live{});slot=new Slot[SLOTS]();asks.assign(512,nullptr);askGo=CreateEventA(nullptr,FALSE,FALSE,nullptr);
 for(int k=0;k<2;k++)for(int i=0;i<(k?16:1);i++){Set e;const std::string n=std::string(k?"shop":"far")+std::to_string(i);const char* x[2]={".dds","_deep.raw"};bool all=true;for(int j=0;j<2;j++){e.s[j]=Sheet{n+x[j],nullptr,0,0,0,0,0,false,false,j==DEEP?DISTANCES:LAYERS,nullptr};all=all&&GetFileAttributesA((dir+n+x[j]).c_str())!=INVALID_FILE_ATTRIBUTES;}if(!all)break;sets[k].push_back(e);}
 if(sets[0].empty()){Log("real windows: glass and frames only");interiors=0;}
 if(FILE* g=fopen((dir+"twins.txt").c_str(),"r")){unsigned c,m;int w,h;while(fscanf(g,"%x %d %d %x",&c,&w,&h,&m)==4){const int i=which(c,w,h);if(i>=0)twins.push_back({i,m});}fclose(g);}
 if(!sets[0].empty())if(FILE* g=fopen((dir+"shops.txt").c_str(),"r")){char b[256];while(fgets(b,sizeof b,g)){unsigned c;int w,h,s,r;float x,z,pl=0;if(sscanf(b,"%x %d %d %d %d %f %f %f",&c,&w,&h,&s,&r,&x,&z,&pl)>=7&&s>=0&&s<int(sets[1].size())&&r>=0&&r<6){const int i=which(c,w,h);if(i>=0)shops[i]=Shop{s,r,x,z,pl};}}fclose(g);}
 if(interiors&&Rooms::readRooms(dir+"rooms.txt")&&Rooms::readPlaces(dir+"places.bin")){
  Rooms::aspects(aspect,rec.size());Rooms::planOn=GetPrivateProfileIntA("RealWindows","SharedRooms",1,ini.c_str())!=0;Rooms::shopsOn=GetPrivateProfileIntA("RealWindows","Shops",1,ini.c_str())!=0;if(!Rooms::readDepths(dir+"depth.bin"))Log("real windows: no depth.bin for these windows, all glass counts as flat");if(!Rooms::readParts(dir+"own.bin"))Log("real windows: no own.bin for these windows");if(Rooms::readPlan(dir+"plan.bin"))Log("real windows: plan of the houses, %u rooms%s",Rooms::planRooms,Rooms::planOn?"":" (switched off)");else Log("real windows: no plan.bin for these windows, every window has a room of its own");
  auto put=[&](const std::string& n,const std::string& look,int a,int b)->Solid*{const std::string x[3]={look+"_col.dds",look+"_lamp.dds",n+".msh"};for(const auto& y:x)if(GetFileAttributesA((dir+y).c_str())==INVALID_FILE_ATTRIBUTES)return nullptr;Solid* e=new Solid();const int k[3]={a,b,MESH};for(int j=0;j<3;j++)e->s[j]=Sheet{x[j],nullptr,0,0,0,0,0,false,false,k[j],j==2?&e->g:nullptr};return e;};
  for(auto& q:Rooms::rooms){Solid* e=put(q.name,q.same>=0?Rooms::rooms[q.same].name:q.name,COLOURS,LIGHTS);if(!e){Log("real windows: room %s is not complete",q.name.c_str());e=new Solid();for(auto& s:e->s)s.bad=true;}solids.push_back(e);}cloth=put("curtains","curtains",CLOTHS,CLOTHLIGHT);
  Log("real windows: %d rooms as geometry, curtains %s, %u windows on the map",int(solids.size()),cloth?"yes":"no",Rooms::count);}
 if(!Homes::load(dir+"homes.bin"))Log("real windows: no homes.bin, every window gets the rooms of its picture's kind");
 chunk.resize(1<<20);readGo=CreateEventA(nullptr,FALSE,FALSE,nullptr);CloseHandle(CreateThread(nullptr,0,reader,nullptr,0,nullptr));
 wanted=true;g_rwOn=requested!=0;CloseHandle(CreateThread(nullptr,0,build,nullptr,0,nullptr));
 Log("real windows: %u wall pictures known, %u KB; rooms: %u sheets for homes and offices, %u for %u shop fronts; %u walls with their building known",unsigned(rec.size()),unsigned(bodySize/1024),unsigned(sets[0].size()),unsigned(sets[1].size()),unsigned(shops.size()),Homes::count);
}
static void tick();
// --- tests: the words rwrooms=0/1 rwtime=0/1 rwmark=N rwlamp= rwglass= in winter_tune.txt (test runs only). With time=1 the graphics card's own clock runs around every draw this file is about,
// with rooms or without, and the processor's around our part; the averages go to the log with the next change of the file.
static int forceDark=0,show=1,timing=0,mark=0,nearOn=1,paneOn=1;static double meshSum=0;struct Clock{IDirect3DQuery9 *a[600],*b[600],*dis,*freq;int n,m;bool open,wait;};static Clock clk[4]={};static int ck=0;static double gpuSum=0,cpuSum=0,wallSum=0;static long gpuN=0,cpuN=0,drawSum=0,clipped=0;static LARGE_INTEGER lastQ={},qf={};
static void clockFrame(IDirect3DDevice9* d){
 for(auto& c:clk)if(c.wait){BOOL dj=TRUE;UINT64 f=0;if(c.dis->GetData(&dj,sizeof dj,0)!=S_OK||c.freq->GetData(&f,sizeof f,0)!=S_OK)continue;double t=0,near_=0;bool all=true;for(int i=0;i<c.n&&all;i++){UINT64 x=0,y=0;if(c.a[i]->GetData(&x,8,0)!=S_OK||c.b[i]->GetData(&y,8,0)!=S_OK)all=false;else{t+=double(y-x);if(i==c.m)near_=double(y-x);}}if(!all)continue;c.wait=false;if(!dj&&f){meshSum+=near_*1000./double(f);gpuSum+=t*1000./double(f);gpuN++;drawSum+=c.n;}}
 Clock& o=clk[ck];if(o.open){o.dis->Issue(D3DISSUE_END);o.freq->Issue(D3DISSUE_END);o.open=false;o.wait=true;ck=(ck+1)%4;}
 if(!timing)return;LARGE_INTEGER q;QueryPerformanceCounter(&q);if(!qf.QuadPart)QueryPerformanceFrequency(&qf);if(lastQ.QuadPart){wallSum+=double(q.QuadPart-lastQ.QuadPart)*1000./qf.QuadPart;cpuN++;}lastQ=q;
 Clock& c=clk[ck];if(c.wait)return;if(!c.dis){auto Q=[&](D3DQUERYTYPE t){IDirect3DQuery9* x=nullptr;d->CreateQuery(t,&x);return x;};c.dis=Q(D3DQUERYTYPE_TIMESTAMPDISJOINT);c.freq=Q(D3DQUERYTYPE_TIMESTAMPFREQ);for(int i=0;i<600;i++){c.a[i]=Q(D3DQUERYTYPE_TIMESTAMP);c.b[i]=Q(D3DQUERYTYPE_TIMESTAMP);}if(!c.dis||!c.freq||!c.b[599]){timing=0;Log("real windows: no clock on this card");return;}}
 c.n=0;c.m=-1;c.open=true;c.dis->Issue(D3DISSUE_BEGIN);
}
static void tune(){
 static const bool qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(!qa)return;
 static FILETIME seen={};WIN32_FILE_ATTRIBUTE_DATA a;if(!GetFileAttributesExA("winter_tune.txt",GetFileExInfoStandard,&a)||!CompareFileTime(&a.ftLastWriteTime,&seen))return;seen=a.ftLastWriteTime;
 if(cpuN>5)Log("real windows: mark %d rooms %d: %ld frames of %.2f ms; the walls with windows cost the card %.3f ms, of it the near rooms %.3f (%.0f draws), our part the processor %.3f ms",mark,show,cpuN,wallSum/cpuN,gpuN?gpuSum/gpuN:0,gpuN?meshSum/gpuN:0,gpuN?double(drawSum)/gpuN:0,cpuSum/cpuN);
 gpuSum=cpuSum=wallSum=meshSum=0;gpuN=cpuN=drawSum=0;lastQ.QuadPart=0;FILE* f=fopen("winter_tune.txt","rb");if(!f)return;char w[64];while(fscanf(f,"%63s",w)==1){sscanf(w,"rwdark=%d",&forceDark);sscanf(w,"rwrooms=%d",&show);sscanf(w,"rwinterior=%d",&interiors);sscanf(w,"rwtime=%d",&timing);sscanf(w,"rwnear=%d",&nearOn);sscanf(w,"rwreach=%f",&Mesh::reach);sscanf(w,"rwpane=%d",&paneOn);{int q=0;if(sscanf(w,"rwplan=%d",&q)==1)Rooms::planOn=q!=0;if(sscanf(w,"rwshops=%d",&q)==1)Rooms::shopsOn=q!=0;}sscanf(w,"rwmark=%d",&mark);sscanf(w,"rwsmall=%d",&pixels);sscanf(w,"rwlamp=%f",&lampK);{int q=0;if(sscanf(w,"rwdiag=%d",&q)==1)g_rwDiag=q!=0;}sscanf(w,"rwglass=%f",&glassK);}fclose(f);
}
// Borrow the game's own reflection for this draw only. Never bind an active
// target, sample the scratch image or modify the game's picture (Shine.h).
static IDirect3DTexture9* environment(UINT& side){
 if(!g_exeOk)return nullptr;
 __try{
  BYTE* holder=*(BYTE**)VA(0x1720FD0);
  IDirect3DTexture9* t=holder?*(IDirect3DTexture9**)(holder+0x34):nullptr;
  D3DSURFACE_DESC q={};
  if(!t||FAILED(t->GetLevelDesc(0,&q))||q.Width!=q.Height||q.Width<8||q.Width>4096||
     q.Format!=D3DFMT_A16B16G16R16F||!(q.Usage&D3DUSAGE_RENDERTARGET))return nullptr;
  side=q.Width;return t;
 }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
static float sky=0;
struct Street{
 IDirect3DBaseTexture9* old=nullptr;DWORD mn=0,mg=0;float quality=0;
 void take(IDirect3DDevice9* d){
  if(glassK<=0)return;
  UINT width=0;auto t=environment(width);if(!t)return;
  IDirect3DSurface9* rt=nullptr;if(FAILED(d->GetRenderTarget(0,&rt))||!rt)return;
  D3DSURFACE_DESC desc={};rt->GetDesc(&desc);rt->Release();
  if(desc.Width<640||desc.Width==desc.Height)return;
  if(FAILED(d->GetSamplerState(12,D3DSAMP_MINFILTER,&mn))||FAILED(d->GetSamplerState(12,D3DSAMP_MAGFILTER,&mg))||
     FAILED(d->GetTexture(12,&old)))return;
  if(FAILED(SetTexture_og(d,12,t))){if(old)old->Release();old=nullptr;return;}
  if(mn!=D3DTEXF_LINEAR)d->SetSamplerState(12,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
  if(mg!=D3DTEXF_LINEAR)d->SetSamplerState(12,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
  quality=width>=128?4.f:2.f;
 }
 float flags()const{return quality+sky+(WinterIsOn()?1.f:0.f);}
 void back(IDirect3DDevice9* d){
  if(!quality)return;
  if(mn!=D3DTEXF_LINEAR)d->SetSamplerState(12,D3DSAMP_MINFILTER,mn);
  if(mg!=D3DTEXF_LINEAR)d->SetSamplerState(12,D3DSAMP_MAGFILTER,mg);
  SetTexture_og(d,12,old);if(old)old->Release();old=nullptr;quality=0;
 }
};
static void begin(IDirect3DDevice9* d){                    // once a frame: what stays set (nobody else uses s8, s9, s11, s13, c104-c107)
 frame=g_presents;madeThis=0;if(timing||clk[ck].open||clk[0].wait||clk[1].wait||clk[2].wait||clk[3].wait)clockFrame(d);
 for(int s:{8,9,11,13}){const bool pt=s==13||s==9;d->SetSamplerState(s,D3DSAMP_MINFILTER,pt?D3DTEXF_POINT:s==11?D3DTEXF_ANISOTROPIC:D3DTEXF_LINEAR);if(s==11)d->SetSamplerState(s,D3DSAMP_MAXANISOTROPY,8);d->SetSamplerState(s,D3DSAMP_MAGFILTER,pt?D3DTEXF_POINT:D3DTEXF_LINEAR);d->SetSamplerState(s,D3DSAMP_MIPFILTER,pt?D3DTEXF_NONE:D3DTEXF_LINEAR);const DWORD a=s==9?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP;d->SetSamplerState(s,D3DSAMP_ADDRESSU,a);d->SetSamplerState(s,D3DSAMP_ADDRESSV,a);d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,FALSE);d->SetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,0);}
 sky=.25f*std::max(0.f,std::min(1.f,Frost::Storm::skyShut()));
 const float S[4]={1.f,float(pixels),lampK,glassK};d->SetPixelShaderConstantF(105,S,1);eyeAt[3]=-1;
}
struct Took{LARGE_INTEGER a;Took(){if(timing)QueryPerformanceCounter(&a);}~Took(){if(timing&&qf.QuadPart){LARGE_INTEGER b;QueryPerformanceCounter(&b);cpuSum+=double(b.QuadPart-a.QuadPart)*1000./qf.QuadPart;}}};
// once a frame: the near rooms as geometry, before the first wall that shows them. Missing meshes get the blind.
static int nearNow=0;static LONG nearFrame=-1;static float nearEye[3]={},nearPx[2]={};static bool litNow=false;
static Mesh::View ownView;
static bool gameLit(){return GetTickCount()-litAt<1500&&litAt!=0;}
static void nearRooms(IDirect3DDevice9* d){
 nearFrame=g_presents;nearNow=0;if(solids.empty()||!nearOn)return;IDirect3DSurface9* rt=nullptr;if(FAILED(d->GetRenderTarget(0,&rt))||!rt)return;D3DSURFACE_DESC q={};rt->GetDesc(&q);rt->Release();if(q.Width<640||q.Width==q.Height)return;      // the picture itself, no mirror and no shadow
 Mesh::View& v=ownView;const float* eye=g_vsc[15];if(!Mesh::view(g_vsc[0],g_vsc[8],eye,int(q.Width),int(q.Height),v))return;Mesh::smallest=pixels;const bool sheet=interiors&&!sets[0].empty()&&there(sets[0][0]);Mesh::Far::seen=sheet?sets[0][0].s[SEEN].t:nullptr;Mesh::Far::deep=sheet?sets[0][0].s[DEEP].t:nullptr;const Rooms::Hour h={hourNow(),night(),gameLit(),GetTickCount(),lampK};
 nearNow=Mesh::pass(d,v,h,[&](int r,Mesh::Look& l){Solid* e=r<0?cloth:r<int(solids.size())?solids[r]:nullptr;if(!e)return false;const DWORD now=GetTickCount();bool all=true;for(auto& s:e->s){s.used=now;all=all&&s.ready;}if(!all)return false;l.g=&e->g;l.col=e->s[0].t;l.lit=e->s[1].t;return true;});
 memcpy(nearEye,eye,12);nearPx[0]=1.f/q.Width;nearPx[1]=1.f/q.Height;
 // a lit room falls out on the snow of its own sills, the biggest windows first
 auto& to=Frost::Decor::sills;to.clear();if(!Rooms::planRoom||!Rooms::planOn)return;Frost::Decor::sillsAt=GetTickCount();if(h.night<.03f||!nearNow)return;
 for(const auto& s:Mesh::seen_){if(to.size()>=20)break;const auto& p=*s.n->p;const auto& k=s.n->k;if(s.d>24||(p.kind&7)>2||k.W<.4f)continue;const Rooms::PlanRoom* r=Rooms::roomOf(p);if(!r)continue;const size_t n=size_t(r-Rooms::planRoom);if(n>=Mesh::slotOf.size()||Mesh::slotOf[n]<0)continue;const Mesh::Slot& t=Mesh::slot[Mesh::slotOf[n]];if(!t.lit)continue;
  const Rooms::Dice c={(t.seed+(Rooms::planWindow[&p-Rooms::place].no&63)*37)%1021};const float a=(.30f+.45f*c(3))*(t.light[1]>0?1.f:.45f);Frost::Decor::Sill e;for(int i=0;i<2;i++)e.p[i]=float(k.c[i]+k.out[i]*(.30+s.n->fore));e.p[2]=float(k.c[2]-k.H*.46);e.c={a*t.hue[0]/1.16f,a*.70f*t.hue[1]/.96f,a*.40f*t.hue[2]/.74f};to.push_back(e);}
}
// Light behind the windows of houses that never sleep (police, hospital, fire station), and behind the other panes of a window the game lights in part. The game has no lit piece there, so once a frame, beside the first lit piece it draws anywhere near, one pane of our own goes
// out for each of these windows: the same shader, the wall's own glass, the same room.
struct OwnPane{float p[3],u[2];DWORD c;};static LONG ownFrame=-1;static long ownN=0;enum{OWN=1000};
// Our lit pane and the wall it belongs to lie in one plane. Moving the pane toward the eye by a share of its distance changes nothing on the screen (it shrinks as it comes nearer) and gives the depth buffer
// the same margin of its own steps close by and at 150 m, with the game's depth as with FusionFix's logarithm of the distance.
static const float NEARER=.0008f;
static void nearer(float* m,double b){for(int i=0;i<16;i++)m[i]*=1-NEARER;m[14]+=float(b*NEARER);}      // m: four rows, place -> clip; b: what a place in the eye has as its third number
static void ownPanes(IDirect3DDevice9* d,const float* eye,bool nearHere,float quality){
 struct Row{const Rooms::Place* p;int place;unsigned short pic;Rooms::Corner q[4];};static std::vector<Row> row;row.clear();
 for(const auto& s:Mesh::seen_){if(row.size()>=OWN)break;if(s.d>170)continue;const auto& p=*s.n->p;const int pl=(p.kind>>3)-1;const int own=Mesh::litBy(p);if(Mesh::Far::on&&s.d>Mesh::Far::NEARPANE&&Rooms::roomOf(p))continue;if(pl<0||p.fl&19||!(own>=0?own:s.n->k.lit||Rooms::awake(pl)||Rooms::athome(pl,s.n->k.dice))||p.pic>=rec.size())continue;Rooms::glassOf(p,s.n->k,[&](unsigned short pic,const Rooms::Corner* q){if(pic>=rec.size()||row.size()>=OWN)return;row.push_back({&p,pl,pic});auto& r=row.back();memcpy(r.q,q,sizeof r.q);/* a picture that runs to the left turns the pane round: the game would leave out its back */double a[3],b[3];for(int x=0;x<3;x++){a[x]=q[1].at[x]-q[0].at[x];b[x]=q[2].at[x]-q[0].at[x];}if((a[1]*b[2]-a[2]*b[1])*s.n->k.out[0]+(a[2]*b[0]-a[0]*b[2])*s.n->k.out[1]<0)std::swap(r.q[1],r.q[3]);});}
 if(row.empty()||!Lit::ready(d))return;std::sort(row.begin(),row.end(),[](const Row& a,const Row& b){return a.pic!=b.pic?a.pic<b.pic:a.place!=b.place?a.place<b.place:a.p->block<b.p->block;});
 if(!ownVb&&FAILED(Raw::of(d)->CreateVertexBuffer(OWN*96,D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,0,D3DPOOL_DEFAULT,&ownVb,nullptr)))return;OwnPane* q=nullptr;if(FAILED(ownVb->Lock(0,0,(void**)&q,D3DLOCK_DISCARD)))return;const double T[3]={floor(eye[0]),floor(eye[1]),floor(eye[2])};
 for(auto& r:row)for(auto& c:r.q){for(int x=0;x<3;x++)q->p[x]=float(c.at[x]-T[x]);q->u[0]=c.u;q->u[1]=c.v;q->c=0xffffffff;q++;}ownVb->Unlock();
 float old[2][16],w[16]={1,0,0,0,0,1,0,0,0,0,1,0,float(T[0]),float(T[1]),float(T[2]),1},c[16];memcpy(old[0],g_vsc[0],64);memcpy(old[1],g_vsc[8],64);for(int i=0;i<4;i++)for(int j=0;j<4;j++){double s=ownView.m[i][j];if(i==3)for(int x=0;x<3;x++)s+=(T[x]-ownView.eye[x])*ownView.m[x][j];c[i*4+j]=float(s);}
 nearer(c,ownView.m[3][2]);SetVSCF_og(d,0,w,4);SetVSCF_og(d,8,c,4);Lit::Kept kept;kept.take(d);d->SetStreamSource(0,ownVb,0,24);
 for(size_t i=0,j;i<row.size();i=j){for(j=i+1;j<row.size()&&row[j].pic==row[i].pic&&row[j].place==row[i].place&&row[j].p->block==row[i].p->block;)j++;const auto& p=*row[i].p;const int pic=row[i].pic;Live& l=live[pic];if(!l.mask){if(madeThis>=3)continue;madeThis++;madeN++;l.mask=maskOf(d,rec[pic]);l.map=mapOf(d,rec[pic]);if(!l.mask||!l.map){if(l.mask)l.mask->Release();if(l.map)l.map->Release();l.mask=l.map=nullptr;continue;}}l.used=GetTickCount();
  SetTexture_og(d,9,l.mask);SetTexture_og(d,13,l.map);float K[40]={nearHere?nearPx[0]:0.f,nearHere?nearPx[1]:0.f,mapHeight(rec[pic]),float((p.kind&7)+4*styleOf(rec[pic]).use),0,1,1,quality};const Homes::Wall h={0,0,0,(unsigned short)pic,BYTE(row[i].place),BYTE(row[i].place),-1e6f};Homes::numbers(h,(p.block>>8)-128,(p.block&255)-128,hourNow(),GetTickCount(),K+8,K+12);d->SetPixelShaderConstantF(106,K,10);
  RM_DIPB(d,INT(i*4),UINT(j-i)*4,0,UINT(j-i)*2);ownN+=long(j-i);}
 kept.back(d);SetVSCF_og(d,0,old[0],4);SetVSCF_og(d,8,old[1],4);
}
// the same for the rooms of the plan further away, all with one glass
static void farPanes(IDirect3DDevice9* d,bool nearHere,float quality){
 if(!nearHere||!Lit::ready(d))return;Lit::Kept kept;kept.take(d);
 Mesh::Far::panes(d,ownView,NEARER,[&](bool office,double x,double y){float K[40]={nearPx[0],nearPx[1],2,office?1.f:0.f,0,1,1,quality};const BYTE is=BYTE(office?Homes::OFFICE_NEW:Homes::MIDDLE);const Homes::Wall h={0,0,0,0,is,is,-1e6f};Homes::numbers(h,int(floor(x/160)),int(floor(y/160)),hourNow(),GetTickCount(),K+8,K+12);d->SetPixelShaderConstantF(106,K,10);});
 kept.back(d);}
static bool draw(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){
 if(built<=0||MptGeneration()&1)return false;const int ri=g_rwRec;const Rec& r=rec[ri];looked++;
 const float *at=g_vsc[3],*eye=g_vsc[15];const float dx=at[0]-eye[0],dy=at[1]-eye[1];if(dx*dx+dy*dy>340.f*340.f){far_++;return false;}
 IDirect3DPixelShader9* p=nullptr;IDirect3DVertexShader9* v=nullptr;d->GetPixelShader(&p);d->GetVertexShader(&v);if(p)p->Release();if(v)v->Release();if(!p||!v)return false;
 Pair* a=twin(ps,nps,p,true,[&](const DWORD* c)->IUnknown*{IDirect3DPixelShader9* o=nullptr;d->CreatePixelShader(c,&o);return o;});if(!a||!a->to||(a->lit&&!r.lit&&a->ask)){odd++;return false;}
 Pair* e=twin(vs,nvs,v,false,[&](const DWORD* c)->IUnknown*{IDirect3DVertexShader9* o=nullptr;d->CreateVertexShader(c,&o);return o;});if(!e||!e->to){odd++;return false;}
 if(frame!=g_presents){begin(d);if(!g_rwOn)return false;}
 Took took;Clock& c=clk[ck];if(nearFrame!=g_presents&&!a->lit&&show&&interiors&&!sets[0].empty()){const int z=timing&&c.open&&c.n<600?c.n++:-1;if(z>=0){c.m=z;c.a[z]->Issue(D3DISSUE_END);}nearRooms(d);if(z>=0)c.b[z]->Issue(D3DISSUE_END);}
 const bool nearHere=nearNow&&nearFrame==g_presents&&!memcmp(nearEye,eye,12);const int q=timing&&c.open&&c.n<600?c.n++:-1;
 if(!show){if(q>=0)c.a[q]->Issue(D3DISSUE_END);hr=DIP_og(d,D3DPT_TRIANGLELIST,b,mi,nv,si,pc);if(q>=0)c.b[q]->Issue(D3DISSUE_END);return true;}
 auto seen=[&](int i)->Live*{Live& l=live[i];if(!l.mask){if(madeThis>=3)return nullptr;madeThis++;madeN++;l.mask=maskOf(d,rec[i]);l.map=mapOf(d,rec[i]);if(!l.mask||!l.map){if(l.mask)l.mask->Release();if(l.map)l.map->Release();l.mask=l.map=nullptr;return nullptr;}}l.used=GetTickCount();return &l;};
 // a lit model near by: one pane for every window it lights, with that window's own glass and room
 Street street;const Lit::Left *more=nullptr;DWORD moreN=0;IDirect3DBaseTexture9* had=nullptr;auto twins=[&](bool on){if(on){street.take(d);if(memcmp(eyeAt,eye,12)||eyeAt[3]<0){memcpy(eyeAt,eye,12);eyeAt[3]=night();d->SetPixelShaderConstantF(104,eyeAt,1);const float c[4]={eye[0],eye[1],eye[2],1};SetVSCF_og(d,250,c,1);}if(nearHere){had=nullptr;d->GetTexture(a->spare,&had);SetTexture_og(d,a->spare,Mesh::target);}d->SetPixelShader((IDirect3DPixelShader9*)a->to);d->SetVertexShader((IDirect3DVertexShader9*)e->to);}
  else{street.back(d);d->SetPixelShader(p);d->SetVertexShader(v);if(nearHere){SetTexture_og(d,a->spare,had);if(had)had->Release();}}};
 if(a->lit&&forceDark){if(q>=0)c.n--;hr=D3D_OK;return true;}
 if(a->lit&&paneOn&&nearHere&&ownFrame!=g_presents){ownFrame=g_presents;litAt=GetTickCount();twins(true);ownPanes(d,eye,nearHere,street.flags());farPanes(d,nearHere,street.flags());twins(false);}
 if(a->lit&&paneOn&&dx*dx+dy*dy<190.f*190.f&&Lit::ready(d))if(const Lit::Model* m=Lit::find(at,ri,pc)){
  litAt=GetTickCount();struct Go{const Lit::Group* g;Live* l;Set* s;};static std::vector<Go> go;go.clear();bool all=true;
  for(DWORD i=0;i<m->gn&&all;i++){const Lit::Group& g=Lit::group[m->g0+i];if(g.pic>=rec.size()||(g.kind&7)>2){if((g.kind&7)>2)continue;all=false;break;}Live* l=seen(g.pic);if(!l){all=false;break;}Set* s=interiors&&!sets[0].empty()?&sets[0][0]:nullptr;go.push_back({&g,l,s&&there(*s)?s:nullptr});}
  if(all&&!go.empty()){twins(true);Lit::Kept kept;kept.take(d);float before[16],to[16];memcpy(before,g_vsc[8],64);memcpy(to,before,64);{Mesh::View e_;if(Mesh::view(g_vsc[0],g_vsc[8],eye,16,16,e_)){nearer(to,e_.m[3][2]);SetVSCF_og(d,8,to,4);}}if(q>=0)c.a[q]->Issue(D3DISSUE_END);
   for(auto& o:go){SetTexture_og(d,9,o.l->mask);SetTexture_og(d,13,o.l->map);if(o.s){SetTexture_og(d,11,o.s->s[SEEN].t);SetTexture_og(d,8,o.s->s[DEEP].t);}float K[40]={nearHere?nearPx[0]:0.f,nearHere?nearPx[1]:0.f,mapHeight(rec[o.g->pic]),float((o.g->kind&7)+4*styleOf(rec[o.g->pic]).use),o.s?0.f:-1.f,1,1,street.flags()};{const BYTE is=o.g->kind>>3?BYTE((o.g->kind>>3)-1):(o.g->kind&7)==1?BYTE(Homes::OFFICE_NEW):BYTE(Homes::MIDDLE);const Homes::Wall w={0,0,0,o.g->pic,is,is,-1e6f};Homes::numbers(w,(o.g->block>>8)-128,(o.g->block&255)-128,hourNow(),GetTickCount(),K+8,K+12);}d->SetPixelShaderConstantF(106,K,10);
    for(DWORD z=0;z<o.g->qn;z+=Lit::MOST){const DWORD n=std::min<DWORD>(Lit::MOST,o.g->qn-z);RM_DIPB(d,INT((o.g->q0+z)*4),n*4,0,n*2);paneDraws++;panes+=n;}}
   if(q>=0)c.b[q]->Issue(D3DISSUE_END);SetVSCF_og(d,8,before,4);kept.back(d);twins(false);drawn++;if(!m->ln){hr=D3D_OK;return true;}more=Lit::left_+m->l0;moreN=m->ln;}
  else if(all&&!m->ln&&m->gn==0){if(q>=0)c.n--;hr=D3D_OK;return true;}}                    // it only hangs over windows its picture keeps dark
 const int q2=more?-1:q;Live& l=live[ri];if(!l.mask){if(madeThis>=3){if(q2>=0)c.n--;return false;}madeThis++;madeN++;l.mask=maskOf(d,r);l.map=mapOf(d,r);if(!l.mask||!l.map){if(l.mask)l.mask->Release();if(l.map)l.map->Release();l.mask=l.map=nullptr;if(q2>=0)c.n--;return false;}}l.used=GetTickCount();
 // a lit piece hangs in front of a wall: it shows that house's kind of rooms
 BYTE kind=r.kind;if(a->lit){litAt=l.used;if(kind<2){const auto key=(unsigned long long)(unsigned(int(at[0]*4)&0xfffff))<<40|(unsigned long long)(unsigned(int(at[1]*4)&0xfffff))<<20|(unsigned(int(at[2]*4))&0xfffff);auto k=ownKind.find(key);
   if(k!=ownKind.end())kind=k->second;else{float best=60.f*60.f;for(int i=0;i<nearN;i++){const float x=nearW[i].x-at[0],y=nearW[i].y-at[1],z=(nearW[i].z-at[2])*.5f,f=x*x+y*y+z*z;if(f<best){best=f;kind=nearW[i].kind;}}if(best<60.f*60.f&&ownKind.size()<20000)ownKind[key]=kind;}}}
 else if(kind<2){bool have=false;for(int i=0;i<nearN;i++)if(nearW[i].x==at[0]&&nearW[i].y==at[1]&&nearW[i].z==at[2]){have=true;break;}if(!have){nearW[nearTurn]={at[0],at[1],at[2],kind};nearTurn=(nearTurn+1)%512;nearN=std::min(512,nearN+1);}}
 // what the building is decides the rooms (Homes.h); a shop has its own
 const auto shop=shops.find(ri);const bool isShop=shop!=shops.end();Set* use=nullptr;if(!interiors||sets[0].empty());else if(isShop){if(there(sets[1][shop->second.set]))use=&sets[1][shop->second.set];}else if(there(sets[0][0]))use=&sets[0][0];
 if(!use&&interiors&&(kind!=3||isShop))waiting++;
 SetTexture_og(d,9,l.mask);SetTexture_og(d,13,l.map);if(use){SetTexture_og(d,11,use->s[SEEN].t);SetTexture_og(d,8,use->s[DEEP].t);}
 twins(true);const float hr_=hourNow();float K[40]={nearHere?nearPx[0]:0.f,nearHere?nearPx[1]:0.f,mapHeight(r),float(kind+4*styleOf(r).use),!interiors||(!use&&(kind!=3||isShop))?-1.f:isShop?shop->second.room+1.f:0.f,a->lit?1.f:0.f,0,street.flags()};Homes::numbers(Homes::find(at,ri,kind),int(floorf(at[0]/160)),int(floorf(at[1]/160)),hr_,GetTickCount(),K+8,K+12);
 if(isShop){K[8]=shop->second.x;K[9]=shop->second.z;K[10]=shop->second.plane;K[11]=a->lit||night()>.92f?1.f:0.f;}d->SetPixelShaderConstantF(106,K,10);
 if(q2>=0)c.a[q2]->Issue(D3DISSUE_END);if(more)for(DWORD i=0;i<moreN;i++)hr=DIP_og(d,D3DPT_TRIANGLELIST,b,mi,nv,si+more[i].t0*3,more[i].tn);else hr=DIP_og(d,D3DPT_TRIANGLELIST,b,mi,nv,si,pc);if(q2>=0)c.b[q2]->Issue(D3DISSUE_END);twins(false);drawn++;return true;
}
static int made(const Pair* t){int n=0;for(int i=0;i<1024;i++)n+=t[i].to!=nullptr;return n;}
static void tick(){                                         // once a frame: pictures nobody used for a while go; a line in the log now and then
 if(!g_rwOn)return;static size_t at=0;const DWORD now=GetTickCount();int heldSets=0;for(auto& k:sets)for(auto& e:k)for(auto& s:e.s)if(s.ready){heldSets++;if(now-s.used>25000&&&s!=loading){s.t->Release();s.t=nullptr;s.ready=false;}}
 int heldRooms=0;for(size_t i=0;i<=solids.size();i++)if(Solid* e=i<solids.size()?solids[i]:cloth)for(int j=0;j<3;j++){auto& s=e->s[j];if(s.ready){heldRooms+=j==2;if(now-s.used>25000&&&s!=loading){if(s.t)s.t->Release();s.t=nullptr;s.ready=false;if(s.geo)s.geo->drop();}}}
 for(int i=0;i<16&&!live.empty();i++){at=(at+1)%live.size();Live& l=live[at];if(l.mask&&now-l.used>8000){l.mask->Release();l.map->Release();l.mask=l.map=nullptr;}}
 static LONG f0=0;static DWORD t0=0;if(now-t0>(g_rwDiag?5000u:20000u)){const LONG n=std::max<LONG>(1,g_presents-f0);int have=0;for(auto& l:live)have+=l.mask!=nullptr;if(t0)Log("real windows: a frame %.1f rooms drawn%s, real rooms %.1f in %.1f windows (near %.1f, middle %.1f, far %.1f; %.1f draws, %.0f triangles, %d kinds held, %.1f windows not read yet; %.1f of the plan's for %.1f windows), lit panes %.0f in %.0f draws, %.1f of our own | uploads %ld known %ld sent on %ld | bound first %.0f known %.1f, known elsewhere %.1f | draws with a known one %.1f, lists %.1f, looked at %.1f, too far %.1f, no twin %.1f, rooms not read yet %.1f (%d sheets held, %ld read), twins %d+%d of shaders %d+%d | %d pictures held, night %.2f, %ld frames",
   double(drawn)/n,show?"":" (switched off)",double(Mesh::rooms)/n,double(Mesh::windows)/n,double(Mesh::byLod[0])/n,double(Mesh::byLod[1])/n,double(Mesh::byLod[2])/n,double(Mesh::draws)/n,double(Mesh::tris)/n,heldRooms,double(Mesh::missing)/n,double(Mesh::shared)/n,double(Mesh::sharedWindows)/n,double(panes)/n,double(paneDraws)/n,double(ownN)/n,uploads,hits,sent,double(g_rwC[0])/n,double(g_rwC[1])/n,double(g_rwC[2])/n,double(g_rwC[3])/n,double(g_rwC[4])/n,double(looked)/n,double(far_)/n,double(odd)/n,double(waiting)/n,heldSets,madeSheets,made(ps),made(vs),nps,nvs,have,night(),n);drawn=looked=far_=odd=waiting=panes=paneDraws=ownN=0;Mesh::rooms=Mesh::draws=Mesh::tris=Mesh::passes=Mesh::windows=Mesh::missing=Mesh::shared=Mesh::sharedWindows=0;memset(Mesh::byLod,0,sizeof Mesh::byLod);memset(g_rwC,0,sizeof g_rwC);f0=g_presents;t0=now;}
}
}
static void RwLost(){RealWindows::lost();}
static void RwEvery(IDirect3DDevice9* d){if(!RealWindows::wanted)return;RealWindows::feed(d);RealWindows::tick();static DWORD at=0;const DWORD now=GetTickCount();if(now-at>400){at=now;RealWindows::tune();}}      // every frame, also when no room is in sight
static int RwFind(IDirect3DBaseTexture9* t){return t?RealWindows::find(t):-1;}
static bool RwDraw(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){return RealWindows::draw(d,b,mi,nv,si,pc,hr);}
static void WinterWindows(bool on,float sky,float light,int smallest){using namespace RealWindows;requested=on?1:0;glassK=sky*iniGlass;lampK=light;pixels=smallest>=6?smallest:iniPixels;if(wanted)g_rwOn=on;}      // the options menu, live: off gives the game its own windows back
extern "C" __declspec(dllexport) int __cdecl MM_RealWindows(int on){if(!RealWindows::wanted)return -1;if(on>=0)RealWindows::interiors=on!=0;return RealWindows::interiors;}      // our menu's switch, live
