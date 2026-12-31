// RTX: the plugin turns the time cycle's colour correction into a white balance and doubles it. In FOGGY, the weather winter runs
// in, the night hours hold 96 111 120: lamp light on snow loses its red and turns olive. This gives those hours a clean balance,
// in memory only: lamps stay warm, snow away from them goes blue. FusionFix's column belongs to Daylight.h.
namespace NightRx {
static DWORD* table=nullptr;static DWORD was[11];static bool on=false,bad=false;
static DWORD& cell(int h){return table[(h*9+6)*132+38];}
static void step(bool active){
 static DWORD at=0;if(bad||GetTickCount()-at<250)return;at=GetTickCount();
 if(!table){
  const uintptr_t p=FindPattern("05 ? ? ? ? 50 8D 4C 24 60");table=p?*(DWORD**)(p+1):nullptr;
  auto grey=[&](int h){const DWORD c=cell(h);const int r=(c>>16)&255,g=(c>>8)&255,b=c&255;return r>50&&r<200&&g>50&&g<200&&b>50&&b<200;};
  if(!table||IsBadReadPtr(table,132*4*99)||!grey(0)||!grey(5)||!grey(10)){bad=true;Log("winter night: time cycle not as expected, left alone");return;}
  Log("winter night: midnight balance %08X, noon %08X",cell(0),cell(5));
 }
 if(on==active)return;on=active;
 static const float night[11]={1,1,.7f,.25f,0,0,.35f,.75f,1,1,1};
 for(int h=0;h<11;h++){
  if(!active){cell(h)=was[h];continue;}
  const DWORD c=was[h]=cell(h);auto mix=[&](int s,int v){const float a=float((c>>s)&255);return DWORD(a+(v-a)*night[h]+.5f)<<s;};
  cell(h)=(c&0xff000000)|mix(16,121)|mix(8,123)|mix(0,164);
 }
}
static void safe(bool active){__try{step(active);}__except(EXCEPTION_EXECUTE_HANDLER){bad=true;Log("winter night: fault, off");}}
}
