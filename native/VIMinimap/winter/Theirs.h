// FusionFix has a winter of its own: from 30 December to 2 January it lays its snow over the city (menu "Timed events", on by default; also its cheat
// "letitsnow" and [CHEATS] SnowCheat = 1 in its ini). Two winters on top of each other are none. While ours is on, theirs stays away - in memory only,
// for this session: none of FusionFix's files and none of its settings are touched. Halloween stays as it is.
// How: the plug-in is known by its exports IsSnowEnabled and ToggleSnow. The date test runs in every tick of the game and has exactly two numbers for the
// days (January: day <= 2, December: day >= 30). They become 0 and 127, days that never come; FusionFix then ends a running event by itself. Snow that
// was switched on by a cheat is not asked for the date: that is switched off through FusionFix's own ToggleSnow, on the game's thread.
// Our winter off again (or a fault in it): the numbers go back, and what a cheat had switched on comes back. Off: VIWinter.ini OnlyOurSnow = 0.
// The same code in the official 5.1.2 and in the RTX build of 16 November. A version that looks different is left alone and named in the log.
namespace Theirs {
static BYTE *january=nullptr,*december=nullptr,*event_=nullptr;static void(__cdecl* toggle)()=nullptr;static bool looked=false,held=false,taken=false;static DWORD since=0;static volatile LONG turn=0;static bool year=false;      // year: our calendar says it is spring, summer or autumn - then there is no snow at all, whatever the clock of the PC says
static bool asked(){
 static int is=-1,only=0;if(is<0){const std::string ini=g_dir+"..\\VIWinter\\VIWinter.ini";char gone[8];const bool here=!GetEnvironmentVariableA("IV6_WINTER_OFF",gone,sizeof gone)&&GetPrivateProfileIntA("Winter","Enabled",0,ini.c_str());only=GetPrivateProfileIntA("Winter","OnlyOurSnow",1,ini.c_str())!=0;
  year=here&&GetPrivateProfileIntA("Winter","Season",0,ini.c_str())>0;is=here&&only&&(year||WinterAtStart(ini.c_str(),0)==1);}
 if(year)return only!=0;                                                         // the year is ours: in summer the script says "no winter", and that must not let theirs in
 return Options::suppress>=0?Options::suppress!=0:is==1;}
static void look(){
 looked=true;typedef BOOL(WINAPI* Mods)(HANDLE,HMODULE*,DWORD,DWORD*);const auto list=(Mods)GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32EnumProcessModules");static HMODULE m[1024];DWORD n=0;if(!list||!list(GetCurrentProcess(),m,sizeof m,&n))return;
 BYTE *is=nullptr,*at=nullptr;for(DWORD i=0;i<std::min<DWORD>(n/sizeof(HMODULE),1024)&&!at;i++){is=(BYTE*)GetProcAddress(m[i],"IsSnowEnabled");toggle=(void(__cdecl*)())GetProcAddress(m[i],"ToggleSnow");if(is&&toggle)at=(BYTE*)m[i];}
 if(!at)return;                                                                  // no FusionFix, or one from before its seasons
 auto unknown=[&](const char* what){january=december=event_=nullptr;Log("FusionFix's own winter (30 Dec - 2 Jan): %s looks different in this version, not held back. Its menu entry \"Timed events\" switches it off",what);};
 // cmp byte ptr [event],2 / sete al / ret
 if(!(is[0]==0x80&&is[1]==0x3D&&is[6]==2&&is[7]==0x0F&&is[8]==0x94&&is[9]==0xC0))return unknown("the switch");
 const auto nt=(IMAGE_NT_HEADERS32*)(at+((IMAGE_DOS_HEADER*)at)->e_lfanew);BYTE* const end=at+nt->OptionalHeader.SizeOfImage;event_=*(BYTE**)(is+2);if(event_<at||event_>=end)return unknown("the switch");
 int found=0;const IMAGE_SECTION_HEADER* s=IMAGE_FIRST_SECTION(nt);
 for(int k=0;k<nt->FileHeader.NumberOfSections;k++,s++){if(!(s->Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;BYTE *const a=at+s->VirtualAddress,*const z=std::min(end,a+s->Misc.VirtualSize);
  // mov edx,[month] / test edx,edx / jne / cmp [day],2 / jle / mov cl,[event] / cmp cl,2 ... cmp edx,11 / jne / cmp [day],30 / jl
  for(BYTE* p=a;p+160<z;p++){if(p[0]!=0x83||p[1]!=0x78||p[2]!=0x0C||p[3]!=2||p[4]!=0x7E||p[6]!=0x8A||p[7]!=0x0D||*(BYTE**)(p+8)!=event_||p[12]!=0x80||p[13]!=0xF9||p[14]!=2)continue;
   for(BYTE* q=p+15;q<p+140;q++)if(q[0]==0x83&&q[1]==0xFA&&q[2]==0x0B&&q[3]==0x75&&q[5]==0x83&&q[6]==0x78&&q[7]==0x0C&&q[8]==30&&q[9]==0x7C){january=p+3;december=q+8;found++;break;}}}
 if(found!=1)unknown("the date test");
}
static void put(BYTE* p,BYTE v){DWORD was=0;if(!VirtualProtect(p,1,PAGE_EXECUTE_READWRITE,&was))return;*p=v;VirtualProtect(p,1,was,&was);FlushInstructionCache(GetCurrentProcess(),p,1);}
static void hold(bool on){put(january,on?0:2);put(december,on?127:30);held=on;since=GetTickCount();Log(on?"FusionFix's own winter (30 Dec - 2 Jan) stays away while ours is on, for this session only":"FusionFix's own winter follows its date again");}
// render thread, every Present
static void watch(){
 const bool on=asked()&&(year||!dead&&T_off<.5f);if(on&&!looked)look();if(!january)return;if(on!=held)hold(on);
 if(on?*event_==2&&GetTickCount()-since>3000:taken&&*event_==0)InterlockedExchange(&turn,1);      // three seconds: it ends a dated one by itself
}
static void tick(){static UINT n=0;if(n++&63)return;__try{watch();}__except(EXCEPTION_EXECUTE_HANDLER){january=nullptr;Log("FusionFix's own winter: fault, left alone");}}
// the game's thread
static void step(){
 if(!InterlockedExchange(&turn,0))return;__try{if(held?*event_==2:taken&&*event_==0){taken=held;toggle();Log("FusionFix's snow from its cheat: %s",held?"off while ours is on":"back on");}}__except(EXCEPTION_EXECUTE_HANDLER){january=nullptr;Log("FusionFix's own winter: fault in the switch, left alone");}
}
}
