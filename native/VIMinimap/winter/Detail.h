// GTA IV swaps cars, people and street furniture to crude models at distances chosen for the consoles of 2008: a car loses its good body at
// 20 m and its wheels at 80 m, a person at 15 m, all times the view distance of the menu. This moves those distances out while it is winter and
// puts them back afterwards. VIWinter.ini DetailDistance = 1..3 (1 = as the game has it, 0 = hands off altogether); what it means in total:
//   cars and people: that many times as far.   the city (furniture, buildings, trees): 1.35 times at 2 (where the menu's own slider ends), 1.7 at 3.
// The city costs memory and draw calls, so it shrinks back when the address space runs short, and stays the game's own under ray tracing, where
// every single object costs. There every moving part of a car or a person costs about 11 us on the one busy thread of Remix, so RtxCarView (wheels and glass)
// and RtxPeopleView may ask for less than DetailDistance (0 = the same, there never under 2); a small graphics card asks for less too (RtxCard, RxFast.h). Only numbers in memory change, all on the game's update thread (Radar_hk), only in the 1.2.0.59 exe and only when
// the code that reads them is where it belongs. A number the game sets anew in between (menu slider, new session) counts as the game's own again.
namespace Detail {
struct Knob{DWORD at;float lo,hi;float own,set;bool on;};
enum{CARHI,CARLO,PED0,PED1,PED2,PED3,PED4,PED5,CITY,FADE,KNOBS};
static Knob k[KNOBS]={
 {0x103CC80,5,400},{0x103CC84,20,1600},                                                          // visualSettings.dat car.lod.distance.high 20, .low 80 (wheels and glass end at .low)
 {0x1050D04,2,300},{0x1050D08,1,200},{0x1050D0C,2,400},{0x1050D10,2,600},{0x1050D14,2,500},{0x1050D18,2,600},   // people: 15 on foot, 7 in a car, 30, 55, then 35 and 55 for the finer steps
 {0x103F6C4,.999f,1.001f},                                                                       // factor on the view distance (menu: 0.725..2.0); 1, nobody writes it
 {0x103F714,9.9f,110.1f}};                                                                       // metres on top for things without a far model (menu: 10..110)
static int state=0;static float at=-1,city=1;                                                     // state: 0 not looked yet, 1 ours, -1 left alone
static float wish=-1;                                                                            // from the ini
static float highs[8]={},lows[8]={};static int kept=0;                                            // what a car model may carry from us
static bool code(DWORD at,const BYTE* op,int n,DWORD arg){const BYTE* p=(const BYTE*)VA(at);return !IsBadReadPtr(p,n+4)&&!memcmp(p,op,n)&&*(const DWORD*)(p+n)==DWORD(VA(arg));}
static bool look(){
 static const BYTE mul0[]={0xF3,0x0F,0x59,0x05},mul1[]={0xF3,0x0F,0x59,0x0D},add0[]={0xF3,0x0F,0x58,0x05};
 if(!g_exeOk)return false;
 if(!code(0x8DE467,mul0,4,k[CARHI].at)||!code(0x8DE493,mul1,4,k[CARLO].at)||!code(0xA797D8,mul0,4,k[CARHI].at)||!code(0xCA2625,mul0,4,k[PED0].at)||!code(0xCA26DF,mul0,4,k[PED4].at)||!code(0xAE4B87,mul0,4,k[CITY].at)||!code(0xA8A676,add0,4,k[FADE].at))return false;
 for(auto& q:k){const float v=*(volatile float*)VA(q.at);if(!(v>=q.lo&&v<=q.hi))return false;}
 return true;
}
static void put(Knob& q,float times){
 volatile float* p=(volatile float*)VA(q.at);const float v=*p;
 if(!q.on||v!=q.set)q.own=v;                                                                     // the game's own, or the game has just set it anew
 const float want=times==1?q.own:q.own*times;q.set=want;q.on=times!=1;if(v!=want)*p=want;
}
// Trees turn into billboards from half the fade distance + 20 m on; the game works that out only when the menu changes (0xC87760).
static void trees(){
 float* t=(float*)VA(0x16FB6A0);const float a=k[FADE].own*.5f+20,b=k[FADE].set*.5f+20,now=t[5];static float ours=-1;
 if(fabsf(now-a)>.05f&&fabsf(now-ours)>.05f)return;
 if(now!=b){t[5]=b;t[7]=b+40;t[8]=b*b;}ours=b;
}
// A car model takes its two distances along when it is loaded. Only models with a car on the street are touched: those cannot be unloaded meanwhile.
static int cars(){
 BYTE* pool=*(BYTE**)VA(0x12E22A4);if(!pool)return 0;BYTE* flags=*(BYTE**)(pool+4);BYTE* mem=*(BYTE**)pool;const int count=*(int*)(pool+8),size=*(int*)(pool+12);
 if(!flags||!mem||count<=0||count>4096)return 0;int changed=0;
 auto one=[&](float have,float m,const float* old){for(int i=0;i<kept;i++)if(fabsf(have-m*old[i])<.002f*have+.01f)return true;return false;};
 for(int i=0;i<count;i++){
  if(flags[i]&0x80)continue;const short id=*(short*)(mem+i*size+0x2E);if(id<0)continue;
  BYTE* mi=((BYTE**)VA(0x1295CD8))[id];if(!mi)continue;const float m=*(float*)(mi+0x88);if(!(m>.05f&&m<20))continue;
  BYTE* d=*(BYTE**)(mi+8);if(d)d=*(BYTE**)(d+0xB4);else{BYTE** q=*(BYTE***)(mi+0xC);d=q?*q:nullptr;}if(!d)continue;
  float* t=(float*)(d+0x50);
  if(!*(DWORD*)(d+0x48)){if(one(t[0],m,lows)&&t[0]!=m*k[CARLO].set){t[0]=m*k[CARLO].set;changed++;}continue;}      // a model with two steps only
  if(one(t[0],m,highs)&&one(t[1],m,lows)&&(t[0]!=m*k[CARHI].set||t[1]!=m*k[CARLO].set)){t[0]=m*k[CARHI].set;t[1]=m*k[CARLO].set;changed++;}
 }
 return changed;
}
static void keep(){
 for(int i=0;i<kept;i++)if(highs[i]==k[CARHI].set&&lows[i]==k[CARLO].set)return;
 if(kept==8){for(int i=2;i<8;i++){highs[i-1]=highs[i];lows[i-1]=lows[i];}kept=7;}                  // [0] is the game's own and stays
 highs[kept]=k[CARHI].set;lows[kept++]=k[CARLO].set;
}
static void count(){          // test runs: how many cars and people there are, how far the farthest is
 struct{DWORD at;const char* name;}p[2]={{0x12E22A4,"cars"},{0x18B6F1C,"people"}};char line[200];int w=0;const float* eye=(float*)VA(0x128E340);
 for(auto& q:p){
  BYTE* pool=*(BYTE**)VA(q.at);if(!pool)continue;BYTE* flags=*(BYTE**)(pool+4);BYTE* mem=*(BYTE**)pool;const int size=*(int*)(pool+12),n=*(int*)(pool+8);int all=0,near50=0,near100=0;float far0=0,own=0;
  for(int i=0;i<n&&i<4096;i++){if(flags[i]&0x80)continue;BYTE* e=mem+i*size;const float* m=*(float**)(e+0x20);const float* o=m?m+12:(float*)(e+0x10);
   const float d=sqrtf((o[0]-eye[0])*(o[0]-eye[0])+(o[1]-eye[1])*(o[1]-eye[1])+(o[2]-eye[2])*(o[2]-eye[2]));all++;near50+=d<50;near100+=d<100;if(d<2000)far0=std::max(far0,d);own=std::max(own,*(float*)(e+0x50));}
  w+=sprintf(line+w,"%s%s %d (%d in 50 m, %d in 100 m, farthest %.0f, own distance %.0f)",w?", ":"",q.name,all,near50,near100,far0,own);
 }
 if(w)Log("detail %.2f: %s",at,line);
}
static void work(bool live,float forced){
 static DWORD last=0,said=0;if(state<0||GetTickCount()-last<250)return;last=GetTickCount();
 if(wish<0){char s[16]="";GetPrivateProfileStringA("Winter","DetailDistance","1",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());wish=std::max(0.f,std::min(3.f,float(atof(s))));}
 const float asked=forced>=0?std::min(3.f,forced):wish,want=IsRemix()&&asked>0?std::max(2.f,asked):asked;      // RTX keeps at least 2: only cars and people follow there, 1 gave no time but cruder cars at half the way (Snow1620, lead 25 Dec); RtxCarView = 1 still asks for less
 if(!state){
  if(!live||want<=0)return;                                                                       // 0: not even looked at
  if(!look()){state=-1;Log("detail distance: the game's numbers are not as expected, left alone");return;}
  state=1;highs[0]=*(float*)VA(k[CARHI].at);lows[0]=*(float*)VA(k[CARLO].at);kept=1;
 }
 const float D=live?std::max(1.f,want):1.f;
 // The city needs memory: all of it from 900 MB of free addresses on, nothing below 600, in quarters so that it does not breathe.
 static float room=1;if(Budget::run&&Budget::room>0){const float r=std::max(0.f,std::min(1.f,(Budget::room-450)/300.f));if(r<=room-.25f||r>=room+.25f||r==0||(r==1&&Budget::room>1000))room=floorf(r*4)/4;}
 city=1+(IsRemix()?0.f:(D-1)*.35f*room);
 put(k[CITY],city);put(k[FADE],city);
 // Cars are measured with the view distance too: take the city's share out again, so that D is what the figure says.
 const bool rx=IsRemix();const float small_=!rx||T_rxcard<=0?3.f:T_rxcard<10?1.25f:T_rxcard<14?1.5f:3.f;
 const float C=rx?std::max(1.f,std::min(std::min(D,small_),T_rxcar>0?T_rxcar:3.f)):D,H=rx?std::max(1.f,std::min(std::min(D,small_),T_rxfolk>0?T_rxfolk:3.f)):D;
 put(k[CARHI],std::min(D,small_)/city);put(k[CARLO],C/city);for(int i=PED0;i<=PED5;i++)put(k[i],H);
 keep();const int changed=cars();trees();
 at=D;static float told=-1,toldCity=-1,toldC=-1,toldH=-1;
 if(D!=told||city!=toldCity||C!=toldC||H!=toldH){told=D;toldCity=city;toldC=C;toldH=H;Log("detail distance %.2f: cars %.0f / %.0f m, people %.0f m, city x%.2f + %.0f m (view distance of the menu %.2f), %d car models changed",D,k[CARHI].set*city,k[CARLO].set*city,k[PED0].set,city,k[FADE].set,*(float*)VA(0x118D838),changed);}
 static int qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(qa&&T_mute<.5f&&GetTickCount()-said>5000){said=GetTickCount();count();}
}
static void tick(bool live,float forced){__try{work(live,forced);}__except(EXCEPTION_EXECUTE_HANDLER){state=-1;Log("detail distance: fault, off");}}
}
