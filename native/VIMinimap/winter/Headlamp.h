// Car lamps for a white street. GTA IV aims both headlamps 21 degrees into the asphalt and lets them reach 10 m: on fresh snow that is a burnt patch
// before every bumper and nothing behind it. Here they become the low beam of a car of 2008: aimed at the horizon, even from about 5 to 40 m, the two
// lamps one light, halogen white. The game's own call for a car lamp (0xA3DE90, one lamp; 0xA3E070, the pair, FusionFix only) passes through here.
// FusionFix: the game's light only reaches walls, cars and people; what the snow gets of it is drawn by Lamps.h (HEAD and TAIL mark our lamps in the list).
// Remix has no lamp picture, only round cones that end hard: s + (1-s)s with the usual smoothstep. So the light is laid out as a ladder of cones, two
// far ones and one or two short ones, each made bell shaped by an inner cosine beyond 1 (tools\winter\beam.py has the curve). A car far away gets one.
// Strength is tied to the picture: at night one lux-like unit on flat snow adds .032 to its brightness (Snow1033, the old lamp at 2, 3, 4 and 5 m).
// The dark street has .09, the pool of a street lamp .40; the beam adds .10 to .13 from 2 to 10 m, .05 at 15, .02 at 20, .01 at 30 m. Before that it was 40 times too weak.
namespace Headlamp {
constexpr float HEAD=30.25f,TAIL=3.25f,BRAKE=3.26f;                            // reach in the game's light list: how Lamps.h knows them again
typedef void*(__cdecl* Lamp_t)(void*,float*,float*,float*,float,float,float,float,int,int,int,char,char);
typedef void*(__cdecl* Pair_t)(void*,float*,float*,float*,float,float,float,float,int,int,int,char);
static Lamp_t og=nullptr;static Pair_t ogPair=nullptr;static float night=0,dusk=0;static DWORD fresh=0;static bool rx=false,wanted=true;
// for tests (winter_tune.txt): whole on/off, Remix head, day share, tail, haze, lens by day, lens by night; FusionFix game light, its tilt, haze, snow, red on snow
static float T_on=1,T_rx=1,T_day=.035f,T_red=.4f,T_vol=1,T_lensDay=.45f,T_lens=.8f,T_ff=.42f,T_tilt=.055f,T_haze=1,T_snow=1,T_stop=1,T_veil=.34f,T_signal=1;
struct Tune{const char* k;float* p;};static const Tune tunes[]={{"hl",&T_on},{"hlrx",&T_rx},{"hlday",&T_day},{"hlred",&T_red},{"hlvol",&T_vol},{"hllensday",&T_lensDay},{"hllens",&T_lens},
 {"hlff",&T_ff},{"hltilt",&T_tilt},{"hlhaze",&T_haze},{"hlsnow",&T_snow},{"hlstop",&T_stop},{"hlveil",&T_veil},{"signal",&T_signal}};
static bool tune(const char* k,float v){for(auto& t:tunes)if(!strcmp(t.k,k)){*t.p=v;return true;}return false;}
static bool on(){return wanted&&T_carlights>.5f&&T_on>.5f&&T_off<.5f&&GetTickCount()-fresh<500;}
enum{OTHER,FRONT,REAR,SIREN};
// How much red: 1 = driving with lights, 3 = braking. The game (0xA42B10) lights the tail lamp with 1.75 x 2.5 x 4 = 17.5 and, on top of it, a brake lamp with
// 2.5 x 4 = 10 as long as the pedal is down: 1 : 1.6 together. The brake lamp counts 2 here. It fades out between 30 and 40 m, the tail lamp between 70 and 80.
constexpr float BEHIND=.30f,GLOW=3;                                            // FusionFix: metres behind the lamp, strength of a tail lamp
static float red(float x,float d2){return x<1.03f&&d2<41*41?2*x:std::min(1.2f,x/1.75f);}      // x = strength / 10
static int kind(const float* c){const uintptr_t a=(uintptr_t)c;return a==VA(0x12E23D0)?FRONT:a==VA(0x12E2340)?REAR:a==VA(0x12E23A0)?SIREN:OTHER;}
static P way(const float* m,float x,float y,float z){return P{m[0]*x+m[4]*y+m[8]*z,m[1]*x+m[5]*y+m[9]*z,m[2]*x+m[6]*y+m[10]*z};}
// ---- Remix ----
static bool coneIds=false;
struct Cone{float aside,up,outer,strength,reach;DWORD slot=0;};
constexpr Cone FAR_={12,.56f,20.83f,17969,60},MID={11.68f,14,51.16f,6554,61,1},               // within 30 m of the camera: two to each lamp and three from the middle, so that the
 FLOOD={0,14,76.64f,1790,62,2},CORE={0,-3.45f,15.48f,17979,63,2},FOOT={0,-17.8f,85,320,64,3},        // two lamps melt into one light without streaks or rings (fitted over the whole street, not only its middle)
 FAR2={0,-2.5f,21,45000,65},SHORT={0,14,55,15000,66},ALONE={0,1,30,40000,67};                // to 75 m, and beyond: from the middle, for both lamps
constexpr float BELL=8,LIFT=1.1f,HAZE=.02f;                                    // LIFT: higher than the lamp, or the street gets its light too flat and all of it before the bumper
static UINT said=0,lampsIn=0,raysOut=0,odd=0;static double spent=0;
static const float* ray(void* m,P at,P to,P colour,float power,float reach,float outer,bool bell,float vol,int a,int b,int s,char x,char y,DWORD slot=0){
 float p[3]={at.x,at.y,at.z},d[3]={to.x,to.y,to.z},c[3]={colour.x,colour.y,colour.z};
 DWORD* count=(DWORD*)VA(0x154CBBC);const DWORD was=*count;
 og(m,p,d,c,power,reach,outer*.4f,outer,a,b,s,x,y);
 if(*count!=was+1){odd++;return nullptr;}float* q=(float*)(*(BYTE**)VA(0x103EEDC)+was*0x80);
 if(fabsf(q[8]-at.x)+fabsf(q[9]-at.y)+fabsf(q[10]-at.z)>.01f||q[21]!=reach){odd++;return nullptr;}      // not the record we think it is: it stays as the game made it
 // 1.8.0 game_lights.cpp:245-250,326-330,694-697 keys every cone of a lamp on the
 // same (model/side, vehicle) pair. Keep its map override and use the low two bits
 // of the aligned vehicle ID for extra cones. mInstanceId is only a key, never dereferenced.
 if(coneIds&&slot){
  DWORD* id=(DWORD*)q+30;      // CLightSource +78 stable ID, +7C instance ID
  if(id[0]&&id[1]&&!(id[1]&3)){
   id[1]|=slot;
   static bool logged=false;if(!logged){logged=true;Log("winter car lamps: separate 1.8.0 cone IDs active (lamp %08lX, instance %08lX)",id[0],id[1]);}
  }
 }
 if(bell){const float co=cosf(outer*.0174533f);q[23]=co;q[22]=co+BELL*(1-co);}
 q[29]*=vol;raysOut++;return q;
}
static float power(float candela,float reach){const float r=.1f*(1-expf(-reach*.05f));return candela/(1500*3.14159f*r*r);}      // gta4-rtx: strength x 1500 from a ball of at most 10 cm
static void* remix(void* m_,float* at_,float* dir,float* c,float pw,float radius,float in,float out,int a,int b,int s,char x,char y){
 const int k=kind(c);const float* m=(const float*)m_;const P at={at_[0],at_[1],at_[2]};
 if(k==OTHER||k==SIREN)return og(m_,at_,dir,c,pw*(k==SIREN?.35f+.65f*dusk:.10f+.90f*dusk),radius,in,out,a,b,s,x,y);
 // The two lamps of a car come one after the other. How far the first one is from the middle is known from the picture before (the matrix has no place in it).
 struct Twin{P at;float side;int k;LONG frame;};static Twin twins[48]={};static int turn=0;static P last={};static int lastK=-1;static bool second=false;static LONG frame=-1;
 const P right=way(m,1,0,0),fwd=way(m,0,1,0),up=way(m,0,0,1);const P gap=at-last;
 const bool pair=lastK==k&&frame==g_presents&&!second&&gap.dot(gap)<7&&fabsf(gap.dot(fwd))<.3f&&fabsf(gap.dot(right))>.4f;float side=0;Twin* mine=nullptr;
 const P first=pair?last:at;float best=2.6f;for(auto& t:twins)if(t.k==k&&g_presents-t.frame<4){const P w=first-t.at;const float q=w.dot(w);if(q<best){best=q;mine=&t;}}
 if(pair){side=gap.dot(right)*.5f;if(!mine){mine=&twins[turn];turn=(turn+1)%48;}*mine={last,-side,k,g_presents};}else if(mine)side=mine->side;
 second=pair;last=at;lastK=k;frame=g_presents;const P mid=at-right*side;
 lampsIn++;const float outward=side>.05f?1.f:side<-.05f?-1.f:0.f;
 const P to=mid-f.cam;const float d2=to.dot(to);
 auto tell=[&](const char* what,float full,const float* q){if(said<36&&dusk>.9f&&d2<900&&pw>.01f&&q){said++;
  Log("car lamp by night: %s at %.1f %.1f %.1f, %.0f m away, in: strength %.2f reach %.1f, share %.2f, out: strength %.1f reach %.0f cone %.3f %.3f haze %.3f",what,at.x,at.y,at.z,sqrtf(d2),pw,radius,full,q[16],q[21],q[22],q[23],q[29]);}};
 if(k==FRONT){
  const float full=std::min(1.1f,pw/4.375f)*(T_day+(1-T_day)*dusk)*T_rx;if(full<.0005f)return nullptr;     // 12.5 x the .35 of iv6_winter_lights.toml
  const P warm={1,.84f,.62f};
  auto put=[&](const Cone& q,P p){const float u=q.up*.0174533f,w=q.aside*outward*.0174533f;tell("head",full,ray(m_,p,P{sinf(w)*cosf(u),cosf(w)*cosf(u),sinf(u)},warm,power(q.strength*full,q.reach),q.reach,q.outer,true,HAZE*T_vol,a,b,s,x,y,q.slot));};
  const P lift=fwd*.28f+up*LIFT;
  if(d2<30*30){put(FAR_,at+lift);put(MID,at+lift);if(pair){put(CORE,mid+lift);put(FOOT,mid+lift+fwd*.02f);}else put(FLOOD,mid+lift+fwd*.04f);}
  else if(d2<75*75)put(pair?SHORT:FAR2,mid+lift);
  else if(!pair)put(ALONE,mid+lift);
  return nullptr;
 }
 const float full=red(pw/.9f,d2)*(.05f+.95f*dusk)*T_red;if(full<.004f)return nullptr;                          // .09 of the game's strength (iv6_winter_lights.toml). It hangs free behind the bumper, or the bumper throws a dark strip of a metre (Snow1038), and looks at the ground: the red is gone after about 3 m
 if(d2>70*70&&pair)return nullptr;const bool one=d2>14*14;if(one&&pair)return nullptr;
 tell("tail",full,ray(m_,(one?mid:at)-fwd*.42f+up*.10f,P{0,-.44f,-.90f},P{1,.055f,.03f},power((one?40.f:22.f)*full,60),pair?60.5f:60.f,62,true,.25f*T_vol,a,b,s,x,y));
 return nullptr;
}
// ---- FusionFix: the light on walls, cars and people. It starts before the bumper, so a car no longer lights its own nose, and behind the boot. ----
static bool tests(){static const bool is=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;return is&&T_mute<.5f;}
static bool classic(const float* m,const float* at_,const float* c,float pw,float* at,float* dir,float& out,float& reach,float& inner,float& outer){
 const int k=kind(c);if(k!=FRONT&&k!=REAR)return false;const P fwd=way(m,0,1,0);
 if(k==FRONT){const P p=P{at_[0],at_[1],at_[2]}+fwd*.42f;at[0]=p.x;at[1]=p.y;at[2]=p.z;dir[0]=0;dir[1]=1;dir[2]=-T_tilt;out=pw*T_ff*(.15f+.85f*dusk);reach=HEAD;inner=9;outer=40;}
 else{const P p=P{at_[0],at_[1],at_[2]}-fwd*BEHIND,v=p-f.cam;at[0]=p.x;at[1]=p.y;at[2]=p.z;dir[0]=0;dir[1]=-1;dir[2]=-.30f;out=GLOW*red(pw*.1f,v.dot(v))*(.12f+.88f*dusk);reach=pw*.1f<1.03f&&v.dot(v)<41*41?BRAKE:TAIL;inner=20;outer=66;}
 if(k==REAR&&tests()){static DWORD told=0;static LONG shown=0;const P v=P{at_[0],at_[1],at_[2]}-f.cam;if(v.len()<11){if(GetTickCount()-told>1000){told=GetTickCount();shown=g_presents;}
  if(g_presents==shown)Log("red lamp near the camera: %.2f %.2f %.2f in %.2f out %.2f, by day %.2f",at_[0],at_[1],at_[2],pw,out,1-dusk);}}
 if(said<12&&dusk>.9f&&pw>.01f){said++;Log("car lamp by night: %s at %.1f %.1f %.1f, in: strength %.2f, out: strength %.2f reach %.2f",k==FRONT?"head":"tail",at_[0],at_[1],at_[2],pw,out,reach);}
 return true;
}
static void* __cdecl lamp(void* m,float* at,float* dir,float* c,float pw,float radius,float in,float out,int a,int b,int s,char x,char y){
 if(!on()||!m||!at||!c)return og(m,at,dir,c,pw,radius,in,out,a,b,s,x,y);
 if(rx){const double t=nowMs();void* v=remix(m,at,dir,c,pw,radius,in,out,a,b,s,x,y);spent+=nowMs()-t;return v;}
 float p[3],d[3],w,r,i,o;if(classic((float*)m,at,c,pw,p,d,w,r,i,o))return og(m,p,d,c,w,r,i,o,a,b,s,x,y);
 return og(m,at,dir,c,pw,radius,in,out,a,b,s,x,y);
}
static void* __cdecl pair(void* m,float* at,float* dir,float* c,float pw,float radius,float in,float out,int a,int b,int s,char x){
 float p[3],d[3],w,r,i,o;if(on()&&m&&at&&c&&classic((float*)m,at,c,pw,p,d,w,r,i,o))return ogPair(m,p,d,c,w,r,i,o,a,b,s,x);
 return ogPair(m,at,dir,c,pw,radius,in,out,a,b,s,x);
}
// FusionFix: round every lamp of a car the game paints a glow of a good metre (its corona, 0xC1F020). At night it covered half the car: the whole tail red,
// the front with its wheels milky white, and it stopped where our snow is painted over it. Near the camera it shrinks to the lamp; far off it stays, there it is
// all one sees of a car. gta4-rtx leaves these glows out altogether. Sirens and street lamps keep theirs.
typedef void(__cdecl* Glow_t)(int,int,int,int,float,float*,float,float,float,int,float,int,int,float*,int);static Glow_t ogGlow=nullptr;
static void __cdecl glow(int id,int r,int g,int b_,float bright,float* at,float size,float a8,float a9,int a10,float a11,int a12,int a13,float* a14,int a15){
 const uintptr_t from=(uintptr_t)_ReturnAddress();
 if(at&&on()&&(from==VA(0xA3F9BD)||from==VA(0xA3FA77)||from==VA(0xA42D1E)||from==VA(0xA42EB3)||from==VA(0xA43046))){
  const P v=P{at[0],at[1],at[2]}-f.cam;const float far_=sat((v.len()-12)/60);size*=T_veil+(1-T_veil)*far_;bright*=.6f+.4f*far_;}
 ogGlow(id,r,g,b_,bright,at,size,a8,a9,a10,a11,a12,a13,a14,a15);
}
// The glass of the lamp: at 10 the reflector drowns in one flat white disc. car.headlight.emissive.on of visualSettings.dat, both lamps.
static void lens(bool ours){
 static float had=0;static bool bad=false;if(bad||!rx)return;
 __try{float* q=(float*)VA(0x12E22A8);if(!had){if(!(q[1]>.5f&&q[1]<100&&q[1]==q[2])){bad=true;return;}had=q[1];}
  const float now=ours?had*(T_lensDay+(T_lens-T_lensDay)*dusk):had;if(q[1]!=now)q[1]=q[2]=now;}__except(EXCEPTION_EXECUTE_HANDLER){bad=true;}
}
static void update(float n){
 static bool tried=false;if(!tried){tried=true;rx=IsRemix();wanted=true;if(!Snow::Wet::option("CarLights"))T_carlights=0;      // later the options menu says it
 
  if(rx)coneIds=GtaRtx180()&&!g_safety.safeMode&&IniF("Safety","RtxConeIds",1)>=.5f;
  auto take=[](uintptr_t p,void* to,void** was,const char* what){
   if(p&&MH_CreateHook((void*)p,to,was)==MH_OK&&MH_EnableHook((void*)p)==MH_OK){Site::taken++;Log("winter car lamps, %s: ready",what);return true;}
   *was=nullptr;Site::out++;Log("PATCH stepped back: winter car lamps, %s: %s. They stay as the game has them",what,p?"MinHook refused":"another mod or another version was there first");return false;};
  const uintptr_t one=FindPattern("55 8B EC 83 E4 ? 83 EC ? 80 7D ? ? 8B 4D");
  // The addresses of colours, light list and lens belong to 1.2.0.59: only with the lamp call at its place there.
  if(one==VA(0xA3DE90))take(one,(void*)&lamp,(void**)&og,"one lamp");else{Site::out++;Log("PATCH stepped back: winter car lamps: not where 1.2.0.59 has them (%p). They stay as the game has them",(void*)one);}
  if(og&&!rx){const BYTE* q=(const BYTE*)VA(0xA3E070);if(q[0]==0x55&&q[1]==0x8B&&q[2]==0xEC&&q[3]==0x83&&q[4]==0xE4)take(VA(0xA3E070),(void*)&pair,(void**)&ogPair,"pair");
   const BYTE* g=(const BYTE*)VA(0xC1F020);if(g[0]==0x8B&&g[1]==0x15&&g[6]==0x56&&g[7]==0x8D&&g[8]==0x72)take(VA(0xC1F020),(void*)&glow,(void**)&ogGlow,"glow");}
 }
 night=sat(n);dusk=night*night*(3-2*night);fresh=GetTickCount();lens(on());
 static UINT pictures=0;static DWORD told=0;pictures++;if(fresh-told>15000){if(told&&rx)Log("car lamps: %.1f lamps and %.1f lights a picture, %.4f ms, %u records not mine, night %.2f",float(lampsIn)/pictures,float(raysOut)/pictures,spent/pictures,odd,night);told=fresh;pictures=lampsIn=raysOut=odd=0;spent=0;}
}
}
