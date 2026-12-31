// The rooms behind the windows as real geometry, near and far. Once a frame, at the first wall with windows: every window that is big enough on the screen gets its furnished room drawn, seen only
// through its own glass, into a picture of the size of the screen with a depth buffer of its own. The twin of the wall shader (RealWindows.h) takes the room from there. All windows with the same room go out
// in one call (instances), in three finenesses. Which room, which lamps, which curtain: WindowRooms.h, the same for RTX. File formats: agents/rooms/FORMAT.md, made by tools/rooms/packmesh.py.
// Used by the game (RealWindowsLive.h) and by the test program (tools/rooms/walllab.cpp), which say with RM_... how a call goes out.
#pragma once
#include "WindowRooms.h"
#include <array>
#include <map>
namespace RealWindows{namespace Mesh{
using Rooms::Place;using Rooms::Opening;
#pragma pack(push,1)
struct Head{char is[4];DWORD version,nv,ni,np;float W,D,H,x0,z0,sill;DWORD spare;};struct PartF{DWORD first,count,flags,lod;char name[48];};struct VertF{float p[3],n[3],u[2],m[2];};
struct Inst{float o[3],code,axis[4],open[4],light[4],hue[3],lift,tint[3],spare,cloth[4],id[2],spread,gone;};     // origin minus eye, how the wall knows the pane; right and in; the opening; day, main, small, extra; id: which room this is, as the mask says it; spread: how much further out the side walls stand than in the model, with all that leans on them; gone: that side wall is not there, with all that leans on it (-1 left, 1 right, 2 both): the house has windows in it
#pragma pack(pop)
static_assert(sizeof(Head)==48&&sizeof(PartF)==64&&sizeof(VertF)==40&&sizeof(Inst)==128,"");
static float reach=130.f;static int smallest=12;static const int MOST=1500;           // metres; points on the screen of the shorter side; rooms a frame
struct Geo{IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;std::vector<PartF> part;UINT nv=0;float W=0,D=0,H=0,sill=0;DWORD bytes=0;void drop(){if(vb)vb->Release();if(ib)ib->Release();vb=nullptr;ib=nullptr;part.clear();}};
static bool make(IDirect3DDevice9* raw,const BYTE* b,size_t n,Geo& g){       // a file as it is on the disk -> buffers: 12 bytes a point (half a millimetre, 1/16 of a point of the picture)
 const Head& h=*(const Head*)b;if(n<sizeof(Head)||memcmp(h.is,"IV6M",4)||h.version!=2||!h.nv||h.nv>250000||!h.ni||h.ni>1200000||!h.np||h.np>64)return false;const bool wide=h.nv>65535;if(n<sizeof(Head)+h.np*sizeof(PartF)+size_t(h.nv)*sizeof(VertF)+size_t(h.ni)*(wide?4:2))return false;
 const PartF* p=(const PartF*)(b+sizeof(Head));const VertF* v=(const VertF*)(p+h.np);const BYTE* i=(const BYTE*)(v+h.nv);g.part.assign(p,p+h.np);for(auto& q:g.part)if(q.first+q.count>h.ni)return false;g.nv=h.nv;g.W=h.W;g.D=h.D;g.H=h.H;g.sill=h.sill;void* o=nullptr;g.bytes=h.nv*12+h.ni*(wide?4:2);
 if(FAILED(raw->CreateVertexBuffer(h.nv*12,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&g.vb,nullptr))||FAILED(raw->CreateIndexBuffer(h.ni*(wide?4:2),D3DUSAGE_WRITEONLY,wide?D3DFMT_INDEX32:D3DFMT_INDEX16,D3DPOOL_DEFAULT,&g.ib,nullptr))||FAILED(g.vb->Lock(0,0,&o,0))){g.drop();return false;}
 // fourth number of a point: which side wall it goes with when a room is wider than the model, -1 left, 1 right (half: floor and ceiling, only their edge goes along; packmesh.py says it for every piece of furniture; a file without that: only what lies in the walls)
 const bool sides=h.spare==1;const float edge=h.W*.5f-.02f;short* s=(short*)o;auto c=[](float x){return short(floorf(std::min(1.f,std::max(-1.f,x))*32767+.5f));};for(DWORD k=0;k<h.nv;k++,v++){*s++=c(v->p[0]/16);*s++=c(v->p[1]/16);*s++=c(v->p[2]/16);*s++=c(sides?v->m[0]:v->p[0]>edge?1.f:v->p[0]<-edge?-1.f:0.f);*s++=c(v->u[0]);*s++=c(v->u[1]);}g.vb->Unlock();if(FAILED(g.ib->Lock(0,0,&o,0))){g.drop();return false;}memcpy(o,i,h.ni*(wide?4:2));g.ib->Unlock();return true;}
struct Look{const Geo* g=nullptr;IDirect3DTexture9 *col=nullptr,*lit=nullptr;};       // a room or the curtains, ready to draw
// --- the camera of a draw of the game's
struct View{double m[4][4];double eye[3];int W,H;double focal;};              // place minus eye, 1 -> clip
static bool view(const float* w,const float* wvp,const float* eye,int W,int H,View& v){
 double A[3][3],I[3][3];for(int i=0;i<3;i++)for(int j=0;j<3;j++)A[i][j]=w[i*4+j];const double D=A[0][0]*(A[1][1]*A[2][2]-A[1][2]*A[2][1])-A[0][1]*(A[1][0]*A[2][2]-A[1][2]*A[2][0])+A[0][2]*(A[1][0]*A[2][1]-A[1][1]*A[2][0]);if(fabs(D)<1e-9)return false;
 for(int i=0;i<3;i++)for(int j=0;j<3;j++){const int a=(j+1)%3,b=(j+2)%3,c=(i+1)%3,e=(i+2)%3;I[i][j]=(A[a][c]*A[b][e]-A[a][e]*A[b][c])/D;}
 double t[3],o[3]={0,0,0};for(int i=0;i<3;i++){v.eye[i]=eye[i];t[i]=double(eye[i])-w[12+i];}for(int k=0;k<3;k++)for(int i=0;i<3;i++)o[k]+=t[i]*I[i][k];
 for(int j=0;j<4;j++){for(int i=0;i<3;i++){v.m[i][j]=0;for(int k=0;k<3;k++)v.m[i][j]+=I[i][k]*wvp[k*4+j];}v.m[3][j]=wvp[12+j];for(int k=0;k<3;k++)v.m[3][j]+=o[k]*wvp[k*4+j];}
 v.W=W;v.H=H;v.focal=H*.5*sqrt(v.m[0][1]*v.m[0][1]+v.m[1][1]*v.m[1][1]+v.m[2][1]*v.m[2][1]);return true;}
// --- which windows: a list of all within reach, made anew every four metres; from it, every frame, those in the picture that face the eye, the biggest first
struct Near{const Place* p;Rooms::Frame k;float fore=0,back=0;};static std::vector<Near> close_;static double closeAt[3]={1e9,1e9,1e9};struct Seen{const Near* n;float d,px;};static std::vector<Seen> seen_;
struct Hot{float c[3],out[2],s,r;};static std::vector<Hot> hot_;      // what the look over all windows nearby needs, beside close_: 28 bytes instead of the whole record. Middle from closeAt, shorter side, half the diagonal
static void gather(const View& v){
 const double mx=v.eye[0]-closeAt[0],my=v.eye[1]-closeAt[1],mz=v.eye[2]-closeAt[2];
 if(mx*mx+my*my+mz*mz>16){close_.clear();hot_.clear();for(int i=0;i<3;i++)closeAt[i]=v.eye[i];Rooms::around(closeAt,reach+4,[&](const Place& p,double){if(((p.kind&7)>2&&!Rooms::shopRoom(p))||p.fl&4)return;Near n={&p,Rooms::frameOf(p)};Rooms::depthOf(p,n.fore,n.back);if((closeAt[0]-n.k.c[0])*n.k.out[0]+(closeAt[1]-n.k.c[1])*n.k.out[1]>-4){close_.push_back(n);const auto& k=n.k;hot_.push_back({{float(k.c[0]-closeAt[0]),float(k.c[1]-closeAt[1]),float(k.c[2]-closeAt[2])},{float(k.out[0]),float(k.out[1])},float(std::min(k.W,k.H)),.5f*sqrtf(float(k.W*k.W+k.H*k.H))});}});}
 double side[2];for(int j=0;j<2;j++)side[j]=sqrt(v.m[0][j]*v.m[0][j]+v.m[1][j]*v.m[1][j]+v.m[2][j]*v.m[2][j])+1;      // the same for every window
 seen_.clear();const double ex=closeAt[0]-v.eye[0],ey=closeAt[1]-v.eye[1],ez=closeAt[2]-v.eye[2];for(size_t i=0;i<hot_.size();i++){const Hot& k=hot_[i];const double a=k.c[0]+ex,b=k.c[1]+ey,f=-(a*k.out[0]+b*k.out[1]);if(f<.08)continue;const double c=k.c[2]+ez,d2=a*a+b*b+c*c;if(d2>double(reach)*reach||k.s*v.focal*std::max(f,.05*sqrt(d2))<smallest*d2)continue;const double d=sqrt(d2);
  const double px=k.s*v.focal*std::max(f/d,.05)/d;const double r=k.r,w=a*v.m[0][3]+b*v.m[1][3]+c*v.m[2][3]+v.m[3][3];if(w<-r)continue;
  // outside the picture when its ball lies wholly beyond one side
  bool out=false;for(int j=0;j<2&&!out;j++){const double x=a*v.m[0][j]+b*v.m[1][j]+c*v.m[2][j]+v.m[3][j];out=fabs(x)-w>r*side[j];}if(!out)seen_.push_back({&close_[i],float(d),float(px)});}
 std::sort(seen_.begin(),seen_.end(),[](const Seen& a,const Seen& b){return a.px>b.px;});}
#include "FarRooms.h"
#include "InnerWall.h"
// --- the drawing
// First every pane goes into a picture of its own, the mask, nearest pane first: which room is to be seen at this point of the screen, and how the wall knows the pane. Then the rooms, each only where the mask has its number: a room that reaches
// behind another window (corner of a house, a wall behind a wall) can never show there, and a room with ten windows is drawn once.
static const char* const text[3]={
 "float4 X:register(c0);float4 Y:register(c1);float4 Z:register(c2);float4 M:register(c3);float4 D:register(c4);"      // M: 0 room, 1 curtain, 2 wall seen from inside and what belongs to it (InnerWall.h), 3 pane of the mask; height of the room; how much nearer; wall: darker towards the floor. D: distance -> depth
 "struct o_{float4 p:POSITION;float2 u:TEXCOORD0;float2 i:TEXCOORD1;float4 l:TEXCOORD2;float4 h:TEXCOORD3;float3 t:TEXCOORD4;};"
 "o_ main(float4 p4:POSITION,float2 u:TEXCOORD0,float4 O:TEXCOORD1,float4 A:TEXCOORD2,float4 R:TEXCOORD3,float4 L:TEXCOORD4,float4 H:TEXCOORD5,float4 T:TEXCOORD6,float4 C:TEXCOORD7,float4 G:TEXCOORD8){o_ o;float3 p=p4.xyz*16;"
 "if(M.x<.5){p.x+=sign(p4.w)*G.z;if(abs(p4.w)>.75&&(G.w>1.5||p4.w*G.w>.5))p=0;p.z+=H.w*saturate((p.z-2.05)/(M.y-2.05));}else if(M.x>2.5)p=float3(lerp(R.x-.003,R.y+.003,p.x),0,lerp(R.z-.003,R.w+.003,p.z));else if(M.x>1.5){p=float3(lerp(R.x,R.y,p.x)+u.x*32.767,p.y,lerp(R.z,R.w,p.z)+u.y*32.767);L.x*=abs(p4.w)*(M.w>.5?lerp(.80,1.06,saturate(p.z/2.8)):1);L.y*=p4.w<0;}else p=float3(lerp(C.x,C.y,p.x*T.w/1.5+.5),p.y,lerp(C.z,C.w,p.z/1.7));"
 "float4 v=float4(O.xyz+float3(A.xy*p.x+A.zw*p.y,p.z),1);float w=dot(v,Z);o.p=float4(dot(v,X),dot(v,Y),w*(1-(M.x>1.5&&M.x<2.5?T.w:M.z))*D.x+D.y,w);o.u=u;o.i=G.xy;o.l=L;o.h=M.x>2.5?float4(G.xy,0,O.w):float4(H.xyz,1);o.t=T.xyz;return o;}",
 "sampler2D col:register(s11);sampler2D lit:register(s8);sampler2D mask:register(s9);float4 F:register(c106);float4 P:register(c107);"               // F: cut out or not, 1 without pictures. P: one point of the screen
 "float4 main(float2 u:TEXCOORD0,float2 i:TEXCOORD1,float4 L:TEXCOORD2,float4 h:TEXCOORD3,float3 t:TEXCOORD4,float2 v:VPOS):COLOR0{float4 m=tex2Dlod(mask,float4((v+.5)*P.xy,0,0)),c=tex2D(col,u),l=tex2D(lit,u);clip(min(.002-max(abs(m.r-i.x),abs(m.g-i.y)),c.a-F.x));l*=l*4;"
 "if(F.y>.5){c=.5;l=1;}float3 s=l.r*L.x+l.g*L.y*h.rgb+l.a*L.z*float3(1.34,.88,.46)+l.b*abs(L.w)*(L.w<0?1:float3(.5,.74,1.25));return float4(sqrt(c.rgb*c.rgb*s*t),F.z>.5?c.a:m.a);}",
 "float4 main(float4 h:TEXCOORD3):COLOR0{return h;}"};
static std::vector<DWORD> code_[3];static IDirect3DVertexShader9* vs_=nullptr;static IDirect3DPixelShader9 *ps_=nullptr,*psMask=nullptr;static IDirect3DVertexDeclaration9* de_=nullptr;static IDirect3DTexture9 *target=nullptr,*mask=nullptr;static IDirect3DSurface9 *targetS=nullptr,*maskS=nullptr,*depth=nullptr;static IDirect3DVertexBuffer9* many=nullptr;static Geo plain,inner;static int tw=0,th=0;static bool bad=false;
static long rooms=0,draws=0,tris=0,passes=0,windows=0,missing=0,byLod[3]={},shared=0,sharedWindows=0;
static bool compile(decltype(&D3DCompile) cc){if(!Far::compile(cc))Far::on=false;for(int i=0;i<3;i++){ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(text[i],strlen(text[i]),"roommesh",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&b,&e))||!b){if(e){OutputDebugStringA((char*)e->GetBufferPointer());printf("%s\n",(char*)e->GetBufferPointer());}return false;}code_[i].assign((DWORD*)b->GetBufferPointer(),(DWORD*)((BYTE*)b->GetBufferPointer()+b->GetBufferSize()));b->Release();}return true;}
static void unmake(){for(IUnknown* u:{(IUnknown*)targetS,(IUnknown*)target,(IUnknown*)maskS,(IUnknown*)mask,(IUnknown*)depth})if(u)u->Release();targetS=maskS=depth=nullptr;target=mask=nullptr;tw=th=0;}
static void drop(){unmake();if(many)many->Release();plain.drop();inner.drop();many=nullptr;Far::drop();}      // before a reset
enum{INSTANCES=MOST*4};
static bool ready(IDirect3DDevice9* d,int W,int H){
 if(bad||code_[2].empty())return false;IDirect3DDevice9* raw=RM_RAW(d);
 static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_POSITION,0},{0,8,D3DDECLTYPE_SHORT2N,0,D3DDECLUSAGE_TEXCOORD,0},{1,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},{1,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,2},{1,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,3},{1,48,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,4},{1,64,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,5},{1,80,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,6},{1,96,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,7},{1,112,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,8},D3DDECL_END()};
 if(!vs_&&(FAILED(d->CreateVertexShader(code_[0].data(),&vs_))||FAILED(d->CreatePixelShader(code_[1].data(),&ps_))||FAILED(d->CreatePixelShader(code_[2].data(),&psMask))||FAILED(d->CreateVertexDeclaration(el,&de_)))){bad=true;return false;}
 if(!many&&FAILED(raw->CreateVertexBuffer(INSTANCES*sizeof(Inst),D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,0,D3DPOOL_DEFAULT,&many,nullptr))){bad=true;return false;}
 if(!plain.vb){void* o=nullptr;if(FAILED(raw->CreateVertexBuffer(48,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&plain.vb,nullptr))||FAILED(raw->CreateIndexBuffer(12,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&plain.ib,nullptr))||FAILED(plain.vb->Lock(0,0,&o,0))){plain.drop();bad=true;return false;}
  short* s=(short*)o;for(int i=0;i<4;i++){*s++=i&1?2048:0;*s++=0;*s++=i&2?2048:0;*s++=32767;*s++=0;*s++=0;}plain.vb->Unlock();if(FAILED(plain.ib->Lock(0,0,&o,0))){plain.drop();bad=true;return false;}const WORD ix[6]={0,1,2,2,1,3};memcpy(o,ix,12);plain.ib->Unlock();plain.nv=4;PartF p={0,6,0,0,""};plain.part.assign(1,p);}
 if(!inner.vb&&!Inner::make(raw,inner)){bad=true;return false;}
 if(tw!=W||th!=H){unmake();if(FAILED(raw->CreateTexture(W,H,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&target,nullptr))||FAILED(target->GetSurfaceLevel(0,&targetS))||FAILED(raw->CreateTexture(W,H,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&mask,nullptr))||FAILED(mask->GetSurfaceLevel(0,&maskS))||FAILED(raw->CreateDepthStencilSurface(W,H,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,TRUE,&depth,nullptr))){drop();bad=true;return false;}tw=W;th=H;}
 return true;}
