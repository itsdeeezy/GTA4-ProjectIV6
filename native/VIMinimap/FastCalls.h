// Direct native calls for .NET scripts (scripts\VIFast.cs).
// ScriptHookDotNet hands every native call to GTA IV's main thread: two thread switches, the arguments serialised to
// another app domain and back, 10-15 us each and about 600 a frame. While a script ticks, the main thread is parked
// inside ScriptHook waiting for it, so the call can run on the script's own thread instead. The game keeps its
// allocator and current script in thread-local storage: the script thread borrows the main thread's block for the call.
namespace Fast{
static volatile LONG open=0;                 // 1 only while the main thread waits for a .NET script
static void* block=nullptr;                  // the main thread's TLS block of GTAIV.exe
static DWORD slot=~0u;static volatile DWORD mainId=0;static volatile LONG begins=0,ends=0;
static bool wanted=true;
typedef DWORD(__fastcall* Run_t)(void* self,void* edx,DWORD arg);
static Run_t runOg=nullptr;static BYTE* net=nullptr;static DWORD netSize=0;
static bool ready(){
 if(slot!=~0u)return wanted;
 auto* nt=(IMAGE_NT_HEADERS*)(g_base+((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
 DWORD rva=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS].VirtualAddress;
 if(!rva){wanted=false;slot=0;return false;}
 slot=*(DWORD*)(uintptr_t)((IMAGE_TLS_DIRECTORY*)(g_base+rva))->AddressOfIndex;
 wanted=IniF("Safety","FastScripts",1)>.5f&&slot<64;
 Log("fast script calls: %s (tls slot %lu)",wanted?"ready":"off",slot);
 return wanted;
}
// ScriptHook's NativeThread::Run: the game's script update runs ScriptHookDotNet's thread through it, on the main thread. While that
// thread's Run is on the stack a .NET script has the turn, so the window is open exactly here.
static DWORD __fastcall threadRun(void* self,void* edx,DWORD arg){
 if(!net){net=(BYTE*)GetModuleHandleA("ScriptHookDotNet.asi");if(net)netSize=((IMAGE_NT_HEADERS*)(net+((IMAGE_DOS_HEADER*)net)->e_lfanew))->OptionalHeader.SizeOfImage;}
 if(!net||(DWORD)(*(BYTE**)self-net)>=netSize||!ready()||Frost::T_slow>.5f||open)return runOg(self,edx,arg);
 DWORD me=GetCurrentThreadId();static DWORD who=0;static int told=0;
 if(who!=me&&told<6){told++;who=me;Log("fast script calls: scripts run on thread %lu",me);}
 mainId=me;InterlockedIncrement(&begins);
 block=((void**)__readfsdword(0x2C))[slot];InterlockedExchange(&open,block?1:0);
 DWORD r=0;
 __try{r=runOg(self,edx,arg);}__finally{InterlockedExchange(&open,0);InterlockedIncrement(&ends);}
 return r;
}
// Keys: the same few are polled by every script; one real read per key and script turn. Only script threads during their turn.
bool scriptTurn(LONG& turn){turn=begins;return open&&GetCurrentThreadId()!=mainId;}
static SHORT(WINAPI* keyOg)(int)=nullptr;
static SHORT WINAPI key(int vk){
 static struct{LONG turn;SHORT v;}c[256];LONG t;
 if((unsigned)vk>255||!scriptTurn(t))return keyOg(vk);
 if(c[vk].turn!=t){c[vk].v=keyOg(vk);c[vk].turn=t;}
 return c[vk].v;
}
static void keys(){
 HMODULE u=GetModuleHandleA("user32.dll");void* f=u?(void*)GetProcAddress(u,"GetAsyncKeyState"):nullptr;
 bool ok=f&&MH_CreateHook(f,(void*)&key,(void**)&keyOg)==MH_OK&&MH_EnableHook(f)==MH_OK;
 Log("fast script calls: key reads %s",ok?"shared":"as before");
}
static void install(BYTE* sh){                // ScriptHook 0.5.1 only (bytes checked)
 BYTE* f=sh+0x15F10;static const BYTE sig[]={0x56,0x8B,0xF1,0x8B,0x0D},sig2[]={0x8B,0x01,0x8B,0x50,0x14,0x57,0xFF,0xD2};
 if(memcmp(f,sig,5)||memcmp(f+9,sig2,8)){Log("fast script calls: another ScriptHook - off");return;}
 if(MH_CreateHook(f,(void*)&threadRun,(void**)&runOg)!=MH_OK||MH_EnableHook(f)!=MH_OK){Log("fast script calls: hook failed - off");return;}
 Log("fast script calls: hooked");keys();
}
static DWORD run(void(__cdecl* fn)(void*),void* args){
 DWORD bad=0;__try{fn(args);}__except(EXCEPTION_EXECUTE_HANDLER){bad=GetExceptionCode();}
 return bad;
}
// Diagnostics: a script called while the window was shut - where is the main thread? Nothing is logged or allocated while it is suspended.
static void probe(){
 static volatile LONG n=0;static volatile DWORD last=0;DWORD now=GetTickCount();
 if(now-last<4000||n>=12||!mainId)return;last=now;InterlockedIncrement(&n);
 HANDLE t=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,0,mainId);if(!t)return;
 static DWORD st[4096];DWORD got=0,eip=0;CONTEXT c;memset(&c,0,sizeof c);c.ContextFlags=CONTEXT_CONTROL;
 LONG b=begins,e=ends,o=open;
 if(SuspendThread(t)!=(DWORD)-1){
  if(GetThreadContext(t,&c)){eip=c.Eip;__try{for(;got<4096;got++)st[got]=((DWORD*)c.Esp)[got];}__except(EXCEPTION_EXECUTE_HANDLER){}}
  ResumeThread(t);
 }
 CloseHandle(t);
 char out[1500];int k=sprintf_s(out,"fast probe %ld: caller %lu main %lu open %ld begins %ld ends %ld eip %08lX |",n,GetCurrentThreadId(),mainId,o,b,e,eip);
 HMODULE was=nullptr;int shown=0;
 for(DWORD i=0;i<got&&k<1380&&shown<40;i++){
  HMODULE m=nullptr;MEMORY_BASIC_INFORMATION mi;
  if(!VirtualQuery((void*)(uintptr_t)st[i],&mi,sizeof mi)||mi.State!=MEM_COMMIT||!(mi.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE|PAGE_EXECUTE_WRITECOPY))||mi.Type!=MEM_IMAGE)continue;
  m=(HMODULE)mi.AllocationBase;char f[MAX_PATH]="";GetModuleFileNameA(m,f,MAX_PATH);const char* s=strrchr(f,'\\');s=s?s+1:f;
  if(m==was&&_strnicmp(s,"scripthook",10)&&_strnicmp(s,"viminimap",9)&&_strnicmp(s,"gtaiv",5))continue;
  was=m;shown++;k+=sprintf_s(out+k,sizeof out-k," %.14s+%lX",s,st[i]-(DWORD)(uintptr_t)m);
 }
 Log("%s",out);
 if(n>4)return;
 HANDLE sn=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);THREADENTRY32 te;te.dwSize=sizeof te;DWORD ids[256];int q=0;
 if(sn!=INVALID_HANDLE_VALUE){for(BOOL g=Thread32First(sn,&te);g&&q<256;g=Thread32Next(sn,&te))if(te.th32OwnerProcessID==GetCurrentProcessId()&&te.th32ThreadID!=GetCurrentThreadId())ids[q++]=te.th32ThreadID;CloseHandle(sn);}
 HMODULE want[3]={GetModuleHandleA("ScriptHook.dll"),GetModuleHandleA("ScriptHookDotNet.asi"),nullptr};
 for(int j=0;j<q;j++){
  HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,0,ids[j]);if(!h)continue;
  got=0;eip=0;memset(&c,0,sizeof c);c.ContextFlags=CONTEXT_CONTROL;
  if(SuspendThread(h)!=(DWORD)-1){
   if(GetThreadContext(h,&c)){eip=c.Eip;__try{for(;got<4096;got++)st[got]=((DWORD*)c.Esp)[got];}__except(EXCEPTION_EXECUTE_HANDLER){}}
   ResumeThread(h);
  }
  CloseHandle(h);
  k=sprintf_s(out,"  thread %lu%s eip %08lX |",ids[j],ids[j]==mainId?" MAIN":"",eip);int hits=0;
  for(DWORD i=0;i<got&&k<1380&&hits<12;i++)for(int w=0;w<2;w++)if(want[w]){
   auto* nt=(IMAGE_NT_HEADERS*)((BYTE*)want[w]+((IMAGE_DOS_HEADER*)want[w])->e_lfanew);DWORD off=st[i]-(DWORD)(uintptr_t)want[w];
   if(off<nt->OptionalHeader.SizeOfImage){hits++;k+=sprintf_s(out+k,sizeof out-k," %s@%lu+%lX",w?"dotnet":"scripthook",i,off);}
  }
  if(hits)Log("%s",out);
 }
}
}
extern "C" __declspec(dllexport) void __cdecl IV6FastProbe(){Fast::probe();}
extern "C" __declspec(dllexport) volatile LONG* __cdecl IV6FastOpen(){return &Fast::open;}
// 0 = done, 1 = not now (use ScriptHookDotNet's own way), else the exception the native raised
extern "C" __declspec(dllexport) DWORD __cdecl IV6FastCall(void* fn,void* args){
 if(!Fast::open||!fn)return 1;
 void* mine=((void**)__readfsdword(0x2C))[Fast::slot];
 ((void**)__readfsdword(0x2C))[Fast::slot]=Fast::block;
 DWORD bad=Fast::run((void(__cdecl*)(void*))fn,args);
 ((void**)__readfsdword(0x2C))[Fast::slot]=mine;
 return bad;
}
