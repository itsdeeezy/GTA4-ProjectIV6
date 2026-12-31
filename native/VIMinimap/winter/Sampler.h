// QA runs only (winter_test.flag): where do the game's busy threads spend their time? Every 3 ms each of the four busiest
// threads is stopped for a moment and its address noted; a waiting thread is noted at the first caller outside Windows.
// Every 10 s the table goes to VIMinimap.log. Never runs in a player's game.
namespace Sampler {
struct Who{DWORD id;HANDLE h;ULONGLONG cpu;double share;std::map<std::string,int> at,mod;int n,wait;std::map<DWORD,int> ours;int in;};
static std::string name(DWORD ip,bool fine){
 HMODULE m=nullptr;char b[MAX_PATH]="?";
 if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)ip,&m))return "managed code";
 GetModuleFileNameA(m,b,MAX_PATH);const char* s=strrchr(b,'\\');std::string r=s?s+1:b;
 if(fine){char t[24];sprintf_s(t,"+%06X",UINT(ip-DWORD(m))&~0xFu);r+=t;}return r;
}
static int callers(DWORD* sp,DWORD* ret){
 int depth=0;DWORD exe=(DWORD)GetModuleHandleA(nullptr);
 __try{for(int i=0;i<400&&depth<12;i++){DWORD v=sp[i];if(v>exe+0x1000&&v<exe+0x1000000)ret[depth++]=v;}}__except(EXCEPTION_EXECUTE_HANDLER){}
 return depth;
}
// The innermost caller inside this .asi (a stack word right after a call instruction): what our own code costs with everything it calls.
static BYTE* self0=nullptr;static DWORD selfN=0;
static DWORD mine(DWORD ip,DWORD* sp){
 if(ip-(DWORD)self0<selfN)return ip-(DWORD)self0;
 __try{for(int i=0;i<700;i++){DWORD o=sp[i]-(DWORD)self0;if(o<0x1010||o>=selfN)continue;BYTE* r=self0+o;if(r[-5]==0xE8||r[-2]==0xFF||r[-3]==0xFF||r[-6]==0xFF)return o;}}__except(EXCEPTION_EXECUTE_HANDLER){}
 return 0;
}
static DWORD WINAPI loop(void*){Short::guard("sampler",[]{
 {MEMORY_BASIC_INFORMATION mi;VirtualQuery((void*)&loop,&mi,sizeof mi);self0=(BYTE*)mi.AllocationBase;auto* nt=(IMAGE_NT_HEADERS*)(self0+((IMAGE_DOS_HEADER*)self0)->e_lfanew);
  IMAGE_SECTION_HEADER* t=IMAGE_FIRST_SECTION(nt);selfN=t->VirtualAddress+t->Misc.VirtualSize;}     // code only
 static std::vector<Who> who;DWORD me=GetCurrentThreadId(),pick=0,out=GetTickCount();
 for(;;){
  DWORD now=GetTickCount();
  static int label=0;if(!pick||now-pick>10000||label!=int(T_mark)){
   if(!who.empty())for(auto& w:who){
    if(w.n<200)continue;
    std::vector<std::pair<int,std::string>> a,b;for(auto& x:w.at)a.push_back({x.second,x.first});for(auto& x:w.mod)b.push_back({x.second,x.first});
    std::sort(a.rbegin(),a.rend());std::sort(b.rbegin(),b.rend());
    std::string line;for(size_t i=0;i<b.size()&&i<7;i++){char t[90];sprintf_s(t," %s %.0f%%",b[i].second.substr(0,60).c_str(),100.*b[i].first/w.n);line+=t;}
    Log("sampler thread %u cpu %.0f%% waiting %.0f%% |%s",w.id,100*w.share,100.*w.wait/w.n,line.c_str());
    line.clear();for(size_t i=0;i<a.size()&&i<14;i++){char t[90];sprintf_s(t," %s %.1f",a[i].second.substr(0,60).c_str(),100.*a[i].first/w.n);line+=t;}
    Log("sampler   hot %s",line.c_str());
    if(w.in){FILE* f=nullptr;if(!fopen_s(&f,(g_dir+"..\\scripts\\sampler_ours.log").c_str(),"a")&&f){fprintf(f,"%d %u %d %d",label,w.id,w.n,w.in);for(auto& x:w.ours)fprintf(f," %X:%d",x.first,x.second);fputc('\n',f);fclose(f);}}
   }
   for(auto& w:who)CloseHandle(w.h);who.clear();label=int(T_mark);
   std::vector<Who> all;HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);THREADENTRY32 e={sizeof e};
   if(Thread32First(s,&e))do{if(e.th32OwnerProcessID==GetCurrentProcessId()&&e.th32ThreadID!=me){
    HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,e.th32ThreadID);if(!h)continue;
    FILETIME c,x,k,u;GetThreadTimes(h,&c,&x,&k,&u);all.push_back({e.th32ThreadID,h,(ULONGLONG(k.dwHighDateTime)<<32|k.dwLowDateTime)+(ULONGLONG(u.dwHighDateTime)<<32|u.dwLowDateTime),0});
   }}while(Thread32Next(s,&e));CloseHandle(s);
   Sleep(500);
   for(auto& w:all){FILETIME c,x,k,u;GetThreadTimes(w.h,&c,&x,&k,&u);ULONGLONG t=(ULONGLONG(k.dwHighDateTime)<<32|k.dwLowDateTime)+(ULONGLONG(u.dwHighDateTime)<<32|u.dwLowDateTime);w.share=double(t-w.cpu)/5.e6;}
   std::sort(all.begin(),all.end(),[](const Who& a,const Who& b){return a.share>b.share;});
   for(size_t i=0;i<all.size();i++)if(i<4)who.push_back(all[i]);else CloseHandle(all[i].h);
   pick=GetTickCount();
  }
  for(auto& w:who){
   CONTEXT c={};c.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;DWORD ip=0,own=0,ret[12]={};int depth=0;
   if(SuspendThread(w.h)==DWORD(-1))continue;
   if(GetThreadContext(w.h,&c)){ip=c.Eip;
    // Raw stack words that point into code: good enough to find who waits. No locks may be taken while the thread is stopped.
    depth=callers((DWORD*)c.Esp,ret);own=mine(ip,(DWORD*)c.Esp);
   }
   ResumeThread(w.h);if(!ip)continue;
   w.n++;if(own){w.in++;w.ours[own]++;}std::string m=name(ip,false);
   bool idle=!_stricmp(m.c_str(),"ntdll.dll")||!_stricmp(m.c_str(),"win32u.dll")||!_stricmp(m.c_str(),"wow64cpu.dll");
   if(idle){w.wait++;m="wait";}
   w.mod[m]++;w.at[idle?"wait<"+(depth?name(ret[0],true):std::string("?")):name(ip,true)]++;
  }
  Sleep(3);
 }
});return 0;}
static void start(){static bool on=false;if(on)return;on=true;CloseHandle(CreateThread(nullptr,0,loop,nullptr,0,nullptr));}
}
