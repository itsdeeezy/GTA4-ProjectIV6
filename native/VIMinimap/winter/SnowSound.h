// Plays the recordings of winter_sounds.bin. A step starts in the moment the game plays its own (pedAudio::step), so it sits on the foot; on
// snow the game's hard step goes down, the deeper the more. Tyres of the driven car, snow falling out of trees, shovels, wind only when
// there is wind; falling snow itself makes no sound. Follows the game's effects slider, stops in the pause menu, indoors and behind other windows.
// WinterSounds=0 takes all of it out, the change at the game's step included. VIWinter\soundlog.flag (tests; holds a folder): every trigger and the whole output go there.
#include "SoundMix.h"
#pragma comment(lib,"winmm.lib")
namespace Hear {
static std::mutex lock;static Mixer* mix=nullptr;static volatile LONG state=0;static volatile DWORD fresh=0;static bool started=false,hooked=false;static FILE* trace=nullptr;static int played=0,gameSteps=0;
struct Ear{P at={},side={},car={};float volume=0;bool in=true;};static Ear ear;
struct Wall{P at;float much;DWORD t;};static Wall walls[16]={};
static double clock_(){static LARGE_INTEGER hz={};if(!hz.QuadPart)QueryPerformanceFrequency(&hz);LARGE_INTEGER t;QueryPerformanceCounter(&t);return double(t.QuadPart)*1000/hz.QuadPart;}
// tests: lines and sound go to the disk from a thread of their own, a slow drive must not hold up anybody
static std::string lines;static std::mutex lineLock;
static void note(const char* f,...){char b[500];va_list a;va_start(a,f);const int n=vsnprintf(b,sizeof b,f,a);va_end(a);if(n>0){std::lock_guard<std::mutex> l(lineLock);lines.append(b,std::min(n,int(sizeof b)-1));}}
static float slider(){                                         // the game's PREF_SFX_VOLUME, 0..10
 static const int* at=nullptr;static bool known=false;if(!known){known=true;const BYTE* g=(const BYTE*)GetModuleHandleA(nullptr);__try{const char* const* name=(const char* const*)(g+0xf8de10-0x400000);const int id=*(const int*)(name);const char* s=name[1];if(id==25&&s&&!strcmp(s,"PREF_SFX_VOLUME"))at=(const int*)(g+0x1160c48-0x400000)+25;}__except(EXCEPTION_EXECUTE_HANDLER){}Log("winter sound: effects volume %s",at?"follows the game":"not found, fixed");}
 if(!at)return .7f;const int v=*at;return v<0||v>10?.7f:v*.1f;}
static bool inFront(){DWORD id=0;GetWindowThreadProcessId(GetForegroundWindow(),&id);return id==GetCurrentProcessId();}
static bool live(){return state>0&&ear.volume>0&&!ear.in&&GetTickCount()-fresh<400&&!g_pauseUp;}
static void run(){Short::guard("winter sound",[]{
 {std::vector<BYTE> f;if(FILE* fp=open("winter_sounds.bin")){fseek(fp,0,SEEK_END);const long n=ftell(fp);fseek(fp,0,SEEK_SET);if(n>0&&n<16<<20){f.resize(n);if(fread(f.data(),1,n,fp)!=size_t(n))f.clear();}fclose(fp);}
  mix=new Mixer;if(!mix->open(std::move(f))){Log("winter sound: winter_sounds.bin missing or not readable, no winter sounds");InterlockedExchange(&state,-1);return;}Log("winter sound: %u recordings, %.1f MB",mix->count,mix->file.size()/1048576.f);}
 char dir[200]="";if(FILE* fp=open("soundlog.flag")){if(!fgets(dir,200,fp))dir[0]=0;fclose(fp);dir[strcspn(dir,"\r\n")]=0;}const bool all=dir[0]!=0;FILE* wave=nullptr;static std::vector<short> spool;static std::mutex sm;if(all){trace=fopen((std::string(dir)+"\\soundlog.csv").c_str(),"w");wave=fopen((std::string(dir)+"\\soundlog.pcm").c_str(),"wb");}
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);
 constexpr int B=5;WAVEFORMATEX w={};w.wFormatTag=WAVE_FORMAT_PCM;w.nChannels=2;w.nSamplesPerSec=HZ;w.wBitsPerSample=16;w.nBlockAlign=4;w.nAvgBytesPerSec=HZ*4;
 HANDLE ev=CreateEventA(nullptr,FALSE,FALSE,nullptr);HWAVEOUT out=nullptr;static short pcm[B][N*2];static WAVEHDR h[B];int starved=0;double hole=0;bool any1=false;int b=0,failed=0;double cost=0;int blocks=0;InterlockedExchange(&state,1);
 for(;;){
  if(!out){const MMRESULT e=waveOutOpen(&out,WAVE_MAPPER,&w,(DWORD_PTR)ev,0,CALLBACK_EVENT);if(e){out=nullptr;if(!failed++)Log("winter sound: no sound device (%u), trying again",e);Sleep(5000);continue;}
   if(failed>=0){Log("winter sound: device open");failed=0;}for(int i=0;i<B;i++){memset(&h[i],0,sizeof h[i]);h[i].lpData=(LPSTR)pcm[i];h[i].dwBufferLength=N*4;waveOutPrepareHeader(out,&h[i],sizeof(WAVEHDR));h[i].dwFlags|=WHDR_DONE;}b=0;}
  if(!(h[b].dwFlags&WHDR_DONE)){WaitForSingleObject(ev,40);continue;}
  {static double was=0;const double t=clock_();if(was&&any1&&t-was>50){starved++;hole=std::max(hole,t-was-50);if(all&&trace){std::lock_guard<std::mutex> l(lock);note("hole,%.1f,%.0f\n",t,t-was);}}was=t;}
  static bool front=true;static int look=0;if(++look>=10){look=0;front=all||inFront();}
  const bool on=GetTickCount()-fresh<400&&!g_pauseUp&&front;bool any;const double t0=clock_();
  {std::lock_guard<std::mutex> l(lock);if(ear.in||!(ear.volume>0))mix->master=0;any=mix->render(pcm[b],on);}
  cost+=clock_()-t0;if(++blocks==3000){Log("winter sound: %.3f ms for 10 ms of sound, %d sounds played, %d steps of the game, %d at once, peak %.2f, late %d times (worst %.0f ms)",cost/blocks,played,gameSteps,mix->peakVoices,mix->peakSeen,starved,hole);starved=0;hole=0;cost=0;blocks=played=gameSteps=0;mix->peakVoices=0;mix->peakSeen=0;}
  any1=any||all;if(!any&&!all){Sleep(15);continue;}
  if(wave){static bool begun=false;if(!begun){begun=true;std::thread([wave]{std::vector<short> o;std::string t;for(;;){Sleep(200);{std::lock_guard<std::mutex> l(sm);o.swap(spool);}if(!o.empty())fwrite(o.data(),2,o.size(),wave);o.clear();{std::lock_guard<std::mutex> l(lineLock);t.swap(lines);}if(trace&&!t.empty()){fwrite(t.data(),1,t.size(),trace);fflush(trace);}t.clear();}}).detach();}static bool first=true;if(first&&trace){first=false;std::lock_guard<std::mutex> l(lock);note("pcm,%.1f\n",clock_());}std::lock_guard<std::mutex> l(sm);spool.insert(spool.end(),pcm[b],pcm[b]+N*2);}
  h[b].dwFlags&=~WHDR_DONE;if(waveOutWrite(out,&h[b],sizeof(WAVEHDR))){waveOutReset(out);waveOutClose(out);out=nullptr;failed=-1;Sleep(2000);continue;}b=(b+1)%B;
 }
});InterlockedExchange(&state,-1);}                                     // no mixer, no change at the game's own step either
// one sound at a place; lock is held by the caller
static bool at(int group,P p,float level,float hidden=0,float pitch=1,float wait=0,int* own=nullptr){
 const P v=p-ear.at;const float r=v.len(),pan=r>.3f?v.dot(ear.side)/r*std::min(1.f,r*.4f):0;const bool ok=mix->shot(group,level,r,pan,hidden,pitch,wait,own);played+=ok;
 if(trace)note("shot,%.1f,%s,%.2f,%.2f,%.3f,%.2f,%.2f,%.2f,%.3f,%.3f,%d\n",clock_(),NAMES[group],p.x,p.y,level,r,pan,hidden,pitch,wait,ok);return ok;}
