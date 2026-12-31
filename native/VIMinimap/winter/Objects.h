// Snow on things: parasols, tables, benches, bins, lamps, crates. tools/winter/caps/bake.py makes one cap per model from the model's own top, the rim on
// the edge of the thing, thin on bars and slopes. A point holds the surface under it, how much of the fallen snow stays there and the most it can hold, so one
// cap serves every depth. Things in their place are laid into the snow of their section (nothing extra to draw); one that was pushed is drawn by itself, one that
// is gone or was knocked over has none. Without VIWinter\objcaps.bin everything is as before: props.bin and the faces of ledges.bin.
namespace Objects {
#pragma pack(push,1)
struct Point{short x,y,z;BYTE t[3];signed char ox,oy;BYTE late;};                                 // mm; t = height of the snow at 1.2, 5.5 and 15.5 cm of fallen snow, in .8 mm; ox oy mm: how far the shoulder has moved at the deepest; late: lies in a gap, starts at 4 cm
struct Kind{UINT hash;char name[24];float far_;BYTE flags,pad;unsigned short nv[2],nt[2],thin[2],simple;float r,lo,hi;};     // [0] the full shape, on the disk; [1] the light one; simple: a third set of triangles over the points of the light one, for more than 25 m. flags: 1 can be pushed, 2 the game shows it only near by, 4 it leans: has none once it moved
struct Packed{unsigned short kind;BYTE p[9];unsigned short yaw;signed char zx,zy;};           // place: 3 x 24 bits in half millimetres from -4194.304 m; turn to the right in 1/65536; the model's upward axis, x and y in 1/700
#pragma pack(pop)
struct Spot{unsigned short kind;P p,x,y;};
static_assert(sizeof(Point)==12&&sizeof(Kind)==60&&sizeof(Packed)==15);
static bool on=false,had=false;static void want(bool yes){if(on)had=true;on=had&&yes;}          // winter_tune.txt things=0/1, tests: 0 = the old faces of ledges.bin, nothing on loose things
static std::vector<BYTE> data;static const Kind* kinds_=nullptr;static const Packed* spots=nullptr;static UINT nKinds=0,nSpots=0;
struct Built{const Point* v=nullptr;const BYTE* t=nullptr;UINT at=0;float r=0,lo=0,hi=0;int id=-2;UINT checked=0;short loose=-1;bool shown=true;std::vector<P> top;};
static std::vector<Built> built;static std::vector<BYTE> how;     // how, per spot: 0 in its place, 1 pushed, 2 no snow
static std::vector<int> away;static std::vector<UINT> ownerHash;static std::vector<float> ownerR;static int turnOf=0;static LONG looked=0;static int most=0,skipped=0;
static Spot spot(int i){
 const Packed& a=spots[i];Spot s;s.kind=a.kind;auto u=[&](int j){return ((a.p[j]|a.p[j+1]<<8|a.p[j+2]<<16)-8388608)*.0005f;};s.p={u(0),u(3),u(6)};
 const float h=a.yaw*(6.2831853f/65536),x=a.zx/700.f,y=a.zy/700.f,z=sqrtf(std::max(0.f,1-x*x-y*y));const P up={x,y,z},flat={cosf(h),sinf(h),0};const float e=(flat.x*x+flat.y*y)/(1+z);
 s.x={flat.x-e*x,flat.y-e*y,-e*(1+z)};s.y=up.cross(s.x);return s;          // turned on the ground first, then leant over the shortest way
}
static P home(const Spot& s){return s.p;}
// The things that may be within r of a point, section by section: the file has them in this order, so a section only knows its first one and how many.
template<class F> static bool within(P at,float r,F use){
 const int x0=int(floorf((at.x-r)/16)),x1=int(floorf((at.x+r)/16)),y0=int(floorf((at.y-r)/16)),y1=int(floorf((at.y+r)/16));
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){auto g=groups.find(bin(x,y));if(g==groups.end())continue;
  for(int e:g->second){const Section& c=chunks[e];if(!c.objs||int(floorf(c.o.x/16))!=x||int(floorf(c.o.y/16))!=y)continue;for(int i=c.obj;i<c.obj+c.objs;i++)if(use(i))return true;}}
 return false;
}
// The full shapes stay on the disk. A thread of its own reads the ones asked for; the game's thread only takes over what has come. Everything together stays under 5 MB: what the places and light shapes leave over is for them.
struct Full{std::vector<BYTE> d;DWORD used=0;BYTE state=0;};static std::vector<Full> full;static size_t kept=0,room=0;static UINT reads=0;      // state: 0 on the disk, 1 asked for, 2 here
static std::mutex door;static std::condition_variable bell;static std::deque<int> asked;static std::vector<std::pair<int,std::vector<BYTE>>> come;static bool slow=true;
static bool here(int k){return full[k].state==2;}
static size_t bytes(int k){return size_t(kinds_[k].nv[0])*12+size_t(kinds_[k].nt[0])*6;}
static const Point* points(int k,int j){return j?built[k].v:(const Point*)full[k].d.data();}
struct Tri{const BYTE* b;const unsigned short* w;int operator[](int i)const{return b?b[i]:w[i];}};
static Tri faces_(int k,int j){                                    // j 0 full, 1 light, 2 simple; up to 255 points a corner is one byte
 const Kind& m=kinds_[k];if(!j)return {nullptr,(const unsigned short*)(full[k].d.data()+size_t(m.nv[0])*12)};
 const int from=j==2?m.nt[1]*3:0;if(m.nv[1]<256)return {built[k].t+from,nullptr};return {nullptr,(const unsigned short*)built[k].t+from};}
