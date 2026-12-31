// Snow on people. The game draws every piece of clothing with its own bones; right after such a draw the snow layer made from that very
// mesh (SnowCloth.h) goes the same way with the same bones, so it cannot lag, float or flicker.
//   FusionFix: noted at that draw and drawn with the ground and the cars, in the light of all our snow: the game's own light made it grey and teal
//   beside the white at his feet. (Into the G-buffer with the game's vertex shader only if that shader cannot be made.)
//   Remix: one mesh with bone weights, registered once per amount; each frame only the bones are sent.
// Who carries how much comes from the script (record 50, four times a second); between two records the drawn body itself is followed.
#include "SnowCloth.h"
#include <thread>
#include <condition_variable>
#include "Things.h"
namespace People {
struct Body{P at;float amount[3]={};Cloth::Key key;int hit=0;float wear=0;      // hit 1..12: where a snowball burst on him, wear 0..8: how far it has come off
 int id=0,mode=0;float knee=0;DWORD drawn=0;bool own=false;float aim[3]={};LONG taken=-1;P way={};};static volatile DWORD told=0;      // aim: what the script says, amount follows it within half a second
static std::mutex lock;constexpr int MOST=64;static Body body[MOST];static int bodies=0;static volatile bool any=false,wading=false;
#include "Knees.h"
static void take(const float* d,int n){                       // script thread, 10 floats a person: place, amounts 0..1 (fallen, picked up, powder height), handle, 1 = Niko, knee lift 0..1, 0 up / 1 down / 2.. = number of the pose in which somebody stays lying
 Body b[MOST];n=std::min(n,MOST);
 std::lock_guard<std::mutex> l(lock);const DWORD t=GetTickCount();
 for(int i=0;i<n;i++,d+=10){Body& q=b[i];q.at={d[0],d[1],d[2]};q.id=int(d[6]);q.own=d[7]>.5f;q.knee=d[8];q.mode=int(d[9]);q.key.still=q.mode>1?q.mode&4095:0;
  q.key.a=std::min(q.mode>1?7:6,std::max(0,int(d[3]*6+.5f)));const int worn=std::max(0,std::min(63,int(d[4]/32)));const float mark=d[4]-32*worn;q.hit=q.mode>1?0:std::max(0,std::min(12,int(mark*.5f)));q.wear=worn*.125f;q.key.b=std::min(3,std::max(0,int((mark-2*std::max(0,std::min(12,int(mark*.5f))))*3+.5f)));q.key.c=std::min(4,std::max(0,int(d[5]*4+.5f)));
  q.amount[0]=std::min(1.f,std::max(0.f,d[3]));q.amount[1]=std::min(1.f,std::max(0.f,mark-2*q.hit));q.amount[2]=std::min(1.f,std::max(0.f,d[5]));
  memcpy(q.aim,q.amount,12);for(int j=0;j<3;j++)q.amount[j]=0;
  for(int j=0;j<bodies;j++)if(body[j].id==q.id){const Body& o=body[j];memcpy(q.amount,o.amount,12);q.taken=o.taken;q.way=o.way;if(t-o.drawn<200&&(o.at-q.at).len()<.45f+.3f*o.way.len()){q.at=o.at;q.drawn=o.drawn;}      // the drawn body is newer than what the script knows; further away it is somebody else's
   // Remix has steps: an amount that hangs between two of them does not jump to and fro
   if(q.mode<2&&o.mode<2){auto stay=[](float now_,int& k,int was,int most){if(fabsf(now_-was)<.70f&&(was>0||now_<.5f))k=std::min(most,was);};stay(q.aim[0]*6,q.key.a,o.key.a,6);stay(q.aim[1]*3,q.key.b,o.key.b,3);stay(q.aim[2]*4,q.key.c,o.key.c,4);}}}
 memcpy((void*)body,b,sizeof(Body)*n);bodies=n;told=t;any=n>0;bool w=false;for(int i=0;i<n;i++)w=w||fabsf(b[i].knee)>.02f;wading=w;
}
// once a frame: nothing on a person appears or goes at once
static void ease(){static double last=0;const double t=nowMs();const float k=1-expf(-.0055f*float(std::min(250.,std::max(0.,t-last))));last=t;std::lock_guard<std::mutex> l(lock);
 for(int i=0;i<bodies;i++)for(int j=0;j<3;j++){float& a=body[i].amount[j];const float d=body[i].aim[j]-a;a=fabsf(d)<.002f?body[i].aim[j]:a+d*k;}}
// ---- which shader is bound: 1 rigid, 2 with bones; +4 deferred, +8 with face morphs
typedef HRESULT(__stdcall* SetVS)(IDirect3DDevice9*,IDirect3DVertexShader9*);static SetVS vsOg=nullptr;
struct Row{IDirect3DVertexShader9* s;int kind;};static Row row[4096]={};static int rows=0,peds=0;static int& bound=g_pedDraw;static IDirect3DVertexShader9* plain[2]={};static IDirect3DVertexShader9* now=nullptr;
static bool holds(const std::vector<DWORD>& d,const char* w){const char* a=(const char*)d.data();const size_t n=d.size()*4,m=strlen(w);for(size_t i=0;i+m<=n;i++)if(a[i]==w[0]&&!memcmp(a+i,w,m))return true;return false;}
static int learn(IDirect3DVertexShader9* s){
 UINT n=0;if(FAILED(s->GetFunction(nullptr,&n))||n<200||n>32768)return 0;std::vector<DWORD> d(n/4);if(FAILED(s->GetFunction(d.data(),&n)))return 0;
 bool dents=holds(d,"gBoneDamage"),bones=false,mark=false;int kind=2,in=0;      // by name, or (official FusionFix: no names in its shaders) by what is read: the bones from c64 on and the dents from c208 on
 for(size_t i=1;i<d.size();){const DWORD t=d[i],op=t&0xffff;if(op==0xffff)break;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}
  if(op==31){const DWORD use=d[i+1]&31,ix=(d[i+1]>>16)&15,reg=((d[i+2]>>28)&7)|((d[i+2]>>8)&0x18);if(reg==1)in++;if(reg==6&&use==5&&ix==7)kind|=4;if(reg==1&&use==0&&ix>0)kind|=8;}
  else if(op!=81)for(UINT j=2;j<=((t>>24)&15)&&i+j<d.size();j++){const DWORD q=d[i+j];if((q&0x80002000u)==0x80002000u&&(((q>>28)&7)|((q>>8)&0x18))==2){if((q&0x7ff)==64)bones=true;if((q&0x7ff)==208)mark=true;}}
  i+=1+((t>>24)&15);}
 if(!dents&&!(bones&&mark))return bones?64:0;      // 64: bones but no dents, the game's shader for loose hair (gta_hair_sorted_alpha); only skaters ask for it
 if(in>7)kind|=8;peds++;if(!(kind&8)&&!plain[kind>>2&1])plain[kind>>2&1]=s;return kind;
}
static HRESULT __stdcall vsHk(IDirect3DDevice9* d,IDirect3DVertexShader9* s){
 bound=0;g_looseHair=false;now=s;if((any||T_npc>.5f||T_hair>.5f||T_wear>.5f)&&s){unsigned i=(unsigned(size_t(s))>>4)*2654435761u>>20;while(row[i].s&&row[i].s!=s)i=(i+1)&4095;
  if(!row[i].s&&rows<3000){rows++;row[i].kind=learn(s);row[i].s=s;}bound=row[i].s?row[i].kind:0;if(bound==64){bound=0;g_looseHair=true;}}
 return vsOg(d,s);
}
// Remix: the mod keeps no copy of the vertex constants there. Only the ranges a person needs are kept.
static HRESULT __stdcall vcHk(IDirect3DDevice9* d,UINT at,const float* c,UINT n){
 if(any&&c&&(at<4||(at<208&&at+n>64))){const UINT m=std::min(n,256u-std::min(256u,at));memcpy(g_vsc[at],c,m*16);}
 return SetVSCF_og(d,at,c,n);
}
// ---- the game's meshes and our layers
struct Layer{int id=0;DWORD born=0;IDirect3DVertexBuffer9 *vb=nullptr,*sb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;remixapi_MeshHandle h=nullptr,core=nullptr;UINT nv=0,nt=0,used=0;bool ready=false,asked=false,powder=false,boot=false,soft=false;};      // core: the thick heaps of a soft layer (Remix)
// The mark of a snowball: vb = the cloth, sb = its eight stages and "gone", one after the other. Remix has a mesh for every stage instead.
struct Spot{int hit=0;IDirect3DVertexBuffer9 *vb=nullptr,*sb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;remixapi_MeshHandle h[Cloth::STAGES]={};UINT nv=0,nt=0,used=0,have=0;bool ready=false;};      // have: how many of the nine blocks are there
// Head and hair of somebody with a knitted hat: a copy of the game's corners in which nothing sticks through the wool (Skate::under). One for each head it goes with.
struct ReleaseVb{void operator()(IDirect3DVertexBuffer9* t)const{t->Release();}};struct Tucked{uint64_t head=0;UINT used=0;std::unique_ptr<IDirect3DVertexBuffer9,ReleaseVb> vb;};
struct Geo{bool farSnow=false;std::unique_ptr<Cloth::Pose> poses;P poseAt={};std::vector<Tucked> tucked;int posAt=0;int regions=-1;std::vector<Spot> spot;std::shared_ptr<Cloth::Src> src;Legs legs;signed char part[2][48],lead[2][Skate::Bones],finger[2][48];bool sorted[2]={};Skate::Fit fit[2];std::vector<Layer> layer;UINT used=0;bool bad=false;int bones=0;LONG frame=-1;P last={};int shown=-1;std::vector<float> uv;const void* own=nullptr;UINT ownN=0;uint64_t key=0;};
static std::unordered_map<uint64_t,Geo> geo;static UINT turn=0;static int drawn=0,draws=0,uploads=0,failed=0;static double spent=0,submitMs=0;
// Everything that takes time happens on the helper's thread: the shape, the indices, for Remix its kind of corners. The game's thread only copies, a piece a frame.
struct Raster{std::vector<remixapi_HardcodedVertex> v;std::vector<float> w;std::vector<uint32_t> i,t;};
struct Job{uint64_t g;UINT seed=0;int layerId=0;Cloth::Key k;int hit=0;bool rx=false,fabric=false,powder=false,boot=false,caps=false;int soft=0;float edge=.0085f;std::shared_ptr<Cloth::Src> s;      // caps and powder: only the grains round the snow (Remix)
 std::unique_ptr<Cloth::Lying> lie;std::unique_ptr<Cloth::Pose> pose;std::vector<Cloth::Vert> v;std::vector<Cloth::Seat> seat;std::vector<UINT> t;Cloth::MarkMesh m;std::vector<WORD> ix;std::vector<Raster> r;UINT nv=0,nt=0;double ms=0;};
