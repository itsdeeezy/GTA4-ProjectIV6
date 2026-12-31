#pragma once
// Every change of ours in the game's own code goes through here (GTAIV.exe 1.2.0.59). Direct3D and Windows functions are not meant: MinHook hands
// those on to whoever was there before.
// The rule: look first. The game's own bytes are ours to take. A jump or call that leads out of GTAIV.exe is another mod that came first (FusionFix
// hooks many places, every version more): where ours only wants to be asked as well it goes in front and passes on to theirs, where ours replaces
// something it stays out. Anything else is a version nobody here knows: stay out. One line "PATCH ..." for each that is not simply ours.
// Addresses are those of the exe on disk (base 0x400000). Needs Log(), and MinHook.h for hook().
#include <windows.h>
#include <cstring>
namespace Site {
static int taken=0,shared=0,out=0;
static BYTE* base(){static BYTE* b=(BYTE*)GetModuleHandleA(nullptr);return b;}
static BYTE* at(DWORD va){return base()+(va-0x400000);}
static DWORD room(){static DWORD n=((IMAGE_NT_HEADERS*)(base()+((IMAGE_DOS_HEADER*)base())->e_lfanew))->OptionalHeader.SizeOfImage;return n;}
static bool ofGame(const BYTE* p){return p>=base()&&p<base()+room();}
static bool same(const BYTE* p,const BYTE* want,size_t n){return !IsBadReadPtr(p,n)&&!memcmp(p,want,n);}
// where the jump or call standing here goes; null = none
static BYTE* leads(BYTE* p){
 if(IsBadReadPtr(p,6))return nullptr;if(p[0]==0xE9||p[0]==0xE8)return p+5+*(int*)(p+1);
 if(p[0]==0xFF&&p[1]==0x25&&!IsBadReadPtr(*(void**)(p+2),4))return **(BYTE***)(p+2);return nullptr;}
static bool strange(BYTE* p){BYTE* t=leads(p);return t&&!ofGame(t);}                     // somebody else's
// the plug-in behind it. The hook libraries jump into a few bytes of their own first, so the way is followed a little.
static const char* who(BYTE* p){
 static char s[2][MAX_PATH];static int k=0;char* const r=s[k^=1];BYTE* t=p;
 auto plugin=[&](BYTE* a){HMODULE m=nullptr;if(ofGame(a)||!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)a,&m)||!m)return false;
  char f[MAX_PATH]="";GetModuleFileNameA(m,f,MAX_PATH);const char* n=strrchr(f,'\\');strcpy_s(r,MAX_PATH,n?n+1:f);return true;};
 for(int i=0;i<4&&(t=leads(t))!=nullptr;i++){if(plugin(t))return r;if(ofGame(t))break;
  for(int k=0;k<96&&!IsBadReadPtr(t+k,6);k++)if(t[k]==0xFF&&(t[k+1]==0x15||t[k+1]==0x25)&&!IsBadReadPtr(*(void**)(t+k+2),4)&&plugin(**(BYTE***)(t+k+2)))return r;}      // those few bytes call the plug-in
 strcpy_s(r,MAX_PATH,"another mod");return r;}
static bool back(DWORD va,const char* what,const char* then){
 BYTE* p=at(va);out++;if(IsBadReadPtr(p,8))Log("PATCH stepped back: %s (%lX): not readable. %s",what,va,then);
 else if(strange(p))Log("PATCH stepped back: %s (%lX): %s was there first. %s",what,va,who(p),then);
 else Log("PATCH stepped back: %s (%lX): not the code of 1.2.0.59 (%02X %02X %02X %02X %02X %02X %02X %02X). %s",what,va,p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],then);
 return false;}
// The bytes that are ours to replace: true = untouched
static bool ours(DWORD va,const BYTE* want,size_t n,const char* what,const char* then){return same(at(va),want,n)||back(va,what,then);}
// Up to eight bytes in one stroke where they lie within eight: another thread may be running here
static bool write(BYTE* p,const void* b,size_t n){
 DWORD was=0;if(!VirtualProtect(p,n,PAGE_EXECUTE_READWRITE,&was)){Log("PATCH failed: %p could not be opened for writing (%lu)",p,GetLastError());out++;return false;}
 BYTE* const a=(BYTE*)(uintptr_t(p)&~7u);
 if(size_t(p-a)+n<=8){LONG64 v=*(volatile LONG64*)a,w;do{w=v;memcpy((BYTE*)&w+(p-a),b,n);const LONG64 s=InterlockedCompareExchange64((volatile LONG64*)a,w,v);if(s==v)break;v=s;}while(true);}
 else memcpy(p,b,n);
 VirtualProtect(p,n,was,&was);FlushInstructionCache(GetCurrentProcess(),p,n);return true;}
// a jump over n >= 5 bytes that ours() has seen, the rest filled with nop
static bool jump(DWORD va,const void* to,size_t n){
 BYTE b[16];memset(b,0x90,sizeof b);BYTE* p=at(va);b[0]=0xE9;const int d=int((const BYTE*)to-(p+5));memcpy(b+1,&d,4);if(!write(p,b,n))return false;taken++;return true;}
// The call at va goes to ours, *next = what it called until now: the game's function, or that of the mod that came first
static bool call(DWORD va,DWORD expect,const void* to,void** next,const char* what,const char* then){
 BYTE* p=at(va);const bool mine=!IsBadReadPtr(p,5)&&p[0]==0xE8&&p+5+*(int*)(p+1)==at(expect),theirs=!mine&&!IsBadReadPtr(p,5)&&p[0]==0xE8&&strange(p);
 if(!mine&&!(theirs&&next))return back(va,what,then);
 BYTE* const was=p+5+*(int*)(p+1);if(theirs)Log("PATCH shared: %s (%lX): %s was there first, ours passes on to it",what,va,who(p));if(next)*next=was;
 const int d=int((const BYTE*)to-(p+5));if(!write(p+1,&d,4))return false;if(theirs)shared++;else taken++;return true;}
#ifdef MH_ALL_HOOKS
// A whole function: ours is asked first and calls *next. pass = false: ours never calls the old one, so a stranger's must not be cut off
static bool hook(DWORD va,const BYTE* want,size_t n,void* to,void** next,const char* what,const char* then,bool pass=true){
 BYTE* p=at(va);const bool mine=same(p,want,n),theirs=!mine&&pass&&!IsBadReadPtr(p,6)&&p[0]==0xE9&&strange(p);if(!mine&&!theirs)return back(va,what,then);
 if(theirs)Log("PATCH shared: %s (%lX): %s was there first, ours passes on to it",what,va,who(p));
 const MH_STATUS a=MH_CreateHook(p,to,next),b=a==MH_OK?MH_EnableHook(p):a;if(b!=MH_OK){Log("PATCH failed: %s (%lX): MinHook says %d. %s",what,va,int(b),then);*next=nullptr;out++;return false;}
 if(theirs)shared++;else taken++;return true;}
#endif
static void sum(){Log("PATCH sum: %d places of the game's code taken, %d shared with other mods, %d left alone",taken,shared,out);}
}
