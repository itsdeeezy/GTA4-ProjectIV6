// Falling snow, blizzard and snow haze.
// Weather comes from record 14 of the winter packet: a = wind (m/s), b = travel, w = camera fov, h = blizzard 0..1,
// alpha = gust 0..1, meta = snowfall rate (1 = normal, 3.6 in a full blizzard), last = snow haze 0..1.
// FusionFix: one static buffer of seeds; the vertex shader does all the motion. Remix: the near box is built here from the
// same rules (so every flake flutters and stays out from under roofs), farther snow is a few static clouds of flakes that
// are only moved. Haze: a depth pass on FusionFix, the volume of the ray tracer under Remix.
namespace Storm {
struct State{P wind={};float bliz=0,gust=0,rate=1,haze=0,fov=0,cloud=1;bool own=false,on=false;};      // cloud: 0 weak sun through light snow .. 1 closed sky; own: the game keeps its weather
static State w;
static float skyShut(){return w.own?1.f:std::max(w.cloud,sat(w.bliz*3));}
static P camVel={};static float dt=0,clock=0;
static double off[8][3]={};                                   // how far each of the 8 drag classes has travelled, metres
static double sheet[2]={};                                    // and the banks of a blizzard
static float drag(int i){return .70f+.045f*i;}
static float fall(int i){return .55f+.115f*i;}
static P speed(int i){return {w.wind.x*drag(i),w.wind.y*drag(i),-fall(i)*(1+.35f*w.bliz)};}
// sine to a thousandth, ten times as quick as the library's
static constexpr float quarter=1.5707963f;
static float wave(float x){x*=.15915494f;x-=float(int(x+(x<0?-.5f:.5f)));const float y=x*(8-16*fabsf(x));return y*(.775f+.225f*fabsf(y));}
static float cosine(float x){return wave(x+quarter);}
static P sway(float time,float a,float b){                    // m around the straight path
 float ph=time*(1.1f+2.1f*a)+40*b;return {.085f*wave(ph)+.04f*wave(2.3f*ph+a*6),.085f*wave(ph*.93f+b*5+quarter),.03f*wave(1.7f*ph)};
}
static void glows();
static void begin(){
 static P cam={};static float last=-1;State s;
 for(int i=0;i<n;i++)if(f.list[i].k==14){auto& r=f.list[i];s.wind=r.a;s.fov=r.w;s.bliz=r.h>=1?0:sat(r.h);s.gust=sat(r.alpha);s.rate=std::max(0.f,r.meta);const int sky=int(r.last*.5f);s.haze=sat(r.last-2*sky);s.own=sky>200;s.cloud=s.own?1:sat(sky/200.f);s.on=true;break;}
 if(!s.on)s.wind={f.wind,0,0};
 w=s;dt=last<0?0:f.time-last;last=f.time;if(fabsf(dt)>.25f)dt=0;clock=fmodf(f.time,3600.f);
 glows();for(int i=0;i<8;i++){P v=speed(i);off[i][0]+=v.x*dt;off[i][1]+=v.y*dt;off[i][2]+=v.z*dt;}
 sheet[0]+=w.wind.x*.8f*dt;sheet[1]+=w.wind.y*.8f*dt;
 P step=f.cam-cam;cam=f.cam;
 if(dt>.001f){P v=step*(1/dt);if(v.dot(v)<6400)camVel=camVel+(v-camVel)*.35f;else camVel={};}
}
// ---- where a roof is overhead: 128 x 128 m around the camera, from roofs.bin (tools/winter/bakeRoofs.py): how high the top of every awning,
// bridge, elevated track, forecourt and tunnel lies, and how far in from its open edge a spot is. A thread of its own reads the file and lays
// out the square; drawing only looks things up. Wind carries flakes one to two metres in, farther on the windward side. ----
struct Shelter{
 static constexpr int N=128,wide=165,tall=107;                  // cells of 1 m; tiles of 32 m in the file
 struct Grid{short lid[N][N];BYTE c[N][N];short top[16][16],deep[16][16],low[16][16];int x=1<<20,y=0;};      // lid: quarter metres; c: 255 = no flake gets there; top: highest lid of each 8 m, deep: of roofs wider than 5 m; low: under this height none of the 8 m sees the sky
 struct Tile{int id=-1;UINT used=0;BYTE lid[32][32],in[32][32];};
 Grid grid[2];Grid* g=grid;Tile tiles[36];std::vector<short> where,base;FILE* file=nullptr;UINT first=0,tick=0;
 volatile LONG state=0;HANDLE bell=nullptr;int wx=0,wy=0;P wind={},asked={};bool ready=false,dirty=false;DWORD at=0;float overhead=0,sky=0;bool stale=false;      // state 0 idle, 1 asked, 2 laid out
 const Tile* tile(int tx,int ty){
  if(unsigned(tx)>=unsigned(wide)||unsigned(ty)>=unsigned(tall))return nullptr;const int id=tx+ty*wide;if(!where[id])return nullptr;
  Tile* old=tiles;for(auto& t:tiles){if(t.id==id){t.used=++tick;return &t;}if(t.used<old->used)old=&t;}
  old->id=-1;if(fseek(file,long(first+(where[id]-1)*2048),SEEK_SET)||fread(old->lid,1,1024,file)!=1024||fread(old->in,1,1024,file)!=1024)return nullptr;
  old->id=id;old->used=++tick;return old;
 }
 void open1(){
  where.assign(wide*tall,0);base.assign(wide*tall,0);file=open("roofs.bin");char id[4];UINT many=0;
  if(file&&fread(id,1,4,file)==4&&!memcmp(id,"IVR1",4)&&fread(&many,4,1,file)==1&&many<=UINT(wide*tall)){
   for(UINT i=0;i<many;i++){short q[4];if(fread(q,2,4,file)!=4)break;if(unsigned(q[0])<unsigned(wide)&&unsigned(q[1])<unsigned(tall)){where[q[0]+q[1]*wide]=short(i+1);base[q[0]+q[1]*wide]=q[2];}}
   first=8+8*many;Log("winter roofs: %u tiles",many);
  }else{if(file){fclose(file);file=nullptr;}Log("winter roofs.bin missing: only the ground survey tells what is covered");}
 }
 void lay(Grid& o){
  const float blow=wind.len(),reach=std::min(1.2f,.16f*blow),broad=1/std::min(2.1f,1.3f+.09f*blow);const P to=wind*(1/std::max(.1f,blow));const int ux=int(floorf(.5f-1.5f*to.x)),uy=int(floorf(.5f-1.5f*to.y));
  o.x=wx;o.y=wy;for(auto& r:o.top)for(short& v:r)v=-32768;memcpy(o.deep,o.top,sizeof o.top);for(auto& r:o.low)for(short& v:r)v=32767;
  for(int j=0;j<N;j++)for(int i=0;i<N;i++){
   short lid=-32768;BYTE c=0;const int X=wx+i+2320,Y=wy+j+1200;
   if(!file){float z;if(Snow::Land::under(wx+i+.5f,wy+j+.5f,z)){lid=short((z+4.4f)*4);c=255;}}
   else{
    static const Tile* t=nullptr;static int tx=-1,ty=-1;if((i&31)==0||(X&31)==0||t==nullptr||tx!=X>>5||ty!=Y>>5){tx=X>>5;ty=Y>>5;t=X<0||Y<0?nullptr:tile(tx,ty);}
    if(!t){lid=-10;c=255;}                                     // nothing of the kind near: only what lies under the sea is covered (road tunnels)
    else if(const BYTE h=t->lid[Y&31][X&31]){
     float in=t->in[Y&31][X&31]*.1f;const int a=X+ux,b=Y+uy;     // the cell on the side the wind comes from: nearer to the edge there = flakes get farther in
     if(a>=0&&b>=0){const Tile* w=t;if(a>>5!=tx||b>>5!=ty){w=tile(a>>5,b>>5);t=tile(tx,ty);}const bool roof=w&&w->lid[b&31][a&31];in=roof?in+(w->in[b&31][a&31]*.1f-in)*reach*.67f:std::max(0.f,in-reach*.5f);}
     lid=short(std::min(32000,base[tx+ty*wide]+h));const float k=sat((in-.25f)*broad);c=BYTE(255*k*k*(3-2*k));
     if(c>8)o.top[j>>3][i>>3]=std::max(o.top[j>>3][i>>3],lid);if(t->in[Y&31][X&31]>25)o.deep[j>>3][i>>3]=std::max(o.deep[j>>3][i>>3],lid);
    }
   }
   o.lid[j][i]=lid;o.c[j][i]=c;o.low[j>>3][i>>3]=std::min(o.low[j>>3][i>>3],c>200?lid:short(-32768));if(!file&&c)o.deep[j>>3][i>>3]=o.top[j>>3][i>>3]=std::max(o.top[j>>3][i>>3],lid);
  }
 }
 void (*also)()=nullptr;                                       // more work for this thread: Mask below
 static DWORD WINAPI work(void* p){Short::guard("roofs over the flakes",[p]{Shelter& s=*(Shelter*)p;s.open1();for(;;)try{WaitForSingleObject(s.bell,INFINITE);if(s.state==1){s.lay(s.grid[s.g==s.grid]);InterlockedExchange(&s.state,2);}if(s.also)s.also();}catch(const std::bad_alloc&){Short::hit("roofs over the flakes");if(s.state==1)InterlockedExchange(&s.state,0);SetEvent(s.bell);}});return 0;}
 void update(P blow){
  if(!bell){bell=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE h=CreateThread(nullptr,65536,work,this,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);if(h){SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);CloseHandle(h);}}
  // A timed-out request can finish between frames, with no further camera motion.
  const bool retry=T_roofretry>.5f;
  bool arrived=false;
  if(state==2){arrived=retry&&(stale||!ready);g=&grid[g==grid];ready=dirty=true;at=GetTickCount();InterlockedExchange(&state,0);}
  static P from={};const P leap=f.cam-from;from=f.cam;bool fresh1=false;stale=false;
  if(ready&&bell&&T_camroom>.5f&&(fabsf(f.cam.x-g->x-N/2)>24||fabsf(f.cam.y-g->y-N/2)>24)){      // a cut to another place: this picture waits for its own roofs, a few ms, instead of using those of the last one
   const double t=nowMs();
   auto done=[&]{const double start=retry?t:nowMs();while(state==1&&nowMs()-start<30)Sleep(0);if(state!=2)return false;g=&grid[g==grid];dirty=true;at=GetTickCount();InterlockedExchange(&state,0);return true;};
   if(state&&done()&&retry)fresh1=g->x==8*int(floorf(f.cam.x/8+.5f))-N/2&&g->y==8*int(floorf(f.cam.y/8+.5f))-N/2;
   if(!fresh1&&state==0){wx=8*int(floorf(f.cam.x/8+.5f))-N/2;wy=8*int(floorf(f.cam.y/8+.5f))-N/2;wind=asked=blow;InterlockedExchange(&state,1);SetEvent(bell);fresh1=done();}
   stale=!fresh1;static int said=0;if(said++<20)Log("winter roofs: cut of %.0f m, %s after %.1f ms",leap.len(),fresh1?"laid out":"not ready, no flakes yet",nowMs()-t);
  }
  const int cx=8*int(floorf(f.cam.x/8+.5f))-N/2,cy=8*int(floorf(f.cam.y/8+.5f))-N/2;
  if(state==0&&(!ready||cx!=g->x||cy!=g->y||((blow-asked).len()>1.5f&&GetTickCount()-at>2500))){wx=cx;wy=cy;wind=asked=blow;InterlockedExchange(&state,1);SetEvent(bell);}
  static int turn=0;static float sum=0;static bool set=false;
  if(T_camroom>.5f&&(fresh1||arrived||leap.dot(leap)>25)){sum=0;for(int k=0;k<16;k++)sum+=cover(f.cam+P{cosf(k*2.4f),sinf(k*2.4f),0}*(2.5f*sqrtf(float(k))));overhead=sum/16;set=ready;turn=0;}
  const int k=turn++&15;if(k==0)sum=0;       // how much of the sky within 10 m is roof: a spot a frame
  sum+=cover(f.cam+P{cosf(k*2.4f),sinf(k*2.4f),0}*(2.5f*sqrtf(float(k))));if(k==15){const float v=sum/16;overhead=set?overhead+(v-overhead)*.5f:v;set=ready;}
  sky=0;if(ready&&overhead>.6f){                                  // metres to the nearest spot where snow comes down at the height of the eyes, at most 56
   sky=56;const float z=f.cam.z*4+2;for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(g->low[y][x]<z){const float a=std::max(0.f,fabsf(g->x+8*x+4-f.cam.x)-4),b=std::max(0.f,fabsf(g->y+8*y+4-f.cam.y)-4);sky=std::min(sky,sqrtf(a*a+b*b));}}
 }
 float cover(P p)const{const int i=int(floorf(p.x))-g->x,j=int(floorf(p.y))-g->y;return ready&&unsigned(i)<unsigned(N)&&unsigned(j)<unsigned(N)&&p.z*4<g->lid[j][i]?g->c[j][i]*(1/255.f):0;}
 bool hidden(P p,float q)const{return cover(p)>q;}             // q: 0..1, a number of the flake's own, so they thin out towards the inside
 // Is there a roof in this box that matters to the eye? By squares of 8 m: every awning within 14 m of the camera, broad roofs within 34 m.
 bool touches(P a,P b)const{
  if(!ready)return false;const int m=overhead>.5f?0:3;            // in a tunnel all of it
  const int x0=std::max(m,(int(floorf(a.x))-g->x)>>3),x1=std::min(15-m,(int(floorf(b.x))-g->x)>>3),y0=std::max(m,(int(floorf(a.y))-g->y)>>3),y1=std::min(15-m,(int(floorf(b.y))-g->y)>>3);const float z=a.z*4;
  for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++)if((x>5&&x<10&&y>5&&y<10?g->top:g->deep)[y][x]>z)return true;return false;}
 int over(P a,P b)const{                                       // 0 open sky, 1 partly, 2 all of the box lies under a roof
  if(!touches(a,b))return 0;const int x0=int(floorf(a.x))-g->x,x1=int(floorf(b.x))-g->x,y0=int(floorf(a.y))-g->y,y1=int(floorf(b.y))-g->y;bool some=false,all=true;
  for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){const bool in=unsigned(x)<unsigned(N)&&unsigned(y)<unsigned(N);const int l=in?g->lid[y][x]:-32768,c=in?g->c[y][x]:0;some|=c>20&&l>a.z*4;all&=c>240&&l>=b.z*4;if(some&&!all)return 1;}
  return all?2:some;}
};
static Shelter roofs;
// ---- inside of cars: under the roof and behind the glass (record 22 carries half width, half length and roof height) ----
struct Cabin{P at,a,b,z;float wide,front,back,top;
 bool holds(P p)const{const P d=p-at;const float h=top-d.dot(z),y=d.dot(b);return h>0&&h<1.5f&&fabsf(d.dot(a))<wide&&y<front+std::min(1.5f*h,.95f)&&y>-back-std::min(1.2f*h,.80f);}};
