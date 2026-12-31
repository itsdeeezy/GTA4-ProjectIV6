// Included once in Frost, beside the QA controls. Script calls only when settings change.
// The allowlist excludes diagnostic masks, timing, heap limits and arbitrary Remix commands.
// No INI reads on the render thread. Apply one complete snapshot before the next frame.
namespace Options {
static std::mutex gate;
static volatile LONG pending=0;
static int suppress=-1; // -1 until the first script snapshot
static bool configured(){return suppress>=0;}
static float real=1,glass=.35f,lamps=.30f,minPixels=-1;
static bool spray=true;
static float curtains=1;
struct Field { const char* key; float* target; float base,lo,hi; };
static float enable=1,only=1,tyres=1,roofs=1,props=1;
// Upload threads read one decision. -1 means keep the startup choice.
static volatile LONG prints=-1;
static float christmas=1,vehicleAds=1,streamAds=1;
static void publishAds(){
 InterlockedExchange(&prints,streamAds<.5f?-1:LONG(enable>.5f&&christmas>0&&vehicleAds>.5f));
}
static Field fields[]={
 {"Enabled",&enable,1,0,1},{"OnlyOurSnow",&only,1,0,1},{"TyreSpray",&tyres,1,0,1},
 {"Christmas",&christmas,1,0,1},{"VehicleAds",&vehicleAds,1,0,1},{"StreamAds",&streamAds,1,0,1},
 {"RealWindows",&real,1,0,1},{"SkyInGlass",&glass,.35f,.02f,1},{"WindowLight",&lamps,.30f,0,1.5f},
 {"TreeShed",&T_shed,1,0,1},{"TreeWind",&T_turn,1,0,1},{"DryGrass",&T_grass,1,0,1},
 {"SmoothTrees",&T_smooth,1,0,1},{"RoofCurtains",&curtains,1,0,1},{"SantaFigures",&T_fig,1,0,1},
 {"WindowSize",&minPixels,0,0,60},
 {"SunShadow",&T_shade,1,0,1},{"SunCloud",&T_suncloud,1,0,1},{"TreeShadows",&T_cast,1,0,1},{"NightWarmth",&T_warm,1,0,1},
 {"DetailDistance",&T_detail,1,0,3},{"SnowRange",&T_reach,1,.5f,1.1f},
 {"SnowDents",&Dents::T_dents,1,0,1},{"RtxSnowDents",&T_rxdents,1,0,1},{"DentSeat",&T_dentseat,1,0,1},{"SnowParts",&T_snowparts,1,0,1},{"GameSkidMarks",&T_skids,0,0,1},{"TreeLights",&T_treeglow,1,0,1},{"RtxTreeDayLights",&T_treeday,.55f,0,3},{"PlazaTree",&T_plaza,1,0,1},
 {"RoofSnow",&roofs,1,0,1},{"PropPhysics",&props,1,0,1},{"CleanTrees",&T_crisp,1,0,1},{"GroundBrightness",&T_ground,.925f,.5f,1.2f},
 {"LampLight",&T_lamp,.34f,0,1},{"FlakeCount",&T_flake,1,0,1.25f},
 {"FlakeTrails",&T_shutter,.015f,0,.04f},{"BlowingSnow",&T_blow,1,0,1},
 {"RtxSparkles",&T_spark,1,0,1},{"RtxSnowGlow",&T_glow,.48f,0,1},
 {"CarLights",&T_carlights,1,0,1},{"RtxIceLight",T_film,1,0,1.5f},{"RtxPowderLight",T_film+1,1,0,1.5f},
 {"RtxFog",&T_rxfog,1,0,1},{"RtxNightMist",&T_rxmist,.30f,0,1},{"RtxDayMist",&T_rxclear,.35f,0,1},{"RtxMistWhite",&T_rxtint,1,0,1},{"RtxDayFlakes",&T_femit,.7f,0,3},
 {"RtxNightFlakes",&T_femitn,.3f,0,1},{"RtxNightShade",&T_rxdark,1.3f,0,2},{"RtxNightRise",&T_rxrise,1.3f,0,3},
 {"RtxDayLight",&T_rxday,1,-1,2},{"RtxBounce",&T_rxind,1,0,1},{"SnowBounce",&T_wall,1,0,3},{"WhiteDay",&T_white,1,0,1},
 {"RtxSun",&T_rxsun,1,0,1},{"RtxAir",&T_rxair,1,0,1},{"RtxSky",&T_rxsky,1,0,1},
 {"RtxNightRelief",&T_nrel,1,0,1},{"RtxTracks",&T_rxrut,1,0,2},{"RtxRelief",&T_rxrel,1,0,2},{"TrailsAtOnce",&T_trails,1,0,2},{"DecorNear",&T_dnear,12,6,16},
 {"DecorMid",&T_dmid,40,20,48},{"DecorFar",&T_dfar,150,80,160},
 {"DecorDay",&T_dday,72,36,80},{"DecorLights",&T_dlit,12,0,16},
 {"SimplifyDecor",&T_dthin,1,0,1},
 {"RtxCarView",&T_rxcar,0,0,3},{"RtxPeopleView",&T_rxfolk,0,0,3},{"RtxRoomsBehind",&T_rxback,1,0,1},
 {"RtxCard",&T_rxcard,0,0,16},{"RtxRays",&T_rxrays,.6f,0,1},{"RtxCache",&T_rxcache,0,0,1},{"RtxLeafMaps",&T_rxmaps,0,0,1}
};
static float next[sizeof(fields)/sizeof(fields[0])];
static void receive(const char* data){
 std::lock_guard<std::mutex> l(gate);
 for(auto& field:fields)next[&field-fields]=field.base;
 // Invariant decimal numbers, one key=value per line. Ignore unknown settings from newer scripts.
 for(const char* p=data;p&&*p;){
  const char* end=strchr(p,'\n');if(!end)break;
  const char* eq=(const char*)memchr(p,'=',end-p);
  if(eq)for(auto& field:fields)if(size_t(eq-p)==strlen(field.key)&&!_strnicmp(p,field.key,eq-p)){
   char* tail=nullptr;const float x=strtof(eq+1,&tail);
   if(tail==end&&_finite(x))next[&field-fields]=std::max(field.lo,std::min(field.hi,x));
   break;
  }
  p=end+1;
 }
 InterlockedExchange(&pending,1);
}
static void apply(){
 if(!pending)return;
 std::lock_guard<std::mutex> l(gate);
 for(auto& field:fields){
  const auto i=&field-fields;
  // Keep independent QA overrides when the player changes an unrelated option.
  static float previous[sizeof(next)/sizeof(next[0])];
  if(!configured()||next[i]!=previous[i])*field.target=next[i];
  previous[i]=next[i];
 }
 T_off=enable<.5f?1.f:0.f;suppress=only>.5f&&enable>.5f;spray=tyres>.5f;
 publishAds();
 // One line for all glass: Shine.h dims the game's own, .35 = the room windows as they were made.
 static float sky=-1;if(sky!=glass){sky=glass;T_refl=glass;}
 ::WinterWindows(real>.5f,std::min(1.f,glass/.35f),lamps,int(minPixels));      // the rooms behind windows are there without the winter too
 InterlockedExchange(&pending,0);
 Log("winter options enabled %.0f real %.0f sky %.2f flake %.2f detail %.1f sun %.2f",enable,real,glass,T_flake,T_detail,T_shade);
}
}