struct Slot{int id;float light[4],hue[3],dye[3],glow[2];bool lit,signs;int curtain,blind,seed;unsigned long long hung;};static std::vector<int> slotOf;static std::vector<DWORD> touched;static std::vector<Slot> slot;      // the planned rooms of this frame; slotOf: -1 not in sight, -2 not read yet
static int litBy(const Place& p){const Rooms::PlanRoom* r=Rooms::roomOf(p);if(!r)return -1;const size_t n=size_t(r-Rooms::planRoom);return n<slotOf.size()&&slotOf[n]>=0?slot[slotOf[n]].lit:-1;}      // -1: no planned room drawn there, else is there light in it
// draws the rooms; know(number of a room, look): is it read already (-1: the curtains). Every state of the game's is as before afterwards. Number of windows with a room.
template<class F> static int pass(IDirect3DDevice9* d,const View& v,const Rooms::Hour& hour,F know){
 gather(v);const bool far_=Far::on&&Rooms::planRoom&&Rooms::planOn&&Far::seen;if(!far_&&!Far::cells.empty())Far::drop();if((seen_.empty()&&!far_)||!ready(d,v.W,v.H))return 0;if(far_)Far::look(RM_RAW(d),v.eye,hour);
 struct Job{Inst i;short geo;signed char curtain;BYTE lod;};static std::vector<Job> job;static std::vector<Inst> wall,under,pane,part[Inner::PARTS];job.clear();wall.clear();for(auto& q:part)q.clear();under.clear();pane.clear();      // under: whole panes with a piece of wall between two storeys, pane: what rooms are seen through
 static Look looks[128];static signed char has[128];const int nr=std::min(127,int(Rooms::rooms.size()));memset(has,0,sizeof has);
 auto look=[&](int r)->const Look*{const int k=r<0?127:r;if(k>127||(r>=0&&r>=nr))return nullptr;if(!has[k]){looks[k]=Look{};has[k]=know(r,looks[k])&&looks[k].g&&looks[k].g->vb&&looks[k].col&&looks[k].lit?1:-1;}return has[k]>0?&looks[k]:nullptr;};
 auto stands=[&](int r){bool all=look(r)!=nullptr;if(r>=0&&r<nr)for(short e:Rooms::rooms[r].also)all=look(e)&&all;return all;};      // asks for every mesh of the room, so that they are read one after the other
 double side[2];for(int j=0;j<2;j++)side[j]=sqrt(v.m[0][j]*v.m[0][j]+v.m[1][j]*v.m[1][j]+v.m[2][j]*v.m[2][j])+1;
 const Look* cloth=look(-1);int finest=0,shown=0,ids=0;float least=1e9f;
 auto base=[&](Inst& q,const double at[3],const float right[2],const float in[2],int id){for(int x=0;x<3;x++)q.o[x]=float(at[x]-v.eye[x]);q.axis[0]=right[0];q.axis[1]=right[1];q.axis[2]=in[0];q.axis[3]=in[1];q.id[0]=float(id&255)/255;q.id[1]=float(id>>8)/255;};
 auto walls=[&](Inst& q,int seed){const Rooms::Dice t={seed};for(int x=0;x<3;x++)q.tint[x]=.93f+.12f*t(61+x);};                    // every tenant's walls a shade of their own
 auto hang=[&](Inst& q,int curtain,const float dye[3],bool lit,bool turned){for(int x=0;x<3;x++)q.tint[x]=lit?(curtain>5&&curtain<12?2.1f:1.5f)*sqrtf(dye[x]):dye[x];q.light[1]*=.8f;q.light[2]*=.35f;q.light[3]*=.3f;q.spare=turned?-1.f:1.f;};
 auto add_=[&](const Inst& q,int room,int lod){Job j={};j.i=q;j.geo=short(room);j.curtain=-1;j.lod=BYTE(lod);job.push_back(j);for(short e:Rooms::rooms[room].also){j.geo=e;j.curtain=-2;job.push_back(j);}if(const int e=Rooms::rooms[room].with_;e>=0&&look(e)){j.geo=short(e);j.curtain=-2;job.push_back(j);}};
 // planned rooms: number in this frame, once each
 if(slotOf.size()!=Rooms::planRooms)slotOf.assign(Rooms::planRooms,-1);for(DWORD r:touched)if(r<slotOf.size())slotOf[r]=-1;touched.clear();slot.clear();
 for(const Seen& s:seen_){if(job.size()>=size_t(MOST)||ids>65000)break;const Place& p=*s.n->p;const auto& k=s.n->k;
  double near_=1e9;for(int i=0;i<4;i++){const double a=(i&1?.5:-.5)*k.W,b=(i&2?.5:-.5)*k.H;near_=std::min(near_,(k.c[0]+k.u[0]*a-v.eye[0])*v.m[0][3]+(k.c[1]+k.u[1]*a-v.eye[1])*v.m[1][3]+(k.c[2]+b-v.eye[2])*v.m[2][3]+v.m[3][3]);}const float in[2]={-k.out[0],-k.out[1]};
  // the glass is not always in the plane of the window's place (depths.py): one pane in its foremost and one in its hindmost plane cover every depth between them, from every side
  auto hung=[&](std::vector<Inst>& to,Inst q){const float a=s.n->fore,b=s.n->back;for(int x=0;x<2;x++)q.o[x]-=in[x]*a;to.push_back(q);if(a-b>.004f){for(int x=0;x<2;x++)q.o[x]+=in[x]*(a-b);to.push_back(q);}least=std::min(least,float(near_)-.02f-std::max(fabsf(a),fabsf(b)));};
  auto through=[&](std::vector<Inst>& to,int id,bool lit){Inst q={};base(q,k.c,k.u,in,id);q.code=(k.code+(lit?125:0))/255.f;q.open[0]=-k.W*.5f;q.open[1]=k.W*.5f;q.open[2]=-k.H*.5f;q.open[3]=k.H*.5f;hung(to,q);};
  if(const Rooms::PlanRoom* r=Rooms::roomOf(p)){
   const DWORD no=DWORD(r-Rooms::planRoom);int& at=slotOf[no];
   if(at==-1){touched.push_back(no);static Rooms::Inside in_;Rooms::inside(*r,hour,v.eye,in_);bool all=true;for(int i=0;i<in_.n;i++)all=stands(in_.piece[i].room)&&all;if(!all)at=-2;else{at=int(slot.size());Slot t={++ids};memcpy(t.light,in_.light,16);memcpy(t.hue,in_.hue,12);memcpy(t.dye,in_.dye,12);memcpy(t.glow,in_.glow,8);t.lit=in_.lit;t.signs=in_.signs;t.curtain=in_.curtain;t.blind=in_.blind;t.seed=r->seed;slot.push_back(t);shared++;
     for(int i=0;i<in_.n;i++){const Rooms::Piece& a=in_.piece[i];Inst q={};base(q,a.at,a.right,a.in,t.id);memcpy(q.light,t.light,16);q.light[2]*=t.glow[0];q.light[3]*=t.signs?-t.glow[1]:t.glow[1];memcpy(q.hue,t.hue,12);q.lift=a.lift;q.spread=a.spread;q.gone=a.gone;walls(q,r->seed);
      const float half=Rooms::rooms[a.room].W*.5f+a.spread,x=std::max(-half,std::min(half,-(q.o[0]*q.axis[0]+q.o[1]*q.axis[1]))),D=Rooms::rooms[a.room].D,y=std::max(0.f,std::min(D,-(q.o[0]*q.axis[2]+q.o[1]*q.axis[3]))),dx=q.o[0]+q.axis[0]*x+q.axis[2]*y,dy=q.o[1]+q.axis[1]*x+q.axis[3]*y,dz=q.o[2]+1.2f,dist=sqrtf(dx*dx+dy*dy+dz*dz);
      // a piece wholly beside or behind the picture stays away
      const double cx=q.o[0]+q.axis[2]*D*.5,cy=q.o[1]+q.axis[3]*D*.5,cz=q.o[2]+1.6,R=sqrt(half*half+D*D*.25+4.),cw=cx*v.m[0][3]+cy*v.m[1][3]+cz*v.m[2][3]+v.m[3][3];bool out=cw<-R;for(int j=0;j<2&&!out;j++){const double X=cx*v.m[0][j]+cy*v.m[1][j]+cz*v.m[2][j]+v.m[3][j];out=fabs(X)-cw>R*side[j];}if(out)continue;
      const int lod=dist<8&&finest<6?0:dist<28?1:2;finest+=lod==0;add_(q,a.room,lod);}
     const float* own=in_.n?Rooms::rooms[in_.piece[0].room].wall:nullptr;Inst tone={};if(own)walls(tone,r->seed);const bool home=r->kind<=RealWindows::Homes::HOTEL;
     for(int i=0;i<in_.np&&own;i++){const Rooms::Panel& a=in_.panel[i];Inst q={};base(q,a.at,a.right,a.in,t.id);q.open[0]=a.x0;q.open[1]=a.x1;q.open[2]=a.z0;q.open[3]=a.z1;
      // the wall as the others of this room, by day only what comes back from them; four times, the picture is grey
      const float s[4]={t.light[0]*own[3]*.7f,t.light[1]*own[4],t.light[2]*own[5]*t.glow[0],t.light[3]*own[6]*t.glow[1]};static const float SMALL[3]={1.34f,.88f,.46f},EXTRA[3]={.5f,.74f,1.25f};float l[3];for(int x=0;x<3;x++)l[x]=s[0]+s[1]*t.hue[x]+s[2]*SMALL[x]+s[3]*(t.signs?1:EXTRA[x]);
      q.light[0]=1;q.hue[0]=q.hue[1]=q.hue[2]=1;const float paint=home?.62f:.42f;for(int x=0;x<3;x++)q.tint[x]=4*l[x]*own[x]*own[x]*tone.tint[x];
      if(!a.window){part[Inner::WALL].push_back(q);if(a.z0<.01f){for(int x=0;x<3;x++)q.tint[x]=4*l[x]*paint;part[Inner::BASE].push_back(q);}continue;}
      for(int x=0;x<3;x++)q.tint[x]=4*(l[x]+.10f*t.light[0])*paint;part[!home?Inner::OFFICE:a.x1-a.x0>1.5f*(a.z1-a.z0)?Inner::WIDE:Inner::SASH].push_back(q);
      // the street behind it, once for every wall: four metres are the measure, the ground as far below as the storey says
      if(i==0||!in_.panel[i-1].window||in_.panel[i-1].right[0]!=a.right[0]||in_.panel[i-1].right[1]!=a.right[1]){const float m=a.wide*.5f+float(r->seed%7)*1.3f-4,g=-1.f-3.4f*std::min<int>(r->floor_,9);q.open[0]=m;q.open[1]=m+4;q.open[2]=g;q.open[3]=g+4;q.hue[0]=1.12f;q.hue[1]=.80f;q.hue[2]=.46f;const float day=1-hour.night;
       q.light[0]=5.5f*day+.012f;q.light[1]=.9f*hour.night;q.tint[0]=.88f;q.tint[1]=.96f;q.tint[2]=1.06f;part[Inner::SKY].push_back(q);q.light[0]=5.2f*day+.010f;q.tint[0]=1;q.tint[1]=.92f;q.tint[2]=.84f;part[Inner::STREET].push_back(q);}
      // its curtain, blind or shade hangs there for this eye too
      const Place& at_=Rooms::place[a.place];const int n=Rooms::planWindow[a.place].no&63,hung=t.curtain>=0?t.curtain:Rooms::blindAt(t.blind,t.seed,n);
      if(cloth&&hung>=0&&!(slot.back().hung>>n&1)){slot.back().hung|=1ull<<n;const auto f=Rooms::frameOf(at_);const float to[2]={-f.out[0],-f.out[1]};Inst c={};base(c,f.id,f.u,to,t.id);c.cloth[0]=-f.allW*.5f;c.cloth[1]=f.allW*.5f;c.cloth[2]=-f.allH*.5f;c.cloth[3]=f.allH*.5f;memcpy(c.light,t.light,16);memcpy(c.hue,t.hue,12);const Rooms::Dice e={(t.seed+n*37)%1021};hang(c,hung,t.dye,t.lit,e(5)>.5f);Job j={};j.i=c;j.curtain=(signed char)hung;const float d2=c.o[0]*c.o[0]+c.o[1]*c.o[1]+c.o[2]*c.o[2];j.lod=BYTE(d2<64?0:d2<784?1:2);job.push_back(j);}}}}
   if(at<0){missing++;continue;}Slot& t=slot[at];shown++;sharedWindows++;through(pane,t.id,t.lit);
   const int n=Rooms::planWindow[&p-Rooms::place].no&63,hung=t.curtain>=0?t.curtain:Rooms::blindAt(t.blind,t.seed,n);
   if(cloth&&hung>=0&&!(t.hung>>n&1)){t.hung|=1ull<<n;Inst q={};base(q,k.id,k.u,in,t.id);q.cloth[0]=-k.allW*.5f;q.cloth[1]=k.allW*.5f;q.cloth[2]=-k.allH*.5f;q.cloth[3]=k.allH*.5f;memcpy(q.light,t.light,16);memcpy(q.hue,t.hue,12);const Rooms::Dice c={(t.seed+n*37)%1021};hang(q,hung,t.dye,t.lit,c(5)>.5f);Job j={};j.i=q;j.curtain=(signed char)hung;j.lod=BYTE(s.d<8?0:s.d<28?1:2);job.push_back(j);}
   continue;}
  Opening o[Rooms::MOST_OPENINGS];const int n=Rooms::openings(p,k,hour,o);if(o[0].what!=Rooms::ROOM)continue;bool all=true;for(int i=0;i<n;i++)all=stands(o[i].room)&&all;if(!all){missing++;continue;}
  const int lod=s.d<8&&finest<6?0:s.d<28?1:2;finest+=lod==0;shown++;float whole=0;
  bool some=false;for(int i=0;i<n;i++)some=some||o[i].lit;for(int i=0;i<n;i++){const Opening& a=o[i];Inst q={};base(q,a.at,a.right,a.in,++ids);q.code=(k.code+(some?125:0))/255.f;q.open[0]=a.x0;q.open[1]=a.x1;q.open[2]=a.z0;q.open[3]=a.z1;memcpy(q.light,a.light,16);memcpy(q.hue,a.hue,12);q.lift=a.lift;walls(q,a.seed);hung(pane,q);add_(q,a.room,lod);whole+=(a.x1-a.x0)*(a.z1-a.z0);
   if(cloth&&a.curtain>=0){q.cloth[0]=a.cx0;q.cloth[1]=a.cx1;q.cloth[2]=a.cz0;q.cloth[3]=a.cz1;hang(q,a.curtain,a.dye,a.lit,a.curtainTurned);Job c={};c.i=q;c.curtain=(signed char)a.curtain;c.lod=BYTE(lod);job.push_back(c);}}
  if(whole<k.W*k.H-.02f){through(under,++ids,some);Inst q=under.back();for(int x=0;x<2;x++)q.o[x]=float(k.c[x]-v.eye[x]);q.light[0]=.35f*o[0].light[0]+.02f+.12f*o[0].light[1];q.tint[0]=.62f;q.tint[1]=.60f;q.tint[2]=.56f;q.hue[0]=q.hue[1]=q.hue[2]=1;wall.push_back(q);}}
 if(job.empty()&&Far::cells.empty())return 0;
 // one call for all windows with the same part: panes of the mask; plain walls, rooms, solid curtains, nets
 struct Run{const Look* l;const PartF* p;int mode,at,n;};static std::vector<Run> run;run.clear();static std::vector<Inst> list;list.clear();static Look none;none=Look{};none.g=&plain;for(int i=0;i<nr;i++)if(has[i]>0){none.col=looks[i].col;none.lit=looks[i].lit;break;}
 auto flat=[&](const std::vector<Inst>& q,int mode){if(q.empty())return;run.push_back({&none,&plain.part[0],mode,int(list.size()),int(q.size())});list.insert(list.end(),q.begin(),q.end());};flat(under,3);flat(pane,4);
 auto walls_=[&](const std::vector<Inst>& q,int p){if(q.empty())return;static Look in[1];in[0]=none;in[0].g=&inner;run.push_back({in,&inner.part[p],2,int(list.size()),int(q.size())});list.insert(list.end(),q.begin(),q.end());};walls_(wall,Inner::PLAIN);for(int p=0;p<Inner::PARTS;p++)walls_(part[p],p);
 bool some_[128][3]={},hung_[16][3]={};for(auto& j:job)if(j.lod<3){if(j.curtain<0){if(j.geo>=0&&j.geo<128)some_[j.geo][j.lod]=true;}else if(j.curtain<16)hung_[j.curtain][j.lod]=true;}      // most rooms and curtains are not there at all: no walk through the list for them
 auto add=[&](const Look* l,int mode,int which,int lod,bool soft){const Geo& g=*l->g;int top=0;for(auto& p:g.part)if(which<0||atoi(p.name)==which)top=std::max(top,int(p.lod));const DWORD use=DWORD(std::min(lod,top));const int at=int(list.size());for(auto& j:job)if((which<0?j.curtain<0&&looks+j.geo==l:j.curtain==which)&&j.lod==lod)list.push_back(j.i);const int n=int(list.size())-at;if(!n)return;
  for(auto& p:g.part)if(p.lod==use&&p.count&&(which<0||atoi(p.name)==which)&&!!(p.flags&64)==soft)run.push_back({l,&p,mode,at,n});};
 for(int r=0;r<nr;r++)if(has[r]>0)for(int l=0;l<3;l++)if(some_[r][l])add(looks+r,0,-1,l,false);
 if(cloth)for(int soft=0;soft<2;soft++)for(int c=0;c<16;c++)for(int l=0;l<3;l++)if(hung_[c][l])add(cloth,1,c,l,soft!=0);
 if(list.size()>INSTANCES)return 0;void* o=nullptr;if(!list.empty()){if(FAILED(many->Lock(0,UINT(list.size()*sizeof(Inst)),&o,D3DLOCK_DISCARD)))return 0;memcpy(o,list.data(),list.size()*sizeof(Inst));many->Unlock();}
 static const D3DRENDERSTATETYPE rs[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ZFUNC,D3DRS_ALPHABLENDENABLE,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_CULLMODE,D3DRS_COLORWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_FILLMODE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE,D3DRS_DEPTHBIAS,D3DRS_SLOPESCALEDEPTHBIAS,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_STENCILFUNC,D3DRS_STENCILREF,D3DRS_STENCILMASK,D3DRS_STENCILWRITEMASK,D3DRS_STENCILPASS,D3DRS_STENCILFAIL,D3DRS_STENCILZFAIL,D3DRS_TWOSIDEDSTENCILMODE};
 static const DWORD want[]={TRUE,TRUE,D3DCMP_LESSEQUAL,0,0,0,D3DCULL_NONE,15,TRUE,0,D3DFILL_SOLID,0,0,0,0,D3DBLEND_SRCALPHA,D3DBLEND_INVSRCALPHA,D3DBLENDOP_ADD,D3DCMP_ALWAYS,1,255,255,D3DSTENCILOP_REPLACE,D3DSTENCILOP_KEEP,D3DSTENCILOP_KEEP,FALSE};constexpr int N=sizeof rs/sizeof *rs;static_assert(sizeof want/sizeof *want==N,"");DWORD r0[N];float vc[5][4];D3DVIEWPORT9 vp;IDirect3DSurface9 *rt[4]={},*ds=nullptr;IDirect3DVertexShader9* v0=nullptr;IDirect3DPixelShader9* p0=nullptr;IDirect3DVertexDeclaration9* e0=nullptr;IDirect3DVertexBuffer9 *b0=nullptr,*b1=nullptr;IDirect3DIndexBuffer9* i0=nullptr;UINT off=0,stride=0,off1=0,stride1=0,f0=1,f1=1;
 for(int i=0;i<4;i++)d->GetRenderTarget(i,&rt[i]);d->GetDepthStencilSurface(&ds);d->GetViewport(&vp);for(int i=0;i<N;i++)d->GetRenderState(rs[i],&r0[i]);d->GetVertexShaderConstantF(0,vc[0],5);d->GetVertexShader(&v0);d->GetPixelShader(&p0);d->GetVertexDeclaration(&e0);d->GetStreamSource(0,&b0,&off,&stride);d->GetStreamSource(1,&b1,&off1,&stride1);d->GetStreamSourceFreq(0,&f0);d->GetStreamSourceFreq(1,&f1);d->GetIndices(&i0);
 for(int i=1;i<4;i++)if(rt[i])d->SetRenderTarget(i,nullptr);d->SetDepthStencilSurface(nullptr);RM_TEX(d,9,nullptr);d->SetRenderTarget(0,maskS);d->SetDepthStencilSurface(depth);for(int i=0;i<N;i++)if(r0[i]!=want[i])d->SetRenderState(rs[i],want[i]);
 d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0,1,0);d->SetVertexShader(vs_);d->SetPixelShader(psMask);d->SetVertexDeclaration(de_);
 {float c[5][4]={};static const int col[3]={0,1,3};for(int q=0;q<3;q++)for(int i=0;i<4;i++)c[q][i]=float(v.m[i][col[q]]);const float n=std::max(.1f,std::min(20.f,least)),f=reach+60;c[4][0]=f/(f-n);c[4][1]=-n*f/(f-n);RM_VC(d,0,c[0],3);RM_VC(d,4,c[4],1);const float P[4]={1.f/v.W,1.f/v.H,0,0};d->SetPixelShaderConstantF(107,P,1);}
 const Look* on=nullptr;bool soft=false,masked=false;const Geo* geo=nullptr;
 auto over=[&](){masked=true;d->SetRenderTarget(0,targetS);d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0);d->SetPixelShader(ps_);RM_TEX(d,9,mask);d->SetRenderState(D3DRS_STENCILFUNC,D3DCMP_EQUAL);d->SetRenderState(D3DRS_STENCILPASS,D3DSTENCILOP_KEEP);};
 for(auto& r:run){
  if(!masked&&r.mode<3)over();
  if(r.l!=on){on=r.l;RM_TEX(d,11,on->col);RM_TEX(d,8,on->lit);}const bool s=(r.p->flags&64)!=0;const float P[4]={s?.02f:r.p->flags&1?.45f:-1.f,r.mode>=2?1.f:0.f,s?1.f:0.f,0},m[4]={float(std::min(3,r.mode)),r.l->g->H,r.mode==4?2e-4f:0.f,r.p==&inner.part[Inner::WALL]?1.f:0.f};
  if(s!=soft){soft=s;d->SetRenderState(D3DRS_ALPHABLENDENABLE,s);d->SetRenderState(D3DRS_ZWRITEENABLE,!s);d->SetRenderState(D3DRS_COLORWRITEENABLE,s?7:15);}
  RM_VC(d,3,m,1);d->SetPixelShaderConstantF(106,P,1);if(geo!=r.l->g){geo=r.l->g;d->SetStreamSource(0,geo->vb,0,12);d->SetIndices(geo->ib);}
  d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|UINT(r.n));d->SetStreamSource(1,many,UINT(r.at*sizeof(Inst)),sizeof(Inst));d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);RM_DIP(d,geo->nv,r.p->first,r.p->count/3);draws++;tris+=long(r.p->count/3)*r.n;}
 if(soft){d->SetRenderState(D3DRS_ALPHABLENDENABLE,0);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);}long cards=0;if(far_){if(!masked)over();d->SetRenderState(D3DRS_STENCILFUNC,D3DCMP_NOTEQUAL);cards=Far::cards(d,v,plain.vb,plain.ib);}      // wherever no near room is
 if(masked){d->SetRenderState(D3DRS_STENCILFUNC,D3DCMP_ALWAYS);d->SetRenderState(D3DRS_STENCILPASS,D3DSTENCILOP_REPLACE);}
 d->SetStreamSourceFreq(0,f0?f0:1);d->SetStreamSourceFreq(1,f1?f1:1);d->SetRenderTarget(0,rt[0]);for(int i=1;i<4;i++)if(rt[i])d->SetRenderTarget(i,rt[i]);d->SetDepthStencilSurface(ds);d->SetViewport(&vp);for(int i=0;i<N;i++)if(r0[i]!=want[i])d->SetRenderState(rs[i],r0[i]);RM_VC(d,0,vc[0],5);d->SetVertexShader(v0);d->SetPixelShader(p0);d->SetVertexDeclaration(e0);d->SetStreamSource(0,b0,off,stride);d->SetStreamSource(1,b1,off1,stride1);d->SetIndices(i0);
 for(int i=0;i<4;i++)if(rt[i])rt[i]->Release();for(IUnknown* u:{(IUnknown*)ds,(IUnknown*)v0,(IUnknown*)p0,(IUnknown*)e0,(IUnknown*)b0,(IUnknown*)b1,(IUnknown*)i0})if(u)u->Release();
 for(auto& j:job)if(j.curtain==-1){rooms++;byLod[j.lod]++;}windows+=shown;passes++;return shown+(cards>0);}
}}