static Cabin cabins[3];static int nc=0;static bool inside=false;       // inside: the camera sits in one of them
static void cars(){
 nc=0;float far2[3];
 for(int i=0;i+2<n;i++)if(f.list[i].k==8&&f.list[i+2].k==22){
  const Record &r=f.list[i],&m=f.list[i+2];const P d=r.a-f.cam;const float dd=d.dot(d);if(dd>196||m.alpha<.62f||m.last<.3f)continue;      // bikes have none
  int k=nc;if(nc==3){k=0;for(int j=1;j<3;j++)if(far2[j]>far2[k])k=j;if(far2[k]<=dd)continue;}else nc++;
  const P y={r.alpha,r.meta,r.last};const float tall=sat((m.last-.95f)*3);far2[k]=dd;
  cabins[k]={r.a,r.b,y,r.b.cross(y).unit(),m.alpha*.94f,m.meta*(.12f+.40f*tall),m.meta*(.42f+.48f*tall),m.last-.02f};
 }
 inside=false;for(int i=0;i<nc;i++)inside|=cabins[i].holds(f.cam);
}
static bool dry(P p,float q){if(roofs.hidden(p,q))return true;for(int i=0;i<nc;i++)if(cabins[i].holds(p))return true;return false;}
// ---- eddies: neighbouring flakes are carried the same way, so the snow swirls instead of falling in straight lines ----
static float whirl(){return .20f+.38f*w.gust+.24f*w.bliz;}
static P eddy(P p,float t,float A,P& v){
 const float a=.55f*p.y+.8f*t+1.3f*wave(.37f*p.z),b=1.3f*p.z-1.1f*t+.54f*p.x,c=.50f*p.x-.7f*t+1.7f*wave(.41f*p.z),e=1.1f*p.z+1.3f*t+.42f*p.y,g=.6f*p.x+.5f*p.y+1.2f*t;
 auto cw=[](float x){return wave(x+quarter);};v=P{.8f*cw(a)-.55f*cw(b),-.7f*cw(c)+.65f*cw(e),.42f*cw(g)}*A;return P{wave(a)+.5f*wave(b),wave(c)+.5f*wave(e),.35f*wave(g)}*A;
}
// ---- light: decorated street lamps and headlights near the camera (relative to it) ----
struct Glow{P p,d;};static Glow lamps[12];static int nl=0;static Glow beams[4];static P rear[4],lampOffset[4];static int nb=0;
struct Spot{P p;float reach;};
// GTA IV 1.2.0.59's list of this frame's lights (see VIMinimap's neon tubes for the layout). Read only, and only what shines down.
static int gameLamps(Spot* out,int room){
 static int state=0;static DWORD *list=nullptr,*count=nullptr;if(state<0)return 0;int m=0;
 __try{
  if(!state){
   state=-1;const BYTE* a=(const BYTE*)VA(0xABECED);const BYTE* b=(const BYTE*)VA(0xABED16);
   if(!(a[0]==0x89&&a[1]==0x35&&a[6]==0x8B&&a[7]==0x49&&b[0]==0x89&&b[1]==0x15&&b[6]==0xA3))return 0;
   list=*(DWORD**)(a+2);count=*(DWORD**)(b+2);state=1;
  }
  const BYTE* L=(const BYTE*)(uintptr_t)*list;const DWORD all=*count;if(!L||all>4096)return 0;
  for(DWORD i=0;i<all&&m<room;i++){
   const float* q=(const float*)(L+i*0x80);if(((const int*)q)[17]!=2||q[2]>-.75f||q[21]<7||q[16]<=.5f)continue;
   const float x=q[8]-f.cam.x,y=q[9]-f.cam.y,z=q[10]-f.cam.z;if(x*x+y*y+z*z>45*45||x*f.dir.x+y*f.dir.y+z*f.dir.z<-6)continue;
   out[m].p.x=x;out[m].p.y=y;out[m].p.z=z;out[m++].reach=q[21];
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){state=-1;return 0;}
 return m;
}
static void lights(){
 nl=nb=0;if(f.night<.02f)return;
 static const int wreath=ids.count("wreath")?ids["wreath"]:-1,star=ids.count("flake")?ids["flake"]:-1;
 int x0=int(floorf(f.cam.x/48)),y0=int(floorf(f.cam.y/48));float far2[12];
 for(int x=x0-1;x<=x0+1;x++)for(int y=y0-1;y<=y0+1;y++){
  auto it=bins.find(bin(x,y));if(it==bins.end())continue;
  for(auto i:it->second){
   const auto& a=anchors[i];if(a.id!=wreath&&a.id!=star)continue;
   P d=a.at-f.cam;float dd=d.dot(d);if(dd>2500||d.dot(f.dir)<-6)continue;
   int k=nl;if(nl==12){k=0;for(int j=1;j<12;j++)if(far2[j]>far2[k])k=j;if(far2[k]<=dd)continue;}else nl++;
   far2[k]=dd;lamps[k]={d+P{0,0,2.85f},{0,0,-1}};
  }
 }
 Spot found[64];const int m=gameLamps(found,64);
 for(int i=0;i<m;i++){
  const float dd=found[i].p.dot(found[i].p);bool twin=false;for(int j=0;j<nl;j++){P q=lamps[j].p-found[i].p;twin|=q.x*q.x+q.y*q.y<4;}if(twin)continue;
  int k=nl;if(nl==12){k=0;for(int j=1;j<12;j++)if(far2[j]>far2[k])k=j;if(far2[k]<=dd)continue;}else nl++;
  far2[k]=dd;lamps[k]={found[i].p,{0,0,-1}};
 }
 for(int i=0;i+2<n&&nb<4;i++)if(f.list[i].k==8&&f.list[i+2].k==22){
  auto& r=f.list[i];P y={r.alpha,r.meta,r.last},d=r.a-f.cam;if(d.dot(d)>2500)continue;
  if(f.list[i+2].a.dot(f.list[i+2].a)<.2f&&f.list[i+2].h<.5f)continue;                 // parked: lights off
  const float half=std::max(1.5f,f.list[i+2].meta);
  rear[nb]=d-y*(half-.08f)+P{0,0,.18f};
  lampOffset[nb]=r.b*(.76f*std::max(.60f,f.list[i+2].alpha));
  beams[nb++]={d+y*(half-.15f)+P{0,0,.10f},(y+P{0,0,-.028f}).unit()};
 }
}
static float lit(P r){
 float a=0;
 for(int i=0;i<nl;i++){P v=lamps[i].p-r;if(v.z<-.1f||v.z>9)continue;a=std::max(a,sat(1-(v.x*v.x+v.y*v.y)/(.5f+.42f*v.z*v.z))/(1+.035f*v.z*v.z));}
 for(int i=0;i<nb;i++){P v=r-beams[i].p;float t=v.dot(beams[i].d);if(t<0||t>24)continue;a=std::max(a,1.3f*sat(1-(v.dot(v)-t*t)/(.2f+.05f*t*t))/(1+.012f*t*t));}
 return a*f.night;
}
struct Layer{float box,scale;};
static const Layer layer[3]={{15.f,1.15f},{38.f,2.5f},{96.f,6.0f}};
static float amount(int l){return std::min(3.2f,f.fall*f.detail*std::min(w.rate,3.6f)*(l==0?.78f:l==1?.90f:.84f));}      // in buffers of 8192
static float radius(float u){float a=.0030f+.0080f*u*u*sqrtf(u);return u>.93f?a+.0040f+.08f*(u-.93f):a;}     // m
static int cellOf(float u,float v){return u<.42f?(v<.55f?14:v<.8f?7:15):v<.05f?int(v*79):8+int((v-.05f)/.95f*5.99f);}
static float hashf(UINT k){return hash(k*2654435761u+977);}
static std::vector<Vtx> powder,grains,glints;                        // Spray.h: soft puffs, and grains on the flake atlas; 4 corners each. glints: grains in the light of a lamp
static void corner(std::vector<Vtx>& b,P p,P x,P y,int cell,DWORD c){
 const float u=(cell&3)*.25f,v=(cell>>2)*.25f;
 b.push_back({p-x-y,c,u+.004f,v+.004f});b.push_back({p+x-y,c,u+.246f,v+.004f});b.push_back({p+x+y,c,u+.246f,v+.246f});b.push_back({p-x+y,c,u+.004f,v+.246f});
}
// ---- the light of powder in the air ----
// shade: how much of the light of the sky gets to it, 1 on the upper side. lamp: what lamps add, in their own colour.
// FusionFix measures the sky and the picture around it (PS_PUFF); the vertex carries both parts, below and above one half.
// The ray tracer lights such a cloud with lamps only: its store of light for the air has no sky in it, and powder that gave no
// light of its own stood in the street like black smoke. So the light of the sky is given to it here, by the same measure as the flakes'.
static float skyGlow=1,lampGlow=0,glowTop=1;
static void glows(){skyGlow=T_pglow*(1-f.night)+T_pglown*f.night;lampGlow=T_plamp*f.night;glowTop=std::max(.02f,skyGlow+lampGlow);}
static DWORD dress(float shade,P lamp,float a){
 a=sat(a);
 // Cards that count as particles are mixed by Remix with their cover once more (weighted transparency: the glow of all of them, averaged by cover, times
 // four, times what they hide together). So the colour is the light alone, without the cover. With the cover in it thin powder came out as grey
 // smoke over snow and thick powder as shining lumps (Snow1081, 79 s and 90 s). A glow of a quarter of the snow's brightness looks like snow.
 if(g_rx){const float s=1/glowTop;auto q=[&](float l){return powf(sat((skyGlow*shade+lampGlow*l)*s),1/2.2f);};return col(q(lamp.x),q(lamp.y)*.995f,q(lamp.z)*1.01f,a);}
 return col(.5f*(shade+lamp.x),.5f*(shade+lamp.y),.5f*(shade+lamp.z),a);
}
static P lampAt(P);
static DWORD dusty(float a){return dress(.95f,{0,0,0},a);}
static void soft(std::vector<Vtx>& b,P p,P x,P y,UINT kind,DWORD c){
 const float u=.5f*(kind&1),v=.5f*((kind>>1)&1);
 b.push_back({p-x-y,c,u+.008f,v+.008f});b.push_back({p+x-y,c,u+.492f,v+.008f});b.push_back({p+x+y,c,u+.492f,v+.492f});b.push_back({p-x+y,c,u+.008f,v+.492f});
}
// Snow haze, after four photos of New York in snow. How much of a wall is left at distance x is exp(-(x*thick)^bend): clear to 40 m,
// half at 100 m, a trace at 225 m in ordinary snowfall; in a blizzard half at 60 m and gone by 150.
static float bend(){return 1.7f-.42f*w.bliz;}
// 1 = as before. With our own sky and ClearDistance on: what is left of the haze of calm weather. That sky has an air of its own, and this one on top of it painted
// far towers flat white. A blizzard keeps all of it.
static std::atomic<float> airLeft{1.f};
static float density(float gust){
 const float h=w.haze*T_fog;if(h<=0)return 0;
 // By day the air of the white day hid too much: far fronts stood at 134 where they are 89 under RTX, the avenue looked milky (Snow1357). A snowstorm and the night keep theirs.
 const float calm=(1-T_wclear*Daylight::white*(1-f.night))*.0081f*(.50f+.50f*std::min(1.5f,f.fall))*(.20f+.80f*std::min(1.25f,w.rate)),      // light snow, clearer air
  peak=.0139f*(.84f+.32f*gust);
 return powf(h,.6f)*(calm*(airLeft*(airLeft<1?1-.6f*f.night:1)+(1-airLeft)*sat(w.bliz*2))+(peak-calm)*w.bliz);
}
static float density(){return density(w.gust);}
static P sprayWind(){return w.on?w.wind:P{f.wind*4,0,0};}
// What the lamps around give a cloud at r (from the camera): street lamps their cone, headlights theirs, white where one looks towards
// them, and tail lamps a little red on what is right behind them.
static P lampAt(P r){
 P c={0,0,0};if(f.night<.02f)return c;
 for(int i=0;i<nl;i++){const P v=lamps[i].p-r;if(v.z<-.1f||v.z>9)continue;const float a=sat(1-(v.x*v.x+v.y*v.y)/(.6f+.55f*v.z*v.z))/(1+.035f*v.z*v.z);c=c+P{1.f,.80f,.52f}*a;}
 const P view=r*(1/std::max(.3f,r.len()));
 for(int i=0;i<nb;i++){
  const P b=r-beams[i].p;const float t=b.dot(beams[i].d);
  if(t>-.2f&&t<26){const float wide=.35f+.055f*t*t,a=wide/(wide+std::max(0.f,b.dot(b)-t*t))/(1+.012f*t*t)*sat(t*2+.4f),toward=sat(-view.dot(beams[i].d));c=c+P{1.f,.97f,.90f}*(a*(.55f+.75f*toward*toward));}
  const P q=r-rear[i];const float d2=q.dot(q);if(d2<1.7f){const float a=.16f*(1-d2*(1/1.7f));c=c+P{1.f,.30f,.22f}*a;}
 }
 return c*f.night;
}
static void cloud(std::vector<Vtx>& out,P p,P x,P y,UINT kind,float a,float shade){
 const P r=p-f.cam;
 const float edge=r.dot(f.dir)-fabsf(x.dot(f.dir))-fabsf(y.dot(f.dir));
 a*=Snow::smooth((edge-.38f)*1.55f);
 if(a<.005f)return;
 // The gradient stays the same on both triangles of the picture.
 const P sun=Sun::towards*(.10f*(1-f.night)*(1-.65f*w.cloud))+P{0,0,.055f};
 const float gx=sun.dot(x)/std::max(x.len(),.01f),gy=sun.dot(y)/std::max(y.len(),.01f);
 const P l=lampAt(r);P lx={},ly={};
 if(l.x>.02f){lx=(lampAt(r+x*.6f)-l)*1.4f;ly=(lampAt(r+y*.6f)-l)*1.4f;const float k=std::min(1.f,.8f*l.x/(.001f+fabsf(lx.x)+fabsf(ly.x)));lx=lx*k;ly=ly*k;}
 const float u=.5f*(kind&1),v=.5f*((kind>>1)&1);
 out.push_back({p-x-y,dress(shade-gx-gy,l-lx-ly,a),u+.008f,v+.008f});
 out.push_back({p+x-y,dress(shade+gx-gy,l+lx-ly,a),u+.492f,v+.008f});
 out.push_back({p+x+y,dress(shade+gx+gy,l+lx+ly,a),u+.492f,v+.492f});
 out.push_back({p-x+y,dress(shade-gx+gy,l-lx+ly,a),u+.008f,v+.492f});
}
static void veil(P p,P x,P y,UINT kind,float a){cloud(powder,p,x,y,kind,a);}
// Stable back-to-front buckets for translucent powder. Remix resolves depth itself.
static std::vector<Vtx> sorted;
static void orderClouds(bool rx){
 auto& b=Blow::band;
 if(rx||powder.size()+b.size()<8){powder.insert(powder.end(),b.begin(),b.end());return;}
 sorted.resize(powder.size()+b.size());
 UINT offset[512]={};
 auto bucket=[](const Vtx* q){
  float z=((q[0].p-f.cam)+(q[2].p-f.cam)).dot(f.dir)*.5f;
  return UINT(511-std::min(511,int(std::max(0.f,z)*6)));
 };
 for(auto* m:{&powder,&b})for(size_t j=0;j<m->size();j+=4)offset[bucket(&(*m)[j])]+=4;
 UINT pos=0;for(auto& l:offset){UINT s=l;l=pos;pos+=s;}
 for(auto* m:{&powder,&b})for(size_t j=0;j<m->size();j+=4){
  const Vtx* q=&(*m)[j];UINT& o=offset[bucket(q)];memcpy(&sorted[o],q,4*sizeof(Vtx));o+=4;
 }
 powder.swap(sorted);
}
static double cpu=0;static int frames=0;
// where the drawing thread's time goes, for the log: each part without the parts inside it
enum{SETS,SPRAYS,CLOSE,LAYERS,UPLOAD,DRAWS,WAITS,PICTURE,PARTS};static double lap[PARTS]={};
struct Lap{int k;Lap* out;double from;static Lap*& top(){static thread_local Lap* t=nullptr;return t;}Lap(int i):k(i),out(top()){from=nowMs();if(out)lap[out->k]+=from-out->from;top()=this;}~Lap(){const double t=nowMs();lap[k]+=t-from;top()=out;if(out)out->from=t;}};

// ======================================================= FusionFix =======================================================
static IDirect3DVertexBuffer9* vb=nullptr;static IDirect3DIndexBuffer9* ib=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;
namespace CardClock{static void drop();}
static IDirect3DVertexShader9 *vflake=nullptr,*vscreen=nullptr,*vpuff=nullptr;static IDirect3DPixelShader9 *pflake=nullptr,*phaze=nullptr,*pblur=nullptr,*plamp=nullptr,*pmean=nullptr,*ppuff=nullptr;
static IDirect3DTexture9 *atlas=nullptr,*mist=nullptr,*lidTex=nullptr;
static IDirect3DTexture9* rt[10]={};                           // 480x270, 120x68 twice, 1x1 running mean, 60x34 twice
static bool failed=false;
struct Seed{float a[4],b[4];};
static IDirect3DTexture9* readAtlas(IDirect3DDevice9* d){
 FILE* fp=open("flakes.a8");if(!fp){static bool said=false;if(!said)Log("winter flakes.a8 missing");said=true;return nullptr;}
 char id[4];UINT head[2];IDirect3DTexture9* t=nullptr;
 if(fread(id,1,4,fp)==4&&!memcmp(id,"IVF1",4)&&fread(head,4,2,fp)==2&&head[0]==512&&head[1]>=5&&head[1]<=8&&SUCCEEDED(Raw::of(d)->CreateTexture(512,512,5,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,nullptr))){
  std::vector<BYTE> row(512);
  // Levels below 8 texels a cell are left out, and in each level a cell ends in nothing: a flake of two pixels took its picture from a level where
  // the cell was one grey texel, and stood before a dark wall as a grey rectangle. The ray tracer adds the glow of a texel whatever its cover: black at the rim.
  for(UINT l=0;l<5;l++){D3DLOCKED_RECT r;const UINT s=512>>l,c=128>>l;if(FAILED(t->LockRect(l,&r,nullptr,0)))break;
   for(UINT y=0;y<s;y++){if(fread(row.data(),1,s,fp)!=s)break;DWORD* o=(DWORD*)((BYTE*)r.pBits+y*r.Pitch);const UINT v=y%c,ev=std::min(v,c-1-v);
    for(UINT x=0;x<s;x++){const UINT u=x%c,e=std::min(ev,std::min(u,c-1-u));const float a=row[x]*std::min(1.f,e*(l<4?.5f:.67f));const DWORD k=IsRemix()?DWORD(sqrtf(255.f*a)+.5f):255;o[x]=(DWORD(a+.5f)<<24)|(k*0x010101);}}
   t->UnlockRect(l);}
 }
 fclose(fp);return t;
}
static IDirect3DTexture9* tileNoise(IDirect3DDevice9* d){       // 256 px, repeats; five octaves of value noise, two fields
 IDirect3DTexture9* t=nullptr;if(FAILED(Raw::of(d)->CreateTexture(256,256,0,D3DUSAGE_AUTOGENMIPMAP,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,nullptr)))return nullptr;
 D3DLOCKED_RECT r;if(FAILED(t->LockRect(0,&r,nullptr,0))){t->Release();return nullptr;}
 auto v=[](int x,int y,int c,int s){return hashf(UINT((x%c+c)%c)+977u*UINT((y%c+c)%c)+131071u*UINT(s));};
 auto ease=[](float x){return x*x*(3-2*x);};
 for(int y=0;y<256;y++)for(int x=0;x<256;x++){
  float o[2];for(int k=0;k<2;k++){float s=0,a=.5f;for(int q=0,c=4;q<5;q++,c*=2,a*=.5f){float g=x*c/256.f,h=y*c/256.f;int i=int(g),j=int(h);float fu=ease(g-i),fv=ease(h-j);
   s+=a*((v(i,j,c,q+9*k)*(1-fu)+v(i+1,j,c,q+9*k)*fu)*(1-fv)+(v(i,j+1,c,q+9*k)*(1-fu)+v(i+1,j+1,c,q+9*k)*fu)*fv);}o[k]=sat((s-.22f)*1.8f);}
  ((DWORD*)((BYTE*)r.pBits+y*r.Pitch))[x]=col(o[0],o[1],o[0],1);
 }
 t->UnlockRect(0);t->GenerateMipSubLevels();return t;
}
static const char* VS_FLAKE=R"(
row_major float4x4 VP:register(c0);
float4 cam:register(c4);float4 rt:register(c5);float4 up:register(c6);float4 dir:register(c7);float4 view:register(c8);float4 mode:register(c9);
float4 off[8]:register(c10);float4 vel[8]:register(c18);float4 lamp[12]:register(c26);float4 beamP[4]:register(c38);float4 beamD[4]:register(c42);float4 map:register(c46);float4 rep:register(c47);float4 bank:register(c48);float4 car[9]:register(c49);float4 tops:register(c58);
sampler2D lid:register(s0);
struct Out{float4 p:POSITION;float4 c:COLOR0;float4 uv:TEXCOORD0;float4 q:TEXCOORD1;};
Out main(float4 a:POSITION,float4 b:TEXCOORD0){
 // cam xyz,time | rt xyz,box | up xyz,scale | dir xyz,metres per pixel at 1 m | view: camera velocity, shutter | mode: night, sheets, opacity, sway
 float k=floor(a.w*7.999);float u=b.z,v=b.w;
 float3 r=(frac(a.xyz+rep.xyz+off[k].xyz)-.5)*rt.w;
 float ph=cam.w*(1.1+2.1*u)+40*v;
 r+=mode.w*float3(.085*sin(ph)+.04*sin(2.3*ph+u*6),.085*cos(ph*.93+v*5),.03*sin(1.7*ph));
 float3 world=cam.xyz+r,ea=float3(.55*world.y+.8*cam.w+1.3*sin(.37*world.z),.50*world.x-.7*cam.w+1.7*sin(.41*world.z),.6*world.x+.5*world.y+1.2*cam.w);
 float2 eb=float2(1.3*world.z-1.1*cam.w+.54*world.x,1.1*world.z+1.3*cam.w+.42*world.y);
 float3 move=float3(sin(ea.x)+.5*sin(eb.x),sin(ea.y)+.5*sin(eb.y),.35*sin(ea.z))*bank.z,push=float3(.8*cos(ea.x)-.55*cos(eb.x),-.7*cos(ea.y)+.65*cos(eb.y),.42*cos(ea.z))*bank.z;
 r+=move;world+=move;
 float z=dot(r,dir.xyz),d=length(r);
 float size=.0030+.0080*u*u*sqrt(u)+(u>.93?.0040+.08*(u-.93):0),rad=size*up.w;
 float near=saturate((2.6-z)*.5);                             // close to the lens a flake is a soft blot
 rad*=1+1.1*near;
 float px=max(z,.05)*dir.w;                                   // one pixel in metres out there
 float tiny=rad/px;rad=max(rad,.95*px);                       // its radius in pixels. Under one it stays that wide and thins out instead
 float alpha=saturate((.5-d/rt.w)*7)*saturate((z-.25-48*rad)*1.7)*mode.z*lerp(.36,1,saturate((tiny-.8)*.55))*(1-.45*near);
 float2 q=world.xy-bank.xy;                                   // sheets of snow travelling with the wind
 float s=sin(q.x*.21+1.3*sin(q.y*.13))*sin(q.y*.17+1.7*sin(q.x*.09))+.35*sin(world.z*.6+q.x*.31);
 alpha*=lerp(1,saturate(.62+.75*s),mode.y);
 float3 V=vel[k].xyz+push-view.xyz;V-=r*(dot(V,r)/max(d*d,.01));
 float run=length(V)*view.w,turn=saturate(run/rad-.4);
 float ang=ph*.55+v*17;
 float3 X=rt.xyz*cos(ang)+up.xyz*sin(ang),Y=up.xyz*cos(ang)-rt.xyz*sin(ang);
 float3 Yv=V/max(length(V),.001),Xv=normalize(cross(Yv,dir.xyz)+rt.xyz*.0001);
 Y=normalize(lerp(Y,Yv,turn)+.0001);X=normalize(lerp(X,Xv,turn)+.0001);
 float thin=lerp(.55+.45*abs(cos(ph*.7+u*9)),1,saturate(px/rad));
 // What is drawn is not the picture's square but a soft body: a round one, drawn out by the way it goes while the shutter is open, with ends as round
 // as it is. body: its reach across, where nothing is left of it; way: half the way in those units. A large one that hardly moves shows its shape.
 float form=saturate(tiny*.3-1.3)*saturate(1.6-run/rad),body=rad*lerp(1.6,1.12,form),way=.5*min(run,.34*z)/body;
 float curl=(frac(v*13.7+u*5.1)-.5)*1.3*saturate(way*.5-.4),wide=1+.6*abs(curl);      // it flutters: a long trace is never quite straight
 alpha*=pow(1+way,-.6);
 float light=0;
 for(int i=0;i<12;i++){float3 e=lamp[i].xyz-r;light=max(light,step(-.1,e.z)*saturate(1-dot(e.xy,e.xy)/(.5+.42*e.z*e.z))/(1+.035*e.z*e.z)*lamp[i].w);}
 for(int j=0;j<4;j++){float3 e=r-beamP[j].xyz;float t=dot(e,beamD[j].xyz);light=max(light,1.3*step(0,t)*saturate(1-(dot(e,e)-t*t)/(.2+.05*t*t))/(1+.012*t*t)*beamP[j].w);}
 float2 at=(world.xy-map.xy)*map.z;float4 m=tex2Dlod(lid,float4(at,0,0));at=abs(at-.5);
 if(max(at.x,at.y)<.496&&world.z<m.r&&frac(v*71.3+u*13.7)<m.g)alpha=0;      // under a roof; towards its edge the wind brings more and more of them in
 for(int c=0;c<3;c++){                                        // inside a car it is dry
  float3 e=r-car[c*3].xyz,fw=car[c*3+2].xyz;float h=tops[c]-dot(e,cross(car[c*3+1].xyz,fw)),y=dot(e,fw);
  alpha*=1-step(0,h)*step(h,1.5)*step(abs(dot(e,car[c*3+1].xyz)),car[c*3].w)*step(y,car[c*3+1].w+min(1.5*h,.95))*step(-car[c*3+2].w-min(1.2*h,.80),y);
 }
 float lamp1=light*mode.x;
 Out o;o.p=alpha>.004?mul(float4(world+X*(b.x*body*wide*thin*(1+.25*lamp1))+Y*(b.y*body*(1+way)*(1+.25*lamp1)),1),VP):float4(2,2,2,1);
 float cell=u<.42?(v<.55?14:v<.8?7:15):v<.05?floor(v*79):8+floor((v-.05)/.95*5.99);      // clumps; one in twenty a single star. No needles, no plates: at this size they are lines and tiles
 o.uv=float4((float2(fmod(cell,4),floor(cell*.25+.001))+.5+.485*b.xy)*.25,z,lamp1);
 o.q=float4(b.x*wide,b.y*(1+way),way,curl);
 o.c=float4(form,.60+.4*near,frac(v*31.7+u*3.3),saturate(alpha*(1+.5*lamp1)));return o;      // how much of its shape shows, how soft it is, its own number
})";
static const char* PS_FLAKE=R"(
sampler2D shape:register(s0);sampler2D soft:register(s1);sampler2D zbuf:register(s2);sampler2D mean:register(s3);sampler2D open:register(s4);
float4 screen:register(c0);float4 lens:register(c1);
float4 main(float4 c:COLOR0,float4 uv:TEXCOORD0,float4 q:TEXCOORD1,float2 pixel:VPOS):COLOR0{
 float2 at=(pixel+.5)*screen.xy;float far=lens.y/(tex2D(zbuf,at).r-lens.x);
 float along=q.y/(1+q.z),x=q.x-q.w*(along*along-.4),e=max(abs(q.y)-.30*q.z,0)/(1+.70*q.z),body=saturate(1-x*x-e*e);
 float turns=1+.38*saturate(q.z-.3)*sin(q.y*(1.3+1.1*c.b)+c.b*40);      // flat, it turns while it falls: its trace is brighter and fainter by turns
 float a=lerp(body*body*turns,tex2Dbias(shape,float4(uv.xy,0,c.g*2)).a*saturate(body*4),c.r)*c.a*saturate((far-uv.z)*9+1);
 float3 near=tex2D(soft,at).rgb,all=tex2D(mean,.5).rgb;
 float tone=max(dot(all,float3(.3,.59,.11)),.44*(1-screen.z));
 // the light a white flake gets by day: the open sky, whose colour is measured. So it is a little darker than the sky, and lost before it, and
 // brighter than any wall, tree or coat. At night what glows behind it, and its own lamp.
 float3 sky=tex2D(open,.5).rgb;const float3 grey=float3(.3,.59,.11);float behind=saturate(dot(near,grey)/max(dot(sky,grey),.05));
 // The open sky is measured before our haze lies over the street: alone it left the flakes at half the light of what they fall in, and they came down like ash.
 // A white flake takes light from the bright air on all sides, so it is as light as that air, and never more than a trace darker than what is behind it.
 float3 bright=max(sky,float3(.985,.993,1)*min(.35+.86*tone,.80));behind=saturate(dot(near,grey)/max(dot(bright,grey),.05));
 float3 day=max(bright*lerp(.93,.96,behind)*(.95+.10*c.b),near*.955),dark=float3(.66,.76,.97)*(.04+.62*tone);
 // at night a flake is seen where there is light: in the cones, before windows and signs. Elsewhere it is hardly there.
 a*=lerp(1,saturate(.05+2.4*dot(near,float3(.3,.59,.11))+.9*uv.w),screen.z);
 // while the evening sky is still light a flake is no brighter than it, but for one before a lit window
 float skyL=dot(sky,grey);float3 late=dark+near*.95;late=lerp(late,min(late,lerp(max(dark,sky*.92),1,saturate(dot(near,grey)/max(skyL,.05)*2-2.4))),saturate(skyL*4-1));
 float3 rgb=lerp(day,late,screen.z)+uv.w*float3(1,.80,.52)*1.05;
 return float4(saturate(rgb),a);
})";
static const char* VS_SCREEN=R"(
float4 k:register(c0);struct Out{float4 p:POSITION;float2 uv:TEXCOORD0;float2 n:TEXCOORD1;};
Out main(float4 p:POSITION){Out o;o.p=float4(p.xy+k.xy,0,1);o.uv=float2(p.x*.5+.5,.5-p.y*.5);o.n=p.xy;return o;})";
static const char* PS_BLUR=R"(
sampler2D s:register(s0);float4 k:register(c0);
float4 main(float2 uv:TEXCOORD0):COLOR0{
 float3 c=0;float w=0;for(int i=-5;i<=5;i++){float g=exp(-i*i*.09);c+=g*tex2D(s,uv+k.xy*i).rgb;w+=g;}
 return float4(c/w,1);})";
