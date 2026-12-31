// Single hairs for Remix: every hair a narrow ribbon along its curve, built once for a head. It hangs on bones: the game's own at the root, and from there on the points of the guide hairs (TressHair.h), which the
// physics moves. So nothing is sent anew when hair moves, only the bones; Remix bends its mesh on the card and refits it. A mesh can have 256 bones, so the guides of a head are shared out over up to three meshes, by
// the side of the head. Used by NpcRtx.h; tresslab.cpp measures what comes out. Needs no Direct3D and no Remix: Mesh is any struct with v (position, normal, texcoord), w, b, ix.
#pragma once
#include "HairRec.h"
#include <functional>
namespace HairTubes {
constexpr int Game=48,Own=Game+2,First=2,Points=Tress::Nodes-First,Each=(256-Own)/Points,Parts=3;static const float FURTHER=4;      // bones of the game, then two of ours for the tips of the upper lashes (a lid that has turned five times as far: Remix takes no weight below nothing, so the tips lean on these), first point of a guide that moves, points of a guide that are bones, guides in a mesh
struct Part{std::vector<uint8_t> guide;};      // the guides of this mesh: bone Own+Points*i+(point-First)
// what the bones need every frame
struct Rig{std::shared_ptr<const Tress::Guides> g;int bone=0,parts=0;Part part[Parts];uint8_t eye[3]={255,255,255};};      // bone: the game's bone of the head; eye: bone of his left lid, of his right one, of the head (NpcLash.h)
static float TURN=.5f;
// how thick a hair is along its length, 1 at the root: as in HairPass.h and in the Blender scene
static float tip(int zone,float s){if(zone==Hrs::Scalp){const float t=std::min(1.f,std::max(0.f,(s-.55f)/.45f));return 1-.70f*t*t*(3-2*t);}return zone==Hrs::Brow?1-.88f*powf(s,1.6f):zone==Hrs::Lash?1-.90f*powf(s,1.4f):zone==Hrs::Stubble?1-.20f*s:1-.60f*powf(s,2.2f);}
template<class Mesh> struct Head{Mesh m[Parts];Rig rig;int hairs=0,moving=0;};
// the guides shared out by their direction seen from the middle of the head, going round
static void share(const Tress::Guides& g,int parts,Rig& o){
 std::vector<std::pair<float,int>> a;for(int i=0;i<g.n;i++){const float* f=g.feature[i];a.push_back({atan2f(f[4]/.8f-g.heart.x,f[5]/.8f-g.heart.y),i});}std::sort(a.begin(),a.end());o.parts=parts;for(auto& p:o.part)p.guide.clear();
 const int all=std::min(g.n,parts*Each);for(int i=0;i<all;i++){const int k=int((i+.5f)*g.n/all);o.part[std::min(parts-1,i*parts/all)].guide.push_back(uint8_t(a[std::min(g.n-1,k)].second));}      // fewer than there are for people farther away: every second or third
}
// The pieces of every hair, from the root on: they belong together where their ends meet
using Chain=std::vector<const Hrs::Inst*>;
static std::vector<Chain> chains(const Hrs::Ready& r){
 Chain a;for(uint32_t i=0;i<r.count[0];i++)a.push_back(&r.i[r.first[0]+i]);std::sort(a.begin(),a.end(),[](const Hrs::Inst* x,const Hrs::Inst* y){return x->r.p[2][3]!=y->r.p[2][3]?x->r.p[2][3]<y->r.p[2][3]:x->r.p[0][3]<y->r.p[0][3];});
 std::vector<Chain> hair;for(size_t i=0;i<a.size();){size_t e=i;while(e<a.size()&&a[e]->r.p[2][3]==a[i]->r.p[2][3])e++;const size_t first=hair.size();for(size_t k=i;k<e;k++){const auto* t=a[k];if(t->r.p[0][3]<=0){hair.push_back({t});continue;}for(size_t q=first;q<hair.size();q++)if(!memcmp(hair[q].back()->r.p[3],t->r.p[0],6)){hair[q].push_back(t);break;}}i=e;}return hair;}
// dye: for every hair the place of its colours across the picture; down the picture they run from the root to the tip in eight steps
// lie: 1 = a wide ribbon lies flat on the head, 0 = turned any way about its hair. Wide ones turned any way stood on edge, and the hair looked like wool (Snow1365)
// step: every how-many-th hair (brows and lashes: all of them up to a third, every second in the far set); wide: how much wider they are for that; cuts: pieces of a ribbon between two points of the hair's curve
// stubs, crown (only lie=1): so many of the hairs left out keep their first piece, from the root to a third of it, and a hair is wider at its root by crown. With half the hairs the scalp showed through beside the parting as dark dots (Snow1368)
template<class Mesh,class Corner> static bool build(const Hrs::Ready& r,const std::vector<Chain>& hair,const std::vector<float>& dye,uint32_t step,float wide_,bool fine,int parts,Corner corner,Head<Mesh>& o,const std::function<void(float*,float)>& over={},float lie=0,uint32_t stubs=0,float crown=0){
 if(hair.size()<100||dye.size()<hair.size())return false;const auto& g=r.guides;const bool moves=g&&g->n;if(moves)share(*g,parts,o.rig);else o.rig.parts=1;o.rig.g=g;{int many[256]={};for(auto& p:r.part[0])many[p.bone]+=int(p.count);o.rig.bone=std::min(Game-1,int(std::max_element(many,many+256)-many));}
 std::vector<int> partOf(Tress::Most,-1),bone(Tress::Most,0);if(moves)for(int p=0;p<parts;p++)for(size_t i=0;i<o.rig.part[p].guide.size();i++){partOf[o.rig.part[p].guide[i]]=p;bone[o.rig.part[p].guide[i]]=Own+Points*int(i);}
 for(uint32_t n=0;n<hair.size();n++){const auto& c=hair[n];const int zone=std::min(5,std::max(0,int(c[0]->r.p[3][3])));const uint32_t nth=n%(zone==Hrs::Scalp?step:step<4?1u:2u);const bool stub=nth!=0;if(stub&&(lie<=0||zone!=Hrs::Scalp||nth>stubs))continue;const uint32_t q=n*2654435761u;const float roll=lie>0&&zone==Hrs::Scalp?((q>>16)/65535.f-.5f)*1.1f:(q>>16)/65535.f*6.2831853f,cr=cosf(roll),sr=sinf(roll),wide=r.radius[zone]*.001f*(zone==Hrs::Scalp?wide_:std::min(wide_,1.5f))*(.8f+.4f*(q>>8&255)/255.f)*(zone==Hrs::Brow||zone==Hrs::Lash?.62f:1.f);float N[3];for(int k=0;k<3;k++)N[k]=(c[0]->n[k]-128)/127.5f;
  auto at=[&](const Hrs::Inst* t,float u,float* p,float* d){const float i=1-u,b[4]={i*i*i,3*i*i*u,3*i*u*u,u*u*u},db[4]={-i*i,i*i-2*i*u,2*i*u-u*u,u*u};for(int k=0;k<3;k++){p[k]=d[k]=0;for(int j=0;j<4;j++){p[k]+=b[j]*t->r.p[j][k];d[k]+=db[j]*t->r.p[j][k];}p[k]=r.o[k]+p[k]*r.step;}};
  // which two guides of one mesh it follows, and by how much
  int p=int(n%std::max(1,o.rig.parts)),g0=-1,g1=-1;float w1=0,ratio=0;if(moves&&c[0]->hang){Tress::Strand s;float x[3],d[3],l=0;std::vector<Tress::V> way;for(auto* t:c)for(int k=way.empty()?0:1;k<=4;k++){at(t,k*.25f,x,d);way.push_back({x[0],x[1],x[2]});if(way.size()>1)l+=Tress::len(way.back()-way[way.size()-2]);}s.root=way[0];s.tip=way.back();s.len=l;{float h=l*.5f;s.mid=s.tip;for(size_t k=1;k<way.size();k++){const float e=Tress::len(way[k]-way[k-1]);if(h<=e){s.mid=way[k-1]+(way[k]-way[k-1])*(h/std::max(1e-6f,e));break;}h-=e;}}
   float f[12];Tress::Guides::feat(s,f);float d0=1e9f,d1=1e9f;for(int i=0;i<g->n;i++)if(partOf[i]>=0){const float e=Tress::Guides::apart(f,g->feature[i]);if(e<d0){d0=e;g0=i;}}for(int i=0;i<g->n;i++)if(partOf[i]==partOf[g0]&&i!=g0){const float e=Tress::Guides::apart(f,g->feature[i]);if(e<d1){d1=e;g1=i;}}
   p=partOf[g0];w1=g1<0?0:std::max(0.f,std::min(.5f,sqrtf(d0)/(sqrtf(d0)+sqrtf(d1)+1e-6f)));ratio=std::min(1.f,l/std::max(1e-4f,g->length[g0]*(1-w1)+(g1<0?0:g->length[g1]*w1)));o.moving++;}
  Mesh& m=o.m[p];o.hairs++;const uint32_t base=uint32_t(m.v.size());int rings=0;const float U=dye[n];int sum=0;for(int k=0;k<4;k++)sum+=c[0]->w[k];
  for(size_t e_=0;e_<(stub?1:c.size());e_++)for(int e=e_?1:0,cuts=stub?fine?2:1:over&&fine&&!e_&&zone==Hrs::Scalp?3:fine&&(c.size()==1||(over&&e_<2&&zone==Hrs::Scalp))?2:1;e<=cuts;e++){const float t=stub?(e==0?0.f:e<cuts?.10f:.30f):cuts==3?(e==1?.10f:e==2?.45f:float(e)/3):float(e)/cuts;float x0[3],d[3],l=0;at(c[e_],t,x0,d);
    // along the parting a hair lies on the skin, and a straight piece of 2 cm cuts .6 mm into a round head: from behind its root on every point stays above the skin, or the scalp shows through 4 cm wide
    if(over&&zone==Hrs::Scalp)over(x0,!e_&&!e?.0002f:fine?.0007f:.0014f);for(float z:d)l+=z*z;l=sqrtf(l)+1e-9f;for(float& z:d)z/=l;
    float x[3]={d[1]*N[2]-d[2]*N[1],d[2]*N[0]-d[0]*N[2],d[0]*N[1]-d[1]*N[0]};l=sqrtf(x[0]*x[0]+x[1]*x[1]+x[2]*x[2]);if(l<.05f){x[0]=d[1]*d[1]-d[2]*d[0];x[1]=d[2]*d[2]-d[0]*d[1];x[2]=d[0]*d[0]-d[1]*d[2];l=sqrtf(x[0]*x[0]+x[1]*x[1]+x[2]*x[2])+1e-9f;}for(float& z:x)z/=l;const float y[3]={d[1]*x[2]-d[2]*x[1],d[2]*x[0]-d[0]*x[2],d[0]*x[1]-d[1]*x[0]};
    const float along=(c[e_]->r.p[0][3]+(c[e_]->r.p[1][3]-c[e_]->r.p[0][3])*t)/32767.f,w=wide*(lie>0&&zone==Hrs::Scalp?1+crown*std::max(0.f,1-along/.25f):1.f)*(stub&&e==cuts?.5f:1.f)*(lie>0&&zone==Hrs::Brow?1-.6f*powf(along,1.6f):tip(zone,along))*(c[e_]->lone?.62f:1.f);float bw[4]={0,0,0,0};uint32_t bi[4]={0,0,0,0};
    // up to the second point of a guide a hair stays as the head carries it, then the guides' points take over
    const float X=g0<0?0:std::min(1.f,along*ratio)*(Tress::Nodes-1);const int j=std::min(Tress::Nodes-2,int(X));const float u=X-j;if(g0<0||j<1){for(int k=0;k<4;k++){bw[k]=sum?c[0]->w[k]/float(sum):k==0;bi[k]=c[0]->w[k]?std::min<uint32_t>(Game-1,c[0]->b[k]):0;}}else{const uint32_t a0=bone[g0]+j-First,b0=g1<0?a0:bone[g1]+j-First;if(j<First){bi[0]=o.rig.bone;bw[0]=1-u;bi[1]=a0+1;bw[1]=u*(1-w1);bi[2]=b0+1;bw[2]=u*w1;}else{bi[0]=a0;bw[0]=(1-u)*(1-w1);bi[1]=a0+1;bw[1]=u*(1-w1);bi[2]=b0;bw[2]=(1-u)*w1;bi[3]=b0+1;bw[3]=u*w1;}}
    if(zone==Hrs::Lash&&c[0]->n[3]){const int s=r.o[0]+c[0]->r.p[0][0]*r.step>0;o.rig.eye[s]=c[0]->b[0];o.rig.eye[2]=c[0]->b[1];const float e_=std::min(bw[0],c[0]->n[3]/255.f*along/FURTHER);bw[0]-=e_;bw[3]=e_;bi[3]=uint32_t(Game+s);}
    for(int side=0;side<2;side++){const float sg=side?1.f:-1.f;float P_[3],nn[3],nl=0;for(int k=0;k<3;k++){const float s_=x[k]*cr+y[k]*sr;P_[k]=x0[k]+s_*w*sg;nn[k]=N[k]*.8f+s_*sg*.55f;nl+=nn[k]*nn[k];}nl=1/sqrtf(nl+1e-9f);for(float& z:nn)z*=nl;corner(m,P_,nn,U,(along*7+.5f)/8);for(int k=0;k<4;k++){m.w.push_back(bw[k]);m.b.push_back(bi[k]);}}
    if(rings++){const uint32_t f=base+2*uint32_t(rings-2);for(uint32_t z:{0u,1u,2u,2u,1u,3u})m.ix.push_back(f+z);}}}
 return true;
}
// What nobody can see goes out of a FIXED set: pieces of ribbon (two triangles each) that are not in front at a single point of the picture from any of many directions all round and from above, the head itself being in
// the way too. Every triangle costs Remix 100 to 300 bytes on the card, and most of a head of hair lies under the rest. Hair that swings keeps some depth below the front (HairSets.h). pos(m,i): the place of corner i;
// head, hn: triangles of the head, three corners of three floats each. need: at so many points it must be in front. Returns how many pieces went
struct Eye_{float d[3],r[3],u[3];};
static std::vector<Eye_> eyes(int n,float low){std::vector<Eye_> o;for(int i=0;i<n;i++){const float z=1-2*(i+.5f)/n,a=i*2.3999632f,q=sqrtf(1-z*z);if(z<low)continue;Eye_ e;e.d[0]=q*cosf(a);e.d[1]=q*sinf(a);e.d[2]=z;const float l=sqrtf(e.d[0]*e.d[0]+e.d[1]*e.d[1])+1e-9f;e.r[0]=-e.d[1]/l;e.r[1]=e.d[0]/l;e.r[2]=0;for(int k=0;k<3;k++)e.u[k]=e.d[(k+1)%3]*e.r[(k+2)%3]-e.d[(k+2)%3]*e.r[(k+1)%3];o.push_back(e);}return o;}
struct Sheet_{int W=0,H=0;float cell=.0005f,x0=0,y0=0;std::vector<float> z;std::vector<uint32_t> id;
 void open(){z.assign(size_t(W)*H,-1e9f);id.assign(size_t(W)*H,0);}
 // one triangle, row by row: only the middles of cells that lie in it (hairs are narrower than a cell, so each direction meets other points of them). f(cell, depth): true = enough seen
 template<class F> void each(const float (*p)[3],F f){int o[3]={0,1,2};if(p[o[0]][1]>p[o[1]][1])std::swap(o[0],o[1]);if(p[o[1]][1]>p[o[2]][1])std::swap(o[1],o[2]);if(p[o[0]][1]>p[o[1]][1])std::swap(o[0],o[1]);const float *A=p[o[0]],*B=p[o[1]],*C=p[o[2]];
  const float det=(B[0]-A[0])*(C[1]-A[1])-(C[0]-A[0])*(B[1]-A[1]);if(fabsf(det)<1e-7f)return;const float gx=((B[2]-A[2])*(C[1]-A[1])-(C[2]-A[2])*(B[1]-A[1]))/det,gy=((C[2]-A[2])*(B[0]-A[0])-(B[2]-A[2])*(C[0]-A[0]))/det;
  const int from=std::max(0,int(ceilf(A[1]-.5f))),to=std::min(H-1,int(ceilf(C[1]-.5f))-1);for(int y=from;y<=to;y++){const float v=y+.5f,l=A[0]+(C[0]-A[0])*(v-A[1])/(C[1]-A[1]),r=v<B[1]?A[0]+(B[0]-A[0])*(v-A[1])/(B[1]-A[1]):C[1]>B[1]?B[0]+(C[0]-B[0])*(v-B[1])/(C[1]-B[1]):B[0];
   const int a=std::max(0,int(ceilf(std::min(l,r)-.5f))),b=std::min(W-1,int(ceilf(std::max(l,r)-.5f))-1);for(int x=a;x<=b;x++)if(f(size_t(y)*W+x,A[2]+(x+.5f-A[0])*gx+(v-A[1])*gy))return;}}
 void tri(const float (*p)[3],uint32_t name){each(p,[&](size_t q,float d){if(d>z[q]){z[q]=d;id[q]=name;}return false;});}
 bool near_(const float (*p)[3],float deep){bool hit=false;each(p,[&](size_t q,float d){return hit=d>z[q]-deep;});return hit;}};
// n meshes seen from one direction together; flat: the corners of all of them in the plane of the picture. Pieces are numbered through, from 1 on. The head may be a coarse one: it stands 3 mm further in than it is
template<class Mesh,class Pos> static void look(const Mesh* const* ms,int n,Pos pos,const std::vector<float>& head,const Eye_& e,Sheet_& s,std::vector<float>& flat){
 auto put=[&](const float* p,float* o){o[0]=p[0]*e.r[0]+p[1]*e.r[1]+p[2]*e.r[2];o[1]=p[0]*e.u[0]+p[1]*e.u[1]+p[2]*e.u[2];o[2]=p[0]*e.d[0]+p[1]*e.d[1]+p[2]*e.d[2];};size_t all=0;for(int k=0;k<n;k++)all+=ms[k]->v.size();flat.resize(all*3);float lo[2]={1e9f,1e9f},hi[2]={-1e9f,-1e9f};
 {size_t i=0;for(int m=0;m<n;m++)for(size_t j=0;j<ms[m]->v.size();j++,i++){put(pos(*ms[m],j),&flat[i*3]);for(int k=0;k<2;k++){lo[k]=std::min(lo[k],flat[i*3+k]);hi[k]=std::max(hi[k],flat[i*3+k]);}}}
 s.x0=lo[0];s.y0=lo[1];s.W=int((hi[0]-lo[0])/s.cell)+2;s.H=int((hi[1]-lo[1])/s.cell)+2;s.open();float t[3][3];auto cell=[&](const float* a,float* o){o[0]=(a[0]-s.x0)/s.cell;o[1]=(a[1]-s.y0)/s.cell;o[2]=a[2];};
 for(size_t i=0;i<all;i++){float q[3];cell(&flat[i*3],q);memcpy(&flat[i*3],q,12);}
 for(size_t i=0;i+8<head.size();i+=9){for(int k=0;k<3;k++){float a[3];put(&head[i+k*3],a);cell(a,t[k]);t[k][2]-=.003f;}s.tri(t,0);}
 uint32_t name=1;size_t base=0;for(int m=0;m<n;m++){const auto& ix=ms[m]->ix;for(size_t i=0;i+2<ix.size();i+=3){for(int k=0;k<3;k++)memcpy(t[k],&flat[(base+ix[i+k])*3],12);s.tri(t,name+uint32_t(i/6));}name+=uint32_t(ix.size()/6);base+=ms[m]->v.size();}}
template<class Mesh,class Pos> static void look(const Mesh& m,Pos pos,const std::vector<float>& head,const Eye_& e,Sheet_& s,std::vector<float>& flat){const Mesh* a[1]={&m};look(a,1,pos,head,e,s,flat);}
// How often each piece of n meshes is seen from `views` directions. deep 0: at how many points of the picture it is the front one; deep > 0: from how many directions it lies at some point no more than that behind the front one
template<class Mesh,class Pos> static std::vector<std::vector<uint16_t>> seen(const Mesh* const* ms,int n,Pos pos,const std::vector<float>& head,int views,float deep){
 std::vector<std::vector<uint16_t>> in(n);std::vector<uint16_t> all;std::vector<size_t> from;for(int k=0;k<n;k++){from.push_back(all.size());all.resize(all.size()+ms[k]->ix.size()/6,0);}Sheet_ s;std::vector<float> flat;
 for(auto& e:eyes(views,-.55f)){look(ms,n,pos,head,e,s,flat);if(deep<=0){for(uint32_t q:s.id)if(q&&all[q-1]<65535)all[q-1]++;continue;}
  size_t base=0;float t[3][3];for(int m=0;m<n;m++){const auto& ix=ms[m]->ix;for(size_t p=0;p<ix.size()/6;p++){auto& c=all[from[m]+p];if(c)continue;/* once is enough */for(int h=0;h<2&&!c;h++){for(int k=0;k<3;k++)memcpy(t[k],&flat[(base+ix[p*6+h*3+k])*3],12);if(s.near_(t,deep))c=1;}}base+=ms[m]->v.size();}}
 for(int k=0;k<n;k++)in[k].assign(all.begin()+from[k],k+1<n?all.begin()+from[k+1]:all.end());return in;}
// only the pieces for which stay(i) is true. Returns how many went
template<class Mesh,class Stay> static size_t thin(Mesh& m,Stay stay){
 const size_t n=m.ix.size()/6;Mesh o;std::vector<uint32_t> to(m.v.size(),0xffffffffu);o.ix.reserve(m.ix.size());for(size_t k=0;k<n;k++){if(!stay(k))continue;for(int c=0;c<6;c++){const uint32_t i=m.ix[k*6+c];if(to[i]==0xffffffffu){to[i]=uint32_t(o.v.size());o.v.push_back(m.v[i]);for(int j=0;j<4;j++){o.w.push_back(m.w[size_t(i)*4+j]);o.b.push_back(m.b[size_t(i)*4+j]);}}o.ix.push_back(to[i]);}}
 o.v.shrink_to_fit();o.w.shrink_to_fit();o.b.shrink_to_fit();o.ix.shrink_to_fit();const size_t gone=n-o.ix.size()/6;m=std::move(o);return gone;}
template<class Mesh,class Pos> static size_t unseen(Mesh& m,Pos pos,const std::vector<float>& head,int views,int need){if(m.ix.size()<6000)return 0;const Mesh* a[1]={&m};const auto in=seen(a,1,pos,head,views,0.f);return thin(m,[&](size_t i){return in[0][i]>=need;});}
// The bones of one mesh, row by row 3 x 4. game: those of the person, `have` of them; table: Tress::State::now or nullptr, much: 0..1 how far it counts. Returns how many
static int bones(const Rig& r,int part,const float (*game)[12],int have,const float* table,float much,float (*o)[12]){
 memcpy(o,game,size_t(have)*48);for(int i=have;i<Own;i++)memcpy(o[i],game[0],48);if(r.eye[2]<have)for(int s=0;s<2;s++)if(r.eye[s]<have)for(int e=0;e<12;e++)o[Game+s][e]=game[r.eye[s]][e]+(game[r.eye[s]][e]-game[r.eye[2]][e])*FURTHER;const auto& G=r.part[part].guide;if(!r.g||G.empty())return Own;const float* H=game[std::min(have-1,r.bone)];
 for(size_t i=0;i<G.size();i++){const int g=G[i];const float s=r.g->length[g]>.07f?TURN*much:0;const float* rs=&r.g->rest[size_t(g/4)*Tress::Nodes*12];const Tress::V root{rs[g%4],rs[4+g%4],rs[8+g%4]};
  for(int k=First;k<Tress::Nodes;k++){float* m=o[Own+Points*i+k-First];memcpy(m,H,48);if(!table||much<=0)continue;const float* q=table+(size_t(g)*Tress::Nodes+k)*4;const Tress::V v{q[0],q[1],q[2]},p{rs[k*12+g%4],rs[k*12+4+g%4],rs[k*12+8+g%4]},a=p-root,go=(a+Tress::cross(v,Tress::cross(v,a)+a*sqrtf(std::max(0.f,1-Tress::dot(v,v))))*2)*q[3];Tress::V to=(root+go-p)*much;
   // turned a little as well: about the guide's own point, by half of what the guide is turned there, so that the light on the ribbons follows. Not for short hair: its guides stand too far apart, it would be stretched
   if(s>0){const Tress::V u=v*s;const float w=sqrtf(std::max(0.f,1-Tress::dot(u,u)));const float x=u.x,y=u.y,z=u.z,R[3][3]={{1-2*(y*y+z*z),2*(x*y-w*z),2*(x*z+w*y)},{2*(x*y+w*z),1-2*(x*x+z*z),2*(y*z-w*x)},{2*(x*z-w*y),2*(y*z+w*x),1-2*(x*x+y*y)}};const Tress::V Rp{R[0][0]*p.x+R[0][1]*p.y+R[0][2]*p.z,R[1][0]*p.x+R[1][1]*p.y+R[1][2]*p.z,R[2][0]*p.x+R[2][1]*p.y+R[2][2]*p.z},t=p+to-Rp;
    for(int a_=0;a_<3;a_++){for(int c=0;c<3;c++)m[a_*4+c]=H[a_*4]*R[0][c]+H[a_*4+1]*R[1][c]+H[a_*4+2]*R[2][c];m[a_*4+3]=H[a_*4]*t.x+H[a_*4+1]*t.y+H[a_*4+2]*t.z+H[a_*4+3];}}
   else for(int a_=0;a_<3;a_++)m[a_*4+3]+=H[a_*4]*to.x+H[a_*4+1]*to.y+H[a_*4+2]*to.z;}}
 return Own+Points*int(G.size());
}
}