static float behind(P p){float m=0,near_=2.2f;const DWORD t=GetTickCount();for(auto& w:walls)if(w.t&&t-w.t<2600){const P d={w.at.x-p.x,w.at.y-p.y,0};const float r=d.len();if(r<near_&&fabsf(w.at.z-p.z)<2){near_=r;m=w.much;}}return m;}
// ---- steps ----
struct Under{int walk=-1;float cut=0;};
static Under under(P p,float speed){                            // what lies there, by the snow around the foot: the print itself may already be pressed in
 Under u;std::unique_lock<std::mutex> l(Snow::guard);if(!Snow::ready)return u;float z,f,kerb=-99;if(!Snow::Land::peek(p.x,p.y,z,f,&kerb)||fabsf(z-p.z)>.62f)return u;p.z=z;
 const Snow::Bed b=Snow::whole(p,Snow::amount);if(b.h<.003f)return u;float press[5],melt=0;const float o[5][2]={{0,0},{.3f,.1f},{-.1f,.3f},{-.3f,-.1f},{.1f,-.3f}};
 Snow::Grain low={};for(int i=0;i<5;i++){const Snow::Grain g=Snow::change({p.x+o[i][0],p.y+o[i][1],z});press[i]=g.press;melt+=.2f*g.melt;if(!i)low=g;}l.unlock();
 std::sort(press,press+5);const float trod=(press[0]+press[1]+press[2])/3,h=b.h*(1-.55f*trod)*(1-melt);if(h<.003f)return u;
 const bool run=speed>3.1f;int g;if(b.slush>.35f||b.wet>.55f)g=WET_WALK,u.cut=-16;else if(h<.014f)g=GRIT_WALK,u.cut=-5;else if(trod>.45f||b.packed>.45f||b.foot>.45f)g=PACKED_WALK,u.cut=-15;else if(h>.13f)g=DEEP_WALK,u.cut=-40;else g=FRESH_WALK,u.cut=-26;
 u.walk=g+run;return u;}
