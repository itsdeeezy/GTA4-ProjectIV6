#pragma once
// What can block or carry light: built from what the game itself draws, nothing of GTA IV is stored or shipped.
// Every mesh becomes one acceleration structure the first time it is drawn; where it stands comes with each draw.
#include <array>
#include "Common.h"
#include "Surface.h"
namespace iv6rt {
struct Mirror {UINT size=0,version=0;bool lively=false,wide=false,index=false;};      // what is known of a buffer; its bytes stay where they are
// A look into a buffer of the game, only for as long as a new mesh is read.
struct Look {const unsigned char* at=nullptr;size_t size=0;void* res;bool index;
 Look(const void* r,const Mirror& m):res((void*)r),index(m.index){void* p=nullptr;const DWORD f=D3DLOCK_READONLY|D3DLOCK_NOSYSLOCK;if(SUCCEEDED(index?((IDirect3DIndexBuffer9*)res)->Lock(0,0,&p,f):((IDirect3DVertexBuffer9*)res)->Lock(0,0,&p,f))&&p){at=(const unsigned char*)p;size=m.size;}}
 ~Look(){if(at)index?((IDirect3DIndexBuffer9*)res)->Unlock():((IDirect3DVertexBuffer9*)res)->Unlock();}
 Look(const Look&)=delete;};
struct Key {const void *v,*i;UINT at,count,base,offset,stride,pos,bone,pad;
 bool operator==(const Key& o)const{return !memcmp(this,&o,sizeof(Key));}};
struct KeyHash {size_t operator()(const Key& k)const{uint64_t h=1469598103934665603ull;const uint64_t* q=(const uint64_t*)&k;for(size_t n=0;n<sizeof(Key)/8;n++){h^=q[n];h*=1099511628211ull;h^=h>>29;}return (size_t)h;}};
static_assert(sizeof(Key)==48);
struct Rows {float m[12];};      // three rows of four, the way Direct3D 12 wants an instance
class Scene {
public:
 // The lamps of a car share one mesh: each corner says which lamp it belongs to (its alpha), and the game says how bright each of them is now (dimmerSet, c208 to c222).
 static constexpr UINT LAMPS=15;struct Lamp {UINT which=0;float mid[3]{},far_=0,share=0,c[3]{};};
 struct Mesh {UINT64 at=0,size=0;UINT chunk=0,tris=0,used=0,vv=0,iv=0,corners=~0u,cornerBytes=0;bool ready=false,bad=false,none=false;float mid[3]{},far_=0;std::vector<Lamp> lamps;};
 struct Placed {Mesh* mesh;Rows w;};
 struct Kept {Key key;Rows w;UINT seen=0,still=0,glow=0,paint=0;Thing look;bool limb=false;int dim=-1;};
 struct Want {Key key;Rows w;UINT min,verts,glow=0,paint=0;Thing look;UINT uv=~0u,normal=~0u;bool thin=false;int bones=-1,have=0,dim=-1;UINT hue=~0u;};      // bones: where its poses lie
 // A mesh on bones is cut into one piece per bone, once: then only the pieces move, and nothing is ever built again for a walking man.
 struct Cut {std::vector<unsigned char> bones;UINT vv=0,iv=0;};
 struct Element {UINT pos=~0u,bone=~0u,weight=~0u,stream=0,hue=~0u,uv=~0u,normal=~0u;bool thin=false;};
 FILE* log=nullptr;UINT frame=0;
 // ---- the game's state, as it comes by (cheap: called for every draw) ----
 void made(const void* res,UINT bytes,DWORD usage,bool index,D3DFORMAT f){auto& m=mirrors[res];m.size=bytes;m.version++;m.lively=(usage&D3DUSAGE_DYNAMIC)!=0;m.index=index;m.wide=index&&f==D3DFMT_INDEX32;}
 void gone(const void* res){auto k=mirrors.find(res);if(k!=mirrors.end())mirrors.erase(k);}
 void wrote(const void* res){auto k=mirrors.find(res);if(k!=mirrors.end())k->second.version++;}
 void stream(const void* vb,UINT offset,UINT stride){sVb=vb;sOff=offset;sStride=stride;}
 void indices(const void* ib){sIb=ib;}
 void declaration(IDirect3DVertexDeclaration9* d){
  if(!d){sEl=nullptr;return;}auto k=layouts.find(d);
  if(k==layouts.end()){Element e;D3DVERTEXELEMENT9 v[MAXD3DDECLLENGTH+1];UINT n=0;
   if(SUCCEEDED(d->GetDeclaration(v,&n)))for(UINT i=0;i<n&&v[i].Stream!=0xff;i++)if(!v[i].Stream&&!v[i].UsageIndex){
    if(v[i].Usage==D3DDECLUSAGE_POSITION&&v[i].Type==D3DDECLTYPE_FLOAT3)e.pos=v[i].Offset;
    if(v[i].Usage==D3DDECLUSAGE_COLOR&&v[i].Type==D3DDECLTYPE_D3DCOLOR)e.hue=v[i].Offset;
    if(v[i].Usage==D3DDECLUSAGE_TEXCOORD&&(v[i].Type==D3DDECLTYPE_FLOAT2||v[i].Type==D3DDECLTYPE_FLOAT3||v[i].Type==D3DDECLTYPE_FLOAT4||v[i].Type==D3DDECLTYPE_FLOAT16_2||v[i].Type==D3DDECLTYPE_FLOAT16_4)){e.uv=v[i].Offset;e.thin=v[i].Type==D3DDECLTYPE_FLOAT16_2||v[i].Type==D3DDECLTYPE_FLOAT16_4;}
    if(v[i].Usage==D3DDECLUSAGE_NORMAL&&v[i].Type==D3DDECLTYPE_FLOAT3)e.normal=v[i].Offset;
    if(v[i].Usage==D3DDECLUSAGE_BLENDINDICES)e.bone=v[i].Offset;if(v[i].Usage==D3DDECLUSAGE_BLENDWEIGHT)e.weight=v[i].Offset;}
   k=layouts.emplace(d,e).first;}
  sEl=&k->second;
 }
 void forget(IDirect3DVertexDeclaration9* d){layouts.erase(d);}
const float (*where()const)[4]{return world;}
 void constants(UINT at,const float* v,UINT n){
  if(at<4)memcpy(world[at],v,16*std::min(n,4-at));
  if(at+n>208&&at<208+LAMPS)for(UINT k=std::max(at,208u);k<std::min(at+n,208+LAMPS);k++)dimmer[k-208]=v[(k-at)*4];
  if(at+n>64&&at<64+PALETTE){const UINT a=std::max(at,64u),b=std::min(at+n,64+PALETTE);memcpy(bone[a-64],v+(a-at)*4,16*size_t(b-a));high=at<=64?b-64:std::max(high,b-64);}}
 bool skin=false;      // the vertex shader moves it by bones
 Surface look;Thing wears;UINT glow=0,paint=0x808080;      // what shines by itself: its colour, packed. And the colour of the surface
 bool car=false;       // the lamps of a car
 bool open=false;      // the solid part of the picture is being drawn
 void draw(D3DPRIMITIVETYPE type,INT base,UINT min,UINT verts,UINT start,UINT prims){
  if(!open||!sEl||sEl->pos==~0u||!sVb||!sIb||prims<1||prims>200000||(type!=D3DPT_TRIANGLELIST&&type!=D3DPT_TRIANGLESTRIP)||wants.size()>12000)return;
  const bool skin=this->skin&&sEl->bone!=~0u&&sEl->weight!=~0u;
  Want w;w.key={sVb,sIb,start,prims|(type==D3DPT_TRIANGLESTRIP?0x80000000u:0),(UINT)base,sOff,sStride,sEl->pos,skin?0u:~0u,0};w.min=min;w.verts=verts;w.glow=glow;w.paint=paint;w.look=wears;w.uv=sEl->uv;w.normal=sEl->normal;w.thin=sEl->thin;
  // Match the UV availability check in grow(). A missing coordinate must never punch
  // every triangle at the same corner of the cutout atlas.
  if(w.uv==~0u||w.uv+(w.thin?4u:8u)>w.key.stride)w.look.tex|=0xffff0000u;
  if(car&&sEl->hue!=~0u){w.hue=sEl->hue;w.dim=(int)dims.size();std::array<float,LAMPS> a;for(UINT k=0;k<LAMPS;k++)a[k]=std::isfinite(dimmer[k])?std::min(4.f,std::max(0.f,dimmer[k])):0;dims.push_back(a);}
  Rows r;for(int c=0;c<3;c++)for(int k=0;k<4;k++)r.m[c*4+k]=world[k][c];
  for(float q:r.m)if(!std::isfinite(q)||std::fabs(q)>20000)return;
  const float s=r.m[0]*r.m[0]+r.m[4]*r.m[4]+r.m[8]*r.m[8];if(s<1e-4f||s>1e4f)return;
  if(skin){w.have=int(high/3);if(!w.have)return;w.bones=(int)poses.size();poses.resize(poses.size()+w.have);memcpy(poses.data()+w.bones,bone,48*size_t(w.have));w.key.pad=sEl->bone|sEl->weight<<16;}
  w.w=r;wants.push_back(w);
 }
 // ---- once a picture ----
 bool init(ID3D12Device5* dev,FILE* f){
  d=dev;log=f;
  if(!look.init(dev,f))return false;
  for(auto& s:scratch)if(!buffer(d,SCRATCH,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,true,s))return false;
  for(UINT i=0;i<FLIGHT;i++){
   if(!buffer(d,UPLOAD,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,up[i])||FAILED(up[i]->Map(0,nullptr,(void**)&upAt[i])))return false;
   if(!buffer(d,sizeof(D3D12_RAYTRACING_INSTANCE_DESC)*MOST,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,inst[i])||FAILED(inst[i]->Map(0,nullptr,(void**)&instAt[i])))return false;}
  D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;in.NumDescs=MOST;in.Flags=TOP;
  D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO p{};d->GetRaytracingAccelerationStructurePrebuildInfo(&in,&p);if(!p.ResultDataMaxSizeInBytes||p.ScratchDataSizeInBytes>SCRATCH/2)return false;
  for(auto& t:top)if(!buffer(d,p.ResultDataMaxSizeInBytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,true,t))return false;
  topScratch=align(p.ScratchDataSizeInBytes);return true;
 }
 // The card's side goes, what the game wrote stays.
 void close(){look.close();for(auto& q:up)q.Reset();for(auto& q:scratch)q.Reset();for(auto& q:inst)q.Reset();for(auto& q:top)q.Reset();pool.clear();holes.clear();bin.clear();meshes.clear();kept.clear();cuts.clear();wants.clear();poses.clear();dims.clear();memory=0;frame=0;builds=0;d=nullptr;}
 void lost(){layouts.clear();sVb=sIb=nullptr;sEl=nullptr;}
 // Returns where the finished scene lies, 0 if there is none yet.
 D3D12_GPU_VIRTUAL_ADDRESS build(ID3D12GraphicsCommandList4* cmd,const FrameInfo& f){
  ++frame;const UINT s=f.slot;UINT64 scr=topScratch,upl=0;UINT made=0;
  waiting=0;pieces();
  // New meshes, the near ones first: a few each picture, so nothing ever stops for them.
  std::vector<std::pair<float,const Want*>> fresh;
  for(auto& w:wants){
   auto& m=meshes[w.key];m.used=frame;
   const auto v=mirrors.find(w.key.v),i=mirrors.find(w.key.i);
   if(v==mirrors.end()||i==mirrors.end()||v->second.lively||i->second.lively)continue;
   if((m.ready||m.bad)&&(m.vv!=v->second.version||m.iv!=i->second.version)){if(m.size)bin.push_back({frame,m.chunk,m.at,m.size,m.corners,m.cornerBytes});m=Mesh{};m.used=frame;}
   if(!m.ready&&!m.bad){float q=0;for(int k=0;k<3;k++){const float e=w.w.m[k*4+3]-f.eye[k];q+=e*e;}fresh.push_back({q,&w});}
  }
  std::sort(fresh.begin(),fresh.end(),[](auto& a,auto& b){return a.first<b.first;});
  const void* last=nullptr;
  for(auto& q:fresh){auto& m=meshes[q.second->key];if(m.ready||m.bad)continue;if(made>=96||!grow(cmd,*q.second,m,s,scr,upl)){waiting++;if(made>=96)continue;}else made++;last=&m;}
  if(made){auto b=settle();cmd->ResourceBarrier(1,&b);}
  builds+=made;
  // What was drawn now, and what stood still when it was last seen and cannot be seen now: behind the camera, past a corner.
  // Keep only the first draw per instance in each frame. A new element
  // can have stamp zero even when the 32-bit frame number wraps to zero.
  for(auto& w:wants){
   const uint64_t id=place(w);
   auto found=kept.try_emplace(id);
   auto& k=found.first->second;
   if(!found.second&&k.seen==frame)continue;
   if(!k.seen){k.key=w.key;k.w=w.w;k.still=0;k.limb=w.key.bone!=~0u;}
   k.glow=w.glow;k.dim=w.dim;k.paint=w.paint;k.look=w.look;k.seen=frame;k.still++;
  }
  // Cull and emit in the map's original iteration order. Even after the
  // instance cap, continue stale-object cleanup and mesh lifetime tracking.
  UINT n=0;triangles=0;signs.clear();auto* o=instAt[s];
  for(auto it=kept.begin();it!=kept.end();){
   auto& k=*it;
   auto& e=k.second;
   if(n>=MOST&&e.seen==frame){++it;continue;}
   auto m=meshes.find(e.key);
   if(e.seen!=frame){
    // The game leaves a far house out for a picture or two and draws it again. Its shadow must not blink with it, and it must be able to come to rest.
    if(!e.limb&&frame-e.seen<=4&&m!=meshes.end()&&m->second.ready){m->second.used=frame;if(e.still<20){++it;continue;}}else{
    const float x=e.w.m[3]-f.eye[0],y=e.w.m[7]-f.eye[1];
    if(m==meshes.end()||!m->second.ready||e.limb||e.still<20||x*x+y*y>REACH*REACH||
       (frame-e.seen>3&&inView(f,m->second,e.w))){it=kept.erase(it);continue;}
    m->second.used=frame;}
   }
   ++it;
   if(n>=MOST||m==meshes.end()||!m->second.ready)continue;
   if(k.second.dim>=0)k.second.glow=k.second.seen==frame?shining(m->second,k.second.w,dims[k.second.dim]):0;
   D3D12_RAYTRACING_INSTANCE_DESC q;memcpy(q.Transform,k.second.w.m,48);q.InstanceID=k.second.paint&0xffffff;
   // Both glow producers store RGB888. Hit records reserve bit 23 for separate lights.
   // Keep the seven high blue bits for unpackGlow, including a nonzero code for B=1.
   const UINT sourceGlow=k.second.glow,blue8=(sourceGlow>>16)&255u;
   UINT g=(sourceGlow&65535u)|(((blue8>>1)+UINT(blue8==1u))<<16);
   if(k.second.dim>=0){if(k.second.glow)g|=0x800000;}else if(k.second.glow&&m->second.far_*size(k.second.w)<7&&signs.size()<96){signs.push_back(sign(m->second,k.second.w,k.second.glow));g|=0x800000;}q.InstanceMask=255;q.InstanceContributionToHitGroupIndex=g;Thing look_=k.second.look;look_.corners=m->second.corners;if(look_.corners==~0u||!look.current(look_))look_.tex=0xffffffff;look.things(s)[n]=look_;
   q.Flags=D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE|((look_.tex>>16)!=0xffff?D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_NON_OPAQUE:0);
   q.AccelerationStructure=pool[m->second.chunk].mem->GetGPUVirtualAddress()+m->second.at;memcpy(&o[n++],&q,sizeof q);triangles+=m->second.tris;}
  look.build(cmd,s);instances=n;wants.clear();poses.clear();dims.clear();sweep();
  if(!n)return 0;
  D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC t{};t.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;t.Inputs.NumDescs=n;t.Inputs.Flags=TOP;t.Inputs.InstanceDescs=inst[s]->GetGPUVirtualAddress();
  t.DestAccelerationStructureData=top[s]->GetGPUVirtualAddress();t.ScratchAccelerationStructureData=scratch[s]->GetGPUVirtualAddress();
  cmd->BuildRaytracingAccelerationStructure(&t,0,nullptr);auto b=settle(top[s].Get());cmd->ResourceBarrier(1,&b);
  return top[s]->GetGPUVirtualAddress();
 }
 std::vector<Light> signs;      // small things that glow, each a lamp
 UINT instances=0,waiting=0,builds=0;UINT64 triangles=0,memory=0;
private:
 static constexpr UINT MOST=16384;static constexpr UINT64 SCRATCH=48u<<20,UPLOAD=24u<<20,CHUNK=32u<<20;static constexpr float REACH=170;
 static constexpr auto TOP=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
 struct Chunk {ComPtr<ID3D12Resource> mem;UINT64 used=0;};
 struct Trash {UINT when,chunk;UINT64 at,size;UINT corners=~0u,cornerBytes=0;};
 ID3D12Device5* d=nullptr;std::vector<Chunk> pool;std::map<UINT64,std::vector<std::pair<UINT,UINT64>>> holes;std::vector<Trash> bin;
 ComPtr<ID3D12Resource> scratch[FLIGHT],up[FLIGHT],inst[FLIGHT],top[FLIGHT];unsigned char* upAt[FLIGHT]{};D3D12_RAYTRACING_INSTANCE_DESC* instAt[FLIGHT]{};UINT64 topScratch=0;
 std::unordered_map<const void*,Mirror> mirrors;std::unordered_map<const void*,Element> layouts;std::unordered_map<Key,Mesh,KeyHash> meshes;std::unordered_map<uint64_t,Kept> kept;
 std::vector<Want> wants,parts;std::vector<Rows> poses;std::unordered_map<Key,Cut,KeyHash> cuts;
 std::vector<std::array<float,LAMPS>> dims;float dimmer[LAMPS]{};static constexpr UINT PALETTE=144;UINT high=0;
 const void *sVb=nullptr,*sIb=nullptr;UINT sOff=0,sStride=0;const Element* sEl=nullptr;float world[4][4]{},bone[PALETTE][4]{};
 static UINT owner(const unsigned char* v,UINT where){const unsigned char *b=v+(where&0xffff),*q=v+(where>>16);int k=0;for(int i=1;i<4;i++)if(q[i]>q[k])k=i;return b[k];}
 // One want per bone that really holds something, each with the place of that bone.
 void pieces(){
  parts.clear();
  for(auto& w:wants)if(w.bones>=0){
   const auto v=mirrors.find(w.key.v),i=mirrors.find(w.key.i);if(v==mirrors.end()||i==mirrors.end()||v->second.lively||i->second.lively)continue;
   Cut& c=cuts[w.key];
   if(c.vv!=v->second.version||c.iv!=i->second.version){
    c.vv=v->second.version;c.iv=i->second.version;c.bones.clear();bool has[256]{};const INT64 first=INT64(INT(w.key.base))+w.min;
    const Look b(w.key.v,v->second);if(b.at&&first>=0&&w.key.offset+(UINT64(first)+w.verts)*w.key.stride<=b.size)
     for(UINT k=0;k<w.verts;k++)has[owner(b.at+w.key.offset+size_t(first+k)*w.key.stride,w.key.pad)]=true;
    for(int k=0;k<256;k++)if(has[k])c.bones.push_back((unsigned char)k);}
   for(unsigned char b:c.bones)if(b<w.have){Want p=w;p.key.bone=b;p.bones=-1;const Rows& o=poses[w.bones+b];
    for(int q=0;q<3;q++)for(int k=0;k<4;k++){float s=0;for(int j=0;j<3;j++)s+=w.w.m[q*4+j]*o.m[j*4+k];p.w.m[q*4+k]=s+(k==3?w.w.m[q*4+3]:0);}
    bool ok=true;for(float q:p.w.m)if(!std::isfinite(q)||std::fabs(q)>20000)ok=false;if(ok)parts.push_back(p);}
  }
  wants.erase(std::remove_if(wants.begin(),wants.end(),[](const Want& w){return w.bones>=0;}),wants.end());wants.insert(wants.end(),parts.begin(),parts.end());
 }
 static float size(const Rows& w){return std::sqrt(w.m[0]*w.m[0]+w.m[4]*w.m[4]+w.m[8]*w.m[8]);}
 static Light sign(const Mesh& m,const Rows& w,UINT g){
  Light l{};for(int k=0;k<3;k++)l.p[k]=w.m[k*4]*m.mid[0]+w.m[k*4+1]*m.mid[1]+w.m[k*4+2]*m.mid[2]+w.m[k*4+3];
  const float s=m.far_*size(w),area=std::min(3.f,.25f*s*s);l.size=std::max(.05f,s*.3f);l.range=std::min(22.f,5+4*std::sqrt(area));l.extra=1;
  for(int k=0;k<3;k++){const float c=((g>>(8*k))&255)/255.f;l.c[k]=c*c*8*std::min(1.f,.22f*area+.05f);}return l;}
 // The lamps of a car that are lit now, each a light of its own; gives back what the whole looks like in a mirror.
 UINT shining(const Mesh& m,const Rows& w,const std::array<float,LAMPS>& on){
  float all[3]{};for(auto& a:m.lamps){const float s=on[a.which];if(s<.04f)continue;
   for(int k=0;k<3;k++)all[k]+=a.c[k]*s*a.share*2;if(signs.size()>=96)continue;
   Light l{};for(int k=0;k<3;k++)l.p[k]=w.m[k*4]*a.mid[0]+w.m[k*4+1]*a.mid[1]+w.m[k*4+2]*a.mid[2]+w.m[k*4+3];
   l.size=std::min(.3f,std::max(.04f,a.far_*.4f));l.range=7;l.extra=1;for(int k=0;k<3;k++)l.c[k]=a.c[k]*std::min(s,1.5f)*.10f;signs.push_back(l);}
  UINT g=0;for(int k=0;k<3;k++)g|=UINT(std::min(255.f,255*std::sqrt(all[k]/8)))<<(8*k);return g;}
 static UINT64 align(UINT64 v,UINT64 a=256){return (v+a-1)&~(a-1);}
 static uint64_t place(const Want& w){uint64_t h=KeyHash{}(w.key);for(float q:w.w.m){h^=uint64_t(int64_t(std::lround(q*100)));h*=1099511628211ull;h^=h>>31;}return h;}
 static bool inView(const FrameInfo& f,const Mesh& m,const Rows& w){      // only if all of it is well inside
  float p[3];for(int k=0;k<3;k++)p[k]=w.m[k*4]*m.mid[0]+w.m[k*4+1]*m.mid[1]+w.m[k*4+2]*m.mid[2]+w.m[k*4+3];const float* v=f.viewProj;
  const float x=p[0]*v[0]+p[1]*v[4]+p[2]*v[8]+v[12],y=p[0]*v[1]+p[1]*v[5]+p[2]*v[9]+v[13],z=p[0]*v[3]+p[1]*v[7]+p[2]*v[11]+v[15];
  return z>m.far_*.5f+1&&std::fabs(x)<z*.8f&&std::fabs(y)<z*.8f;}
 bool store(UINT64 n,Mesh& m){
  n=align(n,4096);auto h=holes.find(n);if(h!=holes.end()&&!h->second.empty()){m.chunk=h->second.back().first;m.at=h->second.back().second;h->second.pop_back();m.size=n;return true;}
  if(pool.empty()||pool.back().used+n>CHUNK){if(n>CHUNK||memory+CHUNK>(UINT64(1200)<<20))return false;Chunk c;if(!buffer(d,CHUNK,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,true,c.mem))return false;memory+=CHUNK;pool.push_back(std::move(c));}
  m.chunk=(UINT)pool.size()-1;m.at=pool.back().used;m.size=n;pool.back().used+=n;return true;
 }
 // false = not now. A mesh that can never be built is marked bad.
 bool grow(ID3D12GraphicsCommandList4* cmd,const Want& w,Mesh& m,UINT s,UINT64& scr,UINT64& upl){
  const Mirror &v=mirrors[w.key.v],&i=mirrors[w.key.i];m.vv=v.version;m.iv=i.version;const Look vbuf(w.key.v,v),ibuf(w.key.i,i);if(!vbuf.at||!ibuf.at){m.bad=true;return false;}
  const bool strip=w.key.count>>31,limb=w.key.bone!=~0u;const UINT prims=w.key.count&0x7fffffff,stride=w.key.stride,wide=i.wide?4:2,n=strip?prims+2:prims*3;
  if(!stride||w.verts>1000000||(UINT64(w.key.at)+n)*wide>ibuf.size){m.bad=true;return false;}
  const UINT64 need=align(UINT64(w.verts)*12,16)+UINT64(prims)*3*wide+64+UINT64(prims)*Surface::CORNER;if(need>UPLOAD){m.bad=true;return false;}if(upl+need>UPLOAD)return false;
  const INT64 first=INT64(INT(w.key.base))+w.min;if(first<0||w.key.offset+(UINT64(first)+w.verts)*stride>vbuf.size+stride-std::min<UINT>(stride,w.key.pos+12)){m.bad=true;return false;}
  if(craft.size()<need)craft.resize(need);unsigned char* to=craft.data();const unsigned char* from=vbuf.at+w.key.offset+first*stride+w.key.pos;float lo[3]={1e9f,1e9f,1e9f},hi[3]={-1e9f,-1e9f,-1e9f};
  for(UINT k=0;k<w.verts;k++){float p[3];memcpy(p,from+size_t(k)*stride,12);for(int c=0;c<3;c++){if(!(std::fabs(p[c])<30000)){m.bad=true;return false;}lo[c]=std::min(lo[c],p[c]);hi[c]=std::max(hi[c],p[c]);}memcpy(to+size_t(k)*12,p,12);}
  const UINT64 at=align(UINT64(w.verts)*12,16);unsigned char* ix=to+at;UINT out=0;
  auto read=[&](UINT k)->UINT{const unsigned char* q=ibuf.at+size_t(w.key.at+k)*wide;UINT r=0;memcpy(&r,q,wide);return r-w.min;};
  const unsigned char* vb=vbuf.at+w.key.offset+first*stride;
  auto put=[&](UINT a,UINT b,UINT c){if(a>=w.verts||b>=w.verts||c>=w.verts||a==b||b==c||a==c)return;if(limb){const UINT p=owner(vb+size_t(a)*stride,w.key.pad),q=owner(vb+size_t(b)*stride,w.key.pad),r=owner(vb+size_t(c)*stride,w.key.pad);if((q==r?q:p)!=w.key.bone)return;}if(wide==2){const unsigned short t[3]={(unsigned short)a,(unsigned short)b,(unsigned short)c};memcpy(ix+out*2,t,6);}else{const UINT t[3]={a,b,c};memcpy(ix+out*4,t,12);}out+=3;};
  if(strip)for(UINT k=0;k<prims;k++)put(read(k),read(k+1+(k&1)),read(k+2-(k&1)));else for(UINT k=0;k<prims;k++)put(read(k*3),read(k*3+1),read(k*3+2));
  if(!out){m.bad=true;m.none=limb;return false;}const UINT64 cornerAt=(at+UINT64(out)*wide+3)&~3ull;const UINT cornerBytes=out/3*Surface::CORNER;
  {auto corner=[&](UINT k){UINT r=0;memcpy(&r,ix+size_t(k)*wide,wide);return r;};unsigned char* c=to+cornerAt;const bool uv=w.uv!=~0u&&w.uv+(w.thin?4:8)<=stride,turned=w.normal!=~0u&&w.normal+12<=stride;
   for(UINT k=0;k<out;k+=3,c+=Surface::CORNER){const UINT t[3]={corner(k),corner(k+1),corner(k+2)};float p[3][3],a[2][3],u[3][2]{},n[3];for(int j=0;j<3;j++)memcpy(p[j],to+size_t(t[j])*12,12);for(int q=0;q<3;q++){a[0][q]=p[1][q]-p[0][q];a[1][q]=p[2][q]-p[0][q];}
    n[0]=a[0][1]*a[1][2]-a[0][2]*a[1][1];n[1]=a[0][2]*a[1][0]-a[0][0]*a[1][2];n[2]=a[0][0]*a[1][1]-a[0][1]*a[1][0];const float area=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    if(uv)for(int j=0;j<3;j++){const unsigned char* q=vb+size_t(t[j])*stride+w.uv;if(w.thin){UINT16 h[2];memcpy(h,q,4);for(int e=0;e<2;e++)u[j][e]=DirectX::PackedVector::XMConvertHalfToFloat(h[e]);}else memcpy(u[j],q,8);for(float& e:u[j])if(!(std::fabs(e)<4000))e=0;}
    for(int e=0;e<2;e++){const float f=std::floor(std::min(u[0][e],std::min(u[1][e],u[2][e])));for(auto& q:u)q[e]-=f;}
    UINT16 h[6];for(int j=0;j<6;j++)h[j]=DirectX::PackedVector::XMConvertFloatToHalf(u[j/2][j&1]);memcpy(c,h,12);
    for(int j=0;j<3;j++){float v[3]={n[0],n[1],n[2]};if(turned){float q[3];memcpy(q,vb+size_t(t[j])*stride+w.normal,12);const float s_=q[0]*q[0]+q[1]*q[1]+q[2]*q[2];if(s_>.5f&&s_<2)memcpy(v,q,12);}
     const float s_=std::fabs(v[0])+std::fabs(v[1])+std::fabs(v[2])+1e-20f;float x=v[0]/s_,y=v[1]/s_;if(v[2]<0){const float X=(1-std::fabs(y))*(x<0?-1:1),Y=(1-std::fabs(x))*(y<0?-1:1);x=X;y=Y;}c[12+j*2]=(unsigned char)(signed char)std::lround(x*127);c[13+j*2]=(unsigned char)(signed char)std::lround(y*127);}
    const float e=std::fabs((u[1][0]-u[0][0])*(u[2][1]-u[0][1])-(u[2][0]-u[0][0])*(u[1][1]-u[0][1])),dense=uv&&area>1e-12f?std::min(1000.f,std::sqrt(e/area)):0;const UINT16 k_=DirectX::PackedVector::XMConvertFloatToHalf(dense);memcpy(c+18,&k_,2);}}
  memcpy(upAt[s]+upl,to,size_t(cornerAt+cornerBytes));
  D3D12_RAYTRACING_GEOMETRY_DESC g{};g.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;g.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;const UINT64 gpu=up[s]->GetGPUVirtualAddress()+upl;
  g.Triangles.VertexBuffer={gpu,12};g.Triangles.VertexCount=w.verts;g.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;g.Triangles.IndexBuffer=gpu+at;g.Triangles.IndexCount=out;g.Triangles.IndexFormat=wide==2?DXGI_FORMAT_R16_UINT:DXGI_FORMAT_R32_UINT;
  D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC b{};b.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;b.Inputs.NumDescs=1;b.Inputs.pGeometryDescs=&g;b.Inputs.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
  D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO p{};d->GetRaytracingAccelerationStructurePrebuildInfo(&b.Inputs,&p);
  if(p.ScratchDataSizeInBytes>SCRATCH-topScratch){m.bad=true;return false;}if(scr+p.ScratchDataSizeInBytes>SCRATCH||!store(p.ResultDataMaxSizeInBytes,m))return false;
  b.DestAccelerationStructureData=pool[m.chunk].mem->GetGPUVirtualAddress()+m.at;b.ScratchAccelerationStructureData=scratch[s]->GetGPUVirtualAddress()+scr;
  cmd->BuildRaytracingAccelerationStructure(&b,0,nullptr);m.corners=look.room(cornerBytes);m.cornerBytes=cornerBytes;if(m.corners!=~0u)look.lay(cmd,m.corners,up[s].Get(),upl+cornerAt,cornerBytes);scr=align(scr+p.ScratchDataSizeInBytes);upl=align(upl+need);
  m.lamps.clear();if(w.hue!=~0u&&w.hue+4<=stride){      // where each lamp of the car is
   struct Sum {float p[3]{},lo[3]{1e9f,1e9f,1e9f},hi[3]{-1e9f,-1e9f,-1e9f},c[3]{},a=0;} sum[LAMPS];float all=0;
   auto corner=[&](UINT k){UINT r=0;memcpy(&r,ix+size_t(k)*wide,wide);return r;};
   for(UINT k=0;k+2<out;k+=3){const UINT t[3]={corner(k),corner(k+1),corner(k+2)};const float *a=(const float*)(to+size_t(t[0])*12),*b_=(const float*)(to+size_t(t[1])*12),*c=(const float*)(to+size_t(t[2])*12);
    const unsigned char* h=vb+size_t(t[0])*stride+w.hue;const UINT n_=h[3];if(n_>=LAMPS)continue;float u[3],v_[3];for(int q=0;q<3;q++){u[q]=b_[q]-a[q];v_[q]=c[q]-a[q];}
    const float x=u[1]*v_[2]-u[2]*v_[1],y=u[2]*v_[0]-u[0]*v_[2],z=u[0]*v_[1]-u[1]*v_[0],area=std::sqrt(x*x+y*y+z*z)*.5f;if(!(area>0))continue;Sum& s_=sum[n_];s_.a+=area;all+=area;
    for(int q=0;q<3;q++){s_.p[q]+=area*(a[q]+b_[q]+c[q])/3;s_.c[q]+=area*h[2-q]/255.f;s_.lo[q]=std::min(s_.lo[q],std::min(a[q],std::min(b_[q],c[q])));s_.hi[q]=std::max(s_.hi[q],std::max(a[q],std::max(b_[q],c[q])));}}
   for(UINT k=0;k<LAMPS;k++)if(sum[k].a>1e-5f){Lamp a;a.which=k;a.share=sum[k].a/all;float e=0;for(int q=0;q<3;q++){a.mid[q]=sum[k].p[q]/sum[k].a;e+=(sum[k].hi[q]-sum[k].lo[q])*(sum[k].hi[q]-sum[k].lo[q]);}a.far_=std::sqrt(e);
    // A little in front of its glass. At the back red, in front warm white, as far as its own colour does not say more.
    const float side=a.mid[1]<0?-1.f:1.f;const float front[3]={1,.84f,.62f},back[3]={1,.045f,.02f};for(int q=0;q<3;q++)a.c[q]=(side<0?back:front)[q]*sum[k].c[q]/sum[k].a;a.mid[1]+=side*.08f;m.lamps.push_back(a);
#ifdef IV6_RAYS_LIVE
    if(log&&told<60){told++;fprintf(log,"lamp %u: at %.2f %.2f %.2f size %.2f own colour %.2f %.2f %.2f now %.2f\n",k,a.mid[0],a.mid[1],a.mid[2],a.far_,sum[k].c[0]/sum[k].a,sum[k].c[1]/sum[k].a,sum[k].c[2]/sum[k].a,w.dim>=0?dims[w.dim][k]:-1);}
#endif
   }}
  m.tris=out/3;m.ready=true;float q=0;for(int c=0;c<3;c++){m.mid[c]=(lo[c]+hi[c])*.5f;q+=(hi[c]-lo[c])*(hi[c]-lo[c]);}m.far_=std::sqrt(q);return true;
 }
 int told=0;std::vector<unsigned char> craft;
 void sweep(){
  for(size_t k=0;k<bin.size();)if(frame-bin[k].when>FLIGHT+1){holes[bin[k].size].push_back({bin[k].chunk,bin[k].at});look.back(bin[k].corners,bin[k].cornerBytes);bin[k]=bin.back();bin.pop_back();}else k++;
  if(frame%64)return;const UINT age=memory>(UINT64(800)<<20)?300:3600;
  for(auto m=meshes.begin();m!=meshes.end();)if(frame-m->second.used>age){if(m->second.size)bin.push_back({frame,m->second.chunk,m->second.at,m->second.size,m->second.corners,m->second.cornerBytes});m=meshes.erase(m);}else ++m;
 }
};
}
