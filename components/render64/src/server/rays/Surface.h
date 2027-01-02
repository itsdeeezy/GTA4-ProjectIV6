#pragma once
// What the things in the ray scene look like: a small copy of the picture on each (at most 256 x 256, packed as the game packs it), its holes,
// and for every triangle where on the picture it lies and which way its corners face. Read from the running game, nothing is stored or shipped.
#include "Common.h"
#include <d3d9.h>
#include <DirectXPackedVector.h>
namespace iv6rt {
struct Thing {UINT corners=~0u,tex=0xffffffff,tint=0xffffff,scale=0;};      // one for each instance: where its triangles begin, its picture | its holes << 16, a colour over it, the picture's own size (two powers of two)
class Surface {
public:
 static constexpr UINT SIDE=256,MIPS=5,MOST=2048,HOLES=384,THINGS=16384,CORNER=20;static constexpr UINT64 ROOM=112u<<20,UPLOAD=3u<<20;
 struct Slot {UINT at=0xffff,cut=0xffff,scale=0,used=0;};
 FILE* log=nullptr;UINT frame=0,held=0,holed=0;
 bool init(ID3D12Device* dev,FILE* f){
  d=dev;log=f;auto array=[&](DXGI_FORMAT k,UINT n,ComPtr<ID3D12Resource>& to){D3D12_HEAP_PROPERTIES p{};p.Type=D3D12_HEAP_TYPE_DEFAULT;D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;r.Width=r.Height=SIDE;r.DepthOrArraySize=(UINT16)n;r.MipLevels=MIPS;r.Format=k;r.SampleDesc.Count=1;
   return SUCCEEDED(d->CreateCommittedResource(&p,D3D12_HEAP_FLAG_NONE,&r,READ,nullptr,IID_PPV_ARGS(&to)));};
  if(!array(DXGI_FORMAT_BC1_UNORM,MOST,pictures)||!array(DXGI_FORMAT_BC4_UNORM,HOLES,cuts)||!buffer(d,ROOM,D3D12_HEAP_TYPE_DEFAULT,READ,false,corners))return false;
  for(UINT i=0;i<FLIGHT;i++)if(!buffer(d,UPLOAD,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,up[i])||FAILED(up[i]->Map(0,nullptr,(void**)&upAt[i]))||!buffer(d,sizeof(Thing)*THINGS,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,rows[i])||FAILED(rows[i]->Map(0,nullptr,(void**)&rowAt[i])))return false;
  free.clear();freeCut.clear();for(UINT i=MOST;i--;)free.push_back(i);for(UINT i=HOLES;i--;)freeCut.push_back(i);return true;}
 void close(){sent.clear();sentBytes=0;pictures.Reset();cuts.Reset();corners.Reset();for(auto& q:up)q.Reset();for(auto& q:rows)q.Reset();slots.clear();jobs.clear();gaps.clear();end=0;d=nullptr;frame=0;held=holed=0;}
 void gone(const void* t){const auto e=sent.find(t);if(e!=sent.end()){for(auto& l:e->second.level)sentBytes-=l.bits.size();sent.erase(e);}const auto k=slots.find(t);if(k==slots.end())return;drop(k->second);slots.erase(k);}
 // A picture that lives on the card only cannot be read back: what was sent there is kept small, as it came.
 struct Level {UINT w=0,h=0,pitch=0;std::vector<unsigned char> bits;};struct Sent {D3DFORMAT f=D3DFMT_UNKNOWN;std::vector<Level> level;};std::unordered_map<const void*,Sent> sent;size_t sentBytes=0;UINT why[8]{};
 void arrived(IDirect3DBaseTexture9* from,IDirect3DBaseTexture9* to){
  if(!from||!to||from->GetType()!=D3DRTYPE_TEXTURE||to->GetType()!=D3DRTYPE_TEXTURE)return;auto *s=(IDirect3DTexture9*)from;auto* t=(IDirect3DTexture9*)to;D3DSURFACE_DESC a{};if(FAILED(t->GetLevelDesc(0,&a))||a.Pool!=D3DPOOL_DEFAULT||(a.Usage&(D3DUSAGE_RENDERTARGET|D3DUSAGE_DEPTHSTENCIL|D3DUSAGE_DYNAMIC))||!packed(a.Format))return;
  gone(to);if(sentBytes>(400u<<20))return;Sent q;q.f=a.Format;const UINT n=std::min(s->GetLevelCount(),t->GetLevelCount());
  for(UINT l=0;l<n&&q.level.size()<MIPS;l++){D3DSURFACE_DESC b{};D3DLOCKED_RECT r{};if(FAILED(s->GetLevelDesc(l,&b))||b.Format!=a.Format)return;if((b.Width>SIDE||b.Height>SIDE)&&l+1<n)continue;if(FAILED(s->LockRect(l,&r,nullptr,D3DLOCK_READONLY))){why[5]++;return;}keep(q,b,r);s->UnlockRect(l);}
  for(auto& l:q.level)sentBytes+=l.bits.size();sent[to]=std::move(q);why[6]++;}
 // The picture of a draw, at once if it is known. A few new ones are read each picture, the rest waits.
 const Slot& of(IDirect3DBaseTexture9* t,bool cut){
  static const Slot none;if(!d||!t)return none;auto k=slots.find(t);
  if(k!=slots.end()&&!(cut&&k->second.cut==0xffff&&k->second.at!=0xffff&&k->second.used!=~0u&&!k->second.asked)){k->second.used=frame;return k->second;}
  if(jobs.size()>=10)return k!=slots.end()?k->second:none;if(k!=slots.end()){drop(k->second);slots.erase(k);}
  Known s;s.used=frame;s.asked=cut;read(t,cut,s);return slots[t]=s;}
 // A slice may be recycled while off-camera instances are still kept.
 // The two 4-bit dimension fields are the only scale bits consumed by Light.hlsl.
 UINT epochs[MOST]{};
 bool current(const Thing& t)const noexcept{
  const UINT slice=t.tex&65535u;
  return slice<MOST && (t.scale&0xffffff00u)==epochs[slice];
 }
 Thing* things(UINT s){return rowAt[s];}
 // Room for the corners of a mesh, in the same few sizes again and again.
 UINT room(UINT64 n){n=(n+1023)&~1023ull;auto g=gaps.find(n);if(g!=gaps.end()&&!g->second.empty()){const UINT r=g->second.back();g->second.pop_back();return r;}if(end+n>ROOM)return ~0u;const UINT r=UINT(end);end+=n;return r;}
 void back(UINT at,UINT64 n){if(at!=~0u)gaps[(n+1023)&~1023ull].push_back(at);}
 void lay(ID3D12GraphicsCommandList* cmd,UINT at,ID3D12Resource* from,UINT64 off,UINT64 n){if(!laying){auto b=turn(corners.Get(),READ,D3D12_RESOURCE_STATE_COPY_DEST);cmd->ResourceBarrier(1,&b);laying=true;}cmd->CopyBufferRegion(corners.Get(),at,from,off,n);}
 void build(ID3D12GraphicsCommandList* cmd,UINT s){
  ++frame;if(laying){auto b=turn(corners.Get(),D3D12_RESOURCE_STATE_COPY_DEST,READ);cmd->ResourceBarrier(1,&b);laying=false;}
  if(!jobs.empty()){D3D12_RESOURCE_BARRIER b[2]={turn(pictures.Get(),READ,D3D12_RESOURCE_STATE_COPY_DEST),turn(cuts.Get(),READ,D3D12_RESOURCE_STATE_COPY_DEST)};cmd->ResourceBarrier(2,b);UINT64 at=0;
   auto put=[&](ID3D12Resource* to,DXGI_FORMAT f,UINT slice,const std::vector<unsigned char>& v){size_t from=0;for(UINT m=0;m<MIPS;m++){const UINT side=SIDE>>m,row=side/4*8,pitch=(row+255)&~255u,n=side/4;at=(at+511)&~511ull;if(at+UINT64(pitch)*n>UPLOAD)return;for(UINT y=0;y<n;y++)memcpy(upAt[s]+at+y*pitch,v.data()+from+y*row,row);from+=size_t(row)*n;
     D3D12_TEXTURE_COPY_LOCATION a{},b{};a.pResource=to;a.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;a.SubresourceIndex=m+slice*MIPS;b.pResource=up[s].Get();b.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;b.PlacedFootprint.Offset=at;b.PlacedFootprint.Footprint={f,side,side,1,pitch};cmd->CopyTextureRegion(&a,0,0,0,&b,nullptr);at+=UINT64(pitch)*n;}};
   for(auto& j:jobs){put(pictures.Get(),DXGI_FORMAT_BC1_UNORM,j.at,j.colour);if(j.cut!=0xffff)put(cuts.Get(),DXGI_FORMAT_BC4_UNORM,j.cut,j.hole);}
   for(auto& q:b)std::swap(q.Transition.StateBefore,q.Transition.StateAfter);cmd->ResourceBarrier(2,b);jobs.clear();}
  // What has not been drawn for long makes room.
  if(frame%64==0&&(free.size()<200||freeCut.size()<40))for(auto k=slots.begin();k!=slots.end();)if(frame-k->second.used>900){drop(k->second);k=slots.erase(k);}else ++k;
  held=MOST-UINT(free.size());holed=HOLES-UINT(freeCut.size());}
 ComPtr<ID3D12Resource> pictures,cuts,corners,rows[FLIGHT];UINT64 end=0;
private:
 static constexpr auto READ=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
 struct Known:Slot {bool asked=false;};struct Job {UINT at,cut;std::vector<unsigned char> colour,hole;};
 ID3D12Device* d=nullptr;ComPtr<ID3D12Resource> up[FLIGHT];unsigned char* upAt[FLIGHT]{};Thing* rowAt[FLIGHT]{};bool laying=false;
 std::unordered_map<const void*,Known> slots;std::vector<UINT> free,freeCut;std::vector<Job> jobs;std::map<UINT64,std::vector<UINT>> gaps;
 void drop(const Known& s){if(s.at!=0xffff){epochs[s.at]+=256u;free.push_back(s.at);}if(s.cut!=0xffff)freeCut.push_back(s.cut);jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[&](const Job& j){return j.at==s.at;}),jobs.end());}
 static bool packed(D3DFORMAT f){return f==D3DFMT_DXT1||f==D3DFMT_DXT3||f==D3DFMT_DXT5||f==D3DFMT_A8R8G8B8||f==D3DFMT_X8R8G8B8;}
 static void keep(Sent& q,const D3DSURFACE_DESC& b,const D3DLOCKED_RECT& r){const bool raw=b.Format==D3DFMT_A8R8G8B8||b.Format==D3DFMT_X8R8G8B8;const UINT row=raw?b.Width*4:std::max(1u,(b.Width+3)/4)*(b.Format==D3DFMT_DXT1?8:16),n=raw?b.Height:std::max(1u,(b.Height+3)/4);Level l;l.w=b.Width;l.h=b.Height;l.pitch=row;l.bits.resize(size_t(row)*n);for(UINT y=0;y<n;y++)memcpy(l.bits.data()+size_t(y)*row,(const unsigned char*)r.pBits+size_t(y)*r.Pitch,row);q.level.push_back(std::move(l));}
 static UINT power(UINT v){UINT n=0;while((1u<<n)<v)n++;return (1u<<n)==v?n:99;}
 void read(IDirect3DBaseTexture9* t,bool cut,Known& s){
  if(free.empty()||t->GetType()!=D3DRTYPE_TEXTURE){why[0]++;return;}auto* q=(IDirect3DTexture9*)t;D3DSURFACE_DESC a{};Sent mine;const Sent* S=nullptr;q->GetLevelDesc(0,&a);
  if(a.Pool==D3DPOOL_DEFAULT){const auto e=sent.find(t);if(e==sent.end()){why[1]++;return;}S=&e->second;}
  else {if(!packed(a.Format)){why[2]++;return;}mine.f=a.Format;const UINT n=q->GetLevelCount();for(UINT i=0;i<n&&mine.level.size()<MIPS;i++){D3DSURFACE_DESC b{};D3DLOCKED_RECT r{};if(FAILED(q->GetLevelDesc(i,&b)))break;if((b.Width>SIDE||b.Height>SIDE)&&i+1<n)continue;if(FAILED(q->LockRect(i,&r,nullptr,D3DLOCK_READONLY))){why[3]++;break;}keep(mine,b,r);q->UnlockRect(i);}S=&mine;}
  if(S->level.empty())return;a.Format=S->f;a.Width=S->level[0].w;a.Height=S->level[0].h;const UINT levels=UINT(S->level.size()),l=0;
  if(a.Width>SIDE||a.Height>SIDE||a.Width<4||a.Height<4){why[4]++;return;}const UINT pw=power(a.Width),ph=power(a.Height);if(pw>8||ph>8){why[4]++;return;}
  const bool one=a.Format==D3DFMT_DXT1,three=a.Format==D3DFMT_DXT3,five=a.Format==D3DFMT_DXT5,raw=a.Format==D3DFMT_A8R8G8B8||a.Format==D3DFMT_X8R8G8B8;if(!one&&!three&&!five&&!raw)return;
  Job j;size_t all=0;for(UINT m=0;m<MIPS;m++)all+=size_t(SIDE>>m)*(SIDE>>m)/2;j.colour.resize(all);if(cut)j.hole.resize(all);size_t out=0;bool clear=false;UINT64 mean=0;
  for(UINT m=0;m<MIPS;m++){
   const UINT n=(SIDE>>m)/4;D3DSURFACE_DESC b{};D3DLOCKED_RECT r{};if(l+m<levels){const Level& v=S->level[m];b.Width=v.w;b.Height=v.h;r.Pitch=INT(v.pitch);r.pBits=(void*)v.bits.data();}
   if(l+m>=levels){      // no smaller one there: the mean of the last
    if(!m)return;for(UINT k=0;k<n*n;k++){memcpy(j.colour.data()+out+k*8,&mean,8);if(cut){const UINT64 v=0x00ff;memcpy(j.hole.data()+out+k*8,&v,8);}}out+=size_t(n)*n*8;continue;}
   const UINT bw=std::max(1u,(b.Width+3)/4),bh=std::max(1u,(b.Height+3)/4);std::vector<UINT64> c(size_t(bw)*bh),h(cut?c.size():0);UINT sum[3]{};
   for(UINT y=0;y<bh;y++)for(UINT x=0;x<bw;x++){UINT64 v=0,o=0x00ff;const unsigned char* p=(const unsigned char*)r.pBits+size_t(y)*r.Pitch;      // 0x00ff: first value 255, all sixteen places point to it
     if(raw){unsigned char px[16][4];for(UINT k=0;k<16;k++){const UINT X=std::min(b.Width-1,x*4+(k&3)),Y=std::min(b.Height-1,y*4+(k>>2));memcpy(px[k],(const unsigned char*)r.pBits+size_t(Y)*r.Pitch+X*4,4);if(a.Format==D3DFMT_X8R8G8B8)px[k][3]=255;}v=pack(px);if(cut){UINT64 w=0;for(UINT k=0;k<16;k++)if(px[k][3]<110)w|=1ull<<(3*k);o|=w<<16;}}
     else if(one){memcpy(&v,p+x*8,8);if(cut&&UINT16(v)<=UINT16(v>>16)){UINT64 w=0;for(UINT k=0;k<16;k++)if(((v>>(32+2*k))&3)==3)w|=1ull<<(3*k);o|=w<<16;}}
     else{memcpy(&v,p+x*16+8,8);UINT16 c0=UINT16(v),c1=UINT16(v>>16);UINT i=UINT(v>>32);if(c0<c1){std::swap(c0,c1);i^=0x55555555;}else if(c0==c1)i=0;v=c0|UINT64(c1)<<16|UINT64(i)<<32;
      if(cut){UINT64 e;memcpy(&e,p+x*16,8);if(five)o=e;else{UINT64 w=0;for(UINT k=0;k<16;k++)if(((e>>(4*k))&15)<7)w|=1ull<<(3*k);o|=w<<16;}}}
     if(cut&&!m&&!clear)clear=five?low(o):(o>>16)!=0;
     const UINT16 c0=UINT16(v),c1=UINT16(v>>16);sum[0]+=(c0>>11)+(c1>>11);sum[1]+=((c0>>5)&63)+((c1>>5)&63);sum[2]+=(c0&31)+(c1&31);c[size_t(y)*bw+x]=v;if(cut)h[size_t(y)*bw+x]=o;}
   const UINT N=2*bw*bh;const UINT16 e=UINT16((sum[0]/N)<<11|(sum[1]/N)<<5|sum[2]/N);mean=e|UINT64(e)<<16;
   for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){const size_t k=size_t(y%bh)*bw+x%bw,to=out+(size_t(y)*n+x)*8;memcpy(j.colour.data()+to,&c[k],8);if(cut)memcpy(j.hole.data()+to,&h[k],8);}
   out+=size_t(n)*n*8;}
  s.at=free.back();free.pop_back();s.scale=pw|(ph<<4)|epochs[s.at];j.at=s.at;j.cut=0xffff;if(clear&&!freeCut.empty()){s.cut=freeCut.back();freeCut.pop_back();j.cut=s.cut;}jobs.push_back(std::move(j));}
 // Is any place in this block a hole?
 static bool low(UINT64 b){const int a0=int(b&255),a1=int((b>>8)&255);if(a0>=110&&a1>=110&&a0>a1)return false;for(int k=0;k<16;k++){const int i=int((b>>(16+3*k))&7);const int v=i==0?a0:i==1?a1:a0>a1?((8-i)*a0+(i-1)*a1)/7:i==6?0:i==7?255:((6-i)*a0+(i-1)*a1)/5;if(v<100)return true;}return false;}
 static UINT64 pack(const unsigned char (&p)[16][4]){      // blue, green, red: the two ends of the block's range, and for each place the nearest of four steps between
  int lo[3]={255,255,255},hi[3]={};for(auto& q:p)for(int k=0;k<3;k++){lo[k]=std::min<int>(lo[k],q[k]);hi[k]=std::max<int>(hi[k],q[k]);}auto five=[](const int* v){return UINT16((v[2]>>3)<<11|(v[1]>>2)<<5|v[0]>>3);};const UINT16 a=five(hi),b=five(lo);if(a==b)return a|UINT64(b)<<16;
  int w[3],n=0;for(int k=0;k<3;k++){w[k]=hi[k]-lo[k];n+=w[k]*w[k];}UINT64 v=a|UINT64(b)<<16;static const UINT code[4]={1,3,2,0};for(int i=0;i<16;i++){int t=0;for(int k=0;k<3;k++)t+=(p[i][k]-lo[k])*w[k];v|=UINT64(code[std::min(3,std::max(0,(t*3+n/2)/n))])<<(32+2*i);}return v;}
};
}
