// Test runs only (winter_test.flag): what happened in a frame that took too long. A thread of ours sleeps until a frame lasts longer than usual (1.6 x the median, at least 20 ms); then it looks
// every 3 ms where the game's busiest threads stand, until the frame ends, and writes one line: how long, what was made in it, who waited where, and which threads of the 64-bit renderer worked.
// Nothing is stopped or asked in a normal frame. Stack words are copied while a thread stands still and looked up only after it goes on.
#pragma once
#include <tlhelp32.h>
namespace LongFrames {
static bool on=false;static DWORD drawer=0;static volatile LONG frame=0;static volatile LONG64 beganAt=0;static double usual=20;static LARGE_INTEGER hz={};
struct Made{int tex=0,buf=0;double texKB=0,bufKB=0,texMs=0,bufMs=0;};static Made made;static std::mutex gate;
struct Done{LONG frame=0;double ms=0,ours=0,present=0,meshKB=0;int meshes=0,mark=0;Made made;};static Done done;static std::atomic<LONG> closed{0};
static double nowQ(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return 1000.*double(t.QuadPart)/hz.QuadPart;}
static HRESULT(STDMETHODCALLTYPE* tex_og)(IDirect3DDevice9*,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DTexture9**,HANDLE*)=nullptr;
static HRESULT(STDMETHODCALLTYPE* vb_og)(IDirect3DDevice9*,UINT,DWORD,DWORD,D3DPOOL,IDirect3DVertexBuffer9**,HANDLE*)=nullptr;
static HRESULT(STDMETHODCALLTYPE* ib_og)(IDirect3DDevice9*,UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DIndexBuffer9**,HANDLE*)=nullptr;
static HRESULT STDMETHODCALLTYPE tex_hk(IDirect3DDevice9* d,UINT w,UINT h,UINT l,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DTexture9** t,HANDLE* s){const double t0=nowQ();const HRESULT r=tex_og(d,w,h,l,u,f,p,t,s);std::lock_guard<std::mutex> g(gate);made.tex++;made.texKB+=w*double(h)*(f==D3DFMT_DXT1?.5:f==D3DFMT_DXT3||f==D3DFMT_DXT5?1:4)*(l==1?1:1.33)/1024;made.texMs+=nowQ()-t0;return r;}
static HRESULT STDMETHODCALLTYPE vb_hk(IDirect3DDevice9* d,UINT n,DWORD u,DWORD f,D3DPOOL p,IDirect3DVertexBuffer9** b,HANDLE* s){const double t0=nowQ();const HRESULT r=vb_og(d,n,u,f,p,b,s);std::lock_guard<std::mutex> g(gate);made.buf++;made.bufKB+=n/1024.;made.bufMs+=nowQ()-t0;return r;}
static HRESULT STDMETHODCALLTYPE ib_hk(IDirect3DDevice9* d,UINT n,DWORD u,D3DFORMAT f,D3DPOOL p,IDirect3DIndexBuffer9** b,HANDLE* s){const double t0=nowQ();const HRESULT r=ib_og(d,n,u,f,p,b,s);std::lock_guard<std::mutex> g(gate);made.buf++;made.bufKB+=n/1024.;made.bufMs+=nowQ()-t0;return r;}
struct Thread{DWORD id;HANDLE h;ULONG64 was=0,got=0;double share=0;std::string name;int n=0,idle=0;std::map<std::string,int> at;};
static ULONG64 cycles(HANDLE h){ULONG64 c=0;QueryThreadCycleTime(h,&c);return c;}
static std::string called(HANDLE h){      // GetThreadDescription: how the renderer names its threads
 typedef HRESULT(WINAPI* F)(HANDLE,PWSTR*);static F f=(F)GetProcAddress(GetModuleHandleA("kernelbase.dll"),"GetThreadDescription");PWSTR w=nullptr;std::string s;if(f&&SUCCEEDED(f(h,&w))&&w){for(PWSTR p=w;*p;p++)s+=char(*p);LocalFree(w);}return s;}
static void crowd(DWORD pid,DWORD access,std::vector<Thread>& v){      // all threads of a program, those already known keep their count
 HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(s==INVALID_HANDLE_VALUE)return;THREADENTRY32 e={sizeof e};std::vector<Thread> w;
 if(Thread32First(s,&e))do{if(e.th32OwnerProcessID!=pid||e.th32ThreadID==GetCurrentThreadId())continue;bool have=false;for(auto& t:v)if(t.h&&t.id==e.th32ThreadID){w.push_back(t);t.h=nullptr;have=true;break;}if(have)continue;
  Thread t;t.id=e.th32ThreadID;t.h=OpenThread(access,FALSE,t.id);if(!t.h)continue;t.was=cycles(t.h);t.name=called(t.h);w.push_back(t);}while(Thread32Next(s,&e));CloseHandle(s);
 for(auto& t:v)if(t.h)CloseHandle(t.h);v.swap(w);
}
static DWORD renderer(){HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return 0;PROCESSENTRY32 e={sizeof e};DWORD r=0;if(Process32First(s,&e))do{if(!_stricmp(e.szExeFile,"NvRemixBridge.exe")||!_stricmp(e.szExeFile,"IV6Render64.exe"))r=e.th32ProcessID;}while(Process32Next(s,&e));CloseHandle(s);return r;}
static int words(DWORD esp,DWORD* to){__try{memcpy(to,(void*)esp,600*4);return 600;}__except(EXCEPTION_EXECUTE_HANDLER){}__try{memcpy(to,(void*)esp,120*4);return 120;}__except(EXCEPTION_EXECUTE_HANDLER){}return 0;}
static bool afterCall(DWORD a){__try{const BYTE* r=(const BYTE*)a;return r[-5]==0xE8||r[-2]==0xFF||r[-3]==0xFF||r[-6]==0xFF||r[-7]==0xFF;}__except(EXCEPTION_EXECUTE_HANDLER){}return false;}
static bool system_(const std::string& m){for(const char* s:{"ntdll","win32u","wow64","kernel","KERNEL","user32","USER32","ucrtbase","msvcp","MSVCP","VCRUNTIME","vcruntime","msvcr","MSVCR"})if(!strncmp(m.c_str(),s,strlen(s)))return true;return false;}
static std::string where(DWORD ip,DWORD* w,int n,bool& idle){
 std::string m=Sampler::name(ip,true);idle=system_(m);if(!idle)return m;std::string r="wait";int k=0;std::string last;
 for(int i=0;i<n&&k<3;i++){const DWORD v=w[i];if(v<0x10000)continue;HMODULE h=nullptr;if(!GetModuleHandleExA(6,(LPCSTR)v,&h)||!h)continue;std::string c=Sampler::name(v,true);if(system_(c)||!afterCall(v))continue;MEMORY_BASIC_INFORMATION b;if(!VirtualQuery((void*)v,&b,sizeof b)||!(b.Protect&0xF0))continue;if(c==last)continue;last=c;r+="<"+c;k++;}
 return r;
}
// Who had the processors while a long frame lasted: every program is asked for its cycles when it is found out and at its end, never in a normal frame. The list of programs is kept, and looked
// through every 10 s, all on a thread of its own: asking 520 programs takes about 5 ms. A thread that seems to run and gets no time had no processor (then few of the game's group are idle) or waited for memory (then the faults are many).
struct Prog{HANDLE h=nullptr;std::string name;bool here=false;ULONG64 at=0;};static std::map<DWORD,Prog> progs;
struct Load{std::vector<ULONG64> idle;DWORD faults=0;double at=0;};
static void programs(){HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return;PROCESSENTRY32 e={sizeof e};for(auto& x:progs)x.second.here=false;
 if(Process32First(s,&e))do{if(!e.th32ProcessID)continue;Prog& g=progs[e.th32ProcessID];g.here=true;if(!g.h||g.name!=e.szExeFile){if(g.h)CloseHandle(g.h);g.name=e.szExeFile;g.h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID);}}while(Process32Next(s,&e));CloseHandle(s);
 for(auto i=progs.begin();i!=progs.end();)if(!i->second.here){if(i->second.h)CloseHandle(i->second.h);i=progs.erase(i);}else ++i;}