static const char* PS_LAMP=R"(
sampler2D s:register(s0);float4 k:register(c0);
float4 main(float2 uv:TEXCOORD0):COLOR0{                      // only what shines, blurred sideways
 float3 o=0;for(int i=-6;i<=6;i++){float3 c=tex2D(s,uv+float2(k.x*i,0)).rgb;float m=max(c.r,max(c.g,c.b)),p=(m-min(c.r,min(c.g,c.b)))/max(m,.01);
  o+=exp(-i*i*.08)*c*max(saturate((m-.60)*4)*saturate((p-.45)*4),k.y*saturate((m-.72)*4));}
 return float4(o*.42,1);})";
static const char* PS_SOFT=R"(
sampler2D s:register(s0);float4 k:register(c0);
float4 main(float2 uv:TEXCOORD0):COLOR0{                      // both ways at once: the same weights as PS_BLUR twice, without a picture in between
 float3 c=0;float w=0;[unroll]for(int j=-5;j<=5;j++){float3 q=0;float v=0;[unroll]for(int i=-5;i<=5;i++){float g=exp(-i*i*.09);q+=g*tex2Dlod(s,float4(uv+float2(k.x*i,k.y*j),0,0)).rgb;v+=g;}float g2=exp(-j*j*.09);c+=g2*q/v;w+=g2;}
 return float4(c/w,1);})";
static const char* PS_MEAN=R"(
sampler2D s:register(s0);float4 k:register(c0);
float4 main(float2 uv:TEXCOORD0):COLOR0{float3 c=0;for(int i=0;i<4;i++)for(int j=0;j<4;j++)c+=tex2D(s,float2(.125+.25*i,.125+.25*j)).rgb;return float4(c/16,k.x);})";
static const char* PS_SKY=R"(
sampler2D s:register(s0);sampler2D zbuf:register(s1);sampler2D mean:register(s2);
float4 k:register(c0);float4 none:register(c1);float4 dir:register(c2);float4 rx:register(c3);float4 ry:register(c4);
float4 main(float2 uv:TEXCOORD0):COLOR0{                      // the game's sky just above the horizon, where the picture shows some. k: share of this frame, night, blizzard, a shift: other points each frame
 float3 sum=0,high=0;float w=0,h=0;
 [unroll]for(int i=0;i<24;i++){float x=(i+k.w)/12-1;float3 a=dir.xyz+rx.xyz*x;float L=length(a);
  [unroll]for(int j=0;j<3;j++){float y=((.02+.045*j)*L-a.z)/max(ry.z,.05);float4 at=float4(x*.5+.5,.5-y*.5,0,0);
   float on=step(abs(y),.99)*step(.99999,tex2Dlod(zbuf,at).r);sum+=on*tex2Dlod(s,at).rgb;w+=on;}}
 // in a narrow street or with the camera turned up there is none so low: then what is seen of it higher up, and only without any the haze's own colour
 [unroll]for(int l=0;l<12;l++){float x=(l+k.w)/6-1;float3 a=dir.xyz+rx.xyz*x;float L=length(a);
  [unroll]for(int j=0;j<3;j++){float y=((.19+.15*j)*L-a.z)/max(ry.z,.05);float4 at=float4(x*.5+.5,.5-y*.5,0,0);
   float on=step(abs(y),.99)*step(.99999,tex2Dlod(zbuf,at).r);high+=on*tex2Dlod(s,at).rgb;h+=on;}}
 if(w<1.5){sum+=high;w+=h;}
 float tone=max(dot(tex2Dlod(mean,float4(.5,.5,0,0)).rgb,float3(.3,.59,.11)),.54*pow(saturate(1-k.y),3));              // none in view: slowly the haze's own colour, as in PS_HAZE
 float3 own=lerp(float3(.985,.993,1)*min(.37+.86*tone,.812+.02*tone),float3(.77,.85,1)*(.205+.16*tone+.11*k.z),k.y);
 return float4(w>.5?sum/max(w,1):own,w>.5?(k.x>.9?1:k.x*min(1,w*.5)):none.x);})";
static const char* PS_HAZE=R"(
sampler2D zbuf:register(s0);sampler2D glow:register(s1);sampler2D mean:register(s2);sampler2D noise:register(s3);sampler2D wide:register(s4);sampler2D lit:register(s5);sampler2D sharp:register(s6);sampler2D lid:register(s7);sampler2D open:register(s8);sampler2D hair:register(s9);float4 hairs:register(c15);      // hair: distance and share of the single hairs in a pixel (HairPass.h, Gather), hairs: where in the picture
float4 lens:register(c0);float4 cam:register(c1);float4 dir:register(c2);float4 rx:register(c3);float4 ry:register(c4);float4 air:register(c5);float4 wind:register(c6);float4 drift:register(c7);float4 map:register(c8);float4 beamP[3]:register(c9);float4 beamD[3]:register(c12);
// The low beam in the snowy air: where the line of sight comes nearest to the axis of the light. Flat (the light lies on the street), soft, thinner with every metre.
float shaft(float3 r,float d,float4 b,float3 a){
 float ra=dot(r,a),rb=dot(r,b.xyz),k=max(1-ra*ra,.012),t=clamp((ra*rb-dot(a,b.xyz))/k,.05,30);float3 c=b.xyz+a*t;float s=clamp(dot(c,r),.1,d);float3 e=c-r*s;e.z*=1.9;
 float R=.30+.13*t;return b.w*exp(-dot(e,e)/(R*R)-.055*t)*(.30/R)*min(rsqrt(k),2.6)*saturate((d-s)*.9/R+.45);}
