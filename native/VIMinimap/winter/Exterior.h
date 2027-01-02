// Exterior accumulation. Each cap is relative to a 16 m cell or live prop.
// Packed cells stay on disk until visible. Reuse generated geometry in both renderers.
namespace Exterior {
struct Section{P o;unsigned pos,num;int slot=-1;int obj=0,objs=0;bool close=false;};                    // obj, objs: the things that stand in it (Objects.h)
struct Brink{P a,along;float len;};                                // a free edge of a roof, relative to the cell; the open air is to the right of `along`

// Caps are kept in a few thicknesses (metres of snow on a flat top) and built when first needed.
static const float thick[]={.012f,.032f,.055f,.082f,.115f,.155f};static constexpr int thicks=6;
struct Loose {UINT hash=0;bool bag=false,cluster=false,high=false;std::vector<P> tri;Mesh mesh[thicks];std::vector<unsigned short> ix[thicks];bool made[thicks]={},soft[thicks]={};remixapi_MeshHandle h[thicks]={};int fin=-1;};
static float deep=1;                                   // scale of the snow on fixed roofs, sills and awnings, or of the cap being built
static std::unordered_map<int,std::vector<int>> groups;
static std::vector<Section> chunks;
// Per static face, bits 0..2 suppress interior lips, bit 3 hides duplicates,
// bits 4..6 say that a wall stands behind that edge (tools/winter/city/wallside.py).
// Indexed offline in 2 mm world units, including neighbours outside the cache.
static std::vector<unsigned char> seams;static bool icicles=true;
static std::vector<Loose> loose;
#include "Shelves.h"
static FILE* file=nullptr;
static bool enabled=true,measured=false;
struct Owner{char name[24];int id=-2;UINT checked=0;bool shown=true,post=false;};
static std::vector<Owner> owners;
static std::vector<BYTE> kinds,deckOf,twinOf;
static bool nearModel(unsigned k){
 if(k==0||k>=owners.size())return true;
 Owner& a=owners[k];
 if(!a.checked||Standing::now-a.checked>400){
  if(a.post)return false;
  if(a.id==-2||Standing::now-a.checked>60000)a.id=Standing::find(a.name);
  // Never use an LOD parent to authorise the child's ledges.
  a.shown=a.id<0||Standing::held(a.id);a.checked=Standing::now|1;
 }
 return a.shown;
}
// Decks of bridges, viaducts and wide roofs (bit 6 of the class): seen from above the ground's own snow covers them, seen from the street below only their white rim shows.
static bool fromAbove(const DeckAt& d){const BYTE s=T_deckgrade>.5f&&d.tile>=0&&size_t(d.tile)<Snow::Land::sides.size()?Snow::Land::sides[d.tile]:0;return s?s==1:Snow::Land::eyeZ>=d.z;}      // what the ground really laid there; only where it has nothing in memory:      // z from Land::switchAt: the very height at which the ground changes sides. It was the deck's highest corner: on a ramp that lay over the eye, and both snows lay on the lane (Snow1480)
#include "Objects.h"
static UINT signature(const Resident& r,UINT base=0){
 UINT bits=base?base:1;if(!base&&r.id>=0)bits=Objects::state(chunks[r.id],r.fine);                       // also: things pushed or gone, and how near the eye is
 if(r.id<0||!Objects::on)bits=1;for(auto k:r.models)bits=bits*33+nearModel(k);for(auto& d:r.decks)bits=bits*33+fromAbove(d);return bits;
}
// Count undirected seams once when streaming a section. Only boundary
// edges need a return lip, never the diagonals between neighbouring faces.
static std::unordered_map<uint64_t,unsigned> edgeUse;static float rimLeast=.014f;      // square of the shortest edge that gets a lip
static uint64_t pointKey(P v){
 auto q=[](float f){return uint64_t(int(roundf(f*500))&65535);};
 return q(v.x)|(q(v.y)<<16)|(q(v.z)<<32);
}
static uint64_t seam(P a,P b){
 uint64_t x=pointKey(a),y=pointKey(b);
 if(x>y)std::swap(x,y);
 return (x*0x9e3779b97f4a7c15ull)^(y*0xbf58476d1ce4e5b9ull);
}
static void countEdge(P a,P b){
 P e=b-a;
 if(e.dot(e)>=rimLeast&&fabsf(e.z)<=.035f)++edgeUse[seam(a,b)];
}
static void countFace(P a,P b,P c){
 countEdge(a,b);countEdge(b,c);countEdge(c,a);
}
// Use a single depth function in world coordinates on every section.
// A midpoint on one side of a section boundary has the same height,
// tint and UV as its neighbour. Never retessellate based on the camera.
// Two-metre low ground reference keeps a cornice deeper than a fence rail.
static unsigned char sill[1700][2640];
static bool surveyed=false;
static float roof(float x,float y,float z){
 if(!surveyed)return 0;
 float u=(x+2319)*.5f,v=(y+1199)*.5f;
 int i=int(u),j=int(v);if(unsigned(i)>=2639||unsigned(j)>=1699)return 0;
 float a=Snow::mix(sill[j][i],sill[j][i+1],u-i);
 float b=Snow::mix(sill[j+1][i],sill[j+1][i+1],u-i);
 return Snow::smooth((z-.5f*Snow::mix(a,b,v-j)-1.88f)*.58f);
}
static void crust(Mesh& b,P a,P c,P e,bool dynamic,P origin={},unsigned mask=0){
 P w=(c-a).cross(e-a);float nz=w.z/std::max(.00001f,w.len());
 if(nz<(dynamic?.24f:.56f))return;
 if(!dynamic&&Snow::Land::gone(origin.x+(a.x+c.x+e.x)/3,origin.y+(a.y+c.y+e.y)/3,origin.z+(a.z+c.z+e.z)/3))return;
 auto cap=[&](P p){
  float x=origin.x+p.x,y=origin.y+p.y;
  float patch=Snow::noise(x*.67f,y*.67f);
  float broad=Snow::noise(x*.218f-y*.119f,y*.218f+x*.119f);
  float drift=Snow::smooth(.14f+.62f*broad+.45f*(patch-.37f));
  float exposed=dynamic?0:roof(x,y,origin.z+p.z);
  float roll=Snow::noise(x*1.19f+y*.42f,y*1.19f-x*.42f);
  float crust=.039f+.047f*drift+.015f*patch;
  p.z+=(dynamic?.024f+.016f*patch:crust+exposed*(.045f+.135f*drift+.035f*roll))*deep;
  float tint=.868f+.059f*patch+.032f*broad+.039f*drift;
  return Vtx{p,col(tint*.968f,tint*.989f,tint),Snow::uv(x),Snow::uv(y)};
 };
 P v[3]={a,c,e};
 Vtx points[3]={cap(a),cap(c),cap(e)};
 int split[3]={};bool any=false;
 for(int i=0;i<3;i++){
  P edge=v[(i+1)%3]-v[i];
  P mid=(v[i]+v[(i+1)%3])*.5f+origin;
  int parts=1;
  if(!dynamic&&edge.dot(edge)>3.24f&&roof(mid.x,mid.y,mid.z)>.1f)
   parts=std::min(7,1+int(edge.len()*.59f));
  else if(!dynamic&&edge.dot(edge)>7.84f)parts=2;
  split[i]=parts;any|=parts>1;
 }
 Vtx centre={};
 if(any)centre=cap((a+c+e)*(1.f/3));
 else b.insert(b.end(),{points[0],points[1],points[2]});
 for(int i=0;i<3;i++){
  int j=(i+1)%3;P p=v[i],q=v[j],edge=q-p;
  bool lip=(!dynamic||w.z>rimLeast)&&edge.dot(edge)>=(dynamic?rimLeast:.16f)&&
    fabsf(edge.z)<=.035f&&((dynamic||seams.empty())?edgeUse[seam(p,q)]<=1:!(mask&(1u<<i)));
  auto join=[&](Vtx r,Vtx s,float h,float k){
   if(any)b.insert(b.end(),{centre,r,s});
   if(!lip)return;
   Vtx u=r,t=s;u.p.z=h+.002f;t.p.z=k+.002f;
   // Avoid a return sharing a vertical face with the painted steel.
   const P outSeat=P{edge.y,-edge.x,0}.unit()*(dynamic?.003f:.012f);
   u.p=u.p+outSeat;t.p=t.p+outSeat;
   u.v+=.029f;t.v+=.029f;
   u.c=t.c=col(.775f,.814f,.855f,dynamic?0.f:1.f);
   if(!dynamic){u.c^=2u<<24;t.c^=2u<<24;}
   if(r.p.z+s.p.z-h-k>(dynamic?.085f:.197f)){
    P out=P{edge.y,-edge.x,0}.unit();
    auto shoulder=[&](Vtx a,float low){
     float h=a.p.z-low;a.p=a.p+out*(dynamic?h*.26f:std::min(.010f,h*.26f));a.p.z-=h*.31f;
     a.v+=.013f;a.c=col(.85f,.883f,.916f);return a;
    };
    Vtx l=shoulder(r,h),m=shoulder(s,k);
    b.insert(b.end(),{r,l,s,s,l,m,l,u,m,m,u,t});
   }else b.insert(b.end(),{r,u,s,s,u,t});
  };
  Vtx last=points[i];float low=p.z;
  for(int step=1;step<split[i];step++){
   P m=p+edge*(float(step)/split[i]);Vtx next=cap(m);
   join(last,next,low,m.z);last=next;low=m.z;
  }
  join(last,points[j],low,q.z);
 }
}
// Some breakable map entities do not expose script handles. Accept a
// matching upright game draw at its original pivot for up to two presents.
struct Live{P p;float cs,sn;UINT frame;};
static Live draws[2048]={};
static unsigned key(P p){
 return (unsigned(int(floorf(p.x*2)))*73856093u^unsigned(int(floorf(p.y*2)))*19349663u)&2047;
}
static void observe(){
 if(!file||!g_viewOn||fabsf(g_vsc[3][3]-1)>.001f||fabsf(g_vsc[2][2]-1)>.003f)return;
 P p={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]};
 P d=p-f.cam;
 if(!(d.dot(d)<1100.f)||fabsf(g_vsc[0][2])>.025f||fabsf(g_vsc[1][2])>.025f)return;
 float cs=g_vsc[0][0],sn=g_vsc[0][1];
 if(!(fabsf(cs*cs+sn*sn-1)<.005f))return;
 draws[key(p)]={p,cs,sn,UINT(g_presents)};
}
static void shape(Loose& l,int level){
 if(l.fin>=0&&l.soft[level]!=(T_softcaps>.5f)){
  if(l.h[level]){Coat::grave.push_back({Coat::tick,l.h[level]});l.h[level]=nullptr;}
  l.ix[level].clear();l.made[level]=false;l.soft[level]=T_softcaps>.5f;
 }
 if(l.made[level])return;l.made[level]=true;if(l.fin>=0){Objects::finished(l,level);return;}auto& tri=l.tri;auto& b=l.mesh[level];const bool bag=l.bag,cluster=l.cluster;
 const float was=deep;deep=thick[level]/.032f;
 if(!bag&&!cluster&&tri.size()<=3*120){                   // hydrant heads, post tops, slats: without a side the snow on them hung in the air as a thin disc
  float carries=0;for(size_t i=0;i+2<tri.size();i+=3)carries+=.5f*std::max(0.f,(tri[i+1]-tri[i]).cross(tri[i+2]-tri[i]).z);
  rimLeast=.0009f;deep*=std::min(1.f,.35f*sqrtf(carries)/thick[level]);}
   edgeUse.clear();for(unsigned i=0;i<tri.size();i+=3)countFace(tri[i],tri[i+1],tri[i+2]);
   for(unsigned i=0;i<tri.size();i+=3){
    size_t first=b.size();
    crust(b,tri[i],tri[i+1],tri[i+2],true);
    // Each shell ends in two buried rings. Grade the upper deposit
    // toward the plastic before the surface meets the steep folds.
    if((bag||cluster)&&b.size()==first+3){
     bool metal=cluster&&i<3*528;
     int n=metal?16:22,face=metal?(i/3)%176:i/3-(cluster?528:0);
     int ring=1+(face/n+1)/2;
     bool second=face>=n&&((face-n)&1);
     for(int j=0;j<3;j++){
      int depth=ring-((j==0||(second&&j==2))?1:0);
      auto& v=b[first+j];
      float flake=Snow::noise(v.p.x*19.f,v.p.y*19.f);
      float a=metal?(depth==6?.14f:depth==5?.81f:1.f):Snow::smooth((5.42f-depth+.77f*(flake-.5f))*.34f);
      v.c=(v.c&0xffffffu)|(DWORD(255*a+.5f)<<24);
     }
    }
   }
 deep=was;rimLeast=.014f;
 // Weld in local space once, including the curved shoulders. Store only
 // XY of the unit normal in the former UV fields. Powder uses local UVs.
 std::unordered_map<uint64_t,UINT> ids;Mesh verts;std::vector<P> normals;
 auto& ix=l.ix[level];ix.reserve(b.size());
 for(size_t j=0;j<b.size();j+=3){
  P normal=(b[j+1].p-b[j].p).cross(b[j+2].p-b[j].p);
  if(normal.dot(normal)<1e-13f)continue;
  normal=normal.unit();normal.z=std::max(.05f,normal.z);
  for(int k=0;k<3;k++){
   auto& v=b[j+k];auto it=ids.emplace(pointKey(v.p),UINT(verts.size()));
   if(it.second){verts.push_back(v);normals.push_back({});}
   UINT i=it.first->second;normals[i]=normals[i]+normal;ix.push_back((unsigned short)i);
  }
 }
 for(size_t j=0;j<verts.size();j++){
  P q=(normals[j]+P{0,0,.18f}).unit();verts[j].u=q.x;verts[j].v=q.y;
 }
 Mesh(verts).swap(b);
}
static void index(){
 if(auto fp=open("sill.bin")){surveyed=fread(sill,1,sizeof sill,fp)==sizeof sill;fclose(fp);}
 {wchar_t ini[MAX_PATH*2];SnowStuff::file(ini,L"VIWinter\\VIWinter.ini");enabled=GetPrivateProfileIntW(L"Winter",L"BuildingSnow",1,ini)!=0;}
 file=open("ledges.bin");
 measured=file!=nullptr;
 if(enabled&&!measured){file=open("tops.bin");Log("ledges.bin missing, legacy supports");}
 if(file){
  UINT magic=0,n=0;
  if(fread(&magic,4,1,file)!=1||magic!=(measured?0x314c5649u:0x33535649u)||fread(&n,4,1,file)!=1||n>90000){fclose(file);file=nullptr;return;}
  chunks.reserve(n);
  UINT start=8+10*n;
  if(measured){
   UINT count=0;if(fread(&count,4,1,file)!=1||!count||count>65535){fclose(file);file=nullptr;return;}
   owners.resize(count);start+=4+24*count;
   for(auto& a:owners){
    if(fread(a.name,1,24,file)!=24){fclose(file);file=nullptr;return;}a.name[23]=0;
    // A streamed lamp model is not proof the breakable post is standing.
    a.post=strstr(a.name,"nylamp")||strstr(a.name,"traflite")||strstr(a.name,"telgrphpole");
   }
  }
  for(UINT i=0;i<n;i++){
   short v[3];UINT count=0;
   if(fread(v,2,3,file)!=3||fread(&count,4,1,file)!=1||!count||count>65535)break;
   P o={v[0]*16.f+8,v[1]*16.f+8,v[2]*16.f+8};
   groups[bin(v[0],v[1])].push_back(int(i));chunks.push_back({o,start,count});
   start+=count*(measured?22:18);
  }
  if(measured){
   // Decor's original snw instances use the transposed placement too.
   // Opt their building categories out before either renderer starts its
   // worker, including when BuildingSnow is off. Keep glass and rooms.
   UINT tag[2]={};
   if(!fseek(file,start,SEEK_SET)&&fread(tag,4,2,file)==2&&tag[0]==0x444e494b&&tag[1]<=256){
    for(UINT i=0;i<tag[1];i++){
     char name[16];if(fread(name,1,16,file)!=16)break;
     for(size_t k=0;k<Decor::kinds.size();k++)
      if(!strncmp(name,Decor::kinds[k].name,16))Decor::mine[k]=true;
    }
   }
   if(!enabled){fclose(file);file=nullptr;groups.clear();chunks.clear();owners.clear();}
  }
  if(!measured)if(FILE* map=open("seamsCM.bin")){
   UINT header[3]={};
   if(chunks.size()==n&&fread(header,4,3,map)==3&&header[0]==0x34535649&&
      header[1]==n&&header[2]==(start-8-10*n)/18&&header[2]<=6000000){
    seams.resize(header[2]);
    if(fread(seams.data(),1,seams.size(),map)!=seams.size()||fgetc(map)!=EOF)seams.clear();
   }
   fclose(map);
   Log("exterior seam masks %u",UINT(seams.size()));
  }
 }
 {wchar_t ini[MAX_PATH*2];SnowStuff::file(ini,L"VIWinter\\VIWinter.ini");icicles=GetPrivateProfileIntW(L"Winter",L"Icicles",1,ini)!=0;}
 FILE* t=open("props.bin");
 if(t){
  UINT h[3];
  while(fread(h,4,3,t)==3&&loose.size()<1024&&h[1]<=20000&&h[2]<=800){
   if(fseek(t,20*h[1],SEEK_CUR))break;
   std::vector<P> tri(3*h[2]);
   if(fread(tri.data(),12,tri.size(),t)!=tri.size())break;
   loose.emplace_back();auto& l=loose.back();l.hash=h[0];Yard::known.push_back(h[0]);
   l.cluster=h[0]==0x169ef191&&h[2]==770;
   l.bag=h[2]==242&&(h[0]==0x744c879a||h[0]==0x82132327||h[0]==0xbf486370||h[0]==0x58c35d28);
   for(auto p:tri)if(p.z>2.6f)l.high=true;
   l.tri.swap(tri);
  }
  fclose(t);Yard::readPosts();std::sort(Yard::known.begin(),Yard::known.end());Yard::asked=true;
 }
 Objects::load();
 Log("exterior shelves %u loose models %u",UINT(chunks.size()),UINT(loose.size()));
}
// Snow on a ledge is as deep as the ledge is wide, and round at its rim. The
// roofs' depth on a 40 cm pilaster made planks that seemed nailed to the wall.
struct Strip{int faces=0;bool done=false;float w=9;int k=1;int from=0,to=0,wall=0,last=0;float foot=0,head=0;};       // free rim from..to, edges at a wall wall..last; foot, head: a sill that climbs to the glass, height of its free rim and of its back (equal = a flat one)
#include "Cushion.h"
static float brim(P p,const P* rim,int from,int to,float least=-1e9f,float longer=0){
 float best=9;
 for(int i=from;i<to;i+=2){
  if(rim[i].z<least||rim[i+1].z<least)continue;
  float ax=rim[i].x,ay=rim[i].y,ex=rim[i+1].x-ax,ey=rim[i+1].y-ay,l=ex*ex+ey*ey;
  if(l<longer*longer)continue;
  float t=l>1e-8f?sat(((p.x-ax)*ex+(p.y-ay)*ey)/l):0,dx=p.x-ax-t*ex,dy=p.y-ay-t*ey;
  best=std::min(best,dx*dx+dy*dy);
 }
 return sqrtf(best);
}
#ifdef CAPLAB_OUTSIDE
static void (*auditEdge)(P,P,P,P,int,int,const Vtx*,const Mesh&,size_t)=nullptr;
#endif
static void ledge(Mesh& b,const P* v,const Strip& s,P origin,const P* rim,unsigned open,bool stitch){
 const int k=std::max(2,s.k);const float round_=std::min(.13f,.34f*s.w);
 auto cap=[&](P p){
  float x=origin.x+p.x,y=origin.y+p.y;
  float patch=Snow::noise(x*.67f,y*.67f),roll=Snow::noise(x*2.9f+y*.7f,y*2.9f-x*.7f);
  float broad=Snow::noise(x*.218f-y*.119f,y*.218f+x*.119f);
  float drift=Snow::smooth(.14f+.62f*broad+.45f*(patch-.37f));
  float full=.039f+.047f*drift+.015f*patch+roof(x,y,origin.z+p.z)*(.045f+.135f*drift);
  const bool top=s.last==s.wall&&s.w<.6f;                   // a parapet, a wall: free on both sides, it carries a real cap that is seen from the street
  float h=std::min(top?.15f:.115f,std::min((top?full+.04f:full)*deep,(top?.66f:.32f)*s.w*(.62f+.34f*patch+.3f*roll)*deep));
  // round towards the free side, banked up where a wall stands behind
  float e=1-sat(brim(p,rim,s.from,s.to)/round_);
  if(s.faces==1)h=std::min(h,.014f);
  if(s.last>s.wall){float near_=1-sat(brim(p,rim,s.wall,s.last)/std::min(.3f,.8f*s.w));h*=1+.25f*near_*near_;}
  // A vertical skirt occupying the beam's painted face fights the game
  // depth, particularly after reconstructing log depth. Roll onto the
  // supporting top instead. Keep an actual 2-4 mm clearance at its rim.
  const float stone=p.z;
  if(s.head>s.foot){                                       // one drift from the front of the sill to the glass, whatever steps and slopes the stone has below it: as deep on each of them it looked like stacked plates
   const float front_=brim(p,rim,s.from,s.to,-1e9f,.25f),free_=e>.999f||front_>8.5f?brim(p,rim,s.from,s.to):front_,back=brim(p,rim,s.wall,s.last,s.head-.03f),t=back>8.5f?0:free_/std::max(.001f,free_+back),in=1-sat(free_/.09f);
   p.z=std::max(s.foot+(.030f+.020f*broad)*std::min(1.4f,deep)*sqrtf(1-in*in)+(s.head-s.foot-.022f)*Snow::smooth(t),stone+(e>.999f?0:.004f));
  }else p.z+=e>.999f&&s.faces>1?.0005f:std::max(.002f,h*sqrtf(std::max(0.f,1-e*e))+.002f*roll);
  float tint=.868f+.059f*patch+.032f*broad+.039f*drift;
  DWORD tone=col(tint*.968f,tint*.989f,tint);
  if(s.faces>1&&e>.999f)tone^=2u<<24;
  return Vtx{p,tone,Snow::uv(x),Snow::uv(y)};
 };
 Vtx g[15];auto at=[&](int i,int j){return i*(k+1)-i*(i-1)/2+j;};
 for(int i=0;i<=k;i++)for(int j=0;j<=k-i;j++)g[at(i,j)]=cap(v[0]+(v[1]-v[0])*(float(i)/k)+(v[2]-v[0])*(float(j)/k));
 for(int i=0;i<k;i++)for(int j=0;j<k-i;j++){
  b.insert(b.end(),{g[at(i,j)],g[at(i+1,j)],g[at(i,j+1)]});
  if(i+j<k-1)b.insert(b.end(),{g[at(i+1,j)],g[at(i+1,j+1)],g[at(i,j+1)]});
 }
 // The survey has dropped the thinnest slivers of a top: slits up to 7 cm wide, dark between two banks of snow. The snow reaches 8 cm on there, 12 mm lower: under a neighbour it is not seen, over a slit it closes it.
 if(open){const P up=(v[1]-v[0]).cross(v[2]-v[0]);for(int e=0;e<3;e++)if(open&(1u<<e)){const P a=v[e],d=v[(e+1)%3]-a;P o=d.cross(up);const float l=o.len();if(l<1e-6f)continue;o=o*(.08f/l);
#ifdef CAPLAB_OUTSIDE
  const size_t firstLip=b.size();
#endif
  // A fresh cap() at the midpoint of a long chord can fall below it.
  // Use the actual edge vertices and carry the same profile across the slit.
  if(stitch){
   Vtx prev,lip;
   for(int i=0;i<=k;i++){
    // Directed boundary of the triangular grid: A->B, B->C, C->A.
    const Vtx in=g[e==0?at(i,0):e==1?at(k-i,i):at(0,k-i)];
    Vtx out=in;out.p=out.p+o;out.p.z-=.012f;
    if(i)b.insert(b.end(),{prev,lip,in,in,lip,out});
    prev=in;lip=out;
   }
  }else{
  const int m=std::max(1,std::min(6,int(ceilf(d.len()/.35f))));Vtx was[2];for(int i=0;i<=m;i++){const P p=a+d*(float(i)/m);Vtx in=cap(p),out=cap(p+o);out.p.z-=.012f;if(i)b.insert(b.end(),{was[0],was[1],in,in,was[1],out});was[0]=in;was[1]=out;}}
#ifdef CAPLAB_OUTSIDE
  if(auditEdge) auditEdge(origin,a,d,o,e,k,g,b,firstLip);
#endif
 }}
}
#include "Roofs.h"
// Low roofs, porches and awnings (bit 7 of the mask, tools/winter/city/eavebits.py): the quilt has crept over the edge. A soft lip with a
// wavy lower rim, and icicles in groups where the melt water runs to. Only laid for cells near the camera.
static void eave(Mesh& b,P a,P c,P face,P origin,float w){
 const P e=c-a;const float L=sqrtf(e.x*e.x+e.y*e.y);if(L<.25f||fabsf(e.z)>.9f*L)return;
 const P out{e.y/L,-e.x/L,0},along=e*(1/L);const bool drips=icicles&&fabsf(e.z)<.15f*L&&face.x*out.x+face.y*out.y>-.03f*face.len();
 const float k=std::min(1.f,w/.6f)*std::max(.35f,std::min(1.35f,.35f+.65f*deep)),reach=L;const int m=std::max(1,int(reach/.15f+.5f));
 Vtx was[5];
 for(int i=0;i<=m;i++){
  const P p=a+along*(reach*i/m);const float x=origin.x+p.x,y=origin.y+p.y;
  const float patch=Snow::noise(x*.67f,y*.67f),broad=Snow::noise(x*.218f-y*.119f,y*.218f+x*.119f),drift=Snow::smooth(.14f+.62f*broad+.45f*(patch-.37f));
  const float lobe=Snow::noise(x*1.7f-y*.5f+31,y*1.7f+x*.5f+9),wave=powf(fabsf(sinf((x*along.x+y*along.y)*6.6f+4.2f*Snow::noise(x*.9f+11,y*.9f+4))),.75f);
  float h=(.039f+.047f*drift+.015f*patch+roof(x,y,origin.z+p.z)*(.045f+.135f*drift))*deep;if(w<1.2f)h=std::min(.24f,std::min(1.25f*h,(.03f+.29f*w)*(.87f+.34f*patch)*(.55f+.45f*deep)));
  if(w>=1.2f){const float q9=Roofs::at(x,y);if(q9>=0)h=std::max(.012f,q9*deep);}
  const float over=std::min(.015f,(.007f+.004f*lobe+.003f*wave)*k),drop=(.003f+.009f*wave*lobe)*k,tone=.868f+.059f*patch+.032f*broad+.039f*drift;
  const P q[5]={{p.x-out.x*.006f,p.y-out.y*.006f,p.z+.80f*h},{p.x+out.x*.55f*over,p.y+out.y*.55f*over,p.z+.80f*h},{p.x+out.x*over,p.y+out.y*over,p.z+.38f*h-.2f*drop},{p.x+out.x*.86f*over,p.y+out.y*.86f*over,p.z-drop},{p.x-out.x*.01f,p.y-out.y*.01f,p.z-.55f*drop-.012f}};
  const float shade[5]={1,.99f,.945f,.885f,.80f};Vtx now[5];
  for(int j=0;j<5;j++){const float t=tone*shade[j];now[j]=Vtx{q[j],col(t*.968f,t*.989f,t)^(j==3?2u<<24:0u),Snow::uv(x),Snow::uv(y)+.011f*j};}
  if(i)for(int j=0;j<4;j++)b.insert(b.end(),{was[j],now[j],was[j+1],now[j],now[j+1],was[j+1]});
  if(i==0||i==m)for(int j=1;j<4;j++)b.insert(b.end(),{now[0],now[j],now[j+1]});
  for(int j=0;j<5;j++)was[j]=now[j];
  if(!drips||i==0||i==m||lobe<.58f||wave<.6f||Snow::wetness()<.28f)continue;
  const float group=Snow::noise(x*.62f+y*.2f+71,y*.62f-x*.2f+17);const unsigned seed=unsigned(int(floorf(x*37))*73856093)^unsigned(int(floorf(y*37))*19349663)^unsigned(int(floorf((origin.z+p.z)*3))*83492791);
  if(group<.40f||hash(seed)>.34f+1.3f*(group-.40f))continue;
  const float u=hash(seed+1),len=std::min(.62f,(.09f+.62f*u*u)*std::min(1.f,.45f+2.2f*(group-.40f)))*std::min(1.f,w/.35f)*std::min(1.2f,deep),fat=.004f+.005f*std::min(1.f,len/.45f);
  P o=p+along*((hash(seed+2)-.5f)*.16f)+out*(.5f*over);o.z-=.45f*drop;P tip=o;tip.z-=len;tip.x+=(hash(seed+3)-.5f)*.012f;const P neck=o+(tip-o)*.45f;
  const Vtx end{tip,col(.70f,.73f,.76f)^(1u<<24),Snow::uv(x),Snow::uv(y)+.05f};
  for(int j=0;j<4;j++){
   auto ring=[&](P at,float r,int n,float t){const float g=1.5708f*n+.6f*u;return Vtx{at+P{cosf(g)*r,sinf(g)*r,0},col(t*.96f,t*.985f,t),Snow::uv(x),Snow::uv(y)+(at.z-o.z)*.05f};};
   const Vtx r0=ring(o,fat,j,.86f),r1=ring(o,fat,j+1,.86f),n0=ring(neck,fat*.52f,j,.79f),n1=ring(neck,fat*.52f,j+1,.79f);
   b.insert(b.end(),{r0,n0,r1,r1,n0,n1,n0,end,n1});
  }
 }
}
// Which faces of a section belong to one ledge, and how wide that is.
static std::vector<Strip> strips;static std::vector<int> stripOf;static std::vector<P> rims;static std::vector<unsigned char> rimBits,openBits,joined;      // openBits: edges where a neighbour should lie and none does
static void survey(const std::vector<short>& raw,size_t first){
 const int n=int(raw.size()/9);strips.clear();stripOf.assign(n,-1);rims.clear();rimBits.assign(n,0);openBits.assign(n,0);
 static std::unordered_map<uint64_t,int> ids;static std::unordered_map<uint64_t,unsigned> uses;static std::vector<int> up;ids.clear();uses.clear();up.resize(n);
 auto pt=[&](int i){const short* v=&raw[i*3];return P{v[0]*.002f,v[1]*.002f,v[2]*.002f};};
 auto root=[&](int a){while(up[a]!=a){up[a]=up[up[a]];a=up[a];}return a;};
 auto flat=[&](int f){
  if(!seams.empty()&&(seams[first+f]&8))return false;
  P w=(pt(3*f+1)-pt(3*f)).cross(pt(3*f+2)-pt(3*f));return w.z>.56f*w.len();
 };
 // A point shared at the end of two bars is not a bridge between them.
 auto edge=[&](int f,int j){return seam(pt(3*f+j),pt(3*f+(j+1)%3));};
 for(int f=0;f<n;f++){
  up[f]=f;if(!flat(f))continue;
  for(int j=0;j<3;j++){
   auto key=edge(f,j);++uses[key];auto a=ids.emplace(key,f);
   if(!a.second&&kinds[a.first->second]==kinds[f])up[root(f)]=root(a.first->second);
  }
 }
 // ledgejoin: a parapet cut into slivers has corners in the middle of its neighbours' edges, so no edge is found twice: every sliver was a ledge of its own, its snow rounded off to nothing at each cut and the
 // stone lay open in long holes with sharp ends (Dukes 1066 784, Snow1605). The survey knows where a neighbour lies (bits 0..2 of the mask): such edges are no rim, and pieces that touch along one are one ledge.
 // Only for long narrow tops (under .95 m, over 4 m) that were in pieces: landings, stairs and wide roofs keep what they had.
 static std::vector<unsigned char> bare;static std::vector<int> old;bare.assign(n,0);joined.assign(n,seams.empty()?0:1);auto inner=[&](int f,int j){return joined[f]&&!(bare[f]>>j&1)&&T_ledgejoin>.5f&&!seams.empty()&&(seams[first+f]>>j&1)&&!(seams[first+f]>>(4+j)&1);};
 if(T_ledgejoin>.5f&&!seams.empty()){
  // What lies just outside of an edge: 6 mm, 45 mm and 90 mm away, at three places along it. The banks of a slit are not parallel, one is often a saw.
  old=up;static std::vector<int> lone;static std::vector<std::pair<int,int>> cells;lone.clear();cells.clear();static constexpr int GN=64;auto cell=[](float x){return std::max(0,std::min(GN-1,int((x+8)*4)));};
  for(int f=0;f<n;f++)if(flat(f))for(int j=0;j<3;j++)if(inner(f,j)&&uses[edge(f,j)]==1&&(pt(3*f+(j+1)%3)-pt(3*f+j)).len()>.02f)lone.push_back(3*f+j);
  if(!lone.empty()){
   for(int f=0;f<n;f++)if(flat(f)){const P a=pt(3*f),b=pt(3*f+1),c=pt(3*f+2);const int x1=cell(std::max({a.x,b.x,c.x})),y0=cell(std::min({a.y,b.y,c.y})),y1=cell(std::max({a.y,b.y,c.y}));for(int x=cell(std::min({a.x,b.x,c.x}));x<=x1;x++)for(int y=y0;y<=y1;y++)cells.push_back({y*GN+x,f});}
   std::sort(cells.begin(),cells.end());}
  auto under=[&](P p,int self){for(auto it=std::lower_bound(cells.begin(),cells.end(),std::pair<int,int>(cell(p.y)*GN+cell(p.x),0));it!=cells.end()&&it->first==cell(p.y)*GN+cell(p.x);++it){const int f=it->second;if(f==self)continue;
    const P a=pt(3*f),u=pt(3*f+1)-a,v=pt(3*f+2)-a,q=p-a;const float D=u.x*v.y-u.y*v.x;if(D<1e-7f)continue;const float r=(q.x*v.y-q.y*v.x)/D,t=(u.x*q.y-u.y*q.x)/D;if(r<-1e-4f||t<-1e-4f||r+t>1.0001f)continue;
    if(fabsf(u.z*r+v.z*t-q.z)<.05f)return f;}return -1;};
  for(int o:lone){const int f=o/3,j=o%3;const P a=pt(o),b=pt(3*f+(j+1)%3),d=b-a;const float l=sqrtf(d.x*d.x+d.y*d.y);if(l<.01f)continue;const P out{d.y/l,-d.x/l,0};int met=0,gap=0;
   for(float t:{.2f,.5f,.8f}){int g=under(a+d*t+out*.006f,f);const bool touch=g>=0;if(!touch){g=under(a+d*t+out*.045f,f);if(g<0)g=under(a+d*t+out*.09f,f);}if(g<0)continue;(touch?met:gap)++;if(kinds[f]==kinds[g])up[root(f)]=root(g);}
   // Nothing across it: a slit the survey has left, if the other bank is there; the end of the section; or simply the rim, whatever the mask says.
   const bool end=(fabsf(fabsf(a.x)-8)<.01f&&fabsf(d.x)<.01f)||(fabsf(fabsf(a.y)-8)<.01f&&fabsf(d.y)<.01f);if(gap)openBits[f]|=1u<<j;else if(!met&&!end)bare[f]|=1u<<j;}
  struct Top{double n=0,x=0,y=0,xx=0,xy=0,yy=0,area=0,rim=0;float c=1,s=0,lo=1e9f,hi=-1e9f;int first=-1;bool parts=false;};static std::unordered_map<int,Top> tops;tops.clear();auto was=[&](int a){while(old[a]!=a){old[a]=old[old[a]];a=old[a];}return a;};
  if(!lone.empty()){
   for(int f=0;f<n;f++)if(flat(f)){Top& t=tops[root(f)];const int o=was(f);if(t.first<0)t.first=o;else if(t.first!=o)t.parts=true;t.area+=.5*(pt(3*f+1)-pt(3*f)).cross(pt(3*f+2)-pt(3*f)).len();
    for(int j=0;j<3;j++){const P p=pt(3*f+j);t.n++;t.x+=p.x;t.y+=p.y;t.xx+=p.x*p.x;t.xy+=p.x*p.y;t.yy+=p.y*p.y;if(uses[edge(f,j)]==1&&!inner(f,j))t.rim+=(pt(3*f+(j+1)%3)-p).len();}}
   for(auto& it:tops){Top& t=it.second;const double mx=t.x/t.n,my=t.y/t.n;const float a=.5f*float(atan2(2*(t.xy/t.n-mx*my),t.xx/t.n-mx*mx-(t.yy/t.n-my*my)));t.c=cosf(a);t.s=sinf(a);}
   for(int f=0;f<n;f++)if(flat(f)){Top& t=tops[root(f)];for(int j=0;j<3;j++){const P p=pt(3*f+j);const float l=p.x*t.c+p.y*t.s;t.lo=std::min(t.lo,l);t.hi=std::max(t.hi,l);}}
  }
  static std::vector<int> now;now.resize(n);for(int f=0;f<n;f++){now[f]=root(f);auto t=tops.find(now[f]);bool yes=false;if(t!=tops.end()&&flat(f)){const Top& a=t->second;const float l=a.hi-a.lo,w=std::min(float(a.area)/std::max(.02f,l),a.rim>0?float(2*a.area/a.rim):9.f);yes=a.parts&&l>4&&w<.95f;}joined[f]=yes;if(!yes)openBits[f]=0;}
  for(int f=0;f<n;f++)up[f]=joined[f]?now[f]:was(f);
 }
 struct Sum{double n=0,x=0,y=0,xx=0,xy=0,yy=0,area=0;float c=1,s=0,lo=1e9f,hi=-1e9f,edge=0,rim=0;int id=-1;};
 static std::unordered_map<int,Sum> sums;sums.clear();
 for(int f=0;f<n;f++)if(flat(f)){
  Sum& a=sums[root(f)];P p[3]={pt(3*f),pt(3*f+1),pt(3*f+2)};a.area+=.5*(p[1]-p[0]).cross(p[2]-p[0]).len();
  for(int j=0;j<3;j++){a.n++;a.x+=p[j].x;a.y+=p[j].y;a.xx+=p[j].x*p[j].x;a.xy+=p[j].x*p[j].y;a.yy+=p[j].y*p[j].y;const float l=(p[(j+1)%3]-p[j]).len();a.edge=std::max(a.edge,l);if(uses[edge(f,j)]==1&&!inner(f,j))a.rim+=l;}
 }
 for(auto& it:sums){Sum& a=it.second;double mx=a.x/a.n,my=a.y/a.n;float t=.5f*float(atan2(2*(a.xy/a.n-mx*my),a.xx/a.n-mx*mx-(a.yy/a.n-my*my)));a.c=cosf(t);a.s=sinf(t);}
 for(int f=0;f<n;f++)if(flat(f)){Sum& a=sums[root(f)];for(int j=0;j<3;j++){P p=pt(3*f+j);float l=p.x*a.c+p.y*a.s;a.lo=std::min(a.lo,l);a.hi=std::max(a.hi,l);}}
 for(auto& it:sums){Sum& a=it.second;float w=float(a.area)/std::max(.02f,a.hi-a.lo);if(joined[it.first]&&T_ledgejoin>.5f&&a.rim>0)w=std::min(w,2*float(a.area)/a.rim);if(w>=1.2f)continue;      // a parapet that turns the corner: its length is that of its rims
  
  a.id=int(strips.size());Strip s;s.w=w;s.k=w<.2f?1:std::max(2,std::min(3,int(ceilf(a.edge/.6f))));strips.push_back(s);}
 auto wall=[&](int f,int j){return !seams.empty()&&(seams[first+f]>>(4+j)&1)!=0;};
 for(int f=0;f<n;f++)if(flat(f)){
  int id=sums[root(f)].id;stripOf[f]=id;if(id>=0)strips[id].faces++;
  for(int j=0;j<3;j++){if(uses[edge(f,j)]==1&&!inner(f,j))rimBits[f]|=1u<<j;}
 }
 static std::vector<std::pair<int,int>> order;order.clear();
 for(int f=0;f<n;f++)if(stripOf[f]>=0)for(int j=0;j<3;j++)if(rimBits[f]&(1u<<j))order.push_back({2*stripOf[f]+wall(f,j),3*f+j});
 std::sort(order.begin(),order.end());
 for(auto& o:order){int f=o.second/3,j=o.second%3;Strip& s=strips[o.first/2];int &a=o.first&1?s.wall:s.from,&b=o.first&1?s.last:s.to;
  if(b==0)a=int(rims.size());rims.push_back(pt(3*f+j));rims.push_back(pt(3*f+(j+1)%3));b=int(rims.size());}
 for(auto& s:strips){if(s.faces==1)s.k=3;      // give a lone triangle an interior sample
  if(s.faces<3||s.w>.7f||s.last==s.wall||s.from==s.to)continue;float lo=0,hi=-1e9f,all=0;for(int i=s.from;i<s.to;i+=2){const float l=(rims[i+1]-rims[i]).len();lo+=l*.5f*(rims[i].z+rims[i+1].z);all+=l;}for(int i=s.wall;i<s.last;i+=2)if(fabsf(rims[i].z-rims[i+1].z)<.02f)hi=std::max(hi,rims[i].z);
  if(all>0&&hi-lo/all>.04f&&hi-lo/all<.40f){s.foot=lo/all;s.head=hi;}}
}
// Bit 7 of the class (tools/winter/fitLedges.py): the ground's own pieces carry snow there with its real height. Only one of the two is drawn, at any distance: beyond
// 27 m both were, a few centimetres apart, though the ground reaches 290 m. They flickered through each other, shut the lanes of the bridges with flat white plates and laid a second shadow (Snow1402, Snow1403).
static const bool once9=!getenv("SNOW_TWICE");
static bool readCell(Resident& r,const Section& c,std::vector<short>& raw,bool fine){
 if(fseek(file,c.pos,SEEK_SET))return false;
 kinds.assign(c.num,0);deckOf.assign(c.num,0);twinOf.assign(c.num,0);r.models.clear();r.decks.clear();
 if(!measured)return fread(raw.data(),2,raw.size(),file)==raw.size();
 struct Face{short v[9];BYTE mask,kind;unsigned short model;};static_assert(sizeof(Face)==22);
 static std::vector<Face> faces;faces.resize(c.num);
 if(fread(faces.data(),sizeof(Face),c.num,file)!=c.num)return false;
 seams.resize(c.num);
 for(UINT i=0;i<c.num;i++){
  const Face& q=faces[i];memcpy(raw.data()+9*i,q.v,18);
  if(q.model>=owners.size())return false;
  bool twin=(q.kind&128)!=0;if(q.kind&64){const float x=c.o.x+.002f*(q.v[0]+q.v[3]+q.v[6])/3,y=c.o.y+.002f*(q.v[1]+q.v[4]+q.v[7])/3;const DeckAt at={Snow::Land::tileAt(x,y),Snow::Land::switchAt(x,y)};twin=fromAbove(at);bool had=at.z<-1e8f;for(auto& d:r.decks)had|=d.tile==at.tile;if(!had)r.decks.push_back(at);}
  kinds[i]=q.kind&63;deckOf[i]=(q.kind&64)!=0;twinOf[i]=twin&&!kinds[i]&&!(q.mask&8)&&nearModel(q.model);seams[i]=q.mask|(nearModel(q.model)&&!(twin&&(fine||once9))?0:8);
  if(!q.model){
   // Wire segments in the legacy survey have no receiver ID. Do not
   // span the sky on a 3 cm ribbon when we cannot see its carrier.
   auto at=[&](int j)->P{return {q.v[j]*.002f,q.v[j+1]*.002f,q.v[j+2]*.002f};};
   const P u=at(3)-at(0),v=at(6)-at(0);
   float l=std::max(u.len(),std::max(v.len(),(v-u).len()));
   if((l>1.1f&&u.cross(v).len()<.052f*l)||(l<.32f&&std::max(fabsf(u.z),fabsf(v.z))>.07f))seams[i]|=8;
  }
  if(q.model)r.models.push_back(q.model);
  if(Objects::on&&!(seams[i]&8)&&Objects::covers(q.model,q.v,c.o))seams[i]|=8;                                  // the thing has its own cap there; the class bits above stay as they were
 }
 std::sort(r.models.begin(),r.models.end());r.models.erase(std::unique(r.models.begin(),r.models.end()),r.models.end());
 return true;
}
#include "Awnings.h"
static void lay(Resident& r,const Section& c,const std::vector<short>& raw,bool fine,bool rx){
   r.fine=fine;r.eaves=0;if(&c>=chunks.data()&&&c<chunks.data()+chunks.size())r.id=int(&c-chunks.data());r.state=signature(r,&r==&job.r?job.base:0);r.brinks.clear();
   static Mesh desk;desk.clear();r.gen++;r.deep=deep;Roofs::late=false;UINT relief=0;auto shaped=[&](size_t was){const size_t n=(desk.size()-was)/3;relief+=UINT(n>4?n-4:0);};      // relief: what the shape of the roofs costs in triangles over an even layer. It counts beside the allowance like the things, or sections further off went without any snow for it
   auto decode=[](const short* v)->P{return {v[0]*.002f,v[1]*.002f,v[2]*.002f};};
   if(seams.empty()){
    edgeUse.clear();for(size_t j=0;j<raw.size();j+=9)countFace(decode(&raw[j]),decode(&raw[j+3]),decode(&raw[j+6]));
   }
   size_t face=measured?0:(c.pos-8-10*chunks.size())/18;
   survey(raw,face);
   if(T_awning>.5f)awnings(desk,c.o,raw,fine);
   const bool stitch=(rx?T_rxstitch:T_roofstitch)>.5f;
   r.stitchMode=0;
   static std::vector<BYTE> cut;static std::vector<float> share;cut.assign(strips.size(),0);share.assign(2*strips.size(),0);
   if(T_roofs>.5f&&!seams.empty())for(size_t k=0;k<raw.size()/9;k++){const int s=stripOf[k];if(s<0||cut[s]||kinds[k]||deckOf[k]||(seams[face+k]&8))continue;const short* q=&raw[9*k];      // slivers of a roof at the end of the ground's sheet
    const P a=decode(q),e=decode(q+3)-a,g=decode(q+6)-a,w=e.cross(g);const bool one=T_ledgejoin>.5f&&joined[k],by=w.z>.94f*w.len()&&Roofs::beside(c.o+a+(e+g)*(1.f/3));if(!one){if(by)cut[s]=1;}else share[2*s+by]+=w.len();}
   if(T_ledgejoin>.5f)for(size_t s=0;s<cut.size();s++)if(share[2*s+1]>share[2*s])cut[s]=1;      // joined strips are long: one sliver at the ground's sheet does not make a roof of a whole parapet
   for(size_t j=0;j<raw.size();j+=9,face++){
    unsigned mask=seams.empty()?0:seams[face];
    {const short* q=&raw[j];if(Snow::Land::bare(c.o.x+(q[0]+q[3]+q[6])*(.002f/3),c.o.y+(q[1]+q[4]+q[7])*(.002f/3),c.o.z+(q[2]+q[5]+q[8])*(.002f/3)))continue;}      // of any kind: cap, narrow ledge, icicles, blowing edge, and first of all: the rim beside the ground's sheet (Roofs::seam) was laid before this was asked, strips in the air over the rink (Snow1577)
    if(mask&8){if(fine&&T_roofs>.5f&&!seams.empty()&&twinOf[face]){const size_t was=desk.size();Roofs::seam(desk,decode(&raw[j]),decode(&raw[j+3]),decode(&raw[j+6]),c.o,rx);shaped(was);}continue;}
    if(rx&&(mask&112)&&!kinds[j/9]){const P a=decode(&raw[j]),e=decode(&raw[j+3])-a,g=decode(&raw[j+6])-a,w=e.cross(g);if(w.z<.66f*w.len()&&std::max(fabsf(e.z),fabsf(g.z))<.3f)continue;}      // ray tracer: no snow on the slanted bottom rail of a window (54 degrees, 13 cm high): a grey band that mirrored the pane (police house, Snow1170 and Snow1172)
    const int strip=stripOf[j/9]>=0&&cut[stripOf[j/9]]&&!kinds[j/9]?-1:stripOf[j/9];
    if(strip>=0){
     Strip& s=strips[strip];if(s.done)continue;
     if(cushion(desk,s,c.o,rims.data(),kinds[j/9],fine)){s.done=true;continue;}
     // No solid replacement for a missing bar. An isolated half tread
     // retains only its own contact triangle.
     if(kinds[j/9]==2&&s.w>.09f)continue;
    }
    if((mask&136)==128&&!kinds[j/9]){
     const unsigned free_=rimBits[j/9]&~(mask&7u)&~(mask>>4&7u);const float w=stripOf[j/9]<0?1.5f:strips[stripOf[j/9]].w;
     if(free_&&w>=1.2f&&r.brinks.size()<16)for(int i=0;i<3;i++)if(free_&(1u<<i)){const P a=decode(&raw[j+3*i]),e=decode(&raw[j+3*((i+1)%3)])-a;const float l=e.len();if(l>1.5f&&fabsf(e.z)<.3f*l)r.brinks.push_back({a,e*(1/l),l});}
     if(free_&&w>=1.2f){r.eaves++;if(fine){P v[3]={decode(&raw[j]),decode(&raw[j+3]),decode(&raw[j+6])};if(!Snow::Land::gone(c.o.x+v[0].x,c.o.y+v[0].y,c.o.z+v[0].z))for(int i=0;i<3;i++)if(free_&(1u<<i))eave(desk,v[i],v[(i+1)%3],(v[1]-v[0]).cross(v[2]-v[0]),c.o,w);}}
    }
    if(kinds[j/9]&&strip<0)continue;
    if(strip>=0){P v[3]={decode(&raw[j]),decode(&raw[j+3]),decode(&raw[j+6])};const unsigned open=openBits[j/9];
     if(open)r.stitchMode=stitch?2:1;
     ledge(desk,v,strips[strip],c.o,rims.data(),open,stitch);continue;}
    const size_t was9=desk.size();if(T_roofs>.5f&&!deckOf[j/9]&&Roofs::skin(desk,decode(&raw[j]),decode(&raw[j+3]),decode(&raw[j+6]),c.o,fine&&(mask&128)?mask|7u:mask,fine,rx)){shaped(was9);continue;}
   if(!(mask&8))crust(desk,decode(&raw[j]),decode(&raw[j+3]),decode(&raw[j+6]),false,c.o,mask);
   }
   if(Roofs::late)r.deep=deep-1;      // the ground beside a roof is on its way from the disk: once more then
   r.things=Objects::lay(desk,c,fine)+relief;
   prepare(r,desk,c.o,rx);if(desk.capacity()>24000)Mesh().swap(desk);
}
static void emit(bool rx,const Item& a,Loose& l,int level,uint64_t hash){
 auto& b=l.mesh[level];auto& h=l.h[level];auto& ix=l.ix[level];
 if(!rx){addProp(a,b,ix);return;}
 if(!h){
  if(ix.empty()||!GroundShade::materials())return;
  if(l.soft[level])hash^=0x100000000ull;
  std::vector<remixapi_HardcodedVertex> v(b.size());std::vector<UINT> indices(ix.begin(),ix.end());
  for(size_t i=0;i<b.size();i++){
   const auto& u=b[i];auto& q=v[i];memcpy(q.position,&u.p,12);
   q.normal[0]=u.u;q.normal[1]=u.v;q.normal[2]=sqrtf(sat(1-u.u*u.u-u.v*u.v));
   q.texcoord[0]=u.p.x*.5f;q.texcoord[1]=(u.p.y+.5f*u.p.z)*.5f;
   float tone=(u.c&255)*T_ground/255.f;q.color=col(tone,tone,tone,l.bag||l.cluster?(u.c>>24)/255.f:1.f);
  }
  remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=v.data();t.vertices_count=UINT(v.size());
  t.indices_values=indices.data();t.indices_count=UINT(indices.size());t.material=GroundShade::mat[0];
  remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=hash;me.surfaces_count=1;me.surfaces_values=&t;
  auto start=Chunks::nowMs();auto result=g_rx->CreateMesh(&me,&h);noteTime(start);
  if(result!=REMIXAPI_ERROR_CODE_SUCCESS){h=nullptr;return;}
  Mesh().swap(b);std::vector<unsigned short>().swap(ix);
 }
 Keep::now=true;place(h,l.cluster||l.bag?7:2,a,nullptr,REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING);Keep::now=false;
}
static HANDLE jobBell=nullptr;
static DWORD WINAPI layer(void*){Short::guard("snow on buildings",[]{static std::vector<short> raw;for(;;){WaitForSingleObject(jobBell,INFINITE);if(!laying())continue;const Section& c=chunks[job.id];raw.resize(c.num*9);
 job.mesh=false;job.ok=readCell(job.r,c,raw,job.fine);if(job.ok)lay(job.r,c,raw,job.fine,false);job.state.store(2,std::memory_order_release);}});noHelper=true;job.state=0;return 0;}
