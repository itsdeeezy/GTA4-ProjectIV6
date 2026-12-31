// Hair that moves: guide hairs with physics, every drawn hair hangs on its three nearest guides. Processor only, no Direct3D and no game in here.
// The simulation is a port of AMD TressFX 4.1 (src/Shaders/TressFXSimulation.hlsl), its steps keep their names. Ours in it: four guides at a time with SSE, a fixed step of time, the pull to the hairstyle by length,
// gravity only as far as the head is tilted (the hairstyle already lies as it hangs), drag of the air instead of a plain wind force, the head as a grid of distances, a hard limit for the length.
//
// Copyright (c) 2020 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without
// limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following
// conditions:
//
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT
// SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
// OTHER DEALINGS IN THE SOFTWARE.
#pragma once
#include <vector>
#include <memory>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <emmintrin.h>
namespace Tress {
constexpr int Nodes=8,Most=128,Mix=14;      // points of a guide, guides of a head, steps of a weight
constexpr float Step=1.f/60;
struct V{float x=0,y=0,z=0;};
static V operator+(V a,V b){return{a.x+b.x,a.y+b.y,a.z+b.z};}static V operator-(V a,V b){return{a.x-b.x,a.y-b.y,a.z-b.z};}static V operator*(V a,float k){return{a.x*k,a.y*k,a.z*k};}static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}static float len(V a){return sqrtf(dot(a,a));}
static V cross(V a,V b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
// A place in the world: turned by m (rows, for columns of points), then moved by t
struct Pose{float m[3][3]={{1,0,0},{0,1,0},{0,0,1}};double t[3]={};
 V turn(V p)const{return{m[0][0]*p.x+m[0][1]*p.y+m[0][2]*p.z,m[1][0]*p.x+m[1][1]*p.y+m[1][2]*p.z,m[2][0]*p.x+m[2][1]*p.y+m[2][2]*p.z};}
 V back(V p)const{return{m[0][0]*p.x+m[1][0]*p.y+m[2][0]*p.z,m[0][1]*p.x+m[1][1]*p.y+m[2][1]*p.z,m[0][2]*p.x+m[1][2]*p.y+m[2][2]*p.z};}};
static void quat(const Pose& a,float* q){const auto& m=a.m;const float tr=m[0][0]+m[1][1]+m[2][2];if(tr>0){float r=sqrtf(tr+1);q[3]=.5f*r;r=.5f/r;q[0]=(m[2][1]-m[1][2])*r;q[1]=(m[0][2]-m[2][0])*r;q[2]=(m[1][0]-m[0][1])*r;}
 else{int i=0;if(m[1][1]>m[0][0])i=1;if(m[2][2]>m[i][i])i=2;const int j=(i+1)%3,k=(i+2)%3;float r=sqrtf(std::max(1e-9f,m[i][i]-m[j][j]-m[k][k]+1));q[i]=.5f*r;r=.5f/r;q[3]=(m[k][j]-m[j][k])*r;q[j]=(m[j][i]+m[i][j])*r;q[k]=(m[k][i]+m[i][k])*r;}}
static Pose between(const Pose& a,const Pose& b,float k){Pose o;float p[4],q[4];quat(a,p);quat(b,q);float d=0;for(int i=0;i<4;i++)d+=p[i]*q[i];float n=0;for(int i=0;i<4;i++){p[i]=p[i]*(1-k)+q[i]*(d<0?-k:k);n+=p[i]*p[i];}n=1/sqrtf(std::max(1e-12f,n));for(float& i:p)i*=n;const float x=p[0],y=p[1],z=p[2],w=p[3];
 const float m[3][3]={{1-2*(y*y+z*z),2*(x*y-w*z),2*(x*z+w*y)},{2*(x*y+w*z),1-2*(x*x+z*z),2*(y*z-w*x)},{2*(x*z-w*y),2*(y*z+w*x),1-2*(x*x+y*y)}};memcpy(o.m,m,36);for(int i=0;i<3;i++)o.t[i]=a.t[i]+(b.t[i]-a.t[i])*k;return o;}
// ---- a head or a coat as distances: 10 or 15 mm a cell, each with the way out and the distance of its middle from the skin (steps of .4 mm, up to 5 cm: 127 = farther away)
struct Skull{
 struct Cell{int8_t n[3],d;};int n[3]={};float lo[3]={},cell=.01f;std::vector<Cell> d;
 // skin: places and normals. side, below, above: how far around them
 void make(const std::vector<std::pair<V,V>>& skin,float size=.01f,float side=.045f,float below=.025f,float above=.06f,int wide=72){cell=size;const uint32_t nv=uint32_t(skin.size());auto at=[&](uint32_t i,int b){return b?skin[i].second:skin[i].first;};V least{9,9,9},most{-9,-9,-9};for(uint32_t i=0;i<nv;i++){const V p=at(i,0);if(p.x<least.x)least.x=p.x;if(p.y<least.y)least.y=p.y;if(p.z<least.z)least.z=p.z;if(p.x>most.x)most.x=p.x;if(p.y>most.y)most.y=p.y;if(p.z>most.z)most.z=p.z;}lo[0]=least.x;lo[1]=least.y;lo[2]=least.z;const float hi[3]={most.x,most.y,most.z};      /* written out: as a loop over k the compiler (19.5x, x86, O2) got lo wrong */ for(int k=0;k<3;k++){lo[k]-=k<2?side:below;n[k]=std::min(wide,int((hi[k]+(k<2?side:above)-lo[k])/cell)+1);}      // so far that the volume on top of the head is inside
  // All corners in one cell are one piece of skin in their middle, facing their mean way: single corners in folds and at seams face anywhere, and a hair 1 mm off the skin counted as 9 mm deep there
  const int N=n[0]*n[1]*n[2];struct Bit{V at,out;int n=0;};std::vector<Bit> bits(1);std::vector<int> best(N,0);auto mid=[&](int i,int j,int k){return V{lo[0]+(i+.5f)*cell,lo[1]+(j+.5f)*cell,lo[2]+(k+.5f)*cell};};auto far_=[&](int q,V p){const V e=bits[q].at-p;return dot(e,e);};
  for(uint32_t q=0;q<nv;q++){const V p=at(q,0),m=at(q,20);const int i=int((p.x-lo[0])/cell),j=int((p.y-lo[1])/cell),k=int((p.z-lo[2])/cell);if(i<0||j<0||k<0||i>=n[0]||j>=n[1]||k>=n[2])continue;int& b=best[(k*n[1]+j)*n[0]+i];if(!b){b=int(bits.size());bits.push_back({});}auto& t=bits[b];t.at=t.at+p;t.out=t.out+m*(1/std::max(1e-6f,len(m)));t.n++;}
  for(int& b:best)if(b){auto& t=bits[b];const float l=len(t.out);t.at=t.at*(1.f/t.n);t.out=t.out*(1/std::max(1e-6f,l));if(l<.35f*t.n)b=0;}
  for(int turn=0;turn<2;turn++)for(int s=1;s>=-1;s-=2)for(int c=0;c<N;c++){const int o=s>0?c:N-1-c,i=o%n[0],j=o/n[0]%n[1],k=o/n[0]/n[1];const V p=mid(i,j,k);int& b=best[o];float bd=b?far_(b,p):1e9f;for(int z=-1;z<=1;z++)for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){if((z*9+y*3+x)*s>=0||i+x<0||j+y<0||k+z<0||i+x>=n[0]||j+y>=n[1]||k+z>=n[2])continue;const int q=best[((k+z)*n[1]+j+y)*n[0]+i+x];if(q){const float e=far_(q,p);if(e<bd){bd=e;b=q;}}}}
  d.assign(size_t(N)+1,Cell{{0,0,0},127});      /* the last one stands for everything outside */ for(int o=0;o<N;o++){const V p=mid(o%n[0],o/n[0]%n[1],o/n[0]/n[1]);const int q=best[o];if(!q)continue;const V m=bits[q].out,e=p-bits[q].at;const float l=len(e),s=dot(e,m);float r;V w;if(s<-.3f*l){r=-l;w=e*(-1/l);}else if(l>.004f&&s>=.3f*l||l>.02f){r=l;w=e*(1/l);}else{r=s;w=m;}      // under the open neck the normals lie: that is outside
   auto b=[](float x){return int8_t(floorf(x+.5f));};d[size_t(o)]={{b(w.x*127),b(w.y*127),b(w.z*127)},b(std::min(127.f,std::max(-127.f,r*2500)))};}}
 float at(V p,V& out)const{const int i=int((p.x-lo[0])/cell),j=int((p.y-lo[1])/cell),k=int((p.z-lo[2])/cell);if(!(p.x>=lo[0]&&p.y>=lo[1]&&p.z>=lo[2])||i<0||j<0||k<0||i>=n[0]||j>=n[1]||k>=n[2])return .3f;const Cell& t=d[size_t((k*n[1]+j)*n[0]+i)];if(t.d==127)return .3f;const float s=1/127.f;out={t.n[0]*s,t.n[1]*s,t.n[2]*s};
  return t.d*.0004f+out.x*(p.x-lo[0]-(i+.5f)*cell)+out.y*(p.y-lo[1]-(j+.5f)*cell)+out.z*(p.z-lo[2]-(k+.5f)*cell);}
};
// What somebody wears around the neck and on the shoulders, for hair that reaches that far: the mesh of the upper body as it was modelled (60 bytes a corner), without what lies more than 17 cm below its top. bone: the one that carries it
static std::shared_ptr<Skull> coat(const uint8_t* v,uint32_t nv,const uint16_t* ix,size_t ni,int* bone=nullptr){
 auto at=[&](uint32_t i,int b){V a;memcpy(&a,v+size_t(i)*60+b,12);return a;};float top=-9;for(uint32_t i=0;i<nv;i++)top=std::max(top,at(i,0).z);const float from=top-.17f;std::vector<std::pair<V,V>> skin;
 for(size_t t=0;t+2<ni;t+=3){if(ix[t]>=nv||ix[t+1]>=nv||ix[t+2]>=nv)return nullptr;V p[3],m[3];float z=-9,e=0;for(int k=0;k<3;k++){p[k]=at(ix[t+k],0);m[k]=at(ix[t+k],20);z=std::max(z,p[k].z);}if(z<from)continue;for(int k=0;k<3;k++)e=std::max(e,len(p[k]-p[(k+1)%3]));const int c=std::min(12,std::max(1,int(e/.008f)));for(int a=0;a<=c;a++)for(int b=0;b<=c-a;b++){const float x=float(a)/c,y=float(b)/c,w=1-x-y;const V q=p[0]*w+p[1]*x+p[2]*y;if(q.z>=from&&fabsf(q.x)<.24f)skin.push_back({q,m[0]*w+m[1]*x+m[2]*y});}}      // the corners alone lie too far apart
 if(skin.size()<200)return nullptr;if(bone){int n[256]={};for(uint32_t i=0;i<nv;i++)if(at(i,0).z>top-.06f){int k=0;for(int a=1;a<4;a++)if(v[size_t(i)*60+12+a]>v[size_t(i)*60+12+k])k=a;n[v[size_t(i)*60+16+k]]++;}*bone=int(std::max_element(n,n+256)-n);}
 auto o=std::make_shared<Skull>();o->make(skin,.015f,.03f,.01f,.045f);return o;}
