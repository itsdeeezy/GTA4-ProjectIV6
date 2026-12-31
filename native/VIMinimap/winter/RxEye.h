#pragma once
// The camera of the picture under RTX. The compatibility mod hands Remix the game's camera with SetTransform on the device underneath the game's own wrapper; so scenes of
// the game, whose camera no native tells of, can be followed there too (SyncAV.h own(), CamRoom.h). Nothing is guessed: the camera counts only after it has agreed with
// the script's in thirty pictures of ordinary play. What is known when a picture begins is the camera of the one before: at a cut one picture is late. winter_tune eye=0: off.
namespace RxEye {
struct Eye{P at={},dir={};LONG pic=-1;};
struct Sort{float m[16];int n;};
static Sort kind[4];static int kinds=0;static LONG pic=-1;static bool right=false,made=false;      // right: the game looks along -z
static std::mutex gate;static Eye now;static int agreed=0;static long heard=0,taken=0;
static HRESULT(STDMETHODCALLTYPE* og)(IDirect3DDevice9*,D3DTRANSFORMSTATETYPE,const D3DMATRIX*)=nullptr;
static void settle(){                                           // the camera most draws of the finished picture were made with
 if(!kinds)return;const Sort* s=kind;for(int i=1;i<kinds;i++)if(kind[i].n>s->n)s=kind+i;
 const float* m=s->m;const P x={m[0],m[4],m[8]},y={m[1],m[5],m[9]},z={m[2],m[6],m[10]};
 Eye e;e.at=(x*m[12]+y*m[13]+z*m[14])*-1.f;e.dir=right?z*-1.f:z;e.pic=pic;
 static int said=0;if(kinds>1&&said<8){said++;Log("rtx camera: %d views in one picture, draws %d %d",kinds,kind[0].n,kind[1].n);}
 kinds=0;std::lock_guard<std::mutex> l(gate);now=e;
}
static void take(const float* m){
 if(pic!=g_presents){settle();pic=g_presents;}
 for(int i=0;i<kinds;i++)if(!memcmp(kind[i].m,m,64)){kind[i].n++;return;}
 if(kinds==4||fabsf(m[3])+fabsf(m[7])+fabsf(m[11])>1e-5f||fabsf(m[15]-1)>1e-5f||fabsf(m[12])+fabsf(m[13])+fabsf(m[14])<1e-3f)return;
 const P x={m[0],m[4],m[8]},y={m[1],m[5],m[9]},z={m[2],m[6],m[10]};
 if(!(fabsf(x.dot(x)-1)+fabsf(y.dot(y)-1)+fabsf(z.dot(z)-1)+fabsf(x.dot(y))+fabsf(x.dot(z))+fabsf(y.dot(z))<.02f))return;
 taken++;memcpy(kind[kinds].m,m,64);kind[kinds++].n=1;
}
static HRESULT STDMETHODCALLTYPE hook(IDirect3DDevice9* d,D3DTRANSFORMSTATETYPE t,const D3DMATRIX* m){
 heard++;if(m){if(t==D3DTS_VIEW)take(&m->_11);else if(t==D3DTS_PROJECTION&&fabsf(m->_34)>.5f&&fabsf(m->_44)<.5f)right=m->_34<0;}
 return og(d,t,m);
}
static void frame(IDirect3DDevice9* d){                         // at the start of a picture, before our own draw
 if(!made){made=true;void** vt=*(void***)Raw::of(d);      // the game wraps its device: the compatibility mod speaks to the one underneath (Snow1700 heard nothing through the wrapper)
  HMODULE in=nullptr;char at[MAX_PATH]="?";GetModuleHandleExA(6,(const char*)vt[44],&in);if(in)GetModuleFileNameA(in,at,sizeof at);const char* leaf=strrchr(at,'\\');
  const bool ok=MH_CreateHook(vt[44],(void*)&hook,(void**)&og)==MH_OK&&MH_EnableHook(vt[44])==MH_OK;Log(ok?"rtx camera: listening, SetTransform in %s":"rtx camera: hook failed, the script's camera stays (%s)",leaf?leaf+1:at);}
 static int pics=0;if(++pics==1500&&agreed<30)Log("rtx camera: %ld transforms heard, %ld of them views taken, agreed %d",heard,taken,agreed);
 if(pic!=g_presents)settle();
}
static bool get(P& at,P& dir,LONG age=2){std::lock_guard<std::mutex> l(gate);if(agreed<30||now.pic<0||UINT(g_presents-now.pic)>UINT(age))return false;at=now.at;dir=now.dir;return true;}
static void compare(P at,P dir){                                // the script's camera of the same picture, in play
 if(agreed>=30)return;Eye e;{std::lock_guard<std::mutex> l(gate);e=now;}if(e.pic<0||UINT(g_presents-e.pic)>2)return;
 const P d=e.at-at;const float m=sqrtf(d.dot(d)),c=e.dir.dot(dir);static int n=0;if(n++%600==0&&n<9000)Log("rtx camera: %.1f %.1f %.1f, %.2f m and %.3f from the script's, agreed %d",e.at.x,e.at.y,e.at.z,m,c,agreed);
 if(m<1.5f&&c>.97f){std::lock_guard<std::mutex> l(gate);if(++agreed==30)Log("rtx camera: agrees with the script's, scenes of the game are followed from now on");}
}
}
