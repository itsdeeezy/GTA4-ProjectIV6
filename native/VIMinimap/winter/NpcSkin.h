// Skin for a head, whatever its picture layout is: colour, normal, gloss and mask made from the ped's own old face picture and the shape of the head.
// The way is the one of Niko's head (his files are not used): project the old picture, take the light out that is painted into it, then put pores, lines,
// uneven red, stubble, lids and lips where they belong. Everything is computed from the place in METRES and the normal, so pores are as large on every head and no
// seam shows. No Direct3D here; helper thread; at 2048 about 75 MB while it works, 3 to 4 s a head, one head at a time
// (texels are computed triangle by triangle, a picture of places and normals would be 150 MB more). TO DO before it ships: work in strips.
#pragma once
#include "NpcPic.h"
namespace NpcSkin {
using NpcPic::Pic;using NpcPic::sat;using NpcPic::by;using NpcPic::mix;using NpcPic::step;
struct V3{float x,y,z;};
static inline V3 operator-(V3 a,V3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}static inline float len(V3 a){return sqrtf(a.x*a.x+a.y*a.y+a.z*a.z);}
enum Part:uint8_t{Face,Lips,Lid,Inside,Ear,Scalp,Eyeball,Cornea,Teeth,Lashes};
struct Corner{float u,v,seen;uint8_t part;};      // where a corner of the new head is in the OLD picture, how well it is seen there, what it belongs to
struct Land{V3 eye[2],nose,lip,chin;bool ok=false;};
struct Out{Pic colour,normal,gloss,mask;float light=0;};      // light: how much of the brightness in the old picture was painted light (1 = all of what differs)
static inline uint32_t mixup(int x,int y,int z,uint32_t s){uint32_t h=uint32_t(x)*374761393u+uint32_t(y)*668265263u+uint32_t(z)*2147483647u+s*2246822519u;h=(h^(h>>13))*1274126177u;return h^(h>>16);}
static float noise(V3 p,float f,uint32_t s){p.x*=f;p.y*=f;p.z*=f;const int x=int(floorf(p.x)),y=int(floorf(p.y)),z=int(floorf(p.z));float a=p.x-x,b=p.y-y,c=p.z-z;a=a*a*(3-2*a);b=b*b*(3-2*b);c=c*c*(3-2*c);auto h=[&](int i,int j,int k){return (mixup(x+i,y+j,z+k,s)&0xffff)/65535.f;};
 return mix(mix(mix(h(0,0,0),h(1,0,0),a),mix(h(0,1,0),h(1,1,0),a),b),mix(mix(h(0,0,1),h(1,0,1),a),mix(h(0,1,1),h(1,1,1),a),b),c)-.5f;}
static float dots(V3 p,float f,uint32_t s,float& second,float& id){      // distance to the nearest point of a cloud of points, f points a metre along each axis
 p.x*=f;p.y*=f;p.z*=f;const int x=int(floorf(p.x)),y=int(floorf(p.y)),z=int(floorf(p.z));float a=9,b=9;for(int k=-1;k<=1;k++)for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){const uint32_t h=mixup(x+i,y+j,z+k,s);const float dx=x+i+(h&1023)/1023.f-p.x,dy=y+j+((h>>10)&1023)/1023.f-p.y,dz=z+k+((h>>20)&1023)/1023.f-p.z,d=dx*dx+dy*dy+dz*dz;if(d<a){b=a;a=d;id=(mixup(x+i,y+j,z+k,s+7)&0xffff)/65535.f;}else if(d<b)b=d;}second=sqrtf(b);return sqrtf(a);}
