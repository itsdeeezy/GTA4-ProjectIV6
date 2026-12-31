// The light round a head, for its single hairs (HairLight.h) and its skin (NpcLit.h) alike. Three parts:
//  World   what the plug-in knows of the light, as REAL light (radiance, not seen brightness): sky above, horizon, ground, sun or strongest lamp, the other lamps. Every number comes from the game:
//          c17 way of the sun, c18 its colour, c37 light from everywhere, c38 light from below (NpcLitShow.h reads them at the game's own light draw), lamps c66 c72-c76 (NpcLitShow::note).
//          The game adds light as seen brightness (finished = colour x sum), so one light alone is worth (all)^2.2 - (all without it)^2.2: then a face is exactly as bright as the game makes it.
//          The one light from everywhere is laid out by direction: above 1.5, horizon .7, from below .9 (1.0 on the average, so nothing gets brighter); c38 goes to the ground, and snow on the
//          ground gives back .75 of what falls on it, of which about 40 % lies in the same sun (streets).
//  Shade   once, when a head and its hairs are loaded (in the background): how much of sky, horizon and ground reaches each hair piece and each corner of the head, through the other hairs and past the head.
//          Two small pictures / one stream. Costs nothing while drawing.
//  KeyMap  for the nearest heads, each frame: the head and its hairs seen from the sun (or the strongest lamp), 512 dots = .75 mm: how far the skin is, where the hair begins, and how many hairs lie in
//          the first 2.5, 6, 14 and 40 mm. So every hair knows how many hairs stand before it, and hairs throw shadow on forehead and cheek.
// Ruler: Blender Cycles, tools/winter/lab/light (truth.py, bench.py). No game address in here.
#pragma once
#include "HairPass.h"
namespace HeadLight {
static float lin(float a){return powf(std::max(0.f,a),2.2f);}
struct World{float up[4]={},side[4]={},down[4]={},key[4]={},dir[4]={0,0,1,0},lampP[2][4]={},lampC[2][4]={};};      // key: real light on a thing that faces it; dir.w 1 sun, 2 lamp, 0 none. lampP from the middle of the head, unit; lampC real light there
struct Raw_{float sun[3],sky[3],low[3],dir[3];bool sunny;int lamps;float at[3][3],c[3][3];bool snowed;};      // as the game has them; at: from the middle of the head to the lamp, c: what of it arrives there (its own formula, without the angle)
constexpr float Above=1.5f,Horizon=.7f,Below=.9f,Snow=.75f;
static World world(const Raw_& g,float snow=1){World w;float s[3],l[3],S[3],low=0;const float len=sqrtf(g.dir[0]*g.dir[0]+g.dir[1]*g.dir[1]+g.dir[2]*g.dir[2])+1e-9f;
 for(int k=0;k<3;k++){s[k]=lin(g.sky[k]);l[k]=lin(g.sky[k]+g.low[k]);S[k]=g.sunny?lin(g.sun[k]+g.sky[k])-s[k]:0;w.up[k]=Above*s[k];w.side[k]=Horizon*s[k];w.down[k]=Below*l[k]+Snow*.4f*snow*S[k]*std::max(0.f,g.dir[2]/len);if(g.snowed)w.down[k]=.80f*l[k];}(void)low;      // snowed: low holds the light of the snow already, as our own pass lays it on people (Bounce.h). Measured against the picture: from the side 16.1 (here 16.1), from below 19.1 (19.5), from above 11.3 (11.3)

 float c[3][3]={};for(int j=0;j<g.lamps&&j<3;j++)for(int k=0;k<3;k++){c[j][k]=lin(g.c[j][k]+g.sky[k])-s[k];w.down[k]+=Snow*.333f*snow*c[j][k];}
 int n=0;if(g.sunny){for(int k=0;k<3;k++){w.key[k]=S[k];w.dir[k]=g.dir[k]/len;}w.dir[3]=1;}for(int j=0;j<g.lamps&&j<3;j++){const float* p=g.at[j];const float q=1/sqrtf(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]+1e-9f);if(!g.sunny&&!j){for(int k=0;k<3;k++){w.key[k]=c[j][k];w.dir[k]=p[k]*q;}w.dir[3]=2;}else if(n<2){for(int k=0;k<3;k++){w.lampP[n][k]=p[k]*q;w.lampC[n][k]=c[j][k];}w.lampP[n][3]=1;n++;}}
 return w;}
