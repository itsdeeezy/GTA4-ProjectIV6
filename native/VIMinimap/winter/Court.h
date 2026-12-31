// The game's old fountain in the sunken court: two sheets of water (common/data/water.dat) and a spray effect
// (manhat09.ide) stay in the game's own tables. Our court has no fountain, so both are sunk in memory only, by exact
// value: nothing on disk is touched. This also runs with
// winter switched off while playing (the court is then a plain paved court), but never in a game that did not get our court's archive
// (tools\winter\episodes.py: GTA IV and TLAD share one, TBoGT has its own).
#include <emmintrin.h>
namespace Court {
static std::vector<float*> sunk;static std::vector<float> was;static volatile LONG state=0;static ULONGLONG looked=0;static int tries=0;static volatile int jets_=0;
static bool there(const char* p){return GetFileAttributesA(p)!=INVALID_FILE_ATTRIBUTES;}
static bool present(){                                    // the archive with our court for the game that runs; the plain name is the layout until A79
 static int is[3]={-1,-1,-1};const int e=GameEp();if(is[e]<0)is[e]=e==2?there("update\\0_iv6trees\\TBoGT\\iv6courtb.img"):there("update\\0_iv6trees\\IV\\TLAD\\iv6treesivt.img")||(!e&&there("update\\0_iv6trees\\IV\\iv6trees.img"));return is[e]==1;
}
static bool ours(){return !Dry::on&&present();}
static DWORD WINAPI hunt(void*){
 // one corner each: x, y, height. Shorts and floats, the game may keep either.
 struct Corner{float x,y,z;};static const Corner c[]={{-118,468,9},{-130,468,9},{-118,476,9},{-130,476,9},{-122,470,10},{-126,470,10},{-122,474,10},{-126,474,10}};
 const float spray[3]={-10.6253f,7.84296f,-3.86783f};SYSTEM_INFO si;GetSystemInfo(&si);const BYTE* at=(const BYTE*)si.lpMinimumApplicationAddress;MEMORY_BASIC_INFORMATION m;
 HMODULE self=nullptr;GetModuleHandleExA(6,(const char*)&hunt,&self);const void* game=GetModuleHandleA(nullptr);size_t bytes=0,total=0;int water=0,jets=0,said=0;const double t0=nowMs();
 while(VirtualQuery(at,&m,sizeof m)){
  const BYTE* next=(const BYTE*)m.BaseAddress+m.RegionSize;
  const DWORD kind=m.Protect&0xff;const bool open_=m.State==MEM_COMMIT&&!(m.Protect&PAGE_GUARD)&&(kind==PAGE_READWRITE||kind==PAGE_EXECUTE_READWRITE||kind==PAGE_WRITECOPY||kind==PAGE_EXECUTE_WRITECOPY);
  if(m.State==MEM_COMMIT)total+=m.RegionSize;
  if(open_&&m.AllocationBase!=self&&(m.Type!=MEM_IMAGE||m.AllocationBase==game)&&!((const BYTE*)&m>=(const BYTE*)m.BaseAddress&&(const BYTE*)&m<next)){
   __try{
    const float* f_=(const float*)m.BaseAddress;const size_t n=m.RegionSize/4;bytes+=m.RegionSize;
    // Only the bit patterns that can start a find are looked at any closer: 9.0, 10.0, the effect's name, its first coordinate.
    const __m128i nine=_mm_set1_epi32(0x41100000),ten=_mm_set1_epi32(0x41200000),named=_mm_set1_epi32(0x104CD5D2);
    union{float f;int i;}lo={spray[0]+.0005f},hi={spray[0]-.0005f};const __m128i from=_mm_set1_epi32(lo.i-1),to=_mm_set1_epi32(hi.i+1);
    for(size_t i=0;i+7<n;i++){
     if(!(i&3)){const __m128i q=_mm_load_si128((const __m128i*)(f_+i));
      if(!_mm_movemask_epi8(_mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(q,nine),_mm_cmpeq_epi32(q,ten)),_mm_or_si128(_mm_cmpeq_epi32(q,named),_mm_and_si128(_mm_cmpgt_epi32(q,from),_mm_cmplt_epi32(q,to)))))){i+=3;continue;}}
     const float v=f_[i];
     if(((const DWORD*)f_)[i]==0x104CD5D2u){Log("court spray name at %p",f_+i);if(i>16&&said++<6)for(int k=-16;k<16;k+=8)Log("  %+d: %g %g %g %g %g %g %g %g",k,f_[i+k],f_[i+k+1],f_[i+k+2],f_[i+k+3],f_[i+k+4],f_[i+k+5],f_[i+k+6],f_[i+k+7]);continue;}
     if(fabsf(v-spray[0])<.0005f&&fabsf(f_[i+1]-spray[1])<.0005f&&fabsf(f_[i+2]-spray[2])<.001f){Log("court spray at %p",f_+i);if(sunk.size()<32){sunk.push_back((float*)f_+i+2);was.push_back(f_[i+2]);jets++;}continue;}
     if(v!=9.f&&v!=10.f)continue;
     if(i>1)for(auto& q:c)if(q.z==v){
      const short* s=(const short*)(f_+i-1);if((f_[i-2]==q.x&&f_[i-1]==q.y)||(s[0]==short(q.x)&&s[1]==short(q.y))){Log("court water %g %g at %p",q.x,q.y,f_+i);if(sunk.size()<32){sunk.push_back((float*)f_+i);was.push_back(v);water++;}}
     }
    }
   }__except(EXCEPTION_EXECUTE_HANDLER){}
  }
  if(next<=at||(water>=8&&jets))break;at=next;               // both found: 0.1 s. Reading on through all 2.2 GB took 12.5 s and ran across a teleport (Snow317)
 }
 Log("court search: %d corners of water, %d sprays, %.0f of %.0f MB in %.0f ms",water,jets,bytes/1048576.,total/1048576.,nowMs()-t0);jets_=jets;InterlockedExchange(&state,2);return 0;
}
static int sink(){                                        // how many are still where we found them
 int held=0;
 for(size_t i=0;i<sunk.size();i++)__try{if(*sunk[i]==was[i])*sunk[i]=was[i]-60;held+=*sunk[i]==was[i]-60;}__except(EXCEPTION_EXECUTE_HANDLER){}
 return held;
}
static void tick(){                                       // render thread, once a second
 Snow::Land::court=ours();
 const ULONGLONG now=GetTickCount64();if(!looked)looked=now+3000;      // it waited 20 s here and 15 s more below: a dark sheet of the old fountain lay on the ice after loading beside it (Remix, Snow1716)
 if(now<looked||state==1||state==3)return;looked=now+1000;
 static int episode=-1;if(GameEp()!=episode){const bool first=episode<0;episode=GameEp();sunk.clear();was.clear();tries=0;if(state==2)state=0;if(!first){looked=now+15000;return;}}   // another game's data is loaded: look again
 if(!ours())return;
 if(!state){
  if(tries++>=6){state=3;return;}
  state=1;HANDLE h=CreateThread(nullptr,0,hunt,nullptr,0,nullptr);if(h){SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);CloseHandle(h);}else state=3;return;
 }
 if(sink()<int(sunk.size())||sunk.empty()||(!jets_&&tries<2)){sunk.clear();was.clear();state=0;looked=now+15000;}
}
// From some places the game shows the combined far model of these streets (tree_lod_1_dc9, 31 trees of 12 triangles) instead of the trees themselves, most of all for a camera down
// on the ice (Snow1550 s229, s241): our placements sink fifteen trees, the far model still has them as cards, three of them in the court. They are triangles 132 to 311, in one piece:
// the draw is split round them. Without our court (winter off at the start) the model stays whole.
static bool far_(const float (*world)[4],UINT nv,UINT pc){
 if(pc!=372||nv!=720||fabsf(world[3][0]+110.978f)>.5f||fabsf(world[3][1]-456.983f)>.5f||fabsf(world[3][2]-19.567f)>.5f||!ours())return false;
 static bool said=false;if(!said){said=true;Log("court: fifteen trees of the old plaza left out of the far model");}return true;
}
}
// 1 = this game has our court without the fountain (the script puts skaters and lamps there)
extern "C" __declspec(dllexport) int __cdecl IV6Court(){return Court::ours()?1:0;}
