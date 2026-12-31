#pragma once
// (1.5) One bank per save: which save GTA IV has just read or written, for VIBank.cs. The saves are never touched; SaveRead() sets old model numbers right in memory.
//  0x5C1980 starts every session (dl = 1: a save follows). 0x8CB530 reads the save into the game (0x116D27D = 0: for real, not the sizing pass).
//  0x8C93D1 is the one place where a save has been written well. 0x1173100 = the file's name (SGTA4nn) in both cases, autosave included.
namespace SaveBook {
static bool on=false;static volatile LONG sessions=0,state=0,saves=0;static char loaded[32]="",written[32]="";static DWORD size=0;static unsigned long long sum=0;
static void* oStart=nullptr;typedef char(__cdecl* Read_t)(void*,int);static Read_t oRead=nullptr;
static void name(char* to){const char* s=(const char*)VA(0x1173100);int i=0;for(;i<31&&s[i]>=' '&&s[i]<127;i++)to[i]=s[i];to[i]=0;}
static void __cdecl starts(int withSave){InterlockedExchange(&state,(withSave&0xFF)?1:0);InterlockedIncrement(&sessions);Log("save book: session %ld, %s",sessions,(withSave&0xFF)?"a save follows":"a new game");}
static __declspec(naked) void hStart(){__asm{
  pushad
  pushfd
  push edx
  call starts
  add esp,4
  popfd
  popad
  jmp dword ptr [oStart]
}}
static unsigned long long fnv(const BYTE* p,DWORD n){unsigned long long h=14695981039346656037ULL;for(DWORD i=0;i<n;i++)h=(h^p[i])*1099511628211ULL;return h;}
static char __cdecl hRead(void* buf,int check){
 bool real=false;char nm[32]="";
 __try{const DWORD* b=(const DWORD*)buf;real=*(const char*)VA(0x116D27D)==0&&b&&b[0]&&b[1]>1024&&b[1]<64u*1024*1024;
  if(real){name(nm);size=b[1];sum=fnv((const BYTE*)b[0],b[1]);}}__except(EXCEPTION_EXECUTE_HANDLER){sum=0;}
 const char r=oRead(buf,check);if(real&&r)SaveRead();
 if(real&&r){strcpy_s(loaded,nm);InterlockedExchange(&state,2);Log("save book: %s read (%lu bytes)",loaded,size);}
 return r;}
static void __cdecl isWritten(){*(BYTE*)VA(0x1173116)=1;name(written);InterlockedIncrement(&saves);Log("save book: %s written",written);}
static __declspec(naked) void hWritten(){__asm{
  pushfd
  pushad
  call isWritten
  popad
  popfd
  ret
}}
static void init(){
 static const char* const then="All saves share one bank";
 static const BYTE a[]={0x83,0xEC,0x08,0x53,0x56,0x57,0x8B,0x3D},b[]={0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x81,0xEC,0xCC,0x01,0x00,0x00};
 BYTE c[7]={0xC6,0x05,0,0,0,0,0x01};*(DWORD*)(c+2)=(DWORD)VA(0x1173116);
 if(!Site::ours(0x8C93D1,c,sizeof c,"save book, written",then))return;
 if(!Site::hook(0x5C1980,a,sizeof a,(void*)&hStart,&oStart,"save book, session",then)||!Site::hook(0x8CB530,b,sizeof b,(void*)&hRead,(void**)&oRead,"save book, read",then))return;
 BYTE d[7]={0xE8,0,0,0,0,0x90,0x90};const int go=int((const BYTE*)&hWritten-(Site::at(0x8C93D1)+5));memcpy(d+1,&go,4);
 if(!Site::write(Site::at(0x8C93D1),d,sizeof d))return;Site::taken++;on=true;Log("save book: on");}
}
// v: 0 sessions, 1 state (0 new game, 1 a save is being read, 2 read), 2 saves written, 3 a save is being written now, 4 size and 5/6 sum of the save read
extern "C" __declspec(dllexport) int __cdecl MM_SaveBook(int* v,char* loaded32,char* written32){
 if(!SaveBook::on||!v||!loaded32||!written32)return 0;
 v[0]=SaveBook::sessions;v[1]=SaveBook::state;v[2]=SaveBook::saves;v[3]=*(const int*)VA(0x1172F54)!=0;v[4]=(int)SaveBook::size;v[5]=(int)(SaveBook::sum&0xFFFFFFFFu);v[6]=(int)(SaveBook::sum>>32);
 memcpy(loaded32,SaveBook::loaded,32);memcpy(written32,SaveBook::written,32);return 1;}
// test runs only (winter_test.flag in the game folder; NF_HEADLESS never came through, Steam starts the game): GTA IV's own way to a new game, as after a load that failed (0x5C2510, step 3)
extern "C" __declspec(dllexport) int __cdecl MM_TestNewGame(){
 if(GetFileAttributesA((g_dir+"..\\winter_test.flag").c_str())==INVALID_FILE_ATTRIBUTES||!SaveBook::on)return 0;
 typedef void(__fastcall* Fade_t)(void*,void*,int,int,int);typedef void(__cdecl* Close_t)();
 ((Fade_t)VA(0x9B6740))((void*)VA(0x128E310),nullptr,0,0,1);*(int*)VA(0x1BB564C)=3;*(char*)VA(0x18B6EFC)=1;((Close_t)VA(0x5A2A80))();Log("save book: test, a new game asked for");return 1;}
static void StSaveBook(){__try{SaveBook::init();}__except(EXCEPTION_EXECUTE_HANDLER){Log("save book: exception - all saves share one bank");}}