// ---- the light in the shaders. Names of the constants are made by the user of this text: SKY(up,side,down)
static const char* const skyText=R"(
 // what of sky, horizon and ground a flat thing with normal height z gets (white = 1), from the exact integrals (tools/winter/lab/light/fit.py)
 float3 skyParts(float z){return max(0,float3(.2105,.3162,.4733)+z*(float3(.3333,.1648,-.4981)+z*float3(.1191,-.1402,.0210)));}
 // the light itself in one direction, soft (hairs and rough skin mirror a wide cone, about 25 degrees). z: height of the direction
 float3 skyLook(float z){const float u=saturate(.37+.565*z),d=smoothstep(.82,-.90,z);return float3(u*u,max(0,1-u*u-d),d);}
 // the same for the mirror of a hair: along the hair it is sharper (13 degrees)
 float3 skyThread(float z){const float u=.5*(z+sqrt(z*z+.026)),d=smoothstep(.42,-.50,z);return float3(u,max(0,1-u-d),d);}
)";
// ---- Shade: rays through a grid of 2.5 mm over head and hairs
struct Shade{std::vector<uint8_t> hair,skin;UINT rows=0;};      // hair: per piece two dots (begin, end) of four bytes: sky, horizon, ground, how open all round. skin: four bytes a corner, the same
namespace Bake {
constexpr float Cell=.0025f;constexpr int Rays=48;
// The hairs of a part are drawn one over the other without a depth test among them: what lies outside has to come last. The depth in the file (A of the colour) says that only for hair that lies on the skin; in a bob the
// inner side of the hanging hair counts as "outside" there, and those dark inner hairs were drawn on top. So: by how far out a piece lies, seen from where its part looks.
// And the parts themselves are made anew by where the pieces LIE (eight ways round), not by where their roots are: only then does "the farthest part first" hold for hair that hangs.
static void outsideLast(Hrs::Ready& r,const float* mid,Shade& sh){      // after run()
 constexpr int Around=8,Nx=48,Ny=24;for(int l=0;l<Hrs::Lists;l++){const uint32_t f=r.first[l],n=r.count[l];if(!n||r.part[l].empty())continue;struct K{uint8_t part;float out;uint32_t i;float d[3],p[3];};std::vector<K> k(n);
  for(uint32_t i=0;i<n;i++){const auto& t=r.i[f+i];K& q=k[i];for(int c=0;c<3;c++)q.p[c]=r.o[c]+(t.r.p[0][c]+3.f*t.r.p[1][c]+3.f*t.r.p[2][c]+t.r.p[3][c])*.125f*r.step;const float up=std::max(0.f,q.p[2]-mid[2]);q.d[0]=q.p[0]-mid[0];q.d[1]=q.p[1]-mid[1];q.d[2]=up;q.out=sqrtf(q.d[0]*q.d[0]+q.d[1]*q.d[1]+up*up)+1e-6f;for(float& c:q.d)c/=q.out;q.i=i;q.part=uint8_t(std::min(Around-1,int((atan2f(q.d[1],q.d[0])/6.2831853f+.5f)*Around)));}
  // how far out: against the middle of all the hair in the same direction (crown and sides are not equally far from the middle)
  {std::vector<float> g(Nx*Ny,0),m(Nx*Ny,0);auto at=[&](const K& q,int& x,int& y,float& a,float& b){const float u=(atan2f(q.d[1],q.d[0])/6.2831853f+.5f)*Nx-.5f,z=q.d[2]>1e-4f?.4f+.6f*asinf(std::min(1.f,q.d[2]))/1.5707963f:std::max(0.f,.4f+(q.p[2]-mid[2])*2),v=z*Ny-.5f;x=int(floorf(u));y=int(floorf(v));a=u-x;b=v-y;};auto id=[&](int x,int y){return std::min(Ny-1,std::max(0,y))*Nx+(x+Nx)%Nx;};
   for(auto& q:k){int x,y;float a,b;at(q,x,y,a,b);for(int j=0;j<4;j++){const float w=(j&1?a:1-a)*(j&2?b:1-b);const int c=id(x+(j&1),y+(j>>1));g[c]+=w*q.out;m[c]+=w;}}for(int t=0;t<3;t++){auto g1=g,m1=m;for(int y=0;y<Ny;y++)for(int x=0;x<Nx;x++){float a=0,b=0;for(int j=-1;j<2;j++)for(int i=-1;i<2;i++){const float w=(2-abs(i))*(2-abs(j));a+=w*g1[id(x+i,y+j)];b+=w*m1[id(x+i,y+j)];}g[y*Nx+x]=a/16;m[y*Nx+x]=b/16;}}
   for(auto& q:k){int x,y;float a,b,s=0,w_=0;at(q,x,y,a,b);for(int j=0;j<4;j++){const float w=(j&1?a:1-a)*(j&2?b:1-b);const int c=id(x+(j&1),y+(j>>1));if(m[c]>1e-6f){s+=w*g[c]/m[c];w_+=w;}}q.out-=w_>0?s/w_:0;const uint8_t* o=&sh.hair[size_t(f+q.i)*8];q.out+=(.06f)*(o[3]+o[7])/255.f;}}
  // two shells: the inner half of each way round and the outer half. The inner ones get a middle near the axis, so HairPass draws far outer, far inner, near inner, near outer: no dark inner hair of one way over the outer hair of the next
  {std::vector<float> all[Around];for(auto& q:k)all[q.part].push_back(q.out);float half[Around]={};for(int a=0;a<Around;a++)if(!all[a].empty()){auto h=all[a].begin()+all[a].size()/2;std::nth_element(all[a].begin(),h,all[a].end());half[a]=*h;}for(auto& q:k)if(q.out>=half[q.part])q.part=uint8_t(q.part+Around);}      // and by how open it lies: at the temples the surface is not smooth
  std::sort(k.begin(),k.end(),[](const K& a,const K& b){return a.part!=b.part?a.part<b.part:a.out<b.out;});std::vector<Hrs::Inst> was(r.i.begin()+f,r.i.begin()+f+n);const std::vector<uint8_t> open(sh.hair.begin()+size_t(f)*8,sh.hair.begin()+size_t(f+n)*8);r.part[l].clear();
  for(uint32_t i=0;i<n;){uint32_t e=i;Hrs::Part p;p.first=f+i;int bone[256]={};while(e<n&&k[e].part==k[i].part){const auto& t=was[k[e].i];r.i[f+e]=t;memcpy(&sh.hair[size_t(f+e)*8],&open[size_t(k[e].i)*8],8);for(int c=0;c<3;c++){p.dir[c]+=k[e].d[c];p.mid[c]+=k[e].p[c]+k[e].d[c]*.05f;}int m=0;for(int c=1;c<4;c++)if(t.w[c]>t.w[m])m=c;bone[t.b[m]]++;e++;}
   p.count=e-i;const float q=1/sqrtf(p.dir[0]*p.dir[0]+p.dir[1]*p.dir[1]+p.dir[2]*p.dir[2]+1e-9f);const float in_=k[i].part<Around?.3f:1.f;for(int c=0;c<3;c++){p.dir[c]*=q;p.mid[c]=p.mid[c]/p.count*in_+mid[c]*(1-in_);}p.cone=1;for(uint32_t j=i;j<e;j++)p.cone=std::min(p.cone,k[j].d[0]*p.dir[0]+k[j].d[1]*p.dir[1]+k[j].d[2]*p.dir[2]);for(int c=1;c<256;c++)if(bone[c]>bone[p.bone])p.bone=uint8_t(c);r.part[l].push_back(p);i=e;}}}
static bool run(const Hrs::Ready& r,const uint8_t* v,uint32_t nv,const uint16_t* ix,uint32_t ni,Shade& o){
 if(!nv||r.i.empty())return false;float lo[3]={9,9,9},hi[3]={-9,-9,-9};auto see=[&](const float* p){for(int k=0;k<3;k++){lo[k]=std::min(lo[k],p[k]);hi[k]=std::max(hi[k],p[k]);}};for(uint32_t i=0;i<nv;i++){float p[3];memcpy(p,v+size_t(i)*60,12);see(p);}
 const uint32_t many=r.count[0];auto point=[&](const Hrs::Inst& t,float s,float* p){const float u=1-s,w[4]={u*u*u,3*u*u*s,3*u*s*s,s*s*s};for(int k=0;k<3;k++){p[k]=r.o[k];for(int j=0;j<4;j++)p[k]+=t.r.p[j][k]*r.step*w[j];}};for(uint32_t i=0;i<many;i++)for(float s:{0.f,.5f,1.f}){float p[3];point(r.i[r.first[0]+i],s,p);see(p);}
 int n[3];for(int k=0;k<3;k++){lo[k]-=Cell*2;n[k]=int((hi[k]-lo[k])/Cell)+3;if(n[k]<1||n[k]>400)return false;}const size_t N=size_t(n[0])*n[1]*n[2];std::vector<float> g(N,0.f);auto id=[&](int x,int y,int z){return (size_t(z)*n[1]+y)*n[0]+x;};
 auto put=[&](const float* p,float a){float f[3];int c[3];for(int k=0;k<3;k++){const float q=(p[k]-lo[k])/Cell-.5f;c[k]=std::max(0,std::min(n[k]-2,int(floorf(q))));f[k]=std::max(0.f,std::min(1.f,q-c[k]));}for(int z=0;z<2;z++)for(int y=0;y<2;y++)for(int x=0;x<2;x++)g[id(c[0]+x,c[1]+y,c[2]+z)]+=a*(x?f[0]:1-f[0])*(y?f[1]:1-f[1])*(z?f[2]:1-f[2]);};
 // hairs: how many a ray of one metre meets = length x thickness / volume x .785 (mean of the sine)
 const float keep=std::max(.02f,r.keep[0]);for(uint32_t i=0;i<many;i++){const auto& t=r.i[r.first[0]+i];const int zone=std::min(5,std::max(0,int(t.r.p[3][3])&7));float a[3],b[3];point(t,0,a);for(int s=1;s<=4;s++){point(t,s*.25f,b);float l=0,m[3];for(int k=0;k<3;k++){l+=(b[k]-a[k])*(b[k]-a[k]);m[k]=(a[k]+b[k])*.5f;}put(m,sqrtf(l)*.002f*r.radius[zone]*.8f*.785f/keep/(Cell*Cell*Cell));memcpy(a,b,12);}}
 constexpr float Solid=1e5f;for(uint32_t i=0;i+2<ni;i+=3){float p[3][3],e=0;for(int k=0;k<3;k++)memcpy(p[k],v+size_t(ix[i+k])*60,12);for(int k=0;k<3;k++)for(int j=0;j<3;j++)e=std::max(e,fabsf(p[k][j]-p[(k+1)%3][j]));const int m=std::min(24,int(e/(Cell*.7f))+1);for(int a=0;a<=m;a++)for(int b=0;a+b<=m;b++){int c[3];for(int k=0;k<3;k++)c[k]=std::max(0,std::min(n[k]-1,int((p[0][k]+(p[1][k]-p[0][k])*a/m+(p[2][k]-p[0][k])*b/m-lo[k])/Cell)));g[id(c[0],c[1],c[2])]=Solid;}}
 float D[Rays][3],W[Rays][3],sum[3]={};for(int i=0;i<Rays;i++){const float z=1-(2*i+1.f)/Rays,q=sqrtf(1-z*z),a=2.399963f*i;D[i][0]=q*cosf(a);D[i][1]=q*sinf(a);D[i][2]=z;const float u=std::max(0.f,z),d=std::max(0.f,std::min(1.f,.25f-6.25f*z));W[i][0]=u;W[i][1]=(1-u)*(1-d);W[i][2]=d;for(int k=0;k<3;k++)sum[k]+=W[i][k];}
 // hairs in front count .55 of a wall: light goes through and round them
 auto through=[&](const float* p,const float* d,float from)->float{float t=0;for(float s=from;s<.075f;s+=Cell*(s<.02f?1.f:1.6f)){int c[3];for(int k=0;k<3;k++){c[k]=int((p[k]+d[k]*s-lo[k])/Cell);if(c[k]<0||c[k]>=n[k])return expf(-t);}const float q=g[id(c[0],c[1],c[2])];if(q>=Solid)return 0;t+=q*Cell*(s<.02f?1.f:1.6f)*.55f;if(t>5)return 0;}return expf(-t);};
 std::vector<uint32_t> done(N,0);std::vector<std::array<uint8_t,4>> val(1);auto cell=[&](int x,int y,int z)->const std::array<uint8_t,4>&{uint32_t& q=done[id(x,y,z)];if(!q){const float p[3]={lo[0]+(x+.5f)*Cell,lo[1]+(y+.5f)*Cell,lo[2]+(z+.5f)*Cell};float a[3]={},all=0;for(int i=0;i<Rays;i++){const float t=through(p,D[i],Cell);all+=t;for(int k=0;k<3;k++)a[k]+=W[i][k]*t;}std::array<uint8_t,4> c;for(int k=0;k<3;k++)c[k]=uint8_t(255*std::min(1.f,a[k]/sum[k])+.5f);c[3]=uint8_t(255*all/Rays+.5f);val.push_back(c);q=uint32_t(val.size()-1);}return val[q];};
 o.rows=UINT((r.i.size()+HairPass::Row-1)/HairPass::Row);o.hair.assign(size_t(o.rows)*HairPass::Row*8,0);
 for(size_t i=0;i<r.i.size();i++)for(int e=0;e<2;e++){float p[3];point(r.i[i],e?1.f:0.f,p);float f[3],s[4]={},sw=0;int c[3];for(int k=0;k<3;k++){const float q=(p[k]-lo[k])/Cell-.5f;c[k]=std::max(0,std::min(n[k]-2,int(floorf(q))));f[k]=std::max(0.f,std::min(1.f,q-c[k]));}
  for(int z=0;z<2;z++)for(int y=0;y<2;y++)for(int x=0;x<2;x++){const float w=(x?f[0]:1-f[0])*(y?f[1]:1-f[1])*(z?f[2]:1-f[2]);if(w<.02f||g[id(c[0]+x,c[1]+y,c[2]+z)]>=Solid)continue;const auto q=cell(c[0]+x,c[1]+y,c[2]+z);if(!q[3])continue;for(int k=0;k<4;k++)s[k]+=w*q[k];sw+=w;}      // 0 = inside the head
  if(sw<=0){int best=-1;for(int z=-1;z<3;z++)for(int y=-1;y<3;y++)for(int x=-1;x<3;x++){const int a=c[0]+x,b=c[1]+y,h=c[2]+z;if(a<0||b<0||h<0||a>=n[0]||b>=n[1]||h>=n[2]||g[id(a,b,h)]>=Solid)continue;const auto q=cell(a,b,h);if(q[3]>best){best=q[3];for(int k=0;k<4;k++)s[k]=q[k];sw=1;}}}      // roots just below the skin
  uint8_t* q=&o.hair[i*8+e*4];for(int k=0;k<4;k++)q[k]=uint8_t(sw>0?s[k]/sw+.5f:0);}
 o.skin.assign(size_t(nv)*4,255);for(uint32_t i=0;i<nv;i++){float p[3],m[3];memcpy(p,v+size_t(i)*60,12);memcpy(m,v+size_t(i)*60+20,12);const float l=1/sqrtf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]+1e-12f);for(int k=0;k<3;k++){m[k]*=l;p[k]+=m[k]*.0012f;}float a[3]={},b[3]={},all=0,al=0;
  for(int j=0;j<Rays;j++){const float c=m[0]*D[j][0]+m[1]*D[j][1]+m[2]*D[j][2];if(c<=.02f)continue;const float t=through(p,D[j],Cell*1.8f/std::max(.35f,c));all+=c*t;al+=c;for(int k=0;k<3;k++){a[k]+=W[j][k]*c*t;b[k]+=W[j][k]*c;}}
  for(int k=0;k<3;k++)o.skin[size_t(i)*4+k]=uint8_t(255*(b[k]>1e-3f?a[k]/b[k]:al>0?all/al:1)+.5f);o.skin[size_t(i)*4+3]=uint8_t(255*(al>0?all/al:1)+.5f);}
 return true;}
}
// the small picture that belongs to a card: what HeadLight::Shade says goes into the left half, the right half is drawn by pieces()
static IDirect3DTexture9* opened(IDirect3DDevice9* mk,const HeadLight::Shade& s){if(!s.rows)return nullptr;IDirect3DTexture9 *b=nullptr;IDirect3DSurface9 *f=nullptr,*to=nullptr;D3DLOCKED_RECT q;bool ok=false;
 if(SUCCEEDED(mk->CreateOffscreenPlainSurface(512,s.rows,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&f,nullptr))&&SUCCEEDED(f->LockRect(&q,nullptr,0))){for(UINT y=0;y<s.rows;y++)for(UINT x=0;x<512;x++){const uint8_t* p=&s.hair[size_t(y)*2048+x*4];BYTE* z=(BYTE*)q.pBits+y*q.Pitch+x*4;z[0]=p[2];z[1]=p[1];z[2]=p[0];z[3]=p[3];}f->UnlockRect();
  const POINT at={0,0};ok=SUCCEEDED(mk->CreateTexture(1024,s.rows,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&b,nullptr))&&SUCCEEDED(b->GetSurfaceLevel(0,&to))&&SUCCEEDED(mk->UpdateSurface(f,nullptr,to,&at));}
 if(to)to->Release();if(f)f->Release();if(!ok&&b){b->Release();b=nullptr;}return b;}
