// VIWinter. Included in IV6's existing renderer to share its Present, BeginScene and reset paths.
#include <chrono>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <new>
#include <eh.h>
#include <emmintrin.h>
#include <intrin.h>
#include "Raw.h"
#include "Brew.h"
static void WinterWindows(bool,float,float,int);
namespace RealWindows{namespace RoomsRx{static float T_on=1,T_glass=1,T_day=.05f,T_lamp=1.6f,T_reach=130,T_ior=1.5f,T_iorDay=.72f,T_spill=1,T_frost=1,T_one=0;static void trace(const float*,const float*);static bool glassUp();static bool glazed(const float* p,float nx,float ny,float hw,float hh);}}      // RoomsRtx.h
namespace Frost {
struct P {float x,y,z;
 P operator+(P a)const{return{x+a.x,y+a.y,z+a.z};}
 P operator-(P a)const{return{x-a.x,y-a.y,z-a.z};}
 P operator*(float s)const{return{x*s,y*s,z*s};}
 float dot(P a)const{return x*a.x+y*a.y+z*a.z;}
 P cross(P a)const{return{y*a.z-z*a.y,z*a.x-x*a.z,x*a.y-y*a.x};}
 float len()const{return sqrtf(dot(*this));}
 P unit()const{return *this*(1.f/std::max(.00001f,len()));}
};
struct Vtx {P p; DWORD c;float u,v;};
static_assert(sizeof(Vtx)==24);
using Mesh=std::vector<Vtx>;
struct Item {P at;float cs,sn,s;int id;};
struct Bulb{P p;DWORD c;float radius;};
struct Model {bool pendant=false,facade=false,stem=false;std::vector<Bulb> bulbs;Mesh data[3];remixapi_MeshHandle rh[3]={};};
struct Record {float k;P a,b;float w,h,alpha,meta,last;};
struct Packet {P cam,dir;float time,night,fall,decor,wind,detail;Record list[3072];};
static std::mutex m;
static Packet tx={},f={}; static int count,n;
static std::atomic<DWORD> stamp{0}; static bool dead=false,loaded=false; static int life=1;      // life: goes up with every device reset; what could not be made in one life is tried once more in the next
static float T_roomstart=1;
static float T_eyesync=1;
static float T_roomready=1;
static float T_rxroomair=1;
static float T_viewreset=1;
static float T_roomfirst=1;
static float T_rxroombanks=1;
static float T_roomrange=1;
static float T_roofretry=1;
static float T_roomfallback=1;
static float T_roomheight=1;
static float T_sceneFocus=1,T_sceneMotion=1;
static float T_hudwinter=1;      // 1: winter also where the game shows no HUD (its scenes, HUD switched off, film cameras); 0: only in the HUD pass, as up to 25 Dec
static IDirect3DSurface9 *depth=nullptr; static float vp[16]; static LONG sampled=-1,frame=-1;
static std::mutex eyeLock;
static void publishEye(const float* matrix){
 std::unique_lock<std::mutex> lock(eyeLock,std::defer_lock);
 if(T_eyesync>.5f)lock.lock();
 if(matrix){memcpy(vp,matrix,sizeof vp);sampled=g_presents;}
 else sampled=-1;
}
static LONG hudAt=-1;      // the picture WinterHud last ran in

#include "Steady.h"
static std::map<std::string,int> ids;
static std::vector<Model> models;
static std::vector<Item> anchors;
static std::unordered_map<int,std::vector<unsigned>> bins;static std::vector<std::pair<int,unsigned>> onBirches;
static int bin(int x,int y){return (x+500)*2048+y+500;}
static IDirect3DTexture9 *tex[11]={}; // decor, glowing decor, powder, tracks, flakes, vapor
static Mesh geom[8]; static remixapi_MaterialHandle material[11]={};
static P right,up;
// RTX air: how much of the haze is kept by day, how far lamp light in it is balanced towards white, how strong the big tree's lamps burn by day.
static float T_rxclear=.35f,T_rxtint=1,T_treeday=.55f,T_pbody=2.6f,T_pshade=.12f,T_pbodyr=.45f,T_clock=0,T_fxlog=0;      // how thick wheel powder stands in FusionFix and in RTX. Remix mixes in linear light, where white over dark paint counts double: at 1 the boot lid was 162 bright, in FusionFix 120 (Snow1087, 1086)
static float sat(float a){return std::min(1.f,std::max(0.f,a));}
static DWORD col(float r,float g,float b,float a=1){return D3DCOLOR_ARGB((int)(sat(a)*255),(int)(sat(r)*255),(int)(sat(g)*255),(int)(sat(b)*255));}
namespace Film{static void retune(float);}static float T_carlights=1;static float T_carskin=1,T_carred=0,T_skinsnow=1,T_skinsalt=1,T_skinforce=0,T_wheelsnow=1,T_poseold=0,T_poselose=0,T_icein=2.2f;static float T_softsnow=2.5f,T_filmskin=1,T_filmtest=0,T_bonelog=0,T_filmrough=0;      // RTX: how much of the sky's light the soft snow film on cars gives back (test word softsnow)
static float T_hmove=-1,T_npclit=0,T_facetame=-1,T_headway=-1,T_npcsss=0,T_folk=1,T_pglow=.84f,T_pglown=.20f,T_plamp=.25f,T_heads=-1,T_hair=-1,T_wear=-1,T_hairbit=1,T_hairtime=0,T_curls=1,T_hwide=1,T_hinside=1.5f,T_hfloor=.34f,T_hcontact=.25f,T_hk1=.085f,T_hk2=.16f,T_hsun=1,T_hmany=2.5f,T_hdepth=.95f;
static float T_oldground=0;      // test word oldground: 1 = hollows of the road as before; the earlier shaders too where a test stage brings oldground.bin (GroundShade.h)
static float T_relief=-1;static float T_paint=0;      // test word paint: 1 head and hair, 2 hair alone, in one loud colour (NpcLive.h, Paint)
static float T_skids=0;      // Skids.h
namespace Dents{static float T_dents=1;}      // Dents.h: car snow follows the dents
static float T_rinkdry=1;      // tune word rinkdry: 1 = no water, floe or ice of a pond where our rink is, asked at every picture; 0 = as before, asked once when the winter begins (Frozen.h)
static float T_white=-1,T_wday=1.19f,T_wgam=1.02f,T_wthin=.5f,T_wround=1,T_wdusk=.2f,T_wclear=.5f,T_wsun=1.1f,T_wfar=.8f,T_wsnow=1.1135f,T_wlow=2.6f,T_whigh=3.6f,T_wice=.5f;static float T_eye=1,T_suncloud=1,T_sunw=.73f,T_shq=-1,T_suns=4;      // the white day (Daylight.h, Bounce.h, Sun.h)
static float T_snowparcel=1;
static float T_keep=1,T_help=1,T_ahead=1,T_blend=.5f,T_lead=1,T_bare=0,T_own=1;      // VIWinter.ini ClearJunctions, SnowHelpers, SnowAhead, OwnTrack (0 = as before): no bank where cars drive (Ground.h), threads beside the builder, pieces made ready along the way (Chunks.h), one look of the track behind a wheel (Strips.h)
static float T_rxrel=1,T_rxmoon=1,T_trails=1;      // relief of untouched snow, far light under clouds, tracks behind the wheels at once (TrackMap.h, Strips.h)
static float T_roofs=1;
static float T_gshade=3,T_gaf=4,T_gtest=0,T_gsort=0,T_hcut=1/* the haze steps over what cannot count (0 = as before) */;      // the snow of the ground on the graphics card: 1 shaders by distance + 2 by day (0 = one for all, as before), sharpness at flat angles, tests: 1 one pixel 2 solid 3 near pieces only 4 far pieces only, 1 = near to far
static float T_cpulane=0;static volatile DWORD laneDraw=0,lanePrep=0;static float T_drag=0,T_dragp=0;      // test runs: so many ms wasted per picture on the drawing thread (drag) or the preparing one (dragp). How much of it the frame gets longer = how much a saving there is worth
static float T_deckgrade=1/* a climbing deck shows its upper snow to an eye in its own lane (Ground.h) */;static float T_postedges=-1,T_pavinggaps=-1,T_hallcuts=-1;/* ground of the snow at posts, on paving and in halls (Chunks.h): -1 = as in the ini */static float T_bootff=1,T_bootrx=1;static float T_hedgenight=1;static float T_roomroof=1/* 0 = a scene camera under a roof with no street below it, inside the box of a floor plan, counts as outside (CamRoom.h) */;static float T_roombay=1/* 0 = a scene camera beside the floor plan counts as outside (CamRoom.h) */;static float T_softruts=0/* the ruts of the traffic: soft wide edges (SoftRutEdges, Ground.h); 0 = the narrow ones, laid again at once */;static float T_slots=10/* finished pieces of ground that may wait for the graphics card at once (Chunks.h, FusionFix; Remix 10); 10 = as before */;static float T_rxcalm=1/* .7 = the calm shape of the road, but the fine normals of the snow stay by night */;static float T_rxtaper=1;static float T_rxjoin=1;static float T_ffprint=1;static float T_rxstitch=1;static float T_awning=1;static float T_softcaps=1;static float T_banklap=1;static float T_rxrim=1;static float T_rxnightjoin=1;static float T_camroom=1/* 0 = rooms by the player alone (CamRoom.h) */;static float T_treelamps=1,T_strings=1;static float T_steady=2;static float T_floors=1;static float T_sleeve=1,T_nodraw=0,T_giveway=1,T_refill=1,T_sieve=1/* the checks before every draw of the game ask as little as they can */,T_onepass=1,T_storm=1/* test: 0 = no haze, flakes and powder at all, to see what they cost */,T_hooks=1,T_panes=1,T_cpuhelp=0,T_cpu64=0,T_glassend=1,T_reread=0,T_field=1,T_lanelists=1/* 0: one list of lanes for all questions, as before */,T_altms=700,T_fast=255,T_mute=0;static float T_rxcar=0,T_rxfolk=0,T_rxback=1,T_rxcard=0,T_rxrays=.6f,T_rxcache=0,T_rxmaps=0;static float T_rxrut=1;static float T_eaves=1,T_dfull=26;static float T_hairsnow=-1;static float T_hairgain=1;/* hairway 1: the hair of finished heads takes the light the game has laid on the head (red stays red, as on the game's own hair); 0: light by direction. hairgloss: neutral gloss of the whole hair, hairlamp: gloss of the strongest lamp. skinkeep: how much of the light on skin is the game's own *//* hairturn: light of hair in turns, hairhalf: half the picture from the light further off, hairrank: fewer hairs for the second person and the others *//* cheap: 1 clothes with the middle mesh from two metres on, 2 their shadow always with the middle mesh, 4 light of hair and heads less often further off, 8 a quarter of the hairs for the second person too beyond two metres */static float T_cheap=15,T_bones=0/* 1 = write place, view and bones of the nearest lit head into the log, once */,T_mouthshow=0/* see NpcLit::show */,T_mouth=-1/* the inside of the mouth we have built: -1 = Mouth in VIWinter.ini (0 until it has been judged good) */,T_hairturn=1,T_hairhalf=1,T_hairrank=1,T_hairends=1,T_rxkeep=1,T_rxpart=7,T_rxfreeze=0,T_rxnear=2,T_rxset=1,T_rxown=0,T_rxheads=-1/* how many are ours: -1 = VIWinter.ini and what the card has left */,T_rxfar=10,T_rxroom=700,T_rxhide=1,T_rxmid=6.5f;static float T_hairway=1,T_hairgloss=.036f,T_hairlamp=.8f,/* hairday: more light on the hair in the sun (full from hairsunk on), hairfront: more from a lamp in front of it */T_hairday=.28f,/* hairdusk: share of its own colour in the last light, when the game's own is nearly black */T_hairdusk=.52f,T_hairsunk=.5f,T_hairfront=1.9f,/* hairback: how much darker the hair at the back of the head is at night where no lamp stands */T_hairback=.5f,T_skinkeep=1;static float T_grey=0,T_propGain=1,T_around=1,T_nsnow=1,T_rxbulb=1;static float T_dusk=1;static float T_carcoat=1;static float T_tint=-1;static float T_wall=-1,T_refl=-1,T_reflsay=0,T_fig=1,T_warm=1,T_feet=1,T_nrel=1,T_alike=1,T_coats=1,T_marks=0,T_crumbs=0,T_shade=-1,T_cast=1,T_spark=1,T_people=1,T_clothsnow=2,T_npc=-1,T_mist=1,T_glow=.48f,T_puff=1,T_flake=1,T_solid=1,T_ground=.925f,T_live=1,T_off=0,T_crisp=1,T_shed=1,T_count=0,T_dkeep=1,T_dfast=1,T_sclip=1,T_grass=1,T_water=1,T_smooth=1,T_treeglow=1,T_turn=1,T_trees=1,T_mark=0,T_cut=0,T_reach=1,T_parts=127,T_unord=1,T_slow=0,T_fog=1,T_shutter=.015f,T_blow=1,T_rxfog=1,T_rxmist=.30f,T_rxthin=.45f,T_femit=.7f,T_femitn=.30f,T_rxdark=1.3f,T_bentice=1,T_cuts=1/* the skaters' marks on the ice under RTX, see Trace.h */,T_choose=4,T_beyond=0,T_mail=1,T_mapstrip=2,T_often=1,T_calmer=1,T_samples=1,T_crew=1,T_blank=1,T_rxcrisp=1,T_grain=1,T_snug=1,T_treehide=1,T_rxrise=1.3f,T_rxday=1,T_rxind=1,T_rxsun=1,T_rxair=1,T_rxsky=1,T_day=1,T_plaza=1,T_detail=-1,T_lamp=.34f,T_dec=0,T_dnear=12,T_dmid=40,T_dfar=150,T_dday=72,T_dlit=12,T_dthin=1;static float T_film[2]={1,1};static bool g_solidMesh=false;namespace Keep{static float T_keep=1;static bool now=false;static bool put(const remixapi_InstanceInfo&,const remixapi_InstanceInfoBlendEXT&,const remixapi_InstanceInfoD3DOverridesEXT*);}      // now: this placement stands still
static float T_signight=1,T_rxwhite=1,T_rxgrain=1,T_rxspeck=1,T_rxedge=1,T_rxsink=1,T_rxlamp=1,T_rxreset=1;static float T_treesieve=1;/* smooth trees: exact filter at every draw of the game, 0 = as before */static float T_ledgejoin=1,T_roofstitch=1;static float T_tintnew=2,T_nightflat=2,T_nightglow=0,T_signal=.33f;static float T_sodium=1;      // RTX: warm lamps half as yellow by night (Signals.h)
static float T_carkeep=1;      // with carhold: after a minute at 90 km/h most of roof and boot and of its thickness is still there; 0 = as before
static float T_rxdents=1,T_dentseat=1,T_snowparts=1,T_denthold=12/* pictures the snow of a car keeps its last shape at most while the one for a new dent is made; 0 = gone at once */;
static float T_rxwreck=1;      // RTX: where a crash has bent the metal our snow, ice and dirt go (Wreck.cs), nothing stands in the air; 0 = as before
static float T_crashslide=1;      // with carhold: the roof slab goes over the windscreen only in a real crash (8 m/s lost at once), not when braking or touching another car; 0 = as before
static float T_glassrest=1;      // small flat rests on a rear window go altogether, what stays is thick (Shape.h); 0 = as before
static float T_roofroll=1;      // FF smooth cut and hanging lip, 0 restores separate columns
static float T_powderfirst=1;      // FF powder below the translucent contact
static float T_bladefirst=1;      // FF moving blades behind near frost
static float T_glasslope=1;      // FF keep deep glass deposits from folding over the cut
static float T_wetrim=1;      // FF glass contact, 0 restores the standing lip
static float T_carhold=1;      // a driven car keeps most of its snow and loses the rest bit by bit (Winter.cs, holds; Shape.h, small rests melt to frost); 0 = as before
static float T_carshare=1,T_carcalm=0;      // Rime.h Stuck.h: cars of one model share their ice and door snow (FusionFix); Coat.h: over 10 m/s one car is built at a time. 0 = as before
#include "Options.h"
// Less work for the drawing thread, the picture stays the same. A test word for one build (fast=N, 0 = all as before): 1 the script lets go of the frame before the snow field takes it in,
// 2 tyre snow with shared corners, 4 the track map is gathered by a helper, 8 the depth in front of a wheel every fourth picture.
static bool fast(int bit){return (int(T_fast)&bit)!=0;}
static bool g_drawnElsewhere=false;      // GameBuffers.h: Direct3D 9 itself allows the flag for dynamic buffers only, so it is used only where the drawing lies in the other program
static DWORD anew(UINT off=0){return g_drawnElsewhere&&T_refill>.5f&&!off?D3DLOCK_DISCARD:0;}      // for a buffer of ours that is filled again from its start: the old contents need not come over from the other program (GameBuffers.h)
static bool part(int bit){return (int(T_parts)&bit)!=0;}   // 1 flakes 2 ground 4 cars 8 roofs 16 decorations 32 spray and effects 64 lights
#include "PassLog.h"
namespace Headlamp{static bool tune(const char* k,float v);}
namespace Exterior{namespace Objects{static void want(bool);}}
#include "Mend.h"
// Two ways compared inside one drive: alt.WORD=N gives a tune word its other value every .7 s (altms), as many words as one likes; a file without any alt. word ends it. In winter_frames.csv
// the second column is 1000 higher in the other half. Two laps never have the same traffic: 107 and 128 pictures a second with the same words (Snow1539).
// QA can change room and HUD gates from the render thread, including alt. overrides.
static std::recursive_mutex tuneLock;
struct TuneRead{
 std::unique_lock<std::recursive_mutex> lock{tuneLock,std::defer_lock};
 TuneRead(){
  static const bool sync=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES&&IniF("Winter","TuneSync",1)>.5f;
  if(sync)lock.lock();
 }
};
struct Other{float* p;float b,a;};static std::vector<Other> others;static int swapped=0;
static void alternate(bool home=false){const int p=!home&&!others.empty()?int(GetTickCount64()/ULONGLONG(std::max(100.f,T_altms))&1):0;if(p==swapped)return;TuneRead guard;swapped=p;
 for(auto& o:others)if(p){o.a=*o.p;*o.p=o.b;}else *o.p=o.a;}
static void imposter(float);      // ../RtxImposterGuard.h
static void tune(){
 static int qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;static DWORD last=0;static FILETIME seen={};
 if(!qa||GetTickCount()-last<250)return;last=GetTickCount();
 WIN32_FILE_ATTRIBUTE_DATA a;if(!GetFileAttributesExA("winter_tune.txt",GetFileExInfoStandard,&a)||!CompareFileTime(&a.ftLastWriteTime,&seen))return;
 FILE* fp=fopen("winter_tune.txt","rb");if(!fp)return;seen=a.ftLastWriteTime;char word[200];TuneRead guard;alternate(true);others.clear();
 while(fscanf(fp,"%199s",word)==1){
  char* eq=strchr(word,'=');if(!eq)continue;*eq=0;const char* v=eq+1;
  struct{const char* k;float* p;}t[]={{"drag",&T_drag},{"wheelsnow",&T_wheelsnow},{"deckgrade",&T_deckgrade},{"postedges",&T_postedges},{"pavinggaps",&T_pavinggaps},{"hallcuts",&T_hallcuts},{"rxnightjoin",&T_rxnightjoin},{"rxrim",&T_rxrim},{"snowparcel",&T_snowparcel},{"banklap",&T_banklap},{"slots",&T_slots},{"softruts",&T_softruts},{"softcaps",&T_softcaps},{"awning",&T_awning},{"rxstitch",&T_rxstitch},{"scenemotion",&T_sceneMotion},{"scenefocus",&T_sceneFocus},{"ffprint",&T_ffprint},{"rxjoin",&T_rxjoin},{"rxreset",&T_rxreset},{"rxtaper",&T_rxtaper},{"rxcalm",&T_rxcalm},{"roombay",&T_roombay},{"roomroof",&T_roomroof},{"rinkdry",&T_rinkdry},{"roomstart",&T_roomstart},{"eyesync",&T_eyesync},{"roomready",&T_roomready},{"rxroomair",&T_rxroomair},{"viewreset",&T_viewreset},{"roomfirst",&T_roomfirst},{"rxroombanks",&T_rxroombanks},{"roomrange",&T_roomrange},{"roofretry",&T_roofretry},{"roomfallback",&T_roomfallback},{"roomheight",&T_roomheight},{"hudwinter",&T_hudwinter},{"camroom",&T_camroom},{"dragp",&T_dragp},{"cpulane",&T_cpulane},{"oldground",&T_oldground},{"lanelists",&T_lanelists},{"treesieve",&T_treesieve},{"tintnew",&T_tintnew},{"ledgejoin",&T_ledgejoin},{"roofstitch",&T_roofstitch},{"bootff",&T_bootff},{"bootrx",&T_bootrx},{"hedgenight",&T_hedgenight},{"nightflat",&T_nightflat},{"nightglow",&T_nightglow},{"signal",&T_signal},{"signight",&T_signight},{"rxwhite",&T_rxwhite},{"rxgrain",&T_rxgrain},{"rxspeck",&T_rxspeck},{"rxedge",&T_rxedge},{"rxsink",&T_rxsink},{"relief",&T_relief},{"gshade",&T_gshade},{"gaf",&T_gaf},{"gtest",&T_gtest},{"gsort",&T_gsort},{"hcut",&T_hcut},{"eye",&T_eye},{"suncloud",&T_suncloud},{"sunw",&T_sunw},{"wice",&T_wice},{"suns",&T_suns},{"shq",&T_shq},{"roofs",&T_roofs},{"giveway",&T_giveway},{"refill",&T_refill},{"onepass",&T_onepass},{"storm",&T_storm},{"mapcity",&T_mapcity},{"citycard",&T_citycard},{"hooks",&T_hooks},{"panes",&T_panes},{"cpuhelp",&T_cpuhelp},{"cpu64",&T_cpu64},{"glassend",&T_glassend},{"sieve",&T_sieve},{"reread",&T_reread},{"field",&T_field},{"altms",&T_altms},{"mute",&T_mute},{"fast",&T_fast},{"steady",&T_steady},{"wround",&T_wround},{"floors",&T_floors},{"keepclear",&T_keep},{"snowhelp",&T_help},{"snowahead",&T_ahead},{"snowblend",&T_blend},{"tracklead",&T_lead},{"bareroad",&T_bare},{"owntrack",&T_own},{"sleeve",&T_sleeve},{"nodraw",&T_nodraw},{"rxcar",&T_rxcar},{"rxfolk",&T_rxfolk},{"rxback",&T_rxback},{"rxcard",&T_rxcard},{"rxrays",&T_rxrays},{"rxcache",&T_rxcache},{"rxmaps",&T_rxmaps},{"white",&T_white},{"wday",&T_wday},{"wgam",&T_wgam},{"wthin",&T_wthin},{"wsnow",&T_wsnow},{"wdusk",&T_wdusk},{"wclear",&T_wclear},{"wsun",&T_wsun},{"wfar",&T_wfar},{"wlow",&T_wlow},{"whigh",&T_whigh},{"rxrel",&T_rxrel},{"sodium",&T_sodium},{"trails",&T_trails},{"rxmoon",&T_rxmoon},{"pshade",&T_pshade},{"pbodyr",&T_pbodyr},{"dents",&Dents::T_dents},{"skids",&T_skids},{"heads",&T_heads},{"softsnow",&T_softsnow},{"carskin",&T_carskin},{"carred",&T_carred},{"skinsnow",&T_skinsnow},{"skinsalt",&T_skinsalt},{"skinforce",&T_skinforce},{"poseold",&T_poseold},{"poselose",&T_poselose},{"icein",&T_icein},{"filmskin",&T_filmskin},{"filmtest",&T_filmtest},{"bonelog",&T_bonelog},{"filmrough",&T_filmrough},{"pglow",&T_pglow},{"pglown",&T_pglown},{"plamp",&T_plamp},{"npc",&T_npc},{"eaves",&T_eaves},{"propgrey",&T_grey},{"propgain",&T_propGain},{"dusk",&T_dusk},{"alike",&T_alike},{"coats",&T_coats},{"snowlog",&T_marks},{"crumbs",&T_crumbs},{"folk",&T_folk},{"wall",&T_wall},{"refl",&T_refl},{"reflsay",&T_reflsay},{"spark",&T_spark},{"warm",&T_warm},{"feet",&T_feet},{"nrel",&T_nrel},{"ice",T_film},{"sun",&T_shade},{"cast",&T_cast},{"dust",T_film+1},{"lamp",&T_lamp},{"dec",&T_dec},{"fig",&T_fig},{"crisp",&T_crisp},{"shed",&T_shed},{"count",&T_count},{"dkeep",&T_dkeep},{"dfast",&T_dfast},{"sclip",&T_sclip},{"grass",&T_grass},{"water",&T_water},{"smooth",&T_smooth},{"treeglow",&T_treeglow},{"treelamps",&T_treelamps},{"strings",&T_strings},{"turn",&T_turn},{"trees",&T_trees},{"dnear",&T_dnear},{"dmid",&T_dmid},{"dfar",&T_dfar},{"dday",&T_dday},{"dlit",&T_dlit},{"dthin",&T_dthin},{"detail",&T_detail},{"mist",&T_mist},{"glow",&T_glow},{"puff",&T_puff},{"flake",&T_flake},{"solid",&T_solid},{"ground",&T_ground},{"live",&T_live},{"carcoat",&T_carcoat},{"off",&T_off},{"mark",&T_mark},{"reach",&T_reach},{"parts",&T_parts},{"keep",&Keep::T_keep},{"unord",&T_unord},{"slow",&T_slow},{"fog",&T_fog},{"shutter",&T_shutter},{"blow",&T_blow},{"rxfog",&T_rxfog},{"rxmist",&T_rxmist},{"rxthin",&T_rxthin},{"femit",&T_femit},{"femitn",&T_femitn},{"bentice",&T_bentice},{"cuts",&T_cuts},{"choose",&T_choose},{"often",&T_often},{"calmer",&T_calmer},{"samples",&T_samples},{"crew",&T_crew},{"blank",&T_blank},{"rxcrisp",&T_rxcrisp},{"grain",&T_grain},{"snug",&T_snug},{"rxlamp",&T_rxlamp},{"treehide",&T_treehide},{"beyond",&T_beyond},{"mail",&T_mail},{"mapstrip",&T_mapstrip},{"rxdark",&T_rxdark},{"rxrise",&T_rxrise},{"rxday",&T_rxday},{"rxrut",&T_rxrut},{"rxind",&T_rxind},{"rxsun",&T_rxsun},{"rxair",&T_rxair},{"rxsky",&T_rxsky},{"day",&T_day},{"tint",&T_tint},{"cut",&T_cut},{"plaza",&T_plaza},{"people",&T_people},{"rxroom",&::RealWindows::RoomsRx::T_on},{"rxglass",&::RealWindows::RoomsRx::T_glass},{"rxrday",&::RealWindows::RoomsRx::T_day},{"rxrlamp",&::RealWindows::RoomsRx::T_lamp},{"rxreach",&::RealWindows::RoomsRx::T_reach},{"rxior",&::RealWindows::RoomsRx::T_ior},{"rxiorday",&::RealWindows::RoomsRx::T_iorDay},{"rxspill",&::RealWindows::RoomsRx::T_spill},{"rxfrost",&::RealWindows::RoomsRx::T_frost},{"rxone",&RealWindows::RoomsRx::T_one},{"clothsnow",&T_clothsnow},{"rxclear",&T_rxclear},{"rxtint",&T_rxtint},{"treeday",&T_treeday},{"pbody",&T_pbody},{"cardclock",&T_clock},{"fxlog",&T_fxlog},{"around",&T_around},{"nsnow",&T_nsnow},{"rxbulb",&T_rxbulb},{"dfull",&T_dfull},{"clothes",&T_wear},{"hairsnow",&T_hairsnow},{"hairgain",&T_hairgain},{"hairway",&T_hairway},{"hairgloss",&T_hairgloss},{"hairlamp",&T_hairlamp},{"hairturn",&T_hairturn},{"hairhalf",&T_hairhalf},{"hairrank",&T_hairrank},{"cheap",&T_cheap},{"mouth",&T_mouth},{"mouthshow",&T_mouthshow},{"bones",&T_bones},{"hairends",&T_hairends},{"rxkeep",&T_rxkeep},{"rxpart",&T_rxpart},{"rxfreeze",&T_rxfreeze},{"rxnear",&T_rxnear},{"rxset",&T_rxset},{"rxown",&T_rxown},{"rxheads",&T_rxheads},{"rxfar",&T_rxfar},{"rxmem",&T_rxroom},{"rxhide",&T_rxhide},{"rxmid",&T_rxmid},{"hairday",&T_hairday},{"hairdusk",&T_hairdusk},{"hairsunk",&T_hairsunk},{"hairfront",&T_hairfront},{"hairback",&T_hairback},{"skinkeep",&T_skinkeep},{"hdepth",&T_hdepth},{"paint",&T_paint},{"npclit",&T_npclit},{"facetame",&T_facetame},{"headway",&T_headway},{"npcsss",&T_npcsss},{"hair",&T_hair},{"hairbit",&T_hairbit},{"hairtime",&T_hairtime},{"curls",&T_curls},{"hwide",&T_hwide},{"hinside",&T_hinside},{"hfloor",&T_hfloor},{"hcontact",&T_hcontact},{"hk1",&T_hk1},{"hk2",&T_hk2},{"hsun",&T_hsun},{"hmany",&T_hmany},{"hmove",&T_hmove}};
  for(auto& x:t)if(!strcmp(x.k,word))*x.p=(float)atof(v);else if(!strncmp(word,"alt.",4)&&!strcmp(x.k,word+4))others.push_back({x.p,(float)atof(v),0});
  Headlamp::tune(word,(float)atof(v));if(!strcmp(word,"filmrough"))Film::retune(T_filmrough);if(!strcmp(word,"things"))Exterior::Objects::want(atof(v)>.5);
  if(!strcmp(word,"fogprobe"))PassLog::probe=float(atof(v));
  if(!strcmp(word,"streamads")){Options::streamAds=float(atof(v));if(Options::configured())Options::publishAds();}
  Mend::word(word,(float)atof(v));
  {struct{const char* k;float* p;}own[]={{"dentseat",&T_dentseat},{"denthold",&T_denthold},{"snowparts",&T_snowparts},{"rxdents",&T_rxdents},{"rxwreck",&T_rxwreck},{"carkeep",&T_carkeep},{"crashslide",&T_crashslide},{"glassrest",&T_glassrest},{"roofroll",&T_roofroll},{"powderfirst",&T_powderfirst},{"bladefirst",&T_bladefirst},{"glasslope",&T_glasslope},{"wetrim",&T_wetrim},{"carhold",&T_carhold},{"carshare",&T_carshare},{"carcalm",&T_carcalm}};for(auto& x:own)if(!strcmp(x.k,word))*x.p=(float)atof(v);else if(!strncmp(word,"alt.",4)&&!strcmp(x.k,word+4))others.push_back({x.p,(float)atof(v),0});}
  if(!strcmp(word,"imposter"))imposter((float)atof(v));
  if(!strcmp(word,"fogguard"))PassLog::guard=float(atof(v));
  if(!strcmp(word,"ahead")){int now=-1;for(const char* m:{"0_iv6_render64.asi","d3d9.dll"})if(HMODULE h=GetModuleHandleA(m))if(auto f=(int(__cdecl*)(int))GetProcAddress(h,"IV6_FramesAhead")){now=f(atoi(v));break;}Log("winter tune ahead=%s -> %d",v,now);}      // frames the game may be ahead of the 64-bit program; -1 = there is none
  if(!strncmp(word,"rtx.",4)&&g_rx&&g_rx->SetConfigVariable){const std::string u=std::string("user ")+v;Log("winter tune %s=%s -> %d",word,u.c_str(),int(g_rx->SetConfigVariable(word,u.c_str())));}   // test file only: the player's user.conf wins over the normal layer
 }
 fclose(fp);Log("winter tune mist %.2f glow %.2f puff %.2f flake %.2f solid %.0f ground %.3f live %.0f",T_mist,T_glow,T_puff,T_flake,T_solid,T_ground,T_live);
}
#include "RxCount.h"
// QA runs only: time of every frame and what the winter renderer spent in it -> winter_frames.csv (mark, off, frame ms, winter ms, waiting in Present ms, new Remix meshes, their KB, ms to hand them over)
static double winterMs=0;
static double nowMs(){static LARGE_INTEGER f={};if(!f.QuadPart)QueryPerformanceFrequency(&f);LARGE_INTEGER t;QueryPerformanceCounter(&t);return 1000.*double(t.QuadPart)/f.QuadPart;}
// cardclock: what one kind of work on cars takes within its step.
enum{CPunder,CPcoat,CPice,CPsalt,CPdriven,CPblown,CPkinds};static double carPart[CPkinds]={};
template<class F>static void carTime(int k,F f){if(T_clock<=0){f();return;}const double t=nowMs();f();carPart[k]+=nowMs()-t;}
static void burn(float ms){for(const double t=nowMs();nowMs()-t<ms;)_mm_pause();}
static void samplerStart();static void cutHooks(IDirect3DDevice9*);static void longFrame(double ms);
// One saved-state block for the session: making a full one every frame is slow and lets the driver stall.
static IDirect3DStateBlock9* saved=nullptr;static IDirect3DDevice9* savedDev=nullptr;
static IDirect3DStateBlock9* stateBlock(IDirect3DDevice9* d){
 if(saved&&savedDev==d&&SUCCEEDED(saved->Capture()))return saved;
 if(saved){saved->Release();saved=nullptr;}
 if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&saved)))saved=nullptr;
 savedDev=d;return saved;
}
static void frameTime(){
 PassLog::next();
 Options::apply();
 static int qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;static LONG seen=-1;if(!qa||seen==g_presents)return;
 tune();static int deep=GetFileAttributesA("winter_sample.flag")!=INVALID_FILE_ATTRIBUTES;if(deep){deep=0;samplerStart();}const LONG gone=g_presents-seen;seen=g_presents;static double last=0;double t=nowMs();
 static FILE* fp=nullptr;static int lines=0;if(!fp)fp=fopen("winter_frames.csv","w");
 if(fp&&last>0&&gone==1){fprintf(fp,"%d,%d,%.3f,%.3f,%.3f,%d,%.0f,%.3f\n",int(T_mark),int(T_off)+1000*swapped,t-last,winterMs,g_presentMs,RxCount::frameMade,RxCount::frameMB*1024,RxCount::frameMs);if(++lines%200==0)fflush(fp);}alternate();
 if(last>0)longFrame(t-last);last=t;winterMs=0;g_presentMs=0;RxCount::frame();
}
// The game has 4 GB of addresses, and the PC itself can have nothing left to give: Snow1190 ended when Windows had 30 of 72894 MB left and a
// list of 1.1 MB was refused in a thread without a catch. operator new asks lack() before it gives up: first what is held back here goes, then
// a thread of ours waits up to three seconds and the game's own threads 40 ms. After that the piece in hand is dropped and made again later.
namespace Short {
static void* volatile kept=nullptr;static std::atomic<int> times{0},waits{0};static std::atomic<DWORD> since{0};static thread_local bool patient=false;static thread_local int tries=0;static thread_local DWORD asked=0;
static void __cdecl lack(){
 const DWORD now=GetTickCount();if(now-asked>8000)tries=0;asked=now;since=now;++waits;
 if(void* p=InterlockedExchangePointer(&kept,nullptr)){VirtualFree(p,0,MEM_RELEASE);return;}
 if(++tries>(patient?30:4)){tries=0;throw std::bad_alloc();}
 Sleep(patient?100:10);
}
static const bool armed=(std::set_new_handler(lack),true);
// The snow's thread, every turn: 12 MB held back, given to the process but never touched, so they cost no memory of the PC. Taken again a minute after a shortage.
static void hold(){
 static DWORD next=0;const DWORD now=GetTickCount();if(kept||(next&&int(now-next)<0))return;next=now+10000;
 static int told=0;const int n=waits;if(n!=told){told=n;Log("memory is short: asked %d times so far for a place that was refused at first, %d pieces dropped",n,int(times));}
 MEMORYSTATUSEX m={sizeof m};if(since&&(now-since<60000||!GlobalMemoryStatusEx(&m)||m.ullAvailVirtual<400ull<<20||m.ullAvailPageFile<1500ull<<20))return;
 kept=VirtualAlloc(nullptr,12u<<20,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
}
static void hit(const char* who){
 const int n=++times;if(void* p=InterlockedExchangePointer(&kept,nullptr))VirtualFree(p,0,MEM_RELEASE);
 if(n<12||n%50==0)Log("out of memory in %s (%d times so far): piece skipped, tried again later",who,n);if(patient)Sleep(1500);
}
struct Fault{unsigned code;uintptr_t at;};
// The last catch of every thread of ours: one line, and only this thread's work ends.
template<class F> static void guard(const char* who,F f){
 patient=true;_set_se_translator([](unsigned c,EXCEPTION_POINTERS* p){throw Fault{c,uintptr_t(p->ExceptionRecord->ExceptionAddress)};});
 try{f();}
 catch(const std::bad_alloc&){Log("FAULT %s: out of memory, its thread stops",who);}
 catch(const std::exception& e){Log("FAULT %s: %s, its thread stops",who,e.what());}
 catch(const Fault& e){HMODULE m=nullptr;char n[MAX_PATH]="?";GetModuleHandleExA(6,(const char*)e.at,&m);if(m)GetModuleFileNameA(m,n,MAX_PATH);const char* s=strrchr(n,'\\');Log("FAULT %s: %08X at %s+0x%X, its thread stops",who,e.code,s?s+1:n,unsigned(e.at-uintptr_t(m)));}
 catch(...){Log("FAULT %s: unknown, its thread stops",who);}
}
// The game's own threads: a picture that ran out of memory is left as it is, and the next one is drawn again. False: a real fault, or it never ends.
static bool lean(DWORD code){
 static int n=0;if(code!=0xE06D7363||++n>200)return false;if(n<5||n%25==0)Log("out of memory while the winter is drawn (%d times so far): this picture stays unfinished",n);return true;
}
}
static FILE* open(const std::string& name){return fopen(("VIWinter\\"+name).c_str(),"rb");}
#include "Powder.h"
// card = only on the graphics card: the managed pool keeps a second copy in the game's own 4 GB. Such a texture has to be let go before a device reset.
static IDirect3DTexture9* readDDS(IDirect3DDevice9* d,const char* name,bool card=false,UINT cells=0){
 FILE* fp=open(name);if(!fp)return nullptr;
 DWORD h[32]={};IDirect3DTexture9* t=nullptr;
 const bool head=fread(h,4,32,fp)==32,two=head&&!h[21]&&h[22]==16&&(h[20]&0x20000);if(two)h[21]=D3DFMT_A8L8;const bool four=head&&!h[21]&&h[22]==32&&h[26]==0xff000000&&h[23]==0xff0000;if(four)h[21]=D3DFMT_A8R8G8B8;      // four = no blocks: heights that a threshold looks at (bakePlain.py)
 if(cells){
  if(!head||h[21]!=D3DFMT_DXT5||h[4]!=256*cells||h[3]!=512||!h[7]){fclose(fp);return nullptr;}
  h[7]=std::min<DWORD>(6,h[7]); // stop at eight texels per tile
 }
 if(head&&h[0]==0x20534444&&h[4]<=4096&&h[3]<=4096&&h[7]<=13&&
   (h[21]==D3DFMT_DXT1||h[21]==D3DFMT_DXT5||two||four)&&SUCCEEDED(Raw::of(d)->CreateTexture(h[4],h[3],h[7],0,(D3DFORMAT)h[21],card?D3DPOOL_SYSTEMMEM:D3DPOOL_MANAGED,&t,nullptr))){
  for(UINT j=0;j<t->GetLevelCount();j++){
   D3DLOCKED_RECT r;if(FAILED(t->LockRect(j,&r,nullptr,0))){t->Release();t=nullptr;break;}
   int w=std::max<DWORD>(1u,((h[4]>>j)+3)/4)*(h[21]==D3DFMT_DXT1?8:16),bh=std::max<DWORD>(1u,((h[3]>>j)+3)/4);if(two||four){w=std::max<DWORD>(1u,h[4]>>j)*(two?2:4);bh=std::max<DWORD>(1u,h[3]>>j);}
   bool ok=true;for(int y=0;y<bh;y++){
    BYTE* line=(BYTE*)r.pBits+y*r.Pitch;
    if(fread(line,1,w,fp)!=w){ok=false;break;}
    if(cells)Powder::guard(line,w/16,y,256>>j,IsRemix());
   }
   t->UnlockRect(j);if(!ok){t->Release();t=nullptr;break;}
  }
 }
 fclose(fp);
 if(t&&card){IDirect3DTexture9* c=nullptr;if(FAILED(Raw::of(d)->CreateTexture(h[4],h[3],h[7],0,(D3DFORMAT)h[21],D3DPOOL_DEFAULT,&c,nullptr))||FAILED(d->UpdateTexture(t,c))){if(c)c->Release();c=nullptr;}t->Release();t=c;}
 return t;
}
static float hash(UINT k){k^=k>>16;k*=0x7feb352d;k^=k>>15;k*=0x846ca68b;k^=k>>16;return float(k&0xffffff)/16777216.f;}
// Remix reads coverage directly from the material. U is remaining
// panel depth, V is a stable coordinate on the vehicle. Filter distant
// grain without blurring the depth ramp away at the last mip.
static IDirect3DTexture9* panelFilm(IDirect3DDevice9* d){
 IDirect3DTexture9* t=nullptr;
 if(FAILED(Raw::of(d)->CreateTexture(256,256,5,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,nullptr)))return nullptr;
 for(int level=0;level<5;level++){
  D3DLOCKED_RECT r;if(FAILED(t->LockRect(level,&r,nullptr,0))){t->Release();return nullptr;}
  int size=256>>level;
  for(int j=0;j<size;j++){
   DWORD* row=(DWORD*)((char*)r.pBits+j*r.Pitch);
   for(int i=0;i<size;i++){
    float u=(i+.5f)/size;
    float grain=(hash(i+256*j)-.5f)/(1+level);
    // Stable coverage in vehicle space. Thin saturated grains have
    // less diffuse return than dry powder. Keep a continuous light
    // ramp even at the distant mips where single grains disappear.
    auto panelSmooth=[](float x){x=sat(x);return x*x*(3.f-2.f*x);};
    float a=panelSmooth((u-.07f)*1.2f);
    float dry=panelSmooth((u-.12f)*1.28f);
    float white=.886f+.069f*dry+.078f*grain;
    // U is a thickness coordinate. Noise in cutout alpha creates
    // multiple opaque contour rings on a shallow or nearly bare hood.
    // Keep the transition monotone at every mip. Grain affects RGB only.
    float coverage=sat(.12f+1.04f*a);
    row[i]=col(white*.978f,white*.991f,white,coverage);
   }
  }
  t->UnlockRect(level);
 }
 return t;
}
static IDirect3DTexture9* sprite(IDirect3DDevice9* d,bool mist){
 IDirect3DTexture9* t=nullptr;
 if(FAILED(Raw::of(d)->CreateTexture(64,64,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,nullptr)))return nullptr;
 D3DLOCKED_RECT r;if(FAILED(t->LockRect(0,&r,nullptr,0))){t->Release();return nullptr;}
 bool rx=IsRemix();
 for(int j=0;j<64;j++)for(int i=0;i<64;i++){
  float x=(i-31.5f)/32,y=(j-31.5f)/32,rr=x*x+y*y;
  float a=mist?powf(sat(1-rr),2.20f)*(.943f+.057f*hash(unsigned(i+64*j))):sat((.87f-rr+.042f*sinf(atan2f(y,x)*6))*1.35f);
  if(mist){
   // A broken edge and overlapping wisps instead of concentric circles.
   float u=x+.11f*sinf(6.f*y+2.f*x)+.046f*cosf(13.f*y-8.f*x);
   float v=y+.095f*cosf(5.f*x-2.f*y)+.054f*sinf(11.f*x+6.f*y);
   float lobes=sat(1-u*u-v*v);
   float detail=.78f+.13f*sinf(17.f*x+7.f*y)*cosf(14.f*y-5.f*x)+.09f*hash(unsigned(i+j*64));
   a=(a*.28f+lobes*lobes*.72f)*detail*sat((1-rr)*4.f);
  }
  float tone=1;
  if(rx)tone=mist?powf(a,.78f):.32f+.68f*sat(a*1.15f);
  ((DWORD*)((BYTE*)r.pBits+j*r.Pitch))[i]=col(tone,tone,tone,a);
 }
 t->UnlockRect(0);return t;
}
static int model(const std::string& key){
 if(ids.count(key))return ids[key];
 FILE* fp=open(key+".mesh");if(!fp)return ids[key]=-1;
 UINT tris=0;fread(&tris,4,1,fp);if(!tris||tris>150000){fclose(fp);return ids[key]=-1;}
 Mesh a(tris*3);bool ok=fread(a.data(),sizeof(Vtx),a.size(),fp)==a.size();fclose(fp);
 if(!ok)return ids[key]=-1;
 int id=(int)models.size();models.emplace_back();
 models.back().facade=key.rfind("porch",0)==0||key.rfind("swag",0)==0;
 models.back().pendant=key.size()>2&&key.compare(key.size()-2,2,"AK")==0;
 models.back().stem=key=="wrap"||key=="wrap2";
 for(size_t i=0;i<a.size();i+=3){
  auto &b=models.back().data[(a[i].c>>24)==253?2:(a[i].c>>24)==254];
  for(int j=0;j<3;j++){Vtx v=a[i+j];v.c|=0xff000000;b.push_back(v);}
 }
 FILE* lights=open(key+".bulbs");if(lights){
  UINT count=0;if(fread(&count,4,1,lights)==1&&count<=50000){
   auto& v=models.back().bulbs;Log("winter lights %s %u",key.c_str(),count);v.resize(count);if(fread(v.data(),sizeof(Bulb),count,lights)!=count)v.clear();
  }fclose(lights);
 }
 Log("winter model %s %u tris",key.c_str(),tris);return ids[key]=id;
}
static int tree=-1,firstCourt=-1,lastCourt=-1;
namespace Norway{static void load(IDirect3DDevice9* d);}
struct Cap {std::vector<P> pts,norm;remixapi_MeshHandle rh=nullptr;};
using CarSkins=std::unordered_map<UINT,Cap>;
static CarSkins movingCars,parkedCars,weather;
static int ridges[5],banksLOD[5];
static void loadSkins(const char* file,CarSkins& carSkins){
 FILE* fp=open(file);if(!fp)return;
 char name[24];UINT n;
 while(fread(name,24,1,fp)==1&&fread(&n,4,1,fp)==1&&n<20000&&n%3==0){
  UINT h=0;name[23]=0;
  for(char* s=name;*s;s++){h+=*s;h+=h<<10;h^=h>>6;}
  h+=h<<3;h^=h>>11;h+=h<<15;
  auto& cap=carSkins[h];auto& v=cap.pts;v.resize(n);if(fread(v.data(),12,n,fp)!=n){v.clear();break;}
  if(&carSkins==&weather)continue;
  // Smooth shared vertices once in panel space. Keep the normals on folded edges.
  auto key=[](P v){return uint64_t((v.x+16)*4096)|(uint64_t((v.y+16)*4096)<<20)|(uint64_t((v.z+16)*4096)<<40);};
  std::unordered_map<uint64_t,P> normals;
  normals.reserve(n/4);
  for(UINT i=0;i<n;i+=3){
   P normal=(v[i+1]-v[i]).cross(v[i+2]-v[i]);
   if(normal.z<0)normal=normal*(-1);
   for(UINT j=i;j<i+3;j++){auto &d=normals[key(v[j])];d=d+normal;}
  }
  cap.norm.reserve(n);for(auto p:v)cap.norm.push_back((normals[key(p)]+P{0,0,.00018f}).unit());
 }
 fclose(fp);Log("winter cap profiles %d",(int)carSkins.size());
}
#include "Pieces.h"
#include "SnowField.h"
#include "LiveWheelsAU.h"
static void bill(int,P,float,float,DWORD,float);
#include "SlushAL.h"
#include "Budget.h"
#include "Dry.h"
#include "Detail.h"
#include "Dents.h"
#include "RxDents.h"
#include "LivePose.h"
namespace Snow{
#include "Rolling.h"
#include "TrackMemory.h"
#include "TrackPlaces.h"
#include "Scrape.h"
}
#include "Daylight.h"
#ifdef CAPLAB_OUTSIDE
namespace CamRoom{static bool in=false; static bool has(P){return false;} static void look(P){}}
#else
#include "CamRoom.h"
#endif
#include "ToneProbe.h"
#include "NightRx.h"
namespace Storm{
 static void veil(P,P,P,UINT,float);
 static void cloud(std::vector<Vtx>&,P,P,P,UINT,float,float shade=.95f);
 static P sprayWind();
 static void drop(P,P,float,float,UINT);
}
#include "SnowStuff.h"
#include "Film.h"
#include "SnowMarks.h"
#include "Headlamp.h"
#include "Lamps.h"
#include "NightTint.h"
#include "Sun.h"
#include "Skin.h"
#include "Hoops.h"
#include "Coat.h"
#include "Wipers.h"
#include "Beside.h"
#include "Rime.h"
#include "Stuck.h"
#include "Grime.h"
#include "Signals.h"
static int puffKind=0;
#include "Blowoff.h"
#include "Splat.h"
#include "Standing.h"
namespace Decor {struct Inst;struct Piece;}
namespace Figures {struct Stand;}
namespace Knock {
 static bool figureMotion;static const Figures::Stand* figure(const Figures::Stand&);
 static UINT epoch;static UINT revision(UINT);static bool moved(UINT);static bool torn(UINT);static bool pose(UINT,P&,P&,P&,P&);
 static void append(std::vector<Decor::Inst> list[][3],const float*);static void cuts(std::vector<UINT>&);
 static void prepare(int,const Decor::Piece&);static void uploadOne();static void draw(const std::vector<UINT>&);
}
#include "PropLight.h"
#include "Decor.h"
#include "Figures.h"
#include "DecorPhysics.h"
// The pictures everything here draws with. Those that could not be made (no memory, or a lost device while the game loads) come after the next device reset.
static void pictures(IDirect3DDevice9* d){
 auto get=[&](int i,const char* name){if(!tex[i])tex[i]=readDDS(d,name);};
 get(0,"decor.dds");tex[1]=tex[0];get(2,"snow.dds");get(3,"print.dds");if(!tex[4])tex[4]=sprite(d,false);if(!tex[6])tex[6]=sprite(d,true);
 if(!tex[5]||tex[5]==tex[6]){auto puff=readDDS(d,"puff.dds",false,2);tex[5]=puff?puff:tex[6];}tex[10]=tex[5];tex[7]=tex[2];get(9,"saltAN.dds");Decor::pictures(d);
}
// What comes from files and needs no graphics card: a quarter of a second. Early.h does it on a thread while the game is still loading.
static volatile LONG gathered=0;static void gather();      // 0 not yet, 1 under way, 2 all there
static bool init(IDirect3DDevice9* d){
 if(loaded){static int mine=1;if(mine!=life){mine=life;pictures(d);}else Decor::retryPictures(d);return true;}if(gathered==1)return false;if(!gathered){gathered=1;gather();gathered=2;}
 loaded=true;
 Decor::load(d);pictures(d);
 Log("winter init %u anchors tex %p %p %p remix %d",(UINT)anchors.size(),tex[0],tex[2],tex[3],IsRemix());return true;
}
// Where the birches are gone, so is what hung on them. Which game is running is only certain once its world is there, so not in gather().
static void strip(){
 if(onBirches.empty())return;if(Snow::Land::court)for(auto& q:onBirches){auto& v=bins[q.first];v.erase(std::remove(v.begin(),v.end(),q.second),v.end());}
 std::vector<std::pair<int,unsigned>>().swap(onBirches);
}
static void gather(){
 readShoes();if(!Coat::read()){loadSkins("caps.bin",movingCars);loadSkins("parked.bin",parkedCars);loadSkins("weather.bin",weather);}
 Decor::files();Figures::files();Knock::init();
 FILE* fp=open("placements.csv");char buf[256],name[48];tree=model("tree");
 for(int i=0;i<5;i++){banksLOD[i]=model("bank"+std::to_string(i));ridges[i]=model("ridge"+std::to_string(i));}
 auto rows=[&](FILE* fp,bool plaza){if(!fp)return;while(fgets(buf,sizeof buf,fp)&&anchors.size()<40000){
  Item a={};float h;
  if(sscanf(buf,"%47[a-zA-Z_0-9],%f,%f,%f,%f,%f",name,&a.at.x,&a.at.y,&a.at.z,&h,&a.s)!=6)continue;
  if(!plaza&&(Decor::replaces(name)||(Decor::ready&&!strncmp(name,"bank",4))))continue;       // bank rows were never drawn
  if(!strcmp(name,"angel"))if(FILE* q=open("angel0.tree")){fclose(q);continue;}      // the wire angels are drawn by Norway.h, choir
  if(!plaza&&!strcmp(name,"nutcracker")&&fabsf(a.at.x+149.3f)<4.f&&fabsf(a.at.y-472.f)<4.f)continue;   // stood under the limbs: plaza.csv has them in front
  bool bare=false;if(!strncmp(name,"wrap",4)||!strncmp(name,"strand",6)){                          // hung on the birches our placements take out of the plaza's view: strip()
   static const float out[][2]={{-113.46f,472.35f},{-135.1f,471.17f},{-123.75f,463.34f},{-103.21f,483.22f},{-103.3f,477.8f},{-103.35f,462.48f},{-102.69f,467.65f},{-144.35f,484.29f},{-145.01f,477.73f},{-144.82f,466.71f},{-144.99f,462.15f}};
   for(auto& q:out)bare|=fabsf(a.at.x-q[0])<.5f&&fabsf(a.at.y-q[1])<.5f;
  }
  a.id=model(name);if(a.id<0)continue;
  if(a.id==tree&&fabsf(a.at.x+149.3f)<4.f&&fabsf(a.at.y-472.f)<4.f)a.at.x=-148.6f;   // on the axis of statue and rink, clear of the facade
  if(strncmp(name,"terrace",7)==0){if(firstCourt<0)firstCourt=a.id;lastCourt=a.id;}
  if(bare)onBirches.push_back({bin(int(floorf(a.at.x/48)),int(floorf(a.at.y/48))),(unsigned)anchors.size()});
  a.cs=cosf(h*.017453293f)*a.s;a.sn=sinf(h*.017453293f)*a.s;bins[bin(int(floorf(a.at.x/48)),int(floorf(a.at.y/48)))].push_back((unsigned)anchors.size());anchors.push_back(a);
 }fclose(fp);};
 rows(fp,false);rows(open("plaza.csv"),true);Norway::load(nullptr);
 Snow::start();
}
static thread_local Mesh* elsewhere=nullptr;      // Beyond.h: the helper has lists of its own
static void quad(int i,P a,P b,P c,P d,DWORD tint){
 auto& t=elsewhere?*elsewhere:geom[i];t.push_back({a,tint,0,0});t.push_back({b,tint,1,0});t.push_back({c,tint,1,1});
 t.push_back({a,tint,0,0});t.push_back({c,tint,1,1});t.push_back({d,tint,0,1});
}
static void bill(int i,P p,float w,float h,DWORD c,float r=0){
 P x=(right*cosf(r)+up*sinf(r))*w,y=(up*cosf(r)-right*sinf(r))*h;
 quad(i,p-x-y,p+x-y,p+x+y,p-x+y,c);
 if(i==5){auto& g=elsewhere?*elsewhere:geom[5];const float u=.5f*(puffKind&1)+.004f,v=.5f*((puffKind>>1)&1)+.004f;for(size_t k=g.size()-6;k<g.size();k++){g[k].u=u+.492f*g[k].u;g[k].v=v+.492f*g[k].v;}}
}
static float wrap(float x,float length){return x-length*floorf(.5f+x/length);}
static void rayCap(Cap&,UINT,bool,P,P,P,P);
namespace Beyond{struct Under{int i;UINT id;P p,a,b,z;const Record* loss;float dd;bool own,dirty;float speed;P v;};static std::vector<Under> under;}      // the salt and tyre snow the helper has to lay out
static void effects(IDirect3DDevice9* d,bool rx){
 for(int i=0;i<n;i++){
  auto& r=f.list[i];P p=r.a;
  if((r.k!=8&&r.k!=3)||(r.k==8?!part(4):!part(32)))continue;      // everything that flies: Spray.h
  P delta=p-f.cam;float forward=delta.dot(f.dir);
  if(r.k!=8&&forward<-.8f)continue;
  if(r.k!=8&&fabsf(delta.dot(right))>std::max(0.f,forward)*1.54f+(r.k==8?4.4f:2.2f))continue;
  if(r.k==3){bill(4,p,.064f,.064f,col(1,1,1));continue;}
  if(r.k==8){
   UINT id=(UINT)r.w+((UINT)r.h<<16);
   P a=r.b,b={r.alpha,r.meta,r.last},z=LivePose::upFor(i,a,b);
   const Record *loss=i+1<n&&f.list[i+1].k==13?&f.list[i+1]:nullptr;
   Wheels::select(i);
   if(!rx&&i+2<n&&f.list[i+2].k==22){auto s=shoes.find(id);if(s!=shoes.end()){if(rims.size()>400)rims.clear();rims[int(f.list[i+2].w)]=s->second.rim;}}
   if(loss&&i+2<n&&f.list[i+2].k==22&&Coat::file){
    const Record& move=f.list[i+2];const bool own=move.h>.5f;
    const float dirt=std::max(T_skinforce,sat((move.h-(own?1.f:0.f))*2.5f));      // skinforce: test word, at least so dirty and so snowed on
   grimed=dirt>=.04f&&Grime::knows(id);
    if(forward>-3.5f&&fabsf(delta.dot(right))<4.4f+1.54f*std::max(0.f,forward))
     if(!rx&&Storm::Later::on)Beyond::under.push_back({i,id,p,a,b,z,loss,delta.dot(delta),own,grimed,own?move.a.len():0.f,own?move.a:P{}});
     else{underCar=int(move.w);carTime(CPunder,[&]{underbody(id,p,a,b,z,*loss,rx,delta.dot(delta),own,own?move.a.len():0.f,own?move.a:P{});});}
    if(T_carcoat<.5f)continue;      // QA: keep the wheels, traffic, ground and lighting identical
    const Record* glass=i+3<n&&f.list[i+3].k==24?&f.list[i+3]:nullptr;
    float screen=glass?glass->a.x:sat((loss->a.x-.93f)*14.f),left[7]={loss->a.x,loss->a.y,loss->a.z,screen,glass?glass->b.x:screen,glass?glass->b.y:0.f,glass?int(glass->b.z+.01f)/2/33.f:0.f};const bool wiping=glass&&(int(glass->b.z+.01f)&1);if(glass){if(glass->a.y>.5f)left[1]=-1;if(glass->a.z>.5f)left[2]=-1;if(int(glass->last)/2&2)left[4]=-1;if(int(glass->last)/2&1)left[3]=-1;}
    Coat::Past past;past.seed=UINT(move.w)*2654435761u>>12|1;if(i+4<n&&f.list[i+4].k==40){const Record& q=f.list[i+4];const UINT k=UINT(q.a.x+.5f);past={k&0xfffff,q.a.y,q.a.z-floorf(q.a.z),q.b.x,q.b.y,q.b.z,q.w,q.h,q.alpha,q.meta,q.last,(k>>20)/15.f,std::min(int(Coat::GONE),std::max(0,int(q.a.z)))};}
    if(grimed)carTime(CPsalt,[&]{Grime::add(d,int(move.w),id,dirt,glass?Grime::without(*glass):0,p,a,b,z,rx);});
    Grime::stand(int(move.w),id,sat((loss->h-(loss->h>.5f?1.f:0.f))*2.5f),p,a,b,z);
    const Wipers::Kind* blades=nullptr;if(glass&&loss->h>.5f)blades=Wipers::step(int(move.w),id,p,wiping,glass->b.y,left[5]);
    UINT shell=id^UINT(loss->alpha+.5f)*0x11000001u;if(shell!=id&&!Coat::has(shell))shell=id;      // a soft top, a load cover, a taxi sign: its own blanket
    if(Coat::has(shell)){carTime(CPcoat,[&]{Coat::add(d,int(move.w),shell,(own||loss->h>.5f)?0:1,left,std::min(2.4f,std::max(0.f,loss->w)),{loss->b.x,loss->b.y,0},p,a,b,z,rx,own,blades,past,
      glass?int((glass->a.z-floorf(glass->a.z))*128+.5f)&60:0);});if(blades)Wipers::draw(d,int(move.w),id,p,a,b,z,rx);
     if(glass&&glass->last>0&&(rx||loss->h>.5f||delta.dot(delta)<30*30)){const int gone=int(glass->last)/2&63;const float ice=glass->last-floorf(glass->last);carTime(CPice,[&]{Rime::add(d,int(move.w),id,ice,blades?ice:ice*(1-.85f*left[5]),gone,wiping||left[5]>.5f?glass->meta:0,p,a,b,z,rx,wiping||left[5]>.985f?blades:nullptr,left[5]);});}
     if(glass){      // the whole panes that were there a moment ago and are not now
      static std::unordered_map<int,int> broken;const int now=int((glass->a.y-floorf(glass->a.y))*128+.5f)&63;auto w=broken.find(int(move.w));if(w==broken.end()){if(broken.size()>300)broken.clear();broken[int(move.w)]=now;}else{const int fresh=now&~w->second;w->second=now;
       if(fresh&&delta.dot(delta)<40*40.f)for(int k=0;k<6;k++)if(fresh>>k&1)Blow::falls(id,k,std::max(glass->last-floorf(glass->last),.7f*sat(k==0?glass->a.x:k==1?glass->b.x:0.f)),p,a,b,z,move.a);}}
     if(delta.dot(delta)<45*45.f)Splat::onCar(d,int(move.w),UINT(id),glass?int(glass->last)/2&63:0,p,a,b,z,rx);
     if(glass&&delta.dot(delta)<(rx?16*16.f:34*34.f))carTime(CPdriven,[&]{Stuck::add(d,int(move.w),id,std::max(T_skinforce,Stuck::amount(*glass)),Grime::without(*glass),p,a,b,z,rx,{cosf(past.wind)*(.35f+.9f*past.drift),sinf(past.wind)*(.35f+.9f*past.drift),0});});
     if(past.since>.0015f)for(int k=0;k<3;k++)if(left[k]>=0)left[k]=std::max(left[k],.85f);
     Blow::fallen(int(move.w),p,a,b,move.a);
     if(glass)carTime(CPblown,[&]{Blow::car(int(move.w),shell,p,a,b,z,left,loss->w*.13f+past.since,{loss->b.x,loss->b.y,0},move.a,move.b,glass->w,glass->h,int(glass->alpha));});continue;}
   }
   auto &carSkins=r.k==8&&parkedCars.count(id)?parkedCars:movingCars;
   auto it=carSkins.find(id);if(it==carSkins.end())continue;
   auto &cap=it->second;if(cap.pts.empty())continue;
   auto wi=weather.find(id);
   bool erosion=loss&&wi!=weather.end()&&wi->second.pts.size()==cap.pts.size()&&
     (loss->a.x<.999f||loss->a.y<.999f||loss->a.z<.999f);
   if(rx&&!erosion){rayCap(cap,id,&carSkins==&parkedCars,p,a,b,z);continue;}
   if(geom[2].size()>121000&&(p-f.cam).len()>11)continue;
   auto &out=geom[2];
   P sun={-.34f,.46f,.82f};P local={sun.dot(a),sun.dot(b),sun.dot(z)};
   for(size_t j=0;j<cap.pts.size();j+=3){
    P tri[3];bool any=false;
    for(int k=0;k<3;k++){
     P v=cap.pts[j+k];
     if(erosion){
      auto m=wi->second.pts[j+k];
      float left=m.z==0?loss->a.x:m.z==1?loss->a.y:loss->a.z;
      // Thin windward patches first. The trailing edge holds sheltered snow.
      float bias=loss->b.x*v.x+.57f*loss->b.y*v.y;
      float removed=sat((1-left)*(1-.16f*bias)/std::max(.115f,m.y));
      if(left<=.002f)removed=1;
        // Thin snow still occupies space on the panel. Reserve the final
        // fraction of the loss curve for the exposed paint rather than
        // burying the whole bonnet as soon as it starts to thin.
        removed=removed*(.53f+.47f*removed);
        v.z-=m.x*removed;
      any|=m.x*(1-removed)>.0055f;
     }
     tri[k]=v;
    }
    if(erosion&&!any)continue;
    for(int k=0;k<3;k++){
    P v=tri[k],normal=cap.norm[j+k];
    float lum=(.56f+.24f*normal.z+.18f*normal.dot(local))*(1-.49f*f.night);
    DWORD color=col(lum*.957f,lum*.98f,lum,r.k==8?.99f:.95f);
    if(rx)color=col(.95f,.975f,.991f);
    out.push_back({p+a*v.x+b*v.y+z*v.z,color,.5f+v.x*.32f,.5f+v.y*.128f});
    }
   }
   continue;
  }
  // Ground contacts are owned exclusively by Snow::build().
 }
}
static bool ensureMaterial(int k){
 if(!tex[k])return false;
 if(!material[k]&&(k==2||k==7)){
  // Snow: file textures. The game-texture extension would drop roughness and normals. Albedo is linear .78 when fresh.
  static wchar_t file[3][MAX_PATH*2];const wchar_t* leaf[]={L"VIWinter\\ground_a.dds",L"VIWinter\\ground_n.dds",L"VIWinter\\ground_r.dds"};
  for(int i=0;i<3;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],leaf[i]);}
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;
  op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.72f;static wchar_t tall[MAX_PATH*2];SnowStuff::apply(op,SnowStuff::file(tall,L"VIWinter\\ground_h.dds"),.010f);
  op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x49563657534e0000ull+k;
  mi.albedoTexture=file[0];mi.normalTexture=file[1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
  if(g_rx->CreateMaterial(&mi,&material[k])!=REMIXAPI_ERROR_CODE_SUCCESS)return false;
 }
 if(!material[k]){
  remixapi_MaterialInfoGameTexturesEXT gt={};gt.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_GAME_TEXTURES_EXT;gt.colorTexture=tex[k];gt.colorIsEmissive=(k==1||k==6||k==4||k==10);
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.pNext=&gt;
  op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=k==3?.44f:.76f;
  op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x49563657534d0000ull+k;
  mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";
  mi.emissiveIntensity=k==1?6.3f:k==6?1.78f:k==4||k==10?.64f:0.f;mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=k==2||k==3||k==7?0:1;
  if(g_rx->CreateMaterial(&mi,&material[k])!=REMIXAPI_ERROR_CODE_SUCCESS)return false;
 }
 return material[k]!=nullptr;
}
static remixapi_MeshHandle upload(int k,const Mesh& b,uint64_t id,bool court=false,bool shelf=false){
 if(!tex[k]||b.empty())return nullptr;
 if(!ensureMaterial(k))return nullptr;
 static std::vector<remixapi_HardcodedVertex> vv;static std::vector<uint32_t> idx;
 vv.resize(b.size());idx.resize(b.size());
 // Smooth the static plough banks once on upload. Shared vertices use
 // area-weighted normals. Keep the tiny loose chunks as distinct clumps.
 auto key=[](P v)->uint64_t{
  auto fixed=[](float x){return uint64_t(int(roundf(x*4096))&0x1fffff);};
  return fixed(v.x)|(fixed(v.y)<<21)|(fixed(v.z)<<42);
 };
 std::unordered_map<uint64_t,P> smooth;
 if(k==7||shelf){
  smooth.reserve(560);
  for(size_t i=0;i<b.size();i+=3){
   P n=(b[i+1].p-b[i].p).cross(b[i+2].p-b[i].p);
   if(shelf&&n.z<=.5f*n.len())continue;
   if(n.z<0)n=n*(-1.f);
   for(size_t j=i;j<i+3;j++){auto &v=smooth[key(b[j].p)];v=v+n;}
  }
  for(auto &v:smooth)v.second=(v.second.unit()+P{0,0,.12f}).unit();
 }
 const float baseX=court||shelf?0:256*floorf(f.cam.x/256),baseY=court||shelf?0:256*floorf(f.cam.y/256);
 for(size_t i=0;i<b.size();i+=3){
  P normal=(b[i+1].p-b[i].p).cross(b[i+2].p-b[i].p).unit();
  for(int j=0;j<3;j++){
   size_t h=i+j;idx[h]=(UINT)h;auto& v=vv[h];auto s=b[h];
   if(shelf&&normal.z>.5f){
    auto it=smooth.find(key(s.p));
    if(it!=smooth.end())memcpy(v.normal,&it->second,12);
    else memcpy(v.normal,&normal,12);
   }else if(k==7){
    normal=smooth[key(s.p)];
    // Do not rely on wrapping of the Remix game texture extension.
    if(court){
     // Project each triangle into one texture repeat. Avoid boundary smearing in the bridge.
     const P base=b[i].p;
     s.u=.5f+.183f*(s.p.x-base.x);s.v=.5f+.183f*(s.p.y-base.y);
    }else{s.u=.5f+.135f*s.p.x;s.v=.5f+.31f*s.p.y;}
   }
   memcpy(v.position,&s.p,12);if(!shelf||normal.z<=.5f)memcpy(v.normal,&normal,12);if(k==2||k==7){s.u=s.p.x-baseX;s.v=s.p.y-baseY+.62f*s.p.z;}
   v.texcoord[0]=s.u;v.texcoord[1]=s.v;v.color=s.c;
  }
 }
 remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=vv.data();tri.indices_values=idx.data();tri.vertices_count=tri.indices_count=(UINT)b.size();tri.material=material[k];
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=id;me.surfaces_count=1;me.surfaces_values=&tri;
 remixapi_MeshHandle h=nullptr;
 return g_rx->CreateMesh(&me,&h)==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
// One indexed surface for the ray tracer. Accumulate area-weighted normals
// per unique grid point without rebuilding the index buffer as triangle soup.
static UINT panelStart,firstIndex;
static remixapi_MeshHandle uploadField(uint64_t id,bool panels){
 using namespace Snow;
 UINT lo=panels?panelStart:0,hi=panels?UINT(verts.size()):panelStart;
 UINT from=panels?firstIndex:0,to=panels?UINT(faces.size()):firstIndex;
 int mat=panels?8:7;
 if(to==from||hi<=lo||!ensureMaterial(mat))return nullptr;
 static std::vector<remixapi_HardcodedVertex> vv;
 static std::vector<P> normals;
 vv.resize(hi-lo);normals.assign(hi-lo,P{});
 for(UINT t=from;t<to;t+=3){
  auto a=faces[t],b=faces[t+1],c=faces[t+2];
  P cross=(verts[b].p-verts[a].p).cross(verts[c].p-verts[a].p);
  a-=lo;b-=lo;c-=lo;
  // The cut is between complete batches. Only Remix uses this rebased tail.
  if(panels){faces[t]=a;faces[t+1]=b;faces[t+2]=c;}
  normals[a]=normals[a]+cross;normals[b]=normals[b]+cross;normals[c]=normals[c]+cross;
 }
 for(size_t t=0;t<vv.size();t++){
  const Vtx& v=verts[lo+t];auto &q=vv[t];P normal=(normals[t]+P{0,0,.0006f}).unit();
  // A buried skirt must not create a dark vertical line next to a flat road.
  // The shoulder fades into the lit street. Leave the deep core opaque.
  if(panels){
   if(normal.z<0)normal=normal*(-1.f);
   normal=(normal+P{0,0,.37f+1.4f*sat((.62f-v.u)*2.f)}).unit();
  }
  memcpy(q.position,&v.p,12);memcpy(q.normal,&normal,12);
   q.texcoord[0]=v.u;q.texcoord[1]=v.v;q.color=v.c;
  if(!panels){
   static float bx,by;if(!t){bx=256*floorf(f.cam.x/256);by=256*floorf(f.cam.y/256);}
   q.texcoord[0]=v.p.x-bx;q.texcoord[1]=v.p.y-by;
   const float g=T_ground;q.color=(v.c&0xff000000)|(DWORD(((v.c>>16)&255)*g)<<16)|(DWORD(((v.c>>8)&255)*g)<<8)|DWORD((v.c&255)*g);
  }
 }
 remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=vv.data();tri.indices_values=faces.data()+from;
 tri.vertices_count=(UINT)vv.size();tri.indices_count=to-from;tri.material=material[mat];
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=id;me.surfaces_count=1;me.surfaces_values=&tri;
 remixapi_MeshHandle h=nullptr;
 return g_rx->CreateMesh(&me,&h)==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
#include "Keep.h"
static bool g_softMesh=false;                          // kind 7 with a real veil instead of a cut edge
static void place(remixapi_MeshHandle h,int k,const Item& a,const P* basis=nullptr,unsigned category=0,bool twoSides=true){
 if(!h)return;
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;
 const bool whole=k==7&&g_solidMesh,solid=k==7&&!whole&&T_solid>.5f&&!g_softMesh;   // whole = no thin edge anywhere: rays need no alpha test
 bl.alphaTestEnabled=k<2||k==8||solid;bl.alphaTestCompareOp=bl.alphaTestEnabled?4:7;bl.alphaTestReferenceValue=solid?127:65;
 bl.alphaBlendEnabled=(k>=3&&k<=7&&!solid&&!whole)||k==9||k==10;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;bl.dstAlphaBlendFactor=0;
 remixapi_InstanceInfoD3DOverridesEXT ov={};
 if(k==1||k==6||k==10||(k==5&&T_mist<.5f)){ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;ov.modifierFlags=1;ov.emissiveScale=k==1?(Keep::now?ceilf(f.night*32)/32:f.night):k==5?.48f:k==10?T_glow*(1-.72f*f.night):1.12f*f.night;bl.pNext=&ov;
  if(k==5&&T_mist<.5f){bl.srcColorBlendFactor=1;bl.dstColorBlendFactor=1;bl.dstAlphaBlendFactor=1;}}
 bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 if(k==7||k==2||k==8)NightTint::on(bl);
 if(solid)bl.textureAlphaOperation=4;                 // cover x mask x 2 against one half: a ragged, opaque edge
 if(k==9)category|=REMIXAPI_INSTANCE_CATEGORY_BIT_DECAL_DYNAMIC;
 if((k==5&&T_mist>.5f)||k==10||(k==4&&T_unord>.5f))category|=REMIXAPI_INSTANCE_CATEGORY_BIT_PARTICLE;
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=h;ob.doubleSided=twoSides;ob.categoryFlags=category;
 auto& t=ob.transform.matrix;t[0][0]=t[1][1]=a.cs;t[0][1]=-a.sn;t[1][0]=a.sn;t[2][2]=a.s;t[0][3]=a.at.x;t[1][3]=a.at.y;t[2][3]=a.at.z;
 if(basis)for(int i=0;i<3;i++){
  t[0][i]=basis[i].x;t[1][i]=basis[i].y;t[2][i]=basis[i].z;
 }
 if(Keep::put(ob,bl,ov.sType?&ov:nullptr))return;
 g_rx->DrawInstance(&ob);
}

static void rayCap(Cap& cap,UINT model,bool parked,P p,P a,P b,P z){
 // A model is immutable in local space. Share one Remix mesh across instances.
 if(!cap.rh){
  if(!ensureMaterial(2))return;
  static std::vector<remixapi_HardcodedVertex> verts;
  static std::vector<UINT> indices;
  UINT n=UINT(cap.pts.size());verts.resize(n);indices.resize(n);
  for(UINT i=0;i<n;i++){
   auto& v=verts[i];P q=cap.pts[i];indices[i]=i;
   memcpy(v.position,&q,12);memcpy(v.normal,&cap.norm[i],12);
   v.texcoord[0]=q.x;v.texcoord[1]=q.y+.62f*q.z;
   v.color=col(.892f,.899f,.905f);
  }
  remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=verts.data();tri.indices_values=indices.data();
  tri.vertices_count=tri.indices_count=n;tri.material=material[2];
  remixapi_MeshInfo info={};info.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;info.hash=0x4956364300000000ull+(uint64_t(parked)<<32)+model;
  info.surfaces_count=1;info.surfaces_values=&tri;
  if(g_rx->CreateMesh(&info,&cap.rh)!=REMIXAPI_ERROR_CODE_SUCCESS)return;
 }
 P basis[]={a,b,z};place(cap.rh,2,Item{p,1,0,1,0},basis);
}
static IDirect3DTexture9 *lighting=nullptr,*between=nullptr;
static bool ambient(IDirect3DDevice9* d){
 static DWORD last=0;
 static P oldCam={},oldDir={};
 static bool valid=false;
 DWORD now=GetTickCount();
 // A soft lighting guide need not resolve every frame. Refresh early for camera cuts.
 if(PassLog::probe<.5f&&lighting&&now-last<24&&oldDir.dot(f.dir)>.99998f&&(oldCam-f.cam).len()<.060f)return valid;
 last=now;oldCam=f.cam;oldDir=f.dir;valid=false;
 // A small filtered GPU copy of the scene before seasonal objects are drawn.
 // No CPU pixel transfers. If the driver rejects a resolve, use the weather profile.
 IDirect3DSurface9* src=nullptr,*dst=nullptr;
 if(FAILED(d->GetRenderTarget(0,&src))||!src)return false;
 D3DSURFACE_DESC desc={};src->GetDesc(&desc);
 if(!lighting)Raw::of(d)->CreateTexture(128,72,1,D3DUSAGE_RENDERTARGET,desc.Format,D3DPOOL_DEFAULT,&lighting,nullptr);
 HRESULT hr=E_FAIL;
 if(!between)Raw::of(d)->CreateTexture(480,270,1,D3DUSAGE_RENDERTARGET,desc.Format,D3DPOOL_DEFAULT,&between,nullptr);
 if(lighting&&SUCCEEDED(lighting->GetSurfaceLevel(0,&dst))){
  // in two steps: in one, 4 of 225 pixels were read, and a neon tube came and went as the view turned
  IDirect3DSurface9* half=nullptr;if(between&&SUCCEEDED(between->GetSurfaceLevel(0,&half))&&SUCCEEDED(d->StretchRect(src,nullptr,half,nullptr,D3DTEXF_LINEAR)))hr=d->StretchRect(half,nullptr,dst,nullptr,D3DTEXF_LINEAR);
  if(FAILED(hr))hr=d->StretchRect(src,nullptr,dst,nullptr,D3DTEXF_LINEAR);
  if(half)half->Release();dst->Release();
 }
 src->Release();
 static int prev=-1;if(prev!=int(SUCCEEDED(hr))){prev=int(SUCCEEDED(hr));Log("winter light probe %d hr %x",prev,hr);}
 valid=SUCCEEDED(hr);return valid;
}
static IDirect3DVertexShader9 *vs=nullptr;
static IDirect3DPixelShader9 *ps[8]={};
static bool program(IDirect3DDevice9* dev){
 if(ps[7]&&vs)return true;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");if(!lib)return false;
 auto cc=Brew::with(lib);if(!cc)return false;
 const char* vertex=R"(
 row_major float4x4 VP:register(c0);
 struct Out {float4 p:POSITION;float4 c:COLOR0;float2 uv:TEXCOORD0;float3 world:TEXCOORD1;};
 Out main(float4 p:POSITION,float4 c:COLOR0,float2 uv:TEXCOORD0){
  Out o;o.p=mul(float4(p.xyz,1),VP);o.c=c;o.uv=uv;o.world=p.xyz;return o;
 })";
 const char* pixel=R"(
 sampler2D surface:register(s0);
 sampler2D city:register(s1);
 float4 eye:register(c0);
 float4 style:register(c1);
 sampler2D behind:register(s5);row_major float4x4 VP:register(c8);float4 known:register(c12);float4 lampGain:register(c5);   // strength, height of the street, -, -
 // 1 when the game drew something just below this bit of snow, 0 when it would hang in the air.
 float carried(float3 w,float drop){
  float4 q=mul(float4(w-float3(0,0,drop),1),VP);float2 at=q.xy/q.w*float2(.5,-.5)+.5;
  float z=tex2Dlod(behind,float4(at,0,0)).r;
  if(any(abs(at-.5)>.5))return 1;
  return saturate((1.1+.012*q.w-(z-q.w))*2.5);
 }
 // What lies here now, for the rays of the 64-bit renderer (COLOR1 to 3: own colour, direction, shine; kept only where it asks for them). Without it they took the snow for the asphalt below it.
 struct So{float4 a:COLOR0,b:COLOR1,c:COLOR2,d:COLOR3;};
 static float3 gbN=float3(0,0,1);static float gbA=.95,gbK=1,gbW=0;
 So snowSo(float4 o){So q;float k=o.a*gbK;q.a=o;q.b=float4(float3(.935,.945,.957)*clamp(gbA,.25,1)*(1-.55*gbW),k);q.c=float4(gbN*.5+.5,k);q.d=float4(.02+.6*gbW,.10+.6*gbW,.502,k);return q;}
 float4 snowShade(float4 tint,float2 uv,float3 world,float2 pixel){
  bool carLayer=style.x==7&&uv.x>1499;
  if(carLayer)uv.x-=1500;
  float4 s=tex2D(surface,uv);
  float4 c=s*tint;
  float3 v=world-eye.xyz;
  float d=length(v);
  if(style.x==6){
   float2 p=uv*2-1;float q=dot(p,p);
   // Only alter the angular light profile inside the plaza canopy.
   float2 treeDelta=world.xy-float2(-148.6,472.0);
   float landmark=step(dot(treeDelta,treeDelta),49.0);
   float hot=exp2((-62+20*landmark)*q);
   float glow=.69*exp2(-13*q)+.135*exp2(-3.9*q);
   float3 light=pow(saturate(tint.rgb),1.65)*(glow+hot*1.14)+hot*(.16+.16*landmark);
   return float4(light,tint.a*saturate(2-2*q)*exp2(-.010*d));
  }
  float3 norm=0;float relief=0;gbK=0;
  if(style.x==2||style.x==7){
   // The legacy non-indexed overlay can include a vertical lip. Its
   // z derivative changes sign around zero at world-coordinate precision.
   float3 face=cross(ddx(world),ddy(world));
   norm=face*rsqrt(max(dot(face,face),1.e-20));
   norm*=(abs(norm.z)<.16?dot(norm,-v):norm.z)<0?-1:1;
   gbN=norm;gbK=1;
   // Lock sparkle to its support and fade high frequencies beyond pixel resolution.
   float2 grainUV=carLayer?uv*float2(390,840):world.xy*143;
   float frequency=max(length(ddx(grainUV)),length(ddy(grainUV)));
   // Four neighbouring object-space grains with a smooth transition.
   // Fade out before a grain becomes smaller than 1.5 screen pixels.
   float2 cell=floor(grainUV),bary=smoothstep(0,1,frac(grainUV));
   float4 grains=frac(52.982*frac(dot(cell,float2(.0671,.00584))+float4(0,.0671,.00584,.07294)));
   float grain=lerp(lerp(grains.x,grains.y,bary.x),lerp(grains.z,grains.w,bary.x),bary.y);
   float glint=smoothstep(.982,1,grain)*pow(saturate(dot(normalize(v),float3(.35,.75,-.55))+.24),12);
   float blue=saturate(1-dot(norm,normalize(float3(.35,.54,.78))));
   if(style.x==7)blue=carLayer?.14:.085+.4*blue;
   bool parked=style.x==2&&tint.a>.975;
   if(style.x==2)blue=.17;
   float3 hue=lerp(float3(.91,.95,1),float3(.66,.81,.98),blue*.6);
   float m=tex2D(surface,uv*2.17+float2(.63,.49)).g;
   float r=tex2D(surface,uv*.31).g;
   relief=clamp((m-.84)*.84+(r-.84)*.71,-.21,.13);
   if(style.x==2){
    hue=lerp(float3(.98,.99,1),float3(.83,.89,.96),blue);
    relief*=.29;c.rgb=tint.rgb*(.61*s.rgb+.39*float3(.87,.89,.91));
   }
   if(style.x==7){
    // Preserve the broad low-frequency light on the road. Filter out repetitive black pits.
    c.rgb=tint.rgb*(.58*s.rgb+.42*max(s.rgb,.86));
    relief*=.55;
   }
   c.rgb=c.rgb*hue*(1-.14*blue+relief)+glint*.095*(1-smoothstep(.32,.665,frequency))*(1-eye.w);
   if(style.x==7){
    float shade=saturate(dot(norm,normalize(float3(-.48,.24,.81))));
    float packed=saturate(1-tint.b/(1-.49*eye.w));
    c.rgb*=float3(.998,.992,.957)*(carLayer?1:(.88+.16*shade));
    c.rgb+=float3(.025,.042,.056)*(1-shade)*(1-packed);
    c.rgb+=float3(.051,.034,.019)*eye.w;
    c.rgb=lerp(c.rgb,float3(.4,.46,.5)*(1-.5*eye.w),smoothstep(16,110,d)*.77);}
   // alpha .99 on stationary cars, .95 on moving caps. Ground is limited to .9.
   c.a=style.x==7?tint.a:(tint.a>.975?.998:(tint.a>.92?.89:c.a*style.y));
  }
  if(style.x==7){
    // Use the supporting texture to break up the wet edge in panel-local UVs.
    if(carLayer)c.a=saturate(c.a+clamp(s.g-.81,-.14,.13)*c.a*(1.-c.a)*1.97);
    c.a*=smoothstep(0,max(.022,1.5*fwidth(c.a)),c.a);
    clip(c.a-.001);
  }
  if(style.x<=2||style.x==7){
   float night=eye.w;
   float3 haze=lerp(float3(.53,.59,.65),float3(.172,.206,.232),night);
   float3 scene=haze;
   bool fixedSnow=style.x==2 && tint.a>.958 && tint.a<.973;
   if(style.y>.5){
    float2 at=(pixel+.5)*style.zw;
    float2 a=float2(.011,.019);
    float3 t0=tex2D(city,at+a).rgb,t1=tex2D(city,at-a).rgb;
    float3 t2=tex2D(city,at+float2(a.x,-a.y)).rgb,t3=tex2D(city,at+float2(-a.x,a.y)).rgb;
    scene=(t0+t1+t2+t3)*.25;
    if(fixedSnow){
     // Five-tap median. Clamp the centre between the two middle
     // values so a strip sampled by both upper taps cannot win.
     float3 ab=min(t0,t1),cd=min(t2,t3),ef=max(t0,t1),gh=max(t2,t3);
     float3 x=max(ab,cd),y=min(ef,gh);
     float3 mid=tex2D(city,at).rgb;
     float3 robust=clamp(mid,min(x,y),max(x,y));
     scene=robust+.14*clamp(scene-robust,-.055,.055);
    }
   }
   float luma=dot(scene,float3(.27,.57,.16));
   float3 chroma=scene-luma;
   float3 bounce=clamp(chroma,-.12,.2);
   float trans=exp2(-max(0,d-2.5)*(.018+.014*night));
   float3 fog=haze*.73+clamp(scene,.04,.7)*.27;
   if(style.x==0){
    // The unlit atlas holds display colours. Keep bulbs on the emissive pass.
    // Recover the visible plane from projected world coordinates. This also
    // handles the two-sided sprigs and avoids extra per-instance normals.
    float3 plane=cross(ddx(world),ddy(world));
    plane*=rsqrt(max(dot(plane,plane),1.e-15));
    plane*=sign(dot(plane,-v));
    float sky=saturate(.5+.5*plane.z);
    float side=dot(plane,float3(-.52,.36,.76));
    float lit=lerp(.66+.30*sky+.15*side,.76+.23*sky+.11*side,night);
    float exposed=saturate(luma*1.7);
    float neutral=dot(c.rgb,float3(.27,.57,.16));
    c.rgb=lerp(neutral.xxx,c.rgb,.65+.14*night);
    c.rgb*=lit*lerp(.72+.48*exposed,.96+.57*exposed,night);
    c.rgb*=lerp(float3(.87,.94,1.03),float3(.77,.84,.93),night);
    c.rgb+=(.033+.04*exposed)*float3(.88,.96,1.0)+bounce*(.23+.21*night);
    c.rgb=lerp(fog,c.rgb,trans);
   }else if(style.x==1){
    c.rgb=lerp(fog,saturate(c.rgb*(.83+.25*night)+scene*.09),sqrt(trans));
   }else{
    float response=fixedSnow?.105:(style.x==2?.24:.43);
    // Snow on buildings and props: the lamps themselves instead of a guess from the picture. They stand low, so their light fades up the wall.
    float4 lamp=0;if(style.x==2){lamp=snowLamp(world,norm,lampGain.x*exp2(-max(0,world.z-lampGain.y-5)*.16),night);
     // The corners carry .44 for the night, twice what the street has: a ledge without a lamp must not glow over the road below it.
     c.rgb*=lerp(1,snowNight(.5+.5*norm.z,saturate(dot(norm,float3(-.34,.46,.82))))*(1/.44),night);}
    if(style.x==2)c.rgb=lerp(snowTop(c.rgb*sunlit(world,norm).rgb*(1+sunShade.w)*snowTurn(norm)),c.rgb*sunlit(world,norm).rgb,night);
    c.rgb*=1+response*(1-lamp.w)*clamp(luma-(.4-.24*night),-.23,.65);
    c.rgb+=bounce*(.16+.34*night)*(1-lamp.w)+lamp.rgb*lamp.w*.86;
    c.rgb=lerp(fog,c.rgb,lerp(1,trans,style.x==7?.31:.53));
    if(fixedSnow&&style.y>.5){
     // Snow on the city's fixed upper faces. Match the native, already
     // winterised material across the edges of exposed triangles. Keep
     // sky light on dark supports without bright, hard-edged patches.
     float3 support=scene;
     float brightness=dot(support,float3(.27,.57,.16));
     float blend=smoothstep(.11,.44,brightness+.11*night);
     float slope=dot(norm,float3(-.38,.33,.81))-.81;
     float3 layer=support*(1.04+.12*slope+clamp(relief,-.041,.041));
     float3 filtered=clamp(layer-c.rgb,-.082,.034);
     c.rgb+=filtered*(.12+.12*blend)*(1-lamp.w);
     c.a=.96;
    }
    if(style.x==7&&!carLayer&&style.y>.5){
     // Preserve local light colour through the slope. Suppress contamination by
     // headlights, tyres and doorways using a bounded central sample.
     float3 mid=tex2D(city,(pixel+.5)*style.zw).rgb;
     float3 road=scene+clamp(mid-scene,-.085,.085)*.36;
     float y=dot(road,float3(.27,.57,.16));
     // Monotonic shadow response. A black support must not become
     // brighter than an adjacent midtone at the base of a prop.
     float valid=smoothstep(.015,.24,y+.065*night);
     float3 anchor=road+(.06+.045*night)*(1-valid);
     float raised=smoothstep(.30,.82,tint.a);
     float3 shadeFloor=c.rgb*(.86-.20*night);
     anchor=lerp(anchor,max(anchor,shadeFloor),raised);
     float3 nLight=normalize(float3(-.48,.24,.81));
     float slope=dot(norm,nLight)-nLight.z;
     float packed=saturate(1-tint.b/(.959*(1-.465*night)));
     float grainRelief=clamp(.22*(s.g-.855)+.44*relief,-.067,.053);
     float contrast=1.032+grainRelief+.195*slope-.51*packed;
     float3 lit=anchor*contrast+.012*(1-packed);
     c.rgb=lerp(c.rgb,lit,.74);
     c.a*=smoothstep(.0,.43,tint.a);
    }
   }
  }
  if(style.x==4){c.a*=.93;}
  if(style.x==3){c.rgb=lerp(c.rgb,float3(.42,.47,.51)*(1-.42*eye.w),smoothstep(7,25,d)*.65);}
  if(style.x==2&&known.x>.5&&tint.a<.965){      // live caps only. Building cells draw with the bed.
   float held=max(carried(world,.10),max(carried(world,.28),carried(world,.55)));
   c.a*=smoothstep(0,max(.12,1.5*fwidth(held)),held);
   clip(c.a-.001);
  }
  return c;
 }
 So main(float4 tint:COLOR0,float2 uv:TEXCOORD0,float3 world:TEXCOORD1,float2 pixel:VPOS){return snowSo(snowShade(tint,uv,world,pixel));
 })";
 // Specialize uniform branches once. No deferred texture reads in the particle passes.
 for(int i=0;i<=8;i++){
  std::string text=i?std::string(Lamps::read)+Sun::read+pixel:std::string(vertex);
  if(i)for(size_t j=text.find("style.x");j!=std::string::npos;j=text.find("style.x",j+1))
   text.replace(j,7,std::to_string(i-1)+".0");
  ID3DBlob *code=nullptr,*err=nullptr;const char* src=text.c_str();
  HRESULT hr=cc(src,strlen(src),"winter",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&code,&err);
  if(FAILED(hr)){Log("winter shader: %s",err?(const char*)err->GetBufferPointer():"compile error");if(err)err->Release();return false;}
  if(err)err->Release();
  auto bytes=(const DWORD*)code->GetBufferPointer();hr=i==3||i==8?Brew::snow(dev,bytes,code->GetBufferSize(),&ps[i-1]):i?dev->CreatePixelShader(bytes,&ps[i-1]):dev->CreateVertexShader(bytes,&vs);code->Release();
  if(FAILED(hr))return false;
 }
 FreeLibrary(lib);return true;
}
// A few shared pools of warm reflected light, independent of bulb count.
static void frontageLight(unsigned anchor,const Item& a,bool rx){
 if(f.night<.32f)return;
 P p=a.at+P{.43f*a.sn,-.43f*a.cs,-.48f*a.s};
 if(!rx){
  // Soft spill on the garland plane, with the normal scene depth test.
  P dx={a.cs, a.sn,0},dz={0,0,.89f*a.s};
  for(int k=-1;k<=1;k++){
   P q=p+dx*float(k);
   quad(6,q-dx-dz,q+dx-dz,q+dx+dz,q-dx+dz,col(.95f,.68f,.35f,.099f*f.night));
  }
  return;
 }
 if(!g_rx->CreateLight||!g_rx->DrawLightInstance||!g_rx->DestroyLight)return;
 struct Lamp {unsigned anchor;remixapi_LightHandle h;};
 static Lamp lamps[32]={};static unsigned next=0;
 for(const auto& entry:lamps)if(entry.h&&entry.anchor==anchor){if(g_rx->DrawLightInstance(entry.h)!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Lights);return;}
 Lamp& entry=lamps[next++%32];
 if(entry.h){g_rx->DestroyLight(entry.h);entry.h=nullptr;}
 remixapi_LightInfoSphereEXT source={};source.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO_SPHERE_EXT;
 source.position={p.x,p.y,p.z};source.radius=.34f;source.volumetricRadianceScale=.048f;
 remixapi_LightInfo lamp={};lamp.sType=REMIXAPI_STRUCT_TYPE_LIGHT_INFO;lamp.pNext=&source;
 lamp.hash=0x4956367A00000000ull+anchor;lamp.radiance={2.35f,1.05f,.38f};lamp.isDynamic=1;
 entry.anchor=anchor;
 if(g_rx->CreateLight(&lamp,&entry.h)!=REMIXAPI_ERROR_CODE_SUCCESS||!entry.h){entry.h=nullptr;PassLog::fail(PassLog::Lights);return;}
 if(g_rx->DrawLightInstance(entry.h)!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Lights);
}
static void bulbs(const Item& a,int id,bool rx,float mixWeight=1.f,std::vector<Vtx>* to=nullptr){
 auto& sockets=models[id].bulbs;
 if(sockets.empty()||f.night<.015f)return;
 P eye9=f.cam-a.at;
 float range=eye9.len();
 bool facade=models[id].facade,stem=models[id].stem;
 if(range>165||(facade&&range>37)||(stem&&range>34))return;
 float exposure=mixWeight*(.84f*f.night)*(rx?exp2f(-.007f*range):1.f);
 for(size_t i=0;i<sockets.size();i++){
  auto b=sockets[i];
  if(!facade&&(b.p.x*a.cs-b.p.y*a.sn)*eye9.x+(b.p.x*a.sn+b.p.y*a.cs)*eye9.y<-range*.3f)continue;
  if(facade&&i%(range>24?4:2))continue;
  if(range>28&&i%(range>50?4:2))continue;
  P p=a.at+P{a.cs*b.p.x-a.sn*b.p.y,a.sn*b.p.x+a.cs*b.p.y,a.s*b.p.z};
  float w=std::max(.00081f*range,b.radius*a.s);
  p=p+(f.cam-p).unit()*(stem?.004f:facade?.012f:.025f+1.7f*b.radius);
  float g=.78f+.22f*hash(i*7+19);
  float span=w*(rx?2.58f:4.5f)*(stem?.83f:facade?1.04f:1.f);
  const DWORD c=(b.c&0xffffff)|(DWORD(255*g*exposure)<<24);if(!to){bill(6,p,span,span,c);continue;}
  const P x=right*span,y=up*span;const Vtx q[4]={{p-x-y,c,0,0},{p+x-y,c,1,0},{p+x+y,c,1,1},{p-x+y,c,0,1}};to->insert(to->end(),{q[0],q[1],q[2],q[0],q[2],q[3]});
 }
 
}
// Windrows around surveyed lamp footings. The outer ring goes below the pavement.
#include "Sampler.h"
#include "SceneDepth.h"
#include "SceneFocus.h"
#include "Shine.h"
bool Coat::convertedDepth(){return SceneDepth::logs&&SceneDepth::plain&&SceneDepth::made==g_presents;}
namespace Storm{static float skyShut();}               // 0 = the sun is through, 1 = closed sky or a storm
#include "Chunks.h"
#include "Frozen.h"
#include "Floes.h"
#include "Shore.h"
#include "Yard.h"
#include "Exterior.h"
static void samplerStart(){Sampler::start();}
#include "LongFrames.h"
static void longFrame(double ms){LongFrames::next(ms,winterMs,g_presentMs,RxCount::frameMade,RxCount::frameMB*1024,int(T_mark));}
#include "Court.h"
#include "Jets.h"
#include "Crisp.h"
#include "Norway.h"
#include "RxEye.h"
#include "SyncAV.h"
#include "RxFast.h"
#include "Flakes.h"
#include "Bounce.h"
#include "FogProbe.h"
#include "Spray.h"
#include "WheelSmoke.h"
#include "AutumnLeaves.h"
#include "FxWatch.h"
#include "Turn.h"
namespace Hear{static void fell(P,float,float);}
#include "Shed.h"
#include "TreeCount.h"
#include "Stalks.h"
#include "Smooth.h"
#include "People.h"
#include "GameBuffers.h"
#include "HairPass.h"
#include "HairMove.h"
#include "HairTubes.h"
#include "NpcLit.h"
#include "NpcLive.h"
#include "HairLight.h"
#include "HeadShow.h"
#include "HairShow.h"
#include "NpcLitShow.h"
#include "NpcRx.h"
#include "NpcRtx.h"
#include "SnowSound.h"
#include "Laps.h"
#include "DrawTest.h"
#include "Beyond.h"
#include "Mail.h"
// D3DSBT_ALL does not save render targets, the depth attachment or our own
// draw-hook caches. In particular Clear in Lamps/Smooth clears *all* bound MRTs.
// Detach the game's other outputs before the first copy and restore even on failure.
struct GameState {
 IDirect3DDevice9* d; IDirect3DStateBlock9* block;
 IDirect3DSurface9 *colour=nullptr,*z=nullptr,*extra[3]={};
 // The fog, sun and lamp shaders share the game's low constant registers.
 // A driver state block restores device state without calling our hooks.
 float constants[256][4],pixel[55][4];bool havePixel=false;
 int ped=g_pedDraw; const bool loose=g_looseHair; bool plant=Crisp::plant;
 IDirect3DVertexShader9* person=People::now;
 bool protect=PassLog::guard>=.5f;
 explicit GameState(IDirect3DDevice9* dev):d(dev),block(stateBlock(dev)){
  if(!block)return;
  d->GetDepthStencilSurface(&z);
  if(!protect)return;
  memcpy(constants,g_vsc,sizeof constants);
  havePixel=SUCCEEDED(d->GetPixelShaderConstantF(0,pixel[0],55));
  if(FAILED(d->GetRenderTarget(0,&colour))||!colour){restore();return;}
  bool found=false;
  for(int i=0;i<3;i++)if(SUCCEEDED(d->GetRenderTarget(i+1,&extra[i]))&&extra[i]){
   if(FAILED(d->SetRenderTarget(i+1,nullptr))){restore();return;}
   found=true;
  }
  if(found)++PassLog::sum.aux;
 }
 void restore(){
  if(!block)return;
  bool ok=true;
  if(colour){
   IDirect3DSurface9* current=nullptr;d->GetRenderTarget(0,&current);
   if(current!=colour){++PassLog::sum.repaired;ok=SUCCEEDED(d->SetRenderTarget(0,colour));}
   if(current)current->Release();colour->Release();
  }
  if(FAILED(d->SetDepthStencilSurface(z)))ok=false;if(z)z->Release();
  for(int i=0;i<3;i++)if(extra[i]){
   if(FAILED(d->SetRenderTarget(i+1,extra[i])))ok=false;
   extra[i]->Release();
  }
  if(FAILED(block->Apply())||!ok)PassLog::fail(PassLog::State);
  if(protect){
   float read[55][4];
   if(havePixel&&SUCCEEDED(d->GetPixelShaderConstantF(0,read[0],55))&&memcmp(read,pixel,sizeof pixel)){
    ++PassLog::sum.repaired;
    if(FAILED(d->SetPixelShaderConstantF(0,pixel[0],55)))PassLog::fail(PassLog::State);
   }
   memcpy(g_vsc,constants,sizeof constants);
   g_pedDraw=ped;g_looseHair=loose;People::now=person;Crisp::plant=plant;
  }
  block=nullptr;
 }
 ~GameState(){restore();}
};
// RTX: all pieces on cars, with the place the game draws each car at in this very frame. Called at the first car it draws (LivePose.h).
static double lateCars=0,paintCars=0;      // cardclock: work for cars that is done outside our own steps
// QA runs with the test word cardclock=1: what everything on cars costs. Processor: our steps for cars on the game's threads, frame by frame; card (FusionFix): the pass that lays snow, ice and salt on them.
namespace CarClock{
struct Set{IDirect3DQuery9 *dis,*freq,*t[2];bool open,wait;};static Set set[4]={};static int at=0,n=0,frames=0;static double card=0,most=0,cpu=0,worst=0,one=0;static std::map<std::string,double> part;
static void drop(){for(auto& s:set){for(auto* q:{&s.dis,&s.freq,&s.t[0],&s.t[1]})if(*q){(*q)->Release();*q=nullptr;}s.open=s.wait=false;}}
static void tick(IDirect3DDevice9* d,int k){
 if(k==0){
  for(auto& s:set)if(s.wait){BOOL cut=TRUE;UINT64 f=0,t[2]={};if(s.dis->GetData(&cut,sizeof cut,0)!=S_OK||s.freq->GetData(&f,8,0)!=S_OK||s.t[0]->GetData(&t[0],8,0)!=S_OK||s.t[1]->GetData(&t[1],8,0)!=S_OK)continue;s.wait=false;if(cut||!f)continue;const double ms=double(t[1]-t[0])*1000/double(f);n++;card+=ms;most=std::max(most,ms);}
  Set& s=set[at];if(s.wait||s.open)return;
  if(!s.dis){auto q=[&](D3DQUERYTYPE t){IDirect3DQuery9* x=nullptr;Raw::of(d)->CreateQuery(t,&x);return x;};s.dis=q(D3DQUERYTYPE_TIMESTAMPDISJOINT);s.freq=q(D3DQUERYTYPE_TIMESTAMPFREQ);for(auto& x:s.t)x=q(D3DQUERYTYPE_TIMESTAMP);if(!s.dis||!s.freq||!s.t[0]||!s.t[1]){drop();return;}}
  s.dis->Issue(D3DISSUE_BEGIN);s.open=true;
 }
 Set& s=set[at];if(!s.open)return;s.t[k]->Issue(D3DISSUE_END);if(k==1){s.freq->Issue(D3DISSUE_END);s.dis->Issue(D3DISSUE_END);s.open=false;s.wait=true;at=(at+1)&3;}
}
static void take(){      // the laps of this frame that belong to cars
 if(T_clock<=0||lapQa<1)return;static const char* const ours[]={"car snow taken over","ice taken over","grime begun","cars","banks at cars","cars placed","cars drawn"};double sum=0;
 for(int i=0;i<laps;i++)for(auto* o:ours)if(!strcmp(o,lapName[i])){sum+=lapMs[i];part[o]+=lapMs[i];}
 part["placed at the first car draw"]+=lateCars;part["dirt in the paint, per draw"]+=paintCars;sum+=lateCars+paintCars;lateCars=paintCars=0;
 frames++;cpu+=sum;{static const char* const k[]={"(of cars) under the body","(of cars) blanket","(of cars) ice","(of cars) salt","(of cars) driven snow","(of cars) blown off"};for(int i=0;i<CPkinds;i++){part[k[i]]+=carPart[i];carPart[i]=0;}}worst=std::max(worst,sum);
}
static void report(){
 if(!frames)return;std::string l;char b[80];for(auto& x:part){sprintf(b,", %s %.3f",x.first.c_str(),x.second/frames);l+=b;}
 if(underMade+underKept)Log("tyre snow of standing cars: %d times worked out, %d times kept",underMade,underKept);underMade=underKept=0; Log("all car parts: processor %.3f ms a frame, at most %.2f (%d frames)%s; card %.3f ms, at most %.3f (%d frames)",cpu/frames,worst,frames,l.c_str(),n?card/n:0.,most,n);n=frames=0;card=most=cpu=worst=0;part.clear();
}
}
static void placeCars(){if(T_poseold<.5f){LivePose::rebind(Coat::queue);LivePose::rebind(Rime::queue);LivePose::rebind(Stuck::queue);LivePose::rebind(Grime::queue);}Coat::placeAll();Rime::placeAll();Stuck::placeAll();Grime::placeAll();}
static void lateClock(){const double t=nowMs();placeCars();lateCars+=nowMs()-t;}
static void WinterCars(){__try{if(T_clock>0)lateClock();else placeCars();}__except(EXCEPTION_EXECUTE_HANDLER){static int said=0;if(said++<3)Log("snow on cars: fault while it was handed to Remix");}}
static void ledges(IDirect3DDevice9* d){WINTER_PART("snow on ledges and things",Exterior::drawShelves(d));}
// QA runs: is the compiler's library still there, and whose object is the finished code of the shelf shader? Word unload=1 throws the library out on purpose and has the shader made again.
static void compilerTest(){
 static bool told=false;if(told&&T_unload<.5f)return;
 auto tell=[](const char* when){HMODULE m=nullptr;char f[MAX_PATH]="";const void* table=Brew::shelfCode?*(const void**)Brew::shelfCode:nullptr;if(table&&GetModuleHandleExA(6,(const char*)table,&m)&&m)GetModuleFileNameA(m,f,MAX_PATH);else m=nullptr;const char* s=strrchr(f,'\\');
  Log("test, %s: compiler library %s, code of the shelf shader is an object of %s",when,GetModuleHandleA("d3dcompiler_47.dll")?"in memory":"GONE",!table?"nobody (none made)":m?(s?s+1:f):"A LIBRARY THAT IS GONE");};
 if(!told){told=true;tell("first picture");}
 if(T_unload>.5f){T_unload=0;int n=0;while(n<64){HMODULE m=GetModuleHandleA("d3dcompiler_47.dll");if(!m)break;FreeLibrary(m);n++;}Log("test: compiler let go %d times",n);tell("after letting go");if(Exterior::coverage){Exterior::coverage->Release();Exterior::coverage=nullptr;}life++;}
}
static void draw(IDirect3DDevice9* d,bool rx){
 if(T_rinkdry>.5f)Court::tick();      // before anything of the winter asks for water: the pass of the HUD, its other caller, may never come (HUD hidden from the start, film cameras)
 Mend::start();
 lap(nullptr);Beyond::settle();lap("waited for the helper");
 Sync::load(rx);lap("packet of the script");
 if(f.detail<=0){PassLog::fail(PassLog::Packet);return;}
 if(!init(d)){PassLog::fail(PassLog::State);return;}strip();for(auto& b:geom)b.clear();
 static bool counting=false;if(!counting){counting=true;Budget::start();}
 lap("set-up");sunShadows();if(lapQa>0)compilerTest();
 right=P{f.dir.y,-f.dir.x,0}.unit();up=right.cross(f.dir);
 auto cpustart=std::chrono::steady_clock::now();
 {Storm::Lap lap1(Storm::SETS);Storm::helper.settle();Storm::begin();Sun::cloud=T_off>.5f?0.f:Storm::skyShut();Decor::overcast=sat(std::max((Storm::w.cloud-.14f)*4,f.fall*Storm::w.rate*12));Storm::roofs.update(Storm::w.wind);
  if(rx||T_roomfirst<=.5f||sampled!=g_presents)CamRoom::look(f.cam);
  if(CamRoom::in||Storm::roofs.stale){f.fall=0;if(!rx&&CamRoom::in)Storm::w.haze=Storm::w.bliz=Storm::w.gust=0;}      // no snow falls in a room
  Storm::cars();Storm::lights();if(rx){Storm::volume(true);Storm::ahead();}}const bool later=!rx&&T_beyond>.5f;Storm::Later::on=later;Beyond::under.clear();if(!later)Storm::spray();
 if(++Storm::frames>=300){Storm::Throw::report(Storm::frames);Storm::report();}
 auto begin=std::chrono::steady_clock::now();lap("storm");
 Snow::verts.clear();Snow::faces.clear();
 if(part(2)){WINTER_PART("snow on the ground",Chunks::update(d,rx);if(part(32)&&Storm::tyreSpray())Chunks::splash(rx));}else{Chunks::shown.clear();Chunks::leaving.clear();}
 static double cost=0,maxCost=0;static int frames=0;
 double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
 cost+=ms;maxCost=std::max(maxCost,ms);++frames;
 Yard::topple();if(part(16)&&Options::props>.5f)Knock::tick();NightTint::now=rx?NightTint::get():0xffffffff;
 panelStart=UINT(Snow::verts.size());firstIndex=UINT(Snow::faces.size());
 brine.clear();brineI.clear();
 if(brine.capacity()<60000)brine.reserve(60000);
 lap("ground");LivePose::apply(rx);g_skinOn=!rx&&Skin::wanted()&&part(4)&&T_carcoat>.5f;Skin::grit=Coat::drift;Skin::road=Grime::look;WINTER_PART("snow on cars",Coat::begin(d));lap("car snow taken over");WINTER_PART("ice on cars",Beside::begin(d));lap("ice taken over");WINTER_PART("frost and dirt on cars",Rime::begin();Stuck::begin();Grime::begin(d));lap("grime begun");
 if(!later){Blow::air.clear();Blow::band.clear();}bool flying=false;
 if(part(4)||part(32)){WINTER_PART("tyres and spray",effects(d,rx));if(later)Beyond::ask();lap("cars");WINTER_PART("frost and dirt on cars",Grime::banks(d,rx));lap("banks at cars");if(part(4)){WINTER_PART("snow from trees",Turn::load();Turn::first=rx;Shed::tick(d,T_shed>.5f,rx&&T_shed<1.5f);TreeCount::tick());lap("tree snow");WINTER_PART("dry grass",Stalks::tick(d,rx,T_grass>.5f));lap("grass");WINTER_PART("water and ice",Frozen::tick(d,rx));lap("water");WINTER_PART("smooth trees",Smooth::tick(rx,T_smooth>.5f&&T_crisp>.5f));WINTER_PART("powder",Blow::render(d,rx,later);flying=later;Blow::lieThere(d,rx);Splat::still(d,rx));lap("powder");}}
 if(!later)Storm::orderClouds(rx);
 Wipers::endFrame();
 Exterior::visible.clear();Exterior::currentPage=nullptr;
 if(part(8)&&Options::roofs>.5f)WINTER_PART("snow on ledges and things",Exterior::render(d,rx));
 if(later)Beyond::still(flying);
 lap("roofs");
 int objs=0;UINT tris=0;
 static std::vector<unsigned> visible;
 static int oldX=10000,oldY=10000;
 int bx=int(floorf(f.cam.x/48)),by=int(floorf(f.cam.y/48));
 if(bx!=oldX||by!=oldY){
  oldX=bx;oldY=by;visible.clear();
  for(int x=bx-2;x<=bx+2;x++)for(int y=by-2;y<=by+2;y++){
   auto found=bins.find(bin(x,y));if(found==bins.end())continue;
   for(auto index:found->second)if(index&&(models[anchors[index].id].data[2].empty()||(anchors[index].id>=firstCourt&&anchors[index].id<=lastCourt)))visible.push_back(index);
  }
  std::sort(visible.begin(),visible.end(),[&](unsigned a,unsigned b){
   P v=anchors[a].at-f.cam,w=anchors[b].at-f.cam;
   return v.dot(v)<w.dot(w);
  });
  if(!anchors.empty())visible.push_back(0);
 }
 Norway::active=false;Norway::tend(d,rx);Norway::open_(Court::ours());Snow::Land::rink=Norway::ice&&f.decor>0&&part(16);
 static std::vector<unsigned> down;static unsigned pass=0;if(down.size()!=anchors.size())down.assign(anchors.size(),0);
 if(++pass==0){std::fill(down.begin(),down.end(),0u);++pass;}
 for(int j=0;j<n;j++)if(f.list[j].k==23){
  auto& support=f.list[j];unsigned id=unsigned(support.w);
  if(id<anchors.size()){
   P gap=anchors[id].at-support.a;
   if(gap.x*gap.x+gap.y*gap.y<.0625f&&gap.z>2.f&&gap.z<4.2f)down[id]=pass;
  }
 }
 for(int j=0;j<n;j++)if(f.list[j].k==29&&f.list[j].last>2.5f){             // the beacons of a snow plough: the glowing glass, and its light on the snow
  const auto& b=f.list[j];const float g=sat(b.alpha);const P to=(f.cam-b.a).unit();bill(6,b.a+to*.14f,b.w,b.w,col(g,.50f*g,.07f*g,1));bill(6,b.a+to*.15f,b.w*.35f,b.w*.35f,col(g,.80f*g,.42f*g,1));
  if(!rx&&f.night>.03f)Lamps::put(b.a,P{3.6f,1.75f,.22f}*g,b.h);}
 if(tex[0]&&part(16)&&f.decor>0){const UINT n=Norway::choir(rx);tris+=n;objs+=n?1:0;}else Norway::choirN=0;
 lap("plaza");int fronts=0,pools=0;
 if(tex[0]&&part(16))for(auto index:visible){
  auto &a=anchors[index];bool bank=!models[a.id].data[2].empty();
  if((f.decor<=0&&!bank)||down[index]==pass)continue;
  P v=a.at-f.cam;float dd=v.dot(v);bool hero=a.id==tree,court=a.id>=firstCourt&&a.id<=lastCourt;
  // Remix lights illuminate surfaces even when the tree is just behind the camera.
  if(hero&&rx&&Norway::ready&&T_plaza>.5f&&dd<140*140)Norway::lamps(sqrtf(dd));
  if(dd>(hero?90000:6400)||v.dot(f.dir)<(hero||court?-16:-4))continue;
  if(!hero&&!court&&dd>100&&fabsf(v.dot(right))>6.f+1.46f*std::max(0.f,v.dot(f.dir)))continue;
  if(hero){if(Norway::ready&&T_plaza>.5f){tris+=Norway::show(a,sqrtf(dd),rx);objs++;}continue;}
  int id=a.id;
  if(!hero&&!court&&!bank&&dd>400&&(tris>82000||objs>70))continue;
  if(bank&&!court)continue;
  if(models[id].pendant&&(dd>38*38||v.y*a.cs-v.x*a.sn<.15f))continue;
  if(models[id].facade){
   if(dd>62*62||v.y*a.cs-v.x*a.sn<-.8f||(dd>26*26&&fronts>=12))continue;
   ++fronts;
   if(dd<24*24&&pools<5&&models[id].bulbs.size()>55){frontageLight(index,a,rx);++pools;}
  }
  if(models[id].stem&&dd>44*44)continue;
  objs++;if(later)Beyond::want.push_back(&a);else bulbs(a,id,rx);
  for(int j=0;j<3;j++){
   if(j==1&&f.night<.015f)continue;
   int kind=j==2?7:j;
   auto& model=models[id];auto& src=model.data[j];if(src.empty())continue;
   tris+=UINT(src.size()/3);
   if(rx){
    if(!model.rh[j])model.rh[j]=upload(kind,src,0x4956365741430000ull+id*3+j,court);
    Keep::now=true;place(model.rh[j],kind,a);Keep::now=false;
   }else{
    float light=j==1?f.night:j==2?.89f-.39f*f.night:1.f-.52f*f.night;
    Mesh* target=&geom[kind];
    auto& b=*target;for(auto s:src){
     P p=s.p;s.p=a.at+P{a.cs*p.x-a.sn*p.y,a.sn*p.x+a.cs*p.y,a.s*p.z};
     {DWORD c=s.c;s.c=col(((c>>16)&255)*light/255,((c>>8)&255)*light/255,(c&255)*(light+(j==0?.09f:0)*f.night)/255);}
     b.push_back(s);
    }
   }
  }
 }
 if(later)Beyond::listed();lap("old models");
   static double flakeMs=0,prepMs=0;
   flakeMs+=std::chrono::duration<double,std::milli>(begin-cpustart).count();
   prepMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-cpustart).count();
   static DWORD report=0;
 if(GetTickCount()-report>5000){
  Log("snow surface %.3f ms mean, %.3f max on the render thread",cost/frames,maxCost);Chunks::report();
  Log("winter prepare %.3f ms flakes %.3f ms",prepMs/frames,flakeMs/frames);
  Wheels::report();CarClock::report();Coat::report();Dents::report();Wipers::report();Skin::report();Hoops::report();Rime::report();Stuck::report();Grime::report();Beside::report();Brew::report();Decor::report();Figures::report();Standing::report();Blow::report();Norway::report();Beyond::report();Mail::report();Stalks::report();Frozen::report();Snow::Scrape::report();Splat::report();Smooth::report();Turn::report();LivePose::report();flakeMs=prepMs=0;
  frames=0;cost=maxCost=0;
  report=GetTickCount();Log("winter frame %u objects %u tris %u terrain %u flake %u puffs %u cam %.1f %.1f %.1f time %.1f",frame,objs,tris,geom[2].size()/3,geom[4].size()/6,geom[5].size()/6,f.cam.x,f.cam.y,f.cam.z,f.time);
 }
 lap("lines in the log");
 if(rx){
  // Triple buffer short-lived geometry. Retain only three generations of mesh handles.
  static remixapi_MeshHandle ring[3][8]={};static UINT gen=0;gen++;
  static remixapi_MeshHandle panels[3]={};
  auto& panel=panels[gen%3];
  if(panel)g_rx->DestroyMesh(panel);
  panel=uploadField(0x4956365900000000ull+uint64_t(gen),true);
  // Preserve the real geometry, sampling alpha all the way down to the paint.
  constexpr unsigned dynamicSnow=REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING;
  lap("snow field mesh");if((Coat::queue.empty()&&Rime::queue.empty()&&Stuck::queue.empty()&&Grime::queue.empty())||!LivePose::wait(WinterCars))placeCars();lap("cars placed");::RealWindows::RoomsRx::trace(&f.cam.x,&f.dir.x);lap("rooms");if(part(16)){Decor::trace();Figures::trace();}lap("decorations");
  place(panel,8,Item{{0,0,0},1,0,1,0},nullptr,dynamicSnow|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP);
  static remixapi_MeshHandle salt[3]={};
  auto& film=salt[gen%3];
  if(film)g_rx->DestroyMesh(film);
  film=upload(9,brine,0x4956365a00000000ull+uint64_t(gen));
  if(!brine.empty()){
   static bool reported=false;
   if(!reported){Log("winter tread receiver vertices %u mesh %u",UINT(brine.size()),film?1u:0u);reported=true;}
  }
  place(film,9,Item{{0,0,0},1,0,1,0},nullptr,dynamicSnow);
  Chunks::placeAll();Frozen::placeAll();lap("ground placed");
  for(int k=2;k<7;k++){
   auto& h=ring[gen%3][k];if(h){g_rx->DestroyMesh(h);h=nullptr;}
   if(geom[k].empty())continue;
   const int skin=k==5&&T_mist>1.5f?10:k;
   h=upload(skin,geom[k],0x4956365800000000ull+uint64_t(gen)*8+k);
   place(h,skin,Item{{0,0,0},1,0,1,0},nullptr,k>=4?dynamicSnow:0);
  }
  lap("spray meshes");Storm::rays(d);lap("storm rays");Keep::flush();lap("kept things");return;
 }
 if(!program(d)){PassLog::fail(PassLog::State);dead=true;return;}
 lap("first shaders");DrawTest::Scope drawTest(d);GameState game(d);if(!game.block){PassLog::fail(PassLog::State);return;}
 bool sampledCity=ambient(d);
 if(!SceneDepth::take(d)){
  PassLog::fail(PassLog::Depth);
  if(SceneDepth::logs)return; // never write ordinary z into the game's logarithmic buffer
 }
 Sun::bind(d);lap("light and depth");
 d->SetTexture(1,sampledCity?lighting:tex[2]);
 d->SetSamplerState(1,D3DSAMP_ADDRESSU,3);d->SetSamplerState(1,D3DSAMP_ADDRESSV,3);
 d->SetSamplerState(1,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(1,D3DSAMP_MINFILTER,2);d->SetSamplerState(1,D3DSAMP_MAGFILTER,2);
 d->SetSamplerState(1,D3DSAMP_MIPFILTER,0);
 if(SUCCEEDED(d->SetDepthStencilSurface(SceneDepth::ground()))){
  D3DVIEWPORT9 view={0,0,g_bbW,g_bbH,0.f,1.f};d->SetViewport(&view);
  D3DMATRIX identity={};identity._11=identity._22=identity._33=identity._44=1;
  D3DMATRIX proj;memcpy(&proj,vp,64);
  d->SetVertexShader(vs);d->SetVertexShaderConstantF(0,vp,4);
  float eye[]={f.cam.x,f.cam.y,f.cam.z,f.night};d->SetPixelShaderConstantF(0,eye,1);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
  d->SetTransform(D3DTS_WORLD,&identity);d->SetTransform(D3DTS_VIEW,&identity);d->SetTransform(D3DTS_PROJECTION,&proj);
  auto rs=[&](D3DRENDERSTATETYPE s,DWORD value){d->SetRenderState(s,value);};
  // Do not inherit the last scene decal's slope or depth bias.
  rs(D3DRS_DEPTHBIAS,0);rs(D3DRS_SLOPESCALEDEPTHBIAS,0);
  rs(D3DRS_ZENABLE,TRUE);rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);rs(D3DRS_CULLMODE,D3DCULL_NONE);rs(D3DRS_LIGHTING,0);
  rs(D3DRS_FOGENABLE,0);rs(D3DRS_STENCILENABLE,0);rs(D3DRS_SCISSORTESTENABLE,0);rs(D3DRS_CLIPPLANEENABLE,0);rs(D3DRS_CLIPPING,TRUE);
  rs(D3DRS_SRGBWRITEENABLE,FALSE);rs(D3DRS_COLORWRITEENABLE,15);rs(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
  rs(D3DRS_ALPHAFUNC,D3DCMP_GREATER);rs(D3DRS_ALPHAREF,65);rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);rs(D3DRS_BLENDOP,D3DBLENDOP_ADD);
  d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(0,D3DSAMP_MAXMIPLEVEL,0);
  d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(0,D3DSAMP_MINFILTER,2);d->SetSamplerState(0,D3DSAMP_MAGFILTER,2);d->SetSamplerState(0,D3DSAMP_MIPFILTER,2);
  d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,0);
  d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);d->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
  d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);d->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
  d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
  SceneFocus::begin(d);
  for(int pass=0;pass<9;pass++){
   if(pass==1){lap("ground drawn");if(T_clock>0){CarClock::tick(d,0);lap("clock of the cars");}Skin::end(d);WINTER_PART("frost and dirt on cars",Grime::raster(d,vs);Coat::raster(d,vs,Coat::bladesBehind);Rime::raster(d,vs));WINTER_PART("snow on cars",Coat::raster(d,vs));WINTER_PART("frost and dirt on cars",Stuck::raster(d,vs));lap("cars drawn");if(T_clock>0){CarClock::tick(d,1);lap("clock of the cars");}WINTER_PART("snow on people",People::raster(d,vs));lap("people drawn");WINTER_PART("dry grass",Stalks::raster(d));WINTER_PART("the tree on the plaza",Norway::raster(d,vs);Norway::sing(d,vs));lap("grass and plaza drawn");}
   if(pass==3&&Smooth::used&&SceneDepth::fresh)WINTER_PART("hedge at the rink",if(Smooth::hedge(d,SceneDepth::copy,f.night)){d->SetVertexShader(vs);d->SetVertexShaderConstantF(0,vp,4);d->SetPixelShaderConstantF(0,eye,1);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);rs(D3DRS_ZENABLE,TRUE);rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);rs(D3DRS_CULLMODE,D3DCULL_NONE); for(int s:{0,1}){d->SetSamplerState(s,D3DSAMP_MINFILTER,2);d->SetSamplerState(s,D3DSAMP_MAGFILTER,2);d->SetSamplerState(s,D3DSAMP_MIPFILTER,s?0:2);d->SetSamplerState(s,D3DSAMP_ADDRESSU,3);d->SetSamplerState(s,D3DSAMP_ADDRESSV,3);}d->SetTexture(1,sampledCity?lighting:tex[2]);SceneDepth::bind(d);});      // under the glow of its bulbs
   if(pass==3&&part(16)){WINTER_PART("decorations",PropLight::probe(d);Figures::raster(d,sampledCity);Decor::raster(d,vs,sampledCity));lap("decorations drawn");}
   if(pass==3){WINTER_PART("hair",HairShow::raster(d,vs,sampledCity));lap("hairs drawn");}     // after everything solid, before the glass and the glows
   if(pass==3){
    if(Smooth::used&&!SceneDepth::take(d))PassLog::fail(PassLog::Depth);
    if(Smooth::used&&SceneDepth::fresh){      // everything solid is there, our snow too: now the edges of the trees
     WINTER_PART("smooth trees",Smooth::raster(d,SceneDepth::copy,f.night));
     d->SetVertexShader(vs);d->SetVertexShaderConstantF(0,vp,4);d->SetPixelShaderConstantF(0,eye,1);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);rs(D3DRS_ZENABLE,TRUE);rs(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);rs(D3DRS_CULLMODE,D3DCULL_NONE);
     for(int s:{0,1}){d->SetSamplerState(s,D3DSAMP_MINFILTER,2);d->SetSamplerState(s,D3DSAMP_MAGFILTER,2);d->SetSamplerState(s,D3DSAMP_MIPFILTER,s?0:2);d->SetSamplerState(s,D3DSAMP_ADDRESSU,3);d->SetSamplerState(s,D3DSAMP_ADDRESSV,3);}d->SetTexture(1,sampledCity?lighting:tex[2]);}
    Smooth::drop();SceneDepth::bind(d);}
   if(pass==5){
    const auto& brine=Beyond::salt();const auto& brineI=Beyond::saltI();if(!tex[9]||brine.empty())continue;
    d->SetTexture(0,tex[9]);d->SetPixelShader(ps[3]);
    float mode[]={3.f,sampledCity?1.f:0.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);
    rs(D3DRS_ALPHABLENDENABLE,TRUE);rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ZWRITEENABLE,FALSE);
    rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
    d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    if(!brineI.empty()){d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,UINT(brine.size()),UINT(brineI.size()/3),brineI.data(),D3DFMT_INDEX16,brine.data(),sizeof(Vtx));continue;}
    for(size_t j=0;j<brine.size();j+=60000)d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,(UINT)std::min<size_t>(60000,brine.size()-j)/3,&brine[j],sizeof(Vtx));
    continue;
   }
   if(pass==0){
    if(f.decor>0&&Norway::ready&&T_plaza>.5f&&T_treeglow>.5f&&f.night>.03f&&(f.cam-P{-148.6f,472.f,f.cam.z}).len()<170){       // thousands of small lamps: one warm glow at their height
     float g=0,c=0;if(Snow::Land::peek(-148.6f,466.f,g,c)){Lamps::put({-148.6f,472.f,g+4.f},{2.3f,1.75f,1.2f},20.f);Lamps::put({-148.6f,472.f,g+13.f},{1.5f,1.15f,.8f},34.f);}
    }
    // Even with no visible terrain, cars, roofs and people need this frame's lights.
    WINTER_PART("lamps on snow",Lamps::step(d));if(f.night>=.03f&&!Lamps::on)PassLog::fail(PassLog::Lamp);
    Chunks::sampledScene=sampledCity;WINTER_PART("snow on the ground",Chunks::raster(d,vs,Exterior::visible.empty()&&!Exterior::currentPage?nullptr:ledges));WINTER_PART("water and ice",Frozen::raster(d,vs,Chunks::horizon,sampledCity));}
   if(pass==6){lap("trees and glows drawn");Beyond::fetch();if(!Blow::seen().empty()){SceneDepth::bind(d);d->SetTexture(1,sampledCity?lighting:tex[2]);WINTER_PART("powder",Blow::raster(d,sampledCity));}lap("powder drawn");}
   int k=pass==0?7:pass>5?pass-2:pass-1;
   static const std::vector<Vtx> none9;const auto& lamps9=k==6?Beyond::lamps():k==5?Beyond::fans():none9;      // the small lamps of the garlands: Beyond.h
   auto& b=geom[k];if(!tex[k]||(b.empty()&&lamps9.empty()&&(k!=7||Snow::faces.empty())))continue;
   d->SetPixelShader(ps[k]);
   float mode[]={float(k),sampledCity?1.f:0.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);
   if(k==2)Lamps::snow(d);
   rs(D3DRS_ALPHABLENDENABLE,k>=1);rs(D3DRS_ALPHATESTENABLE,k<2);rs(D3DRS_ZWRITEENABLE,k<=2||k==7);
   rs(D3DRS_DESTBLEND,k==6?D3DBLEND_ONE:D3DBLEND_INVSRCALPHA);
   d->SetSamplerState(0,D3DSAMP_ADDRESSU,k==2||k==3||k==7?1:3);d->SetSamplerState(0,D3DSAMP_ADDRESSV,k==2||k==3||k==7?1:3);
   d->SetTexture(0,tex[k]);
   if(k==7&&!Snow::faces.empty()&&Coat::ground(d,vs))d->SetPixelShader(ps[7]);
   else if(k==7&&!Snow::faces.empty()){
    d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,UINT(Snow::verts.size()),UINT(Snow::faces.size()/3),Snow::faces.data(),D3DFMT_INDEX32,Snow::verts.data(),sizeof(Vtx));
   }
   for(size_t j=0;j<b.size();j+=60000)d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,(UINT)std::min<size_t>(60000,b.size()-j)/3,&b[j],sizeof(Vtx));
   for(size_t j=0;j<lamps9.size();j+=60000)d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,(UINT)std::min<size_t>(60000,lamps9.size()-j)/3,&lamps9[j],sizeof(Vtx));
  }
  Beyond::fetch();if(T_storm>.5f)WINTER_PART("falling snow",Storm::raster(d));lap("storm drawn");if(SceneFocus::back)SceneFocus::finish(d);
  if(PassLog::probe>=.5f){if(sampledCity)FogProbe::check(d);else ++PassLog::sum.miss;}
 }else PassLog::fail(PassLog::Depth);
 game.restore();lap("state");
}
}
// Daylight owns a copy of the time cycle on the game thread. Restore it even if packets stop.
extern "C" __declspec(dllexport) void __cdecl IV6WinterOptions(const char* values,float light,float tint,float bounce){
 Frost::Options::receive(values);
 Frost::Daylight::change(light,tint,bounce);
}
extern "C" __declspec(dllexport) void __cdecl IV6People(const float* data,int n){if(data&&n>=0&&n<=64)Frost::People::take(data,n);}
extern "C" __declspec(dllexport) int __cdecl IV6CarHold(){return (Frost::T_snowparts>.5f?64:0)+(Frost::T_dentseat>.5f?128:0)+(Frost::T_carhold>.5f?(IsRemix()?2:1)+(Frost::T_crashslide>.5f?4:0)+(Frost::T_carkeep>.5f?8:0)+(IsRemix()&&Frost::T_rxwreck>.5f?16+(Frost::RxDents::installed&&Frost::T_rxdents>.5f&&Frost::Dents::T_dents>.5f?32:0):0):0);}
extern "C" __declspec(dllexport) float __cdecl IV6Floods(){return IsRemix()||Frost::T_off>.5f?0.f:Frost::f.night;}      // how strongly the script has to light the people on the rink: Remix has the lamps themselves
extern "C" __declspec(dllexport) void __cdecl IV6Hear(const float* data,int n){if(data&&n>=0&&n<=16)Frost::Hear::take(data,n);}
extern "C" __declspec(dllexport) int __cdecl IV6Roofed(float x,float y,float z){const auto& r=Frost::Storm::roofs;float g;if(r.ready&&fabsf(x-r.g->x-64)<63&&fabsf(y-r.g->y-64)<63)return r.cover({x,y,z})>.5f;return Frost::Snow::Land::under(x,y,g)&&z<g+4.4f?1:0;}
// height of the dry ground under a roof there, -1000 = none
extern "C" __declspec(dllexport) float __cdecl IV6Shelter(float x,float y){float g;return Frost::Snow::Land::under(x,y,g)?g:-1000.f;}
// metres from the kerb: + on the roadway, - on the pavement, -99 = nothing known
extern "C" __declspec(dllexport) float __cdecl IV6Kerb(float x,float y,float z){float g,f,k=-99;return Frost::Snow::Land::peek(x,y,g,f,&k)&&fabsf(g-z)<=.8f?k:-99.f;}
// a snowball burst here: place, the way out of the surface (both in the space of the car, if car is one), width in metres, seconds it stays
extern "C" __declspec(dllexport) void __cdecl IV6Splat(float x,float y,float z,float nx,float ny,float nz,float size,int car,float life){if(size>.02f&&size<1&&life>0)Frost::Splat::put({x,y,z},{nx,ny,nz},size,car,life);}
// 1 = shovel, plough and the rest were defined at this load (iv6life.ide)
extern "C" __declspec(dllexport) int __cdecl IV6Life(){return g_lifeModels?1:0;}
extern "C" __declspec(dllexport) float __cdecl IV6Carried(int who){return Frost::Snow::Scrape::carried(who);}
// the camera of the picture on the screen: place and direction (6 numbers), 1 = known. The script asks once in View()
extern "C" __declspec(dllexport) int __cdecl IV6Eye(float* o){
 Frost::TuneRead guard;
 if(o&&IsRemix()&&Frost::T_eye>.5f){Frost::P e,q;if(!Frost::RxEye::get(e,q))return 0;o[0]=e.x;o[1]=e.y;o[2]=e.z;o[3]=q.x;o[4]=q.y;o[5]=q.z;return 1;}      // RTX: RxEye has a lock of its own
 std::unique_lock<std::mutex> lock(Frost::eyeLock,std::defer_lock);
 if(Frost::T_eyesync>.5f)lock.lock();
 if(!o||Frost::T_eye<.5f||IsRemix()||Frost::sampled<0||UINT(g_presents-Frost::sampled)>2)return 0;const Frost::P e=Frost::Sync::camera();o[0]=e.x;o[1]=e.y;o[2]=e.z;o[3]=Frost::vp[3];o[4]=Frost::vp[7];o[5]=Frost::vp[11];return 1;}
