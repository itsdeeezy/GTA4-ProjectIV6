// Our shaders, compiled ahead. The game starts with shaders.bin (tools/winter/brewShaders): the finished code of every winter shader, found
// by a checksum of its text, so a changed text is simply compiled as before. Compiling took 1.2 seconds of the first minute, in pieces of 20 to
// 390 ms, on the thread that draws. Only the finished code is taken from the file: 0.2 MB.
#pragma once
namespace Brew {
struct Ready final:ID3DBlob{
 volatile LONG refs=1;const void* p;SIZE_T n;Ready(const void* a,SIZE_T b):p(a),n(b){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void** o)override{if(o)*o=nullptr;return E_NOINTERFACE;}
 ULONG STDMETHODCALLTYPE AddRef()override{return InterlockedIncrement(&refs);}
 ULONG STDMETHODCALLTYPE Release()override{const LONG r=InterlockedDecrement(&refs);if(!r)delete this;return r;}
 LPVOID STDMETHODCALLTYPE GetBufferPointer()override{return const_cast<void*>(p);}
 SIZE_T STDMETHODCALLTYPE GetBufferSize()override{return n;}
};
struct Row{UINT64 key;UINT at,size;};
// Snow says what it is: a word in front of the code, which Direct3D passes over and the 64-bit renderer looks for.
static HRESULT snow(IDirect3DDevice9* d,const void* code,SIZE_T size,IDirect3DPixelShader9** out){std::vector<DWORD> w((const DWORD*)code,(const DWORD*)code+size/4);const DWORD say[2]={0x0001fffe,0x53365649};if(!w.empty())w.insert(w.begin()+1,say,say+2);return d->CreatePixelShader(w.data(),out);}
static std::mutex gate;static bool looked=false;static std::vector<BYTE> store;static std::vector<Row> rows;static pD3DCompile real=nullptr;static int found=0,made=0;static double ms=0;
static void (*keep)(UINT64,const void*,SIZE_T)=nullptr;      // the tool that writes shaders.bin
// The preprocessor names belong to it: the ground is one text for two shaders, with and without CARS.
static UINT64 sum(const void* s,SIZE_T n,const char* target,const D3D_SHADER_MACRO* m){UINT64 h=14695981039346656037ull;for(SIZE_T i=0;i<n;i++)if(((const char*)s)[i]!='\r')h=(h^((const BYTE*)s)[i])*1099511628211ull;auto add=[&](const char* q){for(;q&&*q;q++)h=(h^BYTE(*q))*1099511628211ull;};add(target);for(;m&&m->Name;m++){add("|");add(m->Name);add("=");add(m->Definition);}return h;}
static void read(){                                         // gate is held
 if(looked)return;looked=true;
 // Our own builds only: VIWinter\brew.flag keeps what was compiled here, for a new shaders.bin.
 if(GetFileAttributesA("VIWinter\\brew.flag")!=INVALID_FILE_ATTRIBUTES){DeleteFileA("VIWinter\\brewed.bin");keep=[](UINT64 key,const void* p,SIZE_T n){if(FILE* q=fopen("VIWinter\\brewed.bin","ab")){const UINT size=UINT(n);fwrite(&key,8,1,q);fwrite(&size,4,1,q);fwrite(p,1,n,q);fclose(q);}};}
 FILE* f=fopen("VIWinter\\shaders.bin","rb");if(!f){Log("winter shaders: no shaders.bin, compiled when first needed");return;}
 UINT h[3]={};bool ok=fread(h,4,3,f)==3&&h[0]==0x31485356&&h[1]<4096&&h[2]<16000000;
 if(ok){rows.resize(h[1]);store.resize(h[2]);ok=fread(rows.data(),sizeof(Row),h[1],f)==h[1]&&fread(store.data(),1,h[2],f)==h[2];for(auto& r:rows)ok=ok&&r.size&&r.size<=h[2]&&r.at<=h[2]-r.size;}
 fclose(f);if(!ok){rows.clear();store.clear();}Log("winter shaders: %u ready in shaders.bin, %u KB",UINT(rows.size()),UINT(store.size()/1024));
}
static void warm(){std::lock_guard<std::mutex> hold(gate);read();}
// GroundShade assembles the complete bed shader inside program(). Compile
// its coverage variant here while the exact same source is available, also
// in the offline brewer. Neither the ground source nor its key changes.
static ID3DBlob* shelfCode=nullptr;
static HRESULT WINAPI compile(LPCVOID text,SIZE_T n,LPCSTR name,const D3D_SHADER_MACRO* m,ID3DInclude* inc,LPCSTR entry,LPCSTR target,UINT a,UINT b,ID3DBlob** code,ID3DBlob** err){
 if(!m&&name&&!strcmp(name,"ground")&&!strcmp(target,"ps_3_0")&&!shelfCode){
  const std::string bedText(static_cast<const char*>(text),n);
  const std::string covered=std::string("#define main bedMain\n")+bedText+R"(
 #undef main
 // No road lanes here. Their two coordinates carry the material UV of
 // the receiver. Two independent rim distances keep corner triangles.
 So main(float4 c:COLOR0,float4 m:TEXCOORD3,float4 place:TEXCOORD1,float3 normal:TEXCOORD2,float3 along:TEXCOORD4,float2 pixel:VPOS):COLOR0{
  float2 edge=float2(c.a,along.z);
  float2 cover=saturate(edge/max(1.5*fwidth(edge),.0001));
  // No wheels here: what a vertex of a shelf never carries is a constant, so its branches go and the registers are enough.
  So result=bedMain(float4(c.r,0,0,1),float4(0,m.g,0,1),along.xy,float4(place.xyz,0),normal,float3(along.xy,0),float2(0,0),pixel);
  float held=min(c.a,min(cover.x,cover.y));result.a.a*=held;result.b.a*=held;result.c.a*=held;result.d.a*=held;
  return result;
 })";
  ID3DBlob* reason=nullptr;
  if(FAILED(compile(covered.data(),covered.size(),"shelf",nullptr,inc,entry,target,a,b,&shelfCode,&reason)))
   Log("shelf coverage shader: %s",reason?(const char*)reason->GetBufferPointer():"?");
  if(reason)reason->Release();
  // What the compiler hands out lives in its library, and the parts that compile let that library go: the first use, at the first picture, then ran into nothing
  // and took the whole winter with it (suspected in the render faults of 24 December, see agents/shadow/NOTES.md). So the finished code is kept in memory of our own.
  if(shelfCode){static std::vector<BYTE> own;const BYTE* c=(const BYTE*)shelfCode->GetBufferPointer();own.assign(c,c+shelfCode->GetBufferSize());shelfCode->Release();shelfCode=new Ready(own.data(),own.size());}
 }
 const UINT64 key=sum(text,n,target,m);
 {std::lock_guard<std::mutex> hold(gate);read();for(auto& r:rows)if(r.key==key){*code=new Ready(store.data()+r.at,r.size);if(err)*err=nullptr;found++;return S_OK;}}
 // Finished code of the compiler is an object of its library. Car snow, needles and the plaza keep such objects until the first picture, long after their part let the library go: once used, it stays.
 static bool stays=false;if(!stays){HMODULE m;stays=GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN,"d3dcompiler_47.dll",&m)!=0;}
 LARGE_INTEGER f,t0,t1;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&t0);const HRESULT hr=real(text,n,name,m,inc,entry,target,a,b,code,err);QueryPerformanceCounter(&t1);
 std::lock_guard<std::mutex> hold(gate);made++;ms+=1000.*double(t1.QuadPart-t0.QuadPart)/f.QuadPart;if(!rows.empty()&&made<40)Log("winter shaders: %s (%s) is newer than shaders.bin, compiled in %.0f ms",name?name:"?",target,1000.*double(t1.QuadPart-t0.QuadPart)/f.QuadPart);
 if(keep&&SUCCEEDED(hr)&&*code)keep(key,(*code)->GetBufferPointer(),(*code)->GetBufferSize());return hr;
}
static bool ready(LPCVOID text,SIZE_T n,LPCSTR target,const D3D_SHADER_MACRO* m){if(keep)return true;const UINT64 key=sum(text,n,target,m);std::lock_guard<std::mutex> hold(gate);read();for(auto& r:rows)if(r.key==key)return true;return false;}      // the tool that writes the file makes all of them
static pD3DCompile with(HMODULE lib){real=(pD3DCompile)GetProcAddress(lib,"D3DCompile");return real?compile:nullptr;}
static bool plenty(){std::lock_guard<std::mutex> hold(gate);read();return !rows.empty()&&!made;}      // the finished code is there, so compiling takes no time
static void report(){static int a=0,b=0;std::lock_guard<std::mutex> hold(gate);if(found!=a||made!=b)Log("winter shaders: %d taken ready made, %d compiled here (%.0f ms)",found,made,ms);a=found;b=made;}
}