static std::mutex jm;static std::condition_variable jc;static std::vector<std::unique_ptr<Job>> todo,done;static bool worker=false;
static DWORD plainWhite(DWORD c){return (DWORD(255*std::min(1.f,std::max(0.f,.5f+2.6f*(((c>>24)/255.f)-Cloth::EDGE)/Cloth::SPAN)))<<24)|0xffffff;}
static void corner(Raster& o,P p,const short* n,const unsigned char* w,const unsigned char* i,DWORD c){
 remixapi_HardcodedVertex v;memset(&v,0,sizeof v);memcpy(v.position,&p,12);for(int k=0;k<3;k++)v.normal[k]=n[k]/32767.f;v.texcoord[0]=(p.x+.6f*p.y)*2.3f;v.texcoord[1]=(p.z+.55f*p.y)*2.3f;v.color=plainWhite(c);o.v.push_back(v);for(int k=0;k<4;k++){o.w.push_back(w[k]/255.f);o.i.push_back(i[k]);}
}
static remixapi_MaterialHandle bootM=nullptr,powderM=nullptr,coatM=nullptr,softM=nullptr;
// Remix, the soft way: what lies thin is worked into the cloth's own surface as a decal, so it has a soft edge, lets the cloth show through, keeps still and makes no
// noise; only the heaps on top are a body of their own. The picture (coat_soft.dds) holds in its alpha V = (1+3 T^.8)/4, T = the share of cloth that is covered before
// this spot is. Remix takes corner times picture times four, and one minus that is the cover: 1-(1+3T^.8)/(1+3c^.8), nought where c<T. Two sheets on top of each other square
// what still shows through, so a heap is white in the middle and thin at its rim. Heaps: the same picture, cut where T is under their share.
static float early(float s){return 1+3*powf(std::max(0.f,s),.8f);}
static void softly(Job& j){const bool far_=(j.soft&4)!=0;const int mode=j.soft&3;
 j.r.resize(2);const float A=j.k.a/6.f*Cloth::GAIN;const size_t n=j.v.size();std::vector<float> c(n),q(n);std::vector<int> use(n,-1);Raster &thin=j.r[0],&thick=j.r[1];
 auto put=[&](Raster& o,const Cloth::Vert& p,float h,float u,float l){corner(o,p.p+P{p.n[0]/32767.f,p.n[1]/32767.f,p.n[2]/32767.f}*h,p.n,p.w,p.i,0);auto& v=o.v.back();const DWORD g=DWORD(255*l);v.color=(DWORD(255*std::min(1.f,std::max(0.f,u))+.5f)<<24)|g<<16|g<<8|g;v.texcoord[0]=p.u;v.texcoord[1]=p.v;};
 auto load=[&](size_t i){return A*(j.v[i].c>>24)/255.f;};auto fills=[&](size_t i,float m){return ((j.v[i].c>>8)&255)/255.f*Cloth::FILL*std::min(1.f,.5f*m);};
 for(size_t i=0;i<n;i++){const float m=load(i);c[i]=Cloth::coverOf(m);q[i]=Cloth::ss(.52f,.97f,c[i]);put(thin,j.v[i],.0022f+.5f*fills(i,m),(1-Cloth::ss(.45f,1.f,c[i]))/early(c[i]),.93f+.07f*(j.v[i].c&255)/255.f);}
 for(size_t i=0;i+2<j.t.size();i+=3){UINT a=j.t[i],b=j.t[i+1],d=j.t[i+2];if(std::max(c[a],std::max(c[b],c[d]))<.004f)continue;
  // Remix looks at a decal only from its front: clockwise as seen from outside (seen in Snow1057 s03). mode 2 lays the front alone, 1 both sides. far off: single grains are
  // smaller than a dot of the screen there, they are left out, and one sheet is enough.
  if(far_&&std::max(c[a],std::max(c[b],c[d]))<.10f)continue;
  const P N={float(j.v[a].n[0]+j.v[b].n[0]+j.v[d].n[0]),float(j.v[a].n[1]+j.v[b].n[1]+j.v[d].n[1]),float(j.v[a].n[2]+j.v[b].n[2]+j.v[d].n[2])};if((j.v[b].p-j.v[a].p).cross(j.v[d].p-j.v[a].p).dot(N)>0)std::swap(b,d);
  for(int two=0;two<(far_?1:2);two++){for(UINT k:{a,b,d})thin.t.push_back(k);if(mode==1)for(UINT k:{a,d,b})thin.t.push_back(k);}
  if(std::max(q[a],std::max(q[b],q[d]))<.02f)continue;
  for(UINT k:{a,b,d}){if(use[k]<0){use[k]=int(thick.v.size());const float m=load(k),up=Cloth::ss(0.f,.55f,q[k]);
    put(thick,j.v[k],.0026f+.5f*fills(k,m)*(1-up)+up*(Cloth::deepOf(m,((j.v[k].c>>16)&255)/255.f)+fills(k,m)),q[k]>.004f?.47f/early(q[k]):.60f,.93f+.07f*(j.v[k].c&255)/255.f);}thick.t.push_back(uint32_t(use[k]));}}
 j.nv=UINT(n+thick.v.size());j.nt=UINT((thin.t.size()+thick.t.size())/3);j.v=std::vector<Cloth::Vert>();j.t=std::vector<UINT>();
}
static void make(Job& j){
 if(!j.hit){if(j.caps)Cloth::caps(*j.s,j.v,j.t,j.pose.get(),j.edge,j.rx?nullptr:&j.seat,nullptr,!j.rx||j.soft);
  else if(j.powder)Cloth::powder(*j.s,j.k,j.v,j.t,j.boot);
  else if(j.rx&&!j.lie)Cloth::crystals(*j.s,j.k,j.seed,j.v,j.t);
  else if(j.fabric)Cloth::fabric(*j.s,j.k,j.v,j.t);
  else Cloth::build(*j.s,j.k,j.v,j.t,j.lie.get());j.nv=UINT(j.v.size());j.nt=UINT(j.t.size()/3);
  if(j.rx&&j.caps&&j.soft){softly(j);return;}
  // Remix: thickness and cover of this amount are worked out here, in FusionFix the shader does it (COAT)
  if(j.rx&&j.caps){j.r.resize(1);const float A=j.k.a/6.f*Cloth::GAIN;for(auto& q:j.v){const float load=A*(q.c>>24)/255.f,c=Cloth::coverOf(load),h=Cloth::deepOf(load,((q.c>>16)&255)/255.f)+((q.c>>8)&255)/255.f*Cloth::FILL*std::min(1.f,.5f*load)+.0009f;corner(j.r[0],q.p+P{q.n[0]/32767.f,q.n[1]/32767.f,q.n[2]/32767.f}*h,q.n,q.w,q.i,0);auto& o=j.r[0].v.back();
    const DWORD l=DWORD(255*(.86f+.14f*(q.c&255)/255.f));o.color=(DWORD(127.5f+127.5f*c)<<24)|l<<16|l<<8|l;o.texcoord[0]=q.u;o.texcoord[1]=q.v;}
   size_t o=0;for(size_t i=0;i+2<j.t.size();i+=3)if(std::max(j.r[0].v[j.t[i]].color>>24,std::max(j.r[0].v[j.t[i+1]].color>>24,j.r[0].v[j.t[i+2]].color>>24))>129)for(int q=0;q<3;q++)j.t[o++]=j.t[i+q];j.t.resize(o);j.nt=UINT(o/3);
   j.r[0].t.assign(j.t.begin(),j.t.end());j.v=std::vector<Cloth::Vert>();}
  else if(j.rx){j.r.resize(1);for(auto& q:j.v){corner(j.r[0],q.p,q.n,q.w,q.i,q.c);if(j.powder){auto& o=j.r[0].v.back();o.color=q.c|0xffffff;if(j.boot){o.texcoord[0]=q.u;o.texcoord[1]=q.v;}else Cloth::laid(q.p,o.texcoord[0],o.texcoord[1]);}}j.r[0].t.assign(j.t.begin(),j.t.end());j.v=std::vector<Cloth::Vert>();}else{j.v.shrink_to_fit();j.ix.assign(j.t.begin(),j.t.end());}
  j.t=std::vector<UINT>();return;}
 Cloth::buildMark(*j.s,j.hit,j.m);j.nv=UINT(j.m.v.size());j.nt=UINT(j.m.t.size()/3);if(!j.nt)return;
 if(!j.rx)j.ix.assign(j.m.t.begin(),j.m.t.end());
 else{j.r.resize(Cloth::STAGES);std::vector<int> use(j.nv);for(int w=0;w<Cloth::STAGES;w++){Raster& o=j.r[w];const Cloth::Stage* s=&j.m.s[size_t(j.nv)*w];std::fill(use.begin(),use.end(),-1);      // no dust there: only what is snow
   for(size_t i=0;i<j.m.t.size();i+=3){const UINT* q=&j.m.t[i];if(std::max(s[q[0]].c>>24,std::max(s[q[1]].c>>24,s[q[2]].c>>24))<DWORD(Cloth::EDGE*255))continue;
    for(int k=0;k<3;k++){int& u=use[q[k]];if(u<0){u=int(o.v.size());const Cloth::Base& b=j.m.v[q[k]];const float h=s[q[k]].n[3]/32767.f*Cloth::TALL;corner(o,b.p+P{b.d[0]/32767.f,b.d[1]/32767.f,b.d[2]/32767.f}*h,s[q[k]].n,b.w,b.i,s[q[k]].c);}o.t.push_back(uint32_t(u));}}}
  j.m=Cloth::MarkMesh{};}
}
static void work(){Short::guard("people snow",[]{SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_LOWEST);for(;;){std::unique_ptr<Job> j;{std::unique_lock<std::mutex> l(jm);jc.wait(l,[]{return !todo.empty();});size_t k=0;while(k+1<todo.size()&&!todo[k]->hit)k++;if(!todo[k]->hit)k=0;j=std::move(todo[k]);todo.erase(todo.begin()+k);}      // a snowball does not wait
 const double t=nowMs();try{make(*j);}catch(const std::bad_alloc&){j->v.clear();j->seat.clear();j->t.clear();j->ix.clear();j->r.clear();j->m=Cloth::MarkMesh{};j->nv=j->nt=0;Short::hit("people snow");}j->ms=nowMs()-t;std::lock_guard<std::mutex> l(jm);done.push_back(std::move(j));}});}
static void order(std::unique_ptr<Job> j){{std::lock_guard<std::mutex> q(jm);todo.push_back(std::move(j));if(!worker){worker=true;std::thread(work).detach();}}jc.notify_one();}
static std::vector<std::pair<UINT,remixapi_MeshHandle>> grave;
static void drop(Layer& l){if(l.vb)l.vb->Release();if(l.sb)l.sb->Release();if(l.ib)l.ib->Release();if(l.h)grave.push_back({turn,l.h});if(l.core)grave.push_back({turn,l.core});l=Layer{};}
static void drop(Spot& l){if(l.vb)l.vb->Release();if(l.sb)l.sb->Release();if(l.ib)l.ib->Release();for(auto h:l.h)if(h)grave.push_back({turn,h});l=Spot{};}
static std::unique_ptr<Job> now_;static int step=0;static UINT sent=0;static double handMost=0,markMs=0;static int marks=0;
static uint64_t lastKey=0;static Geo* lastGeo=nullptr;
static void reset(){now_.reset();step=0;sent=0;lastKey=0;lastGeo=nullptr;for(auto& g:geo){for(auto& l:g.second.layer)drop(l);for(auto& l:g.second.spot)drop(l);}geo.clear();}
// Remix: powder_rx.dds (tools/winter/powderMap.py) carries in its alpha how much must have fallen before a spot is covered. Times the corner's alpha and cut at
// one half it draws the same broken rim as the shader does with FusionFix: opaque, one mesh for everybody in the same clothes.
static bool powderReady(bool boot=false){
 auto& materialOut=boot?bootM:powderM;
 static int states[2]={};int& state=states[boot];
 if(materialOut)return true;if(state<0||!g_rx)return false;static wchar_t file[3][MAX_PATH*2];const wchar_t* leaf[]={boot?L"VIWinter\\boot_rx.dds":L"VIWinter\\powder_rx.dds",L"VIWinter\\ground_n.dds",L"VIWinter\\ground_r.dds"};
 for(int i=0;i<3;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],leaf[i]);if(GetFileAttributesW(file[i])==INVALID_FILE_ATTRIBUTES){state=-1;Log(boot?"boot snow unavailable, using powder":"powder for Remix: a picture is missing, single grains instead");return false;}}
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.72f;
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=boot?0x495636424f4f5401ull:0x49563657534e0100ull;mi.albedoTexture=file[0];mi.normalTexture=file[1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 if(g_rx->CreateMaterial(&mi,&materialOut)!=REMIXAPI_ERROR_CODE_SUCCESS){materialOut=nullptr;state=-1;return false;}return true;
}
// The coat's own picture (coat_rx.dds, coat_n.dds): Cloth::caps. Without it everything goes the old way.
static bool coatReady(){
 static int state=0;if(coatM)return true;if(state<0||!g_rx)return false;static wchar_t file[3][MAX_PATH*2];const wchar_t* leaf[]={L"VIWinter\\coat_rx.dds",L"VIWinter\\coat_n.dds",L"VIWinter\\ground_r.dds"};
 for(int i=0;i<3;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],leaf[i]);if(GetFileAttributesW(file[i])==INVALID_FILE_ATTRIBUTES){state=-1;Log("coat snow for Remix: a picture is missing, the old powder instead");return false;}}
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.80f;
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x49563657534e0200ull;mi.albedoTexture=file[0];mi.normalTexture=file[1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 if(g_rx->CreateMaterial(&mi,&coatM)!=REMIXAPI_ERROR_CODE_SUCCESS){coatM=nullptr;state=-1;return false;}return true;
}
// The soft way (softly): one picture for the thin and the thick, both read the same corner and alpha rule. Without the pictures the old cut-out layer stays.
static int softReady(){
 static int state=0;if(T_clothsnow<.5f||state<0||!g_rx)return 0;const int how=T_clothsnow>1.5f?2:1;if(softM)return how;static wchar_t file[3][MAX_PATH*2];const wchar_t* leaf[]={L"VIWinter\\coat_soft.dds",L"VIWinter\\coat_sn.dds",L"VIWinter\\ground_r.dds"};
 for(int i=0;i<3;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],leaf[i]);if(GetFileAttributesW(file[i])==INVALID_FILE_ATTRIBUTES){state=-1;Log("soft coat snow: a picture is missing, the cut-out layer instead");return 0;}}
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.80f;
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x49563657534e0300ull;mi.albedoTexture=file[0];mi.normalTexture=file[1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 if(g_rx->CreateMaterial(&mi,&softM)!=REMIXAPI_ERROR_CODE_SUCCESS){softM=nullptr;state=-1;Log("soft coat snow: no material, the cut-out layer instead");return 0;}Log("soft coat snow ready");return how;
}
static bool handOver(const Raster& r,bool rigid,remixapi_MeshHandle& h,bool powder=false,bool coat=false,bool soft=false,bool boot=false){
 if(boot?!bootM:soft?!softM:coat?!coatReady():powder?!powderReady():!ensureMaterial(7))return false;remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=r.v.data();tri.vertices_count=r.v.size();tri.indices_values=r.t.data();tri.indices_count=r.t.size();tri.material=boot?bootM:soft?softM:coat?coatM:powder?powderM:material[7];
 if(!rigid){tri.skinning_hasvalue=TRUE;tri.skinning_value.bonesPerVertex=4;tri.skinning_value.blendWeights_values=r.w.data();tri.skinning_value.blendWeights_count=uint32_t(r.w.size());tri.skinning_value.blendIndices_values=r.i.data();tri.skinning_value.blendIndices_count=uint32_t(r.i.size());}
 static UINT serial=0;remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365045000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&tri;
 if(g_rx->CreateMesh(&me,&h)==REMIXAPI_ERROR_CODE_SUCCESS)return true;h=nullptr;failed++;return false;
}
// One step of one job a frame: a buffer is made, or 128 KB are copied (with 32 KB a new coat stood half a second without snow), or Remix gets one mesh. A layer changes only when all of it is there; a mark shows as
// soon as its cloth and its first two stages are, the later ones follow while it wears.
// Do people falter when somebody new gets their snow? The time of the pictures in which a layer is handed over and of the three after them, against that of all others.
static struct Falter{double last=0,sum[2]={},most[2]={};int n[2]={},slow[2]={},since=9;
 void tick(){const double t=nowMs(),dt=last?t-last:0;last=t;if(dt>0&&dt<2000){const int k=since<=3?0:1;sum[k]+=dt;most[k]=std::max(most[k],dt);n[k]++;slow[k]+=dt>60;}if(since<9)since++;}
 void say(){if(n[0])Log("people snow, falter: %d pictures at a hand-over: %.1f ms each, %d over 60 ms, longest %.0f; %d others: %.1f ms each, %d over 60 ms, longest %.0f",n[0],sum[0]/n[0],slow[0],most[0],n[1],n[1]?sum[1]/n[1]:0,slow[1],most[1]);for(int k=0;k<2;k++){sum[k]=most[k]=0;n[k]=slow[k]=0;}}}falter;