// 1 = the picture is filmed more than 8 m (legacy 20 m) from this place (the player) and not in a room: the winter goes on although the player stands in one
extern "C" __declspec(dllexport) int __cdecl IV6Outdoors(float x,float y,float z){Frost::TuneRead guard;float e[6];if(Frost::T_camroom<.5f||!IV6Eye(e))return 0;const Frost::P c={e[0],e[1],e[2]},d=c-Frost::P{x,y,z};return d.dot(d)>(Frost::T_roomrange>.5f?64.f:400.f)&&!Frost::CamRoom::has(c)?1:0;}
extern "C" __declspec(dllexport) void __cdecl IV6Winter(const float* data,int n){
 if(data&&n==-1){Frost::Daylight::indoors=GetTickCount();Frost::Daylight::safe();return;}      // the player is in a room: its light is as it was made
 if(!data||n<0||n>3072)return;
 const Frost::Mail::Clock clock;Frost::Daylight::safe();
 std::unique_lock<std::mutex> l(Frost::m);Frost::Sync::remember();Frost::count=n;memcpy(&Frost::tx,data,48+sizeof(Frost::Record)*n);Frost::Wheels::capture(Frost::tx,n);
 // The snow field may wait for a helper: the drawing thread, which needs the frame several times a picture, does not wait with it. The script's own copy stays as it is until it calls again.
 if(Frost::fast(1)){Frost::stamp=GetTickCount();l.unlock();if(Frost::Mail::post(data,48+sizeof(Frost::Record)*n,n))return;Frost::Snow::apply(*reinterpret_cast<const Frost::Packet*>(data),n);return;}
 Frost::Snow::apply(Frost::tx,n);Frost::stamp=GetTickCount();
}
// The same without waiting: -9 = a helper has the snow field in hand just now, the script keeps what it was told last (VIWinter\Rest.cs).
extern "C" __declspec(dllexport) float __cdecl IV6PowderNow(float x,float y,float z,float scale){
 using namespace Frost::Snow;std::unique_lock<std::mutex> l(guard,std::try_to_lock);if(!l.owns_lock())return -9;if(!ready)return scale;
 const Frost::P p={x,y,z};return displaced(base(p,scale),change(p));
}
extern "C" __declspec(dllexport) float __cdecl IV6Powder(float x,float y,float z,float scale){
 return Frost::Snow::depth(x,y,z,scale);
}
// Street height and settled snow from the city survey: no collision query needed. Returns -1000 where nothing is known.
// Where the wheels of a car stand (metres from its origin) and how wide its tyres are: once per car. Rolling.h draws its tracks.
extern "C" __declspec(dllexport) void __cdecl IV6Wheels(int handle,float fx,float fy,float rx,float ry,float w){
 Frost::Snow::Rolling::know(handle,{fx,fy,rx,ry,w});
}
extern "C" __declspec(dllexport) float __cdecl IV6Ground(float x,float y,float z,float reach){
 float g,f;return Frost::Snow::Land::peek(x,y,g,f)&&fabsf(g-z)<=reach?g:-1000.f;
}
// 1 = pavement, 2 = open ground far from a kerb, 0 = roadway or nothing known
extern "C" __declspec(dllexport) int __cdecl IV6Swell(float* p){return Frost::Frozen::rxNow||!Frost::Frozen::tiles.empty()?Frost::Frozen::waves.ask(p):0;}      // up to four x y pairs where the ice wants to know the height of the sea
extern "C" __declspec(dllexport) void __cdecl IV6SwellSet(int k,float z){if(k>=0&&k<4)Frost::Frozen::waves.set(k,z);}
extern "C" __declspec(dllexport) int __cdecl IV6Footway(float x,float y,float z){float g,f,k=0;return Frost::Snow::Land::peek(x,y,g,f,&k)&&fabsf(g-z)<=.8f&&f>0&&k<=0?(k>-90?1:2):0;}
static void WinterPerson(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){if(Frost::T_paint>.5f)Frost::NpcLive::Paint::after(d);if(Frost::Bounce::ask()&&Frost::People::Crowd::passOf(d)==0)Frost::Bounce::who(d);if(Frost::NpcLive::headTaken){Frost::NpcLive::headTaken=false;Frost::People::untuck(d);return;}Frost::People::after(d,b,mi,nv,si,pc);}
static bool WearMeets(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){__try{return Frost::NpcLive::Wear::unknown(d,g_pedDraw,b,mi,nv,si,pc,hr);}__except(EXCEPTION_EXECUTE_HANDLER){g_npcOn=false;Frost::T_wear=0;Log("better clothes: fault in a shadow, off");return false;}}
static bool NpcDraw(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){__try{const bool ours=Frost::NpcLive::draw(d,b,mi,nv,si,pc,g_pedDraw,hr);if(!ours&&Frost::T_paint>.5f)Frost::NpcLive::Paint::before(d);return ours;}__except(EXCEPTION_EXECUTE_HANDLER){g_npcOn=false;Frost::T_npc=Frost::T_hair=Frost::T_wear=0;Log("better people: fault in a draw, off");return false;}}
static bool WinterMute(){return Frost::People::RxFolk::mute;}
static bool WinterKnees(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){return Frost::People::raise(d,b,mi,nv,si,pc);}
static __declspec(noinline) void ThingTry(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){__try{Frost::Things::note(d,b,mi,nv,si,pc);}__except(EXCEPTION_EXECUTE_HANDLER){g_thingsOn=false;Log("own models: fault, off");}}
static void WinterThing(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){if(pc>=700)ThingTry(d,b,mi,nv,si,pc);}      // none of them is smaller (Things.h)
static void WinterKneesDone(IDirect3DDevice9* d){Frost::People::settle(d);}
namespace Frost{
#include "Early.h"
#include "Theirs.h"
#include "AmdScene.h"
}
static void WinterEarly(IDirect3DDevice9* d){Frost::Theirs::tick();Frost::Early::tick(d);}
static void WinterGameThread(){Frost::Theirs::step();}
static void (*SkidsGone)()=nullptr;      // Skids.h
static void WinterFocusDraw(IDirect3DDevice9* d){if(Frost::SceneFocus::pending)Frost::SceneFocus::observe(d);}
static void WinterReset(){
 if(Frost::T_viewreset>.5f&&!IsRemix()&&g_viewOn&&(Frost::stamp||Frost::Daylight::indoors.load())){
  // The next indexed draw must refresh the dimensions even within the normal 2 s poll.
  g_bbW=g_bbH=0;g_bbAt=GetTickCount()-2001;g_cgSnapT=g_bbAt;
  g_rt1Known=false;g_rt1=nullptr;g_worldNew=true;
 }
 Frost::Beyond::settle();Frost::Norway::dropCount();
 if(SkidsGone)SkidsGone();
 Frost::lapLose();Raw::from=Raw::to=nullptr;Frost::life++;if(Frost::dead){static int again=0;if(again++<3){Frost::dead=false;Log("winter: off before this device reset, tried again");}}
 Frost::Sun::lose();Frost::Shine::lose();Frost::Bounce::lose();Frost::Exterior::lose();Frost::Chunks::lose();Frost::GroundShade::lose();Frost::Frozen::lose();Frost::Lamps::lose();
 Frost::PropLight::lose();Frost::Decor::lost();Frost::Figures::lost();Frost::Rink::lost();Frost::Smooth::lost();
 Frost::CarClock::drop();Frost::Skin::lose();Frost::Rime::lose();Frost::Stuck::lose();Frost::Grime::lose();Frost::Wipers::lose();Frost::Blow::lose();Frost::Splat::lose();Frost::Coat::lose();
 if(Frost::saved){Frost::saved->Release();Frost::saved=nullptr;}
 if(Frost::depth){Frost::depth->Release();Frost::depth=nullptr;}Frost::publishEye(nullptr);
 if(Frost::lighting){Frost::lighting->Release();Frost::lighting=nullptr;}if(Frost::between){Frost::between->Release();Frost::between=nullptr;}
 Frost::FogProbe::lose();Frost::Storm::reset();Frost::People::lost();Frost::NpcLive::lost();Frost::HairShow::lost();Frost::NpcRtx::lost();
 Frost::SceneFocus::lose();Frost::SceneDepth::lose();NitroLose();Frost::NpcLitShow::lost();
}
// Where a fault in our drawing happened: without it the line "render fault" said nothing about its cause.
extern "C" IMAGE_DOS_HEADER __ImageBase;
static void WhereName(DWORD a,char* o,size_t n){HMODULE m=nullptr;char f[MAX_PATH]="";if(GetModuleHandleExA(6,(const char*)a,&m)&&m)GetModuleFileNameA(m,f,MAX_PATH);else m=nullptr;const char* s=strrchr(f,'\\');sprintf_s(o,n,"%s+0x%X",m?(s?s+1:f):"no module",unsigned(a-DWORD(m)));}
static LONG WinterWhere(EXCEPTION_POINTERS* x){
 Frost::Mend::note();static int told=0;if(told++>=40)return EXCEPTION_EXECUTE_HANDLER;
 const EXCEPTION_RECORD& r=*x->ExceptionRecord;const CONTEXT& c=*x->ContextRecord;char at[320];WhereName(DWORD(r.ExceptionAddress),at,sizeof at);
 Log("winter fault %08X at %s, %s %08X, drawing: %s, after \"%s\", picture %u, life %d, script heard %u ms ago, eax %08X ecx %08X edx %08X esi %08X edi %08X",r.ExceptionCode,at,r.NumberParameters>1&&r.ExceptionInformation[0]?"writes":"reads",r.NumberParameters>1?unsigned(r.ExceptionInformation[1]):0u,Frost::Mend::name(),Frost::step,unsigned(g_presents),Frost::life,unsigned(GetTickCount()-Frost::stamp),c.Eax,c.Ecx,c.Edx,c.Esi,c.Edi);
 char line[900]="";int n=0,k=0;const DWORD own=DWORD(&__ImageBase);
 __try{const DWORD* s=(const DWORD*)c.Esp;for(int i=0;i<2000&&k<14&&n<780;i++){const DWORD v=s[i];MEMORY_BASIC_INFORMATION q={};if(v<0x10000||!VirtualQuery((void*)v,&q,sizeof q)||q.State!=MEM_COMMIT||q.Type!=MEM_IMAGE||!(q.Protect&0xF0))continue;const BYTE* p=(const BYTE*)v;if(DWORD(q.AllocationBase)!=own&&k>5)continue;if(p[-5]!=0xE8&&p[-2]!=0xFF&&p[-3]!=0xFF&&p[-6]!=0xFF)continue;char one[320];WhereName(v,one,sizeof one);n+=sprintf_s(line+n,sizeof line-n," %.60s",one);k++;}}__except(EXCEPTION_EXECUTE_HANDLER){}
 Log("winter fault, called from%s",line);return EXCEPTION_EXECUTE_HANDLER;
}
// Beside what a device reset lets go: the shaders of the ground and of the ledges, and the finished code of the latter (all known faults but one of 14 were there).
// The other shaders are kept: objects of Direct3D, our memory does not hold them.
static void WinterAnew(){
 __try{WinterReset();}__except(EXCEPTION_EXECUTE_HANDLER){Log("winter: letting go of our things faulted too, going on");}
 __try{Brew::shelfCode=nullptr;Frost::GroundShade::forget();}__except(EXCEPTION_EXECUTE_HANDLER){Log("winter: the ground's shaders could not be let go, going on");}
}
// The two ways to draw end here after a fault: a line in the log, and a new try or, for good, without the part.
static void WinterFault(const char* line,DWORD code){if(Frost::Short::lean(code))return;Log("%s",line);if(Frost::Mend::judge(WinterAnew))Frost::dead=true;}
static void WinterGlass(IDirect3DDevice9* d){__try{Frost::Shine::atFirstDraw(d);}__except(EXCEPTION_EXECUTE_HANDLER){Frost::Shine::bad=true;Log("sky in glass: fault, off");}}
static void WinterTarget(IDirect3DDevice9* d,IDirect3DSurface9* to){__try{Frost::Shine::turns(d,to);}__except(EXCEPTION_EXECUTE_HANDLER){Frost::Shine::bad=true;Log("sky in glass: fault, off");}}
// Indoor ticks carry no scene data. Start the camera without making an empty packet drawable.
static bool WinterIndoorEye(){
 using namespace Frost;
 const DWORD t=Daylight::indoors.load();
 return t&&GetTickCount()-t<=450&&T_roomstart>.5f&&T_camroom>.5f&&T_eye>=.5f&&!IsRemix();
}
static void WinterView(IDirect3DDevice9* d){
 using namespace Frost;
 if(stamp&&!dead&&(!g_hooksNew||(T_off<.5f&&(g_worldNew||sampled!=g_presents))))Exterior::observe();
 const bool quiet=!stamp||GetTickCount()-stamp>450,amd=AmdScene::bare()&&(quiet||dead||T_off>.5f);      // the player is in a room and the script says no more than that: only the camera is read then, for a scene that goes on in the street (IV6Outdoors)
 if((dead&&!amd)||!g_viewOn||sampled==g_presents||!g_bbW||(!stamp&&!amd&&!WinterIndoorEye())||(quiet&&!amd&&(IsRemix()||T_camroom<.5f||!Daylight::indoors||GetTickCount()-Daylight::indoors>450)))return;
 if(g_hooksNew&&g_rt1Known&&!g_rt1)return;      // the camera is only read where the game fills two pictures at once: no arithmetic for the shadow passes before it
 // Factor the object transform out of world-view-projection on rigid and scaled draws.
 if(fabsf(g_vsc[3][3]-1)>.001f||fabsf(g_vsc[0][3])+fabsf(g_vsc[1][3])+fabsf(g_vsc[2][3])>.001f)return;
 Frost::P u[3];for(int k=0;k<3;k++)memcpy(&u[k],g_vsc[k],12);
 float det=u[0].dot(u[1].cross(u[2]));if(!(fabsf(det)>.00001f))return;
 Frost::P inv[]={u[1].cross(u[2])*(1/det),u[2].cross(u[0])*(1/det),u[0].cross(u[1])*(1/det)};
 float candidate[16];
 for(int k=3;k>=0;k--){
  Frost::P col=inv[0]*g_vsc[8][k]+inv[1]*g_vsc[9][k]+inv[2]*g_vsc[10][k];
  if(k==3&&!(fabsf(col.dot(col)-1)<.015f))return;
  candidate[k]=col.x;candidate[k+4]=col.y;candidate[k+8]=col.z;
  candidate[k+12]=g_vsc[11][k]-g_vsc[3][0]*col.x-g_vsc[3][1]*col.y-g_vsc[3][2]*col.z;
 }
 Frost::P dir={candidate[3],candidate[7],candidate[11]};
 Frost::P side={candidate[0],candidate[4],candidate[8]};
 Frost::P vertical={candidate[1],candidate[5],candidate[9]};
 if(!(fabsf(dir.dot(side))+fabsf(dir.dot(vertical))<.012f&&side.dot(side)>.03f&&vertical.dot(vertical)>.08f))return;
 IDirect3DSurface9* mrt=nullptr;if(FAILED(d->GetRenderTarget(1,&mrt))||!mrt)return;mrt->Release();
 IDirect3DSurface9* s=nullptr;if(FAILED(d->GetDepthStencilSurface(&s))||!s)return;
 D3DSURFACE_DESC sd={};s->GetDesc(&sd);
 if(sd.Width<g_bbW||sd.Height<g_bbH){s->Release();return;}
 if(amd){
  if(depth)depth->Release();depth=s;AmdScene::bareAt=g_presents;/* without snow too: the rounding of whatever was drawn first went into every pixel's motion, and no edge in the city came out smooth */Steady::good=false;if(T_steady>.5f)Steady::make(candidate);Steady::tell();publishEye(candidate);SceneDepth::look(d);
  return;
 }
 if(quiet){
  s->Release();
  // A full packet may arrive before the HUD. Never draw it with another view's depth.
  if(T_eyesync>.5f&&depth){depth->Release();depth=nullptr;}
  publishEye(candidate);return;
 }
 if(depth)depth->Release();else Log("winter depth %ux%u format %x bb %ux%u",sd.Width,sd.Height,sd.Format,g_bbW,g_bbH);
 depth=s;Steady::good=false;if(T_steady>.5f)Steady::make(candidate);Steady::tell();publishEye(candidate);if(!IsRemix())SceneDepth::look(d);g_sunWant=!IsRemix()&&Sun::wanted()>.01f;g_wallWant=!IsRemix()&&(Bounce::wanted()>.005f||HairShow::wants()||NpcLitShow::wants());Frost::Sync::begin();
 // Bounce runs on the game's light draws, before the HUD. Use the actual eye even for sub-metre moves.
 if(!IsRemix()&&T_roomfirst>.5f)CamRoom::look(Sync::camera());
 if(!IsRemix())WinterGlass(d);

}
static void WinterProbe(IDirect3DDevice9* d){WinterView(d);if(Frost::stamp&&!Frost::dead)Frost::LivePose::observe(d);g_worldNew=false;}      // the camera first: the picture's first draw can be a car
static bool skinClock(IDirect3DDevice9* d){if(Frost::LivePose::cur<0||Frost::LivePose::scene!=g_presents)return false;const double t=Frost::nowMs();const bool r=Frost::Skin::on(d);const double e=Frost::nowMs();Frost::paintCars+=std::max(0.,2*e-t-Frost::nowMs());return r;}
static __declspec(noinline) bool SkinTry(IDirect3DDevice9* d){__try{return Frost::T_clock>0?skinClock(d):Frost::Skin::on(d);}__except(EXCEPTION_EXECUTE_HANDLER){g_skinOn=false;Frost::T_carskin=0;Log("car paint: fault, the old bodies are back");return false;}}
static __declspec(noinline) bool HoopTry(IDirect3DDevice9* d){__try{return Frost::Hoops::on(d);}__except(EXCEPTION_EXECUTE_HANDLER){Frost::T_wheelsnow=0;Log("wheel snow: fault, left away");return false;}}
static bool SkinOn(IDirect3DDevice9* d){if(Frost::LivePose::scene!=g_presents)return false;if(Frost::LivePose::cur>=0&&SkinTry(d))return true;return g_vsc[67][3]==1&&g_vsc[64][3]==0&&HoopTry(d);}      // only while a car is being drawn
static void SkinOff(IDirect3DDevice9* d){Frost::Skin::off(d);}
static void WinterHair(IDirect3DDevice9* d){__try{Frost::HairShow::see(d);}__except(EXCEPTION_EXECUTE_HANDLER){Frost::HairShow::noColours=true;Log("single hairs: fault while reading the colours of the scene, off");}}
static void WinterSkin(IDirect3DDevice9* d,bool after){__try{if(after)Frost::NpcLitShow::see(d);else Frost::NpcLitShow::next(d);}__except(EXCEPTION_EXECUTE_HANDLER){g_litWant=false;Frost::NpcLitShow::bad=true;Frost::NpcLive::litBlack=nullptr;Log("light of skin and eyes: fault, off");}}
static bool WinterWall(IDirect3DDevice9* d){Frost::Tone::look(d);WinterHair(d);WinterSkin(d,true);__try{return Frost::Bounce::again(d);}__except(EXCEPTION_EXECUTE_HANDLER){g_wallWant=false;Frost::Bounce::bad=true;Log("winter wall light fault");return false;}}
static void WinterWallDone(IDirect3DDevice9* d){Frost::Bounce::done(d);}
static bool WinterSunBack(IDirect3DDevice9* d){Frost::Sun::back(d);return true;}
static void WinterSun(IDirect3DDevice9* d){__try{Frost::Sun::look(d);if(Frost::Sun::at==g_presents)g_sunWant=false;}__except(EXCEPTION_EXECUTE_HANDLER){g_sunWant=false;Frost::Sun::bad=true;Log("sun shadow on our snow: fault, off");}}
static void DrawWinterStandard(IDirect3DDevice9* d){
 if(Frost::Mend::rest())return;
 __try{Frost::draw(d,false);}__except(WinterWhere(GetExceptionInformation())){Frost::PassLog::fail(Frost::PassLog::State);WinterFault("winter standard render fault",GetExceptionCode());}
}
static void WinterHud(IDirect3DDevice9* d){
 using namespace Frost;hudAt=g_presents;g_sunWant=g_wallWant=g_litWant=false;if(!IsRemix())NpcLitShow::ready(d);Smooth::idle();
 Court::tick();Jets::tick(T_off<.5f&&T_water>.5f&&Snow::Waters::wanted()&&stamp&&GetTickCount()-stamp<60000);WheelSmoke::tick(T_off<.5f&&Storm::tyreSpray()&&Snow::amount>.02f&&stamp&&GetTickCount()-stamp<60000&&Storm::roofs.cover(f.cam)<.8f);AutumnLeaves::tick(T_off<.5f&&Snow::amount>.02f&&stamp&&GetTickCount()-stamp<60000);{const bool on=T_off<.5f&&T_crisp>.5f&&stamp&&GetTickCount()-stamp<2500;Crisp::tick(d,on,T_off<.5f&&T_crisp>.5f&&(stamp?GetTickCount()-stamp<60000:Crisp::asked()));}
 g_hooksNew=T_hooks>.5f;g_greyOn=T_grey>.5f&&T_off<.5f;FxWatch::tick();LongFrames::start(d);GameBuffers::start(d);GameBuffers::tick();frameTime();if(!IsRemix()&&(!Dry::on||stamp)){People::tick(d,false);g_thingsOn=true;g_npcOn=NpcLive::frame(d);}      // started with winter off and never switched on since: no hook on the game's vertex shaders, no question at its draws
 if(AmdScene::bareAt==g_presents){if(frame!=g_presents&&!g_pauseUp){frame=g_presents;AmdScene::alone(d);}return;}
 if(T_off>.5f)return;
 if(!IsRemix()&&stamp&&!dead&&GetTickCount()-stamp<450)Headlamp::update(f.night);      // here, not in WinterScene: BeginScene is only hooked under Remix
 if(dead||!stamp||frame==g_presents||g_pauseUp||IsRemix())return;
 if(GetTickCount()-stamp>450){PassLog::fail(PassLog::Packet);return;}
 if(!depth){PassLog::fail(PassLog::Depth);return;}
 if(Sun::wanted()>.01f||Bounce::wanted()>.005f||HairShow::wants()||NpcLitShow::wants())WinterSunHooks(d);
 static Frost::P eye={},dir={};
 static UINT hold=0;
 if(sampled!=g_presents){
  if(sampled<0||UINT(g_presents-sampled)>1){PassLog::fail(PassLog::View);return;}
  std::lock_guard<std::mutex> lock(m);
  if((tx.cam-eye).len()>.012f||tx.dir.dot(dir)<.99999f){PassLog::fail(PassLog::View);return;}
  ++hold;AmdScene::heldView=g_presents;
 }else{
  std::lock_guard<std::mutex> lock(m);eye=tx.cam;dir=tx.dir;
 }
 if(hold&&g_presents%257==0){Log("winter held projection %u",hold);hold=0;}
 frame=g_presents;PassLog::entered=true;
 HeadShow::Grade::after(d);const double began=nowMs();DrawWinterStandard(d);AmdScene::send(d);laneDraw=GetCurrentThreadId();if(T_drag>0)burn(T_drag);winterMs=nowMs()-began;Frost::CarClock::take();lapEnd(winterMs);
}
// At Present, before the picture is counted. What the camera's draw switches on for one picture is switched off in WinterHud: where that did not run, here, so nothing stays on.
static void WinterEnd(){
 using namespace Frost;
 SceneFocus::releaseInputs();
 if(hudAt==g_presents)return;
 g_sunWant=g_wallWant=false;if(g_litWant)NpcLitShow::let();if(!g_pauseUp)g_skinOn=false;
 tune();      // test runs only: the tune file is otherwise read in the pass that is missing here
 static int n=0;static DWORD at=0;if(sampled==g_presents&&!g_pauseUp&&T_off<.5f)n++;
 if(GetTickCount()-at>10000){at=GetTickCount();if(n)Log("winter: %d pictures of the city without the winter pass in 10 s",n);n=0;}
}
static void WinterEndSafe(){__try{WinterEnd();}__except(EXCEPTION_EXECUTE_HANDLER){g_litWant=false;static int n=0;if(n++<3)Log("winter: fault at the end of a picture");}}
static bool WinterEverywhere(){Frost::TuneRead guard;return Frost::T_hudwinter>.5f;}
static bool WinterFed(){Frost::TuneRead guard;const DWORD t=Frost::stamp;return (t&&GetTickCount()-t<65000)||WinterIndoorEye()||Frost::AmdScene::bare();}      // the leaves, fountains and hooks are put back within 60 s of the last word
static void WinterScene(IDirect3DDevice9* d){
 using namespace Frost;
 PassLog::next();if(stamp&&IsRemix()&&T_eye>.5f)RxEye::frame(d);
 if(stamp&&IsRemix())NightRx::safe(!dead&&T_off<.5f&&(g_pauseUp||GetTickCount()-stamp<2500));
 if(stamp&&IsRemix()){const bool live=!dead&&T_off<.5f&&(g_pauseUp||GetTickCount()-stamp<2500);if(!live){RxDents::active=false;Storm::volume(false);}RxFast::update(live);}
 LongFrames::start(d);GameBuffers::start(d);GameBuffers::tick();frameTime();cutHooks(d);if(IsRemix()){static LONG seen=-1;if(seen!=g_presents){seen=g_presents;People::tick(d,true);NpcRtx::frame(d);NpcRx::safe(d);}}if(T_off>.5f){Keep::clear();return;}
 if(frame==g_presents&&!dead)return;
 if(dead||!stamp||g_pauseUp||GetTickCount()-stamp>450){Keep::clear();return;}
 if(!IsRemix()){static UINT did=0;if(did!=UINT(g_presents)){did=UINT(g_presents);Signals::safe(f.night);}return;}       // brake lights and signals do not dye cars and snow by day
 frame=g_presents;PassLog::entered=true;const double began=nowMs(); Headlamp::update(f.night);Signals::safe(f.night);
 if(!Mend::rest())__try{RxDents::begin();if(RxInit()&&g_rx->CreateMesh&&g_rx->DestroyMesh&&g_rx->DrawInstance){RxCount::tick();draw(d,true);}else PassLog::fail(PassLog::Remix);}__except(WinterWhere(GetExceptionInformation())){PassLog::fail(PassLog::Remix);WinterFault("winter remix render fault",GetExceptionCode());}
 winterMs=nowMs()-began;Frost::CarClock::take();lapEnd(winterMs);
}
