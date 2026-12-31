#pragma once
// Buttons that are buttons. Two kinds of clothes:
// 1. GTA IV painted them on. VIWinter\buttons.bin (tools/winter/people/buttons.py, chosen by eye) says for each piece where: place on the body, size, places in the piece's
//    own picture. Each one is put on the fine mesh as a body: rounded rim, sunk middle, four holes, two stitches; or a metal dome that carries the painted button.
// 2. GTA IV modelled them, as plates with six or eight corners. No list: every small round plate of a piece is found and turned on a lathe, with its own place, size,
//    height and picture. Nothing is added there, nothing moves.
// They hang on the bones of what is under them and have the corner layout of the piece, so nobody draws anything extra. Plain C++, any thread after load().
#include "NpcShape.h"
#include <algorithm>
#include <unordered_map>
#include <cstdio>
#include <mutex>
namespace NpcButton {
using NpcShape::V3;using NpcShape::Layout;using NpcShape::Mesh;
#pragma pack(push,1)
struct At{int16_t x,y,z;uint8_t r,kind;uint16_t u,v,tu,tv,cu,cv,ru,rv;};      // tenths of a millimetre; kind 0 sewn through, 1 a dome of metal; places in the picture / 65535: colour, thread, middle of the painted button and its size
#pragma pack(pop)
static std::unordered_map<uint64_t,std::vector<At>> list;static std::once_flag once;
static void load(const char* path){std::call_once(once,[&]{FILE* f=fopen(path,"rb");if(!f)return;uint32_t h[2]={};if(fread(h,4,2,f)==2&&h[0]==0x4e54424f&&h[1]<20000)for(uint32_t i=0;i<h[1];i++){uint64_t k;uint32_t n;if(fread(&k,8,1,f)!=1||fread(&n,4,1,f)!=1||n>64)break;std::vector<At> a(n);if(fread(a.data(),sizeof(At),n,f)!=n)break;list[k]=std::move(a);}fclose(f);});}
// The painted button and its painted shadow and buttonhole would look out from under the modelled one: the ring around it becomes cloth again, a piece of the cloth
// beside it, fitted at the border. all: its middle too (relief map). Far away the modelled button is not drawn, there the middle of the painted one stays.
template<class Pic> static int heal(Pic& p,uint64_t key,bool all){const auto it=list.find(key);if(it==list.end()||p.w<64||p.h<64)return 0;const int K=28;const Pic from=p;
 for(const At& b:it->second){const float cu=b.cu/65535.f*p.w-.5f,cv=b.cv/65535.f*p.h-.5f,ru=std::max(1.f,b.ru/65535.f*p.w),rv=std::max(1.f,b.rv/65535.f*p.h),E=2.0f;
  auto ring=[&](float ox,float oy,float s[K][3]){for(int k=0;k<K;k++){const float a=6.2831853f*k/K;const uint8_t* q=from.at(int(floorf(cu+ox*ru+cosf(a)*ru*E+.5f)),int(floorf(cv+oy*rv+sinf(a)*rv*E+.5f)));for(int j=0;j<3;j++)s[k][j]=q[j];}};
  float s[K][3],mid[3];ring(0,0,s);for(int j=0;j<3;j++){float t[K];for(int k=0;k<K;k++)t[k]=s[k][j];std::sort(t,t+K);mid[j]=t[K/2];}bool use[K];int n=0;for(int k=0;k<K;k++){float d=0;for(int j=0;j<3;j++)d+=fabsf(s[k][j]-mid[j]);n+=use[k]=d<110;}if(n<6)continue;
  // where the cloth beside it is most like the cloth around it
  float best=1e9f,bx=0,by=0,s2[K][3];for(int k=0;k<16;k++){const float a=6.2831853f*(k%8+.5f*(k>7))/8,d=k>7?4.2f:3.3f,ox=cosf(a)*d,oy=sinf(a)*d;ring(ox,oy,s2);float e=0;for(int i=0;i<K;i++)for(int j=0;j<3;j++)e+=fabsf(s2[i][j]-(use[i]?s[i][j]:mid[j]));
   for(int y=-2;y<=2;y++)for(int x=-2;x<=2;x++){const uint8_t* q=from.at(int(cu+(ox+x*.6f)*ru+.5f),int(cv+(oy+y*.6f)*rv+.5f));for(int j=0;j<3;j++)e+=.8f*fabsf(q[j]-mid[j]);}if(e<best){best=e;bx=ox;by=oy;}}
  ring(bx,by,s2);const int X=int(ru*E)+1,Y=int(rv*E)+1,jx=int(floorf(bx*ru+.5f)),jy=int(floorf(by*rv+.5f));
  for(int y=-Y;y<=Y;y++)for(int x=-X;x<=X;x++){const int px=int(floorf(cu+.5f))+x,py=int(floorf(cv+.5f))+y;const float dx=(px-cu)/ru,dy=(py-cv)/rv,d=sqrtf(dx*dx+dy*dy);const float e=std::min(1.f,std::max(0.f,(1.86f-d)/.35f));if(e<=0||(!all&&d<.84f))continue;float w=0,c[3]={};
   for(int k=0;k<K;k++)if(use[k]){const float a=6.2831853f*k/K,qx=cosf(a)*E-dx,qy=sinf(a)*E-dy,g=1/(qx*qx+qy*qy+.05f);w+=g*g;for(int j=0;j<3;j++)c[j]+=g*g*(s[k][j]-s2[k][j]);}
   const uint8_t* o=from.at(px+jx,py+jy);uint8_t* q=p.at(px,py);for(int j=0;j<3;j++)q[j]=uint8_t(std::min(255.f,std::max(0.f,q[j]+(o[j]+c[j]/w-q[j])*e+.5f)));}}
 return int(it->second.size());}
template<class Pic> static void bareAt(Pic& m,float u,float v,float a,float b){const float cu=u*m.w-.5f,cv=v*m.h-.5f,ru=std::max(1.f,a*m.w)*1.1f,rv=std::max(1.f,b*m.h)*1.1f;for(int y=int(cv-rv);y<=int(cv+rv)+1;y++)for(int x=int(cu-ru);x<=int(cu+ru)+1;x++){const float p=(x-cu)/ru,q=(y-cv)/rv;if(p*p+q*q<1){m.at(x,y)[1]=0;m.at(x,y)[3]=230;}}}      // no weave on a button
template<class Pic> static void bare(Pic& m,uint64_t key){const auto it=list.find(key);if(it!=list.end())for(const At& b:it->second)bareAt(m,b.cu/65535.f,b.cv/65535.f,b.ru/65535.f,b.rv/65535.f);}
// ---- one body. c on the cloth (or the back of the plate), n outwards, s to the side, t up; like = a corner to copy everything else from
struct Ring{float r,z,nr,nz,ao;};
struct Body{V3 c,n,s,t;float r=0,h=0;std::vector<uint8_t> like;float uv[6]={};};      // uv: place in the picture = uv[0..1] + uv[2..3] * side + uv[4..5] * up, in metres
static uint16_t put(Mesh& m,const Layout& L,const Body& b,float x,float y,float z,V3 nn,float u,float v,float ao){std::vector<uint8_t> q(b.like);const V3 p=b.c+b.s*x+b.t*y+b.n*z,no=(b.s*nn.x+b.t*nn.y+b.n*nn.z).unit();memcpy(&q[L.p],&p,12);memcpy(&q[L.n],&no,12);const float w[2]={u,v};memcpy(&q[L.uv],w,8);if(L.t>=0){const V3 a=(b.s-no*b.s.dot(no)).unit();memcpy(&q[L.t],&a,12);}if(L.c>=0)for(int j=0;j<3;j++)q[L.c+j]=uint8_t(q[L.c+j]*ao);m.v.insert(m.v.end(),q.begin(),q.end());return uint16_t(m.nv++);}
static void tri(Mesh& m,int a,int b,int c){m.ix.push_back(uint16_t(a));m.ix.push_back(uint16_t(b));m.ix.push_back(uint16_t(c));}
static void lathe(Mesh& m,const Layout& L,const Body& b,const Ring* R,int n,float top,int N,const float* one){int first=0;auto uv=[&](float x,float y,float* o){const float d=sqrtf(x*x+y*y),k=d>.92f*b.r?.92f*b.r/d:1;for(int j=0;j<2;j++)o[j]=one?one[j]:b.uv[j]+(b.uv[2+j]*x+b.uv[4+j]*y)*k;};float o[2];
 for(int k=0;k<n;k++)for(int j=0;j<N;j++){const float a=6.2831853f*j/N,x=cosf(a),y=sinf(a);uv(x*R[k].r*b.r,y*R[k].r*b.r,o);const int i=put(m,L,b,x*R[k].r*b.r,y*R[k].r*b.r,R[k].z*b.h,{x*R[k].nr,y*R[k].nr,R[k].nz},o[0],o[1],R[k].ao);if(!k&&!j)first=i;}
 for(int k=0;k+1<n;k++)for(int j=0;j<N;j++){const int a=first+k*N+j,c=first+k*N+(j+1)%N,d=a+N,e=c+N;tri(m,a,c,e);tri(m,a,e,d);}uv(0,0,o);const int mid=put(m,L,b,0,0,top*b.h,{0,0,1},o[0],o[1],R[n-1].ao);for(int j=0;j<N;j++)tri(m,first+(n-1)*N+j,first+(n-1)*N+(j+1)%N,mid);}
// the mesh may be wound the other way round: turn what came after ni0
static void wind(Mesh& m,const Layout& L,size_t ni0,int sign){if(sign<0)for(size_t t=ni0;t+2<m.ix.size();t+=3)std::swap(m.ix[t+1],m.ix[t+2]);}
static int sense(const uint8_t* v,const Layout& L,const uint16_t* ix,size_t ni){int same=0,all=0;auto f3=[&](uint32_t i,int o){V3 a;memcpy(&a,v+size_t(i)*L.stride+o,12);return a;};for(size_t t=0;t+2<ni&&all<400;t+=3){const V3 a=f3(ix[t],L.p),g=(f3(ix[t+1],L.p)-a).cross(f3(ix[t+2],L.p)-a);same+=g.dot(f3(ix[t],L.n))>0;all++;}return same*2<all?-1:1;}
// ---- 1. painted ones
static int add(Mesh& m,const Layout& L,uint64_t key){const auto it=list.find(key);if(it==list.end()||!m.nv)return 0;const uint32_t S=L.stride,nv0=m.nv;const size_t ni0=m.ix.size();int made=0;auto f3=[&](uint32_t i,int o){V3 a;memcpy(&a,&m.v[size_t(i)*S+o],12);return a;};auto f2=[&](uint32_t i,float* q){memcpy(q,&m.v[size_t(i)*S+L.uv],8);};
 for(const At& b:it->second){if(m.nv+190>65000)break;const V3 P{b.x*1e-4f,b.y*1e-4f,b.z*1e-4f};Body B;B.r=b.r*1.06e-4f;const float r=B.r;float best=1e9f,bu=0,bv=0;size_t bt=0;const float cu=b.cu/65535.f,cv=b.cv/65535.f;
  // first choice: exactly on the painted one
  for(size_t t=0;t<ni0;t+=3){if((f3(m.ix[t],L.p)-P).dot(f3(m.ix[t],L.p)-P)>.0036f)continue;float q[3][2];for(int k=0;k<3;k++)f2(m.ix[t+k],q[k]);const float ox=roundf((q[0][0]+q[1][0]+q[2][0])/3-cu),oy=roundf((q[0][1]+q[1][1]+q[2][1])/3-cv),x=cu+ox-q[0][0],y=cv+oy-q[0][1],ax=q[1][0]-q[0][0],ay=q[1][1]-q[0][1],bx=q[2][0]-q[0][0],by=q[2][1]-q[0][1],D=ax*by-ay*bx;if(fabsf(D)<1e-12f)continue;const float u=(x*by-y*bx)/D,v=(ax*y-ay*x)/D;if(u<-.02f||v<-.02f||u+v>1.02f)continue;
   const V3 a=f3(m.ix[t],L.p),w=a+(f3(m.ix[t+1],L.p)-a)*u+(f3(m.ix[t+2],L.p)-a)*v-P;if((f3(m.ix[t],L.n)+f3(m.ix[t+1],L.n)+f3(m.ix[t+2],L.n)).y<.3f)continue;const float s=w.dot(w);if(s<best){best=s;bu=u;bv=v;bt=t;}}
  // else the nearest point of a triangle that looks forward
  if(best>.02f*.02f){best=1e9f;for(size_t t=0;t<ni0;t+=3){const V3 a=f3(m.ix[t],L.p),e=f3(m.ix[t+1],L.p)-a,g=f3(m.ix[t+2],L.p)-a,d=P-a;if(d.dot(d)>.0025f)continue;if((f3(m.ix[t],L.n)+f3(m.ix[t+1],L.n)+f3(m.ix[t+2],L.n)).y<.6f)continue;
   const float A=e.dot(e),B_=e.dot(g),C=g.dot(g),D=d.dot(e),E=d.dot(g),q=A*C-B_*B_;if(q<1e-14f)continue;float u=(D*C-E*B_)/q,v=(E*A-D*B_)/q;u=std::min(1.f,std::max(0.f,u));v=std::min(1.f-u,std::max(0.f,v));const V3 w=a+e*u+g*v-P;const float s=w.dot(w);if(s<best){best=s;bu=u;bv=v;bt=t;}}if(best>.012f*.012f)continue;}
  const uint32_t c3[3]={m.ix[bt],m.ix[bt+1],m.ix[bt+2]};const float w3[3]={1-bu-bv,bu,bv};V3 c{},n{};for(int k=0;k<3;k++){c=c+f3(c3[k],L.p)*w3[k];n=n+f3(c3[k],L.n)*w3[k];}n=n.unit();
  // on top of the cloth: as far out as the cloth comes under it, but not on a stilt
  float up=0;for(uint32_t i=0;i<nv0;i++){const V3 d=f3(i,L.p)-c;const float h=d.dot(n);if(d.dot(d)-h*h<r*r&&h>up&&h<.003f)up=h;}B.c=c+n*std::min(up,.0016f);B.n=n;B.s=V3{0,0,1}.cross(n).unit();B.t=n.cross(B.s);B.h=std::min(.0030f,std::max(.0015f,r*.30f));
  // bones of the three corners, mixed as at this point
  uint8_t wi[8];{float w[16]={};uint8_t id[16];int k=0;for(int a=0;a<3;a++){const uint8_t* q=&m.v[size_t(c3[a])*S];for(int j=0;j<4;j++){const float x=q[L.w+j]*w3[a];if(x<=0)continue;int y=0;while(y<k&&id[y]!=q[L.i+j])y++;if(y==k){if(k>15)continue;id[k]=q[L.i+j];w[k++]=0;}w[y]+=x;}}
   int o[4]={-1,-1,-1,-1};float sum=0;for(int j=0;j<4;j++){int y=-1;for(int i=0;i<k;i++)if(i!=o[0]&&i!=o[1]&&i!=o[2]&&(y<0||w[i]>w[y]))y=i;o[j]=y;if(y>=0)sum+=w[y];}int left=255;for(int j=0;j<4;j++){int x=o[j]>=0?int(w[o[j]]/sum*255+.5f):0;x=std::min(x,left);left-=x;wi[j]=uint8_t(x);wi[4+j]=o[j]>=0?id[o[j]]:0;}wi[0]=uint8_t(wi[0]+left);}
  const uint8_t* like=&m.v[size_t(c3[w3[0]>w3[1]?w3[0]>w3[2]?0:2:w3[1]>w3[2]?1:2])*S];B.like.assign(like,like+S);memcpy(&B.like[L.w],wi,4);memcpy(&B.like[L.i],wi+4,4);if(L.c>=0)for(int j=0;j<3;j++)B.like[L.c+j]=uint8_t(std::min(255,B.like[L.c+j]+(255-B.like[L.c+j])/3));
  // the picture's own turn on the piece is kept (a mirrored half included): whole turns of the corner under it
  float q3[3][2];for(int k=0;k<3;k++)f2(c3[k],q3[k]);const float u0=floorf(q3[0][0]*w3[0]+q3[1][0]*w3[1]+q3[2][0]*w3[2]),v0=floorf(q3[0][1]*w3[0]+q3[1][1]*w3[1]+q3[2][1]*w3[2]);const float one[2]={u0+b.u/65535.f,v0+b.v/65535.f},th[2]={u0+b.tu/65535.f,v0+b.tv/65535.f};
  if(b.kind==1){      // the painted one lies on the dome, turned as on the cloth
   const V3 e=f3(c3[1],L.p)-f3(c3[0],L.p),g=f3(c3[2],L.p)-f3(c3[0],L.p);const float a=e.dot(B.s),a2=e.dot(B.t),d=g.dot(B.s),d2=g.dot(B.t),D=a*d2-a2*d;if(fabsf(D)>1e-12f)for(int j=0;j<2;j++){const float x=q3[1][j]-q3[0][j],y=q3[2][j]-q3[0][j];B.uv[2+j]=(x*d2-y*a2)/D/1.06f;B.uv[4+j]=(y*a-x*d)/D/1.06f;}B.uv[0]=u0+cu;B.uv[1]=v0+cv;
   static const Ring dome[7]={{.93f,-.35f,1,-.1f,.45f},{1.f,.30f,1,.10f,.85f},{.97f,.62f,.8f,.6f,1},{.86f,.92f,.42f,1,1},{.62f,1.14f,.26f,1,1},{.36f,1.26f,.13f,1,1},{.15f,1.31f,.05f,1,1}};lathe(m,L,B,dome,7,1.32f,20,fabsf(D)>1e-12f?nullptr:one);made++;continue;}
  static const Ring sewn[7]={{.93f,-.35f,1,-.1f,.45f},{1.f,.35f,1,.12f,.85f},{.975f,.78f,.8f,.6f,1},{.88f,1.f,.15f,1,1},{.76f,.93f,-.45f,1,1},{.64f,.66f,-.55f,1,.86f},{.54f,.56f,-.05f,1,.86f}};lathe(m,L,B,sewn,7,.56f,20,one);
  const float hr=std::max(.0006f,r*.105f),ho=r*.235f,z=.56f*B.h+.00006f;for(int k=0;k<4;k++){const float x=(k&1?1:-1)*ho,y=(k&2?1:-1)*ho;int f=0;for(int j=0;j<6;j++){const int i=put(m,L,B,x+cosf(j*1.0472f)*hr,y+sinf(j*1.0472f)*hr,z,{0,0,1},one[0],one[1],.06f);if(!j)f=i;}for(int j=1;j<5;j++)tri(m,f,f+j,f+j+1);}
  // two stitches, from hole to hole
  for(int k=0;k<2;k++){const float x=(k?1:-1)*ho,w=hr*.46f,l=ho*1.02f,zt=.56f*B.h+hr*.85f;auto p=[&](float X,float Y,float Z,V3 N,float ao){return put(m,L,B,X,Y,Z,N,th[0],th[1],ao);};const int a=p(x-w,-l,z,{-1,0,.4f},.42f),b_=p(x-w,l,z,{-1,0,.4f},.42f),d=p(x,-l*.8f,zt,{0,-.2f,1},.66f),e=p(x,l*.8f,zt,{0,.2f,1},.66f),g=p(x+w,-l,z,{1,0,.4f},.42f),q=p(x+w,l,z,{1,0,.4f},.42f);tri(m,a,d,e);tri(m,a,e,b_);tri(m,d,g,q);tri(m,d,q,e);tri(m,a,g,d);tri(m,b_,e,q);}
  made++;}
 if(made)wind(m,L,ni0,sense(m.v.data(),L,m.ix.data(),ni0));
 return made;}
// ---- 2. the game's own plates. rest = the piece without them
static std::vector<Body> plates(const uint8_t* v,uint32_t nv,const Layout& L,const uint16_t* ix,uint32_t ni,std::vector<uint16_t>& rest){
 std::vector<Body> out;rest.clear();auto f3=[&](uint32_t i,int o){V3 a;memcpy(&a,v+size_t(i)*L.stride+o,12);return a;};std::vector<uint32_t> up(nv);for(uint32_t i=0;i<nv;i++)up[i]=i;auto root=[&](uint32_t a){while(up[a]!=a){up[a]=up[up[a]];a=up[a];}return a;};
 std::unordered_map<uint64_t,uint32_t> at;at.reserve(nv);for(uint32_t i=0;i<nv;i++){const V3 p=f3(i,L.p);auto q=[](float x){return uint64_t(int64_t(floorf(x*5e4f+.5f))+(1<<20))&0x1fffff;};const auto r=at.emplace(q(p.x)|q(p.y)<<21|q(p.z)<<42,i);if(!r.second)up[root(i)]=root(r.first->second);}
 for(uint32_t t=0;t+2<ni;t+=3){up[root(ix[t+1])]=root(ix[t]);up[root(ix[t+2])]=root(ix[t]);}std::unordered_map<uint32_t,std::vector<uint32_t>> part;for(uint32_t t=0;t+2<ni;t+=3)part[root(ix[t])].push_back(t);std::vector<bool> gone(ni/3+1,false);
 for(auto& g:part){const auto& T=g.second;if(T.size()<6||T.size()>64)continue;std::vector<uint32_t> C;for(uint32_t t:T)for(int k=0;k<3;k++)C.push_back(ix[t+k]);std::sort(C.begin(),C.end());C.erase(std::unique(C.begin(),C.end()),C.end());
  V3 n{};for(uint32_t t:T){const V3 a=f3(ix[t],L.p);V3 q=(f3(ix[t+1],L.p)-a).cross(f3(ix[t+2],L.p)-a);if(q.dot(f3(ix[t],L.n))<0)q=q*-1.f;n=n+q;}if(n.dot(n)<1e-16f)continue;n=n.unit();if(fabsf(n.z)>.9f)continue;Body B;B.n=n;B.s=V3{0,0,1}.cross(n).unit();B.t=n.cross(B.s);
  float a0=1e9f,a1=-1e9f,b0=1e9f,b1=-1e9f,h0=1e9f,h1=-1e9f;for(uint32_t i:C){const V3 p=f3(i,L.p);const float a=p.dot(B.s),b=p.dot(B.t),h=p.dot(n);a0=std::min(a0,a);a1=std::max(a1,a);b0=std::min(b0,b);b1=std::max(b1,b);h0=std::min(h0,h);h1=std::max(h1,h);}const float A=a1-a0,H=b1-b0,mx=std::max(A,H);if(mx<.007f||mx>.034f||std::min(A,H)<.76f*mx||h1-h0>.5f*mx)continue;const float ca=.5f*(a0+a1),cb=.5f*(b0+b1);
  // round: its rim has a corner in at least six of eight directions, all about as far out
  float far_[8]={},R=0;for(uint32_t i:C){const V3 p=f3(i,L.p);const float a=p.dot(B.s)-ca,b=p.dot(B.t)-cb,d=sqrtf(a*a+b*b);R=std::max(R,d);int k=int((atan2f(b,a)+3.14159265f)/.78539816f);k=std::min(7,std::max(0,k));far_[k]=std::max(far_[k],d);}int ok=0;for(float d:far_)ok+=d>.80f*R;if(ok<5||R>.60f*mx)continue;
  // its picture, laid flat: least squares over the corners that look outwards
  double M[3][3]={},Y[3][2]={};int n_=0;for(uint32_t i:C){if(f3(i,L.n).dot(n)<.35f)continue;const V3 p=f3(i,L.p);float q[2];memcpy(q,v+size_t(i)*L.stride+L.uv,8);const double x[3]={1,(p.dot(B.s)-ca)*1e3,(p.dot(B.t)-cb)*1e3};for(int a=0;a<3;a++){for(int b=0;b<3;b++)M[a][b]+=x[a]*x[b];for(int j=0;j<2;j++)Y[a][j]+=x[a]*q[j];}n_++;}if(n_<5)continue;
  bool bad=false;for(int a=0;a<3&&!bad;a++){int k=a;for(int b=a+1;b<3;b++)if(fabs(M[b][a])>fabs(M[k][a]))k=b;if(fabs(M[k][a])<1e-9){bad=true;break;}std::swap(M[a],M[k]);std::swap(Y[a],Y[k]);for(int b=0;b<3;b++)if(b!=a){const double f=M[b][a]/M[a][a];for(int c=0;c<3;c++)M[b][c]-=f*M[a][c];for(int j=0;j<2;j++)Y[b][j]-=f*Y[a][j];}}if(bad)continue;
  for(int j=0;j<2;j++){B.uv[j]=float(Y[0][j]/M[0][0]);B.uv[2+j]=float(Y[1][j]/M[1][1]*1e3);B.uv[4+j]=float(Y[2][j]/M[2][2]*1e3);}const float size=std::max(1e-5f,sqrtf(B.uv[2]*B.uv[2]+B.uv[3]*B.uv[3]+B.uv[4]*B.uv[4]+B.uv[5]*B.uv[5])*R);double e2=0;int ne=0;for(uint32_t i:C){if(f3(i,L.n).dot(n)<.35f)continue;const V3 p=f3(i,L.p);float q[2];memcpy(q,v+size_t(i)*L.stride+L.uv,8);const float a=p.dot(B.s)-ca,b=p.dot(B.t)-cb;for(int j=0;j<2;j++){const double d=B.uv[j]+B.uv[2+j]*a+B.uv[4+j]*b-q[j];e2+=d*d;}ne++;}if(sqrt(e2/ne)>.22*size)continue;      // a picture wrapped another way: stays as it is
  B.r=.97f*R;B.h=std::min(.0045f,std::max(.0014f,h1-h0));B.c=B.s*ca+B.t*cb+n*(h1-B.h);uint32_t near_=C[0];float bd=1e9f;for(uint32_t i:C){const V3 d=f3(i,L.p)-B.c-n*B.h;const float q=d.dot(d);if(q<bd&&f3(i,L.n).dot(n)>.3f){bd=q;near_=i;}}B.like.assign(v+size_t(near_)*L.stride,v+size_t(near_+1)*L.stride);out.push_back(std::move(B));for(uint32_t t:T)gone[t/3]=true;if(out.size()>=40)break;}
 if(!out.empty())for(uint32_t t=0;t+2<ni;t+=3)if(!gone[t/3])for(int k=0;k<3;k++)rest.push_back(ix[t+k]);
 return out;}
template<class Pic> static void bare(Pic& m,const std::vector<Body>& B){for(const Body& b:B)bareAt(m,b.uv[0],b.uv[1],sqrtf(b.uv[2]*b.uv[2]+b.uv[4]*b.uv[4])*b.r,sqrtf(b.uv[3]*b.uv[3]+b.uv[5]*b.uv[5])*b.r);}
static int round_(Mesh& m,const Layout& L,const std::vector<Body>& B,int sense_){const size_t ni0=m.ix.size();int n=0;static const Ring R[7]={{1.f,-.35f,1,-.1f,.5f},{1.f,.42f,1,.12f,.9f},{.975f,.70f,.80f,.6f,1},{.90f,.88f,.34f,1,1},{.74f,.95f,.12f,1,1},{.45f,.99f,.05f,1,1},{.2f,1.f,.02f,1,1}};for(const Body& b:B){if(m.nv+190>65000)break;lathe(m,L,b,R,7,1.f,b.r>.008f?24:18,nullptr);n++;}wind(m,L,ni0,sense_);return n;}
}