struct Tex{V3 p,n;float u,v,seen;uint8_t part;};
// every texel of an R x R picture that a triangle covers
template<class F>static void raster(const uint8_t* v,uint32_t st,const uint16_t* ix,uint32_t ni,const Corner* old,int R,F f){
 auto fl=[&](uint32_t i,int o){float q;memcpy(&q,v+size_t(i)*st+o,4);return q;};
 for(uint32_t t=0;t+2<ni;t+=3){const uint32_t c[3]={ix[t],ix[t+1],ix[t+2]};float x[3],y[3];Tex q[3];for(int k=0;k<3;k++){x[k]=fl(c[k],36)*R-.5f;y[k]=fl(c[k],40)*R-.5f;q[k]={{fl(c[k],0),fl(c[k],4),fl(c[k],8)},{fl(c[k],20),fl(c[k],24),fl(c[k],28)},0,0,1,0};if(old){q[k].u=old[c[k]].u;q[k].v=old[c[k]].v;q[k].seen=old[c[k]].seen;q[k].part=old[c[k]].part;}else{q[k].u=(x[k]+.5f)/R;q[k].v=(y[k]+.5f)/R;}}
  const float d=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);if(fabsf(d)<1e-6f)continue;const int x0=std::max(0,int(ceilf(std::min({x[0],x[1],x[2]})-.6f))),x1=std::min(R-1,int(std::max({x[0],x[1],x[2]})+.6f)),y0=std::max(0,int(ceilf(std::min({y[0],y[1],y[2]})-.6f))),y1=std::min(R-1,int(std::max({y[0],y[1],y[2]})+.6f));if(x1-x0>R*3/4)continue;
  const float slack=.6f*(fabsf(x[1]-x[0])+fabsf(x[2]-x[0])+fabsf(y[1]-y[0])+fabsf(y[2]-y[0])+1)/fabsf(d);const float e=-std::min(.2f,slack);
  for(int j=y0;j<=y1;j++)for(int i=x0;i<=x1;i++){const float b=((i-x[0])*(y[2]-y[0])-(x[2]-x[0])*(j-y[0]))/d,g=((x[1]-x[0])*(j-y[0])-(i-x[0])*(y[1]-y[0]))/d,a=1-b-g;if(a<e||b<e||g<e)continue;auto m=[&](float r,float s,float t){return a*r+b*s+g*t;};
   Tex o;o.p={m(q[0].p.x,q[1].p.x,q[2].p.x),m(q[0].p.y,q[1].p.y,q[2].p.y),m(q[0].p.z,q[1].p.z,q[2].p.z)};o.n={m(q[0].n.x,q[1].n.x,q[2].n.x),m(q[0].n.y,q[1].n.y,q[2].n.y),m(q[0].n.z,q[1].n.z,q[2].n.z)};const float l=len(o.n);if(l<1e-5f)continue;o.n={o.n.x/l,o.n.y/l,o.n.z/l};o.u=m(q[0].u,q[1].u,q[2].u);o.v=m(q[0].v,q[1].v,q[2].v);o.seen=m(q[0].seen,q[1].seen,q[2].seen);o.part=q[a>=b&&a>=g?0:b>=g?1:2].part;f(i,j,o);}}
}
// Landmarks of one of the game's own heads, from where eyes and lips are in its picture.
static Land landmarks(const uint8_t* v,uint32_t nv,uint32_t st,const uint16_t* ix,uint32_t ni,const NpcPic::Marks& m){
 Land l;const float w[4][2]={{m.eye[0][0],m.eye[0][1]},{m.eye[1][0],m.eye[1][1]},{.5f,m.nose},{.5f,m.lip}};float best[4]={9,9,9,9};V3 at[4]={};V3 sum[2]={};float cnt[2]={};raster(v,st,ix,ni,nullptr,256,[&](int,int,const Tex& t){if(t.n.y<.15f)return;      // only what looks forward: the opening of an eye has no surface, or one that lies behind it
  for(int k=0;k<2;k++){const float a=(t.u-w[k][0])/.040f,b=(t.v-w[k][1])/.024f,d=sqrtf(a*a+b*b);if(d>1.f&&d<1.5f){sum[k].x+=t.p.x;sum[k].y+=t.p.y;sum[k].z+=t.p.z;cnt[k]++;}}
  for(int k=0;k<4;k++){const float a=t.u-w[k][0],b=t.v-w[k][1],d=a*a+b*b;if(d<best[k]){best[k]=d;at[k]=t.p;}}});
 for(int k=0;k<2;k++)if(cnt[k]>12){at[k]={sum[k].x/cnt[k],sum[k].y/cnt[k],sum[k].z/cnt[k]};best[k]=0;}l.eye[0]=at[0];l.eye[1]=at[1];l.nose=at[2];l.lip=at[3];l.chin={0,at[3].y-.004f,at[3].z-.042f};(void)nv;l.ok=best[0]<.001f&&best[1]<.001f&&best[2]<.001f&&best[3]<.001f&&len(l.eye[0]-l.eye[1])>.035f&&len(l.eye[0]-l.eye[1])<.10f&&l.eye[0].z>l.nose.z&&l.nose.z>l.lip.z;return l;
}
// The nine slow waves over all directions: what soft light on a head can look like.
static void waves(V3 n,float* w){w[0]=1;w[1]=n.x;w[2]=n.y;w[3]=n.z;w[4]=n.x*n.z;w[5]=n.y*n.z;w[6]=n.x*n.y;w[7]=n.x*n.x-n.y*n.y;w[8]=3*n.z*n.z-1;}
static bool solve(double a[9][10]){for(int c=0;c<9;c++){int p=c;for(int r=c;r<9;r++)if(fabs(a[r][c])>fabs(a[p][c]))p=r;if(fabs(a[p][c])<1e-9)return false;for(int k=0;k<10;k++)std::swap(a[c][k],a[p][k]);for(int r=0;r<9;r++)if(r!=c){const double f=a[r][c]/a[c][c];for(int k=c;k<10;k++)a[r][k]-=f*a[c][k];}}return true;}
static bool make(const uint8_t* v,uint32_t nv,uint32_t st,const uint16_t* ix,uint32_t ni,const Corner* old,const Land& k,const Pic& src,const Pic& oldMask,bool man,int R,Out& o){
 if(!k.ok||src.w<64)return false;const int N=512;(void)nv;const size_t NN=size_t(N)*N;
 auto pick=[](const Pic& s,float u,float v,float* c){const float x=u*s.w-.5f,y=v*s.h-.5f;const int i=int(floorf(x)),j=int(floorf(y));const float a=x-i,b=y-j;const uint8_t* p=s.at(i,j),*q=s.at(i+1,j),*r=s.at(i,j+1),*t=s.at(i+1,j+1);for(int n=0;n<4;n++)c[n]=mix(mix(p[n],q[n],a),mix(r[n],t[n],a),b);};
 // 1. at 512: brightness of the old skin, and the light that is painted into it
 std::vector<float> L(NN,0),W(NN,0),S(NN,0),A(NN,0);{std::vector<uint8_t> any(NN,0);std::vector<int8_t> n3(NN*3,0);double s=0,s2=0,cnt=0;
  raster(v,st,ix,ni,old,N,[&](int x,int y,const Tex& t){const size_t i=size_t(y)*N+x;float c[4],m[4];pick(src,t.u,t.v,c);pick(oldMask,t.u,t.v,m);L[i]=logf(c[0]*.3f+c[1]*.59f+c[2]*.11f+3);const float in=t.part<=Ear?1.f:0.f;W[i]=in*m[0]/255*m[1]/255*sat(t.seen);any[i]=1;n3[i*3]=int8_t(t.n.x*127);n3[i*3+1]=int8_t(t.n.y*127);n3[i*3+2]=int8_t(t.n.z*127);});
  for(size_t i=0;i<NN;i++)if(W[i]>.5f){s+=L[i];s2+=L[i]*L[i];cnt++;}if(cnt<2000)return false;const float mean=float(s/cnt);float fit[9]={mean};
  for(int turn=0;turn<4;turn++){double a[9][10]={};for(size_t i=0;i<NN;i+=2)if(W[i]>.3f){float w[9];waves({n3[i*3]/127.f,n3[i*3+1]/127.f,n3[i*3+2]/127.f},w);float e=0;for(int q=0;q<9;q++)e+=fit[q]*w[q];e=(L[i]-e)/.12f;const double g=W[i]/(1+e*e);for(int r=0;r<9;r++){for(int c=0;c<9;c++)a[r][c]+=g*w[r]*w[c];a[r][9]+=g*w[r]*L[i];}}for(int r=0;r<9;r++)a[r][r]+=r?6.:.01;if(!solve(a))return false;for(int r=0;r<9;r++)fit[r]=float(a[r][9]/a[r][r]);}      // brows, lips and beard do not follow the light, so they count less every time
  double d2=0,l2=0,lm=0;for(size_t i=0;i<NN;i++){if(!any[i])continue;float w[9];waves({n3[i*3]/127.f,n3[i*3+1]/127.f,n3[i*3+2]/127.f},w);float e=0;for(int q=1;q<9;q++)e+=fit[q]*w[q];S[i]=std::max(-.8f,std::min(.6f,e));if(W[i]>.5f){lm+=S[i];}}lm/=cnt;for(size_t i=0;i<NN;i++)if(any[i]){S[i]-=float(lm);if(W[i]>.5f){l2+=S[i]*S[i];d2+=(L[i]-mean)*(L[i]-mean);}}o.light=float(l2/std::max(1e-6,d2));
  for(size_t i=0;i<NN;i++)A[i]=(L[i]-S[i])*W[i];}
 auto blur=[&](std::vector<float>& f,int r){std::vector<float> t(NN);for(int turn=0;turn<2;turn++)for(int way=0;way<2;way++){for(int a=0;a<N;a++){float s=0;auto g=[&](int b)->float&{b=std::max(0,std::min(N-1,b));return way?f[size_t(b)*N+a]:f[size_t(a)*N+b];};for(int i=-r;i<=r;i++)s+=g(i);for(int b=0;b<N;b++){(way?t[size_t(b)*N+a]:t[size_t(a)*N+b])=s/(2*r+1);s+=g(b+r+1)-g(b-r);}}f.swap(t);}};
 // 2. what is left of slow light and shade (under the brows, beside the nose), and the skin's own brightness near by
 std::vector<float> w1=W,b1=A,w2=W,b2=A;blur(w1,3);blur(b1,3);blur(w2,20);blur(b2,20);double tone=0,tw=0;for(size_t i=0;i<NN;i++){tone+=A[i];tw+=W[i];}tone/=tw;for(size_t i=0;i<NN;i++){b1[i]=w1[i]>.02f?b1[i]/w1[i]:float(tone);b2[i]=w2[i]>.02f?b2[i]/w2[i]:float(tone);}
 double cs[3]={},cn=0;for(int y=0;y<src.h;y+=2)for(int x=0;x<src.w;x+=2){const uint8_t* m=oldMask.at(x*oldMask.w/src.w,y*oldMask.h/src.h);if(m[0]<200||m[1]<200)continue;const uint8_t* q=src.at(x,y);for(int c=0;c<3;c++)cs[c]+=q[c];cn++;}const float mid=float((cs[0]*.3+cs[1]*.59+cs[2]*.11)/std::max(1.,cn));float own[3];for(int c=0;c<3;c++)own[c]=float(cs[c]/std::max(1.,cn))/std::max(1.f,mid);
 float hair=0;for(int i=0;i<9;i++){const uint8_t* q=src.at(int((.46f+.01f*i)*src.w),int(.06f*src.h));hair+=(q[0]*.3f+q[1]*.59f+q[2]*.11f)/9;}const float dark=mix(1.f,.5f,step(60,150,hair)),pale=step(70,150,mid);
 auto smp=[&](const std::vector<float>& f,float x,float y){const int i=int(floorf(x)),j=int(floorf(y));const float a=x-i,b=y-j;auto g=[&](int p,int q){return f[size_t(std::max(0,std::min(N-1,j+q)))*N+std::max(0,std::min(N-1,i+p))];};return mix(mix(g(0,0),g(1,0),a),mix(g(0,1),g(1,1),a),b);};
 // 3. texel by texel at full size
 Pic big;NpcPic::colour(src,big,src.w<=512?2:src.w<=1024?1:0);o.colour.size(R,R);o.gloss.size(R/2,R/2);std::vector<float> H(size_t(R)*R,0);std::vector<uint8_t> hit(size_t(R)*R,0);for(int y=0;y<R;y++)for(int x=0;x<R;x++){uint8_t* q=o.colour.at(x,y);if(old)for(int c=0;c<3;c++)q[c]=by(own[c]*mid);else memcpy(q,big.at(x*big.w/R,y*big.h/R),3);q[3]=255;}double span=0,texels=0;
 const float eyeZ=.5f*(k.eye[0].z+k.eye[1].z);
 raster(v,st,ix,ni,old,R,[&](int x,int y,const Tex& t){
  const size_t i=size_t(y)*R+x;if(hit[i]&&0)return;hit[i]=1;float c[4],m[4];pick(big,t.u,t.v,c);pick(oldMask,t.u,t.v,m);uint8_t* out=o.colour.at(x,y);const float skin=(t.part<=Ear?1.f:0.f)*m[0]/255*m[1]/255;float shine=60,polish=80,h=0;
  if(skin>.02f){const V3 p=t.p;const float fx=(x+.5f)*N/R-.5f,fy=(y+.5f)*N/R-.5f,l0=c[0]*.3f+c[1]*.59f+c[2]*.11f,lg=logf(l0+3),s=smp(S,fx,fy),n1=smp(b1,fx,fy),n2=smp(b2,fx,fy),ax=fabsf(p.x);
   auto ball=[&](V3 q,float r){const V3 d=p-q;return expf(-(d.x*d.x+d.y*d.y+d.z*d.z)/(r*r));};auto oval=[&](V3 q,float a,float b){const float d=(p.x-q.x)/a,e=(p.z-q.z)/b;return fabsf(p.y-q.y)<.035f?expf(-(d*d+e*e)):0.f;};
   // brightness without the light: the fit out, slow rest halved, painted highlights pressed down, fine lines stronger
   const float fine=lg-s-n1,slow=n1-n2;float g=float(tone)+.35f*(n2-float(tone))+.75f*slow+(fine>0?(fine<.05f?fine:.05f+.35f*(fine-.05f)):1.35f*fine);h+=.00016f*std::max(-1.f,std::min(.5f,fine*3));
   const float lip=oval(k.lip,.024f,.0085f),nose=ball(k.nose,.017f),bridge=expf(-(p.x*p.x)/(.008f*.008f))*step(k.nose.z,k.nose.z+.01f,p.z)*step(eyeZ+.012f,eyeZ,p.z),brow=oval({0,k.nose.y-.015f,eyeZ+.042f},.040f,.020f),cheek=ball({p.x>0?.036f:-.036f,k.nose.y-.030f,k.nose.z+.004f},.024f);const bool face_=p.y>k.nose.y-.12f;
   float q2,id;const float a=dots(p,560,51,q2,id),open_=(.5f+.5f*sat(cheek+nose+.7f*brow))*(1-lip);const float pore=(id>.4f?1.f:.4f)*step(.46f,.14f,a)*open_;g-=(man?.20f:.13f)*pore;h-=.00007f*pore;h+=.00003f*sat((q2-a)*1.6f)*open_;      // about 1.8 mm apart
   const float r0=noise(p,48,61),r1=noise(p,150,62),r2=noise(p,520,63);g+=.07f*r0+.06f*r1+.05f*r2;float red=.10f*r0+.10f*r1+.05f*r2+pale*(.10f*cheek+.12f*nose)+(t.part==Ear?.10f:0)-.02f,blue=0;h+=.00006f*r2+.00005f*r1;
   if(lip>.2f){const float crease=noise({p.x*3.2f,p.y*.4f,p.z*.4f},420,64);h+=.00012f*crease*lip;g+=.10f*crease*lip;red+=.02f*lip;}
   for(auto& e:k.eye){const float dx=p.x-e.x,dz=p.z-e.z;if(fabsf(dx)>.036f||fabsf(dz)>.030f||p.y<e.y-.03f)continue;const float r=sqrtf(dx*dx/(.0148f*.0148f)+dz*dz/(.0058f*.0058f)),outside=step(.82f,1.04f,r);g-=.26f*outside*expf(-(dx*dx/(.021f*.021f)+(dz-.003f)*(dz-.003f)/(.0115f*.0115f)));const float line=(r-1.05f)/(dz>0?.20f:.14f);g-=outside*(dz>0?.75f:.32f)*expf(-line*line);red+=.07f*outside*expf(-r*r*.13f);h-=.00020f*outside*expf(-(r-1.45f)*(r-1.45f)/.012f)*(dz>0?1.f:.5f);}      // socket, lashes, fold of the lid
   if(man&&face_){const float zl=k.nose.z-.006f-.40f*std::max(0.f,std::min(.06f,ax-.016f)),f=step(zl+.004f,zl-.005f,p.z)*step(k.chin.z-.026f,k.chin.z-.012f,p.z)*step(k.nose.y-.115f,k.nose.y-.095f,p.y)*(1-sat(1.6f*lip));float s2,i2;const float b=dots(p,1150,71,s2,i2),stub=i2>.25f?step(.44f,.20f,b):0;g-=f*dark*(.07f+.62f*stub);blue=.035f*f*dark;red-=.02f*f;h+=.00005f*f*stub;}
   const float to=expf(g-lg);float w[3];for(int n=0;n<3;n++)w[n]=c[n]*to;const float away=1-sat(t.seen*1.5f),e=expf(g);if(away>0)for(int n=0;n<3;n++)w[n]=mix(w[n],own[n]*e,away);      // not seen in the old picture: the face's own tone
   w[0]*=1+.30f*red-blue;w[1]*=1-.62f*red-.4f*blue;w[2]*=1-.50f*red+.3f*blue;for(int n=0;n<3;n++)out[n]=by(mix(c[n],w[n],skin));
   const float oil=1.5f*nose+1.2f*bridge+1.1f*brow+.5f*cheek+.8f*ball({0,k.chin.y,k.chin.z+.012f},.014f);shine=mix(60,(34+34*oil+70*lip)*(1-.35f*pore)*(1+.5f*r1),skin);polish=mix(80,90+50*sat(oil)+95*lip,skin);h*=skin;
  }else{for(int n=0;n<3;n++)out[n]=by(c[n]);if(t.part==Eyeball||t.part==Cornea){shine=230;polish=250;}else if(t.part==Inside||t.part==Teeth){shine=150;polish=190;}}
  H[i]=h;if(!((x|y)&1)){uint8_t* q=o.gloss.at(x/2,y/2);q[0]=q[1]=q[2]=by(shine);q[3]=by(polish);}
 });
 // 4. metres of one texel, then the normal; and colour two texels past every border, so no seam shows
 {std::vector<V3> at(NN/16,{9,9,9});raster(v,st,ix,ni,old,N/4,[&](int x,int y,const Tex& t){at[size_t(y)*(N/4)+x]=t.p;});const int Q=N/4;for(int y=0;y<Q;y++)for(int x=0;x+1<Q;x++){const V3 a=at[size_t(y)*Q+x],b=at[size_t(y)*Q+x+1];if(a.x<8&&b.x<8){const float l=len(a-b);if(l<.02f){span+=l*Q/R;texels++;}}}}
 const float per=float(1/std::max(1e-5,span/std::max(1.,texels)));o.normal.size(R,R);o.normal.clear=true;for(int y=0;y<R;y++)for(int x=0;x<R;x++){auto g=[&](int i,int j){return H[size_t((y+j+R)%R)*R+(x+i+R)%R];};float a=-(g(1,0)-g(-1,0))*.5f*per,b=-(g(0,1)-g(0,-1))*.5f*per;const float l=1/sqrtf(1+a*a+b*b);uint8_t* q=o.normal.at(x,y);q[0]=0;q[1]=by(127.5f+127.5f*b*l);q[2]=0;q[3]=by(127.5f+127.5f*a*l);}
 for(int turn=0;turn<3;turn++){std::vector<uint8_t> h2=hit;for(int y=0;y<R;y++)for(int x=0;x<R;x++)if(!hit[size_t(y)*R+x]){for(auto& d:{std::pair<int,int>{1,0},{-1,0},{0,1},{0,-1}}){const int i=x+d.first,j=y+d.second;if(i<0||j<0||i>=R||j>=R||!hit[size_t(j)*R+i])continue;memcpy(o.colour.at(x,y),o.colour.at(i,j),4);h2[size_t(y)*R+x]=1;break;}}hit.swap(h2);}
 return true;
}
// The game's own relief of the old head (x in alpha, y in green, as NpcPic::relief leaves it) laid under the new one; only when both have the same layout.
static void under(Pic& n,const Pic& r,float much){for(int y=0;y<n.h;y++)for(int x=0;x<n.w;x++){const float u=(x+.5f)/n.w*r.w-.5f,v=(y+.5f)/n.h*r.h-.5f;const int i=int(floorf(u)),j=int(floorf(v));const float a=u-i,b=v-j;uint8_t* q=n.at(x,y);for(int k:{1,3})q[k]=by(q[k]+much*(mix(mix(r.at(i,j)[k],r.at(i+1,j)[k],a),mix(r.at(i,j+1)[k],r.at(i+1,j+1)[k],a),b)-127.5f));}}
}
