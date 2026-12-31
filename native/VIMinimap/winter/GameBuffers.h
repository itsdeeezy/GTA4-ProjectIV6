// The game keeps the vertex and index buffers of models it has thrown out in a pool and fills them again with the next model of that size: it locks the whole buffer without a flag and copies
// the whole model into it. The drawing lies in a program of its own (RTX Remix, or DXVK with IV6 Render64), and a lock without a flag has to bring the old contents over first: the drawing thread asks, the other
// side works off everything that is still waiting before it answers, and what came back is overwritten at once. Measured under RTX (Snow1560): 14 to 17 ms for one such lock, up to 225 of them a second in
// town, and the single frames of 55 ms between frames of 22 came with them. While one of the two functions of the game that fill such a buffer is at work, its lock
// gets the flag that says "the old contents are not needed"; both copy the whole buffer full right behind the lock. Every other lock stays as it is.
// Tune word refill=0: the game's own way.
#pragma once
namespace GameBuffers{
typedef char(__fastcall* Fill)(void*,void*);static Fill vb_og=nullptr,ib_og=nullptr;
typedef HRESULT(STDMETHODCALLTYPE* Lock_)(void*,UINT,UINT,void**,DWORD);static Lock_ vl_og=nullptr,il_og=nullptr;
static bool tried=false;static thread_local int filling=0;static std::atomic<LONG> again{0};static LONG was=0;
static char __fastcall vb_(void* o,void* e){filling++;const char r=vb_og(o,e);filling--;return r;}
static char __fastcall ib_(void* o,void* e){filling++;const char r=ib_og(o,e);filling--;return r;}
static DWORD flags(UINT off,UINT size,DWORD f){if(!filling||off||size||f)return f;again++;return T_refill>.5f?D3DLOCK_DISCARD:f;}
static HRESULT STDMETHODCALLTYPE vl_(void* b,UINT o,UINT n,void** p,DWORD f){return vl_og(b,o,n,p,flags(o,n,f));}
static HRESULT STDMETHODCALLTYPE il_(void* b,UINT o,UINT n,void** p,DWORD f){Wipers::Unwritten::lock(b,f);return il_og(b,o,n,p,flags(o,n,f));}
static bool elsewhere(){for(const char* m:{"0_iv6_render64.asi","d3d9.dll"})if(HMODULE h=GetModuleHandleA(m))if(GetProcAddress(h,"IV6_FramesAhead"))return true;return false;}
static void start(IDirect3DDevice9* d){
 if(tried||!d)return;tried=true;g_drawnElsewhere=elsewhere();if(!g_drawnElsewhere){Log("game buffers: the drawing is in this program, left alone");return;}
 const BYTE* b=(const BYTE*)GetModuleHandleW(nullptr);const auto* nt=(const IMAGE_NT_HEADERS*)(b+((const IMAGE_DOS_HEADER*)b)->e_lfanew);const auto* s=IMAGE_FIRST_SECTION(nt);const BYTE* a=b+s->VirtualAddress;const size_t n=s->Misc.VirtualSize;
 const BYTE* v=People::RxFolk::find(a,n,"56 8B F1 8B 06 8B 40 24 FF D0 84 C0 0F 84 ? ? ? ? 33 C0 38 46 07 57 B9 00 02 00 00 8D 7E 1C 0F 45 C1 83 3F 00 75 2D");
 const BYTE* i=People::RxFolk::find(a,n,"51 56 8B F1 8B 06 8B 40 20 FF D0 84 C0 0F 84 ? ? ? ? 53 8B 5E 14 55 33 ED 57 83 E3 01 B8 08 00 00 00 8D 7E 0C 0F 44 E8 83 3F 00 75 29");
 // from the lock to the copy, byte for byte: another build of the game that copies less than the whole buffer is left alone
 static const BYTE v2[]={0x8b,0x0f,0x6a,0,0x8b,0x01,0x8d,0x5e,0x08,0x53,0x6a,0,0x6a,0,0x51,0xff,0x50,0x2c,0x85,0xc0,0x75,0x33,0x8b,0x0b,0x85,0xc9,0x74,0x2d,0x0f,0xb7,0x46,0x04,0x0f,0xaf,0x46,0x0c,0x50,0xff,0x76,0x20,0x51,0xe8};
 static const BYTE i2[]={0x8b,0x07,0x6a,0,0x8d,0x54,0x24,0x14,0x52,0x6a,0,0xc7,0x44,0x24,0x1c,0,0,0,0,0x8b,0x08,0x6a,0,0x50,0xff,0x51,0x2c,0x85,0xc0,0x75,0x22,0x8b,0x4c,0x24,0x10,0x85,0xc9,0x74,0x1a,0x8b,0x46,0x04,0x03,0xc0,0x50,0xff,0x76,0x10,0x51,0xe8};
 bool ok=v&&i&&!memcmp(v+0x5c,v2,sizeof v2)&&!memcmp(i+0x5d,i2,sizeof i2);void *vl=nullptr,*il=nullptr;
 if(ok){IDirect3DVertexBuffer9* x=nullptr;IDirect3DIndexBuffer9* y=nullptr;auto* r=Raw::of(d);if(SUCCEEDED(r->CreateVertexBuffer(64,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&x,nullptr))&&x)vl=(*(void***)x)[11];if(SUCCEEDED(r->CreateIndexBuffer(64,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&y,nullptr))&&y)il=(*(void***)y)[11];if(x)x->Release();if(y)y->Release();ok=vl&&il&&vl!=il;}
 if(ok){struct{void* at;void* to;void** og;}q[]={{vl,(void*)&vl_,(void**)&vl_og},{il,(void*)&il_,(void**)&il_og},{(void*)v,(void*)&vb_,(void**)&vb_og},{(void*)i,(void*)&ib_,(void**)&ib_og}};for(auto& h:q)ok=ok&&MH_CreateHook(h.at,h.to,h.og)==MH_OK;for(auto& h:q)ok=ok&&MH_EnableHook(h.at)==MH_OK;if(!ok)for(auto& h:q)MH_DisableHook(h.at);}
 Log("game buffers: %s (%p %p, %p %p)",ok?"filled again without bringing the old contents over":"left alone",v,i,vl,il);
}
static void tick(){static DWORD said=0;if(!vb_og||GetTickCount()-said<10000)return;const DWORD t=GetTickCount();const LONG k=again,n=k-was;was=k;if(said&&n)Log("game buffers: %.0f a second filled, old contents %s (refill %.0f)",n*1000./(t-said),T_refill>.5f?"not asked for":"brought over",T_refill);said=t;}
}
