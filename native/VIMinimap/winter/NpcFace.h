// Faces of our own heads held back: GTA IV turns the jaw up to 20 degrees and pulls the lips by 7 mm when somebody is scared. On its coarse heads that reads as a face, on a real one as a grimace.
// Before a finished head of ours is drawn, every face bone is taken relative to the head (lower lips: to the jaw) and brought closer to rest: soft limit x/(1+x/lim), jaw 12 degrees, lips, corners
// of the mouth, brows and cheeks 3 mm where their skin is, smoothed over 80 ms. Lids and eyes stay the game's: people blink and look. Afterwards the game's bones are put back.
// In: the bones as they lie in the constants (3 rows of 4 each) and which bone of the skeleton each one is (VIWinter\faces.bin, tools/winter/npc/faces.py; under Remix from the mesh itself).
// Off: VIWinter.ini FaceTame=0, tests: winter_tune.txt facetame 0.
#include <unordered_map>
#include <array>
#include <mutex>
#include <memory>
namespace NpcFace {
static const int HEAD=17,JAW=29,FIRST=18,LAST=37;static const float TURN=12*3.14159265f/180,WAY=.003f,SMOOTH=80;      // radians, metres, milliseconds
static bool on(){if(T_facetame<0)T_facetame=float(GetPrivateProfileIntA("Winter","FaceTame",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str()));return T_facetame>.5f;}
static bool ours(int b){return b>=FIRST&&b<=LAST&&b!=22&&b!=23&&b!=26&&b!=27;}      // not the eyeballs and the lids
static bool below(int b){return b>=30&&b<=33;}      // the lower lips hang on the jaw
typedef std::array<BYTE,48> List;static std::unordered_map<uint64_t,List> lists;
static const List* list(uint64_t shape){static bool did=false;if(!did){did=true;if(FILE* f=fopen("VIWinter\\faces.bin","rb")){DWORD h[4]={};if(fread(h,4,4,f)==4&&h[0]==0x4543464e&&h[1]==1&&h[2]<20000)for(DWORD i=0;i<h[2];i++){BYTE r[64];if(fread(r,64,1,f)!=1)break;uint64_t k;memcpy(&k,r,8);List l;memcpy(l.data(),r+9,48);lists[k]=l;}fclose(f);}Log("faces: bones of %zu heads known",lists.size());}auto i=lists.find(shape);return i==lists.end()?nullptr:&i->second;}
// where the skin of each bone is, from our own mesh (helper thread)
struct Mid{float c[48][3];bool has[48];};static std::mutex gate;static std::unordered_map<uint64_t,std::shared_ptr<const Mid>> mids;
static void learn(uint64_t shape,const BYTE* v,UINT nv){{std::lock_guard<std::mutex> l(gate);if(mids.count(shape))return;}auto m=std::make_shared<Mid>();memset(m.get(),0,sizeof(Mid));double s[48][4]={};for(UINT i=0;i<nv;i++){const BYTE* q=v+size_t(i)*60;float p[3];memcpy(p,q,12);for(int k=0;k<4;k++)if(q[12+k]&&q[16+k]<48){double* z=s[q[16+k]];for(int a=0;a<3;a++)z[a]+=double(q[12+k])*p[a];z[3]+=q[12+k];}}
 for(int b=0;b<48;b++)if(s[b][3]>0){m->has[b]=true;for(int a=0;a<3;a++)m->c[b][a]=float(s[b][a]/s[b][3]);}std::lock_guard<std::mutex> l(gate);mids[shape]=m;}
// ---- a movement as a screw: 3 numbers turn, 3 numbers way. Times k it is the same movement, only smaller, whatever it turns around
struct M34{float m[12];};
static M34 mul(const M34& a,const M34& b){M34 o;for(int r=0;r<3;r++)for(int c=0;c<4;c++)o.m[4*r+c]=a.m[4*r]*b.m[c]+a.m[4*r+1]*b.m[4+c]+a.m[4*r+2]*b.m[8+c]+(c==3?a.m[4*r+3]:0);return o;}
static bool back(const M34& a,M34& o){for(int r=0;r<3;r++){const float n=a.m[4*r]*a.m[4*r]+a.m[4*r+1]*a.m[4*r+1]+a.m[4*r+2]*a.m[4*r+2];if(!(n>.96f&&n<1.04f))return false;}for(int r=0;r<3;r++){for(int c=0;c<3;c++)o.m[4*r+c]=a.m[4*c+r];o.m[4*r+3]=-(a.m[r]*a.m[3]+a.m[4+r]*a.m[7]+a.m[8+r]*a.m[11]);}return true;}      // turned and moved only, never stretched
static void cross(const float* w,const float* v,float* o){o[0]=w[1]*v[2]-w[2]*v[1];o[1]=w[2]*v[0]-w[0]*v[2];o[2]=w[0]*v[1]-w[1]*v[0];}
static bool screw(const M34& a,float* x,float& turn){const float c=std::max(-1.f,std::min(1.f,(a.m[0]+a.m[5]+a.m[10]-1)*.5f));turn=acosf(c);if(turn>2.4f)return false;const float s=turn>.001f?turn/(2*sinf(turn)):.5f;x[0]=s*(a.m[9]-a.m[6]);x[1]=s*(a.m[2]-a.m[8]);x[2]=s*(a.m[4]-a.m[1]);const float t[3]={a.m[3],a.m[7],a.m[11]};float u[3],w[3];cross(x,t,u);cross(x,u,w);const float g=turn>.02f?(1-turn*sinf(turn)/(2*(1-cosf(turn))))/(turn*turn):1/12.f;for(int i=0;i<3;i++)x[3+i]=t[i]-.5f*u[i]+g*w[i];return true;}
static M34 move(const float* x){const float q=x[0]*x[0]+x[1]*x[1]+x[2]*x[2],n=sqrtf(q),A=n>.01f?sinf(n)/n:1-q/6,B=n>.01f?(1-cosf(n))/q:.5f-q/24,C=n>.01f?(1-A)/q:1/6.f-q/120;M34 o;const float w[3]={x[0],x[1],x[2]};for(int c=0;c<3;c++){const float e[3]={float(c==0),float(c==1),float(c==2)};float u[3],v[3];cross(w,e,u);cross(w,u,v);for(int r=0;r<3;r++)o.m[4*r+c]=e[r]+A*u[r]+B*v[r];}float u[3],v[3];cross(w,x+3,u);cross(w,u,v);for(int r=0;r<3;r++)o.m[4*r+3]=x[3+r]+B*u[r]+C*v[r];return o;}
static float way(const M34& a,const float* c){float s=0;for(int r=0;r<3;r++){const float d=a.m[4*r]*c[0]+a.m[4*r+1]*c[1]+a.m[4*r+2]*c[2]+a.m[4*r+3]-c[r];s+=d*d;}return sqrtf(s);}
// ---- whose face: the same mesh at nearly the same place as in the last pictures
struct Who{uint64_t shape=0;float at[3]={};LONG frame=-9999;double ms=0;bool has[48]={};float x[48][6]={};};static Who whos[24];
static float brow=0;      // of the last head: 1 = its brows are as high or as close together as they go
static int faces=0;static float most[4]={};static double spent=0;      // since the last line: heads, the game's widest jaw and lip, and what is left of them
static Who& who(uint64_t shape,const float* at,bool& fresh){Who* o=&whos[0],*b=nullptr;float best=2.25f;for(auto& w:whos){if(w.shape==shape&&g_presents-w.frame<=30){const float x=w.at[0]-at[0],y=w.at[1]-at[1],z=w.at[2]-at[2],d=x*x+y*y+z*z;if(d<best){best=d;b=&w;}}if(w.frame<o->frame)o=&w;}fresh=!b;if(!b){b=o;*b=Who{};b->shape=shape;}return *b;}
// m: n bones, 12 numbers each, changed in place. ids: the bone of the skeleton. at: where the person stands. kept: the old numbers of the changed ones. Returns which were changed
static uint64_t hold(float* m,const BYTE* ids,int n,const float* at,uint64_t shape,float (*kept)[12]){
 if(!on())return 0;const double t0=nowMs();std::shared_ptr<const Mid> mid;{std::lock_guard<std::mutex> l(gate);auto i=mids.find(shape);if(i==mids.end())return 0;mid=i->second;}
 int h=-1,j=-1;n=std::min(n,48);for(int i=0;i<n;i++){if(ids[i]==HEAD)h=i;if(ids[i]==JAW)j=i;}if(h<0)return 0;M34 mh,ih,mj,ij,nj;memcpy(&mh,m+12*h,48);if(!back(mh,ih))return 0;const bool jaw=j>=0;if(jaw){memcpy(&mj,m+12*j,48);if(!back(mj,ij))return 0;nj=mj;}
 bool fresh;Who& w=who(shape,at,fresh);if(w.frame!=g_presents){const float a=fresh?1.f:1-expf(-float(std::min(500.,std::max(0.,t0-w.ms)))/SMOOTH);w.frame=g_presents;w.ms=t0;memcpy(w.at,at,12);faces++;
  for(int i=0;i<n;i++){w.has[i]=false;if(!ours(ids[i])||below(ids[i])&&!jaw)continue;M34 b;memcpy(&b,m+12*i,48);const M34 rel=mul(below(ids[i])?ij:ih,b);float x[6],turn=0;if(!screw(rel,x,turn))continue;float k=1/(1+turn/TURN);if(i!=j&&mid->has[i]){const float d=way(rel,mid->c[i]);if(d<.08f)most[1]=std::max(most[1],d);k=std::min(k,1/(1+d/WAY));}else if(i==j)most[0]=std::max(most[0],turn);
   for(int e=0;e<6;e++)w.x[i][e]=std::isfinite(x[e])?w.x[i][e]+(x[e]*k-w.x[i][e])*a:0;w.has[i]=true;if(i==j)most[2]=std::max(most[2],sqrtf(w.x[i][0]*w.x[i][0]+w.x[i][1]*w.x[i][1]+w.x[i][2]*w.x[i][2]));else if(mid->has[i])most[3]=std::max(most[3],way(move(w.x[i]),mid->c[i]));}}
 {float ez=0,up=0,in=0;int e=0,c=0;for(int i=0;i<n;i++)if(mid->has[i]&&(ids[i]==22||ids[i]==23||ids[i]==26||ids[i]==27)){ez+=mid->c[i][2];e++;}if(e){ez/=e;for(int i=0;i<n;i++)if(w.has[i]&&i!=j&&!below(ids[i])&&mid->has[i]&&mid->c[i][2]>ez+.008f){const M34 o=move(w.x[i]);const float* q=mid->c[i];up+=o.m[8]*q[0]+o.m[9]*q[1]+o.m[10]*q[2]+o.m[11]-q[2];in+=(o.m[0]*q[0]+o.m[1]*q[1]+o.m[2]*q[2]+o.m[3]-q[0])*(q[0]>0?-1:1);c++;}}brow=c?std::max(-.25f,std::min(1.f,std::max(up/c/.0016f,in/c/.0012f))):0;}
 uint64_t did=0;if(jaw&&w.has[j])nj=mul(mh,move(w.x[j]));for(int i=0;i<n;i++)if(w.has[i]){const M34 o=i==j?nj:mul(below(ids[i])?nj:mh,move(w.x[i]));if(kept)memcpy(kept[i],m+12*i,48);memcpy(m+12*i,&o,48);did|=1ull<<i;}
 spent+=nowMs()-t0;return did;
}
static void report(){static DWORD told=0;if(!faces||GetTickCount()-told<20000)return;told=GetTickCount();static LONG since=0;const int n=std::max<LONG>(1,g_presents-since);since=g_presents;const float g=57.29578f;Log("faces: %.1f held a frame, %.4f ms; the game's widest jaw %.1f degrees, now %.1f; lips and brows %.1f mm, now %.1f",double(faces)/n,spent/n,most[0]*g,most[2]*g,most[1]*1000,most[3]*1000);faces=0;spent=0;memset(most,0,sizeof most);}
}