float roofed(float3 p){float2 a=(p.xy-map.xy)*map.z;float2 m=tex2Dlod(lid,float4(a,0,0)).rg;a=abs(a-.5);return max(a.x,a.y)<.496&&p.z<m.r?m.g:0;}
// lens a,b,night,street z | cam, bend | dir | right / tan | up / tan | air: density, height, blizzard, gust | wind direction, ground drift
float4 main(float2 uv:TEXCOORD0,float2 n:TEXCOORD1,float2 pixel:VPOS):COLOR0{
 float z=tex2D(zbuf,uv).r;float3 ray=dir.xyz+rx.xyz*n.x+ry.xyz*n.y;float len=length(ray);
 float w=lens.y/(min(z,.999999)-lens.x);float sky=step(.99999,z);
 float d=min(w*len,1400);d=lerp(d,1400,sky);float3 r=ray/len,P=cam.xyz+r*d;
 float3 flat3=normalize(cross(ddx(P),ddy(P))+float3(0,0,1e-9));
 float h=r.z*d/air.y,low=exp(-max(cam.z-lens.w-3,0)/air.y);
 float path=abs(h)<.001?1:(1-exp(-h))/h;
 float swirl=1,cloud=saturate((P.z-lens.w-65)*.0105);            // the snow cloud hangs low: towers go into it above 100 to 150 m
 float bank=.5,inside=0;                                      // inside: metres of the way that lie under a roof, for a camera in a tunnel or hall
 if(air.x>.0001){                                             // falling snow is not even: banks of it go by, faint in a calm fall, heavy in the blizzard
  float s=0;for(int i=0;i<3;i++){float t=i==0?7:i==1?17:38;float3 q=cam.xyz+r*min(t,d);float2 e=(q.xy-drift.xy)*.0205078125+q.z*float2(.031,.017);s+=tex2Dlod(noise,float4(e,0,0)).r*(i==1?.4:.3);
   if(map.w>0)inside+=roofed(q)*(i==0?min(d,12):i==1?clamp(d-12,0,15):clamp(d-27,0,33));}
  bank=s;swirl=lerp(1,.45+1.15*s,max(air.z,.32));
 }
 float tau=pow(max(air.x*(d-inside*map.w)*path*low*swirl,1e-5),cam.w)+(1-sky)*cloud*cloud*(3-2*cloud)*2.6*saturate(air.x*150);
 // snow running along the ground: long torn streaks that wind along with the gusts, on what lies flat
 // drift.w 1 = work through everything, as before (T_hcut 0); else what cannot count in this frame or at this pixel is stepped over: no wind on the ground, no headlamp, nothing far to correct.
 float veil=0;
 [branch]if(drift.w>.5||wind.z>0){
 float2 q=P.xy-drift.xy*.8;float2 bend=tex2Dlod(noise,float4(P.xy*.013-drift.xy*.004,0,0)).rg-.5;q+=bend*9;
 float along=dot(q,wind.xy),side=dot(q,float2(-wind.y,wind.x));
 float2 e=float2(along*.034,side*.19);float2 g1=float2(along*.012+.3,side*.05);
 float a=tex2Dlod(noise,float4(e,0,saturate(d*.03)*3)).r,b=tex2Dlod(noise,float4(g1,0,0)).g;
 veil=smoothstep(.46,.95,a)*smoothstep(.36,.78,b);
 veil=1-exp(-(1-sky)*veil*smoothstep(.75,.95,abs(flat3.z))*wind.z*min(.9,.09/max(abs(r.z),.06))*saturate((70-d)*.03)*2.6);
 veil*=step(r.z,0);                                            // on the ground, not on the underside of a bridge
 if(veil>.004)veil*=1-roofed(P+float3(frac(52.98*frac(dot(pixel,float2(.0671,.00584)))),frac(47.31*frac(dot(pixel,float2(.00913,.0537)))),.2)-float3(.5,.5,0));
 }
 float T=exp(-tau);
 float3 all=tex2D(mean,.5).rgb,near=tex2D(glow,uv).rgb;float tone=max(dot(all,float3(.3,.59,.11)),.54*pow(saturate(1-lens.z),3));      // a dark cabin does not darken the street
 // traffic lights, lamps and signs are far brighter than the picture shows: they come through where a wall no longer does
 float3 c=tex2D(sharp,uv).rgb;float most=max(c.r,max(c.g,c.b)),pure=(most-min(c.r,min(c.g,c.b)))/max(most,.01);
 // An overcast sky is about as bright as the street (0.82), neutral to slightly blue.
 float3 day=float3(.985,.993,1)*min(.37+.86*tone,.812+.02*tone);
 // While it gets dark the sky is the measure: this colour was far brighter than it, and houses stood in the dusk like lit glass.
 float3 above=tex2Dlod(open,float4(.5,.5,0,0)).rgb;day=lerp(day,min(day,above*1.06+.01),saturate(lens.z*6));
 // depth in what is closed white: the foot of the street a little darker, slow banks before it, and above them the underside of the cloud
 float2 roof=r.xy/max(r.z,.09)*.055-drift.xy*.00035;float under=tex2Dlod(noise,float4(roof,0,1)).r*.65+tex2Dlod(noise,float4(roof*2.7+.31,0,1)).g*.35;
 float lift=saturate(r.z*5);day*=lerp(.945,1.012,saturate(r.z*4+.25))*(1+(bank-.5)*.10*(1-lift)+(under-.5)*.15*lift);
 T=lerp(T,pow(T,.38),saturate((most-.60)*4)*saturate((pure-.45)*4)*(1-sky));
 float3 dark=float3(.77,.85,1)*(.205+.16*tone+.11*air.z),haze=lerp(day,dark,lens.z);
 // Between day and night the picture of the city is dark long before its sky is. A cloud of snow is as light as the sky it hangs in, a little greyer:
 // painted in the night's colour it stood black behind houses that still had the light of the sky round their edges.
 float skyL=dot(above,float3(.3,.59,.11)),hazeL=dot(haze,float3(.3,.59,.11));haze=lerp(haze,lerp(above,skyL,.35)*.86,saturate((skyL*.86-hazeL)*8)*saturate(skyL*5-.75));
 // What is far ends in the sky above it. In thin air the game's own sky shows through the haze at the horizon: that mixture is the colour of distance then.
 float hs=84/air.y;haze=lerp(haze,above,(1-sky)*exp(-pow(max(air.x*1400*low*(1-exp(-hs))/hs,1e-5),cam.w)));
 // The game's own fog is lit up with its exposure and burns out to white or cyan before it: what is far, grey and brighter than the
 // sky is taken into the sky's colour. At night only whole walls, by the blurred picture: a lit window stays.
 float3 lum=float3(.3,.59,.11);float burnt=0;
 [branch]if(drift.w>.5||(d>16&&sky<.5)){float2 shown=float2(dot(c,lum)-dot(haze,lum),0);float least=1;
 for(int j=-1;j<2;j+=2)for(int l=-1;l<2;l+=2){float3 e=tex2Dlod(sharp,float4(uv+float2(j*.0021,l*.0037),0,0)).rgb-haze;shown.y=max(shown.y,max(e.r,max(e.g,e.b)));least=min(least,dot(e,lum));}        // the edge of a far wall too: the small picture has mixed it with the sky
 shown=lerp(shown,min(shown,max(least,dot(near-haze,lum))),lens.z);shown=saturate((shown-.004)*float2(9,14));
 burnt=(1-saturate((pure-.30)*6))*(1-sky)*max(shown.x*saturate((d-16)*.03)*(1-lens.z)*saturate(air.x*200),shown.y*saturate((d-lerp(130,290,lens.z))*.009)*saturate(air.x*1500));}
 T*=1-.95*burnt;
 // their light in the snow around them: a soft ring in their own colour, and at night a wide glow
 float3 ring=tex2D(lit,uv).rgb;float glare=max(ring.r,max(ring.g,ring.b));ring=ring/max(glare,.02)*float3(1,.95,.9);glare=lerp((1-exp(-5*glare*glare-1.2*glare))*saturate(1.25*(1-T)-.06),(1-exp(-2.6*glare*glare-.9*glare))*saturate(.07+1.1*(1-T)),lens.z)*exp(-.22*tau)*.85*(1-dir.w);
 float3 halo=lerp(near,tex2D(wide,uv).rgb,saturate(tau*.8));
 float shine=dot(halo,float3(.3,.59,.11));haze+=halo*saturate(1-max(.11+.9*tone,skyL*1.15)/max(shine,.001))*1.25*lens.z*exp(-.28*tau)*(1-dir.w);      // of what shines, not of the sky
 float grain=frac(52.98*frac(dot(pixel,float2(.0671,.00584))))-.5;
 float3 white=lerp(float3(.985,.993,1)*min(.26+1.02*tone,.84),float3(.66,.76,1)*(.02+.95*tone)+near*.35,lens.z);
 float A=1-T*(1-veil);                                          // haze over the running snow over the street
 float3 over=haze*(1-T)+white*veil*T;                         // premultiplied
 over=over*(1-glare)+ring*glare;A=1-(1-A)*(1-glare);
 [branch]if(drift.w>.5||drift.z>.5){float rays=0;[unroll]for(int m2=0;m2<3;m2++)rays+=shaft(r,d,beamP[m2],beamD[m2].xyz);rays*=.055+.80*(1-exp(-air.x*22));rays=rays/(1+1.4*rays);
 over+=float3(1,.89,.70)*rays*(1-over);A=max(A,rays);}
 // Single hairs cover a part of a pixel only: the haze lies over the rest of it, and over the hair only as much as there is before it. By the depth it was all or nothing, and the outline of a head had steps
 [branch]if(uv.x>hairs.x&&uv.y>hairs.y&&uv.x<hairs.z&&uv.y<hairs.w){const float2 g=tex2Dlod(hair,float4(uv,0,0)).rg;if(g.g>.004){const float own=1-exp(-pow(max(air.x*min(g.r/g.g*len,d)*low,1e-5),cam.w)),c=saturate(g.g);over=lerp(over,haze*own,c);A=lerp(A,own,c);}}
 return float4(saturate(over/max(A,.0001))+grain/255,A);
})";
static const char* VS_PUFF=R"(
row_major float4x4 VP:register(c0);
struct Out{float4 p:POSITION;float4 c:COLOR0;float3 uv:TEXCOORD0;float3 at:TEXCOORD1;};
Out main(float4 p:POSITION,float4 c:COLOR0,float2 uv:TEXCOORD0){Out o;o.p=mul(float4(p.xyz,1),VP);o.c=c;o.uv=float3(uv,o.p.w);o.at=p.xyz;return o;})";
static const char* PS_PUFF=R"(
sampler2D shape:register(s0);sampler2D soft:register(s1);sampler2D zbuf:register(s2);sampler2D mean:register(s3);sampler2D open:register(s4);
sampler2D fine:register(s5);float4 screen:register(c0);float4 lens:register(c1);float4 gain:register(c2);
float4 main(float4 c:COLOR0,float3 uv:TEXCOORD0,float3 world:TEXCOORD1,float2 pixel:VPOS):COLOR0{
 float2 at=(pixel+.5)*screen.xy;float far=rcp(max((tex2D(zbuf,at).r-lens.x)/lens.y,1e-7));
 float gap=saturate((far-uv.z)*screen.w+(screen.w>8?1:0));      // grains and lumps show down to the ground they land on
 float2 dx=ddx(uv.xy),dy=ddy(uv.xy);float kind=floor(uv.x),form=tex2Dgrad(shape,float2(frac(uv.x),uv.y),dx,dy).a;
 // Powder is made of grains: what the wheels throw (kind from 32 on, clouds from 64) thins out in specks, not as smoke. Coarse ones are lost with the distance.
 [branch]if(kind>31){float2 g=uv.xy*(kind>63?1.7:1.1)+float2(kind*.377,kind*.731);float n=tex2Dgrad(fine,g,dx*1.7,dy*1.7).r*.45+tex2Dgrad(fine,g*4.3,dx*7.3,dy*7.3).g*.55;
  form*=lerp(1,saturate((n-.28)*2.6)*1.45,.80);}
 float a=form*c.a*gap*gap*(3-2*gap)*saturate((uv.z-.3)*2);
 const float3 grey=float3(.3,.59,.11);float3 near=tex2D(soft,at).rgb,all=tex2D(mean,.5).rgb,sky=tex2D(open,.5).rgb;
 // Powder is snow: by day as light as the bright air it hangs in (PS_FLAKE has the same measure), never grey smoke. In the evening the sky,
 // as long as it is the lighter one, at night what glows around it. Lamps come with the vertex, above one half.
 float tone=max(dot(all,grey),.44*(1-screen.z));float3 shade=min(c.rgb*2,1),lamp=max(c.rgb*2-1,0);
 sky=lerp(sky,dot(sky,grey),.45);float3 day=max(max(sky,float3(.985,.993,1)*min(.35+.90*tone,.90))*1.10,near*1.20);      // thrown powder has air in it and is whiter than the pressed street, or nobody sees it by day: in the shade it showed, on a sunlit street it had the street's own colour (Snow1480 s62 against s66, s70)
 float3 dark=max(float3(.66,.76,.97)*(.03+.42*tone)+near*.46,sky*.88);
 // At night it is as light as the snow it comes from: the same sky and the same lamps as the ground at this place (Lamps.h). Before, it had lamps of its own
 // and half the picture behind it, two thirds of the ground's light, and hung before it as a dark cloud. Red light tints it only a little.
 [branch]if(screen.z>.02&&gain.x>0){
  float4 l=snowLamp(world,float3(0,0,1),gain.x,1);float y=dot(l.rgb,float3(.35,.5,.15)),red=saturate(1-max(l.g,l.b)*1.8/max(l.r,.001));l.rgb=lerp(l.rgb,y,.75*red);
  float3 snow=(snowNight(.95,.85)+l.rgb)*1.04;float haze=1-exp2(-max(0,uv.z-6)*(.0085+.006*screen.z));snow=lerp(snow,float3(.125,.145,.180),haze);
  float s=dot(snow,grey),b=dot(near,grey);snow*=clamp(b/max(s,.01),1,1.35);      // before a bright window or sign it takes some of that light too
  dark=lerp(max(dark,snow),snow,l.w);lamp*=1-l.w;}
 float3 seen=lerp(day,dark,screen.z)*shade+lamp*(1-.35*dot(near,grey));
 // A crumb of dry snow in front of lit snow is lit as well: the game's own lamps are not in our map, it hung there as a black dot (Snow1445 n_60_rear). Wet drops stay dark.
 if(screen.w>8&&c.r>.45)seen=max(seen,near*1.03);
 return float4(saturate(seen),a);
})";
static bool shader(IDirect3DDevice9* d,pD3DCompile cc,const char* s,IDirect3DVertexShader9** v,IDirect3DPixelShader9** p){
 ID3DBlob *c=nullptr,*e=nullptr;HRESULT hr=cc(s,strlen(s),"storm",nullptr,nullptr,"main",v?"vs_3_0":"ps_3_0",0,0,&c,&e);
 if(FAILED(hr)){Log("winter storm shader: %s",e?(const char*)e->GetBufferPointer():"?");if(e)e->Release();return false;}
 if(e)e->Release();auto b=(const DWORD*)c->GetBufferPointer();hr=v?d->CreateVertexShader(b,v):d->CreatePixelShader(b,p);c->Release();return SUCCEEDED(hr);
}
static IDirect3DPixelShader9 *psky=nullptr,*psoft=nullptr;
static bool primeTarget(IDirect3DDevice9* d,IDirect3DTexture9* texture){
 IDirect3DSurface9* surface=nullptr;
 if(!texture||FAILED(texture->GetSurfaceLevel(0,&surface))||!surface)return false;
 const HRESULT hr=d->ColorFill(surface,nullptr,D3DCOLOR_XRGB(90,95,100));
 surface->Release();
 return SUCCEEDED(hr);
}
static bool lockSeeds(Seed*& v,unsigned short*& t){
 if(!vb||!ib||FAILED(vb->Lock(0,0,(void**)&v,0)))return false;
 if(v&&SUCCEEDED(ib->Lock(0,0,(void**)&t,0))){
  if(t)return true;
  ib->Unlock();
 }
 vb->Unlock();
 return false;
}
static bool prepare(IDirect3DDevice9* d){
 if(failed)return false;
 if(!pflake){
  failed=true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;
  if(!cc||!shader(d,cc,VS_FLAKE,&vflake,nullptr)||!shader(d,cc,VS_SCREEN,&vscreen,nullptr)||!shader(d,cc,VS_PUFF,&vpuff,nullptr)||!shader(d,cc,PS_HAZE,nullptr,&phaze)||!shader(d,cc,PS_SKY,nullptr,&psky)||!shader(d,cc,PS_BLUR,nullptr,&pblur)||!shader(d,cc,PS_SOFT,nullptr,&psoft)||
     !shader(d,cc,PS_LAMP,nullptr,&plamp)||!shader(d,cc,PS_MEAN,nullptr,&pmean)||!shader(d,cc,(std::string(Lamps::read)+PS_PUFF).c_str(),nullptr,&ppuff)||!shader(d,cc,PS_FLAKE,nullptr,&pflake))return false;
  if(!atlas)atlas=readAtlas(d);mist=tileNoise(d);if(!atlas||!mist)return false;
  static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITION,0},{0,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
  const int N=8192;Seed* v=nullptr;unsigned short* t=nullptr;
  if(FAILED(d->CreateVertexDeclaration(el,&decl))||FAILED(Raw::of(d)->CreateVertexBuffer(N*4*sizeof(Seed),D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&vb,nullptr))||
     FAILED(Raw::of(d)->CreateIndexBuffer(N*12,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_MANAGED,&ib,nullptr))||!lockSeeds(v,t))return false;
  static const float cx[]={-1,1,1,-1},cy[]={-1,-1,1,1};
  for(UINT i=0;i<UINT(N);i++){float s[6];for(UINT k=0;k<6;k++)s[k]=hashf(i*7+k);
   for(int c=0;c<4;c++)v[i*4+c]={{s[0],s[1],s[2],s[3]},{cx[c],cy[c],s[4],s[5]}};
   const unsigned short q=(unsigned short)(i*4);for(int c:{0,1,2,0,2,3})*t++=(unsigned short)(q+c);}
  const HRESULT vu=vb->Unlock(),iu=ib->Unlock();if(FAILED(vu)||FAILED(iu))return false;failed=false;Log("winter storm ready");
 }
 static const UINT size[10][2]={{480,270},{120,68},{120,68},{1,1},{60,34},{60,34},{240,135},{240,135},{960,540},{1,1}};
 for(int i=0;i<10;i++)if(!rt[i]){
  if(FAILED(Raw::of(d)->CreateTexture(size[i][0],size[i][1],1,D3DUSAGE_RENDERTARGET,i==3||i==9?D3DFMT_A16B16G16R16F:D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&rt[i],nullptr))||!rt[i]||((i==3||i==9)&&!primeTarget(d,rt[i]))){Log("winter storm target %d refused",i);failed=true;return false;}
 }
 if(!lidTex)Raw::of(d)->CreateTexture(Shelter::N,Shelter::N,1,D3DUSAGE_DYNAMIC,D3DFMT_G32R32F,D3DPOOL_DEFAULT,&lidTex,nullptr);
 return true;
}
static void reset(){
 if(failed){auto off=[](auto*& p){if(p)p->Release();p=nullptr;};off(vflake);off(vscreen);off(vpuff);off(phaze);off(psky);off(psoft);off(pblur);off(plamp);off(pmean);off(ppuff);off(pflake);off(mist);off(decl);off(vb);off(ib);failed=false;}      // half made: from the start once more
 CardClock::drop();for(auto& t:rt)if(t){t->Release();t=nullptr;}if(lidTex){lidTex->Release();lidTex=nullptr;}roofs.dirty=roofs.ready;}
