#pragma once
// Christmas prints on things we must not ship a file for: taxi roof boards, bus sides, web pages. When the game uploads a texture
// whose pixels are exactly the stock ad, our print is written over it on the way. Another mod's taxi has other pixels and stays as it is.
// VIWinter\reprint.bin (tools/winter/ads/reprint.py): 'VRPR', n, n x {w, h, format, bytes, hash, place}, then the blocks.
// Only the small table stays in memory. VIWinter.ini VehicleAds = 0 switches it off, as do Enabled = 0 and Christmas = 0.
namespace Reprint {
struct Row{WORD w,h;DWORD fmt,bytes;UINT64 hash;DWORD at,pad;};static_assert(sizeof(Row)==32,"");
struct Held{IDirect3DTexture9* t;UINT lv;BYTE* bits;int pitch;WORD w,h;DWORD fmt;};
static Row* rows=nullptr;static int count=0;static bool on=false,begun=false;static Held held[24]={};static int turn=0;static volatile LONG spin=0;static long done=0;
static char path[MAX_PATH*2]="";
static bool stream=false;      // started with winter on: new pictures follow the switches of winter, Christmas and vehicle ads at once. Started with it off: nothing is hooked, as before
static volatile LONG outstanding=0;
static bool active(){
 const LONG v=Frost::Options::prints;
 return !stream||v<0||v!=0;
}
static void lock(){while(InterlockedCompareExchange(&spin,1,0)!=0)YieldProcessor();}
static void unlock(){InterlockedExchange(&spin,0);}
static UINT64 hash(const BYTE* b,DWORD n){UINT64 h=0xcbf29ce484222325ull;for(DWORD i=0;i+8<=n;i+=8){UINT64 v;memcpy(&v,b+i,8);h=(h^v)*0x100000001b3ull;h^=h>>29;}return h;}
static void start(){
 const std::string dir=g_dir+"..\\VIWinter\\",ini=dir+"VIWinter.ini";char s[16]="";
 GetPrivateProfileStringA("Winter","Christmas","1",s,sizeof s,ini.c_str());
 char gone[8];if(GetEnvironmentVariableA("IV6_WINTER_OFF",gone,sizeof gone)||!GetPrivateProfileIntA("Winter","Enabled",0,ini.c_str())||atof(s)<=0||!GetPrivateProfileIntA("Winter","VehicleAds",1,ini.c_str()))return;
 stream=GetPrivateProfileIntA("Winter","StreamAds",1,ini.c_str())!=0;
 strcpy_s(path,(dir+"reprint.bin").c_str());FILE* f=nullptr;if(fopen_s(&f,path,"rb")||!f)return;
 DWORD h[2]={};if(fread(h,4,2,f)==2&&h[0]==0x52505256&&h[1]&&h[1]<4096){rows=new Row[h[1]];if(fread(rows,sizeof(Row),h[1],f)==h[1]){count=int(h[1]);on=true;}}
 fclose(f);Log("reprint: %d pictures known",count);
}
static bool size(UINT w,UINT h,DWORD fmt){for(int i=0;i<count;i++)if(rows[i].w==w&&rows[i].h==h&&rows[i].fmt==fmt)return true;return false;}
static void taken(IDirect3DTexture9* t,UINT lv,const D3DLOCKED_RECT* lr,const RECT* rc,DWORD flags){
 if(!on||!active()||rc||!lr||!lr->pBits||flags&D3DLOCK_READONLY)return;D3DSURFACE_DESC d;
 if(FAILED(t->GetLevelDesc(lv,&d))||!size(d.Width,d.Height,d.Format))return;
 lock();int at=-1;for(int i=0;i<24;i++)if(held[i].t==t&&held[i].lv==lv)at=i;if(at<0){at=turn;turn=(turn+1)%24;}
 if(!held[at].t)++outstanding;
 held[at]={t,lv,(BYTE*)lr->pBits,lr->Pitch,WORD(d.Width),WORD(d.Height),DWORD(d.Format)};unlock();
}
static bool print(const Held& a){
 const DWORD row=std::max(1,a.w/4)*(a.fmt==MAKEFOURCC('D','X','T','1')?8:16);const DWORD n=row*std::max(1,a.h/4);if(a.pitch!=int(row))return false;
 const UINT64 k=hash(a.bits,n);
 for(int i=0;i<count;i++){const Row& r=rows[i];if(r.hash!=k||r.w!=a.w||r.h!=a.h||r.fmt!=a.fmt||r.bytes!=n)continue;
  FILE* f=nullptr;if(fopen_s(&f,path,"rb")||!f)return false;
  bool ok=!fseek(f,r.at,SEEK_SET)&&fread(a.bits,1,n,f)==n;fclose(f);
  if(ok&&a.lv==0&&InterlockedIncrement(&done)<=40)Log("reprint: %ux%u picture %d",a.w,a.h,i);return ok;}
 return false;
}
static void given(IDirect3DTexture9* t,UINT lv){
 if(!on||!outstanding)return;Held a={};lock();for(auto& h:held)if(h.t==t&&h.lv==lv){a=h;h={};--outstanding;break;}unlock();
 // Even if winter went off during the lock, retire the borrowed pointer above.
 // Never keep or revisit a game's texture after UnlockRect.
 if(a.bits&&active())__try{print(a);}__except(EXCEPTION_EXECUTE_HANDLER){on=false;}
}
}