struct Capsule{V a,b;float ra=0,rb=0;};      // CollisionCapsule. In the space of the chest as the body was modelled
static float outside(const Capsule& c,V p){const V s=c.b-c.a;const float t=std::min(1.f,std::max(0.f,dot(p-c.a,s)/std::max(1e-9f,dot(s,s))));return len(p-(c.a+s*t))-(c.ra+(c.rb-c.ra)*t);}
// ---- four numbers at a time
struct F{__m128 v;F(){}F(__m128 a):v(a){}F(float a):v(_mm_set1_ps(a)){}};
static __forceinline F operator+(const F& a,const F& b){return _mm_add_ps(a.v,b.v);}static __forceinline F operator-(const F& a,const F& b){return _mm_sub_ps(a.v,b.v);}static __forceinline F operator*(const F& a,const F& b){return _mm_mul_ps(a.v,b.v);}static __forceinline F operator/(const F& a,const F& b){return _mm_div_ps(a.v,b.v);}
static __forceinline F mn(const F& a,const F& b){return _mm_min_ps(a.v,b.v);}static __forceinline F mx(const F& a,const F& b){return _mm_max_ps(a.v,b.v);}static __forceinline F root(const F& a){return _mm_sqrt_ps(a.v);}
struct F3{F x,y,z;};
static __forceinline F3 operator+(const F3& a,const F3& b){return{a.x+b.x,a.y+b.y,a.z+b.z};}static __forceinline F3 operator-(const F3& a,const F3& b){return{a.x-b.x,a.y-b.y,a.z-b.z};}static __forceinline F3 operator*(const F3& a,const F& k){return{a.x*k,a.y*k,a.z*k};}
static __forceinline F dot(const F3& a,const F3& b){return a.x*b.x+a.y*b.y+a.z*b.z;}static __forceinline F3 cross(const F3& a,const F3& b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static __forceinline F3 all(const V& a){return{F(a.x),F(a.y),F(a.z)};}static __forceinline F3 get(const float* p){return{_mm_loadu_ps(p),_mm_loadu_ps(p+4),_mm_loadu_ps(p+8)};}static __forceinline void put(float* p,const F3& a){_mm_storeu_ps(p,a.x.v);_mm_storeu_ps(p+4,a.y.v);_mm_storeu_ps(p+8,a.z.v);}
struct M4x{F m[3][3];M4x(const float (*a)[3]){for(int i=0;i<3;i++)for(int j=0;j<3;j++)m[i][j]=F(a[i][j]);}__forceinline F3 turn(const F3& p)const{return{m[0][0]*p.x+m[0][1]*p.y+m[0][2]*p.z,m[1][0]*p.x+m[1][1]*p.y+m[1][2]*p.z,m[2][0]*p.x+m[2][1]*p.y+m[2][2]*p.z};}
 __forceinline F3 back(const F3& p)const{return{m[0][0]*p.x+m[1][0]*p.y+m[2][0]*p.z,m[0][1]*p.x+m[1][1]*p.y+m[2][1]*p.z,m[0][2]*p.x+m[1][2]*p.y+m[2][2]*p.z};}};
// Skull::at for four places at once
static __forceinline F at4(const Skull& s,const F3& p,F3& out){
 const F ic(1/s.cell),X=(p.x-F(s.lo[0]))*ic,Y=(p.y-F(s.lo[1]))*ic,Z=(p.z-F(s.lo[2]))*ic,nx(float(s.n[0])),ny(float(s.n[1])),nz(float(s.n[2]));const __m128 o=_mm_setzero_ps(),in=_mm_and_ps(_mm_and_ps(_mm_and_ps(_mm_cmpge_ps(X.v,o),_mm_cmplt_ps(X.v,nx.v)),_mm_and_ps(_mm_cmpge_ps(Y.v,o),_mm_cmplt_ps(Y.v,ny.v))),_mm_and_ps(_mm_cmpge_ps(Z.v,o),_mm_cmplt_ps(Z.v,nz.v)));
 const F i=_mm_cvtepi32_ps(_mm_cvttps_epi32(X.v)),j=_mm_cvtepi32_ps(_mm_cvttps_epi32(Y.v)),k=_mm_cvtepi32_ps(_mm_cvttps_epi32(Z.v)),w=i+nx*(j+ny*k);alignas(16) int q[4];_mm_store_si128((__m128i*)q,_mm_cvttps_epi32(_mm_or_ps(_mm_and_ps(in,w.v),_mm_andnot_ps(in,_mm_set1_ps(float(s.d.size()-1))))));
 alignas(16) int c[4];for(int l=0;l<4;l++)memcpy(&c[l],&s.d[size_t(q[l])],4);const __m128i v=_mm_load_si128((const __m128i*)c);const F one(1/127.f),half(.5f),cell(s.cell);out={F(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(v,24),24)))*one,F(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(v,16),24)))*one,F(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(v,8),24)))*one};
 const __m128i d=_mm_srai_epi32(v,24);const __m128 none=_mm_castsi128_ps(_mm_cmpeq_epi32(d,_mm_set1_epi32(127)));const F r=F(_mm_cvtepi32_ps(d))*F(.0004f)+(out.x*(X-i-half)+out.y*(Y-j-half)+out.z*(Z-k-half))*cell;return _mm_or_ps(_mm_and_ps(none,_mm_set1_ps(.3f)),_mm_andnot_ps(none,r.v));}