static HRESULT quadUP(IDirect3DDevice9* d,float ox,float oy){
 const float q[]={-1,1,0,1,1,1,0,1,-1,-1,0,1,1,-1,0,1};float k[4]={ox,oy,0,0};d->SetVertexShaderConstantF(0,k,1);return d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,16);
}
static void quads(IDirect3DDevice9* d,const std::vector<Vtx>& b){
 static std::vector<unsigned short> t;if(t.empty())for(UINT i=0;i<16000;i++)for(UINT q:{0,1,2,0,2,3})t.push_back((unsigned short)(i*4+q));
 for(size_t j=0;j<b.size();j+=64000){const UINT m=UINT(std::min<size_t>(64000,b.size()-j));d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,m,m/2,t.data(),D3DFMT_INDEX16,&b[j],sizeof(Vtx));}
}
// Everything soft, over the finished picture and under the HUD. The depth buffer is read, so it must not be bound.
static IDirect3DTexture9* hairTex=nullptr;static LONG hairAt=-9;static float hairRect[4]={2,2,-1,-1};      // set by HairShow.h in the frames that have single hairs
static void (*mark)(int)=nullptr;                              // stormview times the graphics card's parts with it
// Test word cardclock=1 (winter_tune.txt): what the card needs for the small pictures, the haze, the powder and the flakes, FusionFix only.
namespace CardClock{
struct Set{IDirect3DQuery9 *dis,*freq,*t[5];bool open,wait;};static Set set[4]={};static int at=0,n=0;static double sum[4]={},most=0;static std::vector<float> each;      // each: the first step frame by frame; its work never changes, a high mean is the card waiting
static void drop(){for(auto& s:set){for(auto* q:{&s.dis,&s.freq})if(*q){(*q)->Release();*q=nullptr;}for(auto& q:s.t)if(q){q->Release();q=nullptr;}s.open=s.wait=false;}}
static void tick(IDirect3DDevice9* d,int k){
 if(k==0){
  for(auto& s:set)if(s.wait){BOOL cut=TRUE;UINT64 f=0,t[5]={};if(s.dis->GetData(&cut,sizeof cut,0)!=S_OK||s.freq->GetData(&f,8,0)!=S_OK)continue;bool all=true;for(int i=0;i<5;i++)all&=s.t[i]->GetData(&t[i],8,0)==S_OK;if(!all)continue;
   s.wait=false;if(cut||!f)continue;n++;for(int i=0;i<4;i++)sum[i]+=double(t[i+1]-t[i])*1000/double(f);each.push_back(float(double(t[1]-t[0])*1000/double(f)));most=std::max(most,double(t[3]-t[2])*1000/double(f));}
  Set& s=set[at];if(s.wait||s.open)return;
  if(!s.dis){auto q=[&](D3DQUERYTYPE t){IDirect3DQuery9* x=nullptr;Raw::of(d)->CreateQuery(t,&x);return x;};s.dis=q(D3DQUERYTYPE_TIMESTAMPDISJOINT);s.freq=q(D3DQUERYTYPE_TIMESTAMPFREQ);bool ok=s.dis&&s.freq;for(auto& x:s.t){x=q(D3DQUERYTYPE_TIMESTAMP);ok&=x!=nullptr;}if(!ok){drop();T_clock=0;return;}}
  s.dis->Issue(D3DISSUE_BEGIN);s.open=true;
 }
 Set& s=set[at];if(!s.open)return;s.t[k]->Issue(D3DISSUE_END);if(k==4){s.freq->Issue(D3DISSUE_END);s.dis->Issue(D3DISSUE_END);s.open=false;s.wait=true;at=(at+1)&3;}
}
static void report(){if(n)Log("storm on the card, ms: small pictures %.3f, haze %.3f, powder and grains %.3f (at most %.3f), flakes %.3f; %d frames; small pictures: middle %.3f, longest %.3f, over .15 ms in %d frames",sum[0]/n,sum[1]/n,sum[2]/n,most,sum[3]/n,n,each.empty()?0.f:(std::nth_element(each.begin(),each.begin()+each.size()/2,each.end()),each[each.size()/2]),each.empty()?0.f:*std::max_element(each.begin(),each.end()),int(std::count_if(each.begin(),each.end(),[](float v){return v>.15f;})));each.clear();n=0;most=0;for(auto& v:sum)v=0;}
}
static void raster(IDirect3DDevice9* d){
 Lap lap1(PICTURE); const double began=nowMs();
 // Official FusionFix keeps the logarithm of the distance in the game's depth buffer. Read as an ordinary one everything lies closer than 20 cm: no flake,
 // no powder and no haze but on the sky, before which the game's own fog then shone. There the ordinary one is read that SceneDepth makes every frame.
 IDirect3DTexture9* zt=nullptr;if(SceneDepth::logs){if(SceneDepth::made!=g_presents||!SceneDepth::plainZ){PassLog::fail(PassLog::Depth);return;}zt=SceneDepth::plainZ;zt->AddRef();}
 else if(!depth||FAILED(depth->GetContainer(__uuidof(IDirect3DTexture9),(void**)&zt))||!zt){PassLog::fail(PassLog::Depth);return;}
 if(!prepare(d)){PassLog::fail(PassLog::StormPass);zt->Release();return;}
 IDirect3DSurface9 *back=nullptr,*s=nullptr;d->GetRenderTarget(0,&back);if(!back){PassLog::fail(PassLog::StormPass);zt->Release();return;}
 auto abortPass=[&](){
  PassLog::fail(PassLog::StormPass);
  if(FAILED(d->SetRenderTarget(0,back)))PassLog::fail(PassLog::State);
  back->Release();zt->Release();
 };
 if(FAILED(d->SetDepthStencilSurface(nullptr))){abortPass();return;}
 auto rs=[&](D3DRENDERSTATETYPE a,DWORD v){d->SetRenderState(a,v);};
 auto sam=[&](DWORD i,IDirect3DBaseTexture9* t,bool wrapOn,DWORD filter){d->SetTexture(i,t);d->SetSamplerState(i,D3DSAMP_ADDRESSU,wrapOn?1:3);d->SetSamplerState(i,D3DSAMP_ADDRESSV,wrapOn?1:3);
  d->SetSamplerState(i,D3DSAMP_MINFILTER,filter);d->SetSamplerState(i,D3DSAMP_MAGFILTER,filter);d->SetSamplerState(i,D3DSAMP_MIPFILTER,filter==2?2:0);d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(i,D3DSAMP_MIPMAPLODBIAS,0);};
 rs(D3DRS_ZENABLE,FALSE);rs(D3DRS_ZWRITEENABLE,FALSE);rs(D3DRS_ALPHATESTENABLE,FALSE);rs(D3DRS_ALPHABLENDENABLE,FALSE);rs(D3DRS_BLENDOP,D3DBLENDOP_ADD);rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 rs(D3DRS_CULLMODE,D3DCULL_NONE);
 // a small picture, a blurred one, and its slow running mean
 if(mark)mark(0);if(T_clock>0)CardClock::tick(d,0);
 {IDirect3DSurface9* half=nullptr; // Two steps to keep small lamps steady. Never blur stale pixels.
  const bool ready=SUCCEEDED(rt[8]->GetSurfaceLevel(0,&half))&&half&&SUCCEEDED(rt[0]->GetSurfaceLevel(0,&s))&&s&&
      SUCCEEDED(d->StretchRect(back,nullptr,half,nullptr,D3DTEXF_LINEAR))&&SUCCEEDED(d->StretchRect(half,nullptr,s,nullptr,D3DTEXF_LINEAR));
  if(s)s->Release();if(half)half->Release();
  if(!ready){abortPass();return;}
 }
 d->SetFVF(D3DFVF_XYZW);d->SetVertexShader(vscreen);
 auto target=[&](int t,D3DSURFACE_DESC& q){
  IDirect3DSurface9* o=nullptr;if(FAILED(rt[t]->GetSurfaceLevel(0,&o))||!o)return false;
  const bool ok=SUCCEEDED(o->GetDesc(&q))&&SUCCEEDED(d->SetRenderTarget(0,o));o->Release();return ok;
 };
 bool complete=true;
 auto into=[&](int t,int from,IDirect3DPixelShader9* ps,float x,float y){
  D3DSURFACE_DESC q;if(!complete||!target(t,q)){complete=false;return;}
  D3DVIEWPORT9 v={0,0,q.Width,q.Height,0,1};d->SetViewport(&v);sam(0,rt[from],false,2);
  float k[4]={x,y,0,0};complete=SUCCEEDED(d->SetPixelShader(ps))&&SUCCEEDED(d->SetPixelShaderConstantF(0,k,1))&&
      SUCCEEDED(quadUP(d,-1.f/q.Width,1.f/q.Height));
 };
 // onepass: each soft picture in one go instead of two; the wide one only counts at night (PS_HAZE has it times lens.z); the two means of one dot, which run over a second, take turns.
 const bool one=T_onepass>.5f;static bool odd=false;odd=!odd;
 if(one){into(2,0,psoft,1/170.f,1/80.f);if(f.night>0)into(5,2,psoft,1/60.f,1/34.f);}
 else{into(1,0,pblur,1/170.f,0);into(2,1,pblur,0,1/80.f);into(4,2,pblur,1/60.f,0);into(5,4,pblur,0,1/34.f);}
 into(6,0,plamp,1/240.f,f.night);into(7,6,pblur,0,1/135.f);
 rs(D3DRS_ALPHABLENDENABLE,TRUE);
 static P seenAt={};const bool cut=(f.cam-seenAt).len()>6;seenAt=f.cam;static bool both=true;both|=cut||!one;if(both||odd)into(3,2,pmean,cut?1.f:both?.05f:.0975f,0);
 if(!complete){abortPass();return;}
 const P c0={vp[0],vp[4],vp[8]},c1={vp[1],vp[5],vp[9]},c2={vp[2],vp[6],vp[10]},look={vp[3],vp[7],vp[11]};
 const float za=c2.dot(look)/std::max(1e-6f,look.dot(look)),zb=vp[14]-za*vp[15];
 const P tx1=c0*(1/std::max(1e-6f,c0.dot(c0))),ty1=c1*(1/std::max(1e-6f,c1.dot(c1)));
 const P eye=Sync::camera();
 if(both||!odd){D3DSURFACE_DESC q;if(!target(9,q)){abortPass();return;}D3DVIEWPORT9 v={0,0,1,1,0,1};d->SetViewport(&v);sam(0,rt[0],false,2);sam(1,zt,false,1);sam(2,rt[3],false,1);
 const float share=cut?1.f:both?.06f:.1164f;const float k[5][4]={{share,f.night,w.bliz,hashf(UINT(frames)*31u+7u)},{cut?1.f:both?.0036f:.0072f},{look.x,look.y,look.z,0},{tx1.x,tx1.y,tx1.z,0},{ty1.x,ty1.y,ty1.z,0}};if(FAILED(d->SetPixelShader(psky))||FAILED(d->SetPixelShaderConstantF(0,k[0],5))||FAILED(quadUP(d,-1,1))){abortPass();return;}}
 both=false;if(FAILED(d->SetRenderTarget(0,back))){abortPass();return;}
 {back->Release();D3DVIEWPORT9 whole={0,0,g_bbW,g_bbH,0,1};d->SetViewport(&whole);}
 if(roofs.dirty&&lidTex){D3DLOCKED_RECT r;if(SUCCEEDED(lidTex->LockRect(0,&r,nullptr,D3DLOCK_DISCARD))){for(int y=0;y<Shelter::N;y++){float* o=(float*)((BYTE*)r.pBits+y*r.Pitch);for(int x=0;x<Shelter::N;x++){o[2*x]=roofs.g->lid[y][x]*.25f;o[2*x+1]=roofs.g->c[y][x]*(1/255.f);}}lidTex->UnlockRect(0);roofs.dirty=false;}}
 const float thick=density(),blow=sat((w.wind.len()-5.6f)*.16f)*T_blow;
 if(mark)mark(1);if(T_clock>0)CardClock::tick(d,1);
 if(thick>1e-5f||blow>.01f){
  sam(0,zt,false,1);sam(1,rt[2],false,2);sam(2,rt[3],false,1);sam(3,mist,true,2);sam(4,rt[5],false,2);sam(5,rt[7],false,2);sam(6,rt[0],false,2);sam(7,lidTex,false,1);sam(8,rt[9],false,1);
  float zg,ff;static float street=14;if(Snow::Land::peek(eye.x,eye.y,zg,ff))street+=(zg-street)*.05f;
  const P wd=w.wind*(1/std::max(.1f,w.wind.len()));
  float k[15][4]={{za,zb,f.night,street},{eye.x,eye.y,eye.z,bend()},{look.x,look.y,look.z,airLeft<1?1.f:0.f},{tx1.x,tx1.y,tx1.z,0},{ty1.x,ty1.y,ty1.z,0},{thick,170.f,w.bliz,w.gust},{wd.x,wd.y,blow,0},
   {float(sheet[0]),float(sheet[1]),nb>0&&Headlamp::on()&&f.night>0?1.f:0.f,T_hcut>.5f?0.f:1.f},{float(lidTex&&roofs.ready?roofs.g->x:1<<20),float(roofs.g->y),1.f/Shelter::N,sat((roofs.overhead-.5f)*2.5f)}};
  const P lag=eye-f.cam;for(int i=0;i<3;i++){const bool is=i<nb&&Headlamp::on();const P q=is?beams[i].p-lag:P{0,0,-900},a=is?beams[i].d:P{0,0,-1};k[9+i][0]=q.x;k[9+i][1]=q.y;k[9+i][2]=q.z;k[9+i][3]=is?f.night*Headlamp::T_haze*sat(3.2f-q.len()*.06f):0;k[12+i][0]=a.x;k[12+i][1]=a.y;k[12+i][2]=a.z;}
  const bool hair=hairTex&&hairAt==g_presents;static const float none[4]={2,2,-1,-1};if(hair)sam(9,hairTex,false,1);d->SetPixelShaderConstantF(15,hair?hairRect:none,1);
  if(FAILED(d->SetPixelShader(phaze))||FAILED(d->SetPixelShaderConstantF(0,k[0],15))||FAILED(quadUP(d,-1.f/g_bbW,1.f/g_bbH)))PassLog::fail(PassLog::Haze);
  else ++PassLog::sum.haze;
  if(hair)d->SetTexture(9,nullptr);
 }
 // particles: soft light from the blurred picture, hidden by the depth they read
 const auto &powder=Later::on?Later::ready[0]:Storm::powder,&grains=Later::on?Later::ready[1]:Storm::grains,&glints=Later::on?Later::ready[2]:Storm::glints;
 if(mark)mark(2);if(T_clock>0)CardClock::tick(d,2);
 const float p[2][4]={{1.f/g_bbW,1.f/g_bbH,f.night,3.6f},{za,zb,0,0}},hard[4]={1.f/g_bbW,1.f/g_bbH,f.night,30.f};
 sam(1,rt[2],false,2);sam(2,zt,false,1);sam(3,rt[3],false,1);sam(4,rt[9],false,1);d->SetPixelShaderConstantF(0,p[0],2);
 if(!powder.empty()||!grains.empty()||!glints.empty()){
  d->SetVertexShader(vpuff);d->SetVertexShaderConstantF(0,vp,4);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);d->SetPixelShader(ppuff);
  Lamps::bind(d);sam(5,mist,true,2);{const float g[4]={Lamps::on?T_lamp:0.f,0,0,0};d->SetPixelShaderConstantF(2,g,1);}
  if(!powder.empty()&&tex[5]&&tex[5]!=tex[6]){sam(0,tex[5],false,2);quads(d,powder);}
  if(!grains.empty()){d->SetPixelShaderConstantF(0,hard,1);sam(0,atlas,false,2);quads(d,grains);d->SetPixelShaderConstantF(0,p[0],1);}
  if(!glints.empty()){const float bright[4]={hard[0],hard[1],0,30.f};d->SetPixelShaderConstantF(0,bright,1);sam(0,atlas,false,2);quads(d,glints);d->SetPixelShaderConstantF(0,p[0],1);}
 }
 if(SceneFocus::back){
  SceneFocus::finish(d);
  rs(D3DRS_ALPHABLENDENABLE,TRUE);
  sam(1,rt[2],false,2);sam(2,zt,false,1);sam(3,rt[3],false,1);d->SetPixelShaderConstantF(0,p[0],2);
 }
 if(mark)mark(3);if(T_clock>0)CardClock::tick(d,3);
 if(f.fall>0&&T_flake>0&&part(1)){
  const DWORD v0=D3DVERTEXTEXTURESAMPLER0;d->SetTexture(v0,lidTex);
  d->SetSamplerState(v0,D3DSAMP_MINFILTER,1);d->SetSamplerState(v0,D3DSAMP_MAGFILTER,1);d->SetSamplerState(v0,D3DSAMP_MIPFILTER,0);d->SetSamplerState(v0,D3DSAMP_ADDRESSU,3);d->SetSamplerState(v0,D3DSAMP_ADDRESSV,3);
  sam(0,atlas,false,2);sam(4,rt[9],false,1);d->SetVertexShader(vflake);d->SetPixelShader(pflake);d->SetVertexDeclaration(decl);d->SetStreamSource(0,vb,0,sizeof(Seed));d->SetIndices(ib);
  float k[59][4]={};memcpy(k,vp,64);
  const P R=c0.unit(),U=c1.unit(),D=look.unit();const float tany=sqrtf(ty1.dot(ty1));
  auto put=[&](int i,P v,float q){k[i][0]=v.x;k[i][1]=v.y;k[i][2]=v.z;k[i][3]=q;};
  put(4,eye,clock);put(8,camVel,.45f*T_shutter);
  const P shift=eye-f.cam;
  for(int i=0;i<8;i++)put(18+i,speed(i),0);
  for(int i=0;i<12;i++)put(26+i,i<nl?lamps[i].p-shift:P{0,0,-900},i<nl?1.f:0.f);
  for(int i=0;i<4;i++){put(38+i,i<nb?beams[i].p-shift:P{0,0,-900},i<nb?1.f:0.f);put(42+i,i<nb?beams[i].d:P{0,0,1},0);}
  k[46][0]=float(roofs.ready?roofs.g->x:1<<20);k[46][1]=float(roofs.g->y);k[46][2]=1.f/Shelter::N;
  k[48][0]=float(sheet[0]);k[48][1]=float(sheet[1]);k[48][2]=whirl();
  for(int i=0;i<3;i++){const bool is=i<nc;const Cabin& q=cabins[i];put(49+3*i,is?q.at-shift-f.cam:P{0,0,-900},is?q.wide:0);put(50+3*i,is?q.a:P{1,0,0},is?q.front:0);put(51+3*i,is?q.b:P{0,1,0},is?q.back:0);k[58][i]=is?q.top:0;}
  const double at[3]={eye.x,eye.y,eye.z};
  for(int l=2;l>=0;l--){
   const float box=layer[l].box;float left=amount(l)*T_flake*(l==0?3.8f:l==1?13.f:10.f);
   put(5,R,box);put(6,U,layer[l].scale*(1+.22f*w.bliz));put(7,D,tany*2/g_bbH);
   k[9][0]=f.night;k[9][1]=.85f*w.bliz;k[9][2]=(l==2?.70f:.95f)*(1+.1f*w.bliz);k[9][3]=1+1.6f*w.bliz;
   for(int i=0;i<8;i++)for(int a=0;a<3;a++){double q=(off[i][a]-at[a])/box;k[10+i][a]=float(q-floor(q));}
   for(int r=0;r<20&&left>.01f;r++,left-=1){
    k[47][0]=.37f*r+.13f*l;k[47][1]=.61f*r;k[47][2]=.83f*r;d->SetVertexShaderConstantF(0,k[0],59);
    d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,8192*4,0,UINT(8192*std::min(1.f,left))*2);
   }
  }
  d->SetTexture(v0,nullptr);
 }
 if(mark)mark(4);if(T_clock>0)CardClock::tick(d,4);
 for(DWORD i=0;i<9;i++)d->SetTexture(i,nullptr);zt->Release();
 cpu+=nowMs()-began;
}