static void load(Load& l){
 typedef BOOL(WINAPI* M)(HANDLE,void*,DWORD);static M mem=(M)GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32GetProcessMemoryInfo");l.at=nowQ();DWORD c[10]={sizeof c};l.faults=mem&&mem(GetCurrentProcess(),c,sizeof c)?c[1]:0;
 ULONG n=0;QueryIdleProcessorCycleTime(&n,nullptr);l.idle.assign(n/8,0);if(n)QueryIdleProcessorCycleTime(&n,l.idle.data());}
static void begin(Load& l){load(l);for(auto& x:progs){x.second.at=0;if(x.second.h)QueryProcessCycleTime(x.second.h,&x.second.at);}}
static void say(const Load& a,double rate){
 Load z;load(z);const double ms=z.at-a.at;if(ms<1||rate<=0)return;std::vector<std::pair<double,std::string>> v;for(auto& x:progs){ULONG64 c=0;if(!x.second.h||!x.second.at||!QueryProcessCycleTime(x.second.h,&c))continue;const double s=double(c-x.second.at)/rate/ms;if(s>.05)v.push_back({s,x.second.name});}
 std::sort(v.rbegin(),v.rend());DWORD_PTR mine=0,all=0;GetProcessAffinityMask(GetCurrentProcess(),&mine,&all);double free_=0,rest=0;int n=0,m=0;
 for(size_t i=0;i<z.idle.size()&&i<a.idle.size();i++){const double s=std::min(1.,double(z.idle[i]-a.idle[i])/rate/ms);if(i<32&&(mine>>i&1)){free_+=s;n++;}else{rest+=s;m++;}}
 char b[900];int k=sprintf(b,"  processors over %.0f ms: game's group %.1f of %d idle, others %.1f of %d; page faults of the game %lu |",ms,free_,n,rest,m,z.faults-a.faults);
 for(size_t i=0;i<v.size()&&i<9&&k<800;i++)k+=sprintf(b+k," %.32s %.2f",v[i].second.c_str(),v[i].first);Log("%s",b);}