struct Walk{const void* ped=nullptr;P at={};DWORD t=0,played=0;float speed=1.4f;Under u;int take=-1;bool left=false;P last={};};static Walk walks[32];
// true: the game's own step goes down by cut
static bool foot(const void* ped,P p,int which,float& cut){
 const float r=(p-ear.at).len();if(r>30)return false;const DWORD t=GetTickCount();Walk* w=nullptr;for(auto& k:walks)if(k.ped==ped){w=&k;break;}
 if(!w){w=&walks[0];for(auto& k:walks)if(k.t<w->t)w=&k;*w=Walk();w->ped=ped;w->at=p;w->t=t;}
 const float dt=(t-w->t)*.001f;if(dt>.12f){const float v=P{p.x-w->at.x,p.y-w->at.y,0}.len()/dt;w->speed=dt<1.3f&&v<9?w->speed+(v-w->speed)*.6f:1.4f;w->at=p;w->t=t;}
 const bool lands=which==0xE||which==0xF,run=which==0x10||which==0x11;if(run)w->speed=std::max(w->speed,3.4f);P q=p;q.z-=1.f;const Under u=under(q,w->speed);if(u.walk<0)return false;cut=lands?u.cut*.6f:u.cut;
 if(which>=4&&!lands&&!run)return true;                        // scuffs: only quieter
 const DWORD gate=lands?260:w->speed>3.1f?170:250;if(t-w->played<gate)return true;w->played=t;
 // Faster feet come down harder and a little brighter, uphill heavier and lower; the two feet of a walker never sound quite alike and stand apart.
 const float wall=behind(p),v=w->speed;P go={p.x-w->last.x,p.y-w->last.y,0};const float far1=go.len();const bool known=far1>.25f&&far1<3;const float climb=known?std::max(-.3f,std::min(.3f,(p.z-w->last.z)/far1)):0;w->last=p;w->left=!w->left;
 const float level=lands?1.f:(u.walk&1?.85f+.055f*std::min(v-3,3.f):.42f+.43f*std::min(v,1.9f))*(1+.5f*fabsf(climb)),pitch=(u.walk&1?.985f+.012f*std::min(v-3,3.f):.955f+.030f*std::min(v,2.f))*(1-.12f*climb)*(w->left?1.012f:.990f);
 if(known){go=go*(1/far1);const float s=w->left?-.13f:.13f;q.x+=go.y*s;q.y-=go.x*s;}std::lock_guard<std::mutex> l(lock);q.z+=.05f;
 if(lands){at(LAND,q,u.walk>=GRIT_WALK?.45f:.8f,wall);at(u.walk|1,q,.8f,wall,.95f);}else at(u.walk,q,level,wall,pitch,0,&w->take);return true;}
