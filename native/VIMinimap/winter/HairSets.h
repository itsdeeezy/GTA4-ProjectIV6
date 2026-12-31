// The sets of single hairs that Remix gets of one head (HairTubes.h), and the list of those pieces of them nobody can see. The list costs 5 to 15 s of one thread, so it is made once and lies beside the hairs as
// <name>.hid: by VIHeads.exe when it makes the hairs (HairSets::list), by the plug-in if it is missing (NpcRtx.h). Needs no Direct3D and no Remix.
// Every triangle of hair costs Remix about 300 bytes on the card and its share of the time, and most of a head of hair lies under the rest.
#pragma once
#include "HairTubes.h"
#include <array>
#include <map>
#include <cstdio>
namespace HairSets {
constexpr uint32_t Hairs=33000,Rule=1;      // most hairs of a head; Rule: one more whenever build() or find() change, lists of another rule are made anew
constexpr float DEEP=.003f;      // hair that swings keeps what lies up to so far under the uppermost: it comes to light when the locks part
// level 0 all of them on their guides, 1 every fifth (far), 2 half of them, 3 every third. all: hairs in the file for one that was taken; sv, sn: corners of the finished head, 60 bytes each
template<class Mesh,class Corner> static bool build(const Hrs::Ready& r,const std::vector<HairTubes::Chain>& hair,const std::vector<float>& place,float all,const uint8_t* sv,uint32_t sn,Corner corner,HairTubes::Head<Mesh>* level){
 // the skin of the head that lies next to a point: hairs are kept above it
 constexpr float cell=.008f;std::map<std::array<int,3>,std::vector<uint32_t>> skin;auto box=[&](const float* p){return std::array<int,3>{int(floorf(p[0]/cell)),int(floorf(p[1]/cell)),int(floorf(p[2]/cell))};};for(uint32_t i=0;i<sn;i++){float p[3];memcpy(p,&sv[size_t(i)*60],12);skin[box(p)].push_back(i);}
 const std::function<void(float*,float)> over=[&](float* p,float low){const auto b=box(p);float bd=1.5e-4f;int best=-1;for(int x=-1;x<2;x++)for(int y=-1;y<2;y++)for(int z=-1;z<2;z++){const auto q=skin.find({b[0]+x,b[1]+y,b[2]+z});if(q!=skin.end())for(uint32_t i:q->second){float a[3],d=0;memcpy(a,&sv[size_t(i)*60],12);for(int k=0;k<3;k++)d+=(a[k]-p[k])*(a[k]-p[k]);if(d<bd){bd=d;best=int(i);}}}
  if(best<0)return;float a[3],m[3],d=0;memcpy(a,&sv[size_t(best)*60],12);memcpy(m,&sv[size_t(best)*60+20],12);const float l=1/sqrtf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]+1e-12f);for(int k=0;k<3;k++)d+=(p[k]-a[k])*m[k]*l;if(d<low&&d>-.006f)for(int k=0;k<3;k++)p[k]+=m[k]*l*(low-d);};
 // A ribbon turned any way is seen from the edge as often as from the front, one that lies flat needs less width. Near 1.11 and more hairs: 33,000 a third thinner cover what 24,000 did, which looked like wire (24 Dec)
 const int parts=r.guides?std::min(HairTubes::Parts,(r.guides->n+HairTubes::Each-1)/HairTubes::Each):1;static const uint32_t each[4]={1,5,2,3};static const float wide_[4]={1.11f,.95f,1.0f,.95f};
 for(int k=0;k<4;k++)if(!HairTubes::build(r,hair,place,each[k],std::min(3.2f,sqrtf(all*each[k]))*wide_[k],!k||k==2,k?1:std::max(1,parts),corner,level[k],over,k?1.f:0.f,k==1?1u:k==2?1u:2u,.7f))return false;
 return true;
}
// One bit for every piece (two triangles) that stays: three meshes of the first set, then the half set. The third and the far set are too thin for it to pay
struct List{std::vector<uint32_t> bits[4];uint32_t many[4]={};static bool on(const std::vector<uint32_t>& b,size_t i){return b[i>>5]>>(i&31)&1;}};
template<class Mesh> static void sizes(const HairTubes::Head<Mesh>* level,uint32_t* many){for(int k=0;k<4;k++)many[k]=uint32_t((k<3?level[0].m[k]:level[2].m[0]).ix.size()/6);}
// head: triangles of the finished head (or of its coarse mesh), three corners of three floats each
template<class Mesh,class Pos> static void find(const HairTubes::Head<Mesh>* level,Pos pos,const std::vector<float>& head,List& o,float deep=DEEP){
 sizes(level,o.many);const Mesh* a[3]={&level[0].m[0],&level[0].m[1],&level[0].m[2]};const Mesh* b[1]={&level[2].m[0]};const auto n=HairTubes::seen(a,3,pos,head,48,deep);const auto h=HairTubes::seen(b,1,pos,head,48,0.f);
 for(int k=0;k<4;k++){const auto& c=k<3?n[k]:h[0];o.bits[k].assign(c.size()/32+1,0);for(size_t i=0;i<c.size();i++)if(c[i]>=(k<3?1:2))o.bits[k][i>>5]|=1u<<(i&31);}}
