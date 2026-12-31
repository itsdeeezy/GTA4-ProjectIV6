// The game wraps its Direct3D device: whatever is made through that wrapper is entered in the game's list of map textures and buffers, counts
// against its limit, and stays on the list (and on the graphics card) when we let go of it, because only the game's own classes take things
// off again. While driving that was 10 MB a second, until no house was loaded any more. So all of ours is made with the device underneath.
#pragma once
namespace Raw{
static IDirect3DDevice9* from=nullptr;static IDirect3DDevice9* to=nullptr;
static long long counted(){const uintptr_t b=(uintptr_t)GetModuleHandleW(nullptr)-0x400000;__try{return *(volatile long long*)(b+0x1c58bb0+0x40268);}__except(EXCEPTION_EXECUTE_HANDLER){return -1;}}
static IDirect3DDevice9* of(IDirect3DDevice9* d){
 if(d==from&&to)return to;
 IDirect3DDevice9* r=nullptr;IDirect3DSwapChain9* s=nullptr;if(SUCCEEDED(d->GetSwapChain(0,&s))&&s){if(SUCCEEDED(s->GetDevice(&r))&&r)r->Release();s->Release();}
 from=d;to=r?r:d;
 // Said once in the log: what each of the two costs on the game's list.
 static bool said=false;if(!said){said=true;long long v[5]={counted(),0,0,0,0};IDirect3DVertexBuffer9* b=nullptr;
  if(SUCCEEDED(d->CreateVertexBuffer(65536,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&b,nullptr))&&b){v[1]=counted();b->Release();}v[2]=counted();b=nullptr;
  if(SUCCEEDED(to->CreateVertexBuffer(65536,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&b,nullptr))&&b){v[3]=counted();b->Release();}v[4]=counted();
  Log("winter device %p, underneath %p; 64 KB buffer on the game's list: through the first %+lld, after release %+lld; through the second %+lld, after release %+lld",d,to,v[1]-v[0],v[2]-v[0],v[3]-v[2],v[4]-v[2]);}
 return to;
}
}