static void finish(IDirect3DDevice9* d,bool rx){falter.tick();
 if(!now_){std::lock_guard<std::mutex> l(jm);if(done.empty())return;now_=std::move(done.front());done.erase(done.begin());step=0;sent=0;}
 falter.since=0;Job& j=*now_;auto g=geo.find(j.g);Layer* l=nullptr;Spot* m=nullptr;if(g!=geo.end()){if(j.hit){for(auto& q:g->second.spot)if(q.hit==j.hit)m=&q;}else for(auto& q:g->second.layer)if(q.id==j.layerId)l=&q;}
 if(!l&&!m){now_.reset();return;}
 auto ready=[&]{if(l){l->nv=j.nv;l->nt=j.nt;l->ready=true;l->born=GetTickCount();}else{m->nv=j.nv;m->nt=j.nt;m->have=Cloth::STAGES+1;m->ready=true;marks++;markMs=std::max(markMs,j.ms);}if(j.nt)uploads++;now_.reset();};
 if(!j.nt){ready();return;}
 if(rx){if(size_t(step)<j.r.size()){Raster& r=j.r[step];if(!r.t.empty())handOver(r,j.s->rigid,l?(step?l->core:l->h):m->h[step],j.powder,j.caps,j.soft>0,j.boot);r=Raster{};step++;}if(now_&&size_t(step)>=j.r.size())ready();return;}
 struct Part{const void* from;UINT bytes;IDirect3DVertexBuffer9** vb;IDirect3DIndexBuffer9** ib;};Part parts[3];const int num=l&&j.seat.empty()?2:3;
 if(l){parts[0]={j.v.data(),UINT(j.v.size()*sizeof(Cloth::Vert)),&l->vb,nullptr};parts[1]={j.ix.data(),UINT(j.ix.size()*2),nullptr,&l->ib};if(num>2)parts[2]={j.seat.data(),UINT(j.seat.size()*sizeof(Cloth::Seat)),&l->sb,nullptr};}
 else {parts[0]={j.m.v.data(),UINT(j.m.v.size()*sizeof(Cloth::Base)),&m->vb,nullptr};parts[1]={j.ix.data(),UINT(j.ix.size()*2),nullptr,&m->ib};parts[2]={j.m.s.data(),UINT(j.m.s.size()*sizeof(Cloth::Stage)),&m->sb,nullptr};}
 // Never expose a partially copied layer. If a later mark stage fails,
 // keep the already published stages until normal retirement.
 auto abortUpload=[&]{
  failed++;
  if(l){const int id=l->id;drop(*l);l->id=id;l->asked=l->ready=true;}
  else if(!m->ready){const int hit=m->hit;drop(*m);m->hit=hit;m->ready=true;}
  now_.reset();
 };
 if(step<num){Part& p=parts[step];
  if(p.vb?!*p.vb:!*p.ib){const HRESULT hr=p.vb?Raw::of(d)->CreateVertexBuffer(p.bytes,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,p.vb,nullptr):Raw::of(d)->CreateIndexBuffer(p.bytes,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,p.ib,nullptr);
   if(FAILED(hr))abortUpload();return;}
  const UINT n=std::min(p.bytes-sent,131072u);void* to=nullptr;
  if(FAILED(p.vb?(*p.vb)->Lock(sent,n,&to,0):(*p.ib)->Lock(sent,n,&to,0))||!to){abortUpload();return;}
  memcpy(to,(const char*)p.from+sent,n);
  if(FAILED(p.vb?(*p.vb)->Unlock():(*p.ib)->Unlock())){abortUpload();return;}
  sent+=n;if(m&&step==2){m->have=sent/(j.nv*UINT(sizeof(Cloth::Stage)));if(!m->ready&&m->have>1){m->nv=j.nv;m->nt=j.nt;m->ready=true;}}if(sent>=p.bytes){step++;sent=0;}}
 if(step>=num)ready();
}
// clothes of ours drawn in place of the game's (NpcWearShow.h fills this in the very draw): the same corners, lying on our cloth, 32 bytes each as Cloth::In. Snow rests on what is seen
struct Lies{const void* vb=nullptr;INT first=0;UINT nv=0;LONG frame=-9;float at[3]={};const void* corners=nullptr;bool is(const void* v,INT f,UINT n)const{return corners&&v==vb&&f==first&&n==nv&&frame==g_presents&&!memcmp(at,g_vsc[3],12);}};static Lies lies;
// the game's own vertices and triangles of this draw, read once
static bool read(IDirect3DDevice9* d,INT base,UINT mi,UINT nv,UINT si,UINT pc,int kind,Geo& g){
 IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;IDirect3DVertexDeclaration9* de=nullptr;UINT off=0,st=0;auto s=std::make_shared<Cloth::Src>();bool ok=false;
 d->GetStreamSource(0,&vb,&off,&st);d->GetIndices(&ib);d->GetVertexDeclaration(&de);
 D3DVERTEXELEMENT9 el[MAXD3DDECLLENGTH+1];UINT ne=MAXD3DDECLLENGTH+1;int hairUV=-1,at[4]={-1,-1,-1,-1};      // position, weights, indices, normal
 if(vb&&ib&&de&&st>=24&&SUCCEEDED(de->GetDeclaration(el,&ne))){
  for(UINT i=0;i<ne&&el[i].Stream!=0xff;i++){if(el[i].Stream||el[i].UsageIndex)continue;
    if(el[i].Usage==D3DDECLUSAGE_TEXCOORD&&el[i].Type==D3DDECLTYPE_FLOAT2&&UINT(el[i].Offset)+8<=st)hairUV=el[i].Offset;
    const int k=el[i].Usage==0&&el[i].Type==2?0:el[i].Usage==1&&(el[i].Type==4||el[i].Type==8)?1:el[i].Usage==2?2:el[i].Usage==3&&el[i].Type==2?3:-1;if(k>=0)at[k]=el[i].Offset;}
  D3DINDEXBUFFER_DESC id;ib->GetDesc(&id);
  if(at[0]>=0&&at[3]>=0&&((kind&2)==0||(at[1]>=0&&at[2]>=0))&&id.Format==D3DFMT_INDEX16){
   BYTE* v=nullptr;WORD* t=nullptr;const UINT first=off+UINT(base+INT(mi))*st;
   if(SUCCEEDED(vb->Lock(first,nv*st,(void**)&v,D3DLOCK_READONLY))&&v){s->v.resize(nv);for(UINT i=0;i<nv;i++){const BYTE* q=v+i*st;Cloth::In& o=s->v[i];memcpy(&o.p,q+at[0],12);memcpy(&o.n,q+at[3],12);if(kind&2){memcpy(o.w,q+at[1],4);memcpy(o.i,q+at[2],4);}else{o.w[0]=255;o.w[1]=o.w[2]=o.w[3]=0;memset(o.i,0,4);}}static_assert(sizeof(Cloth::In)==32,"");if(kind&2&&lies.is(vb,base+INT(mi),nv))memcpy(s->v.data(),lies.corners,nv*32);
     g.posAt=at[0];s->rigid=!(kind&2);s->profile=Cloth::inspect(*s);
     if(s->profile.type==Cloth::Surface::Hair&&hairUV>=0){
      s->hairUV.resize(2*nv);for(UINT i=0;i<nv;i++)memcpy(&s->hairUV[i*2],v+i*st+hairUV,8);
     }
     vb->Unlock();
    if(SUCCEEDED(ib->Lock(si*2,pc*6,(void**)&t,D3DLOCK_READONLY))&&t){s->t.resize(pc*3);ok=true;for(UINT i=0;i<pc*3;i++){const UINT q=t[i]-mi;if(q>=nv){ok=false;break;}s->t[i]=q;}ib->Unlock();}}}
 }
 static int said=0;if(said++<24)Log("people: mesh %u vertices %u triangles stride %u, elements %d %d %d %d, kind %d, %s",nv,pc,st,at[0],at[1],at[2],at[3],kind,ok?"read":"not readable");
 if(vb)vb->Release();if(ib)ib->Release();if(de)de->Release();if(!ok)return false;
 for(auto& q:s->v){if(!(q.p.dot(q.p)<16)){return false;}for(int j=0;j<4;j++)if(q.w[j])g.bones=std::max(g.bones,int(q.i[j])+1);}
 s->rigid=!(kind&2);if(s->rigid){P up={g_vsc[0][2],g_vsc[1][2],g_vsc[2][2]};const float a=fabsf(up.x),b=fabsf(up.y),c=fabsf(up.z);s->up=a>b&&a>c?P{up.x>0?1.f:-1.f,0,0}:b>c?P{0,up.y>0?1.f:-1.f,0}:P{0,0,up.z>0?1.f:-1.f};}
 if(kind&2)survey(*s,g.legs);g.src=s;return true;
}
static void dump(const Geo& g,const Body& b,int kind){          // QA: the mesh, its bones and place, for the lab
 static int n=0;if(n>=60)return;char name[64];sprintf(name,"people_%02d_%d_%s.src",n++,b.id,b.own?"own":"ped");FILE* f=fopen(name,"wb");if(!f)return;const UINT h[2]={UINT(g.src->v.size()),UINT(g.src->t.size())};fwrite(h,4,2,f);fwrite(g.src->v.data(),32,h[0],f);fwrite(g.src->t.data(),4,h[1],f);
 fwrite("BONE",4,1,f);fwrite(&kind,4,1,f);fwrite(g_vsc,16,256,f);fclose(f);
}
static IDirect3DPixelShader9 *pix=nullptr,*pixLog=nullptr;      // the second one writes the logarithmic depth of official FusionFix
static IDirect3DVertexDeclaration9* decl[2]={};static IDirect3DTexture9* grain=nullptr;static bool tried=false;
static bool program(IDirect3DDevice9* d){
 if(tried)return pix!=nullptr;tried=true;
 static const char* src=
 "sampler2D g:register(s0);float4 scalars:register(c39);float4 stencil:register(c52);float4 scale:register(c66);float4 k:register(c200);float4 lg:register(c209);\n"
 "struct O{float4 a:COLOR0,n:COLOR1,s:COLOR2,z:COLOR3;};\n"
 "O main(float2 uv:TEXCOORD0,float3 n:TEXCOORD1,float4 c:COLOR0\n#ifdef LOGZ\n,float4 l:TEXCOORD9,out float far:DEPTH\n#endif\n){O o;\n#ifdef LOGZ\nfar=abs(l.y)>0?log2(l.w*lg.x)*lg.y:l.z/l.w;\n#endif\nfloat4 t=tex2D(g,uv*2.7),f=tex2D(g,uv*9.1+.37);\n"
 // Only the deferred fallback writes packed normals. Keep its silhouette
 // geometric and use the two mip-filtered samples for relief only.
 " clip(c.w-.5);\n"
 " float3 dx=normalize(cross(n,float3(.31,.87,.38))),dy=cross(n,dx);n=normalize(n+dx*(t.g-k.w)*1.1+dy*(f.g-k.w)*1.1);\n"
 " o.a=float4(k.xxx*float3(.965,.985,1.)*(.90+.10*saturate(c.w*1.4-.3)+(f.g-k.w)*.12)*scale.x,scalars.x);\n"
 " float3 p=(n+1)*64,q=floor(p),r=floor(frac(p)*float3(8,8,4));o.n=float4(q*.0078125,dot(r,float3(32,4,1))*.00392156886);\n"
 " o.s=float4(.02,.10,1,1);o.z=float4(0,1,1,1)*stencil.x;return o;}\n";
 HMODULE m=LoadLibraryA("d3dcompiler_47.dll");pD3DCompile cc=m?Brew::with(m):nullptr;ID3DBlob *code=nullptr,*err=nullptr;
 if(cc&&SUCCEEDED(cc(src,strlen(src),"people",nullptr,nullptr,"main","ps_3_0",0,0,&code,&err))&&code){d->CreatePixelShader((const DWORD*)code->GetBufferPointer(),&pix);code->Release();code=nullptr;}
 {const std::string deep=std::string("#define LOGZ\n")+src;ID3DBlob* e=nullptr;if(cc&&SUCCEEDED(cc(deep.c_str(),deep.size(),"people",nullptr,nullptr,"main","ps_3_0",0,0,&code,&e))&&code){d->CreatePixelShader((const DWORD*)code->GetBufferPointer(),&pixLog);code->Release();}else if(e)Log("people shader, log depth: %s",(const char*)e->GetBufferPointer());if(e)e->Release();}
 if(err){if(!pix)Log("people shader: %s",(const char*)err->GetBufferPointer());err->Release();}if(m)FreeLibrary(m);
 const D3DVERTEXELEMENT9 e[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDWEIGHT,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0},{0,20,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_NORMAL,0},{0,20,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_TANGENT,0},{0,28,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,32,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
 const HRESULT hr=d->CreateVertexDeclaration(e,&decl[0]);grain=readDDS(d,"clump_ff.dds");Log("people shader %p, vertex layout %x, grain %p",pix,hr,grain);if(!decl[0]&&pix){pix->Release();pix=nullptr;}return pix!=nullptr;
}
static void paint(IDirect3DDevice9* d,const Layer& l,int kind){
 IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;IDirect3DVertexDeclaration9* de=nullptr;IDirect3DPixelShader9* ps=nullptr;IDirect3DBaseTexture9* tx0=nullptr;IDirect3DVertexShader9* vs0=now;UINT off=0,st=0;DWORD cull=0,at=0,u=0,v=0,sr=0;float c[4];
 d->GetStreamSource(0,&vb,&off,&st);d->GetIndices(&ib);d->GetVertexDeclaration(&de);d->GetPixelShader(&ps);d->GetTexture(0,&tx0);d->GetRenderState(D3DRS_CULLMODE,&cull);d->GetRenderState(D3DRS_ALPHATESTENABLE,&at);d->GetSamplerState(0,D3DSAMP_ADDRESSU,&u);d->GetSamplerState(0,D3DSAMP_ADDRESSV,&v);d->GetSamplerState(0,D3DSAMP_SRGBTEXTURE,&sr);d->GetPixelShaderConstantF(200,c,1);
 const float k[4]={.86f,0,1.35f,.5f};d->SetPixelShaderConstantF(200,k,1);
 if(kind&8)vsOg(d,plain[kind>>2&1]);
 d->SetPixelShader(SceneDepth::logs&&pixLog?pixLog:pix);d->SetTexture(0,grain?grain:tex[2]);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,0);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
 d->SetVertexDeclaration(decl[0]);d->SetStreamSource(0,l.vb,0,sizeof(Cloth::Vert));d->SetIndices(l.ib);DIP_og(d,D3DPT_TRIANGLELIST,0,0,l.nv,0,l.nt);
 d->SetVertexDeclaration(de);d->SetStreamSource(0,vb,off,st);d->SetIndices(ib);d->SetPixelShader(ps);if(kind&8)vsOg(d,vs0);d->SetTexture(0,tx0);d->SetSamplerState(0,D3DSAMP_ADDRESSU,u);d->SetSamplerState(0,D3DSAMP_ADDRESSV,v);d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,sr);d->SetRenderState(D3DRS_CULLMODE,cull);d->SetRenderState(D3DRS_ALPHATESTENABLE,at);d->SetPixelShaderConstantF(200,c,1);
 if(vb)vb->Release();if(ib)ib->Release();if(de)de->Release();if(ps)ps->Release();if(tx0)tx0->Release();
}
// ---- FusionFix: the layers of this frame, drawn after the ground. Their bones are kept from the game's own draw, so they sit where the cloth is.
struct ReleaseHair{void operator()(IDirect3DBaseTexture9* t)const{t->Release();}};
struct Later{bool caps=false;IDirect3DVertexBuffer9* seat=nullptr;std::unique_ptr<IDirect3DBaseTexture9,ReleaseHair> strands;int hairId=0;float hairTop=0;float coat[4]={};IDirect3DVertexBuffer9* sb;float wear;IDirect3DVertexBuffer9* vb;IDirect3DIndexBuffer9* ib;UINT nv,nt;int bones;float at[4][4];float m[48*12];};static std::vector<Later> later;static LONG laterFrame=-1;static IDirect3DVertexBuffer9* sv[3]={};static IDirect3DIndexBuffer9* si[3]={};
static IDirect3DVertexShader9 *markVs=nullptr,*thingVs=nullptr,*coatVs=nullptr;static IDirect3DPixelShader9 *thingPs=nullptr,*coatPs=nullptr;static IDirect3DTexture9* coatPic=nullptr;static IDirect3DVertexDeclaration9 *markDecl=nullptr,*coatDecl=nullptr;static IDirect3DVertexShader9* skinVs=nullptr;static IDirect3DPixelShader9* snowPs=nullptr;static IDirect3DVertexDeclaration9* skinDecl=nullptr;static bool laterBad=false;
// What Cloth::caps lays out: load, cover, thickness, damp cloth. Shared with the lab.
static const char* const COAT=R"(
 float coatDeep(float4 c,float amount){float m=amount*c.a*4.3;return .0088*(1-exp(-.42*m))*(.45+1.1*c.r)+.012*c.g*min(1,.5*m);}
 // t: coat_ff.dds, foot: its dots under one of the screen's. x snow, y damp cloth, z tone
 float coatSoft(float4 c,float amount){return lerp(.80,.42,1-exp(-amount*c.a*1.9));}      // how much of the flakes' slope still shows: a thick layer is smooth
 float3 coatLies(float4 t,float foot,float4 c,float amount){
  // the same rule as under Remix (softly): white in the middle of a heap, thin at its rim, single grains further out
  float m=amount*c.a*4.3,share=1-exp(-pow(max(m,1e-5),1.15)),open=saturate(4*t.a*(1-smoothstep(.45,1,share))/(1+3*pow(share,.8))),snow=1-open*open;
  return float3(snow,.34*(1-exp(-1.7*m))*(1-snow),lerp(.86,1.03,t.b)*lerp(.92,1.02,c.b));}
)";
static bool laterReady(IDirect3DDevice9* d){
 if(skinVs&&snowPs&&skinDecl&&markVs&&markDecl)return true;if(laterBad)return false;laterBad=true;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 static const char* const v=R"(
 row_major float4x4 VP:register(c0);float4 A[4]:register(c4);float4 how:register(c8);float4 coat:register(c9);float4 cam:register(c10);float4 B[144]:register(c16);
 struct Out{float4 p:POSITION;float4 c:COLOR0;float3 world:TEXCOORD0;float3 n:TEXCOORD1;float3 rest:TEXCOORD2;float3 rn:TEXCOORD3;
#ifdef THING
  float2 uv:TEXCOORD4;
#else
  float4 fabric:TEXCOORD4;float3 strand:TEXCOORD5;
#endif
 };
#ifdef THING
 // Our own models (shovel, plough): where the game has just drawn them, a hair nearer to the eye.
 Out main(float3 p:POSITION,float3 n:NORMAL,float4 c:COLOR0,float2 uv:TEXCOORD0){
  Out o;float3 q=A[0].xyz*p.x+A[1].xyz*p.y+A[2].xyz*p.z+A[3].xyz,e=how.yzw-q;float d=length(e);o.world=q;q+=e/max(d,.01)*(.003+.0012*d);
  o.n=A[0].xyz*n.x+A[1].xyz*n.y+A[2].xyz*n.z;o.p=mul(float4(q,1),VP);o.c=c;o.rest=p;o.rn=n;o.uv=uv;return o;}
#else
#ifdef MARK
 // The mark of a snowball between two stages of its wear.
 Out main(float3 p:POSITION,float4 w:BLENDWEIGHT,float4 b:BLENDINDICES,float4 out_:NORMAL,float4 s0:TANGENT0,float4 c0_:COLOR0,float4 s1:TANGENT1,float4 c1_:COLOR1){
  float4 s=lerp(s0,s1,how.y),n=float4(s.xyz,0),c=lerp(c0_,c1_,how.y);float3 rest=p;p+=out_.xyz*(s.w*.040);
#else
 Out main(float3 p:POSITION,float4 w:BLENDWEIGHT,float4 b:BLENDINDICES,float4 n:NORMAL,float4 c:COLOR0,float2 uv:TEXCOORD0
#ifdef COATED
  ,float4 s0:TEXCOORD1,float4 s1:TEXCOORD2,float4 s2:TEXCOORD3,float4 s3:TEXCOORD4      // a seat for each bone (Cloth::Seat); weights and bones come as a colour, their first is the third byte
#endif
 ){
#endif
  Out o;float3 q,m;
  o.fabric=how.z>0?coat:0;
  float lift=how.z;
#ifdef COATED
  {float s=frac(how.z)*40,q=sin(dot(p,float3(15,11,7))+s)+sin(dot(p,float3(-9,14,12))+s*1.7+1)+sin(dot(p,float3(6,-13,16))+s*2.3+2);c.a=saturate(c.a*(1+.42*q));uv+=frac(how.z)*float2(3.7,7.1);}      // on everybody it lies in other places
  p+=n.xyz*coatDeep(c,coat.x);
#endif
#ifndef MARK
  float3 rest=p;
  o.strand=float3(uv,how.w);
#ifndef COATED
  if(how.z>0){            // up to 5 mm thick on shoulders and collar, nothing where nothing lies
   float lies=c.g>.9?0:coat.x*smoothstep(.10,.80,n.z)*smoothstep(.05,.36,p.z)*(1-smoothstep(.30,.42,abs(p.x)));
   p+=n.xyz*(c.g>.9?.0008:.0012+.0040*lies);}
#endif
#else
  o.strand=0;
#endif
  if(how.x>.5){float4 i=floor(b*255+.5)*3;float4 x=0,y=0,z=0;
   x=B[i.x]*w.x+B[i.y]*w.y+B[i.z]*w.z+B[i.w]*w.w;y=B[i.x+1]*w.x+B[i.y+1]*w.y+B[i.z+1]*w.z+B[i.w+1]*w.w;z=B[i.x+2]*w.x+B[i.y+2]*w.y+B[i.z+2]*w.z+B[i.w+2]*w.w;
#ifdef COATED
   float4 p0=float4(p+s2.xyz*SEAT,1),p1=float4(p+s1.xyz*SEAT,1),p2=float4(p+s0.xyz*SEAT,1),p3=float4(p+s3.xyz*SEAT,1);
   q=float3(dot(B[i.x],p0)*w.x+dot(B[i.y],p1)*w.y+dot(B[i.z],p2)*w.z+dot(B[i.w],p3)*w.w,dot(B[i.x+1],p0)*w.x+dot(B[i.y+1],p1)*w.y+dot(B[i.z+1],p2)*w.z+dot(B[i.w+1],p3)*w.w,dot(B[i.x+2],p0)*w.x+dot(B[i.y+2],p1)*w.y+dot(B[i.z+2],p2)*w.z+dot(B[i.w+2],p3)*w.w)+A[3].xyz;
#else
   q=float3(dot(x,float4(p,1)),dot(y,float4(p,1)),dot(z,float4(p,1)))+A[3].xyz;
#endif
   m=float3(dot(x.xyz,n.xyz),dot(y.xyz,n.xyz),dot(z.xyz,n.xyz));}
  else{q=A[0].xyz*p.x+A[1].xyz*p.y+A[2].xyz*p.z+A[3].xyz;m=A[0].xyz*n.x+A[1].xyz*n.y+A[2].xyz*n.z;}
  o.world=q;if(lift>0){float3 e=cam.xyz-q;float l=length(e);q+=e/max(l,.01)*min(.012,.0008+.0010*l);}
  o.p=mul(float4(q,1),VP);o.c=c;o.n=m;o.rest=rest;o.rn=n.xyz;
#ifdef MARK
  o.rest=rest;o.rn=out_.xyz;
#endif
  return o;}
#endif
)";
 static const std::string s=std::string(Lamps::read)+Sun::read+R"(
 sampler2D grain:register(s0);sampler2D grit:register(s2);float4 eye:register(c0);float4 shine:register(c7);
#ifdef THING
 sampler2D skin:register(s5);float4 part:register(c8);
#else
 sampler2D strands:register(s5);
#endif
 float4 main(float4 c:COLOR0,float3 world:TEXCOORD0,float3 n:TEXCOORD1,float3 rest:TEXCOORD2,float3 rn:TEXCOORD3
#ifdef THING
  ,float2 uv:TEXCOORD4
#else
  ,float4 fabric:TEXCOORD4,float3 strand:TEXCOORD5
#endif
 ):COLOR0{
#ifdef THING
  // Snow is whatever is white in their picture; part.x: all of it is snow, part.y: the paint too stands in our light.
  float4 look=tex2D(skin,uv);float white=max(part.x,smoothstep(.74,.86,min(look.r,min(look.g,look.b)))),shade=lerp(.45,1,c.r);clip(max(white,part.y)-.03);c=float4(1,.6,.5,.5);
#endif
  float3 v=world-eye.xyz;float d=length(v),night=eye.w,near=saturate(1.3-d*.07);
  float phi=(c.a-.52)*.8,dust=c.g;                                            // SnowCloth.h: EDGE, SPAN
  // Everything is laid out on the body at rest, seen from three sides: it goes with the cloth and is nowhere stretched.
  float3 local=rest;rn*=rsqrt(max(.00001,dot(rn,rn)));
#ifndef THING
  // Stable per-handle phase, common to every piece and every LOD.
  rest+=frac(max(0,abs(fabric.w)-1)*float3(3.73,7.17,11.51));
#endif
  float3 w=rn*rn;w*=w;w/=max(.001,w.x+w.y+w.z);
  float4 gz=tex2D(grain,rest.xy*3.1),gy=tex2D(grain,rest.xz*3.1+.31),gx=tex2D(grain,rest.yz*3.1+.67),hz=tex2D(grain,rest.yx*11.3+.37),hy=tex2D(grain,rest.zx*11.3+.11),hx=tex2D(grain,rest.zy*11.3+.53);
  float2 fz=tex2D(grit,rest.xy*2.2).ra,fy=tex2D(grit,rest.zx*2.2+.41).ra,fx=tex2D(grit,rest.zy*2.2+.17).ra;      // its streaks run down the cloth
  float big=gz.r*w.z+gy.r*w.y+gx.r*w.x-.5,small=hz.r*w.z+hy.r*w.y+hx.r*w.x-.5;float2 fine=fz*w.z+fy*w.y+fx*w.x-.5;
  float2 a=(gz.ag*2-1)*w.z+(gy.ag*2-1)*w.y+(gx.ag*2-1)*w.x,b=(hz.ga*2-1)*w.z+(hy.ga*2-1)*w.y+(hx.ga*2-1)*w.x;
  n=normalize(n);float3 X=normalize(cross(float3(.21,.13,.97),n)),Y=cross(n,X);n=normalize(n+(X*(a.x*.42+b.x*.40)+Y*(a.y*.42+b.y*.40))*near);
  // The light of the ground's snow (GroundShade.h, Coat.h). On upright cloth the white all round throws nearly as much back as the sky gives.
  float3 L=normalize(float3(-.34,.46,.82));float sky=.5+.5*n.z,sun=saturate((dot(n,L)+.30)/1.30);
  float3 day=lerp(float3(.495,.520,.565),float3(.575,.600,.640),sky)+sun*float3(.405,.392,.365),dark=snowNight(sky,sun);
  float4 shone=sunlit(world,n);day*=shone.rgb;dark*=shone.rgb;float4 lamp=snowLamp(world,n,shine.x,night);float3 light=lerp(day,dark+lamp.rgb*lamp.w,night);
#ifdef THING
  float3 even=light;
#endif
  float relief=(c.b-.5)*.95+big*.45*near+small*.55*near+fine.x*.30*near;light*=1+clamp(relief,-.55,.32)*float3(.42,.37,.30);
  float3 o=.885*light*float3(1.094,1.084,1.065);
#ifdef THING
  o*=lerp(1,lerp(.80,1.03,look.g),1-part.x);o=lerp(pow(abs(look.rgb),1.5)*even*(1.5*shade),o,white);      // matt paint, a good deal darker than snow
#endif
  float haze=1-exp2(-max(0,d-6)*(.010+.006*night));o=lerp(o,lerp(float3(.60,.64,.68),float3(.125,.145,.180),night),haze);
  // Snow with a broken, slowly thinning rim, and beyond it dust: single grains, fewer and fewer.
  float rim=phi+(small*.34+fine.x*.24+big*.16)*(1-saturate(phi*2.2));
  float span=max(.08+.006*d,.75*fwidth(rim)),mid=.02+.006*d;
  float solid=smoothstep(mid-span,mid+span,rim)*lerp(.80,1,saturate(c.r*9));
  float k=fine.x*1.35+fine.y*.75+small*.55,powder=dust*1.02-.12+k*(1-.55*dust);
  float soft=max(.09+.32*saturate(d*.09),.75*fwidth(powder)),speck=.90*smoothstep(.5-soft,.5+soft,powder)*saturate((dust-.05)*9);
  float alpha=max(solid,speck);
#ifdef THING
  alpha=max(white,part.y);
#else
  // Derivatives must run before divergent control flow. Rest metres per pixel
  // account for foreshortening, display size and pose without moving the clumps.
  float footprint=max(length(ddx(rest)),length(ddy(rest)));
  if(abs(fabric.w)>.5){
   // No threshold on a vertex colour. Smooth rest normals follow folds. A broad
   // anatomical envelope leaves the neck, face, fingers and wrists clean.
   float x=abs(local.x),z=local.z;
   float arm=smoothstep(.17,.28,x),sleeve=1-smoothstep(.34,.425,x);
   float high=smoothstep(.04,.40,z),back=saturate(-rn.y);
   float yoke=smoothstep(.035,.14,z)*lerp(.07,.98,high)*lerp(1,.62,arm)*sleeve;
   float up=smoothstep(-.18,.90,rn.z+.17*back);
   float hood=smoothstep(.46,.575,z)*(1-smoothstep(.10,.18,x));
   float neck=1-smoothstep(.425,.505,z)*(1-smoothstep(.095,.145,x))*smoothstep(-.075,-.035,local.y);      // the throat; collar and yoke behind it take snow
   float crown=smoothstep(.765,.83,z)*(1-smoothstep(.10,.17,x));
   float gear=smoothstep(.080,.135,-local.y);
   float catchment=yoke*up*neck;
   catchment=max(catchment,hood*gear*up*.83);
   catchment=max(catchment,crown*up*.83);
   float fall=smoothstep(.06,.65,rn.y*sign(fabric.y))*sleeve*(1-smoothstep(.39,.51,z))*smoothstep(-.80,-.54,z);
   fall*=z<-.12?.45+.90*exp2(-(z+.47)*(z+.47)*70):.78+.40*arm;            // on the knees and the forearms most of all
   float boot=saturate(fabric.z*6)*saturate((-.985+.45*fabric.z-z)*11)*(.44+.26*fabric.z+.25*up);
   float load=max(fabric.x*catchment,max(abs(fabric.y)*fall*.62,boot));
   if(fabric.w<0)load=fabric.x*c.r;
   else if(c.r>.9)load=fabric.x*up*smoothstep(c.a-.145,c.a-.045,z);
   // Powder: where enough has fallen it closes to a soft layer with a broken rim, round it lie clumps and single grains, fewer and fewer.
   // The clumps (2 to 4 cm and 6 mm) stay to be seen from afar, the grains (2 to 3 mm) melt into their average before they flicker.
   float mass=saturate(load*1.12),resolved=1-smoothstep(2.2,7,d);
   float grainValue=fine.x*rsqrt(max(.34,dot(w,w)))+.10*small,clump=big*1.15+small*.62+fine.y*.30;
   float over=mass*1.62-.80+clump*(1.05-.35*mass)+grainValue*.38*resolved,rim=.10+.022*d;
   float layer=smoothstep(-rim,rim+.10,over);
   float dots=smoothstep(.30-.30*mass,.42-.30*mass,grainValue+.34*clump)*saturate(mass*7);
   float strewn=lerp(.05+.30*mass*mass,dots,resolved)*(.50+.38*mass);
   float snow=max(layer*lerp(.80,.97,smoothstep(.1,.7,over)),strewn);
   if(shine.y>.5 && boot>0 && c.g<.9 && c.r<.9 && fabric.w>0){
    float detail=1-smoothstep(.0018,.004,footprint); // 6 mm at 1.5 px
    float broad=1-smoothstep(.005,.0133,footprint); // 20 mm at 1.5 px
    float patch=big*1.32*broad+small*.46*detail;
    float edge=mass*1.62-.80+patch*(1.05-.35*mass);
    float fill=smoothstep(-.32,.42,edge);
    float softSnow=max(fill*(.80+.17*fill),(.05+.30*mass*mass)*(.50+.38*mass));
    // Keep the distant integrated layer and blend across the top of the cuff.
    float mixIn=smoothstep(0,.10,boot)*(1-smoothstep(3,6,d));
    snow=lerp(snow,softSnow,mixIn);over=lerp(over,edge,mixIn);
   }
   // Thin rims let the cloth through and lie in their own shade, the middle is as bright as snow gets.
   o*=lerp(.86,1.03,smoothstep(-.10,.55,over));
   // Melted powder darkens the cloth round it a little.
   float wet=.13*saturate(load*2.8)*(1-snow);
   if(c.g>.9){
    // Only a separate hair draw can get this tag. Keep grains high above
    // the ears on both head sizes. Follow the hair texture's cutouts.
    float roof=smoothstep(c.a-.075,c.a-.012,z)*(1-smoothstep(.055,.090,x))*smoothstep(.12,.85,rn.z);
    float fibre=1;
    if(strand.z>.5)fibre=smoothstep(.28,.92,tex2Dlod(strands,float4(strand.xy,0,0)).a);
    float caught=roof*fabric.x;
    // Flakes caught between the strands: small heaps of a few millimetres, never a cap, thinning out towards the sides.
    float heap=caught*.86-.80+big*1.10+small*.95+grainValue*.60*resolved;
    float held=smoothstep(-.12-.02*d,.30+.02*d,heap)*lerp(.38,.90,fibre),specks=smoothstep(.33-.24*caught,.46-.24*caught,grainValue+.20*small)*saturate(caught*4);
    snow=max(held*.80,lerp(.10*caught,specks*(.42+.30*caught)*lerp(.45,1,fibre),resolved));o*=lerp(.90,1.02,held);
    wet=.045*caught*(1-snow);
   }
   alpha=snow+wet;o*=snow/max(.001,alpha);
  }
#endif
  clip(alpha-.001);return float4(o,alpha);})";
 // The coat: its own picture gives which spots are covered, their slope and their tone; the light is that of the snow on the ground.
 static const std::string k_=std::string(Lamps::read)+Sun::read+COAT+R"(
 sampler2D coatT:register(s0);float4 eye:register(c0);float4 shine:register(c7);
 float4 main(float4 c:COLOR0,float3 world:TEXCOORD0,float3 n:TEXCOORD1,float3 rest:TEXCOORD2,float3 rn:TEXCOORD3,float4 fabric:TEXCOORD4,float3 strand:TEXCOORD5):COLOR0{
  float3 v=world-eye.xyz;float d=length(v),night=eye.w;float2 uv=strand.xy,a=ddx(uv),b=ddy(uv);float4 t=tex2D(coatT,uv);
  float3 lies=coatLies(t,max(length(a),length(b))*1024,c,fabric.x);
  float3 p1=ddx(world),p2=ddy(world);n=normalize(n);float3 q2=cross(p2,n),q1=cross(n,p1),T=q2*a.x+q1*b.x,B=q2*a.y+q1*b.y;float inv=rsqrt(max(max(dot(T,T),dot(B,B)),1e-20));float2 x=t.rg*2-1;
  n=normalize(n+(T*x.x+B*x.y)*inv*sign(dot(cross(p1,p2),n))*coatSoft(c,fabric.x));
  float3 L=normalize(float3(-.34,.46,.82));float sky=.5+.5*n.z,sun=saturate((dot(n,L)+.30)/1.30);
  float3 day=lerp(float3(.495,.520,.565),float3(.575,.600,.640),sky)+sun*float3(.405,.392,.365),dark=snowNight(sky,sun);
  float4 shone=sunlit(world,n);day*=shone.rgb;dark*=shone.rgb;float4 lamp=snowLamp(world,n,shine.x,night);float3 light=lerp(day,dark+lamp.rgb*lamp.w,night);
  float3 o=.905*light*lies.z*float3(1.094,1.084,1.065);
  float haze=1-exp2(-max(0,d-6)*(.010+.006*night));o=lerp(o,lerp(float3(.60,.64,.68),float3(.125,.145,.180),night),haze);
  float damp=lies.y*(1-haze),alpha=lies.x+damp;clip(alpha-.004);return float4((o*lies.x+light*float3(.012,.014,.017)*damp)/max(.001,alpha),alpha);})";
 const std::string text[7]={v,s,std::string("#define MARK\n")+v,std::string("#define THING\n")+v,"#define THING\n"+s,std::string("#define COATED\n#define SEAT .25\n")+COAT+v,k_};
 for(int i=0;i<7;i++){const bool ps=i==1||i==4||i==6;ID3DBlob *q=nullptr,*e=nullptr;if(FAILED(cc(text[i].c_str(),text[i].size(),"people",nullptr,nullptr,"main",ps?"ps_3_0":"vs_3_0",0,0,&q,&e))){Log("people snow shader %d: %s",i,e?(const char*)e->GetBufferPointer():"?");if(e)e->Release();if(i<3)return false;continue;}if(e)e->Release();
  auto c=(const DWORD*)q->GetBufferPointer();const HRESULT hr=i==1?d->CreatePixelShader(c,&snowPs):i==4?d->CreatePixelShader(c,&thingPs):i==6?d->CreatePixelShader(c,&coatPs):d->CreateVertexShader(c,i==0?&skinVs:i==2?&markVs:i==5?&coatVs:&thingVs);q->Release();if(FAILED(hr)&&i<3)return false;}
 const D3DVERTEXELEMENT9 e[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDWEIGHT,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0},{0,20,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_NORMAL,0},{0,28,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,32,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
 const D3DVERTEXELEMENT9 k[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDWEIGHT,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0},{0,20,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_NORMAL,0},
  {1,0,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_TANGENT,0},{1,8,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{2,0,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_TANGENT,1},{2,8,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,1},D3DDECL_END()};
 if(FAILED(d->CreateVertexDeclaration(k,&markDecl)))return false;
 {D3DVERTEXELEMENT9 q[12];memcpy(q,e,6*sizeof *e);for(int i=0;i<4;i++)q[6+i]={1,WORD(8*i),D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_TEXCOORD,BYTE(1+i)};q[10]=e[6];if(FAILED(d->CreateVertexDeclaration(q,&coatDecl)))coatDecl=nullptr;}
 if(FAILED(d->CreateVertexDeclaration(e,&skinDecl)))return false;laterBad=false;if(!coatPic)coatPic=readDDS(d,"coat_ff.dds");if(!coatPic)Log("coat snow: coat_ff.dds is missing, the thin layer instead");Log("people snow: own light ready");return true;
}
static void note(IDirect3DVertexBuffer9* vb,IDirect3DVertexBuffer9* sb,IDirect3DIndexBuffer9* ib,UINT nv,UINT nt,float wear,const Geo& g,int kind,const Body* person=nullptr,IDirect3DDevice9* device=nullptr,bool caps=false,IDirect3DVertexBuffer9* seat=nullptr){
 if(laterFrame!=g_presents){later.clear();laterFrame=g_presents;}
 for(auto& o:later)if(o.vb==vb&&fabsf(o.at[3][0]-g_vsc[3][0])+fabsf(o.at[3][1]-g_vsc[3][1])<.001f)return;      // a mirror or a second picture draws him again
 // Short hair can be three or four concentric shells. Draw the outermost
 // one once, even when it appears in both deferred and transparent passes.
 const bool hair=person&&(g.src->profile.type==Cloth::Surface::Hair||g.src->profile.scalp);
 if(hair)for(auto& old:later)if(old.hairTop&&old.hairId==person->id){
  if(old.hairTop>=g.src->profile.top)return;
  if(&old!=&later.back())old=std::move(later.back());later.pop_back();break;
 }
 if(later.size()>=160)return;later.emplace_back();Later& o=later.back();o.caps=caps;o.seat=seat;
 if(hair){
  o.hairId=person->id;o.hairTop=g.src->profile.top;
  if(device&&!caps&&!g.src->hairUV.empty()){
   IDirect3DBaseTexture9* t=nullptr;device->GetTexture(0,&t);o.strands.reset(t);
  }
 }
 if(person){o.coat[0]=person->amount[0];o.coat[1]=person->key.s?-person->amount[1]:person->amount[1];o.coat[2]=person->amount[2];o.coat[3]=(g.src->rigid?-1.f:1.f)*(1.f+float((UINT(person->id)*2654435761u)>>12)/1048576.f);}
 o.sb=sb;o.wear=wear;o.vb=vb;o.ib=ib;o.nv=nv;o.nt=nt;o.bones=(kind&2)?std::max(1,std::min(g.bones,48)):0;memcpy(o.at,g_vsc[0],64);if(o.bones)memcpy(o.m,g_vsc[64],size_t(o.bones)*48);
}
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back){      // after ground and cars; the caller holds the state block and c0..c3 of the vertex shader
 if(laterFrame!=g_presents)later.clear();if(later.empty()&&Splat::notes.empty()&&!Things::any())return;if(!laterReady(d)){later.clear();Splat::notes.clear();return;}
 Lamps::bind(d);{float g[4]={T_lamp,T_bootff,0,0};d->SetPixelShaderConstantF(7,g,1);}
 d->SetVertexShader(skinVs);d->SetPixelShader(snowPs);d->SetVertexDeclaration(skinDecl);if(!grain)grain=readDDS(d,"clump_ff.dds");d->SetTexture(0,grain?grain:tex[2]);if(!Coat::fine)Coat::fine=readDDS(d,"grit.dds");Coat::bindGrit(d);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 auto set=[&](UINT at,const float* v,UINT n){SetVSCF_og?SetVSCF_og(d,at,v,n):d->SetVertexShaderConstantF(at,v,n);};          // past the hook: its copy belongs to the game's own bodies
 const double submitStart=nowMs();float eye[4]={};d->GetPixelShaderConstantF(0,eye,1);
 bool coated_=false;for(auto& o:later){const int k=std::min(Cloth::STAGES-1,std::max(0,int(o.wear)));const float how[12]={o.bones?1.f:0.f,std::min(1.f,o.wear-k),fabsf(o.coat[3]),o.strands?1.f:0.f,o.coat[0],o.coat[1],o.coat[2],o.coat[3],eye[0],eye[1],eye[2],0};if(o.sb){d->SetStreamSource(1,o.sb,o.nv*k*UINT(sizeof(Cloth::Stage)),sizeof(Cloth::Stage));d->SetStreamSource(2,o.sb,o.nv*(k+1)*UINT(sizeof(Cloth::Stage)),sizeof(Cloth::Stage));}d->SetVertexShader(o.sb?markVs:o.caps?coatVs:skinVs);if(o.caps!=coated_){coated_=o.caps;d->SetPixelShader(coated_?coatPs:snowPs);d->SetTexture(0,coated_?coatPic:grain?grain:tex[2]);}if(o.seat)d->SetStreamSource(1,o.seat,0,sizeof(Cloth::Seat));d->SetVertexDeclaration(o.sb?markDecl:o.caps?coatDecl:skinDecl);set(4,o.at[0],4);set(8,how,3);if(o.bones)set(16,o.m,UINT(o.bones)*3);
  if(o.strands)d->SetTexture(5,o.strands.get());
  d->SetStreamSource(0,o.vb,0,o.sb?sizeof(Cloth::Base):sizeof(Cloth::Vert));d->SetIndices(o.ib);if(DIP_og)DIP_og(d,D3DPT_TRIANGLELIST,0,0,o.nv,0,o.nt);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,o.nv,0,o.nt);}
 d->SetStreamSource(1,nullptr,0,0);d->SetStreamSource(2,nullptr,0,0);d->SetVertexShader(skinVs);d->SetVertexDeclaration(skinDecl);if(coated_){d->SetPixelShader(snowPs);d->SetTexture(0,grain?grain:tex[2]);}
 d->SetTexture(5,nullptr);submitMs+=nowMs()-submitStart;
 // Snowballs on walls and cars: the same snow, laid out flat.
 if(!Splat::notes.empty()){d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);for(auto& q:Splat::notes){auto& m=Splat::cast3[q.shape];if(m.t.empty())continue;
   if(!sv[q.shape]){void* to;const UINT a=UINT(m.v.size()*40),b=UINT(m.t.size()*2);if(FAILED(Raw::of(d)->CreateVertexBuffer(a,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&sv[q.shape],nullptr)))continue;if(FAILED(Raw::of(d)->CreateIndexBuffer(b,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&si[q.shape],nullptr))){sv[q.shape]->Release();sv[q.shape]=nullptr;continue;}if(SUCCEEDED(sv[q.shape]->Lock(0,0,&to,0))){memcpy(to,m.v.data(),a);sv[q.shape]->Unlock();}if(SUCCEEDED(si[q.shape]->Lock(0,0,&to,0))){for(size_t i=0;i<m.t.size();i++)((WORD*)to)[i]=WORD(m.t[i]);si[q.shape]->Unlock();}}
   const float at[4][4]={{q.x.x,q.x.y,q.x.z,0},{q.y.x,q.y.y,q.y.z,0},{q.n.x,q.n.y,q.n.z,0},{q.at.x,q.at.y,q.at.z,1}},how[4]={0,0,0,0};set(4,at[0],4);set(8,how,1);d->SetStreamSource(0,sv[q.shape],0,40);d->SetIndices(si[q.shape]);const UINT nv=UINT(m.v.size()),nt=UINT(m.t.size()/3);if(DIP_og)DIP_og(d,D3DPT_TRIANGLELIST,0,0,nv,0,nt);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,nv,0,nt);}
  Splat::notes.clear();}
 Things::raster(d,thingVs,thingPs,set);
 later.clear();d->SetTexture(7,nullptr);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