typedef void(__fastcall* StepFn)(BYTE*,void*,int,int);static StepFn stepNext=nullptr;
static bool read(BYTE* a,const void*& ped,P& p){__try{const BYTE* e=*(BYTE**)(a+0x120);if(!e)return false;const float* m=*(float* const*)(e+0x20);if(!m)return false;ped=e;p={m[12],m[13],m[14]};return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static void __fastcall step(BYTE* a,void* edx,int which,int force){
 const void* ped;P p;float cut=0;bool known=false;if((which<6||which>=0xE&&which<=0x11)&&state>0&&(live()||trace)&&read(a,ped,p)){known=live()&&foot(ped,p,which,cut);gameSteps++;if(trace){std::lock_guard<std::mutex> l(lock);note("game,%.1f,%d,%.2f,%.2f,%.2f,%p,%.0f\n",clock_(),which,p.x,p.y,p.z,ped,cut);}}
 if(!known){stepNext(a,edx,which,force);return;}
 float* v=(float*)(a+0xBC);const float was=*v;*v=was+cut;stepNext(a,edx,which,force);*v=was;}
static void hook(){
 static const BYTE want[]={0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x81,0xEC,0xD8,0,0,0,0x56,0x57,0x8B,0xF9};
 hooked=Site::hook(0x97C7A0,want,sizeof want,(void*)step,(void**)&stepNext,"steps on snow","Steps on snow are then heard beside the game's own.");}
// ---- snow that falls out of a tree (Shed.h): size 0 .. 1, wait = its time in the air
static void fell(P p,float size,float wait){if(!live())return;std::lock_guard<std::mutex> l(lock);at(size>.55f?RUSH:THUD,p,.35f+.65f*size,0,1.35f-.35f*size,wait);}
// Script thread, every tick. 0-2 ear, 3-5 view, 6 volume 0..1, 7 indoors, 8 wind m/s, 9 gust, 10 blizzard, 11 depth under the tyres of the driven car,
// 12 its speed, 13 slip, 14-16 its place, 17 in a car, 18 tall walls around (0..1); then six floats a sound: place, kind, level, pitch.
// Kinds: 0 a footprint (level = speed; only heard where the step hook could not be set), 1 loose snow, 2 deep, 3 packed, 4 wet, 5 a body or a landing, 6 shovel, 7 plough, 8 Niko lands (as 0), 9 a slab, 20 a wall between (level = how much)
constexpr int HEAD=19;
static void take(const float* d,int n){
 if(!started){if(!(d[6]>0))return;started=true;hook();std::thread(run).detach();}
 ear.at={d[0],d[1],d[2]};ear.side=P{d[4],-d[3],0}.unit();ear.in=d[7]>.5f||!(d[6]>0);ear.volume=d[6]>0?d[6]*slider():0;fresh=GetTickCount();if(state<=0)return;
 static float slush=0;static int turn=0;const float depth=d[11],v=d[12];const auto& own=Storm::Throw::mine;const float slip=d[17]>.5f&&GetTickCount()-own.t<200?std::max(own.rub,.7f*d[13]):d[13];      // what the wheels really do, from their bones (Throw.h)
 if(depth>.002f&&++turn%6==0){const P c={d[14],d[15],d[16]};float s=0;int m=0;std::lock_guard<std::mutex> l(Snow::guard);if(Snow::ready)for(int i=0;i<2;i++){const P s2=ear.side*(i?.75f:-.75f);P q=c+s2;float z,f;if(!Snow::Land::peek(q.x,q.y,z,f)||fabsf(z-q.z)>1.6f)continue;q.z=z;const auto b=Snow::whole(q,Snow::amount);s+=std::max(b.slush,.8f*b.wet);m++;}if(m)slush+=(s/m-slush)*.25f;}
 const Beds w={depth,v,slip,slush,d[9],d[10],Storm::roofs.overhead,d[17],ear.volume,ear.in?1.f:0.f,d[18]};std::lock_guard<std::mutex> l(lock);mix->beds(w);
 if(trace){static DWORD said=0;if(GetTickCount()-said>=50){said=GetTickCount();note("beds,%.1f",clock_());for(int i=0;i<11;i++)note(",%.4f",(&w.depth)[i]);note(",%.2f,%.2f,%.2f\n",d[14],d[15],d[16]);}}
 for(int i=0;i<n;i++){const float* q=d+HEAD+6*i;const P p={q[0],q[1],q[2]};const float g=q[4],h=q[5];const int kind=int(q[3]+.5f);
  switch(kind){
   case 0:case 8:if(!hooked){const Under u=under(p,g);if(u.walk>=0)at(kind?LAND:u.walk,p,.8f);}break;
   case 1:at(FRESH_WALK,p,g,0,h);break;case 2:at(DEEP_WALK,p,g,0,h);break;case 3:at(PACKED_WALK,p,g,0,h);break;case 4:at(WET_WALK,p,g,0,h);break;case 5:at(LAND,p,g,0,h);break;
   case 6:at(SHOVEL,p,g,0,h);break;case 7:at(SHOVEL,p,g,0,.62f*h);break;case 9:at(THUD,p,g,0,h);break;
   case 20:{static int k=0;Wall* w=nullptr;for(auto& o:walls)if(o.t&&(o.at-p).len()<1.6f){w=&o;break;}if(!w)w=&walls[k++&15];*w={p,g,GetTickCount()};}break;}}
}
}
