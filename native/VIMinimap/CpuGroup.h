// Processors built from two halves (Ryzen 9): GTA IV's update and render threads hand every frame to each other and lose about a
// quarter of the frame rate whenever they sit on different halves. Measured on a 9900X3D, same view, three rounds: 85-92 fps on all
// cores, 118-122 fps kept on the half with the large cache. One cache for all cores, a small half or a limit the player set himself:
// nothing changes. Off switch: VIMinimap.ini [Performance] CpuGroup=0.
// Our own helpers (snow, tracks, frost, dents: threads that start in this file) then share six cores with the game, its worker threads and the 64-bit program, which
// keeps two cores busy by itself: whoever draws has a neighbour on its core and gets slower in everything it does, the game's code too (Snow1602: 1.2 to 1.6 times).
// Tune words, FusionFix only: cpuhelp=1 the helpers work on the other half, cpu64=1 the 64-bit program too, cpu64=2 it may go anywhere. 0 = all on one half.
// Snow1610: helpers apart .28 +-.07 ms a frame less, the 64-bit program anywhere .19 +-.04 less. Both are the default; VIMinimap.ini [Performance] CpuHelpers=0, Cpu64=0 is the way back.
// Test word cpulane (0 = as before): two whole cores of the game's half are kept free for the two threads that make the picture; everybody else in the game, and the 64-bit program
// whose two threads never rest, stay off them. 1 = the two threads share both cores, 2 = each has its own. The question behind it: with winter on the preparing thread waits
// longer for the scripts (.70 -> .81 ms a picture) while the script thread computes only .03 ms more. A neighbour on the same core is one possible reason, not shown yet.
// Everything here ends in apply() without a trace when there is one large cache only or a half has less than 12 threads (all 4, 6 and 8 core processors).
namespace CpuGroup {
static DWORD_PTR kept=0,every=0;static std::vector<ULONG> idsKept,idsOther;
static std::vector<DWORD> own_;
static std::vector<ULONG> idsRest,idsLane[2];static DWORD_PTR lanes=0;static bool laneOn=false;
typedef BOOL(WINAPI* SetProc)(HANDLE,const ULONG*,ULONG);typedef BOOL(WINAPI* SetThr)(HANDLE,const ULONG*,ULONG);static SetProc setProc=nullptr;static SetThr setThr=nullptr;
static bool sets(){      // which numbers Windows gives the processors of the two halves
 HMODULE k=GetModuleHandleA("kernel32.dll");typedef BOOL(WINAPI* Ask)(PSYSTEM_CPU_SET_INFORMATION,ULONG,PULONG,HANDLE,ULONG);auto ask=(Ask)GetProcAddress(k,"GetSystemCpuSetInformation");
 setProc=(SetProc)GetProcAddress(k,"SetProcessDefaultCpuSets");setThr=(SetThr)GetProcAddress(k,"SetThreadSelectedCpuSets");if(!ask||!setProc||!setThr)return false;
 ULONG n=0;ask(nullptr,0,&n,GetCurrentProcess(),0);if(!n)return false;std::vector<BYTE> raw(n);if(!ask((PSYSTEM_CPU_SET_INFORMATION)raw.data(),n,&n,GetCurrentProcess(),0))return false;
 for(ULONG at=0;at<n;){auto* p=(PSYSTEM_CPU_SET_INFORMATION)&raw[at];if(!p->Size)break;at+=p->Size;if(p->Type!=CpuSetInformation||p->CpuSet.Group||p->CpuSet.LogicalProcessorIndex>=sizeof(DWORD_PTR)*8)continue;
  const DWORD_PTR m=DWORD_PTR(1)<<p->CpuSet.LogicalProcessorIndex;if(!(every&m))continue;(kept&m?idsKept:idsOther).push_back(p->CpuSet.Id);}
 // the two best cores of the kept half (Windows' own ranking), never the first one: that is where the devices report
 struct Core{int id,rank;std::vector<ULONG> ids;DWORD_PTR m;};std::vector<Core> cores;
 for(ULONG at=0;at<n;){auto* p=(PSYSTEM_CPU_SET_INFORMATION)&raw[at];if(!p->Size)break;at+=p->Size;if(p->Type!=CpuSetInformation||p->CpuSet.Group||p->CpuSet.LogicalProcessorIndex>=sizeof(DWORD_PTR)*8)continue;
  const DWORD_PTR m=DWORD_PTR(1)<<p->CpuSet.LogicalProcessorIndex;if(!(kept&m))continue;Core* c=nullptr;for(auto& q:cores)if(q.id==p->CpuSet.CoreIndex)c=&q;
  if(!c){cores.push_back({p->CpuSet.CoreIndex,0,{},0});c=&cores.back();}c->ids.push_back(p->CpuSet.Id);c->m|=m;c->rank=std::max(c->rank,int(p->CpuSet.SchedulingClass));}
 for(auto& c:cores)if(c.m&(kept&(~kept+1)))c.rank=-1;
 std::stable_sort(cores.begin(),cores.end(),[](const Core& a,const Core& b){return a.rank>b.rank;});
 if(cores.size()>=6)for(size_t i=0;i<cores.size();i++){if(i<2){idsLane[i]=cores[i].ids;lanes|=cores[i].m;}else idsRest.insert(idsRest.end(),cores[i].ids.begin(),cores[i].ids.end());}
 return !idsKept.empty()&&!idsOther.empty();
}
static void look(){      // our own threads: those that start in this file
 own_.clear();HMODULE me=nullptr;GetModuleHandleExA(6,(LPCSTR)&look,&me);const DWORD_PTR a=(DWORD_PTR)me,e=a+((IMAGE_NT_HEADERS*)((BYTE*)me+((IMAGE_DOS_HEADER*)me)->e_lfanew))->OptionalHeader.SizeOfImage;
 typedef LONG(NTAPI* Query)(HANDLE,int,void*,ULONG,ULONG*);static auto q=(Query)GetProcAddress(GetModuleHandleA("ntdll.dll"),"NtQueryInformationThread");if(!q)return;
 HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(s==INVALID_HANDLE_VALUE)return;THREADENTRY32 t={sizeof t};
 if(Thread32First(s,&t))do{if(t.th32OwnerProcessID!=GetCurrentProcessId())continue;HANDLE h=OpenThread(THREAD_QUERY_INFORMATION,FALSE,t.th32ThreadID);if(!h)continue;
  DWORD_PTR from=0;if(q(h,9,&from,sizeof from,nullptr)>=0&&from>=a&&from<e)own_.push_back(t.th32ThreadID);CloseHandle(h);}while(Thread32Next(s,&t));CloseHandle(s);
}
static void place(bool away){for(DWORD id:own_){HANDLE h=OpenThread(THREAD_SET_LIMITED_INFORMATION,FALSE,id);if(!h)continue;setThr(h,away?idsOther.data():nullptr,away?ULONG(idsOther.size()):0);CloseHandle(h);}}
static DWORD server(int way,DWORD had){      // its number if it runs; had = already placed, left alone
 HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(s==INVALID_HANDLE_VALUE)return had;PROCESSENTRY32 p={sizeof p};DWORD found=0;
 if(Process32First(s,&p))do{if(p.th32ParentProcessID!=GetCurrentProcessId()||_stricmp(p.szExeFile,"IV6Render64.exe"))continue;found=p.th32ProcessID;if(found==had)continue;HANDLE h=OpenProcess(PROCESS_SET_INFORMATION|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p.th32ProcessID);if(!h)continue;
  const BOOL ok=SetProcessAffinityMask(h,way==1?every&~kept:way==2?every&~(laneOn?lanes:0):kept);static int said=0;if(said++<6)Log("cpu group: the 64-bit program on %s: %d",way==1?"the other half":way==2?"all cores":"the game's half",ok);CloseHandle(h);}while(Process32Next(s,&p));CloseHandle(s);return found;
}
static void lane(int way){      // 0 = away again
 std::vector<ULONG> two=idsLane[0];two.insert(two.end(),idsLane[1].begin(),idsLane[1].end());laneOn=way>0;
 setProc(GetCurrentProcess(),way?idsRest.data():idsKept.data(),ULONG(way?idsRest.size():idsKept.size()));BOOL ok[2]={};
 for(int i=0;i<2;i++){HANDLE h=OpenThread(THREAD_SET_LIMITED_INFORMATION,FALSE,i?Frost::laneDraw:Frost::lanePrep);if(!h)continue;const auto& s=way==2?idsLane[i]:two;ok[i]=setThr(h,way?s.data():nullptr,way?ULONG(s.size()):0);CloseHandle(h);}
 static int said=0;if(said++<6)Log("cpu group: cpulane %d, cores %Ix kept for the preparing thread %lu (%d) and the drawing thread %lu (%d)",way,lanes,Frost::lanePrep,ok[0],Frost::laneDraw,ok[1]);
}
static DWORD WINAPI watch(void*){      // a thread of its own: neither the game nor the drawing thread waits for any of this
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);int help=0,srv=0;DWORD seen=0,srvId=0,asked=0;
 for(;;){Sleep(40);const int h=Frost::T_cpuhelp>.5f,s=int(Frost::T_cpu64+.5f);
  if(h!=help){
   if(h){look();seen=GetTickCount();SetProcessAffinityMask(GetCurrentProcess(),every);setProc(GetCurrentProcess(),idsKept.data(),ULONG(idsKept.size()));place(true);}
   else{place(false);setProc(GetCurrentProcess(),nullptr,0);SetProcessAffinityMask(GetCurrentProcess(),kept);}
   help=h;static int said=0;if(said++<6)Log("cpu group: %d helpers %s",int(own_.size()),h?"on the other half":"back on the game's half");}
  else if(help&&GetTickCount()-seen>5000){look();seen=GetTickCount();place(true);}      // helpers that were started since
  static int way=0;const int w=help&&!idsRest.empty()&&Frost::lanePrep&&Frost::laneDraw?int(Frost::T_cpulane+.5f):0;if(w!=way){lane(w);way=w;srvId=server(s,0);asked=GetTickCount();}
  // it may start after us, and then it has the limits the game had at that moment: looked for until it is there
  if(s!=srv){srv=s;srvId=server(s,0);asked=GetTickCount();}else if((s||help)&&!srvId&&GetTickCount()-asked>1000){asked=GetTickCount();srvId=server(s,0);}}
}
static void apply(){
 const float want=IniF("Performance","CpuGroup",1);if(want<.5f){Log("cpu group: off");return;}
 if(want<1.5f&&IsRemix()){Log("cpu group: RTX Remix, left to Windows (CpuGroup=2 forces it)");return;}
 DWORD_PTR now=0,all=0;if(!GetProcessAffinityMask(GetCurrentProcess(),&now,&all)||!now||now!=all){Log("cpu group: a limit is already set (%Ix of %Ix), left alone",now,all);return;}
 DWORD size=0;GetLogicalProcessorInformationEx(RelationCache,nullptr,&size);if(!size)return;std::vector<BYTE> raw(size);
 if(!GetLogicalProcessorInformationEx(RelationCache,(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)raw.data(),&size))return;
 DWORD_PTR best=0;DWORD cache=0;int halves=0;
 for(DWORD at=0;at<size;){auto* p=(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)&raw[at];at+=p->Size;if(p->Relationship!=RelationCache||p->Cache.Level!=3)continue;
  const DWORD_PTR m=(DWORD_PTR)p->Cache.GroupMask.Mask&all;if(!m||p->Cache.GroupMask.Group)continue;halves++;
  if(p->Cache.CacheSize>cache){cache=p->Cache.CacheSize;best=m;}}
 int n=0;for(DWORD_PTR m=best;m;m&=m-1)n++;
 if(halves<2||n<12){Log("cpu group: %d level-3 caches, %d threads on the largest: nothing to do",halves,n);return;}
 const BOOL ok=SetProcessAffinityMask(GetCurrentProcess(),best);Log("cpu group: %d halves, GTA IV kept on the one with %u MB cache (%d threads, mask %Ix): %d",halves,cache>>20,n,best,ok);
 if(ok&&!IsRemix()){Frost::T_cpuhelp=IniF("Performance","CpuHelpers",1);Frost::T_cpu64=IniF("Performance","Cpu64",2);kept=best;every=all;if(sets()){HANDLE h=CreateThread(nullptr,0,watch,nullptr,0,nullptr);if(h)CloseHandle(h);}else Log("cpu group: this Windows cannot place single threads");}
}
}
