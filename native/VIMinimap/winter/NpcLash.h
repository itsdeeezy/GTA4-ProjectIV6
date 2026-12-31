// The lids of a finished head and the lashes on them. A lash does not hang on the nearest corner: at an open eye the edge, the crease and the ball lie within a millimetre of each other, but they move very differently.
// It hangs on the EDGE LINE of its own lid, with weights taken between the two corners of that line beside its root, so it stays on the edge in every pose. When an eye closes, the lid of the game turns by some 17
// degrees only; lashes that point forwards and up would stay nearly level. So the upper ones turn further by how far their lid is closed: `turn` (of 255) is how much more of the way of the lid the tip goes.
// Plain C++, no Direct3D, any thread. Needs only the corners of the near mesh as they lie in the .hed (60 bytes: place 0, weights 12, bones 16, normal 20, picture 36).
#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
namespace NpcLash{
#pragma pack(push,1)
struct Own{uint32_t piece;uint8_t w[4],b[4],turn,no[3];};static_assert(sizeof(Own)==16,"");      // in the file behind the corner list (flag 2): u32 how many, then these. Upper lashes: b[0] the bone of the lid, b[1] the head, at most three bones
#pragma pack(pop)
struct P3{float x,y,z;};
struct Lids{std::vector<uint16_t> e[2][2];      // [0 his left (x<0), 1 his right][0 lower, 1 upper]: corners along the edge, from the nose to the temple
 int head=-1,lid[2]={-1,-1};float open[2]={0,0};std::vector<uint8_t> in;bool ok=false;};      // open: height of the opening in metres. in: a byte a corner, 1 = ball or inside of a lid (no hair may hang there), 2 = skin that goes with a lid
static const float CU=.5625f,CV=.902f,SIDE=2048;      // where every head of the game has its eye in the picture; the lids of Living.h lie beside it: the edge of the lower one at y +140, of the upper one at -107, x -163 to -115
inline P3 at(const uint8_t* v,size_t i,int b=0){P3 p;memcpy(&p,v+i*60+b,12);return p;}
inline Lids find(const uint8_t* v,uint32_t nv){
 Lids o;o.in.assign(nv,0);if(nv<100||nv>65535)return o;
 // eyeballs: a bone that alone carries a round patch of some 11 mm radius beside the nose
 bool round_[256]={};{struct S{std::vector<uint32_t> i;};std::vector<S> full(256);for(uint32_t i=0;i<nv;i++){const uint8_t* q=v+size_t(i)*60;for(int k=0;k<4;k++)if(q[12+k]>=247)full[q[16+k]].i.push_back(i);}
  for(int b=0;b<256;b++){const auto& l=full[b].i;if(l.size()<12||l.size()>6000)continue;double m[3]={};for(auto i:l){const P3 p=at(v,i);m[0]+=p.x;m[1]+=p.y;m[2]+=p.z;}for(double& x:m)x/=double(l.size());if(fabs(m[0])<.018||fabs(m[0])>.060)continue;double A[4][5]={};bool near_=true;
   for(auto i:l){const P3 p=at(v,i);const double x=p.x-m[0],y=p.y-m[1],z=p.z-m[2],r[5]={x,y,z,1,x*x+y*y+z*z};if(r[4]>.030*.030)near_=false;for(int a=0;a<4;a++)for(int c=0;c<5;c++)A[a][c]+=r[a]*r[c];}if(!near_)continue;bool good=true;
   for(int a=0;a<4&&good;a++){int p=a;for(int r=a+1;r<4;r++)if(fabs(A[r][a])>fabs(A[p][a]))p=r;if(fabs(A[p][a])<1e-16){good=false;break;}if(p!=a)for(int c=0;c<5;c++)std::swap(A[a][c],A[p][c]);for(int r=0;r<4;r++)if(r!=a){const double k=A[r][a]/A[a][a];for(int c=a;c<5;c++)A[r][c]-=k*A[a][c];}}if(!good)continue;
   double c[4];for(int a=0;a<4;a++)c[a]=A[a][4]/A[a][a];const double cx=c[0]/2,cy=c[1]/2,cz=c[2]/2,r=sqrt(std::max(0.,c[3]+cx*cx+cy*cy+cz*cz));if(r<.007||r>.024)continue;double e=0;for(auto i:l){const P3 p=at(v,i);const double x=p.x-m[0]-cx,y=p.y-m[1]-cy,z=p.z-m[2]-cz,d=sqrt(x*x+y*y+z*z)-r;e+=d*d;}round_[b]=sqrt(e/double(l.size()))<.0012;}}
 for(uint32_t i=0;i<nv;i++){const uint8_t* q=v+size_t(i)*60;int s=0;for(int k=0;k<4;k++)if(round_[q[16+k]])s+=q[12+k];if(s>127)o.in[i]=1;}
 // the edge lines, by their place in the picture
 for(uint32_t i=0;i<nv;i++){float u[2];memcpy(u,v+size_t(i)*60+36,8);const float x=(u[0]-CU)*SIDE,y=(u[1]-CV)*SIDE;if(x<-164||x>-114)continue;const P3 p=at(v,i);if(fabsf(p.x)<.012f||fabsf(p.x)>.065f)continue;const bool low=y>136&&y<181,up=y>-111&&y<-66;if(low||up){if(fabsf(y-(low?140:-107))<.7f)o.e[p.x>0][up].push_back(uint16_t(i));}}
 for(auto& s:o.e)for(auto& e:s){if(e.size()<8)return o;std::vector<float> y,z;for(auto i:e){y.push_back(at(v,i).y);z.push_back(at(v,i).z);}auto mid=[](std::vector<float>& a){std::nth_element(a.begin(),a.begin()+a.size()/2,a.end());return a[a.size()/2];};const float my=mid(y),mz=mid(z);e.erase(std::remove_if(e.begin(),e.end(),[&](uint16_t i){const P3 p=at(v,i);return fabsf(p.y-my)>.025f||fabsf(p.z-mz)>.020f;}),e.end());if(e.size()<8||e.size()>200)return o;
   std::sort(e.begin(),e.end(),[&](uint16_t a,uint16_t b){float x,y_;memcpy(&x,v+size_t(a)*60+36,4);memcpy(&y_,v+size_t(b)*60+36,4);return x<y_;});}
 const float ez=at(v,o.e[1][1][o.e[1][1].size()/2]).z;std::vector<double> s(256);for(uint32_t i=0;i<nv;i++){const P3 p=at(v,i);if(p.z<ez+.01f||p.z>ez+.16f)continue;const uint8_t* q=v+size_t(i)*60;for(int k=0;k<4;k++)s[q[16+k]]+=q[12+k];}o.head=int(std::max_element(s.begin(),s.end())-s.begin());
 for(int k=0;k<2;k++){std::fill(s.begin(),s.end(),0.);for(auto i:o.e[k][1]){const uint8_t* q=v+size_t(i)*60;for(int c=0;c<4;c++)if(q[16+c]!=o.head)s[q[16+c]]+=q[12+c];}const int b=int(std::max_element(s.begin(),s.end())-s.begin());if(s[b]>.2*255*o.e[k][1].size())o.lid[k]=b;
  const auto &a=o.e[k][0],&c=o.e[k][1];for(size_t i=0;i<c.size();i++){const float d=at(v,c[i]).z-at(v,a[i*(a.size()-1)/(c.size()-1)]).z;o.open[k]=std::max(o.open[k],d);}}
 // inside of the lids, and the skin that goes with a lid
 for(uint32_t i=0;i<nv;i++){const uint8_t* q=v+size_t(i)*60;const P3 p=at(v,i);if(fabsf(p.z-ez)>.03f||fabsf(p.x)>.07f)continue;float u[2];memcpy(u,q+36,8);const float x=(u[0]-CU)*SIDE,y=(u[1]-CV)*SIDE;if(x>-164&&x<-114&&(y>136&&y<181||y>-111&&y<-66)||x>108&&x<170&&y>132&&y<184)o.in[i]=1;else if(!o.in[i])for(int c=0;c<4;c++)if(q[12+c]>10&&(q[16+c]==o.lid[0]||q[16+c]==o.lid[1]))o.in[i]=2;}
 o.ok=true;return o;
}
// weights at a place of the edge: between corner n and the next one
inline void blend(const uint8_t* v,const Lids& l,int side,int up,int n,float f,Own& o){float s[256]={};const auto& e=l.e[side][up];for(int j=0;j<2;j++){const uint8_t* q=v+size_t(e[std::min<size_t>(n+j,e.size()-1)])*60;int t=0;for(int k=0;k<4;k++)t+=q[12+k];if(t)for(int k=0;k<4;k++)s[q[16+k]]+=q[12+k]*(j?f:1-f)/t;}
 int b[3]={-1,-1,-1};if(up&&l.lid[side]>=0){b[0]=l.lid[side];b[1]=l.head;}for(int& x:b)if(x<0){float m=0;for(int i=0;i<256;i++)if(s[i]>m&&i!=b[0]&&i!=b[1]&&i!=b[2]){m=s[i];x=i;}if(x<0)x=l.head;}
 float w[3],t=0;for(int k=0;k<3;k++){w[k]=k&&b[k]==b[k-1]||k==2&&b[2]==b[0]?0:s[b[k]];t+=w[k];}int sum=0;for(int k=0;k<3;k++){o.w[k]=uint8_t(w[k]/std::max(t,1e-6f)*255+.5f);o.b[k]=uint8_t(b[k]);sum+=o.w[k];}int m=0;for(int k=1;k<3;k++)if(o.w[k]>o.w[m])m=k;o.w[m]=uint8_t(o.w[m]+255-sum);o.w[3]=0;o.b[3]=0;}
// ---- five poses without the game: open, half, shut, looking down, frightened. The bone of a lid sits 28.7 mm behind and 5.3 mm below its edge in every skeleton of the game; how far it has to turn to close follows from the
// opening and from the most weight the edge has. Used to lay the lashes so that none goes into skin in any of them
struct Turn{float c=1,s=0,y=0,z=0;P3 operator()(P3 p)const{const float a=p.y-y,b=p.z-z;return{p.x,y+c*a-s*b,z+s*a+c*b};}};
inline Turn turnAt(float deg,P3 h){Turn t;t.c=cosf(deg*.0174532925f);t.s=sinf(deg*.0174532925f);t.y=h.y;t.z=h.z;return t;}
inline P3 nearest(P3 p,P3 a,P3 b,P3 c){auto sub=[](P3 x,P3 y){return P3{x.x-y.x,x.y-y.y,x.z-y.z};};auto dot=[](P3 x,P3 y){return x.x*y.x+x.y*y.y+x.z*y.z;};auto go=[](P3 o,P3 d,float s){return P3{o.x+d.x*s,o.y+d.y*s,o.z+d.z*s};};
 const P3 ab=sub(b,a),ac=sub(c,a),ap=sub(p,a);const float d1=dot(ab,ap),d2=dot(ac,ap);if(d1<=0&&d2<=0)return a;const P3 bp=sub(p,b);const float d3=dot(ab,bp),d4=dot(ac,bp);if(d3>=0&&d4<=d3)return b;const float vc=d1*d4-d3*d2;if(vc<=0&&d1>=0&&d3<=0)return go(a,ab,d1/(d1-d3));const P3 cp=sub(p,c);const float d5=dot(ab,cp),d6=dot(ac,cp);if(d6>=0&&d5<=d6)return c;
 const float vb=d5*d2-d1*d6;if(vb<=0&&d2>=0&&d6<=0)return go(a,ac,d2/(d2-d6));const float va=d3*d6-d5*d4;if(va<=0&&d4-d3>=0&&d5-d6>=0)return go(b,sub(c,b),(d4-d3)/((d4-d3)+(d5-d6)));const float q=1/(va+vb+vc);return go(go(a,ab,vb*q),ac,vc*q);}
static const int Poses=7;      // and shut a little less and a little more: nobody closes the eyes exactly
struct Stage{float shut=0,wide=0,need[2]={0,0};P3 hinge[2],ball[2];int ballBone[2]={-1,-1};Turn lid[2][Poses],eye[2][Poses];std::vector<P3> p[Poses];std::vector<uint32_t> tri;float sign=1;bool ok=false;
 // skin near a place, for quick asking: numbers of triangles whose middle lies within 18 mm in the open pose
 std::vector<uint32_t> near_(P3 q)const{std::vector<uint32_t> o;for(size_t t=0;t+2<tri.size();t+=3){const P3 a=p[0][tri[t]];const float x=a.x-q.x,y=a.y-q.y,z=a.z-q.z;if(x*x+y*y+z*z<.018f*.018f)o.push_back(uint32_t(t));}return o;}
 // depth in skin (metres, more than 0 = inside) and the way out
 float deep(int k,P3 x,const std::vector<uint32_t>& n,P3& out)const{float bd=9,s=-9;for(uint32_t t:n){const P3 a=p[k][tri[t]],b=p[k][tri[t+1]],c=p[k][tri[t+2]],q=nearest(x,a,b,c);const P3 d{x.x-q.x,x.y-q.y,x.z-q.z};const float r=sqrtf(d.x*d.x+d.y*d.y+d.z*d.z);if(r>bd+1e-6f)continue;
   const P3 e{b.x-a.x,b.y-a.y,b.z-a.z},f{c.x-a.x,c.y-a.y,c.z-a.z};P3 g{(e.y*f.z-e.z*f.y)*sign,(e.z*f.x-e.x*f.z)*sign,(e.x*f.y-e.y*f.x)*sign};const float l=sqrtf(g.x*g.x+g.y*g.y+g.z*g.z)+1e-20f;const float side=(d.x*g.x+d.y*g.y+d.z*g.z)<0?r:-r;if(r<bd-1e-6f||side<s){s=side;out={g.x/l,g.y/l,g.z/l};}bd=std::min(bd,r);}return s;}};
inline Stage stage(const uint8_t* v,uint32_t nv,const uint16_t* ix,uint32_t ni,const Lids& l){Stage S;if(!l.ok||!ix||l.lid[0]<0||l.lid[1]<0)return S;
 for(int s=0;s<2;s++){float most=.01f;const P3 top=at(v,l.e[s][1][l.e[s][1].size()/2]);S.hinge[s]={top.x,top.y-.0287f,top.z-.0053f};for(auto i:l.e[s][1]){const uint8_t* z=v+size_t(i)*60;for(int k=0;k<4;k++)if(z[16+k]==l.lid[s])most=std::max(most,z[12+k]/255.f);}S.wide=std::max(S.wide,most);S.need[s]=most;
  int vote[256]={};double m[3]={};int k=0;for(int pass=0;pass<2;pass++){if(pass){S.ballBone[s]=int(std::max_element(vote,vote+256)-vote);if(!vote[S.ballBone[s]])S.ballBone[s]=-1;}for(uint32_t i=0;i<nv;i++){const uint8_t* z=v+size_t(i)*60;if(l.in[i]!=1||z[12]<247||z[16]==l.head||z[16]==l.lid[s])continue;const P3 p=at(v,i);if((p.x>0)!=(s==1))continue;if(!pass)vote[z[16]]++;else if(z[16]==S.ballBone[s]){m[0]+=p.x;m[1]+=p.y;m[2]+=p.z;k++;}}}
  S.ball[s]=k?P3{float(m[0]/k),float(m[1]/k)-.009f,float(m[2]/k)}:P3{top.x,top.y-.0107f,top.z-.004f};}
 if(S.wide<.2f)return S;// both lids turn by the same angle in the game, but they do not weigh the same: one is shut a little earlier. Every angle between has to look right
 for(int s=0;s<2;s++){const auto& d=l.e[s][0];const P3 low=at(v,d[d.size()/2]);S.need[s]=-(atan2f(.0053f,.0287f)+atan2f(-(low.z-S.hinge[s].z)+.0006f,.0287f))*57.29578f/S.need[s];}S.shut=(S.need[0]+S.need[1])/2;const float early=std::max(S.need[0],S.need[1])*.97f,late=std::min(S.need[0],S.need[1])*1.02f;
 const float L[Poses]={0,S.shut*.5f,S.shut,S.shut*.42f,-S.shut*.16f,early,late},E[Poses]={0,0,0,-22,4,0,0};for(int k=0;k<Poses;k++)for(int s=0;s<2;s++){S.lid[s][k]=turnAt(L[k],S.hinge[s]);S.eye[s][k]=turnAt(E[k],S.ball[s]);}
 const float ez=at(v,l.e[1][1][l.e[1][1].size()/2]).z,ey=at(v,l.e[1][1][l.e[1][1].size()/2]).y;for(auto& q:S.p)q.resize(nv);std::vector<uint8_t> by(nv,0);for(uint32_t i=0;i<nv;i++){const P3 p=at(v,i);by[i]=fabsf(p.z-ez)<.035f&&p.y>ey-.032f&&fabsf(p.x)<.068f;for(int k=0;k<Poses;k++)S.p[k][i]=p;if(!by[i])continue;const uint8_t* z=v+size_t(i)*60;int t=0;for(int c=0;c<4;c++)t+=z[12+c];
  for(int k=1;k<Poses;k++){P3 o{0,0,0};for(int c=0;c<4;c++)if(z[12+c]){const int b=z[16+c];P3 q=p;for(int s=0;s<2;s++)if(b==l.lid[s])q=S.lid[s][k](p);else if(b==S.ballBone[s])q=S.eye[s][k](p);const float w=z[12+c]/float(t);o.x+=q.x*w;o.y+=q.y*w;o.z+=q.z*w;}if(k==4){const float d=o.z-ez;o.z+=.0025f*std::max(0.f,1-fabsf(d-.018f)/.016f);}S.p[k][i]=o;}}
 double turn=0;for(uint32_t i=0;i+2<ni;i+=3){const uint16_t a=ix[i],b=ix[i+1],c=ix[i+2];if(!by[a]||!by[b]||!by[c]||l.in[a]==1||l.in[b]==1||l.in[c]==1)continue;S.tri.push_back(a);S.tri.push_back(b);S.tri.push_back(c);const P3 p=at(v,a),q=at(v,b),r=at(v,c),n=at(v,a,20);const P3 e{q.x-p.x,q.y-p.y,q.z-p.z},f{r.x-p.x,r.y-p.y,r.z-p.z};turn+=(e.y*f.z-e.z*f.y)*n.x+(e.z*f.x-e.x*f.z)*n.y+(e.x*f.y-e.y*f.x)*n.z;}
 S.sign=turn>0?1.f:-1.f;S.ok=S.tri.size()>300;return S;}
// a place T (0 to 1) of a lash in pose K, by the rule of the shader: the weights of its root, and the tip `turn` further along the way of its lid
inline P3 posed(const Stage& S,const Lids& l,int side,const Own& o,const float* q,float t,int k){const float w=1-t,b[4]={w*w*w,3*w*w*t,3*w*t*t,t*t*t};P3 p{0,0,0};for(int j=0;j<4;j++){p.x+=q[j*3]*b[j];p.y+=q[j*3+1]*b[j];p.z+=q[j*3+2]*b[j];}if(!k)return p;const P3 r{q[0],q[1],q[2]};P3 a{0,0,0};for(int c=0;c<3;c++)if(o.w[c]){const P3 g=o.b[c]==l.lid[side]?S.lid[side][k](p):o.b[c]==S.ballBone[side]?S.eye[side][k](p):p;const float f=o.w[c]/255.f;a.x+=g.x*f;a.y+=g.y*f;a.z+=g.z*f;}
 if(o.turn){const P3 g=S.lid[side][k](r);const float f=t*o.turn/255.f;a.x+=(g.x-r.x)*f;a.y+=(g.y-r.y)*f;a.z+=(g.z-r.z)*f;}return a;}
// how much further the tip goes: open a lash points some 25 degrees up, closed it is to point 25 down. The lid brings its own share, small near the corners of the eye; the rest is `turn`
inline float further(const Stage& S,const Lids& l,int side,const Own& o,const float* q){if(!S.ok||!o.no[0])return 0;const float a=-S.shut*.0174532925f,w=o.b[0]==l.lid[side]?o.w[0]/255.f:0,y=q[10]-q[1],z=q[11]-q[2],x=q[9]-q[0],len=sqrtf(x*x+y*y+z*z),now=atan2f(z,sqrtf(y*y+x*x)),R=.0292f;const float rest=std::max(0.f,now+.49f-w*a);return std::min(255.f,std::max(1.f,2*sinf(rest/2)*len/(2*sinf(a/2)*R)*255));}
// the most of that which leaves the tip out of the cheek when the eye is shut
inline void ease_(const Stage& S,const Lids& l,int side,Own& o,const float* q,const std::vector<uint32_t>& n){if(!o.turn)return;const uint8_t full=o.turn;P3 g;float best=9;uint8_t pick=full;for(int i=0;i<=8;i++){o.turn=uint8_t(std::max(1.f,full*(1-i*.11f)));float d=-9;for(int k=1;k<Poses;k++)for(int j=1;j<4;j++)d=std::max(d,S.deep(k,posed(S,l,side,o,q,j/3.f,k),n,g));if(d<best-.00003f){best=d;pick=o.turn;}if(d<.00008f)break;}o.turn=pick;}
// the place on the four edges nearest to a root. tip decides where both edges are equally near (the corners of the eye)
inline bool hang(const uint8_t* v,const Lids& l,const Stage& S,const float* q12,Own& o,uint16_t& corner){const float *root=q12,*tip=q12+9;
 if(!l.ok)return false;const int s=root[0]>0;float best=1e9f,F=0,len=0;int up=0,n=0;for(int k=0;k<2;k++){const auto& e=l.e[s][k];for(size_t i=0;i+1<e.size();i++){const P3 a=at(v,e[i]),b=at(v,e[i+1]);const float d[3]={b.x-a.x,b.y-a.y,b.z-a.z},q[3]={root[0]-a.x,root[1]-a.y,root[2]-a.z},f=std::max(0.f,std::min(1.f,(q[0]*d[0]+q[1]*d[1]+q[2]*d[2])/(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]+1e-14f)));float r=0;for(int c=0;c<3;c++){const float x=q[c]-d[c]*f;r+=x*x;}
   r=sqrtf(r)+((tip[2]>root[2])==(k==1)?0:.0006f);if(r<best){best=r;F=f;up=k;n=int(i);}}}
 if(best>.004f)return false;blend(v,l,s,up,n,F,o);corner=l.e[s][up][F>.5f?n+1:n];for(int c=0;c<3;c++)len+=(tip[c]-root[c])*(tip[c]-root[c]);len=sqrtf(len);
 o.turn=0;o.no[0]=uint8_t(up);o.no[1]=o.no[2]=0;if(up&&l.lid[s]>=0){if(S.ok){o.turn=uint8_t(further(S,l,s,o,q12));ease_(S,l,s,o,q12,S.near_({root[0],root[1],root[2]}));}else o.turn=uint8_t(std::min(255.f,std::max(1.f,len*.57f/std::max(.004f,l.open[s]*1.1f)*255)));}return true;}
