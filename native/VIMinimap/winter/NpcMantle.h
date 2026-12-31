#pragma once
// A separate piece of hair (bob, long hair, tail) as what it is: many thin locks that lie over each other. The closed shell of the game stays below them as the dark inside: drawn in
// by two millimetres, its folds smoothed, the last centimetre before its ends taken back, so that outline, ends and crown are made of locks alone. A band or slide in the hair stays
// a thing of its own, a little proud of the hair, which goes under it. The same walk over the piece gives Remix its single hairs. No Direct3D here.
#include "NpcStrands.h"
namespace NpcHair {
struct Mantle{float locks=1500,width=.0082f,high=.0050f,out=.019f,solid=1.0f,in=.0024f,back=.011f,tone=.11f,fly=.05f,round=.45f;int segs=7,most=1900;};
struct Way{V3 p,n,f;};
// one lock from its root along the comb, over folds and gaps of the piece, past its end into the open. band: the picture has no holes, so what is not hair there is a band
static int walk(const Field& F,const Survey& S,V3 p,V3 n,float yaw,float len,float out,int segs,bool band,Way* w,float* free_=nullptr){
 const float ds=len/segs;bool open=false;float past=0;int k=0;V3 last{};for(int i=0;i<=segs;i++){if(!open){Ground::Hit h;if(!S.G.find(p,n,.013f,h,true)){if(!k)return 0;open=true;}else{const bool in=(S.G.p[h.near_]-h.p).len()<.0072f||F.near_(h.p,h.n)>=0;if(h.hair<.35f){if(band||!k)break;open=true;}else if(!in){if(!k)return 0;open=true;}else{p=h.p;n=h.n;V3 f=h.f;if(k){if(f.dot(last)<0)f=last;f=f+last*.6f;}f=(f-n*f.dot(n)).unit();last=f;const V3 b=n.cross(f);w[k++]={p,n,(f*cosf(yaw)+b*sinf(yaw)).unit()};if(free_)*free_=0;p=p+w[k-1].f*ds;continue;}}}
  // in the open: on in the same direction, a little down and in
  const V3 d=(last+V3{0,0,-.18f}-n*.10f).unit();last=d;if(past==0&&k&&w[k-1].p.y>S.mid.y+.015f&&w[k-1].p.z>S.mid.z-.075f)break;      /* beside the face: no lock over eye and cheek */const float go=std::min(ds,out-past);if(go<.0015f)break;if(k&&past==0){p=w[k-1].p;}p=p+d*go;past+=go;w[k++]={p,n,d};if(free_)*free_=past;}
 for(int t=0;t<2&&k>2;t++){V3 a=w[0].p,m=w[0].n;for(int i=1;i+1<k;i++){const V3 q=w[i].p,o=w[i].n;w[i].p=(a+q*2+w[i+1].p)*.25f;w[i].n=(m+o*2+w[i+1].n).unit();a=q;m=o;}}
 for(int i=0;i+1<k;i++){const V3 d=w[i+1].p-w[i].p;w[i].f=(d-w[i].n*d.dot(w[i].n)).unit();}if(k>1)w[k-1].f=w[k-2].f;return k;
}
struct Roots{std::vector<float> sum;std::vector<int> at,springs;double all=0;V3 mid;
 void find(const Field& F,const Survey& S){mid=S.mid;for(size_t i=0;i<F.t.size();i++){const auto& e=F.t[i];if(e.hair<.5f)continue;V3 o=e.p-mid;o.z*=.35f;if(e.nr.dot(o.unit())<-.05f)continue;      // the inner side
  const int b=F.near_(e.p-e.f*.016f,e.nr);const bool spring=b<0||F.t[b].hair<.35f||F.t[b].f.dot(e.f)<.3f;      // here hair begins: nothing comes from above to cover it
  all+=e.area*(1+.6f*ease(.30f,.75f,e.nr.z)+(spring?2.2f:0.f));if(spring&&e.nr.y>-.2f&&(e.nr.z>.05f||e.p.z>mid.z+.045f))springs.push_back(int(i));at.push_back(int(i));sum.push_back(float(all));}}
 const Field::T& one(const Field& F,Rnd& R)const{return F.t[at[std::min(at.size()-1,size_t(std::lower_bound(sum.begin(),sum.end(),R.f()*float(all))-sum.begin()))]];}
};
static float bright(float linear){return powf(std::max(0.f,linear),.4545f);}
static void mantle(const Field& F,const Groom& g,const Cards& C,const Mantle& M,const Slow& col,const uint8_t* v,const NpcShape::Layout& L,const Survey& S,bool band,uint32_t seed,Mesh& out){
 out=Mesh{};Rnd R(seed+91);Roots r0;r0.find(F,S);if(r0.at.empty())return;out.area=float(r0.all);const Cell& A=cells[C.kind];
 auto bones=[&](const V3& p,const V3& n){int b=-1;float d=1e9f;for(float r=.012f;r<.06f&&b<0;r*=2)S.G.around(p,r,[&](int i,float l){if(l<d&&S.G.n[i].dot(n)>.1f){d=l;b=i;}});return b<0?nullptr:v+size_t(S.G.id[b])*60;};
 const int want=std::min(M.most,int(M.locks*clamp(float(r0.all)/.11f,.35f,1.6f)));Way w[16];
 for(int c=0,tries=0;c<want&&tries<want*3&&out.nv<44000;tries++){const auto& e=r0.one(F,R);if(e.nr.x*(e.p.x-S.mid.x)<0&&fabsf(e.nr.x)>.12f&&e.p.y>S.mid.y+.02f&&e.p.z<S.mid.z+.045f)continue;/* the edge that looks at the face */{Ground::Hit h;if(S.G.find(e.p,e.nr,.013f,h,true)&&(h.p-e.p).dot(h.n)>.0045f&&R.f()<.85f)continue;}      // under another shell
  const bool brow=e.p.y>S.mid.y+.040f&&e.p.z>S.mid.z+.02f&&fabsf(e.p.x-S.mid.x)<.028f;/* at the parting everything lies flat */const bool fly=R.f()<M.fly&&!brow;const float len=g.length*(1-g.vary*R.f())*(fly?1.1f:1.f),yaw=R.g()*g.frizz*(fly?2.6f:1.f),q=R.f();float open=0;const int k=walk(F,S,e.p,e.nr,yaw,len,M.out*(.25f+1.1f*R.f()*R.f()),std::min(14,M.segs),band,w,&open);if(k<4)continue;c++;
  const int var=fly?6+int(R.f()*1.99f):q>.7f?1+int(R.f()*5.99f):int(R.f()*4.99f);const float u0=A.u+A.w*var,wide=M.width*(.60f+.75f*R.f())*(fly?.6f:1.f)*(1-.25f*q),roll=R.g()*.22f,bow=(R.f()-.5f)*.006f,al=(fly?.6f:M.solid)*(open>0?1.f:.97f);
  float cc[3];col.at(e.u,e.v,cc);const float shade=bright((.60f+.52f*q)*std::max(.6f,1+M.tone*R.g()));const float warm=1+.05f*R.g();cc[0]=clamp(cc[0]*shade*warm,0,1);cc[1]=clamp(cc[1]*shade,0,1);cc[2]=clamp(cc[2]*shade/warm,0,1);
  const uint32_t a0=out.nv;const uint8_t* b0=nullptr;for(int i=0;i<k;i++){const float t=float(i)/(k-1),lift=.0006f+(.0004f+M.high*q*(fly?1.7f:brow?.25f:1.f))*ease(0,.35f,t)*(1-.45f*ease(.55f,1,t));V3 n=w[i].n;const V3 b=(n.cross(w[i].f)*cosf(roll)+n*sinf(roll)).unit();if(const uint8_t* bn=bones(w[i].p,n))b0=bn;if(!b0)break;V3 o=w[i].p-S.mid;o.z*=.6f;const V3 soft=(n+o.unit()*M.round).unit();
    for(int s=0;s<2;s++){const float x=s?.5f:-.5f;float side=x*wide*(1-.35f*ease(.5f,1,t))+bow*sinf(3.1f*t);if((open<=0||i+2<k||w[i].p.y>S.mid.y+.015f)&&F.near_(w[i].p+b*side,n)<0)side*=.35f;      /* the long borders of the piece stay where they are */const V3 p=w[i].p+n*lift+b*side,N=(soft+b*(x*.75f)).unit();const size_t z=out.v.size();out.v.resize(z+60,0);uint8_t* d=&out.v[z];memcpy(d+L.p,&p,12);memcpy(d+L.w,b0+L.w,4);memcpy(d+L.i,b0+L.i,4);memcpy(d+L.n,&N,12);for(int j=0;j<3;j++)d[L.c+j]=by(cc[j]*255);d[L.c+3]=by(255*al*ease(0,brow?.28f:.10f,t+.02f)*(1-.35f*ease(.85f,1,t)));const float U=u0+A.w*(s?.98f:.02f),V=A.v+A.h*(.01f+.98f*t),up=0;memcpy(d+L.uv,&U,4);memcpy(d+L.uv+4,&V,4);memcpy(d+L.t,&w[i].f,12);memcpy(d+L.t+12,&up,4);out.nv++;}}
  const int rows=int(out.nv-a0)/2-1;for(int i=0;i<rows;i++){const uint32_t a=a0+i*2;for(uint32_t z:{a,a+1,a+2,a+2,a+1,a+3})out.ix.push_back(uint16_t(z));}out.strips++;}
 out.near_={0,uint32_t(out.ix.size())};
}
// the shell itself, behind the locks in the same buffer (range mid)
static void shell(const Field& F,const Mantle& M,const uint8_t* v,uint32_t nv,const uint16_t* ix,uint32_t ni,const NpcShape::Layout& L,const Survey& S,bool band,Mesh& out){
 if(out.nv+nv>65000)return;const uint32_t a0=out.nv,first=uint32_t(out.ix.size());out.v.insert(out.v.end(),v,v+size_t(nv)*60);out.nv+=nv;
 for(uint32_t i=0;i<nv;i++){const int k=S.to[i];if(k<0)continue;uint8_t* d=&out.v[size_t(a0+i)*60];const V3 p=S.G.p[k],n=S.G.n[k];const float hair=S.G.hair[k];V3 q=p,m=n;if(band&&hair<.35f){q=p+n*.0012f;memcpy(d+L.p,&q,12);continue;}
  Ground::Hit h;if(S.G.find(p,n,.017f,h)){m=(n*.35f+h.n).unit();const V3 f=h.f;auto ends=[&](float x){Ground::Hit e;const V3 z=p+f*x;if(!S.G.find(z,h.n,.013f,e,true))return true;return (S.G.p[e.near_]-e.p).len()>.0072f&&F.near_(e.p,e.n)<0;};float back=0;if(ends(M.back)){back=M.back*.5f;if(ends(M.back*.45f))back=M.back;}q=p-f*back;}
  q=q-n*(M.in*ease(.35f,.8f,hair));memcpy(d+L.p,&q,12);V3 o=q-S.mid;o.z*=.6f;m=(m+o.unit()*(M.round*.6f)).unit();if(m.dot(n)<.1f)m=n;memcpy(d+L.n,&m,12);}
 for(uint32_t i=0;i+2<ni;i+=3)if(!(S.lone[ix[i]]&&S.lone[ix[i+1]]&&S.lone[ix[i+2]]))for(int k=0;k<3;k++)out.ix.push_back(uint16_t(a0+ix[i+k]));out.mid={first,uint32_t(out.ix.size())-first};
}
// for Remix: every lock as a handful of closed single hairs
static void hairs(const Field& F,const Groom& g,const Mantle& M,const Slow& col,const uint8_t* v,const NpcShape::Layout& L,const Survey& S,bool band,int want,float width,uint32_t seed,Mesh& out,uint32_t keep=0){      // keep: corners to leave free for the shell

 out=Mesh{};Rnd R(seed+17);Roots r0;r0.find(F,S);if(r0.at.empty())return;float mean[3]={};int nm=0;constexpr int each=5,K=5;const uint32_t full=64900-std::min(keep,40000u);Way w[16];auto bones=[&](const V3& p,const V3& n){int b=-1;float d=1e9f;for(float r=.012f;r<.06f&&b<0;r*=2)S.G.around(p,r,[&](int i,float l){if(l<d&&S.G.n[i].dot(n)>.1f){d=l;b=i;}});return b<0?nullptr:v+size_t(S.G.id[b])*60;};
 for(int tries=0;out.strips<want&&tries<want&&out.nv+each*K*2<full;tries++){const auto& e=r0.springs.size()>50&&R.f()<.34f?F.t[r0.springs[size_t(R.f()*r0.springs.size())]]:r0.one(F,R);if(e.nr.x*(e.p.x-S.mid.x)<0&&fabsf(e.nr.x)>.12f&&e.p.y>S.mid.y+.02f&&e.p.z<S.mid.z+.045f)continue;{Ground::Hit h;if(S.G.find(e.p,e.nr,.013f,h,true)&&(h.p-e.p).dot(h.n)>.0045f&&R.f()<.6f)continue;}const float len=g.length*(1.15f-g.vary*R.f()),q=R.f(),light=1+M.tone*R.g(),spread=M.width*(.35f+.35f*R.f());const int k=walk(F,S,e.p,e.nr,R.g()*g.frizz,len,M.out*(.4f+.9f*R.f()*R.f()),8,band,w);if(k<4)continue;
  float cc[3];col.at(e.u,e.v,cc);for(int j=0;j<3;j++)mean[j]+=cc[j];nm++;for(int s=0;s<each;s++){const float x0=R.g()*spread,x1=x0*(.25f+.5f*R.f())+R.g()*.0012f,from=.22f*R.f()*R.f(),to=1-.22f*R.f()*R.f(),h=.0006f+M.high*clamp(q+R.g()*.18f,0,1.3f),lum=clamp((light*(1+g.contrast*R.g())*(.70f+.35f*q)-.55f)/.9f,.01f,.99f),turn=R.g()*.5f;const uint32_t a0=out.nv;const uint8_t* b0=nullptr;
    for(int i=0;i<K;i++){const float t=from+(to-from)*i/(K-1),z=t*(k-1);const int j=std::min(k-2,int(z));const float f=z-j;const V3 n=(w[j].n*(1-f)+w[j+1].n*f).unit(),T=(w[j].f*(1-f)+w[j+1].f*f).unit(),b=n.cross(T);const V3 p0=w[j].p*(1-f)+w[j+1].p*f;float side=x0+(x1-x0)*t;if(p0.y>S.mid.y+.01f&&p0.z<S.mid.z+.045f&&F.near_(p0+b*(side+(side<0?-.003f:.003f)),n)<0)side=0;/* not over the border into the face */const V3 p=p0+n*(h*(.35f+.65f*ease(0,.35f,t))*(1-.4f*ease(.55f,1,t)))+b*side;if(const uint8_t* bn=bones(p0,n))b0=bn;if(!b0)break;const V3 c=(b*cosf(turn)+n*sinf(turn)).unit();V3 o=p-S.mid;o.z*=.6f;const V3 N=(n+o.unit()*(M.round*.6f)).unit();const float wd=width*(i==K-1?.2f:1-.4f*t)*.5f;
     for(int y=0;y<2;y++){const size_t u=out.v.size();out.v.resize(u+60,0);uint8_t* d=&out.v[u];const V3 P=p+c*(y?wd:-wd),NN=(N+c*(y?.35f:-.35f)).unit();memcpy(d+L.p,&P,12);memcpy(d+L.w,b0+L.w,4);memcpy(d+L.i,b0+L.i,4);memcpy(d+L.n,&NN,12);const float wm=warm(cc);for(int j2=0;j2<3;j2++)d[L.c+j2]=by(cc[j2]*shaded(.55f+.9f*lum,j2,wm)*255);d[L.c+3]=255;const float V=t*.84f;memcpy(d+L.uv,&lum,4);memcpy(d+L.uv+4,&V,4);memcpy(d+L.t,&T,12);out.nv++;}}
    const int rows=int(out.nv-a0)/2-1;for(int i=0;i<rows;i++){const uint32_t a=a0+i*2;for(uint32_t z:{a,a+1,a+2,a+2,a+1,a+3})out.ix.push_back(uint16_t(z));}out.strips++;}}
 for(int k=0;k<3;k++)out.mean[k]=nm?mean[k]/nm:0;out.near_={0,uint32_t(out.ix.size())};
}
}
