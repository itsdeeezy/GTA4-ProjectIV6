// A finished piece of clothes, or the hands of a head, as one file: VIWinter\heads\wear\<look>.wea, look = picture ^ shape * 9E3779B97F4A7C15, the same name as a finished head's .pic.
// One file for one PIECE of the game with one picture, not for a whole outfit: the game puts outfits together from pieces, a file for every combination would hold every jacket many times.
// Made once on the player's PC (VIHeads.exe, NpcWearBake.h), read bit by bit in the game (NpcWearShow.h). Lab, maker and game share this text. Never shipped: it is made from the game's own mesh.
//   Head | own corners of the game's piece, 32 bytes each, lying on the new cloth (snow) | rest: triangles of the game's piece that stay (hands: teeth, lower neck) |
//   for near and middle: Level, Part.., corners of 60 bytes, indices of 16 bits | for every picture: Pic, bytes
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
namespace NpcWearFile {
constexpr uint32_t MAGIC=0x31414557,VERSION=1;      // "WEA1"
enum{Hands=1,Second=2};      // Hands: goes with a finished head, `rest` is what stays of the game's first head piece. Second: skin in place of the whole second head piece (right hand); each is drawn only with the other, `with`
enum Part_{Cloth_=0,Skin_=1,Nail=2};enum{Colour,Relief,Mask,Gloss,Pics};
// Both the finished head and the hands that go with it list what stays of the game's first piece. Only what BOTH leave may be drawn: the hands of a head whose mouth has been built since then brought the
// game's old strips of teeth back, in front of the new ones (Snow1377)
inline void both(std::vector<uint16_t>& rest,const uint16_t* head,size_t n){auto key=[](const uint16_t* t){return uint64_t(t[0])|uint64_t(t[1])<<16|uint64_t(t[2])<<32;};std::vector<uint64_t> has;has.reserve(n/3);for(size_t i=0;i+2<n;i+=3)has.push_back(key(head+i));std::sort(has.begin(),has.end());size_t to=0;for(size_t i=0;i+2<rest.size();i+=3)if(std::binary_search(has.begin(),has.end(),key(&rest[i]))){for(int k=0;k<3;k++)rest[to+k]=rest[i+k];to+=3;}rest.resize(to);}
struct Head{uint32_t magic=MAGIC,version=VERSION;uint64_t shape=0,look=0;uint32_t flags=0,bones=0,own=0,rest=0;float fuzz[2]={0,0};uint64_t with=0;uint32_t pad[2]={};};static_assert(sizeof(Head)==64,"");
struct Own{float p[3],n[3];uint8_t w[4],b[4];};static_assert(sizeof(Own)==32,"");
struct Level{uint32_t nv=0,ni=0,parts=0,pad=0;};struct Part{uint32_t first=0,count=0,kind=0,top=0;};      // top: highest corner used
struct Pic{uint32_t w=0,h=0,five=0,levels=0,bytes=0;};
struct Mesh{std::vector<uint8_t> v;std::vector<uint16_t> ix;std::vector<Part> part;uint32_t nv()const{return uint32_t(v.size()/60);}};
struct Image{Pic i;std::vector<uint8_t> b;};
struct File{Head h;std::vector<Own> own;std::vector<uint16_t> rest;Mesh mesh[2];Image pic[Pics];};
// every corner must use bones its piece has: a number out of another piece's list reads a foreign matrix and the corner flies away. Unused places get bone 0
inline bool sound(Mesh& m,uint32_t bones){const uint32_t n=m.nv();if(!n||n>65535||m.ix.empty()||m.ix.size()%3)return false;for(uint32_t i=0;i<n;i++){uint8_t* q=&m.v[size_t(i)*60];int s=0;float p[3];memcpy(p,q,12);for(float k:p)if(!(k>-4&&k<4))return false;for(int k=0;k<4;k++){if(!q[12+k])q[16+k]=0;else if(q[16+k]>=bones)return false;s+=q[12+k];}if(s!=255)return false;}
 for(uint16_t i:m.ix)if(i>=n)return false;for(auto& p:m.part){if(size_t(p.first)+p.count>m.ix.size())return false;p.top=0;for(uint32_t k=0;k<p.count;k++)p.top=p.top<m.ix[p.first+k]?m.ix[p.first+k]:p.top;}return true;}
inline bool write(const std::string& name,File& f){for(auto& m:f.mesh)if(!sound(m,f.h.bones))return false;for(auto& o:f.own)for(int k=0;k<4;k++)if(o.w[k]&&o.b[k]>=f.h.bones)return false;f.h.own=uint32_t(f.own.size());f.h.rest=uint32_t(f.rest.size());
 const std::string t=name+".new";FILE* z=fopen(t.c_str(),"wb");if(!z)return false;bool ok=true;auto put=[&](const void* p,size_t n){if(n&&ok)ok=fwrite(p,1,n,z)==n;};put(&f.h,sizeof f.h);put(f.own.data(),f.own.size()*32);put(f.rest.data(),f.rest.size()*2);
 for(auto& m:f.mesh){Level l;l.nv=m.nv();l.ni=uint32_t(m.ix.size());l.parts=uint32_t(m.part.size());put(&l,16);put(m.part.data(),m.part.size()*16);put(m.v.data(),m.v.size());put(m.ix.data(),m.ix.size()*2);}for(auto& p:f.pic){p.i.bytes=uint32_t(p.b.size());put(&p.i,20);put(p.b.data(),p.b.size());}
 if(fclose(z))ok=false;if(ok){remove(name.c_str());ok=!rename(t.c_str(),name.c_str());}if(!ok)remove(t.c_str());return ok;}
// reads in order, piece by piece, so that never more than one picture is in memory
struct Reader{FILE* f=nullptr;Head h;bool ok=false;~Reader(){close();}void close(){if(f)fclose(f);f=nullptr;}bool get(void* p,size_t n){if(n&&ok)ok=f&&fread(p,1,n,f)==n;return ok;}
 bool open(const std::string& n){close();f=fopen(n.c_str(),"rb");ok=f!=nullptr;get(&h,sizeof h);if(ok)ok=h.magic==MAGIC&&h.version==VERSION&&h.bones>0&&h.bones<=48&&h.own<65536&&h.rest<200000&&h.rest%3==0;return ok;}
 bool start(std::vector<Own>& own,std::vector<uint16_t>& rest){if(!ok)return false;own.resize(h.own);rest.resize(h.rest);get(own.data(),own.size()*32);return get(rest.data(),rest.size()*2);}
 bool mesh(Mesh& m){Level l;if(!get(&l,16))return false;if(!l.nv||l.nv>65535||!l.ni||l.ni>400000||l.ni%3||!l.parts||l.parts>64)return ok=false;m.part.resize(l.parts);m.v.resize(size_t(l.nv)*60);m.ix.resize(l.ni);get(m.part.data(),m.part.size()*16);get(m.v.data(),m.v.size());get(m.ix.data(),m.ix.size()*2);return ok=ok&&sound(m,h.bones);}
 bool pic(Image& p){if(!get(&p.i,20))return false;const Pic& i=p.i;if(i.w<4||i.h<4||i.w>4096||i.h>4096||!i.levels||i.levels>13||i.bytes>24000000)return ok=false;size_t n=0;for(uint32_t k=0;k<i.levels;k++){const size_t w=(i.w>>k)?(i.w>>k):1,h_=(i.h>>k)?(i.h>>k):1;n+=((w+3)/4)*((h_+3)/4)*(i.five?16:8);}if(n!=i.bytes)return ok=false;p.b.resize(n);return get(p.b.data(),n);}
};
}