static void send(remixapi_MeshHandle mesh,const Geo& g,int kind,bool powder=false,int soft=0,bool boot=false){      // soft: 1 the thin layer in the cloth, 2 the heaps on it
 static remixapi_Transform bone[85];const int n=(kind&2)?std::min(g.bones,48):0;for(int i=0;i<n;i++)memcpy(&bone[i],g_vsc[64+3*i],48);
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestEnabled=TRUE;bl.alphaTestCompareOp=4;bl.alphaTestReferenceValue=127;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;
 bl.textureColorOperation=3;bl.textureAlphaOperation=powder?3:4;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 // powder: corner x picture against one half (3 = times). It was 4 = times two, which every spot passes: whole white triangles instead of grains.
 if(boot)soft=1; // inverse opacity, as on the coat
 if(soft){NightTint::on(bl);bl.textureAlphaOperation=5;if(soft==1){bl.alphaTestEnabled=FALSE;bl.alphaTestCompareOp=7;bl.alphaTestReferenceValue=0;bl.alphaBlendEnabled=TRUE;bl.srcColorBlendFactor=7;bl.dstColorBlendFactor=6;}else bl.alphaTestCompareOp=1;}      // 5 = times four; one minus alpha is the cover; heaps where it is under one half
 remixapi_InstanceInfoBoneTransformsEXT bt={};if(n){bt.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BONE_TRANSFORMS_EXT;bt.boneTransforms_values=bone;bt.boneTransforms_count=n;bl.pNext=&bt;}
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=mesh;ob.doubleSided=TRUE;if(soft||boot)ob.categoryFlags=REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP|(soft==1||boot?REMIXAPI_INSTANCE_CATEGORY_BIT_DECAL_NO_OFFSET:0);auto& t=ob.transform.matrix;
 for(int r=0;r<3;r++){for(int c=0;c<3;c++)t[r][c]=n?(r==c?1.f:0.f):g_vsc[c][r];t[r][3]=g_vsc[3][r];}
 g_rx->DrawInstance(&ob);
}
// Everybody near is in the list, with snow or without, so that nobody takes over the snow of the one he walks past. All pieces with bones of one person come with the
// very same place: the first one decides for the whole picture, and a person has only one place in a picture.
static bool whois(P at,int kind,Body& who){
 std::lock_guard<std::mutex> l(lock);const DWORD t=GetTickCount();const bool skin=(kind&2)!=0;static struct{P at;int id;}seen[96];static int ns=0;static LONG frame=-1;if(frame!=g_presents){frame=g_presents;ns=0;}
 Body* w=nullptr;bool known=false;if(skin)for(int i=0;i<ns&&!known;i++){const P v=seen[i].at-at;if(fabsf(v.x)+fabsf(v.y)+fabsf(v.z)<.002f){known=true;for(int j=0;j<bodies;j++)if(seen[i].id&&body[j].id==seen[i].id)w=&body[j];}}
 if(!known){float best=1.1f;
  for(int i=0;i<bodies;i++){const DWORD old=t-body[i].drawn;const P v=at-body[i].at-(skin&&old<400?body[i].way*(old*.001f):P{0,0,0});if(fabsf(v.x)>=best||fabsf(v.y)>=best)continue;      // expected where his walk leads him
   const float up=body[i].mode?-.9f:.35f,r=sqrtf(v.x*v.x+v.y*v.y)+(skin?fabsf(v.z):v.z>up&&v.z<1.3f?.2f:9.f);
   if(skin&&(old<400&&r>.12f+.012f*old||body[i].taken==g_presents&&r>.06f))continue;      // nobody is faster than twelve metres a second
   if(r<best){best=r;w=&body[i];}}
  if(skin&&ns<96)seen[ns++]={at,w?w->id:0};}
 if(!w)return false;if(skin){const DWORD old=t-w->drawn;if(w->taken!=g_presents){if(old>0&&old<400){const P v=(at-w->at)*(1000.f/old);w->way=v.len()<14?w->way+(v-w->way)*std::min(1.f,old*.012f):P{0,0,0};}else if(old)w->way={0,0,0};}w->at=at;w->taken=g_presents;}w->drawn=t;who=*w;
 if(!IsRemix()&&!who.key.still){if(!who.key.a&&who.amount[0]>.006f)who.key.a=1;if(!who.key.b&&who.amount[1]>.02f)who.key.b=1;if(!who.key.c&&who.amount[2]>.02f)who.key.c=1;}      // the shader knows no steps: it ends where nothing is left
 return true;
}

