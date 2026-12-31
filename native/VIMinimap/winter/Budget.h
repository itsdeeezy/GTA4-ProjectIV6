// GTA IV gives its map a fixed share of memory, chosen for the PCs of 2008: a table of 210 to 800 MB by graphics setting. A decorated,
// snowed-in city needs more, and at zero the game silently stops loading: whole blocks of houses are missing. This raises the share while
// the program really has address space left, and takes it back before it runs short; the game then drops what it does not need, as always.
// What the game counts also costs address space, one for one: it keeps the pixels of every texture in main memory (texture + 48h), also with
// 64-bit rendering. Measured in five games: free = 2277 .. 2460 - .95 x the MOST ever held. What is put away does not come back as free
// space, the game's heap keeps it and fills it again. So the share follows what is in use, a little ahead of it, up to a ceiling that comes
// from the free space (Brain::see); there the game puts its oldest things away, a few megabytes at a time, as it does with its own share.
// Only the numbers in memory change, only when the table is the one of 1.2.0.59. VIWinter.ini MapMemory = MB on top at most (0 = off).
#include <climits>
namespace Budget {
constexpr int N=48;static long long was[N];static long long* table=nullptr;static int extra=0,most=6000;static volatile bool run=false;
static int room=0,block=0,left=0,used=0,lowRoom=99999,lowLeft=99999;
static bool find(){
 const uintptr_t b=(uintptr_t)GetModuleHandleW(nullptr)-0x400000;auto* t=(long long*)(b+0x1064580);
 if(IsBadReadPtr(t,sizeof was)||IsBadReadPtr((void*)(b+0x103e8fc),4))return false;
 static const short want[N]={210,240,600,210,240,600,210,240,600,210,240,600,210,240,272,210,240,272,210,241,272,210,241,272,300,350,550,300,400,750,300,400,700,300,400,750,300,350,550,300,400,750,300,400,700,300,400,800};
 for(int i=0;i<N;i++)if((t[i]+524288)>>20!=want[i])return false;
 memcpy(was,t,sizeof was);table=t;return true;
}
static void look(){           // free address space, on our own thread: three thousand regions, half a millisecond
 MEMORY_BASIC_INFORMATION m;size_t sum=0,big=0;
 for(uintptr_t a=0x10000;a<0xFFFE0000u&&VirtualQuery((void*)a,&m,sizeof m);){if(m.State==MEM_FREE){sum+=m.RegionSize;big=std::max<size_t>(big,m.RegionSize);}const uintptr_t n=(uintptr_t)m.BaseAddress+m.RegionSize;if(n<=a)break;a=n;}
 room=int(sum>>20);block=int(big>>20);
}
static void set(int mb){if(mb==extra)return;extra=mb;for(int i=0;i<N;i++)*(volatile DWORD*)&table[i]=DWORD(was[i]+((long long)mb<<20));}
// How much on top. The game finds: to go = .9 x (picture targets + table + on top) - held, held being the larger of two sums it keeps (video
// memory, resources); exact to a megabyte in every record. So what is on top follows from what is held, in one step. The game's own "to go"
// is only as old as its last look: while it loads after a jump it stands still for seconds, and a loop that corrected it again and again took
// everything away (Snow935). Running out is harmless in itself: A8AD20 puts away the oldest until there is enough, and what waits to be thrown
// away counts as gone at once (4277A0). Snow951: ten minutes full, never more than 30 MB less within 2 s. It was the full arena, below, that threw the city out. The game's own number is the check on the sum,
// and nothing is taken back before that has moved.
static bool lean=false;                  // ray tracing keeps every picture twice in the other program: no more ahead than needed
constexpr int STOP=930,LEAST=700;         // free address space in MB: from here on nothing more on top, below this it comes down
struct Brain{
 float own=0,sample=0,surplus=-1,since=-99;int extra=0,seen=INT_MIN,heldThen=0,fresh=0,odd=0,peaks[60]={},second=-1,top=0;float cap=1e6f,stop=0;bool moved=true;
 int lead(int room,int block)const{return room<260||block<48?0:std::min(260,std::max(40,(room-420)/2));}
 // The ceiling on what may be held, after every count of the free space. Up to the most ever held costs nothing new, above it a megabyte each:
 // stop with STOP MB free (815 at first: 150 for what others still take and 15 for what follows; they took 120 in Snow951, ten minutes at a fixed ceiling). From there on it stands still: the game
 // goes up to 14 MB over its share at large things, and a ceiling that followed the most ever held crept up by 97 MB in a minute (Snow954, 595 free).
 // 23 December: on one route the others took 155 (A78 with 1.4: 660 free, 636 at worst) and 185 (A79: 630, 598 at worst), and what is loaded in one piece dips 25 to 160 below that.
 // 700 free are wanted at the worst moment, so it stops 115 MB earlier. Costs that much of the older city, which the game loads again when it comes back into view.
 // Below LEAST it comes down by half as much again as is missing: in proportion and not until the free space is back, for it never comes back.
 // An arena nine tenths full lowers it too.
 void see(int held,int room,int full=0,int size=0){
  top=std::max(top,held);if(room>STOP||!stop)stop=top+std::max(0,room-STOP)/.95f;float c=room<LEAST?std::min(stop,float(top))+(room-LEAST)*1.5f:stop;
  if(size&&full*10>size*9)c=std::min(c,held-16.f);
  cap=std::max(c,own+150);
 }
 int togo(int held)const{return int(own+.9f*extra-held);}
 int peak()const{int m=0;for(int p:peaks)m=std::max(m,p);return m;}
 int think(float t,int left,int held,int room,int block,int most){
  if(int(t)!=second){for(int s=std::max(second+1,int(t)-59);s<=int(t);s++)peaks[s%60]=0;second=int(t);}peaks[second%60]=std::max(peaks[second%60],held);
  if(left!=seen){seen=left;moved=true;fresh=2;sample=left+held-.9f*extra;heldThen=held;}
  else if(fresh>0){if(abs(held-heldThen)>3)fresh=0;else if(!--fresh&&sample>200&&sample<1400){if(!own||(fabsf(sample-own)>20&&++odd>1)){own=sample;odd=0;}else if(fabsf(sample-own)<=20)odd=0;}}
  if(!own)return extra;
  const int want=lead(room,block),now=togo(held),roof=std::max(0,std::min(most,int((cap-own)/.9f)));auto put=[&](float v){const int n=std::max(0,std::min(roof,int(ceilf(v))));if(n!=extra){extra=n;moved=false;since=t;}};
  if(extra>roof){surplus=-1;if(moved&&t-since>=.4f){extra=std::max(roof,extra-8);moved=false;since=t;}return extra;}                    // over the ceiling: down by 7 MB each time the game has looked
  if(now<std::max(0,want-24)){surplus=-1;put((held+want+60-own)/.9f);return extra;}                          // more is needed: at once and all of it
  if(now<=want+160){surplus=-1;return extra;}
  if(surplus<0)surplus=t;
  if(!extra||!moved||t-since<(room<700?.3f:2.f)||(room>=700&&t-surplus<20))return extra;            // less will do: only with little space left or after 20 s of it
  put(std::max({float(extra-64),(held+want+60-own)/.9f,((room<420?held:peak())-own)/.9f}));       // in small steps, never below what was held within the last minute
  return extra;
 }
};
static Brain brain;
// THE ARENA. Beside its picture the game loads every thing into one block of 160 MB (its part in main memory): a buddy allocator, 16 KB x 2^n,
// built once before the game starts. With the bigger share above twice as much stays loaded, the block fills up and breaks into pieces. When
// the next thing finds no piece large enough, the loader (D5AD70) throws away what it can until one is free, a thousand times, and then asks
// for 128 MB and 1 GB to be freed: the whole city goes. What cannot be thrown away still lies across the block, so the same thing fails
// again and again and nothing ever loads any more (Snow935, Snow938). The game never uses more than 160 MB of it, and rounding up to powers of two at
// most doubles that: 320 MB always have room. FusionFix (after 5.1.2) makes it 400 for the same reason; its number is left where it looks for
// it and the larger one wins. Costs 160 MB of address space. Only with MapMemory on.
struct Arena{int nodes,count,used;int by[16];unsigned short out[16],free[16],head[16];};           // at 1BB8A1C, in units of 16 KB
static const Arena* arenaAt(){return (const Arena*)((uintptr_t)GetModuleHandleW(nullptr)-0x400000+0x1bb8a1c);}
static int widest(const Arena* a){for(int i=15;i>=0;i--)if(a->free[i])return 16<<i;return 0;}         // KB
struct Refused{volatile LONG n,threw;int index,kind,archive,kb;DWORD row[6];};static Refused refused={};   // what found no room: the last one
#ifndef BUDGET_ALONE
static uintptr_t arenaBack=0;static bool grown=false;
static __declspec(naked) void arenaSize(){__asm{cmp edi,50000h
 jae enough
 mov edi,50000h
 enough: jmp dword ptr [arenaBack]}}
typedef bool(__fastcall* Room_t)(void*,void*,BYTE*,BYTE*);static Room_t Room_og=nullptr;
static bool __fastcall Room_hk(void* self,void* edx,BYTE* job,BYTE* row){
 const int had=arenaAt()->used;const bool ok=Room_og(self,edx,job,row);const int gone=(had-arenaAt()->used)/64;if(gone>4&&gone>refused.threw)InterlockedExchange(&refused.threw,gone);
 if(!ok){const DWORD f=*(DWORD*)row;refused.index=*(WORD*)(job+8);refused.kind=row[0x17];refused.archive=row[4];refused.kb=row[0xf]>>5&1?int((f&0x7ff)<<((f>>11&15)+8))>>10:int(f>>10);memcpy(refused.row,row,24);InterlockedIncrement(&refused.n);}
 return ok;
}
static void arena(){                    // at start, before the game's own set-up code runs
 if(!g_exeOk)return;const std::string ini=g_dir+"..\\VIWinter\\VIWinter.ini";if(!GetPrivateProfileIntA("Winter","MapMemory",6000,ini.c_str())||!GetPrivateProfileIntA("Winter","Enabled",1,ini.c_str())){Log("arena: left as it is (MapMemory or Enabled is 0)");return;}
 static const BYTE size[]={0x77,0x0F,0x72,0x08,0x81,0xFA,0x80,0x99,0x99,0x59,0x73,0x05,0xBF,0x00,0x08,0x02,0x00};const uintptr_t b=(uintptr_t)GetModuleHandleW(nullptr)-0x400000;
 if(*(DWORD*)(b+0x1bb6900)&4){Log("arena: already built when we came (%d MB)",(arenaAt()->count+1)/64);return;}
 if(!Site::ours(0x4010DD,size,sizeof size,"arena of the loader","It keeps its 160 MB: with much of the city loaded it can fill up"))return;
 arenaBack=b+0x4010EE;static const BYTE none[2]={0x90,0x90};if(!Site::jump(0x4010E9,(void*)arenaSize,5))return;Site::write(Site::at(0x4010E7),none,2);Site::write(Site::at(0x4010DD),none,2);grown=true;Log("arena: 320 MB asked for instead of 160");
}
// THE GENERAL HEAP. Everything that is not a loaded thing (scripts, lists, objects, the shells of models) comes out of one block of 100 MB, taken once
// before the game starts (402890). It never grows. Snow1672: at the 25th load of one session the game asked it for 266 KB of script, got nothing and
// copied to address 0 without a look (9F969A). VIWinter.ini GeneralHeap = its size in MB, 100 to 256; 100 or less = as the game has it. Works with winter off too.
static const DWORD* heapAt(){return (const DWORD*)((uintptr_t)GetModuleHandleW(nullptr)-0x400000+0x1bb6908);}      // +4C size, +54 used, +98 free, in bytes
static void heap(){                     // at start: the same function as the arena (401050) makes this block, just before it
 if(!g_exeOk)return;const uintptr_t b=(uintptr_t)GetModuleHandleW(nullptr)-0x400000;const int mb=std::min(256,(int)GetPrivateProfileIntA("Winter","GeneralHeap",160,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str()));
 if(mb<=100){Log("general heap: left at the game's 100 MB (GeneralHeap=%d)",mb);return;}
 if(*(DWORD*)(b+0x1bb6900)&1){Log("general heap: already built when we came (%.0f MB)",heapAt()[0x4C/4]/1048576.f);return;}
 static const struct{DWORD op;BYTE code;DWORD number;}s[4]={{0x40290D,0x68,0x40290E},{0x402914,0xC7,0x40291A},{0x40293C,0x68,0x40293D},{0x402950,0x68,0x402951}};      // what Windows is asked for, the size it notes, the message, the block it builds
 const DWORD was=0x6400000,now=DWORD(mb)<<20;
 for(const auto& q:s)if(*Site::at(q.op)!=q.code||!Site::same(Site::at(q.number),(const BYTE*)&was,4)){Site::back(q.op,"general heap","It keeps the size it has: after very many loads in one session it can fill up");return;}
 if(*(DWORD*)Site::at(0x402916)!=DWORD(b+0x1bb6958)){Site::back(0x402914,"general heap","It keeps the size it has");return;}
 for(int i=0;i<4;i++)if(!Site::write(Site::at(s[i].number),&now,4)){while(i--)Site::write(Site::at(s[i].number),&was,4);return;}      // all four or none
 Log("general heap: %d MB asked for instead of 100",mb);
}
#endif
static void work(){Short::guard("map memory",[]{
 const uintptr_t b=(uintptr_t)GetModuleHandleW(nullptr)-0x400000;DWORD said=0,short_=0;int hold[5]={},lost=0,lostLeft=0;float lostAt=-99,loadAt=-99;LONG loads=g_worldLoads;const DWORD first=GetTickCount();
 const BYTE* cache=(BYTE*)(b+0x1c58bb0);const float* eye=(float*)(b+0x128e340);float at[3]={},jump=-1;int came=0,before=0,rows=0,wanted=0,tight=1<<20,topFull=0;
 {const int q=*(int*)(b+0x106b56c),i=q+3*(3+4*(*(int*)(b+0x17ed950)+2*int(*(BYTE*)(b+0x17ed949))));if(q>=0&&q<3&&i>=0&&i<N)rows=i;}
 for(UINT beat=0;run;beat++,Sleep(50)){              // twenty times a second: while the game loads it takes a hundred megabytes in half a second
  if(beat%8==0)look();const float t=(GetTickCount()-first)*.001f;const int video=int(*(volatile long long*)(cache+0x40268)>>20),held=std::max(video,int(*(volatile long long*)(cache+0x402c8)>>20));
  left=*(volatile int*)(b+0x103e8fc)>>20;used=video;lowRoom=std::min(lowRoom,room);if(used>200)lowLeft=std::min(lowLeft,left);
  if(beat%8==0){const Arena* a=arenaAt();brain.see(held,room,a->used/64,(a->count+1)/64);}
  if(!brain.own&&rows&&held>100)brain.own=.9f*(int(*(volatile long long*)(b+0x17f5980)>>20)+int(was[rows]>>20));        // the row the game reads for a card of 1 GB and more; its own number corrects it
  set(brain.think(t,left,held,room,block,most));
  if(beat%8)continue;
  hold[(beat/8)%5]=held;{int most5=0;for(int h:hold)most5=std::max(most5,h);                    // the city thrown out: within two seconds, and no jump. Said 20 s later: a game that closes does the same, and so does a load, a new game or the way into an episode (Snow1304): there it is right
   if(loads!=g_worldLoads){loads=g_worldLoads;loadAt=t;}if(lost&&fabsf(loadAt-lostAt)<25){Log("map memory: %d MB put away for a load",lost);lost=0;}
   if(!lost&&most5-held>250&&held>200&&(jump<0||t-jump>10)&&t-lostAt>10){lost=most5-held;lostLeft=held;lostAt=t;}
   if(lost&&t-lostAt>20){Log("FAULT map memory: %d MB put away within two seconds, %d MB still held then, %d now, %d to go, %.0f the game's own, %d on top",lost,lostLeft,held,left,brain.own,extra);lost=0;}}
  if(room<500&&GetTickCount()-short_>60000){short_=GetTickCount();Log("FAULT address space: only %d MB free, %d MB held (most %d), at most %.0f from here",room,held,brain.top,brain.cap);}
  const int asked[2]={*(volatile int*)(b+0x103e908),*(volatile int*)(b+0x103e910)};wanted=std::max(wanted,asked[0]);
  const float dx=eye[0]-at[0],dy=eye[1]-at[1];if(dx*dx+dy*dy>150*150){jump=t;came=0;}else came+=std::max(0,held-before);
  memcpy(at,eye,sizeof at);before=held;
  if(jump>=0&&t-jump>5){if(came<8&&held<600&&left>60)Log("FAULT map loader: %.0f s after the jump to %.0f %.0f only %d MB came in, %d MB held, %d to go, %d things wait to be thrown away, %d things asked for now, %d of them first",t-jump,at[0],at[1],came,held,left,*(volatile int*)(cache+0x40148),asked[0],asked[1]);jump=came<8&&held<600?t:-1;}
  const Arena* ar=arenaAt();const int full=ar->used/64,wide=widest(ar);tight=std::min(tight,wide);topFull=std::max(topFull,full);
  static LONG told=0;if(refused.n!=told){Log("FAULT arena: no room for thing %d (kind %d, archive %d, %d KB, row %08X %08X %08X %08X %08X %08X), %ld times so far; %d of %d MB taken, largest piece free %d KB",refused.index,refused.kind,refused.archive,refused.kb,refused.row[0],refused.row[1],refused.row[2],refused.row[3],refused.row[4],refused.row[5],refused.n,full,(ar->count+1)/64,wide);told=refused.n;}
  static LONG heapTold=-1;if(used>200&&GetTickCount()-said>10000&&heapTold!=g_worldLoads){heapTold=g_worldLoads;const DWORD* h=(const DWORD*)(b+0x1bb6908);Log("general heap: %.0f MB, %.1f used, %.1f free (load %ld)",h[0x4C/4]/1048576.f,h[0x54/4]/1048576.f,h[0x98/4]/1048576.f,(long)g_worldLoads);}
  if(GetTickCount()-said>10000){said=GetTickCount();Log("map memory: %d MB in use, %d MB to go, %d MB on top of the game's own, address space %d MB free (block %d); lowest %d to go, %d free; %d held, %.0f own, %d by our sum, %d things asked for at most; arena %d MB, %d taken (most %d), largest piece free %d KB (least %d), %ld refused, up to %ld MB thrown away for one thing; ceiling %.0f, most held %d",used,left,extra,room,block,lowLeft,lowRoom,held,brain.own,brain.togo(held),wanted,(ar->count+1)/64,full,topFull,wide,tight,refused.n,refused.threw,brain.cap,brain.top);wanted=0;}
 }
});}
static void start(){
 if(run)return;char s[16]="";GetPrivateProfileStringA("Winter","MapMemory","6000",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());most=std::max(0,std::min(12000,atoi(s)));
 if(!most){Log("map memory: left to the game");return;}
 if(!find()){Log("map memory: another version of the game, left alone");return;}
 {const long long card=*(volatile long long*)((uintptr_t)GetModuleHandleW(nullptr)-0x400000+0x17ed968)>>20;if(card>256)most=std::min<int>(most,int(card/2));}

#ifndef BUDGET_ALONE
 {static const BYTE room[]={0x53,0x8B,0x5C,0x24,0x0C,0x55,0x8B,0x6C,0x24,0x0C,0x56,0x33,0xC0,0x57};Site::hook(0xD5AD70,room,sizeof room,(void*)Room_hk,(void**)&Room_og,"room for a thing to load","The log does not name what found no room");}
#endif
 lean=IsRemix();run=true;std::thread(work).detach();Log("map memory: may grow by %d MB",most);
}
}