// the head as the light sees it. farPixel stands behind Sun::read
static const char* const farVertex="row_major float4x4 VP:register(c0);float4 A[4]:register(c4);float4 how:register(c8);float4 B[144]:register(c16);"
  "void main(float3 p:POSITION,float4 w:BLENDWEIGHT,float4 b:BLENDINDICES,out float4 o:POSITION,out float z:TEXCOORD0){float3 q=p;if(how.y>.5){o=float4(p.xy,1,1);z=1;return;}[branch]if(how.x>.5){float4 i=floor(b*255+.5)*3;"
  "float4 x=B[i.x]*w.x+B[i.y]*w.y+B[i.z]*w.z+B[i.w]*w.w,y=B[i.x+1]*w.x+B[i.y+1]*w.y+B[i.z+1]*w.z+B[i.w+1]*w.w,k=B[i.x+2]*w.x+B[i.y+2]*w.y+B[i.z+2]*w.z+B[i.w+2]*w.w;q=float3(dot(x,float4(p,1)),dot(y,float4(p,1)),dot(k,float4(p,1)));}"
  "q=A[0].xyz*q.x+A[1].xyz*q.y+A[2].xyz*q.z+A[3].xyz;o=mul(float4(q,1),VP);z=o.z*.50;}";
static const char* const farPixel="float4 o_:register(c0);float4 ax:register(c1);float4 ay:register(c2);float4 L:register(c3);float4 main(float z:TEXCOORD0,float2 px:VPOS):COLOR0{const float2 q=(px+.5)/256-1;return float4(z,sunAt(o_.xyz+ax.xyz*q.x-ay.xyz*q.y,L.xyz).w,0,0);}";
// ---- KeyMap. The hairs are drawn with HairPass.h's own corners; begin() to end() per head. View from the light, no perspective.
constexpr int Dots=512;constexpr float Size=.40f,Deep=.50f;      // metres across and along the light
struct Map{IDirect3DTexture9 *skin=nullptr,*first=nullptr,*layers=nullptr;IDirect3DSurface9 *skinS=nullptr,*firstS=nullptr,*layersS=nullptr,*z=nullptr;float vp[16]={};};
static bool ready(IDirect3DDevice9* mk,Map& m){if(m.layers)return true;auto rt=[&](D3DFORMAT f,IDirect3DTexture9*& t,IDirect3DSurface9*& s){return SUCCEEDED(mk->CreateTexture(Dots,Dots,1,D3DUSAGE_RENDERTARGET,f,D3DPOOL_DEFAULT,&t,nullptr))&&SUCCEEDED(t->GetSurfaceLevel(0,&s));};return rt(D3DFMT_G32R32F,m.skin,m.skinS)&&rt(D3DFMT_R32F,m.first,m.firstS)&&rt(D3DFMT_A16B16G16R16F,m.layers,m.layersS)&&SUCCEEDED(mk->CreateDepthStencilSurface(Dots,Dots,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,TRUE,&m.z,nullptr));}
static void lost(Map& m){for(auto s:{&m.skinS,&m.firstS,&m.layersS,&m.z}){if(*s)(*s)->Release();*s=nullptr;}for(auto t:{&m.skin,&m.first,&m.layers}){if(*t)(*t)->Release();*t=nullptr;}}
// where the light looks: rows for a row vector, x y in -1..1, z = .5 + metres along the light / Deep
static void aim(Map& m,const float* mid,const float* L,bool half=false){      // half: only the upper left quarter of the picture is used, for heads further off
 float X[3]={L[1],-L[0],0};float l=sqrtf(X[0]*X[0]+X[1]*X[1]);if(l<.05f){X[0]=1;X[1]=0;l=1;}X[0]/=l;X[1]/=l;const float Y[3]={L[1]*X[2]-L[2]*X[1],L[2]*X[0]-L[0]*X[2],L[0]*X[1]-L[1]*X[0]};
 for(int k=0;k<3;k++){m.vp[k*4]=X[k]*2/Size;m.vp[k*4+1]=Y[k]*2/Size;m.vp[k*4+2]=-L[k]/Deep;m.vp[k*4+3]=0;}for(int c=0;c<3;c++)m.vp[12+c]=-(mid[0]*m.vp[c]+mid[1]*m.vp[4+c]+mid[2]*m.vp[8+c])+(c==2?.5f:0);m.vp[15]=1;if(half)for(int r=0;r<4;r++){m.vp[r*4]=m.vp[r*4]*.5f-(r==3?.5f:0);m.vp[r*4+1]=m.vp[r*4+1]*.5f+(r==3?.5f:0);}}
