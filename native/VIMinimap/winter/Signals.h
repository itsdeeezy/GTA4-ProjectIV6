// RTX: by day a traffic light or a coloured sign is only seen itself; Remix lights the road with it at night strength around the clock, and
// white snow turns that into a red or green wash 20 m wide. Turns coloured lamps outdoors down in the game's list for the frame, before
// gta4-rtx reads it. The lamp's own glass is a glowing texture and stays. At night a sign keeps its light and a traffic light a seventh of it (a third dyed the whole crossing red, Snow1560 s34):
// snow throws back six times what asphalt does, and Remix cannot dim one lamp for one surface only.
// The game keeps its lists in turn and hands the picture its own one with a command of the render thread (0xABECD0). Done at the first
// BeginScene we sometimes had the list of the picture before: the red wash came through in some pictures and not in others (Snow1481
// s43, s49 against s44, s45). So the lamps are turned down in that command itself, before anyone can read them.
namespace Signals {
struct Seen{DWORD key;float was,set;DWORD since,last;float tone;};
static Seen seen[4096];static int said=0;static bool bad=false;static UINT lists=0,lamps=0,atNight=0;static LONG when=-1;static const void* gave=nullptr;
static void step(float night,BYTE* L,DWORD n){
 night=sat(night);const float part=floorf(night*night*(3-2*night)*8+.5f)/8,k=.05f+.95f*part;     // in steps: every change makes Remix build the light again
 const bool dark=k>.99f;if((dark&&!IsRemix())||!L||n>4096)return;
 for(DWORD i=0;i<n;i++){
  float* q=(float*)(L+i*0x80);const int* d=(const int*)q;if(d[17]!=0&&d[17]!=2)continue;
  const float hi=std::max(q[12],std::max(q[13],q[14])),lo=std::min(q[12],std::min(q[13],q[14]));
  if(hi<=0||q[16]<=.01f||q[21]<2)continue;                                          // the neon's markers stay
  const bool white=lo>hi*.45f||(q[12]>=hi&&q[13]>hi*.55f&&q[14]>hi*.2f);            // white and warm lamps, sodium street lamps
  if(white&&(!IsRemix()||d[26]!=-1))continue;                                       // rooms keep theirs
  const bool signal=!white&&d[18]==0x260&&q[21]==14.f&&q[2]<-.9f;const float share=signal&&IsRemix()?(.03f+.12f*part)*T_signal:k;      // signal=.33: a seventh still laid a patch of ten metres on the road (Snow1596 s41 s80)
  if(dark&&!white&&!signal)continue;
  const DWORD key=d[8]*73856093u^d[9]*19349663u^d[10]*83492791u;Seen& s=seen[(key^key>>13)&4095];
  // Daylight drowns a shop lamp on the snow too; Remix has it at night strength. Only lamps that stay: a shot or an explosion lights the snow as before.
  // Sodium light on snow is amber, not khaki: a little green out of the warm lamps at night. And an eye that has got used to them sees them half as yellow, which a picture with a fixed white
  // does not: the whole road lay there olive (Snow1560 s34), so half of their colour goes, their brightness stays. FusionFix's snow has the same (Lamps.h lampKnee). winter_tune.txt sodium=0: as the game has it.
  // This line used to leave the loop for every coloured lamp that came here, and the traffic lights with it: at full night none was ever turned down (Snow1620: 0.0 lamps in one list all night,
  // 34 to 123 by day), a red one flooded the avenue for 30 m. winter_tune.txt signight=0: as it was.
  if(dark&&!(signal&&T_signight>.5f)){if(q[12]>=hi&&q[13]>hi*.55f&&q[13]<hi*.93f&&q[14]<q[13]&&!(s.key==key&&s.tone==q[13])){s.key=key;q[13]*=.89f;const float l=q[12]*.3f+q[13]*.59f+q[14]*.11f;for(int c=12;c<15;c++)q[c]+=(l-q[c])*.5f*sat(T_sodium);s.tone=q[13];}continue;}
  if(white){const DWORD t=GetTickCount();if(s.key!=key||t-s.last>1500){s.key=key;s.set=-1;s.since=t;}s.last=t;if(t-s.since<600||s.set==q[16])continue;s.was=q[16];q[16]=s.set=s.was*(.12f+.88f*(k-.05f)/.95f);continue;}
  if(s.key==key&&s.set==q[16])continue;                                            // done already in this list
  s.key=key;s.was=q[16];q[16]=s.set=s.was*share;lamps++;if(dark)atNight++;
  static int saidRed=0,saidNight=0;int& count=dark?saidNight:signal?saidRed:said;if(count<(signal?24:6)){count++;Log("winter %s: %.1f %.1f %.1f colour %.2f %.2f %.2f strength %.2f now %.2f range %.1f type %d flags %08X in %d room %d",signal?"traffic light":"signal",q[8],q[9],q[10],q[12],q[13],q[14],s.was,s.set,q[21],d[17],d[18],d[26],d[27]);}
 }
}
static void guarded(float night,BYTE* L,DWORD n){if(bad)return;__try{step(night,L,n);}__except(EXCEPTION_EXECUTE_HANDLER){bad=true;Log("winter signals: fault, off");}}
// THREE values on the stack (the last one is not read there): the game's function takes 12 bytes off (ret 0xC). With two the drawing thread jumped into the lamp list: crash of Snow1483
typedef void(__fastcall* Give_t)(void*,void*,BYTE*,DWORD,DWORD);static Give_t give=nullptr;static bool taken=false;
static void __fastcall handed(void* self,void* edx,BYTE* L,DWORD n,DWORD third){
 if(stamp&&!dead&&T_off<.5f&&GetTickCount()-stamp<2500){lists++;gave=L;when=g_presents;guarded(f.night,L,n);}
 give(self,edx,L,n,third);
}
// From WinterScene, once a picture: takes the place in the game, and does the work itself where another mod sits there.
static void safe(float night){
 static bool tried=false;if(!tried){tried=true;taken=Site::call(0xABED21,0xABCB40,(void*)&handed,(void**)&give,"winter signals","Traffic lights may dye the snow in some pictures");}
 static UINT late=0,all=0;static DWORD told=0;all++;if(taken&&when!=g_presents)late++;
 if(taken&&GetTickCount()-told>20000){if(told)Log("winter signals: %u lists, %.1f lamps in one, %.1f of them traffic lights by night (share %.3f), %u of %u pictures began before the game handed over their list (it is turned down on the way, so none is a picture behind)",lists,lists?float(lamps)/lists:0.f,lists?float(atNight)/lists:0.f,.15f*T_signal,late,all);told=GetTickCount();lists=lamps=atNight=late=all=0;}
 if(!taken&&g_rlList&&g_rlCount)guarded(night,(BYTE*)(uintptr_t)*g_rlList,*g_rlCount);
}
}
