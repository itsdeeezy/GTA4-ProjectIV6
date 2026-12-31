// (1.5, run Snow1494: after a load no .NET script ran any more, the whole mod was gone until the game was started again.)
// A load kills ScriptHook's threads. Its watcher thread asks once a second whether the game has started anew, and the Complete Edition
// adapter (aCompleteEditionHook.asi +0x1670) answers by comparing the address of the player's record with the one it saw last. The new
// record can get the address of the old one; if no question fell into the moment without a player, "nothing changed" is the answer for
// good and the scripts never start. Here: scripts dead for 3 to 6 s while a player is there = the adapter's memory is wiped, so its next answer
// is "changed" and ScriptHook starts them the way it always does. Nothing is done when they come back by themselves (2 to 4 s).
namespace ScriptsBack{
static BYTE *sh=nullptr,*ce=nullptr;static int* lastIdx=nullptr;static DWORD* lastPtr=nullptr;
static bool same(const BYTE* p,const BYTE* s,int n){__try{return memcmp(p,s,n)==0;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static bool find(){
 static const BYTE a[]={0x8B,0x04,0xB7,0x3B,0x35},c[]={0x89,0x35},d[]={0xA3};
 if(!same(ce+0x1719,a,5)||!same(ce+0x1724,c,2)||!same(ce+0x172A,d,1)||ce[0x16E9]!=0xA1)return false;
 static const BYTE at[]={0x33,0xC0,0x39,0x81,0xB0,0,0,0};if(!same(sh+0x15FD0,at,8))return false;      // "is this thread in the game's list"
 lastIdx=*(int**)(ce+0x171E);lastPtr=*(DWORD**)(ce+0x172B);return true;
}
// the player's record as the adapter reads it; 0 = none
static DWORD player(int& idx){
 __try{BYTE* p=**(BYTE***)(ce+0x16EA);if(!p)return 0;idx=**(int**)(p+1);return idx<0||idx>31?0:(*(DWORD**)(p+0x10))[idx];}__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
// registered script threads: how many, and how many of them sit in the game's list
static int threads(int& on){
 on=0;__try{DWORD *b=*(DWORD**)(sh+0x4FE38),*e=*(DWORD**)(sh+0x4FE3C);int n=0;for(;b&&b<e&&n<256;b++,n++)if(*b&&*(DWORD*)(*b+0xB0))on++;return n;}
 __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
static DWORD WINAPI watch(LPVOID){
 for(int t=0;t<1200&&!ce;t++){ce=(BYTE*)GetModuleHandleA("aCompleteEditionHook.asi");if(!ce)Sleep(100);}
 if(!ce||!find()){Log("scripts back: %s - off",ce?"another adapter or ScriptHook":"no Complete Edition adapter");return 0;}
 // test runs: VIMinimap\\scriptmiss.flag, or scriptmiss.txt beside the game (asked again at every load) = the load is one the watcher misses
 auto ask=[]{return GetFileAttributesA((g_dir+"scriptmiss.flag").c_str())!=INVALID_FILE_ATTRIBUTES||GetFileAttributesA((g_dir+"..\\scriptmiss.txt").c_str())!=INVALID_FILE_ATTRIBUTES;};
 bool miss=ask();
 Log("scripts back: watching%s",miss?" (test: every restart is hidden from ScriptHook)":"");
 DWORD dead=0,since=0,old=0,was=0,mem=0;int loads=0,helped=0;bool seen=false,told=false;
 for(;;){
  Sleep(dead?(miss?2:100):250);
  int on,idx=-1;const int n=threads(on);const DWORD p=player(idx),now=GetTickCount();if(!n)continue;
  if(on){
   if(dead){Log("scripts back: running again %.1f s after they stopped, player record %08X -> %08X%s (load %d, helped %d)",(now-dead)/1000.f,old,p,old==p?", the SAME address":"",loads,helped);dead=0;}
   was=p?p:was;continue;
  }
  if(!was)continue;                             // never ran yet: the first start is ScriptHook's own business
  if(!dead){dead=now?now:1;since=0;old=was;mem=*lastPtr;seen=told=false;loads++;miss=ask();Log("scripts back: the scripts stopped (load %d%s)",loads,miss?", test: hidden from ScriptHook":"");}
  if(*lastPtr!=mem)seen=true;                   // the adapter has asked in between and will answer "changed" by itself
  if(!p){since=0;continue;}
  if(!since)since=now?now:1;
  // Snow1550: the new record had the old address in 10 of 11 loads. Then, and when the adapter has noticed nothing, 3 s are enough
  const int limit=!seen&&p==old?3000:6000,gone=int(now-since);
  if(miss&&!told&&gone<limit){*lastPtr=p;*lastIdx=idx;}
  if(gone>=limit){helped++;told=true;Log("scripts back: a player for %.1f s and no script (record %08X, the adapter remembers %08X) - ScriptHook is told to start them",gone/1000.f,p,*lastPtr);*lastIdx=-2;since=now?now:1;}
 }
}
static void start(BYTE* h){
 if(IniF("Safety","ScriptsBack",1)<.5f){Log("scripts back: [Safety] ScriptsBack = 0 - off");return;}
 sh=h;HANDLE t=CreateThread(nullptr,0,watch,nullptr,0,nullptr);if(t)CloseHandle(t);
}
}
