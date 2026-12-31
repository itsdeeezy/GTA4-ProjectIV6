// The first minute without a jerk. Everything winter needs used to be read, compiled and sent to the graphics card in the first frames in which
// the world was on screen: 0.7 s in the first one, then 0.4, 0.2 and 0.2 s (Snow841). Now the files are read on a thread while the loading
// screen is up, and the card gets its textures, shaders and shapes there too, one step a frame. VIWinter.ini WarmStart = 0: as before.
namespace Early {
static int want=-1,at=0;static double all=0,longest=0;
static bool wanted(){
 if(want<0){const std::string ini=g_dir+"..\\VIWinter\\VIWinter.ini";char gone[8];want=!GetEnvironmentVariableA("IV6_WINTER_OFF",gone,sizeof gone)&&GetPrivateProfileIntA("Winter","Enabled",0,ini.c_str())==1&&GetPrivateProfileIntA("Winter","WarmStart",1,ini.c_str())!=0;Log("winter warm start %d",want);}
 return want==1;
}
static void files(){Short::guard("winter start",[]{
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);const double t0=nowMs();
 try{Brew::warm();gather();if(!Standing::tried)Standing::load();Rime::index();Stuck::index();if(!Grime::tried)Grime::index();Stuck::seekArches();Wipers::load();Shed::load();Turn::load();Exterior::begin();}
 catch(const std::bad_alloc&){Short::hit("winter start");dead=true;}      // half a winter is none
 Log("winter files read beside the loading screen in %.0f ms",nowMs()-t0);InterlockedExchange(&gathered,2);
});}
static bool step(IDirect3DDevice9* d,int k){
 switch(k){
  case 0:init(d);return true;            case 1:program(d);return true;          case 2:GroundShade::program(d);return true;
  case 3:GroundShade::textures(d);return true;case 4:Decor::program(d);return true;case 5:Decor::program(d);if(Figures::ready)Figures::program(d);return true;      // the second time: the models
  case 6:Storm::prepare(d);return true;  case 7:Coat::program(d);return true;    case 8:Rime::program(d);return true;
  case 9:Frozen::program(d);return true; case 10:Frozen::program(d);return true; case 11:Lamps::program(d);return true;
  case 12:Smooth::program(d);return true;case 13:People::program(d);People::laterReady(d);return true; case 14:SceneDepth::program(d);Shine::program(d);Bounce::program(d);return true;
  case 15:Stalks::program(d);return true;case 16:Blow::program(d);return true;   case 17:Blow::shapesOnce(d,false);return true;
  case 18:Sun::castProgram(d);return true;}
 return false;
}
// Remix draws from files and materials of its own: two of them a frame behind the loading screen instead of all in the first picture of the city
// (0.1 s there). The ground's come first and are asked for again if refused; only when they went well do those follow that are asked for once.
static bool rays(IDirect3DDevice9* d,int k){
 if(k==0){init(d);return true;}if(dead)return false;if(!RxInit()){g_rxState=0;return false;}RxCount::tick();if(!g_rx->CreateMaterial)return false;      // too early for the interface: the first picture asks again
 auto count=[]{int n=0;for(auto m:GroundShade::mat)n+=m!=nullptr;for(auto m:Frozen::stuff)n+=m!=nullptr;return n+(GroundShade::lake!=nullptr)+(GroundShade::glint!=nullptr);};static int before=-1;
 if(k<=11){const int n=count();if(n==before&&n<34)return false;before=n;if(!GroundShade::materials(2))return true;Frozen::materials(2);return true;}      // no more than last time: refused, leave it to the first picture as before
 if(count()<32)return false;
 switch(k){case 12:if(Decor::ready)Decor::skins();return true;case 13:Rime::material();return true;case 14:Grime::material();return true;case 15:Stuck::material();return true;case 16:Coat::rxMaterial();return true;
  case 17:case 18:case 19:case 20:case 21:case 22:ensureMaterial(k-15);return true;}      // 2 snow on ledges .. 7 loose snow
 return false;
}
static bool guarded(IDirect3DDevice9* d,int k){__try{return IsRemix()?rays(d,k):step(d,k);}__except(EXCEPTION_EXECUTE_HANDLER){Log("winter warm start: fault in step %d, the rest comes when it is needed",k);return false;}}
// render thread, every Present, from the loading screen on
static void tick(IDirect3DDevice9* d){
 if(at<0||dead||!wanted())return;
 if(!at){if(loaded||InterlockedCompareExchange(&gathered,1,0)){at=-1;return;}at=1;std::thread(files).detach();return;}
 if(gathered!=2)return;
 const double t0=nowMs();const bool more=guarded(d,at-1);const double ms=nowMs()-t0;all+=ms;longest=std::max(longest,ms);
 if(more)at++;else{Log("winter warm start: %d steps, %.0f ms in all, longest %.0f ms%s",at-1,all,longest,stamp?"; the world was already up":"");at=-1;}
}
}
