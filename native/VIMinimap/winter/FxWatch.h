// QA runs with the test word fxlog=1 (winter_tune.txt): which effects the game itself starts, by the hash of their name and the place in its code, every two seconds.
// Our own puffs beside it, by kind. Only looks: nothing is changed. The hook is set the first time the word is read. 1.2.0.59 only.
namespace FxWatch {
typedef void*(__fastcall* Start)(void*,void*,void*,DWORD,bool*,float,int);static Start og=nullptr;static std::mutex gate;static std::map<std::pair<DWORD,DWORD>,int> seen;
static void* __fastcall hk(void* m,void* e,void* key,DWORD h,bool* made,float reach,int more){void* r=og(m,e,key,h,made,reach,more);const DWORD from=DWORD(uintptr_t(_ReturnAddress())-VA(0x400000)+0x400000);{std::lock_guard<std::mutex> l(gate);if(seen.size()<200)seen[{h,from}]++;}return r;}
static bool known(const BYTE* at){static const BYTE is[]={0x53,0x55,0x8B,0x6C,0x24,0x14,0x56,0x57};__try{return !memcmp(at,is,sizeof is);}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static void tick(){
 if(T_fxlog<.5f)return;static bool tried=false;
 if(!tried){tried=true;BYTE* at=(BYTE*)VA(0xAA0380);const bool ok=known(at)&&MH_CreateHook(at,(void*)&hk,(void**)&og)==MH_OK&&MH_EnableHook(at)==MH_OK;Log("effects of the game: watching %d",ok);}
 static ULONGLONG next=0;const ULONGLONG now=GetTickCount64();if(now<next)return;next=now+2000;
 char b[1400];int n=0;{std::lock_guard<std::mutex> l(gate);for(auto& s:seen)if(n<1200)n+=sprintf(b+n," %08X at %X x%d",s.first.first,s.first.second,s.second);seen.clear();}
 int kind[5]={};for(UINT i=0;i<Blow::np;i++)if(Blow::puffs[i].kind<5)kind[Blow::puffs[i].kind]++;
 Log("effects of the game:%s; ours in the air: sheets %d sprays %d creeping %d lying %d drops %d",n?b:" none",kind[0],kind[1],kind[2],kind[3],kind[4]);
}
}