static bool helps(){
 if(noHelper||!fast(64))return false;if(!jobBell){jobBell=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE h=jobBell?CreateThread(nullptr,0,layer,nullptr,0,nullptr):nullptr;if(!h){noHelper=true;return false;}SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);CloseHandle(h);}return true;}
static void send(int id,int slot,bool fine){job.id=id;job.slot=slot;job.fine=fine;job.base=Objects::on?Objects::state(chunks[id],fine):1;job.state.store(1,std::memory_order_release);SetEvent(jobBell);}
static void collect(){                                      // what the helper has finished goes to its cell, if the cell is still there
 if(job.state.load(std::memory_order_acquire)!=2)return;auto& r=pool[job.slot];auto& c=chunks[job.id];Resident& w=job.r;
 if(c.slot!=job.slot||r.id!=job.id)pending.clear();
 else if(!job.ok){if(!r.board.vb){c.slot=-1;r.id=-1;}}
 else{r.fine=w.fine;r.eaves=w.eaves;r.state=w.state;r.stitchMode=w.stitchMode;r.deep=w.deep;r.tris=w.tris;r.things=w.things;r.gen++;r.brinks.swap(w.brinks);r.decks.swap(w.decks);r.models.swap(w.models);r.mesh.swap(w.mesh);if(job.mesh){pending.dst=&r;pending.last=tick-4;}else release(r);}
 job.state=0;
}
static void begin(){static bool started=false;if(!started){started=true;index();Roofs::open();}}
static void render(IDirect3DDevice9* d3d,bool rx){
 begin();
 Standing::step();
 ++tick;const bool aside=!rx&&helps();if(!aside)untilLaid();collect();const bool busy9=laying();if(Objects::on&&!busy9)Objects::take();live.clear();order.clear();if(!rx)transfer(d3d);
 {const float want=std::min(1.9f,std::max(.35f,.45f+.55f*Snow::amount/.13f));if(!busy9&&fabsf(want-deep)>(Objects::on?.075f:.13f))deep=want;}
 int bx=int(floorf(f.cam.x/16)),by=int(floorf(f.cam.y/16));
 struct Candidate{float d;int id;};
 static std::vector<Candidate> queue;queue.clear();
 static float quality=1.f;
 static DWORD changed=GetTickCount();
 // Sustained load can change the distant radius. A single slow frame
 // cannot drop roofs and restore them on the following frame.
 DWORD current=GetTickCount();
 float goal=sat(f.detail);
 if(fabsf(goal-quality)>.125f&&current-changed>=800){
  changed=current;
  quality+=std::max(-.125f,std::min(.125f,goal-quality));
 }else if(fabsf(goal-quality)<=.125f)changed=current;
 const float clip=54+24*quality;
 if(enabled&&Snow::amount>.001f)for(int x=bx-5;x<=bx+5;x++)for(int y=by-5;y<=by+5;y++){
  auto list=groups.find(bin(x,y));if(list==groups.end())continue;
  for(int id:list->second){
   P v=chunks[id].o-f.cam;float d=v.dot(f.dir),dd=v.dot(v);if(dd>78.f*78.f||(!measured&&!Standing::section(UINT(id))))continue;      // no snow in the air where the building has not come in yet
   int slot=chunks[id].slot;
   // Grace band for a resident cell. Prefer it over an equally
   // distant newcomer until the camera moves several metres.
   bool kept=slot>=0&&tick-pool[slot].used==1;
   if(v.z<-14.f&&dd>(kept?40.f*40.f:33.f*33.f))continue;      // a roof far below: its model has snow of its own, and a layer that ends at a section lay on it as a patch
   if(kept)dd=std::max(0.f,dd-12.f*sqrtf(dd)+36.f);
   if(dd>clip*clip||d< -16||fabsf(v.dot(right))>19+1.42f*std::max(d,0.f)||fabsf(v.dot(up))>17+.92f*std::max(d,0.f))continue;
   queue.push_back({dd,id});
  }
 }
 std::sort(queue.begin(),queue.end(),[](Candidate a,Candidate b){return a.d==b.d?a.id<b.id:a.d<b.d;});
 // Quantise the distant triangle allowance. Avoid a cut toggling when
 // the dynamic quality controller changes by one eighth.
 unsigned budget=unsigned(24000+7000*floorf(quality*2.f)*.5f),built=0,used=0,props=0,mapped=0;
 for(auto it:queue){
  if(used>=90||budget==0)break;
  auto& c=chunks[it.id];
  bool nearView=it.d<24.f*24.f;
  if(c.slot<0&&c.num>budget&&used>2&&!nearView)continue;
  if(c.slot<0){
   if(built>=2||pending.dst||job.state)continue;
   int pick=-1;
   for(int j=0;j<192;j++){
    if(pool[j].id<0){pick=j;break;}
    if(tick-pool[j].used>5&&(pick<0||pool[j].used<pool[pick].used))pick=j;
   }
   if(pick<0)continue;
   auto& r=pool[pick];
   if(aside){
    if(r.id>=0)chunks[r.id].slot=-1;release(r);r.id=it.id;c.slot=pick;r.used=tick;r.tris=r.things=0;r.state=0;r.models.clear();r.decks.clear();r.brinks.clear();r.mesh.clear();
    send(it.id,pick,it.d<27.f*27.f);built++;continue;
   }
   static std::vector<short> raw;raw.resize(c.num*9);
   if(!readCell(r,c,raw,it.d<27.f*27.f))continue;
   if(r.id>=0)chunks[r.id].slot=-1;
   r.used=0;
   release(r);
   r.id=it.id;c.slot=pick;lay(r,c,raw,it.d<27.f*27.f,rx);
   built++;
  }
  {static float was=T_roofs,awn=T_awning;if(was!=T_roofs||awn!=T_awning){was=T_roofs;awn=T_awning;for(auto& q:pool)q.deep=-1;}}      // tune word roofs: lay all again
  auto& r=pool[c.slot];
  // While a new version is on its way the old one stays: a cell never blinks.
  auto keepOld=[&]{r.used=tick;if(r.board.vb){visible.push_back(&r);used++;}};
  if(pending.dst==&r||(job.state&&job.slot==c.slot)){keepOld();continue;}
  const bool changedModels=measured&&signature(r)!=r.state;
  const bool stitchChanged=r.stitchMode && r.stitchMode!=((rx?T_rxstitch:T_roofstitch)>.5f?2:1);
  const bool fine=r.fine?it.d<36.f*36.f:it.d<27.f*27.f;
  if((stitchChanged||changedModels||fabsf(r.deep-deep)>(Objects::on?.07f:.12f)||fine!=r.fine)&&built<2&&!pending.dst&&!job.state){            // it has snowed, or the cell has come near: lay it again
   if(aside){send(it.id,c.slot,fine);built++;keepOld();continue;}
   static std::vector<short> raw;raw.resize(c.num*9);
   if(!readCell(r,c,raw,fine))continue;
   if(rx)release(r);
   lay(r,c,raw,fine,rx);built++;
   if(pending.dst==&r){keepOld();continue;}
  }
  unsigned extra=nearView?3000u:(tick-r.used==1?850u:0u);
  const unsigned own=r.tris-std::min(r.tris,unsigned(r.things));if(own>budget+extra&&used>2)continue;                      // the things have been counted beside this allowance before as well
  r.used=tick;
  if(!r.tris)continue;
  if(rx){
   // Two-sided: with one side only the ray tracer looked through the snow from above and still let it shade what lies below: black sills, black canopies.
   Keep::now=true;place(r.h,2,{c.o,1,0,1,0},nullptr,REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING);Keep::now=false;
  }else if(r.board.vb)visible.push_back(&r);
  budget-=std::min(budget,own);used++;
 }
 if(Objects::on)props=Objects::pushed([&](Loose& l,int model,P p,float cs,float sn,float lies){int level=0;while(level<thicks-1&&lies>.5f*(thick[level]+thick[level+1]))level++;if(l.fin<0&&!l.made[level]&&laying())return;shape(l,level);emit(rx,{p,cs,sn,1,0},l,level,0x4956364500000000ull+model+(uint64_t(level)<<16));});
 else if(!Objects::had)for(int i=0;i<n&&props<44;i++)if(f.list[i].k==18||f.list[i].k==19){
  auto& a=f.list[i];unsigned model=unsigned(a.w);
  if(model>=loose.size())continue;
  auto& l=loose[model];P p=a.a;float cs=a.b.x,sn=a.b.y,lies=a.h>0?a.h:.001f;
  const int found=a.k==19?Yard::where(l.hash,int(model),l.tri,p,cs,sn,lies):1;if(!found)continue;
  if(found==2){
    auto& live=draws[key(p)];P diff=live.p-p;
    if(live.frame&&UINT(g_presents)-live.frame<=2&&diff.dot(diff)<=.0064f){
     p=live.p;cs=live.cs;sn=live.sn;
    }else{
     // Intact breakables can be rendered as map instances without handles.
     if(l.high||cs*cs+sn*sn<.99f)continue;
     mapped++;
    }
  }
  if(lies<.004f)continue;
  int level=0;while(level<thicks-1&&lies>.5f*(thick[level]+thick[level+1]))level++;
  if(!l.made[level]&&laying())continue;shape(l,level);emit(rx,{p,cs,sn,1,0},l,level,0x4956364500000000ull+model+(uint64_t(level)<<16));props++;
 }
 if(!rx)uploadProps(d3d);
 static DWORD report=0;
 if(GetTickCount()-report>5000){report=GetTickCount();size_t kb=0;for(auto& r:pool)kb+=r.mesh.capacity()*sizeof(Vtx)/1024;Log("shelves visible %u props %u mapped %u new %u, %u triangles left, %u KB",used,props,mapped,built,budget,UINT(kb));if(copies)Log("building snow %u uploads %.3f ms mean %.3f ms max %u KB card, IVL1 %d",copies,total/copies,high,video/1024,measured);copies=0;total=high=0;Yard::report();}
}
}