template<class Mesh> static void cut(HairTubes::Head<Mesh>* level,const List& l){for(int k=0;k<4;k++){Mesh& m=k<3?level[0].m[k]:level[2].m[0];if(m.ix.size()>=6000)HairTubes::thin(m,[&](size_t i){return List::on(l.bits[k],i);});}}
// The file: "HID1", Rule, Hairs, check number of the .hrs it belongs to (stampOf), corners of the head, pieces of the four meshes, then the bits. Anything that does not fit = no list
struct Top{uint32_t magic=0x31444948,rule=Rule,hairs=Hairs,file=0,head=0,many[4]={};};
static uint32_t stampOf(const char* path){FILE* f=fopen(path,"rb");if(!f)return 0;fseek(f,0,SEEK_END);const long n=ftell(f);uint32_t h=2166136261u^uint32_t(n);uint8_t b[256];if(n>0)for(int k=0;k<64;k++){fseek(f,long((long long)(n)*k/64),SEEK_SET);const size_t got=fread(b,1,sizeof b,f);for(size_t i=0;i<got;i++)h=(h^b[i])*16777619u;}fclose(f);return n>0?h|1:0;}      // its length and 64 samples of it
static bool read(const char* path,uint32_t file,uint32_t head,const uint32_t* many,List& o){
 FILE* f=fopen(path,"rb");if(!f)return false;Top t;bool ok=fread(&t,sizeof t,1,f)==1&&t.magic==0x31444948&&t.rule==Rule&&t.hairs==Hairs&&t.file==file&&t.head==head&&!memcmp(t.many,many,16);for(int k=0;k<4&&ok;k++){o.many[k]=many[k];o.bits[k].resize(many[k]/32+1);ok=fread(o.bits[k].data(),4,o.bits[k].size(),f)==o.bits[k].size();}fclose(f);return ok;}
static bool write(const char* path,uint32_t file,uint32_t head,const List& l){
 const std::string part=std::string(path)+".new";FILE* f=fopen(part.c_str(),"wb");if(!f)return false;Top t;t.file=file;t.head=head;memcpy(t.many,l.many,16);bool ok=fwrite(&t,sizeof t,1,f)==1;for(auto& b:l.bits)ok=ok&&fwrite(b.data(),4,b.size(),f)==b.size();ok=!fclose(f)&&ok;remove(path);if(ok&&!rename(part.c_str(),path))return true;remove(part.c_str());return false;}
// For VIHeads.exe: makes <out> for one head of hair. v: corners of the finished head (60 bytes each) and its triangles, exactly the fine mesh of the .hed. False = the hairs cannot be used
struct Plain{struct V{float p[3];};std::vector<V> v;std::vector<float> w;std::vector<uint32_t> b,ix;};
static bool list(const char* hrs,const uint8_t* v,uint32_t nv,const float* coarse,size_t floats,const char* out){
 Hrs::Hairs h;auto r=std::make_unique<Hrs::Ready>();if(!Hrs::load(hrs,h,Hairs)||!Hrs::prepare(h,v,nv,*r,Hairs))return false;const auto hair=HairTubes::chains(*r);if(hair.size()<100)return false;
 auto corner=[](Plain& m,const float* p,const float*,float,float){m.v.push_back({{p[0],p[1],p[2]}});};auto level=std::make_unique<HairTubes::Head<Plain>[]>(4);if(!build(*r,hair,std::vector<float>(hair.size(),0.f),float(h.total?h.total:hair.size())/hair.size(),v,nv,corner,level.get()))return false;
 List l;find(level.get(),[](const Plain& m,size_t i){return m.v[i].p;},std::vector<float>(coarse,coarse+floats),l);return write(out,stampOf(hrs),nv,l);}
}