static Geo* mesh(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc,int kind,const Body& who,uint64_t& h){
 IDirect3DVertexBuffer9* vb=nullptr;UINT off=0,st=0;d->GetStreamSource(0,&vb,&off,&st);if(!vb)return nullptr;vb->Release();
 h=(uint64_t(size_t(vb))<<32)^(uint64_t(UINT(b)+mi)*2654435761u)^(uint64_t(si)<<20)^pc^(uint64_t(nv)<<44);if(lies.is(vb,b+INT(mi),nv))h^=0x9E3779B97F4A7C15ull;
 Geo* g=h==lastKey&&lastGeo?lastGeo:&geo[h];lastKey=h;lastGeo=g;g->used=turn;if(g->bad)return nullptr;
 if(!g->src){if(!read(d,b,mi,nv,si,pc,kind,*g)){g->bad=true;return nullptr;}
  static int qa=GetFileAttributesA("people_dump.flag")!=INVALID_FILE_ATTRIBUTES;if(qa)dump(*g,who,kind);}
 return g;
}
// ---- the knees: just before the game draws a leg its bones are changed, right after it (and our layer) they are put back
static float kept[48][12];static uint64_t moved=0;static int lifts=0;
static IDirect3DVertexBuffer9* bareVb=nullptr;static UINT bareOff=0,bareSt=0;
static void untuck(IDirect3DDevice9* d){if(!bareVb)return;d->SetStreamSource(0,bareVb,bareOff,bareSt);bareVb->Release();bareVb=nullptr;}
#include "Crowd.h"
static bool hairlike(const Geo& g){return g.src->profile.type==Cloth::Surface::Hair||g.src->profile.type==Cloth::Surface::Cap;}
static bool brimmed(const Cloth::Src& s){for(auto& q:s.v)if(q.p.y>.215f&&q.p.z>.60f)return true;return false;}
// The game's buffer goes out of the first stream, ours in, until the piece is drawn. One copy is made a frame; until all are there nobody borrows this person's clothes.
static void tuck(IDirect3DDevice9* d,Geo& g,Skate::Who& s,int woman){
 if(bareVb||g_presents-Skate::hatsAt>2)return;if(!s.fit.head&&++s.hatTries<90){s.hatWait=g_presents;return;}
 const auto& q=s.fit;auto mm=[](float v){return uint64_t(int(v*500+1000.5f)&2047);};const uint64_t head=1|mm(q.lo.x)<<1|mm(q.hi.x)<<12|mm(q.lo.y)<<23|mm(q.hi.y)<<34|mm(q.hi.z)<<45|uint64_t(woman)<<60;
 Tucked* t=nullptr;for(auto& k:g.tucked)if(k.head==head)t=&k;
 const UINT from=UINT(Crowd::b+INT(Crowd::mi)),nv=Crowd::nv;
 if(!t){static LONG made=-1;s.hatWait=g_presents;
#ifndef RINK_LAB
  if(made==g_presents)return;
#endif
  made=g_presents;IDirect3DVertexBuffer9 *vb=nullptr,*to=nullptr;UINT off=0,st=0;d->GetStreamSource(0,&vb,&off,&st);if(!vb)return;const UINT bytes=(from+nv)*st;void *a=nullptr,*b=nullptr;
  if(st>=24&&from<30000&&nv==g.src->v.size()&&SUCCEEDED(Raw::of(d)->CreateVertexBuffer(bytes,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&to,nullptr))){
   if(SUCCEEDED(vb->Lock(off,bytes,&a,D3DLOCK_READONLY))){if(SUCCEEDED(to->Lock(0,0,&b,0))){memcpy(b,a,bytes);const Skate::HatOn on=Skate::hatOn(q,woman);const bool hair=hairlike(g),brim=hair&&brimmed(*g.src);
     for(UINT i=0;i<nv;i++){const P p=g.src->v[i].p;if(p.z<.45f)continue;const P n=Skate::under(on,woman,p,hair,brim);memcpy((BYTE*)b+(from+i)*st+g.posAt,&n,12);}to->Unlock();}vb->Unlock();}
   if(!b){to->Release();to=nullptr;}}
  vb->Release();if(g.tucked.size()>=4){size_t k=0;for(size_t i=1;i<g.tucked.size();i++)if(g.tucked[i].used<g.tucked[k].used)k=i;g.tucked.erase(g.tucked.begin()+k);}
  g.tucked.push_back({});t=&g.tucked.back();t->head=head;t->vb.reset(to);static int said=0;if(said++<12)Log("hat: %s of %u corners tucked in %s",hairlike(g)?"hair":"head",nv,to?"":"FAILED");}
 t->used=turn;if(!t->vb)return;UINT st=0;d->GetStreamSource(0,&bareVb,&bareOff,&bareSt);if(!bareVb)return;st=bareSt;d->SetStreamSource(0,t->vb.get(),0,st);
}
// a skater: every bone in the pose of Skate.h, as far as it is not the game's own turn (Who::own)
static bool skate(IDirect3DDevice9* d,Geo& g,const Body& who,P at){
 const int woman=who.knee<-1.5f;signed char* part=g.part[woman];if(!g.sorted[woman]){g.regions=Skate::regions(*g.src);Skate::sort(*g.src,woman,part);Skate::leads(*g.src,part,g.lead[woman]);Skate::fingers(*g.src,woman,part,g.finger[woman]);Skate::measure(*g.src,woman,part,g.fit[woman]);g.sorted[woman]=true;}Skate::Who& s=Skate::of(who.id,woman);const bool onHead=g.fit[woman].head;{Skate::Fit part=g.fit[woman];if(hairlike(g)&&part.head){part.lo=part.lo+P{.010f,.012f,0};part.hi=part.hi-P{.010f,.006f,.012f};}if(part.head||part.leg>0)Skate::grow(s.fit,part);}      // the hat is made for the skull and hair pressed flat: under loose hair some heads are open
 const int n=std::min(g.bones,48);
 if(s.frame!=g_presents){float yaw=s.yaw;for(int j=0;j<n;j++)if(part[j]>=0&&part[j]<=Skate::Neck){const float* m=g_vsc[64+3*j];yaw=atan2f(-m[1],m[5]);break;}Skate::step(s,at,yaw,Skate::clockMs());s.frame=g_presents;}
 const float down=Skate::sink(s),up=down>0?-down*(1-s.own):s.lift*s.own;
 for(int j=0;j<n;j++){const int p=part[j];if(p<0)continue;float* m=g_vsc[64+3*j];memcpy(kept[j],m,48);if(g.lead[woman][p]==j){memcpy(s.raw[p],m,48);s.rawAt[p]=g_presents;}const int nail=g.finger[woman][j];Skate::mix(nail>=0?s.finger[p==Skate::HandR][nail]:s.m[p],kept[j],s.own,Skate::jointOf(p,woman),m);m[11]+=up;if(d)SetVSCF_og(d,64+3*j,m,3);moved|=1ull<<j;}
 if(moved)lifts++;if(d&&moved&&onHead)tuck(d,g,s,woman);return moved!=0;
}
// d null: only the numbers are changed, not the constants of the card
static bool bend(IDirect3DDevice9* d,Geo& G,const Body& who,P at){
 if(who.knee<0)return skate(d,G,who,at);Geo* g=&G;if(!g->legs.any)return false;Gait& q=gaitOf(who.id);const Legs& l=g->legs;const LONG now=g_presents;
 if(q.frame!=now&&((l.thigh[0]>=0&&l.calf[0]>=0)||(l.thigh[1]>=0&&l.calf[1]>=0))){stride(q,l,at,who.knee,nowMs());q.frame=now;}
 if(now-q.frame>2||std::max(q.s[0],q.s[1])<.015f)return false;
 for(int j=0;j<std::min(g->bones,48);j++)if(l.part[j]&&q.s[l.side[j]]>=.015f){float* m=g_vsc[64+3*j];memcpy(kept[j],m,48);join(q.turn[l.side[j]][l.part[j]-1].m,kept[j],m);if(d)SetVSCF_og(d,64+3*j,m,3);moved|=1ull<<j;}
 if(moved)lifts++;return moved!=0;
}
// The hooks bracket the same DrawIndexedPrimitive. Reuse the lookup on the way
// out instead of a second mutex, nearest-person search and GetStreamSource.
struct PendingDraw{Geo* g=nullptr;bool searched=false,matched=false;Body who;uint64_t key;int regions=0;};static PendingDraw pending;
// Loose hair is drawn after the body, by a shader of its own: on a skater it stayed where the game has the head, half a metre behind the leaning one (Snow1550 s241, s247).
static bool strands(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){
 moved=0;if(!wading||T_people<.5f||T_off>.5f||nv<8||pc<4||GetTickCount()-told>2500)return false;const P at={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]};Body who;bool on=false;
 {std::lock_guard<std::mutex> l(lock);for(int i=0;i<bodies&&!on;i++)if(body[i].knee<0&&g_presents-body[i].taken<2){const P v=body[i].at-at;if(fabsf(v.x)+fabsf(v.y)+fabsf(v.z)<.004f){who=body[i];on=true;}}}
 if(!on||who.mode)return false;uint64_t h;Geo* g=mesh(d,b,mi,nv,si,pc,2,who,h);return g&&skate(d,*g,who,at);
}
static bool knees(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){
 if(!bound&&g_looseHair)return strands(d,b,mi,nv,si,pc);
 const int kind=bound;moved=0;if(!(kind&2)||!wading||T_people<.5f||T_off>.5f||nv<8||pc<4||GetTickCount()-told>2500)return false;
 Body who;const P at={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]};pending.searched=true;pending.matched=whois(at,kind,who);if(!pending.matched)return false;
 pending.who=who;if(fabsf(who.knee)<.02f||who.mode)return false;uint64_t h;Geo* g=mesh(d,b,mi,nv,si,pc,kind,who,h);
 if(!g)return false;
 const bool bent=bend(d,*g,who,at);
 if(kind&4){
  pending.g=g;pending.key=h;pending.regions=0;
  if(bent&&who.knee<0){
   const int r=std::max(0,g->regions);
   if(r&&Crowd::passOf(d)==0)pending.regions=r;
  }
 }
 return bent;
}
static void settle(IDirect3DDevice9* d){untuck(d);for(int j=0;j<48;j++)if(moved>>j&1){memcpy(g_vsc[64+3*j],kept[j],48);SetVSCF_og(d,64+3*j,kept[j],3);}moved=0;}
// Remix submits immediately. Remember the highest shell seen last frame
// instead of stacking crystals on all three or four layers of short hair.
static bool outerHair(int id,float top){
 struct Shell{int id=0;LONG frame=-9;float best=0,prior=0;bool sent=false;};
 static Shell shells[48];Shell* o=shells;
 for(auto& s:shells){if(s.id==id){o=&s;break;}if(s.frame<o->frame)o=&s;}
 if(o->id!=id||o->frame!=g_presents){
  const float prior=(o->id==id&&o->frame==g_presents-1)?o->best:0.f;
  *o={id,g_presents,0,prior,false};
 }
 o->best=std::max(o->best,top);
 if(o->sent||top+.0001f<o->prior)return false;
 o->sent=true;return true;
}
static void clothe(IDirect3DDevice9* d,Geo& g,Body& who,P at,int kind,uint64_t h){
 const bool rx=IsRemix();
 const auto surface=g.src->profile.type;
 const bool scalp=g.src->profile.scalp;if(surface==Cloth::Surface::Skin&&!(scalp&&Cloth::capsOn&&(rx?coatReady():coatPic&&coatPs&&coatVs&&coatDecl)))return;
 const bool hair=surface==Cloth::Surface::Hair||scalp,cover=hair||surface==Cloth::Surface::Cap;
 if(hair&&(who.knee<0||!who.key.a||(rx&&!outerHair(who.id,g.src->profile.top))))return;
 if(cover){
  if(!who.key.a||(!rx&&!laterReady(d)))return;
  who.key={std::min(who.key.a,6)};who.hit=0;
 }
 if(rx){static std::vector<std::pair<const Geo*,P>> sent_;static LONG when=-1;if(when!=g_presents){when=g_presents;sent_.clear();}for(auto& q:sent_)if(q.first==&g&&(q.second-at).len()<.02f)return;sent_.push_back({&g,at});}      // Remix: the shadow and reflection passes draw it again, also when two people wear the same
 g.frame=g_presents;g.last=at;
 if((kind&2)&&g.legs.torso>=0&&who.mode==1)gaitOf(who.id).back=g_vsc[64+3*g.legs.torso+2][1]>0;      // chest to the sky: the snow sticks to the back
 if(who.key.b&&!who.key.still)who.key.s=gaitOf(who.id).back?1:0;
 if(who.hit&&(kind&2)&&(rx||laterReady(d))){Spot* m=nullptr;for(auto& q:g.spot)if(q.hit==who.hit)m=&q;
  if(!m){g.spot.push_back({});m=&g.spot.back();m->hit=who.hit;auto j=std::make_unique<Job>();j->g=h;j->hit=who.hit;j->rx=rx;j->s=g.src;order(std::move(j));}
  m->used=turn;if(m->ready&&m->nt){drawn+=int(m->nt);draws++;const float w=std::min(who.wear,float(Cloth::STAGES));if(rx){const int k=std::min(Cloth::STAGES-1,int(w));if(m->h[k]&&g_rx)send(m->h[k],g,kind);}else if(m->vb&&m->sb&&m->ib&&m->have>1)note(m->vb,m->sb,m->ib,m->nv,m->nt,std::min(w,m->have-1.f),g,kind);}}
 if(!who.key.any())return;
 // Far away the shoulders are all that shows: no hair beyond 16 m, no trousers and shoes beyond 30 m. That is a third of the draws in a full street.
 if(!who.key.still){const float away=(at-f.cam).len();if(hair){const float k=1-Cloth::ss(11.f,16.f,away);who.amount[0]*=k;if(rx)who.key.a=int(who.key.a*k+.5f);if(k<=0||rx&&!who.key.a)return;}
  if(!rx&&!cover){const float k=1-Cloth::ss(24.f,30.f,away);if(g.regions<0)g.regions=Skate::regions(*g.src);if(!(g.regions&Skate::TorsoRegion))for(int j=0;j<3;j++)who.amount[j]*=k;}
  if(away>30&&!cover){if(g.regions<0)g.regions=Skate::regions(*g.src);if(!(g.regions&Skate::TorsoRegion))return;}}
 // Remix bends the layer by itself, with one place per corner: that place is fitted to the poses people really take in these clothes. From a first one at once, again after four and after ten.
 int fits=0;if(rx&&Cloth::capsOn&&(kind&2)&&!who.key.still){if(!g.poses)g.poses=std::make_unique<Cloth::Pose>();auto& q=*g.poses;if(q.n<Cloth::POSES&&(!q.n||(at-g.poseAt).len()>.13f)&&Cloth::upright(*g.src,g_vsc[64])){q.add(g_vsc[64]);g.poseAt=at;}fits=q.n>=Cloth::POSES?2:q.n>=4?1:0;}
 auto lay=[&](const Body& on,Cloth::Key key,bool fabric,bool powder,bool caps){
  const UINT seed=rx&&!key.still&&!powder&&!caps?UINT(on.id)*2654435761u:0;
  const bool boot=powder&&!caps&&key.c&&T_bootrx>.5f&&!g.src->rigid&&g.src->profile.top<.36f&&powderReady(true);
  int gentle=rx&&caps?softReady():0;if(gentle&&!key.still){const float away=(at-f.cam).len();if(g.farSnow?away<10.5f:away>12.5f)g.farSnow=!g.farSnow;if(g.farSnow)gentle|=4;}const int id=caps?(rx?key.a|fits<<3|gentle<<5:0)|1<<21:key.id()|int(seed&0x7fc00000u)|(boot?1<<20:0);Layer* l=nullptr;for(auto& q:g.layer)if(q.id==id)l=&q;
  if(!l){if(caps&&(kind&2)&&(rx?!g.poses||!g.poses->n:!Cloth::upright(*g.src,g_vsc[64])))goto other;g.layer.push_back({});l=&g.layer.back();l->id=id;}      // made only while he stands: his pose is worked in
  if(!l->asked){l->asked=true;l->powder=powder;l->boot=boot;l->soft=gentle>0;auto j=std::make_unique<Job>();j->g=h;j->k=key;j->fabric=fabric;j->powder=powder;j->boot=boot;j->caps=caps;j->soft=gentle;j->seed=seed;j->layerId=id;j->rx=rx;j->s=g.src;
   if(caps&&(kind&2)){if(rx)j->pose=std::make_unique<Cloth::Pose>(*g.poses);else{j->pose=std::make_unique<Cloth::Pose>();j->pose->add(g_vsc[64]);}}
   if(key.still){j->lie=std::make_unique<Cloth::Lying>();memcpy(j->lie->bone,g_vsc[64],sizeof j->lie->bone);j->lie->up=P{g_vsc[0][2],g_vsc[1][2],g_vsc[2][2]}.unit();}
   order(std::move(j));}
  l->used=turn;if(!l->ready){other:Layer* o=nullptr;for(auto& q:g.layer)if((q.id>>20)==(id>>20)&&q.ready&&q.nt&&(!o||q.used>o->used))o=&q;if(!o)return;l=o;l->used=turn;}
  if(!l->nt)return;drawn+=int(l->nt);draws++;
  if(rx){if(l->h&&g_rx)send(l->h,g,kind,l->powder,l->soft?1:0,l->boot);if(l->core&&g_rx&&(at-f.cam).len()<18)send(l->core,g,kind,false,2);}else if(l->vb&&laterReady(d)){Body soft=on;if(caps)soft.amount[0]*=Cloth::ss(0,600,float(GetTickCount()-l->born));note(l->vb,nullptr,l->ib,l->nv,l->nt,0,g,kind,fabric?&soft:nullptr,d,caps,l->sb);}else if(l->vb&&!caps&&program(d)&&((kind&8)==0||plain[kind>>2&1]))paint(d,*l,kind);};
 // FusionFix caches only the regions present. Snowfall and melting are continuous.
 const bool fabric=!rx&&!who.key.still&&laterReady(d);
 Cloth::Key key=who.key;Body on=who;
 // What fell on him lies there as Cloth::caps; the old layer keeps what he picked up in a fall or walked through.
 if(Cloth::capsOn&&!key.still&&(rx?coatReady():fabric&&coatPic&&coatPs&&coatVs&&coatDecl)){
  if(key.a){Cloth::Key k;k.a=std::min(6,who.knee<0?(key.a+1)/2:key.a);Body fell=who;if(who.knee<0)fell.amount[0]*=.5f;if(!rx||k.a)lay(fell,k,fabric,rx,true);}
  on.amount[0]=0;key.a=0;if(cover)return;}
 if(!key.any())return;
 if(fabric){key.a=on.amount[0]>0;key.b=on.amount[1]>0;key.c=on.amount[2]>0;key.s=0;}
 const bool powder=rx&&!key.still&&powderReady();if(powder&&who.knee<0)key.a=(key.a+1)/2;      // who skates shakes off half of it
 lay(on,key,fabric,powder,false);
}
static void draw(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){
 untuck(d);const int kind=bound;const bool rx=IsRemix();if(T_people<.5f||T_off>.5f||GetTickCount()-told>2500||nv<8||pc<4||(!rx&&!(kind&6)))return;
 const P at={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]};Body who;
 if(!rx&&pending.g){
  who=pending.who;
  if(pending.regions){auto& skater=Skate::of(who.id,who.knee<-1.5f);skater.observe(pending.regions);skater.snow=who.amount[0];}
  if(who.key.any()||who.hit)clothe(d,*pending.g,who,at,kind,pending.key);
  return;
 }
 if(!rx&&pending.searched){if(!pending.matched)return;who=pending.who;}
 else if(!whois(at,kind,who))return;
 if(!who.key.any()&&!who.hit)return;
 uint64_t h;Geo* pg=mesh(d,b,mi,nv,si,pc,kind,who,h);if(!pg)return;Geo& g=*pg;
 if(!rx&&!(kind&4)){
  if(g.src->profile.type!=Cloth::Surface::Hair)return;
  DWORD colour=0;d->GetRenderState(D3DRS_COLORWRITEENABLE,&colour);if(!(colour&7))return;
 }
 clothe(d,g,who,at,kind,h);
}
#include "RxFolk.h"
static void after(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){
 static bool in=false;if(in||RxFolk::inside)return;in=true;const double t=nowMs();
 __try{draw(d,b,mi,nv,si,pc);}__except(EXCEPTION_EXECUTE_HANDLER){any=false;T_people=0;Log("people snow: fault, off");}
 spent+=nowMs()-t;in=false;
}
static bool raise(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){
 if(RxFolk::watched){const void* s=RxFolk::watched;RxFolk::watched=nullptr;RxFolk::watch(s,d);}
 pending.g=nullptr;pending.searched=false;if(RxFolk::inside){if(!RxFolk::drawn_){RxFolk::drawn_=true;RxFolk::learn(RxFolk::fx,d);}
  if(!RxFolk::hatG)return false;Crowd::b=b;Crowd::mi=mi;Crowd::nv=nv;__try{tuck(d,*RxFolk::hatG,*RxFolk::hatW,RxFolk::hatW->woman);}__except(EXCEPTION_EXECUTE_HANDLER){RxFolk::hatG=nullptr;T_people=0;Log("people for Remix: fault while a head goes under its hat, off");}return bareVb!=nullptr;}
 Crowd::b=b;Crowd::mi=mi;Crowd::nv=nv;Crowd::si=si;Crowd::pc=pc;
 const double t=nowMs();bool r=false;__try{r=knees(d,b,mi,nv,si,pc);}__except(EXCEPTION_EXECUTE_HANDLER){moved=0;wading=false;T_people=0;Log("people knees: fault, off");}spent+=nowMs()-t;return r;
}
static void tick(IDirect3DDevice9* d,bool rx){                  // once a frame, render thread
 static bool first=true;if(first){first=false;void** vt=*(void***)d;const bool a=MH_CreateHook(vt[92],(void*)&vsHk,(void**)&vsOg)==MH_OK&&MH_EnableHook(vt[92])==MH_OK;
  bool b=SetVSCF_og!=nullptr;if(!b)b=MH_CreateHook(vt[94],(void*)&vcHk,(void**)&SetVSCF_og)==MH_OK&&MH_EnableHook(vt[94])==MH_OK;
  bool c=DIP_og!=nullptr;if(!c)c=MH_CreateHook(vt[82],(void*)&DIP_hk,(void**)&DIP_og)==MH_OK&&MH_EnableHook(vt[82])==MH_OK;Log("people snow: hooks %d %d %d",a,b,c);if(!a||!b||!c)T_people=0;}
 if(rx)RxFolk::start();ease();turn++;lastKey=0;lastGeo=nullptr;{const double t=nowMs();finish(d,rx);handMost=std::max(handMost,nowMs()-t);}Crowd::tick();
 if(turn%120==0){size_t bytes=0;int n=0;for(auto g=geo.begin();g!=geo.end();){auto& L=g->second.layer;for(size_t i=0;i<L.size();){if(turn-L[i].used>(rx?900u:2400u)&&L[i].ready){drop(L[i]);L.erase(L.begin()+i);}else{bytes+=L[i].nv*(L[i].sb?72:40)+L[i].nt*6;n++;i++;}}
   auto& M=g->second.spot;for(size_t i=0;i<M.size();){if(turn-M[i].used>1800&&M[i].ready){drop(M[i]);M.erase(M.begin()+i);}else{bytes+=M[i].nv*(28+12*(Cloth::STAGES+1))+M[i].nt*6;i++;}}
   if(turn-g->second.used>1800){for(auto& q:g->second.layer)drop(q);for(auto& q:g->second.spot)drop(q);g=geo.erase(g);}else{if(g->second.src)bytes+=g->second.src->v.size()*32+g->second.src->t.size()*4+g->second.src->hairUV.size()*4;++g;}}
  static int said=0;if(++said%5==0){if(draws||uploads||lifts)Log("people snow: %.1f knee lifts, %d bodies, %.1f draws and %.0f triangles a frame, %.3f ms, %u meshes %d layers %.1f MB, %d new, %d failed, %d of %d vertex shaders; handing over %.3f ms at most, %d marks of snowballs, %.0f ms beside the game at most, %.3f ms FF submission",lifts/600.,bodies,draws/600.,drawn/600.,spent/600,UINT(geo.size()),n,bytes/1048576.,uploads,failed,peds,rows,handMost,marks,markMs,submitMs/600);falter.say();handMost=0;lifts=draws=drawn=uploads=0;spent=submitMs=0;}}
 for(size_t i=0;i<grave.size();)if(turn-grave[i].first>8){if(g_rx)g_rx->DestroyMesh(grave[i].second);grave[i]=grave.back();grave.pop_back();}else i++;
}
static void lost(){for(int i=0;i<3;i++){if(sv[i])sv[i]->Release();if(si[i])si[i]->Release();sv[i]=nullptr;si[i]=nullptr;}Splat::notes.clear();reset();later.clear();if(skinVs)skinVs->Release();skinVs=nullptr;if(snowPs)snowPs->Release();snowPs=nullptr;if(skinDecl)skinDecl->Release();skinDecl=nullptr;if(markVs)markVs->Release();markVs=nullptr;if(markDecl)markDecl->Release();markDecl=nullptr;if(coatDecl)coatDecl->Release();coatDecl=nullptr;if(thingVs)thingVs->Release();thingVs=nullptr;if(thingPs)thingPs->Release();thingPs=nullptr;if(coatVs)coatVs->Release();coatVs=nullptr;if(coatPs)coatPs->Release();coatPs=nullptr;if(coatPic)coatPic->Release();coatPic=nullptr;Things::clear();laterBad=false;if(pix)pix->Release();pix=nullptr;if(pixLog)pixLog->Release();pixLog=nullptr;if(decl[0])decl[0]->Release();decl[0]=nullptr;if(grain)grain->Release();grain=nullptr;tried=false;}
}