// ---- the guides of one head: made once from its hairs
struct Strand{V root,mid,tip;float len=0;bool moves=true,leads=true;};      // leads: may be a guide
struct Tie{uint8_t g[3]={},mix=0,len=0;};      // a drawn hair: its guides, how they are mixed (place in a triangle of Mix+1 rows), its length: 255 = as long as they are
static void mixed(int mix,float* w){const int i=int((sqrtf(8.f*mix+1)-1)*.5f+1e-4f),c=mix-i*(i+1)/2;w[0]=1-float(i)/Mix;w[1]=float(i-c)/Mix;w[2]=float(c)/Mix;}
struct Guides{
 int n=0,packs=0,below=0;uint64_t mark=0;      /* below: the bone that carries the lowest part of the neck; mark: the same guides, the same number */ float most=0;V heart;std::vector<float> rest,seg,pull,free_,lee,tune;std::vector<Capsule> caps;Skull skull;float feature[Most][12]={},length[Most]={};
 // rest: places [pack][node][xyz][4]; seg [pack][4]; pull [pack][node][4]; free_: how near the skin and each capsule a point may come, it never asks for more room than the hairstyle has: [pack][node][1+capsules][4]; lee: outward direction of the guide; tune: 0..1, which of the winds
 static void feat(const Strand& s,float* f){const float a[12]={s.root.x,s.root.y,s.root.z,0,s.mid.x*.8f,s.mid.y*.8f,s.mid.z*.8f,0,s.tip.x*.7f,s.tip.y*.7f,s.tip.z*.7f,0};memcpy(f,a,48);}
 static __forceinline float apart(const float* a,const float* b){__m128 s=_mm_setzero_ps();for(int k=0;k<12;k+=4){const __m128 d=_mm_sub_ps(_mm_loadu_ps(a+k),_mm_loadu_ps(b+k));s=_mm_add_ps(s,_mm_mul_ps(d,d));}s=_mm_add_ps(s,_mm_movehl_ps(s,s));return _mm_cvtss_f32(_mm_add_ss(s,_mm_shuffle_ps(s,s,1)));}
 // path(i,o): the points of hair i from root to tip, close together. v, nv: the head's corners (Skull)
 template<class Path> bool make(const std::vector<Strand>& all_,Path path,const uint8_t* v,uint32_t nv,int want=Most){
  n=0;std::vector<int> c;std::vector<float> L;for(size_t i=0;i<all_.size();i++)if(all_[i].moves&&all_[i].leads&&all_[i].len>.012f){c.push_back(int(i));L.push_back(all_[i].len);}if(c.size()<64||nv<8)return false;std::nth_element(L.begin(),L.begin()+L.size()*98/100,L.end());most=L[L.size()*98/100];if(most<.02f)return false;
  want=std::min(want,most<.07f?48:most<.14f?72:96);if(c.size()>6000){std::vector<int> q;const double k=c.size()/6000.;for(int i=0;i<6000;i++)q.push_back(c[size_t(i*k)]);c.swap(q);}const size_t C=c.size();std::vector<float> f(C*12);for(size_t i=0;i<C;i++)feat(all_[c[i]],&f[i*12]);
  // spread evenly over all hairs, then each to the middle of those that are nearest to it: a guide is an ordinary hair, no stray one
  std::vector<int> pick;std::vector<float> bd(C,1e9f);std::vector<int> own(C,0);size_t next=0;for(int g=0;g<want;g++){pick.push_back(int(next));float top=-1;size_t at=0;for(size_t i=0;i<C;i++){const float e=apart(&f[i*12],&f[size_t(pick[g])*12]);if(e<bd[i]){bd[i]=e;own[i]=g;}if(bd[i]>top){top=bd[i];at=i;}}next=at;}
  for(int turn=0;turn<3;turn++){std::vector<float> m(size_t(want)*13,0);for(size_t i=0;i<C;i++){float* q=&m[size_t(own[i])*13];for(int k=0;k<12;k++)q[k]+=f[i*12+k];q[12]++;}std::vector<float> d(want,1e9f);for(int g=0;g<want;g++)for(int k=0;k<12;k++)m[size_t(g)*13+k]/=std::max(1.f,m[size_t(g)*13+12]);
   for(size_t i=0;i<C;i++){const int g=own[i];const float e=apart(&f[i*12],&m[size_t(g)*13]);if(e<d[g]){d[g]=e;pick[g]=int(i);}}std::fill(bd.begin(),bd.end(),1e9f);for(int g=0;g<want;g++)for(size_t i=0;i<C;i++){const float e=apart(&f[i*12],&f[size_t(pick[g])*12]);if(e<bd[i]){bd[i]=e;own[i]=g;}}}
  std::vector<std::pair<V,V>> skin(nv);for(uint32_t i=0;i<nv;i++){memcpy(&skin[i].first,v+size_t(i)*60,12);memcpy(&skin[i].second,v+size_t(i)*60+20,12);}skull.make(skin);
  {float lo=9;auto at=[&](uint32_t i){V a;memcpy(&a,v+size_t(i)*60,12);return a;};for(uint32_t i=0;i<nv;i++)lo=std::min(lo,at(i).z);V m;int k=0;for(uint32_t i=0;i<nv;i++){const V p=at(i);if(p.z<lo+.02f){m=m+p;k++;}}m=m*(1.f/std::max(1,k));float r=0;for(uint32_t i=0;i<nv;i++){const V p=at(i);if(p.z<lo+.02f)r+=hypotf(p.x-m.x,p.y-m.y)/k;}r=std::min(.075f,std::max(.035f,r));
   caps={{{m.x,m.y,lo-.03f},{m.x,m.y+.01f,lo+.05f},r,r*.95f},{{m.x-.155f,m.y-.005f,lo-.055f},{m.x,m.y-.01f,lo-.03f},.05f,.055f},{{m.x+.155f,m.y-.005f,lo-.055f},{m.x,m.y-.01f,lo-.03f},.05f,.055f}};}      // neck and shoulders by the lower edge of the head; the game puts its own there
  packs=(want+3)/4;n=want;const size_t P=packs,W=1+caps.size();rest.assign(P*Nodes*12,0);seg.assign(P*4,.01f);pull.assign(P*Nodes*4,1);free_.assign(P*Nodes*W*4,0);lee.assign(P*12,0);tune.assign(P*4,0);{V m;for(int g=0;g<n;g++)m=m+all_[c[pick[g]]].root;heart=m*(1.f/n);}std::vector<V> pts;
  for(int g=0;g<packs*4;g++){const int e=std::min(g,n-1);const Strand& s=all_[c[pick[e]]];if(g<n)feat(s,feature[g]);pts.clear();path(c[pick[e]],pts);if(pts.size()<2)return n=0,false;std::vector<float> run(1,0.f);for(size_t i=1;i<pts.size();i++)run.push_back(run.back()+Tress::len(pts[i]-pts[i-1]));const float all=std::max(.004f,run.back());const int p=g/4,l=g%4;
   V q[Nodes];size_t j=1;for(int i=0;i<Nodes;i++){const float x=all*i/(Nodes-1);while(j+1<run.size()&&run[j]<x)j++;const float t=(x-run[j-1])/std::max(1e-7f,run[j]-run[j-1]);q[i]=pts[j-1]+(pts[j]-pts[j-1])*std::min(1.f,std::max(0.f,t));}
   float sum=0;for(int i=1;i<Nodes;i++)sum+=Tress::len(q[i]-q[i-1]);seg[size_t(p)*4+l]=sum/(Nodes-1);if(g<n)length[g]=all;const V out=q[Nodes/2]-heart;const float ol=1/std::max(1e-5f,Tress::len(out));lee[size_t(p)*12+l]=out.x*ol;lee[size_t(p)*12+4+l]=out.y*ol;lee[size_t(p)*12+8+l]=out.z*ol;tune[size_t(p)*4+l]=.5f+.5f*sinf(31*q[0].x+23*q[0].y+17*q[0].z);
   // The pieces of a guide must be as long as they are at rest in the physics too, or the hairstyle itself would be under tension: each point is set at seg from the one before
   for(int i=1;i<Nodes;i++){const V d=q[i]-q[i-1];const float k=seg[size_t(p)*4+l]/std::max(1e-6f,Tress::len(d));V at=q[i-1]+d*k;const V move=at-q[i];q[i]=at;for(int m=i+1;m<Nodes;m++)q[m]=q[m]+move;}
   for(int i=0;i<Nodes;i++){float* r=&rest[(size_t(p)*Nodes+i)*12];r[l]=q[i].x;r[4+l]=q[i].y;r[8+l]=q[i].z;const float x=std::max(.004f,seg[size_t(p)*4+l]*i);pull[(size_t(p)*Nodes+i)*4+l]=std::min(.9f,.35f*powf(.03f/x,1.5f)*(1+3*std::min(1.f,std::max(0.f,(.08f-all)/.04f))));V w;float* m=&free_[(size_t(p)*Nodes+i)*W*4];const float off=skull.at(q[i],w);m[l]=off>.0025f?std::min(.018f,off*.85f):std::min(.0015f,off-.0002f);      /* the hairs below hold it up */ {const float lie=std::min(1.f,std::max(0.f,1-(off-.012f)/.045f))*std::min(1.f,std::max(.02f,(w.z-.25f)*2));float& f=pull[(size_t(p)*Nodes+i)*4+l];f=std::max(f,.5f*lie);}      /* and hair that lies on top of the head stays there: a stop made the crown stand up. At the sides it hangs free */ for(size_t k=0;k<caps.size();k++)m[(k+1)*4+l]=std::min(0.f,outside(caps[k],q[i])-.0002f);}}
  mark=14695981039346656037ull;for(float x:rest){uint32_t b;memcpy(&b,&x,4);mark=(mark^b)*1099511628211ull;}
  {float lo=9;auto z=[&](uint32_t i){float a;memcpy(&a,v+size_t(i)*60+8,4);return a;};for(uint32_t i=0;i<nv;i++)lo=std::min(lo,z(i));int many[256]={};for(uint32_t i=0;i<nv;i++)if(z(i)<lo+.02f){int k=0;for(int a=1;a<4;a++)if(v[size_t(i)*60+12+a]>v[size_t(i)*60+12+k])k=a;many[v[size_t(i)*60+16+k]]++;}below=int(std::max_element(many,many+256)-many);}
  return true;}
 // Four nearest guides; the fourth only says where the weight of the others ends, so nothing jumps where the nearest three change
 Tie tie(const Strand& s)const{Tie o;if(!n||!s.moves||s.len<.004f)return o;float f[12],d[4]={9,9,9,9};int w[4]={};feat(s,f);for(int g=0;g<n;g++){const float e=apart(f,feature[g]);if(e>=d[3])continue;int k=3;while(k>0&&d[k-1]>e){d[k]=d[k-1];w[k]=w[k-1];k--;}d[k]=e;w[k]=g;}const float R=sqrtf(d[3])*1.02f+1e-6f;float a[3],sum=0;for(int k=0;k<3;k++){const float r=sqrtf(d[k])+1e-6f;a[k]=std::max(0.f,(R-r)/(R*r));a[k]*=a[k];sum+=a[k];}
  int c=int(a[2]/sum*Mix+.5f),b=std::min(Mix-c,int(a[1]/sum*Mix+.5f));const int i=b+c;o.mix=uint8_t(i*(i+1)/2+c);for(int k=0;k<3;k++)o.g[k]=uint8_t(w[k]);float w3[3];mixed(o.mix,w3);const float own=w3[0]*length[w[0]]+w3[1]*length[w[1]]+w3[2]*length[w[2]];o.len=uint8_t(std::max(1.f,std::min(255.f,s.len/own*255+.5f)));return o;}
};
// Where a point of a drawn hair goes. p: the point at rest, s: how far along its hair (0 root .. 1 tip), root: where the hair begins, all in the space of the head. table: State::now. The vertex shader does the same (HairPass.h).
// The hair is not pushed aside like its guide, it is turned about its own root by as much as the guide has been turned about its own: pushed only, a hair that runs across its guide got up to twice as long (seen)
// n: the way out of the skin at the root. The skin under a hair is not tilted like the skin under its guides: turned as they are, short hair went 7 mm into the head in the storm. So near the root (all of it up to 4 cm, nothing from
// 9 cm on) a hair keeps at least the height above its own skin that it has in the hairstyle
static V bend(const float* table,const Tie& t,V root,float s,V p,V n){if(!t.len)return p;float w[3];mixed(t.mix,w);p=p-root;V o;const float x=std::min(1.f,s*t.len/255.f)*(Nodes-1);const int j=std::min(Nodes-2,int(x));const float u=x-j;
 for(int g=0;g<3;g++){const float *a=table+(size_t(t.g[g])*Nodes+j)*4;float q[4];for(int k=0;k<4;k++)q[k]=a[k]+(a[4+k]-a[k])*u;const V v{q[0],q[1],q[2]};o=o+(p+cross(v,cross(v,p)+p*sqrtf(std::max(0.f,1-dot(v,v))))*2)*(q[3]*w[g]);}const float down=std::max(0.f,dot(p-o,n))*std::min(1.f,std::max(0.f,(.09f-len(p))*20));p=o+n*down;return root+p*(len(o)/std::max(1e-6f,len(p)));}      // turned back out, not pushed: as far from the root as before
