// Everything that is numbers alone (salt and tyre snow of the cars; what the wheels throw, breath, plumes and curtains off the roofs, flakes in the lamp light,
// the sheets that leave the cars; the small lamps of the garlands) is laid out by a helper of its own while the game's thread draws the ground, the cars and the
// decorations. All of it is drawn late in the picture. It is asked right after the cars and goes on from gate to gate, as soon as what it reads stands still:
// the same picture, from the same camera and the same poses. FusionFix only.
// If the powder is not ready when it is needed the game's thread waits a tenth of a millisecond at most, then the list of the picture before is drawn. What came too late for its own picture is kept
// for the next one: it was thrown away, and where the helper was late again and again the spray stood still for several pictures (Snow1610: 624 of 725 late). The powder no longer waits for the garland lamps either.
// Off (beyond=0) since 25 Dec: it saved nothing that could be measured and the game waited .10 to .17 ms a picture for it (Snow1616). Test word beyond=1 brings it back.
namespace Beyond{
static volatile LONG state=0,gate=0,saltDone=0,airDone=0;static HANDLE bell=nullptr;static bool flies=false,taken=true,airTaken=true,failed=false;      // state: 0 idle, 1 asked, 2 done, 3 at work. gate: 1 the roofs stand, 2 the garlands are named
static std::vector<const Item*> want;static std::vector<Vtx> glow,glowReady,fan;
static double busy=0,waited=0,mostWait=0;static int asked=0,late=0,lampLate=0,saltLate=0;
static void through(LONG k){for(int i=0;gate<k;i++)if(i<8000)YieldProcessor();else SwitchToThread();}
static void lay(){
 double t=nowMs();fan.clear();elsewhere=&fan;for(auto& u:under){grimed=u.dirty;Wheels::select(u.i);underbodyNow(u.id,u.p,u.a,u.b,u.z,*u.loss,false,u.dd,u.own,u.speed,u.v);}elsewhere=nullptr;InterlockedExchange(&saltDone,1);busy+=nowMs()-t;
 through(1);t=nowMs();Storm::spray();if(flies)Blow::fly(false,Blow::step_);else{Blow::air.clear();Blow::band.clear();}Storm::orderClouds(false);busy+=nowMs()-t;InterlockedExchange(&airDone,1);      // from here on the helper touches none of these lists
 through(2);t=nowMs();glow.clear();for(auto* a:want)bulbs(*a,a->id,false,1,&glow);busy+=nowMs()-t;
}
static void guarded(){__try{lay();}__except(EXCEPTION_EXECUTE_HANDLER){failed=true;elsewhere=nullptr;}}
static DWORD WINAPI work(void*){for(;;){WaitForSingleObject(bell,INFINITE);if(InterlockedCompareExchange(&state,3,1)!=1)continue;try{guarded();}catch(...){failed=true;elsewhere=nullptr;}InterlockedExchange(&saltDone,1);InterlockedExchange(&state,2);}return 0;}
static void air(){Storm::Later::ready[0].swap(Storm::powder);Storm::Later::ready[1].swap(Storm::grains);Storm::Later::ready[2].swap(Storm::glints);Storm::Later::ready[3].swap(Blow::air);airTaken=true;}
static void clean(){Storm::powder.clear();Storm::grains.clear();Storm::glints.clear();Blow::air.clear();Blow::band.clear();glow.clear();fan.clear();brine.clear();brineI.clear();}
static void fetch(){
 if(!airTaken){if(!airDone&&state!=2){const double t=nowMs();while(!airDone&&state!=2&&nowMs()-t<.1)YieldProcessor();const double w=nowMs()-t;waited+=w;mostWait=std::max(mostWait,w);}if(airDone&&!failed)air();}
 if(!taken&&state==2){taken=true;if(!failed)glowReady.swap(glow);}
}
// The salt lies on cars that move: that of the picture before would stand beside them. It is the helper's first work and drawn late, so this wait is for the rare case.
static bool salted(){
 if(!Storm::Later::on||saltDone)return true;const double t=nowMs();while(!saltDone&&nowMs()-t<.25)YieldProcessor();waited+=nowMs()-t;if(saltDone)return true;saltLate++;return false;
}
static const Mesh& salt(){static const Mesh none;return salted()&&!failed?brine:none;}
static const std::vector<WORD>& saltI(){static const std::vector<WORD> none;return saltDone||!Storm::Later::on?brineI:none;}
static const std::vector<Vtx>& lamps(){static const std::vector<Vtx> none;return Storm::Later::on?glowReady:none;}
static const std::vector<Vtx>& fans(){static const std::vector<Vtx> none;return Storm::Later::on&&saltDone&&!failed?fan:none;}
// Before anything it reads may change: at the start of the next picture and before a device reset.
static void settle(){
 InterlockedExchange(&gate,2);
 if(state){const double t=nowMs();LONG state9=0;if(InterlockedCompareExchange(&state,0,1)!=1){for(int i=0;state!=2;i++)if(i<4000)YieldProcessor();else SwitchToThread();state9=2;InterlockedExchange(&state,0);}const double w=nowMs()-t;waited+=w;mostWait=std::max(mostWait,w);if(!airTaken){late++;if(airDone&&!failed)air();}if(!taken){lampLate++;if(state9==2&&!failed)glowReady.swap(glow);}taken=airTaken=true;}
 if(failed){failed=false;clean();for(auto& q:Storm::Later::ready)q.clear();glowReady.clear();Storm::Throw::clear();T_beyond=0;Log("powder beside the game: fault, from now on on the game's thread");}
 Blow::busy=false;for(auto& h:Blow::held)Blow::puff(h.p,h.v,h.rel,h.size,h.grow,h.life,h.alpha,h.kind);Blow::held.clear();
}
static void ask(){
 want.clear();gate=0;saltDone=0;airDone=0;
 if(!bell){bell=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE h=bell?CreateThread(nullptr,262144,work,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr):nullptr;if(!h){T_beyond=0;taken=airTaken=true;saltDone=1;return;}SetThreadPriority(h,THREAD_PRIORITY_ABOVE_NORMAL);CloseHandle(h);}
 taken=airTaken=false;asked++;InterlockedExchange(&state,1);SetEvent(bell);
}
static void still(bool withCars){flies=withCars;Blow::busy=true;if(!state)ask();InterlockedExchange(&gate,1);}      // from here on nobody else touches the roofs and the pictures in the air
static void listed(){InterlockedExchange(&gate,2);}
static void report(){if(asked)Log("laid out beside the game: %.3f ms a picture there, on the game's thread %.3f waiting, at most %.3f; of %d pictures %d not ready in time (lamps %d), %d without salt",busy/asked,waited/asked,mostWait,asked,late,lampLate,saltLate);busy=waited=mostWait=0;asked=late=lampLate=saltLate=0;}
}