// ========================================================= Remix =========================================================
static remixapi_MaterialHandle flakeMat=nullptr,mistMat=nullptr,looseMat=nullptr;
static bool rayMaterial(remixapi_MaterialHandle& h,IDirect3DTexture9* t,uint64_t id){
 if(h)return true;if(!t)return false;
 remixapi_MaterialInfoGameTexturesEXT gt={};gt.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_GAME_TEXTURES_EXT;gt.colorTexture=t;gt.colorIsEmissive=1;
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.pNext=&gt;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.8f;
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365753000000ull+id;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";
 mi.emissiveIntensity=1.f;mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=0;
 return g_rx->CreateMaterial(&mi,&h)==REMIXAPI_ERROR_CODE_SUCCESS;
}
struct Soup{                                                    // quads for the ray tracer; what never changes in a vertex is written once
 std::vector<remixapi_HardcodedVertex> v;size_t n=0;
 remixapi_HardcodedVertex* more(size_t k){if(n+k>v.size()){remixapi_HardcodedVertex z={};z.normal[2]=1;v.resize(std::max(n+k,v.size()+4096),z);}n+=k;return &v[n-k];}
 void quad(P p,P x,P y,int cell,DWORD c){
  const float u=(cell&3)*.25f,t=(cell>>2)*.25f;auto* o=more(4);const P q[4]={p-x-y,p+x-y,p+x+y,p-x+y};static const float a[]={.004f,.246f,.246f,.004f},b[]={.004f,.004f,.246f,.246f};
  for(int i=0;i<4;i++){memcpy(o[i].position,&q[i],12);o[i].texcoord[0]=u+a[i];o[i].texcoord[1]=t+b[i];o[i].color=c;}}
};
static const UINT* quadList(size_t count){static std::vector<UINT> t;for(size_t i=t.size()/6;i<count;i++)for(UINT c:{0,1,2,0,2,3})t.push_back(UINT(i*4)+c);return t.data();}
static remixapi_MeshHandle sendQuads(const remixapi_HardcodedVertex* v,size_t n,const UINT* list,remixapi_MaterialHandle mat,uint64_t id){
 if(!n)return nullptr;Lap lap1(UPLOAD);
 remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=v;tri.indices_values=list;tri.vertices_count=UINT(n);tri.indices_count=UINT(n/4*6);tri.material=mat;
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=id;me.surfaces_count=1;me.surfaces_values=&tri;remixapi_MeshHandle h=nullptr;
 return g_rx->CreateMesh(&me,&h)==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
static remixapi_MeshHandle rayMesh(const std::vector<Vtx>& b,remixapi_MaterialHandle mat,uint64_t id){     // b: 4 corners per quad
 if(b.empty())return nullptr;static Soup desk;desk.n=0;{Lap lap1(UPLOAD);auto* o=desk.more(b.size());for(auto& q:b){memcpy(o->position,&q.p,12);o->texcoord[0]=q.u;o->texcoord[1]=q.v;o->color=q.c;o++;}}
 const auto h=sendQuads(desk.v.data(),desk.n,quadList(b.size()/4),mat,id);// Keep the storm's upload buffer warm across frames, bounded on 32-bit hosts.
 static DWORD lastHeavy=0;
 if(desk.n>40000)lastHeavy=GetTickCount();
 if(desk.v.capacity()>4194304/sizeof(remixapi_HardcodedVertex)||
    (desk.v.size()>40000&&GetTickCount()-lastHeavy>2000))std::vector<remixapi_HardcodedVertex>().swap(desk.v);
 return h;
}
static int drawn=0;
static void show(remixapi_MeshHandle h,P at,float emit){
 if(!h)return;drawn++;Lap lap1(DRAWS);
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestCompareOp=7;bl.alphaBlendEnabled=1;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;
 bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 remixapi_InstanceInfoD3DOverridesEXT ov={};ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;ov.modifierFlags=1;ov.emissiveScale=emit;bl.pNext=&ov;
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=h;ob.doubleSided=TRUE;
 ob.categoryFlags=REMIXAPI_INSTANCE_CATEGORY_BIT_PARTICLE|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP;
 auto& t=ob.transform.matrix;t[0][0]=t[1][1]=t[2][2]=1;t[0][3]=at.x;t[1][3]=at.y;t[2][3]=at.z;g_rx->DrawInstance(&ob);
}
// Three layers for the middle distance and two for the far one, each a second time in a blizzard. A layer is a lattice of boxes that slides with
// the snow; a box is one object that only moves, built once. All are put together from 8 cubes of flakes (Fleck) in a fixed order.
// Where a roof is near, or in the car one sits in, a box cannot be used: there the roofs' thread picks the same flakes one by one, without
// those that will lie under the roof, for the part of space in view. The result goes to the ray tracer a piece a frame and replaces the boxes
// when all of it has arrived. So a layer never shows a flake twice or loses one, and the number of objects stays under `most`.
struct Fleck{P at,x,y;DWORD c;int cell;};
static std::vector<Fleck> fleck[2][8];static std::vector<Vtx> sheets;
static int kindOf(int level,int of,int n){return int(hashf(UINT(n*31+of*977+level*4099+5))*(level==2?3.99f:7.99f));}      // level 2: block n of box `of`; 1: cube n of a block of kind `of`
static P corner8(int n){return {float(n&1),float((n>>1)&1),float(n>>2)};}
static P cubeIn(int n){return corner8(n>>3)*2.f+corner8(n&7);}                                 // cube 0..63 of a box, in cubes
static int cubeKind(int box,int n){return kindOf(1,kindOf(2,box,n>>3),n&7);}
static const float boxSize[2]={40,45},cubeSize[2]={10,11.25f};       // near and far layers; the far lattice repeats after 2 boxes, 8 kinds of them
static void flecks(){
 for(int w1=0;w1<2;w1++)for(int v=0;v<8;v++)for(UINT i=0;i<UINT(w1?61:469);i++){
  float s[8];for(UINT k=0;k<8;k++)s[k]=hashf(9000000+(w1*8+v)*8000+i*8+k);
  const float r=(w1?.018f:.0070f)+(w1?.026f:.0085f)*s[3]*s[3]*s[3],a=6.2831f*s[0];const P lean=P{.5f*(s[1]-.5f),.5f*(s[2]-.5f),1}.unit(),x=lean.cross({cosf(a),sinf(a),0}).unit(),y=lean.cross(x);
  fleck[w1][v].push_back({P{s[4],s[5],s[6]}*cubeSize[w1],(s[5]>.5f?x:y)*(.95f*r),lean*(r*(1+.18f*s[7])),col(1,1,1,(w1?.65f:.85f)*(.65f+.35f*s[7])),w1||s[7]<.80f?14:cellOf(.5f*s[3],s[7])});
 }
}
struct Kept{P at;BYTE far1,kind;unsigned short n;};                 // a flake left in, and where the anchor sees it
static UINT serial=0;
static constexpr size_t onePiece=3500;
static void layOut(const Kept* k,size_t count,std::vector<remixapi_HardcodedVertex>& vv){    // straight into the ray tracer's own vertices, any thread
 vv.assign(count*4,remixapi_HardcodedVertex{});
 static const float su[]={-1,1,1,-1},sv[]={-1,-1,1,1},tu[]={.004f,.246f,.246f,.004f},tv[]={.004f,.004f,.246f,.246f};
 for(size_t i=0;i<count;i++){const Fleck& q=fleck[k[i].far1][k[i].kind][k[i].n];const float u=(q.cell&3)*.25f,v=(q.cell>>2)*.25f;
  for(int c=0;c<4;c++){auto& o=vv[i*4+c];const P p=k[i].at+q.x*su[c]+q.y*sv[c];memcpy(o.position,&p,12);o.normal[2]=1;o.texcoord[0]=u+tu[c];o.texcoord[1]=v+tv[c];o.color=q.c;}}
}
static remixapi_MeshHandle flakeMesh(const std::vector<remixapi_HardcodedVertex>& v){
 if(v.size()<=onePiece*4)return sendQuads(v.data(),v.size(),quadList(onePiece),flakeMat,0x4956365f00000000ull+(++serial));
 std::vector<UINT> list;list.reserve(v.size()/4*6);for(UINT i=0;i<UINT(v.size());i+=4)for(UINT c:{0,1,2,0,2,3})list.push_back(i+c);return sendQuads(v.data(),v.size(),list.data(),flakeMat,0x4956365f00000000ull+(++serial));
}
// The whole boxes, 1 to 9 MB each: laid out by the roofs' thread, sent off one at a time and well apart. Until one has arrived its flakes are picked like those beside a roof.
struct Crate{volatile LONG state=0;bool far1=false;int kind=0;std::vector<remixapi_HardcodedVertex> v;double took=0;      // state 0 free, 1 asked, 2 laid out
 void pack(){
  const double t0=nowMs();
  std::vector<Kept> k;k.reserve(kind==8?31500:far1?4000:30100);                                   // kind 8: the eight far boxes in one
  for(int b=kind==8?0:kind;b<=(kind==8?7:kind);b++)for(int n=0;n<64;n++){const int c=cubeKind(b,n);const P o=(kind==8?corner8(b)*45.f:P{})+cubeIn(n)*cubeSize[far1];for(size_t i=0;i<fleck[far1][c].size();i++)k.push_back({o+fleck[far1][c][i].at,BYTE(far1),BYTE(c),(unsigned short)i});}
  layOut(k.data(),k.size(),v);took=nowMs()-t0;}
};
static Crate crate;
struct Cell3{int x,y,z;bool operator==(const Cell3& o)const{return x==o.x&&y==o.y&&z==o.z;}};
struct Layer2{
 int kind;bool far1;double o[3];                                 // the lattice's origin; it only ever moves on
 std::vector<remixapi_MeshHandle> now,next;Cell3 anchor={},coming={};std::vector<Cell3> held,taking;P dir={},eye={};bool set=false;float made=-99;
 P world(Cell3 c)const{const double b=boxSize[far1];return {float(o[0]+c.x*b),float(o[1]+c.y*b),float(o[2]+c.z*b)};}
};
static Layer2 layers[10]={{1,false},{3,false},{6,false},{2,true},{5,true},{1,false},{3,false},{6,false},{2,true},{5,true}};
static float reachOf(bool far1){return far1?72-14*w.bliz:27-3*w.bliz;}
static P sideways(P d){return P{d.y,-d.x,0}.unit();}
struct Mask{                                                     // one layer at a time: asked by the drawing thread, picked and laid out by the roofs' thread, sent off a piece a frame
 volatile LONG state=0;int layer=-1;size_t sent=0;std::vector<Kept> kept;std::vector<remixapi_HardcodedVertex> piece;         // state 0 idle, 1 pick, 2 a piece is ready, 3 the next piece
 void more(){const size_t k=std::min(onePiece,kept.size()-sent);layOut(kept.data()+sent,k,piece);sent+=k;}
std::vector<Cell3> boxes;
 P base={},step={},eye={},pace={},dir={};float reach=0,half=0,life=0;bool cabin=false;      // base: the anchor at half the life of the result
 P edge[4]={};                                                   // the four sides of the view, 15 degrees farther out
 void frame(float half1,float half2){const P a=sideways(dir),b=a.cross(dir);const float x=half1+.262f,y=half2+.262f;edge[0]=dir*sinf(x)+a*cosf(x);edge[1]=dir*sinf(x)-a*cosf(x);edge[2]=dir*sinf(y)+b*cosf(y);edge[3]=dir*sinf(y)-b*cosf(y);}
 bool sees(P d,float r)const{for(auto& e:edge)if(d.dot(e)<-r)return d.dot(d)<(6+r)*(6+r);return true;}      // d: seen from the eye
 void pick(){
  const bool far1=layers[layer].far1;const float size=boxSize[far1],cube=cubeSize[far1],full=far1?1e6f:reach-7;kept.clear();
  for(auto& b:boxes){
   const P o=base+P{float(b.x),float(b.y),float(b.z)}*size;const int box=far1?(b.x&1)|(b.y&1)<<1|(b.z&1)<<2:0;       // counted from the anchor, which is even
   for(int n=0;n<64;n++){
    const P a=o+cubeIn(n)*cube,m=a+P{cube,cube,cube}*.5f;if((m-eye).len()>reach+.87f*cube||!sees(m-eye,.87f*cube))continue;
    const int is=roofs.over(a,a+P{cube,cube,cube});if(is==2)continue;const int v=cubeKind(box,n);const auto& list=fleck[far1][v];
    for(size_t i=0;i<list.size();i++){
     const P p=a+list[i].at,r=p-eye;const float d=r.len(),own=.13f+.618034f*float(i)-floorf(.13f+.618034f*float(i));
     if(d>reach||(d>full&&own>(reach-d)*(1/7.f)))continue;if(d>6&&!sees(r,0))continue;
     if(is&&roofs.hidden(p,own))continue;
     if(cabin){const P go=step-pace;const float g=go.dot(go),t=g>.01f?std::max(-half,std::min(half,-r.dot(go)/g)):0;if((r+go*t).len()<1.7f)continue;}      // would fly through the cabin
     kept.push_back({p-base,BYTE(far1),BYTE(v),(unsigned short)i});if(kept.size()>=24000)return;
    }
   }
  }
 }
};
static Mask mask;static void pickMask(){if(crate.state==1){crate.pack();InterlockedExchange(&crate.state,2);}if(mask.state==1){mask.pick();mask.sent=0;mask.more();InterlockedExchange(&mask.state,2);}else if(mask.state==3){mask.more();InterlockedExchange(&mask.state,2);}}
static int maskedLayers=0,pieces=0;static float cycle=.4f,late=.2f;static constexpr int most=58;
static void distant(float emit){
 Lap lap1(LAYERS); static remixapi_MeshHandle boxes[2][9]={};static std::vector<std::pair<remixapi_MeshHandle,UINT>> old;static UINT frame=0;static bool begun=false;frame++;
 if(!begun){begun=true;flecks();for(auto& l:layers)for(int a=0;a<3;a++)l.o[a]=(&f.cam.x)[a]+90*hashf(UINT(&l-layers)*3+a+55);roofs.also=pickMask;}
 for(size_t i=0;i<old.size();)if(frame-old[i].second>4){g_rx->DestroyMesh(old[i].first);old[i]=old.back();old.pop_back();}else i++;
 auto drop=[&](std::vector<remixapi_MeshHandle>& v){for(auto h:v)if(h)old.push_back({h,frame});v.clear();};
 const float ty=w.fov>18&&w.fov<100?tanf(w.fov*.008726646f)*1.04f:1.f,tx=ty*1.78f;
 const P side[5]={f.dir,(f.dir*tx+right).unit(),(f.dir*tx-right).unit(),(f.dir*ty+up).unit(),(f.dir*ty-up).unit()};
 auto gap=[&](P m,float s){return P{std::max(std::max(m.x,-m.x-s),0.f),std::max(std::max(m.y,-m.y-s),0.f),std::max(std::max(m.z,-m.z-s),0.f)}.len();};
 auto seen=[&](P m,float q){for(auto& s:side)if(s.x*(s.x>0?m.x+q:m.x)+s.y*(s.y>0?m.y+q:m.y)+s.z*(s.z>0?m.z+q:m.z)<0)return false;return true;};
 static P lastDir={},turn={};if(dt>.001f){turn=turn+((f.dir-lastDir)*(1/dt)-turn)*.3f;lastDir=f.dir;}
 const float low=f.cam.z-(f.cam.z<30?7.f:30.f);
 // what the roofs' thread has laid out goes off, one piece a frame
 static float boxAt=-99;bool sentNow=false;if(clock<boxAt)boxAt=clock;
 if(crate.state==2&&mask.state!=2&&clock-boxAt>1.2f){const double t0=nowMs();const size_t n0=crate.v.size()/4;boxes[crate.far1][crate.kind]=flakeMesh(crate.v);Log("storm: a box of %u flakes arrived, %.1f ms to send, %.1f ms laid out on the side",UINT(n0),nowMs()-t0,crate.took);std::vector<remixapi_HardcodedVertex>().swap(crate.v);boxAt=clock;sentNow=true;InterlockedExchange(&crate.state,0);}
 auto have=[&](bool far1,int kind){if(boxes[far1][kind])return true;if(crate.state==0){crate.far1=far1;crate.kind=kind;InterlockedExchange(&crate.state,1);SetEvent(roofs.bell);}return false;};
 if(have(false,0))have(true,8);
 if(mask.state==2){
  Layer2& l=layers[mask.layer];if(auto h=flakeMesh(mask.piece))l.next.push_back(h);sentNow=true;
  if(mask.sent<mask.kept.size()){InterlockedExchange(&mask.state,3);SetEvent(roofs.bell);}      // as often as the wind and one's own speed ask for
  else{
   drop(l.now);l.now.swap(l.next);l.anchor=l.coming;l.held.swap(l.taking);l.dir=mask.dir;l.eye=mask.eye;l.set=true;const float now=clock;
   if(now-l.made<4)cycle+=(std::min(1.5f,now-l.made)-cycle)*.2f;l.made=now;late+=(std::min(1.f,now-mask.life)-late)*.2f;InterlockedExchange(&mask.state,0);}
 }
 struct Still{float d;P at;bool far1;int kind;};static std::vector<Still> still;still.clear();maskedLayers=pieces=0;
 int want=-1;float oldest=1e9f;static std::vector<Cell3> need[10];
 for(int c=0;c<10;c++){
  Layer2& l=layers[c];const bool again=c>4,far1=l.far1;const P v=speed(l.kind);for(int a=0;a<3;a++)l.o[a]+=(&v.x)[a]*dt;
  const int k=c%5;need[c].clear();                              // heavier snow switches more layers on
  if(roofs.sky>(far1?40.f:reachOf(false)+2)||amount(far1?2:1)*T_flake*(far1?2:3)-(far1?k-3:k)<=.05f||(again&&w.bliz<=.45f)){drop(l.now);l.set=false;continue;}
  const float size=boxSize[far1],reach=reachOf(far1);const int grid=far1?2:1;const float big=size*grid;
  auto lo=[&](int a){return int(floor(((&f.cam.x)[a]-reach-l.o[a])/big));};auto hi=[&](int a){return int(floor(((&f.cam.x)[a]+reach-l.o[a])/big));};
  struct Near{Cell3 c;P at;float d;};static std::vector<Near> bigs;bigs.clear();bool masks=false;
  for(int x=lo(0);x<=hi(0);x++)for(int y=lo(1);y<=hi(1);y++)for(int z=lo(2);z<=hi(2);z++){
   const Cell3 b={x*grid,y*grid,z*grid};const P at=l.world(b);if(at.z+big<low)continue;const float d=gap(at-f.cam,big);if(d>reach)continue;bigs.push_back({b,at,d});
   if(!far1){masks|=!boxes[0][0]||roofs.touches(at,at+P{big,big,big})||(inside&&d<3);continue;}
   const bool whole=boxes[1][8]!=nullptr;
   if(!whole||roofs.touches(at,at+P{big,big,big})||(inside&&d<3))for(int n=0;n<8;n++){                   // of the far layers only the boxes a roof reaches into
    const P q=corner8(n),p=at+q*size;const float e=gap(p-f.cam,size);if(e<=reach&&p.z+size>=low&&(roofs.touches(p,p+P{size,size,size})||(inside&&e<3)||(!boxes[1][n]&&(!whole||!have(true,n)))))need[c].push_back({b.x+int(q.x),b.y+int(q.y),b.z+int(q.z)});}
  }
  if(!far1&&masks)for(auto& b:bigs)need[c].push_back(b.c);
  const bool usable=l.set&&!need[c].empty()&&f.dir.dot(l.dir)>.90f&&(f.cam-l.eye).len()<20;       // after a cut or a quick turn the plain boxes stand in
  if(need[c].empty()){if(l.set){drop(l.now);l.set=false;}}
  else{maskedLayers++;const float score=usable?l.made+(far1?.5f:0)-60*(1-f.dir.dot(l.dir)):l.made-1000;if(score<oldest){oldest=score;want=c;}}
  const bool covered=inside||roofs.overhead>.35f;                 // there no plain box may stand in: rather a few flakes too few at the side for a moment than snow indoors
  if(usable||(covered&&l.set)){const P at=l.world(l.anchor);for(auto h:l.now){show(h,at,emit);pieces++;}}
  auto held=[&](Cell3 q){if(!usable&&!covered)return false;for(auto& h:usable?l.held:need[c])if(h==q)return true;return false;};
  for(auto& b:bigs){
   if(!far1){if(!held(b.c)&&seen(b.at-f.cam,size))still.push_back({b.d,b.at,false,0});continue;}
   bool whole=true;bool in[8];for(int n=0;n<8;n++){const P q=corner8(n);in[n]=held({b.c.x+int(q.x),b.c.y+int(q.y),b.c.z+int(q.z)});whole&=!in[n];}
   if(whole){if(seen(b.at-f.cam,big))still.push_back({b.d,b.at,true,8});continue;}
   for(int n=0;n<8;n++)if(!in[n]){const P p=b.at+corner8(n)*size;const float d=gap(p-f.cam,size);if(d<=reach&&p.z+size>=low&&seen(p-f.cam,size))still.push_back({d,p,true,n});}
  }
 }
 // the next layer to be picked: the one waiting longest, those without a result first
 if(want>=0&&mask.state==0&&roofs.ready&&(oldest<clock-std::max(.2f,std::min(.9f,std::min(1.7f/std::max(.1f,P{w.wind.x,w.wind.y,0}.len()*.8f),6/std::max(.1f,camVel.len()))))||oldest>clock+1)){
  Layer2& l=layers[want];const float ahead=late+.5f*cycle;const P v=speed(l.kind);mask.layer=want;mask.life=clock;mask.half=.5f*cycle+.1f;
  l.coming=need[want][0];l.coming.x&=~1;l.coming.y&=~1;l.coming.z&=~1;l.taking=need[want];mask.boxes.clear();
  P dir=f.dir+turn*std::min(.35f,ahead);mask.dir=dir.len()>.3f?dir.unit():f.dir;if(mask.dir.dot(f.dir)<.90f)mask.dir=(f.dir*1.2f+mask.dir).unit();
  mask.frame(atanf(tx),atanf(ty));
  P go=camVel*ahead;const float far2=go.len();if(far2>16)go=go*(16/far2);mask.eye=f.cam+go;mask.pace=camVel;mask.step=v;mask.base=l.world(l.coming)+v*ahead;
  mask.reach=l.far1?reachOf(true):reachOf(false)+1.5f+std::min(4.f,far2*.5f);mask.cabin=inside;
  for(auto& q:l.taking)mask.boxes.push_back({q.x-l.coming.x,q.y-l.coming.y,q.z-l.coming.z});
  InterlockedExchange(&mask.state,1);SetEvent(roofs.bell);
 }
 // the plain boxes, the farthest left out if there should ever be too many
 const size_t room=size_t(std::max(8,most-4-pieces));if(still.size()>room){std::nth_element(still.begin(),still.begin()+room,still.end(),[](const Still& a,const Still& b){return a.d<b.d;});still.resize(room);}
 for(auto& q:still)show(boxes[q.far1][q.kind],q.at,emit);
}
// Snow within 7.5 m, laid out anew every frame. It runs beside the drawing thread: asked for as soon as the frame's wind, lamps and cars are known,
// fetched when the flakes are drawn. Should the helper not have begun by then, the drawing thread does it itself.
static Soup closeUp;
static void closeSnow(){
 closeUp.n=0;const float box=layer[0].box;const int total=int(std::min(16384.f,8192*1.6f*amount(0)*T_flake));P push;const float A=whirl();
 // sorted by their eight speeds, so that four at a time can be tested against the view
 struct Bed{float a[5][16384];UINT own[16384];int from[9];};static Bed* bed=nullptr;
 if(!bed){bed=new Bed;int m=0;for(int k=0;k<8;k++){bed->from[k]=m;for(UINT i=0;i<16384;i++)if(int(hashf(i*7+3)*7.999f)==k){for(UINT c=0;c<5;c++)bed->a[c][m]=hashf(i*7+(c<3?c:c+1));bed->own[m++]=i;}}bed->from[8]=m;}
 const Bed& B=*bed;
 float o[8][3];const double at[3]={f.cam.x,f.cam.y,f.cam.z};P v[8];
 for(int i=0;i<8;i++){v[i]=speed(i);for(int a=0;a<3;a++){double q=(off[i][a]-at[a])/box;o[i][a]=float(q-floor(q));}}
 const float ty=w.fov>18&&w.fov<100?tanf(w.fov*.008726646f)*1.06f+.03f:1.f,tx=ty*1.78f,px=ty/540.f,swing=1+1.6f*w.bliz;const P aim=f.dir;
 bool shine=false;for(int i=0;i<nl;i++)shine|=lamps[i].p.x*lamps[i].p.x+lamps[i].p.y*lamps[i].p.y<170;for(int i=0;i<nb;i++)shine|=beams[i].p.dot(beams[i].p)<32*32;
 auto all=[](float v){return _mm_set1_ps(v);};const __m128 one4=all(1),half=all(.5f),size4=all(box),bits=_mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)),room=all(.3f+.5f*A),near4=all(.2f),far4=all(.5f*box),round2=all((.5f*box+1.6f*A)*(.5f*box+1.6f*A));
 for(int k=0;k<8;k++)for(int j=B.from[k],end=j+int((B.from[k+1]-j)*(total/16384.f));j<end;j+=4){
  auto place=[&](int c){__m128 t=_mm_add_ps(_mm_loadu_ps(B.a[c]+j),all(o[k][c]));t=_mm_sub_ps(t,_mm_and_ps(_mm_cmpge_ps(t,one4),one4));return _mm_mul_ps(_mm_sub_ps(t,half),size4);};
  const __m128 X4=place(0),Y4=place(1),Z4=place(2);auto along=[&](P d){return _mm_add_ps(_mm_add_ps(_mm_mul_ps(X4,all(d.x)),_mm_mul_ps(Y4,all(d.y))),_mm_mul_ps(Z4,all(d.z)));};
  const __m128 E=along(aim);__m128 in=_mm_and_ps(_mm_cmpge_ps(E,near4),_mm_cmple_ps(E,far4));if(!_mm_movemask_ps(in))continue;
  in=_mm_and_ps(in,_mm_and_ps(_mm_cmple_ps(_mm_and_ps(along(right),bits),_mm_add_ps(_mm_mul_ps(E,all(tx)),room)),_mm_cmple_ps(_mm_and_ps(along(up),bits),_mm_add_ps(_mm_mul_ps(E,all(ty)),room))));
  in=_mm_and_ps(in,_mm_cmple_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(X4,X4),_mm_mul_ps(Y4,Y4)),_mm_mul_ps(Z4,Z4)),round2));int left=_mm_movemask_ps(in);if(!left)continue;
  float xs[4],ys[4],zs[4];_mm_storeu_ps(xs,X4);_mm_storeu_ps(ys,Y4);_mm_storeu_ps(zs,Z4);
 for(int g=0;g<4;g++)if(left>>g&1){if(j+g>=end)break;
  const UINT i=B.own[j+g];P r={xs[g],ys[g],zs[g]};float e;const float u=B.a[3][j+g],q=B.a[4][j+g];r=r+sway(clock,u,q)*swing;r=r+eddy(f.cam+r,clock,A,push);e=r.dot(aim);const float size=radius(u);
  float d=r.len(),fade=sat((.5f-d/box)*7)*sat((e-.25f-48*size)*1.7f);if(fade<.03f||fabsf(r.dot(right))>e*tx+.05f||fabsf(r.dot(up))>e*ty+.05f||dry(f.cam+r,hashf(UINT(i)+70000)))continue;
  const float blot=sat((2.6f-e)*.5f);float rad=size*(1.15f+.22f*w.bliz)*(1+.5f*blot),one=e*px*1.7f,tiny=sat(rad/one);rad=std::max(std::min(rad,e*px*6.5f),one);
  P V=v[k]+push-camVel;V=V-r*(V.dot(r)/std::max(.01f,d*d));float vl=V.len(),run=std::min(vl*T_shutter*.45f,.10f*e);
  const float ph=clock*(1.1f+2.1f*u)+40*q,ang=ph*.55f+q*17,cs=wave(ang+quarter),sn=wave(ang),turn=sat(run/rad-.4f);
  P X=right*cs+up*sn,Y=up*cs-right*sn;
  if(turn>0){P Yv=V*(1/std::max(vl,.001f)),Xv=Yv.cross(aim).unit();Y=(Y*(1-turn)+Yv*turn).unit();X=(X*(1-turn)+Xv*turn).unit();}
  const float thin=.42f+.58f*fabsf(wave(ph*.7f+u*9+quarter)),flat=thin+(1-thin)*sat(one/rad),len=rad+.5f*run,glow=shine?lit(r):0,part1=rad/len;
  const float a=fade*(.55f+.45f*tiny)*(1-.50f*blot)*sqrtf(part1)*(.93f+.07f*part1)*.95f*(1-f.night*(.72f-1.1f*std::min(glow,.65f)));
  closeUp.quad(f.cam+r,X*(rad*flat*(1+.25f*glow)),Y*(len*(1+.25f*glow)),run>1.6f*rad||blot>.35f?14:cellOf(u,q),col(1,1,1,std::min(1.f,a*(1+.4f*glow))));
 }}
}
struct Helper{                                                  // state: 0 idle, 1 asked, 2 done, 3 at work
 volatile LONG state=0;HANDLE bell=nullptr;double busy=0;
 static DWORD WINAPI work(void* p){Helper& s=*(Helper*)p;for(;;){WaitForSingleObject(s.bell,INFINITE);if(InterlockedCompareExchange(&s.state,3,1)==1){const double t=nowMs();try{closeSnow();}catch(...){closeUp.n=0;Short::hit("near flakes");}s.busy+=nowMs()-t;InterlockedExchange(&s.state,2);}}}
 void ask(){
  if(!bell){bell=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE h=CreateThread(nullptr,65536,work,this,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);if(h)CloseHandle(h);}
  settle();InterlockedExchange(&state,1);SetEvent(bell);
 }
 void settle(){if(state==0||InterlockedCompareExchange(&state,0,1)==1)return;for(int i=0;state!=2;i++)if(i<4000)YieldProcessor();else SwitchToThread();InterlockedExchange(&state,0);}     // before anything it reads may change
 void fetch(){
  if(state==0||InterlockedCompareExchange(&state,0,1)==1){Lap lap1(CLOSE);closeSnow();return;}
  Lap lap1(WAITS);settle();
 }
};
static Helper helper;
static bool nearby(){return f.fall>0&&T_flake>0&&part(1)&&roofs.sky<9;}
static void ahead(){if(nearby())helper.ask();else helper.settle();}
// Banks of blown snow in a blizzard: big soft clouds, softened by the ray tracer where they touch things.
static void banks(){
 Lap lap1(CLOSE); sheets.clear();if(T_rxroombanks>.5f&&CamRoom::in)return;
  const float force=w.bliz*sat(w.haze*4)*T_fog;if(force<.02f||roofs.sky>24)return;
 const float side=46;
 for(UINT i=0;i<26;i++){
  double mx=hashf(i*5+3)*side+sheet[0]-f.cam.x,my=hashf(i*5+4)*side+sheet[1]-f.cam.y;
  const float x=float(mx-side*floor(mx/side+.5)),y=float(my-side*floor(my/side+.5)),e=sqrtf(x*x+y*y),fade=sat((.5f-e/side)*6)*sat((e-2.2f)*.4f);if(fade<=0)continue;
  P p={f.cam.x+x,f.cam.y+y,0};float g,ff;if(!Snow::Land::peek(p.x,p.y,g,ff))g=f.cam.z-1.7f;
  const float pulse=.55f+.45f*sinf(clock*(.5f+.6f*hashf(i))+i*2.1f),s=3.2f+3.4f*hashf(i+90),t=.6f*(hashf(i+7)-.5f);
  p.z=g+1.2f+5.5f*hashf(i*5+1);const float open=1-roofs.cover(p);if(open<.05f)continue;
  soft(sheets,p,(right*cosf(t)+up*sinf(t))*(s*1.5f),(up*cosf(t)-right*sinf(t))*(s*.75f),i,dusty(open*force*fade*pulse*(.13f+.16f*w.gust)*(1-.65f*f.night)));
 }
}
static void rayFrame(){
 const double began=nowMs();drawn=0;
 static remixapi_MeshHandle ring[4][6]={};static UINT gen=0;auto& old=ring[++gen&3];for(auto& h:old)if(h){g_rx->DestroyMesh(h);h=nullptr;}
 const float emit=(T_femit*(1-f.night)+T_femitn*f.night)*(1+.7f*w.bliz);
 auto fresh=[&](int slot,const std::vector<Vtx>& b,remixapi_MaterialHandle m,float e){if(m&&!b.empty())show(old[slot]=rayMesh(b,m,0x4956366000000000ull+uint64_t(gen)*4+slot),{0,0,0},e);};
 if(nearby()){helper.fetch();if(closeUp.n)show(old[0]=sendQuads(closeUp.v.data(),closeUp.n,quadList(closeUp.n/4),flakeMat,0x4956366000000000ull+uint64_t(gen)*4),{0,0,0},emit);}else{helper.settle();closeUp.n=0;}
 if(f.fall>0&&T_flake>0&&part(1))distant(emit*(1-.62f*f.night));
 banks();fresh(1,sheets,mistMat,glowTop);
 if(!Blow::air.empty()&&looseMat)
  show(old[5]=rayMesh(Blow::air,looseMat,0x4956366900000000ull+gen),{0,0,0},Film::T_dust*skyGlow);
 fresh(2,powder,mistMat,glowTop);fresh(3,grains,flakeMat,glowTop);
 if(!glints.empty())show(old[4]=rayMesh(glints,flakeMat,0x4956366800000000ull+gen),{0,0,0},(3.5f-1.5f*f.night)*T_spark);          // crystals in the light: brighter than the snow they lie on
 cpu+=nowMs()-began;
}
static void rays(IDirect3DDevice9* d){
 if(!atlas)atlas=readAtlas(d);
 if(!Blow::air.empty()&&Blow::picture(d))rayMaterial(looseMat,Blow::look,3);
 if(!atlas||!rayMaterial(flakeMat,atlas,1))return;
 if(tex[5]!=tex[6])rayMaterial(mistMat,tex[5],2);
 rayFrame();
}
// The ray tracer's own fog. Its weather presets hold the numbers; ours replace a few of them while winter is on.
// Remix mixes the preset of the weather before into that of the weather now, as far as the game's own change of weather has come (minutes), and
// it keeps a copy of the first one from the moment it was named. That copy still held the stock figures: with the same numbers from us the fog
// was thin at first and grew into a white-out. So after every change of ours the earlier weather is named again, and then both ends are ours.
static void volume(bool active){
 // A room uses the game's presets. Apply both edges before the 200 ms weather poll.
 static bool roomLast=false;
 const bool room=active&&T_rxroomair>.5f&&CamRoom::in;
 if(active&&!room&&!w.on){PassLog::fail(PassLog::Packet);return;} // a missing packet is not a request to clear weather
 if(room)active=false;
 struct Preset{std::string name;std::map<std::string,std::string> was;};
 static const char* keys[]={"transmittanceMeasurementDistanceMeters","transmittanceColor","singleScatteringAlbedo","nightSkyBrightness","nightSkyColor","skyIndirectRadianceScale","rayleighScattering",
  "sunIlluminance","fogSunVisibilityGain","airDensity","aerosolDensity","cloudDensity","cloudCoverageMean","cloudThickness","cloudShadowStrength"};static const int KEYS=15;
 static const char* weathers[]={"clear","smoggy","partlyCloudy","overcast","rainstorm","drizzle","foggy","thunderstorm"};      // the game's eight, in its order
 static std::vector<Preset> set;static bool read=false;static float sent=0,sentNight=0,sentSky=-1,sentDay=-1,sentInd=-1,sentSun=-1,sentAir=-1,sentCloud=-1;static DWORD at=0,due=0,last=0;static size_t turn=0;static const DWORD* before=nullptr;static const float* mixed=nullptr;
 const DWORD t=GetTickCount();if((room==roomLast&&t-at<200)||!g_rx||!g_rx->SetConfigVariable)return;at=t;roomLast=room;
 if(!read){
  read=true;WIN32_FIND_DATAA q;HANDLE h=FindFirstFileA("rtx_comp\\weather_presets\\*.conf",&q);
  if(h!=INVALID_HANDLE_VALUE){do{
   FILE* fp=fopen((std::string("rtx_comp\\weather_presets\\")+q.cFileName).c_str(),"r");if(!fp)continue;char line[300];Preset p;
   while(fgets(line,sizeof line,fp)){char* e=strstr(line," = ");if(!e)continue;*e=0;char* v=e+3;v[strcspn(v,"\r\n")]=0;
    for(auto k:keys){const size_t a=strlen(line),b=strlen(k);if(a>b&&line[a-b-1]=='_'&&!strcmp(line+a-b,k)){p.name.assign(line,a-b);p.was[k]=v;}}}
   fclose(fp);if(p.was.count(keys[0])&&p.was.count(keys[1]))set.push_back(p);
  }while(FindNextFileA(h,&q));FindClose(h);}
  if(const uintptr_t p=FindPattern("A1 ? ? ? ? 8B 0D ? ? ? ? F3 0F 10 1D"))before=*(const DWORD**)(p+1);
  if(const uintptr_t p=FindPattern("F3 0F 10 0D ? ? ? ? 8B 15 ? ? ? ? 0F 2F C1"))mixed=*(const float**)(p+4);
  Log("winter haze: %u weather presets, the game's weather %s",UINT(set.size()),before&&mixed?"found":"not found");
 }
 // The same haze as on FusionFix: how much a metre of air takes away. Gusts are left out here, every new figure costs messages to Remix.
 static float hall=0;const float deep=CamRoom::in?1.f:sat((roofs.overhead-.5f)*2.5f);if(fabsf(deep-hall)>.24f||deep<=0||deep>=1)hall=.25f*floorf(deep*4+.5f);      // in a tunnel the air is clearer
 // On FusionFix the haze begins at forty metres; Remix' air is the same everywhere, so the full figure laid a grey sheet over what is near. It keeps
 // less of it: by day RtxDayMist, at night T_rxthin, in a blizzard most of it.
 const float dark=f.night,storm=std::min(1.f,w.bliz*1.2f),keep=(T_rxclear+(1-T_rxclear)*storm)*(1-dark)+(T_rxthin+(1-T_rxthin)*.6f*storm)*dark;
 const float now=active?density(.5f)*T_rxfog*keep*(1-.25f*dark*w.bliz)*(1-.55f*hall):0,cloud=w.own?-1:std::max(w.cloud,sat(w.bliz*3));
 // At night the lamps of the game light this air with all they have, and a street of them stood in an orange wall. So the night air is thinner
 // (rxthin) and hands on less of the light it catches (RtxNightMist, 1 = all of it as before): pools around the lamps, and the street behind them.
 // The lamps of the streets are orange, and one colour of air for the whole city was brown wherever none stood near: it takes less of the red (RtxMistWhite).
 const float thinner=std::max(.05f,keep);static float sentMist=-1,sentThin=1,sentTint=-1,sentMoon=-1,sentShade=-1,sentRise=-1,sentWhite=-1;
 // RTX: snow in the sun was cream (210 203 196 of 255; FusionFix 216 218 221): the air takes blue out of a sun that is a little warm already. While the sun is high it gets as much back as white snow
 // needs to come out white; walls and faces lose the same yellow, no more. Morning and evening keep their warm light. winter_tune.txt rxwhite=0: as it was.
 auto rise=[](float a,float b,float x){x=sat((x-a)/(b-a));return x*x*(3-2*x);};const float white=T_rxwhite*floorf((g_rwHour<0?0.f:rise(8.f,9.5f,g_rwHour)*(1-rise(15.f,16.75f,g_rwHour)))*8+.5f)/8;
 // Switching presets can change both active endpoints without changing density.
 // Apply them together instead of waiting for the background round-robin.
 static DWORD previous=~0u,current=~0u;
 const bool changed=active&&before&&(before[0]!=previous||before[1]!=current);
 if(changed){previous=before[0];current=before[1];}
 const bool same=!changed&&(now==sent||(now>0&&sent>0&&fabsf(now-sent)<.04f*sent))&&(now<=0||fabsf(dark-sentNight)<.03f)&&sentMist==T_rxmist&&sentTint==T_rxtint&&sentSky==T_rxsky&&sentDay==T_rxday&&sentInd==T_rxind&&sentSun==T_rxsun&&sentMoon==T_rxmoon&&sentAir==T_rxair&&sentShade==T_rxdark&&sentRise==T_rxrise&&sentWhite==white&&fabsf(cloud-sentCloud)<.035f;
 if(!same){sentShade=T_rxdark;sentRise=T_rxrise;sentWhite=white;sentMoon=T_rxmoon;sentMist=T_rxmist;sentTint=T_rxtint;sentThin=thinner;sentSun=T_rxsun;sentAir=T_rxair;sentCloud=cloud;sent=now;sentNight=dark;sentSky=T_rxsky;sentDay=T_rxday;sentInd=T_rxind;}
 auto send=[&](const Preset& p){for(int k=0;k<KEYS;k++){auto old=p.was.find(keys[k]);if(old==p.was.end())continue;char v[64]="";const char* o=old->second.c_str();const float c=sentCloud,day=1-sentNight;auto mix=[&](float a,float b){return a+(b-a)*c;};
  bool stock=k>4&&c<0;      // on missions the light is the game's own
  if(sent>0&&!stock)switch(k){
   // Two figures that belong together: after so many metres that much is left. Remix also takes five times that distance off the sun and off the
   // light of the sky before they reach the ground, whatever the haze: with the old pair 2 % arrived, a grey street without a shadow. Now 70 %.
   case 0:sprintf(v,"%.4f",.07f/sent);break;
   case 1:{float c[3];for(int i=0;i<3;i++)c[i]=1.055f*powf(expf(-.07f*(1+.012f*i)),1/2.4f)-.055f;sprintf(v,"%.4f, %.4f, %.4f",c[0],c[1],c[2]);break;}   // what is left after that distance, as a screen colour
   case 2:{const float q=std::max(0.f,c);auto at=[&](float a,float b,float n){return (a+(b-a)*q)*(1-sentNight)+n*sentMist*sentNight;};sprintf(v,"%.4f, %.4f, %.4f",at(.970f,.978f,.72f-.28f*sentTint),at(.920f,.965f,.745f-.145f*sentTint),at(.975f,.967f,.87f+.13f*sentTint));break;}      // less green: the air was teal
   // under snow clouds the city night is blue grey, not black; this sky is also what lights the snow away from the lamps
   case 3:{const float q=std::min(1.f,sent/(sentThin*.0065f));sprintf(v,"%.4f",T_rxsky*q*q);break;}      // through clear air one sees it, a clear night is dark
   case 4:strcpy(v,"0.1500, 0.2000, 0.4000");break;
   // Light snow: a weak warm sun with soft shadows and blue shade. Closed sky: hardly any sun, white light from all of the sky and the haze.
   case 5:sprintf(v,"%.4f",std::min(20.f,day*T_rxind*mix(5.2f,16)+sentNight*20));break;
   case 6:{const float m=.0175f,q=.15f+.60f*c;sprintf(v,"%.4f, %.4f, %.4f",.0058f+(m-.0058f)*q,.0128f+(m-.0128f)*q,.0331f+(m-.0331f)*q);break;}
   case 7:{const float up=std::max(.2f,1+2*T_rxday*day)*(1-(1-T_rxmoon)*sentNight*std::max(0.f,c));const float n=sentWhite*(1-std::max(0.f,c))*day;sprintf(v,"%.3f, %.3f, %.3f",(1-.07f*n)*T_rxsun*mix(14.8f,std::min(14.1f,3.43f*up)),(1+.01f*n)*T_rxsun*mix(13.2f,std::min(14.4f,3.5f*up)),(1+.12f*n)*T_rxsun*mix(13.5f,std::min(14.6f,3.55f*up)));break;}      // White snow in it, not pink (Snow1560 s13: 183 176 173). RtxDayLight: three times the light through a closed sky, never more than an open one gives
   case 8:sprintf(v,"%.3f",T_rxair*mix(2,8));break;
   case 9:sprintf(v,"%.3f",mix(4.2f,3));break;
   case 10:sprintf(v,"%.3f",mix(.95f,1.6f));break;
   case 11:sprintf(v,"%.3f",mix(4,6));break;
   case 12:sprintf(v,"%.3f",mix(.35f,.95f));break;
   case 13:sprintf(v,"%.3f",mix(2.4f,1.2f));break;
   case 14:sprintf(v,"%.3f",mix(.5f,.35f));break;
  }
  if(g_rx->SetConfigVariable((p.name+keys[k]).c_str(),sent>0&&!stock?v:o)!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Remix);}};
 if(!same){
  // The two presets in use at once, the others in turn below; without the game's figures all of them.
  for(auto& p:set){bool use=!before||before[0]>7||before[1]>7||sent<=0;for(int i=0;i<2&&!use;i++){const size_t n=strlen(weathers[before[i]]);use=p.name.size()>n+1&&!p.name.compare(p.name.size()-n-1,n,weathers[before[i]]);}if(use)send(p);}
  // Under snow clouds the picture was a middle grey, snow and all (150 of 255; a street in New York on such a day is 205 to 225). RtxDayLight 1 = half a stop more and the light above three times
  // as strong (Snow1045 s06: 208, nothing burnt out). It goes with the cloud and with the day: an open sky and the night stay as they are, dusk has no step.
  char e[16];sprintf(e,"%.3f",sent>0?.5f*T_rxday*(1-dark)*std::min(1.f,std::max(0.f,cloud))-T_rxdark*dark:0.f);g_rx->SetConfigVariable("rtx.tonemap.exposureBias",e);
  // The shade of the night took 1.3 stops from every street, and where no lamp stands near the eye of the ray tracer already stood at its upper limit: a white road came out like asphalt (Snow1577 s108: 59 of 255,
  // without winter 101). So the limit goes up by as many stops (RtxNightRise). A street that is bright enough does not reach it and stays as it is. A limit in user.conf is the player's own.
  static float most=-1;if(most<0){float own=0,theirs=0;RxFast::find("rtx.conf","rtx.autoExposure.maxExposure",own);most=RxFast::find("user.conf","rtx.autoExposure.maxExposure",theirs)?0:std::max(0.f,own);Log("winter night: upper limit of the exposure %.2f, up by %.2f stops",most,T_rxrise);}
  if(most>0){sprintf(e,"%.3f",sent>0?most*exp2f(T_rxrise*dark):most);g_rx->SetConfigVariable("rtx.autoExposure.maxExposure",e);}
  due=2;last=t;static int said=0;if(said<40&&before&&mixed){said++;Log("winter haze: %.4f a metre, night %.2f, cloud %.2f, weather %u -> %u, mixed %.2f",sent,dark,cloud,before[0],before[1],*mixed);}
 }else if(sent>0&&!set.empty()&&++turn%3==0)send(set[turn/3%set.size()]);      // gta4-rtx writes its own figures now and then: ours again, one preset every .6 s
 // once when the new figures have arrived, once more when everybody else has finished
 if(due&&t-last>(due==2?450u:7000u)){due--;if(before&&*before<8&&g_rx->SetGameValue&&g_rx->SetGameValue("__weather.previous_target",weathers[*before])!=REMIXAPI_ERROR_CODE_SUCCESS)PassLog::fail(PassLog::Remix);}
}
static float megabytes(){                                       // of the game's own address space
 size_t b=sizeof roofs+mask.kept.capacity()*sizeof(Kept)+mask.piece.capacity()*sizeof(remixapi_HardcodedVertex)+(powder.capacity()+sorted.capacity()+Blow::band.capacity()+grains.capacity()+glints.capacity()+sheets.capacity())*sizeof(Vtx)+(closeUp.v.capacity()+crate.v.capacity())*sizeof(remixapi_HardcodedVertex);
 if(atlas)b+=512*512*4*4/3;if(mist)b+=256*256*4*4/3;if(vb)b+=8192*(4*sizeof(Seed)+12);if(closeUp.n)b+=16384*sizeof(Seed);return b/1048576.f;
}
static void report(){CardClock::report();if(frames)Log("storm %.3f ms, %.1f MB, near %u banks %u grains %u powder %u instances %d, wind %.1f blizzard %.2f gust %.2f rate %.2f haze %.4f lamps %d beams %d, roof overhead %.2f, layers beside roofs %d in %d pieces, every %.2f s",cpu/frames,megabytes(),UINT(closeUp.n/4),UINT(sheets.size()/4),UINT(grains.size()/4),UINT(powder.size()/4),drawn,w.wind.len(),w.bliz,w.gust,w.rate,density(),nl,nb,roofs.overhead,maskedLayers,pieces,cycle);if(frames)Log("storm parts, ms: set-up %.3f, spray %.3f, near %.3f, layers %.3f, uploads %.3f, draws %.3f, wait %.3f, picture %.3f; helper %.3f beside it",lap[0]/frames,lap[1]/frames,lap[2]/frames,lap[3]/frames,lap[4]/frames,lap[5]/frames,lap[6]/frames,lap[7]/frames,helper.busy/frames);for(auto& q:lap)q=0;helper.busy=0;cpu=0;frames=0;}
}
