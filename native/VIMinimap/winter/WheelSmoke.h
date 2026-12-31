// Tyres do not smoke on snow. Under our snow the game still feels concrete, so a wheel that works hard in a deep place gave the grey smoke of a burnout,
// a metre high beside the bonnet (Snow1095, Snow1098: also with our own powder off), and on wet roads a water mist. common\data\effects\vehicleFx.dat has
// a row SNOW without any effect; here every row of a tyre that is whole gets its limits for as long as snow lies, water excepted. What the wheels throw is
// Throw.h. Under a roof, without snow or with TyreSpray=0 the values of the file are back. No file and no code of the game is touched.
// GTAIV.exe 1.2.0.59: 4 tables of 42 rows, 0x44 bytes each, from 0x16D9F68: whole dry, burst dry, whole wet, burst wet. In a row: +20 friction from,
// +2C friction effect, +30 displacement from, +3C displacement effect. Another table (other version, another file) is recognised by its names and left alone.
namespace WheelSmoke {
enum{ROWS=42,STEP=0x44};static const DWORD hard=0x530EB589;static const float never=9999.9f;static float was[2][ROWS][2]={};      // 0 = nothing kept
static DWORD name(const char* s){DWORD h=0;for(;*s;s++){h+=BYTE(*s);h+=h<<10;h^=h>>6;}h+=h<<3;h^=h>>11;return h+(h<<15);}
static bool known(const BYTE* t){
 static const DWORD wet=name("wheel_friction_hard_w"),water=name("wheel_friction_water");auto f=[&](int k){return *(const DWORD*)(t+k*STEP+0x2C);};
 return f(1)==hard&&f(10)==hard&&f(34)==water&&f(85)==wet&&f(94)==wet&&f(118)==water&&*(const float*)(t+0x20)>9999;
}
static int turn(BYTE* t,bool off){                         // how many limits were changed; -1: not this table
 if(!known(t))return -1;static const DWORD water=name("wheel_friction_water");int n=0;
 for(int w=0;w<2;w++)for(int k=0;k<ROWS;k++){BYTE* r=t+(w*2*ROWS+k)*STEP;if(*(DWORD*)(r+0x2C)==water)continue;
  for(int e=0;e<2;e++){if(!*(DWORD*)(r+(e?0x3C:0x2C)))continue;volatile LONG* at=(volatile LONG*)(r+(e?0x30:0x20));const LONG v=*at;float now;memcpy(&now,&v,4);
   if(off&&now<9000){was[w][k][e]=now;InterlockedExchange(at,*(const LONG*)&never);n++;}
   else if(!off&&now>9000&&was[w][k][e]>0){InterlockedExchange(at,*(const LONG*)&was[w][k][e]);was[w][k][e]=0;n++;}}}
 return n;
}
static void tick(bool off){                                // render thread, twice a second; the game fills the table anew at each load
 static ULONGLONG next=0;const ULONGLONG now=GetTickCount64();if(now<next)return;next=now+500;
 int n=0;__try{n=turn((BYTE*)VA(0x16D9F68),off);}__except(EXCEPTION_EXECUTE_HANDLER){n=-1;}
 static int said=0;if(n<0){if(!said){said=1;Log("tyre smoke: another table, left alone");}return;}said=0;if(n)Log("tyre smoke of the game: %d limits %s",n,off?"off, snow lies":"as in the file");
}
}