// for the shaders that ask it: hairsBefore(p) = how many hairs stand between p and the light, skinFree(p) = does the light pass the head (and what the game's own shadow picture says of houses and people)
static const char* const askText=R"(
 float2 keyAt(float3 p,out float z){float4 q=mul(float4(p,1),KVP);z=q.z*.50;return q.xy*float2(.5,-.5)+.5+.5/512;}
 float hairsBefore(float2 u,float z){float s=0;[unroll]for(int i=0;i<4;i++){const float2 o=u+float2(i%2?.35:-.35,i<2?.35:-.35)*float2(i%3?1:.6,1)/512;const float d=(z-tex2Dlod(KFirst,float4(o,0,0)).r)*1000;const float4 n=tex2Dlod(KLayers,float4(o,0,0));s+=dot(n,saturate(float4(d/2.5,(d-2.5)/3.5,(d-6)/8,(d-14)/26)));}return s*.25;}
 // the same for skin: a disc of 2 mm. Hairs in front of it stand 1 to 3 cm away, their shadow is never sharp, and single dots of the picture would shine through as dashes
 float hairsSoft(float2 u,float z){static const float2 T[8]={float2(.9,.2),float2(-.3,.9),float2(-.95,-.1),float2(.2,-.95),float2(2.1,1.7),float2(-1.8,2.0),float2(-2.1,-1.6),float2(1.7,-2.1)};float s=0;[unroll]for(int i=0;i<8;i++){const float2 o=u+T[i]/512;const float d=(z-tex2Dlod(KFirst,float4(o,0,0)).r)*1000;const float4 n=tex2Dlod(KLayers,float4(o,0,0));s+=exp(-1.15*dot(n,saturate(float4(d/2.5,(d-2.5)/3.5,(d-6)/8,(d-14)/26))));}return -log(max(s*.125,.004))/1.15;}
 float skinFree(float2 u,float z,float slack,float wide){float s=0;[unroll]for(int i=0;i<4;i++){const float2 o=u+float2(i%2?1:-1,i<2?1:-1)*float2(i%3?1:.5,i%3?.5:1)*wide/512;const float2 q=tex2Dlod(KSkin,float4(o,0,0)).rg;s+=smoothstep(slack*1.6,slack*.6,z-q.r)*q.g;}return s*.25;}
)";
}
