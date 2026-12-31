// Hangs the hairs of an HRS1 file on the corners of the head they are drawn with, by place. The corner numbers in the file belong to the surface the hairs were grown on; when the head is
// made again (or by another maker) the same places have other numbers. Plain C++, no Direct3D, any thread. Changes only the numbers, never a place: grown on another shape, hairs still float.
// Lashes get weights of their own from the edge line of their lid (NpcLash.h), written behind the corner list (flag 2). No hair hangs on an eyeball or inside a lid; brow hairs never on skin that goes with a lid.
#pragma once
#include <unordered_map>
#include "NpcLash.h"
namespace NpcHang{
struct Say{uint32_t hairs=0,moved=0,none=0,lashes=0,loose=0;float mean=0,p99=0,most=0;};      // moved: hairs that got another corner; mean, p99, most: root to corner in mm; lashes: on the edge of a lid; loose: lashes that found none
// ix, ni: the triangles of the near mesh; with them the closed lashes are kept out of the cheek. file: the whole HRS1 file. v: corners of the near mesh, 60 bytes each (place at 0, normal at 20, picture at 36 as in the .hed), nv of them. false: not such a file, nothing changed
inline bool hang(std::vector<uint8_t>& file,const uint8_t* v,uint32_t nv,Say* say=nullptr,const uint16_t* ix=nullptr,uint32_t ni=0){
 if(file.size()<64||!nv||nv>65535)return false;uint32_t head[4];memcpy(head,file.data(),16);if(head[0]!=0x31535248||file.size()<64+size_t(head[2])*38)return false;const uint32_t n=head[2];float O[4];memcpy(O,file.data()+16,16);const float unit=O[3];const NpcLash::Lids lids=NpcLash::find(v,nv);const NpcLash::Stage stage=NpcLash::stage(v,nv,ix,ni,lids);std::vector<NpcLash::Own> own;
 struct P3{float x,y,z;};std::vector<P3> p(nv),m(nv);for(uint32_t i=0;i<nv;i++){memcpy(&p[i],v+size_t(i)*60,12);memcpy(&m[i],v+size_t(i)*60+20,12);}
 const float cell=.004f;auto at=[&](float q){return int(floorf(q/cell));};auto key=[](int x,int y,int z){return uint64_t(uint32_t(x+4096)&8191)<<26|uint64_t(uint32_t(y+4096)&8191)<<13|uint64_t(uint32_t(z+4096)&8191);};
 std::unordered_map<uint64_t,std::vector<uint32_t>> net;net.reserve(nv);for(uint32_t i=0;i<nv;i++)if(lids.in[i]!=1)net[key(at(p[i].x),at(p[i].y),at(p[i].z))].push_back(i);
 uint8_t* rec=file.data()+64;uint8_t* num=rec+size_t(n)*36;uint16_t now=0;Say s;std::vector<float> far_;
 for(uint32_t i=0;i<n;i++){int16_t q[16];memcpy(q,rec+size_t(i)*36,32);uint16_t was;memcpy(&was,num+size_t(i)*2,2);
  if(q[3]<=0||!i){const P3 a{O[0]+q[0]*unit,O[1]+q[1]*unit,O[2]+q[2]*unit};P3 d{float(q[4]-q[0]),float(q[5]-q[1]),float(q[6]-q[2])};const float l=sqrtf(d.x*d.x+d.y*d.y+d.z*d.z)+1e-9f;const int X=at(a.x),Y=at(a.y),Z=at(a.z),zone=q[15];s.hairs++;
   if(zone==4){float r[12];for(int k=0;k<12;k++)r[k]=O[k%3]+q[k/3*4+k%3]*unit;NpcLash::Own o;if(NpcLash::hang(v,lids,stage,r,o,now)){o.piece=i;own.push_back(o);if(was!=now)s.moved++;s.lashes++;memcpy(num+size_t(i)*2,&now,2);continue;}s.loose++;}
   float best=1e9f,dist=0;int who=-1;auto look=[&](uint32_t e){if(zone==1&&lids.in[e])return;const float x=p[e].x-a.x,y=p[e].y-a.y,z=p[e].z-a.z,r=sqrtf(x*x+y*y+z*z),out=(m[e].x*d.x+m[e].y*d.y+m[e].z*d.z)/l,w=r+(out<-.35f?.003f:0);if(w<best){best=w;dist=r;who=int(e);}};      // a corner that looks the other way (inside of the lips) only when nothing else is near
   for(int r=0;r<=10;r++){for(int z=-r;z<=r;z++)for(int y=-r;y<=r;y++)for(int x=-r;x<=r;x+=(abs(z)==r||abs(y)==r||r==0)?1:2*r){auto f=net.find(key(X+x,Y+y,Z+z));if(f!=net.end())for(uint32_t e:f->second)look(e);}if(who>=0&&best<=r*cell)break;}
   if(who<0){s.none++;for(uint32_t e=0;e<nv;e++)if(lids.in[e]!=1)look(e);if(who<0)who=0;}now=uint16_t(who);if(was!=now)s.moved++;far_.push_back(dist*1000);}
  memcpy(num+size_t(i)*2,&now,2);}
 // the weights of the lashes behind the corner list; an older list there goes
 {uint32_t flag;memcpy(&flag,file.data()+56,4);file.resize(64+size_t(n)*38);flag=1|(own.empty()?0:2);memcpy(file.data()+56,&flag,4);if(!own.empty()){const uint32_t k=uint32_t(own.size());const size_t z=file.size();file.resize(z+4+own.size()*sizeof(NpcLash::Own));memcpy(&file[z],&k,4);memcpy(&file[z+4],own.data(),own.size()*sizeof(NpcLash::Own));}}
 if(!far_.empty()){double sum=0;for(float e:far_){sum+=e;s.most=std::max(s.most,e);}s.mean=float(sum/far_.size());auto k=far_.begin()+far_.size()*99/100;std::nth_element(far_.begin(),k,far_.end());s.p99=*k;}if(say)*say=s;return true;}
}
