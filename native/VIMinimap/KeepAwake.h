#pragma once
// While a controller is in use GTA IV sends Windows an F8 key every 96 s (0x8F5145-0x8F519F, in the pad update), so that the screen stays on. SendInput returns only after every
// keyboard hook of the PC has seen the key, and the game's update thread stood in it for 23 to 65 ms each time (Snow1550, Snow1551): a hitch every 96 s, with or without winter.
// The key is the same and comes as often as before, but a small thread of ours sends it. Off switch: VIMinimap.ini [Performance] KeepAwakeAside=0.
namespace KeepAwake {
typedef UINT(WINAPI* Send_t)(UINT,LPINPUT,int);static Send_t* game=nullptr;      // the game's own import slot, read at every key: whoever sits there stays in the way
static HANDLE wake=nullptr;static INPUT key={};static volatile LONG busy=0,sent=0;static double worst=0;
static DWORD WINAPI helper(void*){LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);
 while(WaitForSingleObject(wake,INFINITE)==WAIT_OBJECT_0){QueryPerformanceCounter(&a);const UINT r=(*game)(1,&key,sizeof key);QueryPerformanceCounter(&b);const double ms=1000.*double(b.QuadPart-a.QuadPart)/f.QuadPart;
  const LONG n=InterlockedIncrement(&sent);if(ms>worst||n<4){if(ms>worst)worst=ms;Log("keep-awake key %ld: %.1f ms on its own thread, taken %u",n,ms,r);}InterlockedExchange(&busy,0);}
 return 0;}
// stands where the game called SendInput; its answer is not looked at there
static UINT WINAPI aside(UINT n,LPINPUT p,int size){
 if(n!=1||!p||size!=sizeof(INPUT))return (*game)(n,p,size);
 if(InterlockedCompareExchange(&busy,1,0))return 1;      // the last one is still on its way: that one keeps the screen on as well
 key=*p;if(!SetEvent(wake)){InterlockedExchange(&busy,0);return (*game)(n,p,size);}return 1;}
static bool start(Send_t* slot){game=slot;wake=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE t=wake?CreateThread(nullptr,64*1024,helper,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr):nullptr;if(t)CloseHandle(t);return t!=nullptr;}
#ifndef KEEPAWAKE_LAB
static void init(){
 static const char* const then="The game sends its keep-awake key itself, as before";
 if(IniF("Performance","KeepAwakeAside",1)<.5f){Log("keep-awake key: left to the game (KeepAwakeAside=0)");return;}
 static const BYTE wait[]={0x05,0x00,0x77,0x01,0x00},f8[]={0xC7,0x44,0x24,0x08,0x77,0x00,0x00,0x00};      // + 96000 ms; the key F8
 BYTE c[7]={0xFF,0x15,0,0,0,0,0xA1};Send_t* const slot=(Send_t*)Site::at(0xE73400);memcpy(c+2,&slot,4);
 if(!Site::ours(0x8F5154,wait,sizeof wait,"keep-awake key, time",then)||!Site::ours(0x8F5169,f8,sizeof f8,"keep-awake key, key",then)||!Site::ours(0x8F5194,c,sizeof c,"keep-awake key, call",then))return;
 if(!start(slot)){Log("keep-awake key: no thread (%lu). %s",GetLastError(),then);return;}
 BYTE d[6]={0xE8,0,0,0,0,0x90};const int go=int((const BYTE*)&aside-(Site::at(0x8F5194)+5));memcpy(d+1,&go,4);
 if(!Site::write(Site::at(0x8F5194),d,sizeof d))return;Site::taken++;Log("keep-awake key: on its own thread");}
#endif
}
