// Dents. The game bends a car in its vertex shader: a table of 128 x 128 hangs on every damaged car (vertex texture s0, switched on by b8),
// and each point of the body looks up where it goes by its direction from the car's middle. The same table is read here and bends the
// snow, so a blanket lies in the dent instead of bridging it or sinking into the metal. Off: SnowDents=0 in VIWinter.ini.
namespace Dents {
struct Table{
 UINT serial=0;float R=1,most=0;std::vector<float> raw;      // R: radius of the car (c208); most: the largest shift in metres
 static P whole(float v){const float z=floorf(v/65536),y=floorf((v-z*65536)/256);return {(v-z*65536-y*256-128)/128,(y-128)/128,(z-128)/128};}
 P texel(int i,int j)const{auto at=[](int k){return std::min(127,int(k*1.01f+.001f));};return whole(raw[at(i)+128*at(j)]);}
 // The arithmetic of gta_vehicle_*.fxc, step by step.
 P at(P p)const{
  const float len=p.len(),q=1/(len+1e-5f),x=p.x*q+1e-5f,y=p.y*q+1e-5f,side=.25f*(1-p.z*q)/std::max(1e-9f,sqrtf(x*x+y*y)),u=(x*side+.5f)*126.732674f,v=(y*side+.5f)*126.732674f;
  const int i=std::max(0,std::min(127,int(u))),j=std::max(0,std::min(127,int(v)));const float a=u-i,b=v-j;
  return ((texel(i,j)*(1-a)+texel(i+1,j)*a)*(1-b)+(texel(i,j+1)*(1-a)+texel(i+1,j+1)*a)*b)*(.5f*std::min(1.f,len/R));}
 // Point and normal of a surface that is bent with the metal below it.
 void bend(P& p,P& n)const{
  const P d=at(p);if(n.dot(n)<1e-6f){p=p+d;return;}const P s=(fabsf(n.z)<.8f?P{0,0,1}:P{1,0,0}).cross(n).unit(),t=n.cross(s);const float e=.06f;
  const P s2=s+(at(p+s*e)-d)*(1/e),t2=t+(at(p+t*e)-d)*(1/e),m=s2.cross(t2);p=p+d;if(m.dot(m)>1e-6f&&m.dot(n)>0)n=m.unit()*n.len();}
};
struct Entry{IDirect3DBaseTexture9* t=nullptr;std::shared_ptr<const Table> now;LONG looked=-99999,seen=0;bool no=false;};
struct Seen{P o;int entry;};
static Entry all[48];static Seen cars[64];static int count=0;static LONG scene=-1,lockAt=-1;static int read=0,changes=0;static double worst=0;
static bool copy(Entry& e,float R){
 IDirect3DTexture9* t=nullptr;if(e.t->GetType()!=D3DRTYPE_TEXTURE)return false;t=(IDirect3DTexture9*)e.t;D3DSURFACE_DESC k={};
 if(FAILED(t->GetLevelDesc(0,&k))||k.Width!=128||k.Height!=128||k.Format!=D3DFMT_R32F){static int said=0;if(said++<3)Log("car dents: table is %u x %u, format %u, pool %u: not read",k.Width,k.Height,UINT(k.Format),UINT(k.Pool));return false;}
 D3DLOCKED_RECT r={};if(FAILED(t->LockRect(0,&r,nullptr,D3DLOCK_READONLY|D3DLOCK_NO_DIRTY_UPDATE))||!r.pBits){static int said=0;if(said++<3)Log("car dents: table in pool %u, usage %X cannot be read",UINT(k.Pool),UINT(k.Usage));return false;}
 bool same=e.now&&fabsf(e.now->R-R)<.001f;for(int j=0;same&&j<128;j++)same=!memcmp(&e.now->raw[128*j],(BYTE*)r.pBits+j*r.Pitch,512);
 std::shared_ptr<Table> n;if(!same){n=std::make_shared<Table>();n->R=R;n->raw.resize(128*128);for(int j=0;j<128;j++)memcpy(&n->raw[128*j],(BYTE*)r.pBits+j*r.Pitch,512);}
 t->UnlockRect(0);read++;if(same)return true;
 float m=0;for(float v:n->raw){if(!(v>=0&&v<16777216.f))return false;if(v!=8421504.f){const P d=Table::whole(v);m=std::max(m,d.dot(d));}}
 n->most=.5f*sqrtf(m);const bool was=e.now!=nullptr;if(n->most<.012f){e.now=nullptr;return true;}
 {static UINT made=0;n->serial=++made;}e.now=n;changes++;static int said=0;if(said++<12)Log("car dents: table %p %s, radius %.2f m, largest shift %.2f m, pool %u",(void*)e.t,was?"changed":"found",R,n->most,UINT(k.Pool));return true;
}
// Render thread, once for each body drawn (LivePose::remember has checked that it is a car in the main view). One table is read per frame.
static void note(IDirect3DDevice9* d,P o,float R){
 if(!d||T_dents<.5f||!(R>.5f&&R<20))return;if(scene!=g_presents){scene=g_presents;count=0;}if(count>=64)return;
 BOOL on=FALSE;if(FAILED(d->GetVertexShaderConstantB(8,&on,1))||!on)return;IDirect3DBaseTexture9* t=nullptr;if(FAILED(d->GetTexture(D3DVERTEXTEXTURESAMPLER0,&t))||!t)return;
 int k=-1,old=0;for(int i=0;i<48;i++){if(all[i].t==t){k=i;break;}if(all[i].seen<all[old].seen)old=i;}if(k<0){k=old;all[k]=Entry{};all[k].t=t;}
 Entry& e=all[k];e.seen=scene;if(!e.no&&lockAt!=scene&&scene-e.looked>15){lockAt=scene;e.looked=scene;LARGE_INTEGER a,b,f9;QueryPerformanceFrequency(&f9);QueryPerformanceCounter(&a);if(!copy(e,R)){e.no=true;e.now=nullptr;}QueryPerformanceCounter(&b);worst=std::max(worst,1000.*(b.QuadPart-a.QuadPart)/f9.QuadPart);}
 t->Release();cars[count++]={o,k};
}
static bool missing(P o){return scene!=g_presents||!count||memcmp(&cars[count-1].o,&o,12)!=0;}
// The dents of the car that stands at o. Remix gets its snow before the game draws a car, so there it is last frame's list, and the car has
// moved on since: the nearest one within a metre. Kept by the caller while the car is out of the picture.
static bool of(P o,std::shared_ptr<const Table>& out){
 if(T_dents<.5f){out=nullptr;return true;}
 if(g_presents-scene>1)return false;int best=-1;float near1=1;for(int i=0;i<count;i++){const P d=cars[i].o-o;if(d.dot(d)<near1){near1=d.dot(d);best=i;}}
 if(best<0)return false;out=all[cars[best].entry].now;return true;
}
static void report(){if(read)Log("car dents: %d tables read, %d new shapes, slowest %.2f ms",read,changes,worst);read=changes=0;worst=0;}
}