static size_t lightBytes(int k){const Kind& m=kinds_[k];return size_t(m.nv[1])*12+(size_t(m.nt[1])+m.simple)*3*(m.nv[1]<256?1:2);}
static bool sound(const BYTE* d,int k){const Kind& m=kinds_[k];const unsigned short* t=(const unsigned short*)(d+size_t(m.nv[0])*12);for(int i=0;i<m.nt[0]*3;i++)if(t[i]>=m.nv[0])return false;return true;}
static void reader(){
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);FILE* q=open("objcaps.bin");
 for(;;){int k;{std::unique_lock<std::mutex> l(door);bell.wait(l,[]{return !asked.empty();});k=asked.front();asked.pop_front();}
  std::vector<BYTE> d(bytes(k));if(!q||fseek(q,long(built[k].at),SEEK_SET)||fread(d.data(),1,d.size(),q)!=d.size()||!sound(d.data(),k))d.clear();
  std::lock_guard<std::mutex> l(door);come.push_back({k,std::move(d)});}
}
static bool ask(int k){Full& a=full[k];if(a.state)return true;const size_t n=bytes(k);if(kept+n>room)return false;kept+=n;a.state=1;{std::lock_guard<std::mutex> l(door);asked.push_back(k);}bell.notify_one();return true;}
static void take(){                                               // once a frame
 static P last={0,0,0};static float speed=0;static DWORD when=0;const DWORD now=GetTickCount();if(now-when>=100){const float dt=(now-when)*.001f,v=(f.cam-last).len()/dt;speed=dt<1&&v<200?speed+.5f*(v-speed):0;last=f.cam;when=now;slow=speed<7;}      // nobody in a car sees the difference, and every new mesh costs
 {std::unique_lock<std::mutex> l(door,std::try_to_lock);if(l.owns_lock())for(int n=0;n<4&&!come.empty();n++){Full& a=full[come.back().first];a.d=std::move(come.back().second);a.state=a.d.empty()?3:2;a.used=now;if(a.d.empty())kept-=bytes(come.back().first);reads++;come.pop_back();}}
 while(kept+120000>room){int o=-1;for(size_t i=0;i<full.size();i++)if(full[i].state==2&&now-full[i].used>3000&&(o<0||now-full[i].used>now-full[o].used))o=int(i);if(o<0)break;kept-=full[o].d.size();std::vector<BYTE>().swap(full[o].d);full[o].state=0;}
}
static P world(const Spot& s,P q){return s.x*q.x+s.y*q.y+s.x.cross(s.y)*q.z;}
static const std::vector<P>& top(int k);
static float fallen(float d){return std::max(.006f,.13f*(d-.45f)/.55f);}
static constexpr float CLOSES=.04f;                                // from here on the gaps between slats carry snow: the triangles after `thin`
static P raise(const Point& q,float L,P& out){                     // the same as height() and build() in shape.py
 const float a=q.t[0]*.0008f,b=q.t[1]*.0008f,c=q.t[2]*.0008f;float t=L<.012f?a*L/.012f:L<.055f?a+(b-a)*(L-.012f)/.043f:b+(c-b)*(L-.055f)/.1f;
 if(q.late&&L<.055f)t=b*std::max(0.f,(L-CLOSES)/(.055f-CLOSES));t=std::max(t,0.f);const float k=.001f*std::min(1.2f,t/std::max(c,.0001f));out={q.ox*k,q.oy*k,0};out.z=t;return {q.x*.001f,q.y*.001f,q.z*.001f};
}
static bool shown(int k){Built& a=built[k];if(!a.checked||Standing::now-a.checked>400){if(a.id==-2||Standing::now-a.checked>60000)a.id=Standing::find(kinds_[k].name);a.shown=a.id<0||Standing::held(a.id);a.checked=Standing::now|1;}return a.shown;}
// The full shape only next to the player, the light one (about a sixth) from there on.
static bool closeBy(Section& c){
 const float x=std::max(0.f,fabsf(f.cam.x-c.o.x)-8),y=std::max(0.f,fabsf(f.cam.y-c.o.y)-8),z=std::max(0.f,fabsf(f.cam.z-c.o.z)-8),d=x*x+y*y+z*z;if(!(c.close?d<18*18.f:slow&&d<5*5.f)){c.close=false;return false;}
 bool all=true;const DWORD now=GetTickCount();for(int i=c.obj;i<c.obj+c.objs;i++){const int k=spots[i].kind;if(!kinds_[k].nt[0]||full[k].state==3)continue;if(here(k))full[k].used=now;else if(ask(k))all=false;}
 c.close=all;return all;                                            // laid again once, when all of its shapes are here
}
static UINT state(Section& c,bool fine){if(!fine)c.close=false;UINT b=fine&&c.objs&&closeBy(c)?2:1;for(int i=c.obj;i<c.obj+c.objs;i++){const int k=spots[i].kind;b=b*33+(shown(k)?how[i]+1u:0u);}return (b*2+fine)^(c.objs&&T_softcaps>.5f?0x40000000u:0u);}
static bool homeOf(UINT hash,P at,P self){return within(at,.3f,[&](int i){if(kinds_[spots[i].kind].hash!=hash)return false;const Spot s=spot(i);const P u=home(s)-at;return u.dot(u)<.09f&&(home(s)-self).len()>.05f;});}
static void load(){
 FILE* q=open("objcaps.bin");if(!q)return;fseek(q,0,SEEK_END);const size_t size=size_t(ftell(q));fseek(q,0,SEEK_SET);UINT head[4]={};size_t light=0;
 auto bad=[&](const char* why){Log("objcaps.bin: %s, snow on things as before",why);if(q)fclose(q);std::vector<BYTE>().swap(data);built.clear();};
 if(fread(head,4,4,q)!=4||memcmp(head,"OCP3",4)){bad("cannot be read");return;}nKinds=head[1];nSpots=head[2];light=16+size_t(nKinds)*60+size_t(nSpots)*15+head[3];
 if(!nKinds||nKinds>8192||nSpots>200000||head[3]>4500000||light>size||size>60000000){bad("wrong size");return;}
 data.resize(light-16);if(fread(data.data(),1,data.size(),q)!=data.size()){bad("too short");return;}fclose(q);q=nullptr;
 kinds_=(const Kind*)&data[0];spots=(const Packed*)&data[nKinds*60];size_t at=size_t(nKinds)*60+size_t(nSpots)*15,disk=light;built.resize(nKinds);
 for(UINT k=0;k<nKinds;k++){Built& b=built[k];const Kind& m9=kinds_[k];if(at+lightBytes(k)>data.size()||m9.thin[0]>m9.nt[0]||m9.thin[1]>m9.nt[1]){bad("broken");return;}
  b.v=(const Point*)(data.data()+at);b.t=data.data()+at+size_t(m9.nv[1])*12;const Tri t=faces_(k,1);for(int i=0;i<(m9.nt[1]+m9.simple)*3;i++)if(t[i]>=m9.nv[1]){bad("broken");return;}at+=lightBytes(k);b.at=UINT(disk);disk+=bytes(k);
  b.r=m9.r;b.lo=1e9f;b.hi=m9.hi;for(int i=0;i<m9.nv[1];i++)b.lo=std::min(b.lo,b.v[i].z*.001f);}      // lo = the lowest snow
 if(disk!=size||at!=data.size()){bad("too short");return;}
 for(UINT i=0;i<nSpots;i++)if(spots[i].kind>=nKinds){bad("broken places");return;}
 full.clear();full.resize(nKinds);
 // which section carries which thing: the one its snow lies in; a new one where the buildings have none
 std::unordered_map<uint64_t,int> cell;auto at3=[](int x,int y,int z){return uint64_t(UINT(x+4096))<<40|uint64_t(UINT(y+4096))<<20|UINT(z+4096);};
 for(size_t i=0;i<chunks.size();i++)cell[at3(int(floorf(chunks[i].o.x/16)),int(floorf(chunks[i].o.y/16)),int(floorf(chunks[i].o.z/16)))]=int(i);
 struct Row{int c,first,n;};std::vector<Row> rows;
 for(UINT i=0;i<nSpots;i++){const Spot s=spot(i);const int x=int(floorf(s.p.x/16)),y=int(floorf(s.p.y/16)),z=int(floorf((s.p.z+built[s.kind].hi)/16));auto it=cell.emplace(at3(x,y,z),int(chunks.size()));
  if(it.second){groups[bin(x,y)].push_back(int(chunks.size()));Section c={{x*16.f+8,y*16.f+8,z*16.f+8},12,0};chunks.push_back(c);}
  if(rows.empty()||rows.back().c!=it.first->second)rows.push_back({it.first->second,int(i),0});rows.back().n++;}
 for(auto& a:rows)if(chunks[a.c].objs){for(auto& c:chunks)c.objs=0;bad("places out of order");return;}else{chunks[a.c].obj=a.first;chunks[a.c].objs=a.n;}
 how.assign(nSpots,0);std::unordered_map<std::string,UINT> names;for(UINT k=0;k<nKinds;k++)names[std::string(kinds_[k].name,strnlen(kinds_[k].name,24))]=kinds_[k].hash;
 ownerHash.assign(owners.size(),0);ownerR.assign(owners.size(),0);std::unordered_map<UINT,float> wide;for(auto& b:built){float& a=wide[kinds_[&b-&built[0]].hash];a=std::max(a,b.r);}for(size_t i=1;i<owners.size();i++){auto it=names.find(owners[i].name);if(it!=names.end()){ownerHash[i]=it->second;ownerR[i]=wide[it->second];}}
 // the ones that were pushed are drawn like the old caps, with the finished shape
 loose.clear();for(auto& b:built){const UINT flags=kinds_[&b-&built[0]].flags;if((flags&1)&&!(flags&4)){b.loose=short(loose.size());loose.emplace_back();loose.back().hash=kinds_[&b-&built[0]].hash;loose.back().fin=int(&b-&built[0]);}}Yard::known.clear();for(auto h:Yard::postKinds)Yard::known.push_back(h);
 for(UINT k=0;k<nKinds;k++)if(kinds_[k].flags&1)Yard::known.push_back(kinds_[k].hash);
 std::sort(Yard::known.begin(),Yard::known.end());Yard::known.erase(std::unique(Yard::known.begin(),Yard::known.end()),Yard::known.end());Yard::homeOf=homeOf;Yard::asked=true;on=true;
 const size_t base=data.size()+nSpots+nKinds*(sizeof(Built)+sizeof(Full))+loose.size()*sizeof(Loose)+owners.size()*8;room=base+300000<4900000?4900000-base:300000;std::thread(reader).detach();
 Log("snow on things: %u models, %u places, %u KB in memory and up to %u KB for full shapes, %u KB on the disk",nKinds,nSpots,UINT(base>>10),UINT(room>>10),UINT(size>>10));
}
// A face of ledges.bin that belongs to one of the things: same model and inside its box, or (faces without a name) right under its cap.
static bool covers(unsigned owner,const short* v,P o){
 const UINT kind=owner<ownerHash.size()?ownerHash[owner]:0;if(owner&&!kind)return false;
 P m={0,0,0};for(int j=0;j<3;j++)m=m+P{v[3*j]*.002f,v[3*j+1]*.002f,v[3*j+2]*.002f}*(1/3.f);m=m+o;
 if(!owner){                                              // a face without a name that lies on the cap of a thing: rubble in a skip was laid as flat plates beside its own snow
  const P a={(v[3]-v[0])*.002f,(v[4]-v[1])*.002f,(v[5]-v[2])*.002f},b={(v[6]-v[0])*.002f,(v[7]-v[1])*.002f,(v[8]-v[2])*.002f};const bool big=a.cross(b).len()>.5f;
  if(within(m,6.f,[&](int q){const Spot s=spot(q);const Built& c=built[s.kind];const Kind& k=kinds_[s.kind];const P d=m-home(s);if(d.x*d.x+d.y*d.y>c.r*c.r||d.z>c.hi+.10f||d.z<k.lo+.25f)return false;
    // the point in the thing's own space, in mm: its corners stay as they are
    const Tri t=faces_(s.kind,1);const P up=s.x.cross(s.y);auto dot=[](const P& a,const P& b){return a.x*b.x+a.y*b.y+a.z*b.z;};const float x=dot(d,s.x)*1000,y=dot(d,s.y)*1000,z=dot(d,up)*1000;
    for(int e=0;e<k.nt[1];e++){const Point &A=c.v[t[3*e]],&B=c.v[t[3*e+1]],&C=c.v[t[3*e+2]];const float ax=A.x-x,ay=A.y-y,bx=B.x-x,by=B.y-y,cx=C.x-x,cy=C.y-y;
     const float g=bx*cy-by*cx,h=cx*ay-cy*ax,i=ax*by-ay*bx;if((g<0||h<0||i<0)&&(g>0||h>0||i>0))continue;const float w=g+h+i;if(fabsf(w)<1)continue;
     if(fabsf((g*A.z+h*B.z+i*C.z)/w-z)<150)return true;}
    return false;}))return true;
  if(big)return false;}
 return within(m,owner?ownerR[owner]+.1f:6.f,[&](int q){
   if(owner&&kinds_[spots[q].kind].hash!=kind)return false;const Spot s=spot(q);const Built& b=built[s.kind];const P d=m-home(s);if(d.x*d.x+d.y*d.y>(b.r+.10f)*(b.r+.10f)||d.z>b.hi+.10f)return false;
   if(owner)return d.z>kinds_[s.kind].lo-.10f;if(d.z<b.lo-.05f)return false;
   for(int e=0;e<kinds_[s.kind].nv[1];e++){const P w=world(s,P{b.v[e].x*.001f,b.v[e].y*.001f,b.v[e].z*.001f})-d;if(fabsf(w.z)<.035f&&w.x*w.x+w.y*w.y<.0324f)return true;}return false;});
}
#include "SoftCaps.h"
static UINT lay(Mesh& b,const Section& c,bool fine){
 if(!on)return 0;const size_t before=b.size();const float L=fallen(deep);static std::vector<Vtx> w;
 for(int i=c.obj;i<c.obj+c.objs;i++){const int q=i;const Spot s=spot(q);const Kind& k=kinds_[s.kind];if(how[q]||!shown(s.kind)||(!fine&&k.flags&2))continue;const int tri=!fine?2:c.close&&here(s.kind)?0:1,j=tri?1:0;const Point* v9=points(s.kind,j);const Tri t9=faces_(s.kind,tri);const P o=home(s)-c.o;
  static SoftCaps::Shape soft;
  if(T_softcaps>.5f&&soft.build(k,v9,t9,tri,L)){
   w.resize(soft.v.size());
   for(size_t e=0;e<w.size();e++){
    P x=o+world(s,soft.v[e].base);x.z+=soft.v[e].h;
    w[e]=Vtx{x,0xffffffffu,Snow::uv(c.o.x+x.x),Snow::uv(c.o.y+x.y)};
   }
   for(size_t e=0;e<soft.ix.size();e+=3){
    Vtx a=w[soft.ix[e]],d=w[soft.ix[e+1]],g=w[soft.ix[e+2]];
    if((d.p-a.p).cross(g.p-a.p).z<0&&soft.v[soft.ix[e]].h<0)a.c=d.c=g.c=0xfbffffffu;
    b.insert(b.end(),{a,d,g});
   }
   continue;
  }
  w.resize(k.nv[j]);for(int e=0;e<k.nv[j];e++){P out;const P p=raise(v9[e],L,out);const float t=out.z;out.z=0;P x=o+world(s,p+out);x.z+=t;w[e]=Vtx{x,0xffffffffu,Snow::uv(c.o.x+x.x),Snow::uv(c.o.y+x.y)};}
  for(int e=0,m=(tri==2?k.simple:L<CLOSES?k.thin[j]:k.nt[j])*3;e<m;e++)b.push_back(w[t9[e]]);}
 return UINT((b.size()-before)/3);
}
// the same shape at one of the six depths, with normals, for a thing that was pushed
static void finished(Loose& l,int level){
 const Kind& k=kinds_[l.fin];const int j=here(l.fin)?0:1;const Point* v9=points(l.fin,j);const Tri t9=faces_(l.fin,j);Mesh& b=l.mesh[level];b.clear();std::vector<P> n9(k.nv[j]);      // whoever pushes it stands beside it: its full shape is here
 SoftCaps::Shape soft;
 if(T_softcaps>.5f&&soft.build(k,v9,t9,j,thick[level])){
  n9.resize(soft.v.size());
  for(auto q:soft.v){
   P p=q.base;p.z+=q.h;
   float t=.885f+.055f*Snow::noise(p.x*2.1f+7,p.y*2.1f);
   b.push_back(Vtx{p,col(t*.968f,t*.989f,t),0,0});
  }
  l.ix[level].swap(soft.ix);
  auto& ids=l.ix[level];
  for(size_t i=0;i<ids.size();i+=3){
   P p=b[ids[i]].p,w=(b[ids[i+1]].p-p).cross(b[ids[i+2]].p-p);
   if(w.dot(w)>1e-15f)for(int j9=0;j9<3;j9++)n9[ids[i+j9]]=n9[ids[i+j9]]+w.unit();
  }
 }else{
 for(int e=0;e<k.nv[j];e++){P out;P p=raise(v9[e],thick[level],out);p=p+out;const float patch=Snow::noise(p.x*2.1f+7,p.y*2.1f),tint=.885f+.055f*patch;b.push_back(Vtx{p,col(tint*.968f,tint*.989f,tint),0,0});}
 for(int e=0,m=thick[level]<CLOSES?k.thin[j]:k.nt[j];e<m;e++){const unsigned short t[3]={(unsigned short)t9[3*e],(unsigned short)t9[3*e+1],(unsigned short)t9[3*e+2]};const P w=(b[t[1]].p-b[t[0]].p).cross(b[t[2]].p-b[t[0]].p);if(w.dot(w)<1e-15f)continue;for(int i=0;i<3;i++){n9[t[i]]=n9[t[i]]+w.unit();l.ix[level].push_back(t[i]);}}
 }
 for(size_t e=0;e<b.size();e++){const P q=(n9[e]+P{0,0,.05f}).unit();b[e].u=q.x;b[e].v=q.y;}
}
// Once per reading of the game's list: which of the things near by still stand where the map has them?
template<class Draw> static int pushed(Draw draw){
 int count=0;const LONG seq=Yard::made;
 if(seq!=looked){looked=seq;within(f.cam,24,[&](int i){
    const Kind& k=kinds_[spots[i].kind];if(!(k.flags&1)||how[i]==1)return false;const Spot s=spot(i);const P d=home(s)-f.cam;if(d.dot(d)>24*24.f)return false;
    P p=home(s);float cs=s.x.x,sn=s.x.y,lies=1;const float c0=cs,s0=sn;const int is=Yard::where(k.hash,s.kind,top(s.kind),p,cs,sn,lies);
    const BYTE now_=k.flags&4?(is==0||(is==1&&(p-home(s)).len()>.15f)?2:0):is==0?2:is==1&&((p-home(s)).len()>.04f||fabsf(cs-c0)+fabsf(sn-s0)>.05f||lies<.99f)?1:0;
    if(now_!=how[i]){how[i]=now_;if(now_&&std::find(away.begin(),away.end(),i)==away.end())away.push_back(i);most=std::max(most,int(away.size()));}return false;});}
 for(size_t e=0;e<away.size();){const int i=away[e];const Spot s=spot(i);const Kind& k=kinds_[s.kind];const P d=home(s)-f.cam;if(!how[i]||d.dot(d)>60*60.f){how[i]=0;away.erase(away.begin()+e);continue;}e++;
  if(how[i]!=1||count>=40||built[s.kind].loose<0)continue;P p=home(s);float cs=s.x.x,sn=s.x.y,lies=fallen(deep);const int is=Yard::where(k.hash,s.kind,top(s.kind),p,cs,sn,lies);if(is==0){how[i]=2;continue;}if(is==2||lies<.004f)continue;
  draw(loose[built[s.kind].loose],int(s.kind),p,cs,sn,lies);count++;}
 return count;
}
static const std::vector<P>& top(int k){Built& b=built[k];if(b.top.empty()){for(int e=0;e<kinds_[k].nv[1];e++)b.top.push_back({b.v[e].x*.001f,b.v[e].y*.001f,b.v[e].z*.001f});}return b.top;}
}
