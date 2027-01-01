#pragma once
// Requires FsrD3D.h. Prebuilt bytecode is optional. The live source and original
// compilePS remain authoritative on a mismatch or driver rejection.
#include <cstdint>
#include <cstring>
namespace IV6Amd {
namespace ps9 {
inline std::uint64_t digest(const void* data,size_t count) {
 auto* bytes=static_cast<const unsigned char*>(data);
 std::uint64_t h=14695981039346656037ull;
 for(size_t i=0;i<count;++i) h=(h^bytes[i])*1099511628211ull;
 return h;
}
struct Entry {
 const DWORD* code;
 size_t bytes;
 size_t length;
 std::uint64_t sourceHash,bytecodeHash;
};
#if __has_include("IV6PS.inl") && !defined(IV6_PS_NO_BLOB)
#include "IV6PS.inl"
inline const Entry* lookup(const char* src) {
 if(src==motionSource)return &motionPS;
 if(src==agreeSource)return &agreePS;
 if(src==edgeSource)return &edgePS;
 if(src==uiSource)return &uiPS;
 return nullptr;
}
#else
inline const Entry* lookup(const char*){return nullptr;}
#endif
inline bool enabled(){
 char value[2]{};
 return !(GetEnvironmentVariableA("IV6_PS_CACHE",value,sizeof(value))==1&&value[0]=='0');
}
struct Startup {
 bool use=enabled();
 unsigned hits=0,compiled=0,rejected=0;
 bool load(IDirect3DDevice9* d,const char* src,IDirect3DPixelShader9** dst,FILE* file) {
  const Entry* e=use?lookup(src):nullptr;
  if(e&&e->length==std::strlen(src)&&e->sourceHash==digest(src,e->length)&&
     e->bytecodeHash==digest(e->code,e->bytes)) {
   Ref<IDirect3DPixelShader9> shader;
   if(SUCCEEDED(d->CreatePixelShader(e->code,&shader.p))&&shader.p){
    *dst=shader.p;shader.p=nullptr;++hits;return true;
   }
   ++rejected;
  }
  ++compiled;
  return compilePS(d,src,dst,file);
 }
 void report(FILE* file)const {
  if(file)fprintf(file,"[PS9] baked=%u runtime=%u rejected=%u enabled=%u\n",hits,compiled,rejected,unsigned(use));
 }
};
} // namespace ps9
} // namespace IV6Amd
