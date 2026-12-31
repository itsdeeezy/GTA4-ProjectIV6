// Test runs only (winter_test.flag, tune word "nodraw"): where the time of our own drawing goes. 1: everything is prepared as always, but no draw call leaves (what is left is our own work on the game's thread).
// 2: every call leaves with one single triangle (that adds the driver); calls of one or two triangles, which may cover the whole picture, are left out and counted. 0: as always (that adds the card).
// So: 0 minus 2 = the card, 2 minus 1 = the driver, 1 minus "off" = our own work. The hooks are only set when the word is used for the first time.
#pragma once
namespace DrawTest {
static bool inside=false,tried=false,on=false;static DWORD who=0;static UINT left=0,wide=0,frames_=0;static uint64_t tri=0;
static HRESULT(STDMETHODCALLTYPE* a_og)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT)=nullptr;
static HRESULT(STDMETHODCALLTYPE* b_og)(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT)=nullptr;
static HRESULT(STDMETHODCALLTYPE* c_og)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,const void*,UINT)=nullptr;
static HRESULT(STDMETHODCALLTYPE* e_og)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT,UINT,const void*,D3DFORMAT,const void*,UINT)=nullptr;
static bool skip(UINT& n){      // true: the call stays here
 if(!inside||GetCurrentThreadId()!=who)return false;left++;tri+=n;if(T_nodraw<1.5f)return true;if(n<=2){wide++;return true;}n=1;return false;}
static HRESULT STDMETHODCALLTYPE a_hk(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,UINT s,UINT n){return skip(n)?D3D_OK:a_og(d,t,s,n);}
static HRESULT STDMETHODCALLTYPE b_hk(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,INT b,UINT m,UINT v,UINT s,UINT n){return skip(n)?D3D_OK:b_og(d,t,b,m,v,s,n);}
static HRESULT STDMETHODCALLTYPE c_hk(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,UINT n,const void* p,UINT s){return skip(n)?D3D_OK:c_og(d,t,n,p,s);}
static HRESULT STDMETHODCALLTYPE e_hk(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,UINT m,UINT v,UINT n,const void* i,D3DFORMAT f,const void* p,UINT s){return skip(n)?D3D_OK:e_og(d,t,m,v,n,i,f,p,s);}
static void hook(IDirect3DDevice9* d){
 tried=true;if(GetFileAttributesA("winter_test.flag")==INVALID_FILE_ATTRIBUTES)return;void** vt=*(void***)Raw::of(d);int ok=0;
 struct{int i;void* h;void** o;}q[]={{81,(void*)&a_hk,(void**)&a_og},{82,(void*)&b_hk,(void**)&b_og},{83,(void*)&c_hk,(void**)&c_og},{84,(void*)&e_hk,(void**)&e_og}};
 for(auto& x:q)if(MH_CreateHook(vt[x.i],x.h,x.o)==MH_OK&&MH_EnableHook(vt[x.i])==MH_OK)ok++;else Log("draw test: slot %d not hooked",x.i);
 on=ok==4;Log("draw test: %s",on?"ready":"NOT ready, laps with nodraw are worth nothing");
}
struct Scope{      // stands round our own drawing; the game's calls before and after it are never touched
 bool set=false;
 explicit Scope(IDirect3DDevice9* d){if(T_nodraw<.5f)return;if(!tried)hook(d);if(!on)return;who=GetCurrentThreadId();inside=set=true;if(++frames_%600==0){Log("draw test: nodraw %.0f, %.1f calls a frame, %.1f of them of one or two triangles, %.0f triangles a frame",T_nodraw,left/600.,wide/600.,double(tri)/600);left=wide=0;tri=0;}}
 ~Scope(){if(set)inside=false;}
 Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
}
