// (24 Dec) fragment draw guard: GTAIV.exe+0x7F4029, run Snow1302, 0.7 s after a jump of a kilometre in a car. While the game writes its list of
// things to draw, 0x95D700 asks an entity for its fragment instance and that for its type, then reads every piece of the type (+D4, count +1F3).
// The entity was an object of the street (pool of 1300, 320h bytes each), the slot after one that held a plain physics instance ten seconds before:
// its instance or type was gone already and the first piece was no address (BF1B0000). Such an entity is now passed over for that picture, the way
// the game passes over one without a fragment, and the log says which model it was.
typedef void(__cdecl* FragDraw_t)(BYTE* e);static FragDraw_t g_fdOg=nullptr;static volatile LONG g_fdBad=0;static volatile BYTE g_fdSink=0;
static bool FragDrawOk(BYTE* e){
 __try{
  BYTE* inst=(BYTE*)((void*(__thiscall*)(BYTE*))(*(void***)e)[0xA0/4])(e);if(!inst)return true;
  BYTE* type=(BYTE*)((void*(__thiscall*)(BYTE*))VA(0x5FB800))(inst);if(!type)return true;
  BYTE** const piece=*(BYTE***)(type+0xD4);for(int i=0,n=type[0x1F3];i<n;i++)g_fdSink=piece[i][0x0C];
  return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static void FragDrawSay(BYTE* e,LONG c){
 DWORD v[9]={};WORD mi=0;float p[3]={};
 __try{v[0]=*(DWORD*)e-(DWORD)g_base;mi=*(WORD*)(e+0x2E);v[1]=*(DWORD*)(e+0x24);v[2]=*(DWORD*)(e+0x38);if(const float* m=*(float**)(e+0x20))memcpy(p,m+12,12);else memcpy(p,e+0x10,12);}__except(EXCEPTION_EXECUTE_HANDLER){}
 __try{BYTE* info=((BYTE**)VA(0x1295CD8))[mi];v[3]=*(DWORD*)(info+0x3C);v[4]=*(DWORD*)(info+8);}__except(EXCEPTION_EXECUTE_HANDLER){}
 __try{BYTE* i=(BYTE*)v[2];v[5]=*(DWORD*)i;v[6]=*(DWORD*)(i+0x5C);v[7]=*(DWORD*)(i+0x64);v[8]=*(DWORD*)(i+0x6C);}__except(EXCEPTION_EXECUTE_HANDLER){}
 Log("FAULT kept off: fragment draw guard: entity %p (class GTAIV+%lX, model %u, name %08lX, data %08lX, flags %08lX, at %.1f %.1f %.1f) has a broken fragment: instance %08lX = %08lX, +5C %08lX +64 %08lX +6C %08lX - not drawn (%ld)",e,v[0],mi,v[3],v[4],v[1],p[0],p[1],p[2],v[2],v[5],v[6],v[7],v[8],c);
}
static void __cdecl FragDraw_hk(BYTE* e){
 if(FragDrawOk(e)){g_fdOg(e);return;}
 const LONG c=InterlockedIncrement(&g_fdBad);if(c<=8||c==1000)FragDrawSay(e,c);
}
static void StFragDraw(){
 static const BYTE want[]={0x56,0x8B,0x74,0x24,0x08,0x8B,0xCE,0x8B,0x06,0xFF,0x90,0xA0,0x00,0x00,0x00,0x85,0xC0};
 if(Site::hook(0x95D700,want,sizeof want,(void*)&FragDraw_hk,(void**)&g_fdOg,"fragment draw guard","An object whose fragment is gone can end the game after a jump"))Log("fragment draw guard: on");
}