static HANDLE longOne=nullptr,overNow=nullptr;static volatile double perMs=0;
static DWORD WINAPI count(void*){Short::guard("long frames, processors",[]{double listed=-1e9;for(;;){if(nowQ()-listed>10000){programs();listed=nowQ();}
 if(WaitForSingleObject(longOne,10000)!=WAIT_OBJECT_0||WaitForSingleObject(overNow,0)==WAIT_OBJECT_0)continue;Load l;begin(l);if(WaitForSingleObject(overNow,4000)==WAIT_OBJECT_0)say(l,perMs);}});return 0;}
static DWORD WINAPI watch(void*){Short::guard("long frames",[]{
 std::vector<Thread> own,far1;DWORD pid=0;double looked=0,rate=0;LARGE_INTEGER q0;QueryPerformanceCounter(&q0);const ULONG64 c0=__rdtsc();LONG said=0;
 for(;;){
  Sleep(4);const double now=nowQ();
  if(now-looked>2000){      // who is busy, over the last two seconds
   LARGE_INTEGER q;QueryPerformanceCounter(&q);rate=double(__rdtsc()-c0)/(1000.*double(q.QuadPart-q0.QuadPart)/hz.QuadPart);const double span=looked?now-looked:0;looked=now;if(!pid)pid=renderer();
   for(auto* v:{&own,&far1}){if(v==&far1&&!pid)continue;crowd(v==&own?GetCurrentProcessId():pid,v==&own?THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION:THREAD_QUERY_LIMITED_INFORMATION,*v);for(auto& t:*v){const ULONG64 c=cycles(t.h);t.share=span>0?double(c-t.was)/rate/span:0;t.was=c;}std::sort(v->begin(),v->end(),[](const Thread& a,const Thread& b){return a.share>b.share;});}
  }
  const LONG64 at=beganAt;const LONG me=frame;if(!at||now-double(at)/1000<std::max(20.,1.6*usual))continue;
  std::vector<Thread*> sel;for(auto& t:own)if(t.id==drawer)sel.push_back(&t);for(auto& t:own)if(t.id!=drawer&&sel.size()<5)sel.push_back(&t);
  perMs=rate;ResetEvent(overNow);SetEvent(longOne);
  for(auto* t:sel){t->n=t->idle=0;t->at.clear();t->got=cycles(t->h);}for(auto& t:far1)t.got=cycles(t.h);const double from=nowQ();
  while(frame==me&&nowQ()-from<3000){for(auto* t:sel){static DWORD w[600];CONTEXT c={};c.ContextFlags=CONTEXT_CONTROL;if(SuspendThread(t->h)==DWORD(-1))continue;const bool ok=GetThreadContext(t->h,&c)!=0;const int n=ok?words(c.Esp,w):0;ResumeThread(t->h);if(!ok)continue;bool idle=false;t->at[where(c.Eip,w,n,idle)]++;t->n++;t->idle+=idle;}Sleep(2);}
  const double span=nowQ()-from;SetEvent(overNow);struct R{std::string n;double s;};std::vector<R> far2;for(auto& t:far1){const double s=double(cycles(t.h)-t.got)/rate/std::max(1.,span);if(s>.08)far2.push_back({t.name.empty()?std::to_string(t.id):t.name,s});}std::sort(far2.begin(),far2.end(),[](const R& a,const R& b){return a.s>b.s;});
  for(int k=0;k<200&&closed.load()<me;k++)Sleep(1);Done f;{std::lock_guard<std::mutex> g(gate);f=done;}if(f.frame!=me||++said>4000)continue;
  char b[1500];int n=sprintf(b,"long frame %.1f ms (usual %.1f) mark %d: present %.1f ours %.1f meshes %d %.0f KB textures %d %.0f KB %.1f ms buffers %d %.0f KB %.1f ms, looked at %.0f ms |",f.ms,usual,f.mark,f.present,f.ours,f.meshes,f.meshKB,f.made.tex,f.made.texKB,f.made.texMs,f.made.buf,f.made.bufKB,f.made.bufMs,span);
  for(auto* t:sel){if(!t->n||n>1000)continue;const double cpu=double(cycles(t->h)-t->got)/rate/std::max(1.,span);std::vector<std::pair<int,std::string>> v;for(auto& x:t->at)v.push_back({x.second,x.first});std::sort(v.rbegin(),v.rend());n+=sprintf(b+n," %s%u busy %.0f%%:",t->id==drawer?"DRAW ":"",t->id,100*std::min(1.,cpu));for(size_t i=0;i<v.size()&&i<(t->id==drawer?3u:2u);i++)n+=sprintf(b+n," %.110s %.0f%%",v[i].second.c_str(),100.*v[i].first/t->n);n+=sprintf(b+n," ;");}
  n+=sprintf(b+n,"| 64-bit:");for(size_t i=0;i<far2.size()&&i<7&&n<1400;i++)n+=sprintf(b+n," %.24s %.0f%%",far2[i].n.c_str(),100*far2[i].s);Log("%s",b);
 }
});return 0;}
// The drawing thread, once a frame (from frameTime): the frame before is over.
static void next(double ms,double ours,double present,int meshes,double kb,int mark){
 if(!on)return;static float last[31]={};static int k=0;last[k++%31]=float(ms);if(k%8==0){float s[31];memcpy(s,last,sizeof s);std::nth_element(s,s+15,s+31);if(s[15]>0)usual=s[15];}
 {std::lock_guard<std::mutex> g(gate);done.frame=frame;done.ms=ms;done.ours=ours;done.present=present;done.meshes=meshes;done.meshKB=kb;done.mark=mark;done.made=made;made=Made();}closed=frame;beganAt=LONG64(nowQ()*1000);InterlockedIncrement(&frame);
}
static void start(IDirect3DDevice9* d){
 static bool tried=false;if(tried||!d)return;tried=true;if(GetFileAttributesA("winter_test.flag")==INVALID_FILE_ATTRIBUTES)return;QueryPerformanceFrequency(&hz);drawer=GetCurrentThreadId();void** vt=*(void***)d;
 struct{int i;void* h;void** o;}q[]={{23,(void*)&tex_hk,(void**)&tex_og},{26,(void*)&vb_hk,(void**)&vb_og},{27,(void*)&ib_hk,(void**)&ib_og}};for(auto& x:q)if(MH_CreateHook(vt[x.i],x.h,x.o)!=MH_OK||MH_EnableHook(vt[x.i])!=MH_OK)Log("long frames: slot %d not hooked",x.i);
 on=true;longOne=CreateEventA(nullptr,FALSE,FALSE,nullptr);overNow=CreateEventA(nullptr,FALSE,FALSE,nullptr);CloseHandle(CreateThread(nullptr,0,count,nullptr,0,nullptr));CloseHandle(CreateThread(nullptr,0,watch,nullptr,0,nullptr));Log("long frames: watching, draw thread %u",drawer);
}
}