// ---- how the hair behaves. damping, stiffness_local, vsp: as in TressFX; pull: times the pull to the hairstyle; air: how strongly the air takes the hair along
struct Style{float damping=.05f,local=.45f,pull=1,vsp=.55f,vspAccel=.035f,air=.30f,gust=.035f;int localIterations=2,lengthIterations=3;float longest=1.01f,fastest=8;};      // fastest: a head that is quicker (car, train) takes its air along
struct Weather{V wind;float gusts=.35f;};
struct State{
 std::vector<float> p,q,now,last,next,room;std::vector<uint8_t> low;std::shared_ptr<const Skull> coat;Pose head,chest,seen,seenChest;double anchor[3]={},clock=0;float left=0,before=Step;bool live=false;int resets=0,broken=0,firstBroken=0,steps=0;
 void still(){live=false;}      // after a cut or a teleport the caller knows of
};
// The coat of this person from now on (nullptr: the plain shoulders by the head). No point of a guide is asked for more room than the hairstyle has there
static void wears(const Guides& g,State& s,std::shared_ptr<const Skull> c){if(c==s.coat)return;s.coat=c;s.room.clear();if(!c||!g.n)return;s.room.resize(size_t(g.packs)*Nodes*4);for(size_t i=0;i<s.room.size();i++){const float* r=&g.rest[i/4*12+i%4];V w;const float off=c->at({r[0],r[4],r[8]},w);if(!(i&3)){s.low.resize(s.room.size()/4);uint8_t& l=s.low[i/4];const size_t b=i/4/Nodes,m=i/4%Nodes;l=0;for(int e=0;e<4;e++)l|=g.rest[b*Nodes*12+8+e]-(c->lo[2]+c->n[2]*c->cell)<g.seg[b*4+e]*m+.02f;}      /* can it hang down that far at all */ s.room[i]=off>.003f?std::min(.015f,off*.7f):off-.0009f;}}
static V local(const Pose& a,const double* o){return{float(a.t[0]-o[0]),float(a.t[1]-o[1]),float(a.t[2]-o[2])};}
// Everything back into the hairstyle at once
static void settle(const Guides& g,State& s,const Pose& head,const Pose& chest){memcpy(s.anchor,head.t,24);s.p.resize(g.rest.size());s.q.resize(g.rest.size());const M4x R(head.m);for(size_t i=0;i<g.rest.size();i+=12)put(&s.p[i],R.turn(get(&g.rest[i])));s.q=s.p;s.head=s.seen=head;s.chest=s.seenChest=chest;s.now.assign(size_t(g.packs)*4*Nodes*4,0);for(size_t i=3;i<s.now.size();i+=4)s.now[i]=1;s.last.assign(g.rest.size(),0);s.next=s.last;s.left=0;s.before=Step;s.live=true;s.resets++;}
static void (*see)(int,const F3*,const F3*,const F3*)=nullptr;      // tests: a guide that has gone wrong
static void step(const Guides& g,State& s,const Pose& to,const Pose& chest,const Weather& air,const Style& k,float h){
 V Ta=local(s.head,s.anchor);const V T=local(to,s.anchor);V shift=T-Ta;{const float v=len(shift)/h;shift=v>k.fastest?shift*(1-k.fastest/v):V{};}Ta=Ta+shift;      // g_ResetPositions is settle(); a fast ride is taken out here
 float dm[3][3];for(int i=0;i<3;i++)for(int j=0;j<3;j++){dm[i][j]=0;for(int c=0;c<3;c++)dm[i][j]+=to.m[i][c]*s.head.m[j][c];}const M4x R(to.m),D(dm);const V Td=T-V{dm[0][0]*Ta.x+dm[0][1]*Ta.y+dm[0][2]*Ta.z,dm[1][0]*Ta.x+dm[1][1]*Ta.y+dm[1][2]*Ta.z,dm[2][0]*Ta.x+dm[2][1]*Ta.y+dm[2][2]*Ta.z};
 // gravity: the hairstyle was made hanging, so only the difference to how it lies in the tilted head pulls
 const V fall=(V{0,0,-9.81f}-to.turn({0,0,-9.81f}))*(h*h);const float ratio=h/s.before,decay=expf(-k.damping*h*60),stiff=(h*60)*(h*60);
 s.clock+=h;const float t=float(fmod(s.clock,3600.));const V going=(T-Ta)*(1/h);const float fast=std::min(1.f,std::max(0.f,(len(going)-k.fastest)*.25f));const V blow=air.wind*(1-fast),ride=going*fast;const float speed=len(blow);      // quicker than a man can run: it sits in something, and the air in there comes along
 V W[4];{const V side=speed>1e-4f?cross(blow*(1/speed),V{0,0,1}):V{};const float r=air.gusts;const float a[4]={1+r*(.6f*sinf(t*2.1f)+.4f*sinf(t*5.3f+1)),1+r*(.6f*sinf(t*2.7f+2)+.4f*sinf(t*7.1f)),1+r*(.6f*sinf(t*3.3f+4)+.4f*sinf(t*6.1f+3)),1+r*(.6f*sinf(t*1.7f+5)+.4f*sinf(t*8.3f+2))},b[4]={.22f*sinf(t*1.9f),-.22f*sinf(t*2.3f+1),.18f*sinf(t*4.1f+2),-.18f*sinf(t*3.7f)};for(int i=0;i<4;i++)W[i]=ride+blow*a[i]+side*(speed*r*2*b[i])+V{0,0,speed*r*.25f*sinf(t*(4.3f+i)+i*2.f)};}
 const V past=blow+ride-going;const float relative=std::min(40.f,len(past));      // the air as the head feels it
 const bool worn=s.coat&&s.room.size()==size_t(g.packs)*Nodes*4;const size_t Wd=1+g.caps.size(),C=worn?std::min<size_t>(1,g.caps.size()):g.caps.size();const M4x Rc(chest.m);const F3 tc=all(local(chest,s.anchor));struct Cap{F3 a,s;F inv,ra,dr;};Cap cap[8];const V Tc=local(chest,s.anchor);for(size_t i=0;i<C&&i<8;i++){const V a=chest.turn(g.caps[i].a)+Tc,b=chest.turn(g.caps[i].b)+Tc,e=b-a;cap[i]={all(a),all(e),F(1/std::max(1e-9f,dot(e,e))),F(g.caps[i].ra),F(g.caps[i].rb-g.caps[i].ra)};}
 const F3 t0=all(T),td=all(Td),sh=all(shift),fg=all(fall);const F one(1.f),half(.5f),tiny(1e-7f),kl(.5f*std::min(k.local,.95f)),dc(decay),rt(ratio),longest(k.longest),top(12*h),gale(k.air+k.gust*relative),ih(1/h),hh(h);const V wn=relative>1e-4f?past*(1/relative):V{};const M4x Rh(to.m);bool sick=false;
 for(int b=0;b<g.packs;b++){float *P=&s.p[size_t(b)*Nodes*12],*Q=&s.q[size_t(b)*Nodes*12];const float* rs=&g.rest[size_t(b)*Nodes*12];const F seg=_mm_loadu_ps(&g.seg[size_t(b)*4]);F3 x[Nodes],o[Nodes],in[Nodes],old[Nodes],way[Nodes];for(int i=0;i<Nodes;i++)in[i]=R.turn(get(rs+i*12))+t0;
  // IntegrationAndGlobalShapeConstraints
  x[0]=in[0];x[1]=in[1];o[0]=get(P)+sh;o[1]=get(P+12)+sh;
  // CalculateStrandLevelData: TressFX finds the turn of a hair from its first piece; ours is known, it is the head's (Rd, Td). Moves faster than the threshold are taken along entirely
  F vsp;{const F3 c=get(P+12)+sh,a=get(Q+12)+sh;const F3 e=in[1]-c-(c-a);const F l=root(dot(e,e));const __m128 m=_mm_cmpgt_ps(l.v,_mm_set1_ps(k.vspAccel));vsp=_mm_or_ps(_mm_and_ps(m,_mm_set1_ps(.92f)),_mm_andnot_ps(m,_mm_set1_ps(k.vsp)));}
  for(int i=2;i<Nodes;i++){const F3 c=get(P+i*12)+sh,a=get(Q+i*12)+sh;const F hold_=_mm_loadu_ps(&g.pull[(size_t(b)*Nodes+i)*4]),by=vsp+(one-vsp)*mn(one,hold_*F(2.f));      /* hair that is held to the head goes with it */ const F3 go=(D.turn(c)+td-c)*(one-by);old[i]=c;way[i]=go;F3 n=c+go+((c-a)*rt-go)*dc+fg;      /* damped towards the way of the head: a steady walk holds nothing back, only the air does */ const F f=mn(F(.9f),hold_*F(k.pull*stiff));
   // VelocityShockPropagation, before the pull to the hairstyle: the style is where the head is now, so the hair has to be there too (a walk left short hair 14 mm ahead otherwise)
   n=n+(D.turn(n)+td-n)*by;x[i]=n+(in[i]-n)*f;o[i]=c+(D.turn(c)+td-c)*by;}
  // LocalShapeConstraints
  const F iseg=one/seg;for(int it=0;it<k.localIterations;it++)for(int i=1;i<Nodes-1;i++){const F3 l=x[i]-x[i-1];const F3 v=l*(one/root(mx(dot(l,l),F(1e-14f)))),u=(in[i]-in[i-1])*iseg,w=in[i+1]-in[i];const F c=dot(u,v);const F3 n=cross(u,v),t=w*c+cross(n,w)+n*(dot(n,w)/mx(one+c,F(.02f)));const F3 e=(x[i]+t-x[i+1])*kl;if(i>1)x[i]=x[i]-e;x[i+1]=x[i+1]+e;}
  // LengthConstriantsWindAndCollision
  {const F a=_mm_loadu_ps(&g.tune[size_t(b)*4]),z=(one-a)*half,y=a*half;const F3 w=all(W[0])*y+all(W[1])*z+all(W[2])*y+all(W[3])*z;const F3 out=Rh.turn(get(&g.lee[size_t(b)*12]));const F cover=F(.35f)+F(.65f)*mn(one,mx(F(0.f),F(.6f)-dot(out,all(wn))*F(.8f)));      // behind the head there is less wind
   const F take=gale*hh/(one+gale*hh)*hh;for(int i=Nodes-1;i>1;i--){F3 d=x[i]-x[i-1];d=d*(one/root(mx(dot(d,d),F(1e-12f))));const F3 r=w*cover-(x[i]-old[i])*(ih*cover);x[i]=x[i]+(r-d*dot(r,d))*take;}}
  auto hold=[&](int i,bool first){F3 d=x[i+1]-x[i];const F l=mx(root(dot(d,d)),tiny);d=d*(one-seg/l);if(first)x[i+1]=x[i+1]-d;else{x[i]=x[i]+d*half;x[i+1]=x[i+1]-d*half;}};      // ApplyDistanceConstraint
  for(int it=0;it<k.lengthIterations;it++){for(int i=2;i<Nodes-1;i+=2)hold(i,false);for(int i=1;i<Nodes-1;i+=2)hold(i,i==1);}
  F hit[Nodes];for(int i=2;i<Nodes;i++){const float* m=&g.free_[(size_t(b)*Nodes+i)*Wd*4];F touched(0.f);
   for(size_t c=0;c<C&&c<8;c++){const F3 e=x[i]-cap[c].a;const F t=mn(one,mx(F(0.f),dot(e,cap[c].s)*cap[c].inv));const F3 d=e-cap[c].s*t;const F l=mx(root(dot(d,d)),tiny),need=cap[c].ra+cap[c].dr*t+F(_mm_loadu_ps(m+(c+1)*4))-l,in_=mx(F(0.f),need);x[i]=x[i]+d*(in_/l);touched=mx(touched,in_);}      // ResolveCapsuleCollisions
   {F3 n;const F f=mn(F(.03f),mx(F(0.f),F(_mm_loadu_ps(m))-at4(g.skull,R.back(x[i]-t0),n)));x[i]=x[i]+R.turn(n*f);touched=mx(touched,f);}
   if(worn&&s.low[size_t(b)*Nodes+i]){F3 n;const F f=mn(F(.02f),mx(F(0.f),F(_mm_loadu_ps(&s.room[(size_t(b)*Nodes+i)*4]))-at4(*s.coat,Rc.back(x[i]-tc),n)));x[i]=x[i]+Rc.turn(n*f);touched=mx(touched,f);}
   hit[i]=_mm_and_ps(_mm_cmpgt_ps(touched.v,_mm_setzero_ps()),_mm_set1_ps(.6f));}
  // never longer, whatever happened: from the root to the tip
  for(int i=2;i<Nodes;i++){const F3 d=x[i]-x[i-1];const F l=mx(root(dot(d,d)),tiny);x[i]=x[i-1]+d*(mn(mx(l,seg*F(.9f)),seg*longest)/l);}
  F sum(0.f);for(int i=0;i<Nodes;i++){if(i>1){F3 e=x[i]-o[i]-way[i];const F l=mx(root(dot(e,e)),tiny);o[i]=x[i]-way[i]-e*(mn(one,top/l)*(one-hit[i]));}put(P+i*12,x[i]);put(Q+i*12,o[i]);const F3 d=R.back(x[i]-t0)-get(rs+i*12);sum=sum+dot(d,d);put(&s.next[(size_t(b)*Nodes+i)*12],d);}
  if(_mm_movemask_ps(_mm_cmplt_ps(sum.v,_mm_set1_ps(50.f)))!=15){sick=true;if(see)see(b,&x[0],&o[0],&in[0]);}}
 s.head=to;s.chest=chest;s.before=h;s.steps++;if(sick){if(!s.broken++)s.firstBroken=s.steps;settle(g,s,to,chest);}
}
// Once a picture. Afterwards s.now holds [guide][node][4]: the turn of each point of each guide about its root (x y z of a quaternion, w is what is left to one), and how near the root it has come (1: as in the hairstyle). True: it has changed
static bool frame(const Guides& g,State& s,const Pose& head,const Pose& chest,float dt,const Weather& air,const Style& k){
 if(!g.n)return false;V jump=local(head,s.seen.t);const bool far_=s.live&&(len(jump)>std::max(1.5f,dt*90)||dt>.25f);if(!s.live||far_||!(dt>=0)){settle(g,s,head,chest);return true;}if(dt<1e-6f)return false;
 if(len(local(head,s.anchor))>40){const V o=local(head,s.anchor);const F3 e=all(o);for(size_t i=0;i<s.p.size();i+=12){put(&s.p[i],get(&s.p[i])-e);put(&s.q[i],get(&s.q[i])-e);}for(int i=0;i<3;i++)s.anchor[i]+=double((&o.x)[i]);}      // near the head numbers are exact
 std::vector<float>& T=s.next;auto stepTo=[&](float a,float h){s.last.swap(T);step(g,s,between(s.seen,head,a),between(s.seenChest,chest,a),air,k,h);};
 float h=Step;if(dt>2*Step+1e-4f){h=std::min(dt*.5f,1.f/30);stepTo(.5f,h);stepTo(1,h);s.left=0;}else{const float was=s.left;s.left+=dt;int n=0;while(s.left>=Step-1e-6f&&n<2){n++;stepTo(std::min(1.f,std::max(0.f,(n*Step-was)/dt)),Step);s.left-=Step;}s.left=std::max(0.f,s.left);}
 s.seen=head;s.seenChest=chest;const F a(std::min(1.f,dt>2*Step+1e-4f?1.f:s.left/Step)),one(1.f);      // between the last two steps: at 140 pictures a second the hair moves in every one of them
 for(int b=0;b<g.packs;b++){const float *L=&s.last[size_t(b)*Nodes*12],*N=&T[size_t(b)*Nodes*12],*rs=&g.rest[size_t(b)*Nodes*12];F3 r[Nodes],x[Nodes];for(int i=0;i<Nodes;i++){const F3 l=get(L+i*12);r[i]=get(rs+i*12);x[i]=r[i]+l+(get(N+i*12)-l)*a;}F3 q0{F(0.f),F(0.f),F(0.f)};F w0(1.f),far0(0.f);
  for(int i=0;i<Nodes;i++){__m128 c0=_mm_setzero_ps(),c1=c0,c2=c0,c3=one.v;if(i){const F3 u=r[i]-r[0],v=x[i]-r[0];const F lu=root(mx(dot(u,u),F(1e-12f))),lv=root(mx(dot(v,v),F(1e-12f)));const F3 a1=u*(one/lu),b1=v*(one/lv);F3 q=cross(a1,b1);const F c=mx(one+dot(a1,b1),F(.01f));const F un=one/root(dot(q,q)+c*c);q=q*un;F w=c*un;      // the shortest turn from where the point lay, seen from the root, to where it is now; then how much nearer it has come
    // Other hairs than the guide are turned by these numbers too. For a straight one, drawn out from the root, the way from the last point to this one must not get longer than it is: first the turn between the two is held back, then how far out this one lies
    F co=dot(q0,q)+w0*w,both=co*co*F(2.f)-one,si=root(mx(F(0.f),one-both*both));const F t=mn(one,F(.95f)/mx(far0*si,F(1e-6f)));const F3 e=q0+(q-q0)*t;const F we=w0+(w-w0)*t,ne=one/root(mx(dot(e,e)+we*we,F(1e-9f)));q=e*ne;w=we*ne;co=dot(q0,q)+w0*w;both=co*co*F(2.f)-one;si=far0*far0*mx(F(0.f),one-both*both);
    const F at_{float(i)},out_=mn(at_*mn(one,mx(F(.6f),lv/lu)),far0*both+root(mx(F(0.f),F(1.01f)-dot(q,q)*F(1.6f)-si)));q0=q;w0=w;far0=out_;c0=q.x.v;c1=q.y.v;c2=q.z.v;c3=(out_/at_).v;}
   _MM_TRANSPOSE4_PS(c0,c1,c2,c3);float* w=&s.now[(size_t(b)*4*Nodes+i)*4];const size_t G=Nodes*4;_mm_storeu_ps(w,c0);_mm_storeu_ps(w+G,c1);_mm_storeu_ps(w+2*G,c2);_mm_storeu_ps(w+3*G,c3);}}
 return true;
}
}