// ---- the lashes themselves: four places each (metres), a colour (linear). Even along the edge line, longest at two thirds towards the temple, short in the inner corner
struct Dice{uint32_t s;explicit Dice(uint32_t k):s(k*2654435761u+12345){}float u(){s^=s<<13;s^=s>>17;s^=s<<5;return (s>>8)/16777216.f;}float in(float a,float b){return a+(b-a)*u();}};
inline int make(const uint8_t* v,const Lids& l,const Stage& S,bool man,uint32_t seed,std::vector<float>& P,std::vector<float>& C){
 if(!l.ok)return 0;int made=0;Dice g(seed);for(int s=1;s>=0;s--)for(int up=0;up<2;up++){const auto& e=l.e[s][up];const size_t n=e.size();std::vector<float> d(n,0);for(size_t i=1;i<n;i++){const P3 a=at(v,e[i-1]),b=at(v,e[i]);d[i]=d[i-1]+sqrtf((b.x-a.x)*(b.x-a.x)+(b.y-a.y)*(b.y-a.y)*.25f+(b.z-a.z)*(b.z-a.z));}
  const int cnt=up?(man?80:124):(man?44:66);const float side=s?1.f:-1.f,z=up?1.f:-1.f;float stuck[7]={9,9,9,0,0,0,.01f};for(int i=0;i<cnt;i++){const float t=std::max(.03f,std::min(.96f,(up?.075f:.055f)+(up?.87f:.89f)*(i+.5f+g.in(-.22f,.22f))/cnt)),w=t*d[n-1];const size_t k=std::min<size_t>(n-2,size_t(std::max<ptrdiff_t>(0,std::upper_bound(d.begin(),d.end(),w)-d.begin()-1)));const float f=(w-d[k])/std::max(1e-7f,d[k+1]-d[k]);const P3 a=at(v,e[k]),b=at(v,e[k+1]);
   float p[3]={a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f-.00005f,a.z+(b.z-a.z)*f};const float bow=up&&!man?(.36f+.64f*sinf(3.14159265f*(.03f+.66f*t)))*(t>.84f?1-(t-.84f)*3.6f:1.f):up?.42f+.58f*sinf(3.14159265f*(.04f+.80f*t)):.45f+.55f*sinf(3.14159265f*(.06f+.80f*t)),len=(up?.0084f:.0046f)*(man?1.05f:up?1.55f:1.62f)*bow*(up?g.in(.72f,1.06f):g.in(.60f,1.10f));float len_=len;const float kind=man?1.f:g.in(0,1),curl=man?1.f:g.in(.66f,1.22f);if(!man)len_*=kind<.24f?g.in(.52f,.74f):kind>.86f?g.in(1.04f,1.14f):1.f;
   const float way_=man?.06f:kind>.42f&&kind<.60f?.30f:.13f;float q[3]={side*(t-.40f)*(man?1.05f:.92f)+g.in(-way_,way_),1+g.in(-.05f,.05f),z*(up?-.10f:.10f)+g.in(-.05f,.05f)};      // out of the edge a little downwards, then bent up
   if(!man&&up){const float two=g.in(0,1);if(two<.34f){float o_=0;for(int c=0;c<3;c++)o_+=(p[c]-stuck[c])*(p[c]-stuck[c]);o_=sqrtf(o_);if(i&&o_<.0008f){for(int c=0;c<3;c++)q[c]=stuck[3+c];q[0]-=side*o_/std::max(stuck[6],.004f)*g.in(.95f,2.6f);len_=stuck[6]*g.in(.82f,1.02f);}}for(int c=0;c<3;c++){stuck[c]=p[c];stuck[3+c]=q[c];}stuck[6]=len_;}      // mascara: some stick together at the tip
   for(int j=0;j<4;j++){for(float x:p)P.push_back(x);const float r=1/sqrtf(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]);for(int c=0;c<3;c++)p[c]+=q[c]*r*len_/3;for(float& x:q)x*=r;q[2]+=z*(up?(man?.52f:.80f):.30f)*curl;}
   // out of the skin in all five poses: the fold above a deep eye, the cheek, the corners
   if(S.ok){float* L=&P[P.size()-12];Own o;blend(v,l,s,up,int(k),f,o);o.no[0]=uint8_t(up);o.turn=0;const auto n=S.near_({L[0],L[1],L[2]});float worst=9;for(int it=0;it<22;it++){if(up){o.turn=uint8_t(further(S,l,s,o,L));ease_(S,l,s,o,L,n);}worst=-9;for(int k_=0;k_<Poses;k_++)for(int j=1;j<4;j++){P3 g;const float in_=S.deep(k_,posed(S,l,s,o,L,j/3.f,k_),n,g),d=in_+.00018f*(j+1)/4;worst=std::max(worst,in_);if(d<=0)continue;const float m=std::min(d*1.1f,.0008f);const float share[3]={j==1?1.f:.35f,j==3?.7f:1.f,1.f};for(int c=1;c<4;c++){L[c*3]+=g.x*m*share[c-1]*.6f;L[c*3+1]+=(g.y*.7f+.3f)*m*share[c-1];L[c*3+2]+=g.z*m*share[c-1];}}
     if(worst<-.00003f)break;if(it%5==4)for(int c=1;c<4;c++)for(int e_=0;e_<3;e_++)L[c*3+e_]=L[e_]+(L[c*3+e_]-L[e_])*.88f;}
    if(worst>-.00002f){if(up){o.turn=uint8_t(further(S,l,s,o,L));ease_(S,l,s,o,L,n);}worst=-9;for(int k_=0;k_<Poses;k_++)for(int j=1;j<4;j++){P3 g;worst=std::max(worst,S.deep(k_,posed(S,l,s,o,L,j/3.f,k_),n,g));}}
    if(worst>.00006f){P.resize(P.size()-12);continue;}}      // nothing helps in the very corner: there stands none
   const float c=g.in(.8f,1.25f)*(man?.62f:up?.12f:.16f);      // hers carry mascara: nearly black
   for(float x:{up?.055f:.105f,up?.038f:.075f,up?.030f:.060f})C.push_back(x*c);made++;}}
 return made;}
}
