// Snow leaving a moving car, in the order film shows it: first a thin smoke from the front edge of the bonnet and the corners of the
// roof, then sheets of powder that glide back over the blanket and break off the rear edge of the roof into the wake, then crumbs and
// slabs torn from the front edge of what is left. The script decides how much goes (record 24: metres of loose snow per second, slab
// count, zone). Three kinds in the air: sheets (soft, thin, drawn out along the wind), sprays (hundreds of single grains in one
// picture) and pieces (real bodies that turn, crack and burst on the road). Everything moves per rendered frame.
// The powder itself is ONE sheet: strands that start on the edge the air leaves from and run on without a break (film: dense for a
// metre, a fan of 2 m three metres behind, a veil after that, in gusts of half a second to two). A settled blanket goes otherwise: its
// front edge lifts, the sheet bends up over a tenth of a second and falls to clods from the front back while it still leaves the roof.
// After half a second there are only clods as thick as the blanket and powder (Snow1325: five flat plates looked like cut plaster).
namespace Blow {
enum{SHEET,SPRAY,CREEP,LYING,DROP};       // CREEP: a sheet that lies on the panel and slides back over it. LYING: powder that has come down on the road
#ifdef SNOW_LAB
static bool under(float,float,float& road,float& settled){road=SNOW_LAB;settled=0;return true;}
#else
static bool under(float x,float y,float& road,float& settled){return Snow::Land::peek(x,y,road,settled);}
#endif
struct Puff{P p,v,rel,x,y;float born,life,size,grow,alpha,rot,spin;unsigned char kind,look;};
struct Lump{P p,v,x,y,z,spin;float born,l,w,t,rest;int shape;bool soft,down,tree;float early;};static std::vector<Lump> landed;      // tree, early, landed: Shed.h
struct Seen{float slabs=-1,owed=0,edge=0,at=0,had=0,fell=0;};
// A strand: the path of the powder that left one spot of the edge. node 0 is the youngest.
constexpr int NODES=26,STRANDS=84;
struct Node{P p,v;float born,dense,lift,down;};
struct Strand{int car=0;float seen=-9,until=0,tail=0;P base={},goal={},head={},rel={};int n=0;unsigned char look=0;Node node[NODES];};
static Strand strands[STRANDS];
// The slab of a roof: a grid of clods that still hold together. p, v: its rear and front edge on the car.
struct Raft{bool live=false;int car=0,nx=1,ny=1;UINT seed=0;uint64_t gone=0;float born=0,w=0,l=0,t=0,front=1,arch=0;P p,v;};
static Raft rafts[4];static Coat::Car sheets[4];constexpr UINT LUMPS=420;
static Puff puffs[640];static Lump lumps[LUMPS];static UINT np=0,nl=0;static std::unordered_map<int,Seen> cars;
static UINT dice=77777;static float rnd(){dice=dice*1664525u+1013904223u;return float(dice>>8)*(1.f/16777216.f);}
static float rnd(float a,float b){return a+(b-a)*rnd();}
struct Held{P p,v,rel;float size,grow,life,alpha;int kind;};static std::vector<Held> held;static bool busy=false;      // Beyond.h: while the helper has the pictures in the air, new ones wait here
static P any(){return P{rnd()-.5f,rnd()-.5f,rnd()-.5f}*2.f;}
constexpr int SLABS=3,LOOSE=7,SHAPES=14;static Coat::Car shapes[SHAPES];static bool cast=false,castRx=false;static IDirect3DDevice9* device=nullptr;static int alive=0,flying=0;
static P turn(P v,P axis,float a){float c=cosf(a),s=sinf(a);return v*c+axis.cross(v)*s+axis*(axis.dot(v)*(1-c));}
static Puff& puff(P p,P v,P rel,float size,float grow,float life,float alpha,int kind){
 if(busy){static Puff none;if(held.size()<200)held.push_back({p,v,rel,size,grow,life,alpha,kind});return none;}
 Puff& q=puffs[np++%640];q={p,v,rel,{1,0,0},{0,1,0},f.time,life,size,grow,alpha,rnd(0,6.28f),rnd(-.7f,.7f),(unsigned char)kind,(unsigned char)(np&3)};return q;
}
static Lump& lump(P p,P v,float l,float w,float t,bool soft){
 Lump& q=lumps[nl++%LUMPS];q=Lump{};q.p=p;q.v=v;q.l=l;q.w=w;q.t=t;q.soft=soft;q.born=f.time;q.shape=soft?LOOSE+int(nl%(SHAPES-LOOSE)):SLABS+int(nl%(LOOSE-SLABS));
 q.x=any();q.z=soft?P{0,0,1}:any();q.x=(q.x-q.z*q.x.dot(q.z)).unit();q.z=q.z.unit();q.y=q.z.cross(q.x);return q;
}
// What has fallen lies on the snow of the place. It used to lie on the road under it: of a crumb of 4 cm only a flat tip with straight edges looked out (Snow1543 s17, s20).
#ifdef SNOW_LAB
static float onSnow(float,float,float){return 0;}
#else
static float onSnow(float x,float y,float z){float road,snow;return Snow::bed({x,y,z},.8f,road,snow)?std::max(0.f,std::min(.35f,snow)):0.f;}
#endif
// Broken snow, all a unit wide: clods out of a blanket (as thick as it, seven to nine worn sides, lumpy all round) and crumbs, what is left between a
// dozen breaks. Nothing here has a flat face or a straight edge: settled snow is grains that hold together, it breaks round.
struct Break{P n;float d;};
static void mold(int s,bool rx){
  const bool clod=s>=LOOSE||s<SLABS;const int nu=clod?(rx?26:40):18,nv=clod?(rx?14:22):11;const UINT seed=4001u*(s+1);Coat::verts.clear();Coat::faces.clear();std::vector<Break> cuts;const float worn=8.f;
  if(clod){cuts.push_back({P{.10f*(hash(seed+1)-.5f),.10f*(hash(seed+2)-.5f),1}.unit(),.44f});cuts.push_back({P{.16f*(hash(seed+3)-.5f),.16f*(hash(seed+4)-.5f),-1}.unit(),.42f});const int sides=7+int(seed%3);
   for(int i=0;i<sides;i++){const float a=6.2831853f*(i+.85f*(hash(seed+i+10)-.5f))/sides;cuts.push_back({P{cosf(a),sinf(a),.7f*(hash(seed+i+40)-.5f)}.unit(),.36f+.17f*hash(seed+i+80)});}}
  else for(int i=0;i<12;i++){P q={hash(seed+i*3)-.5f,hash(seed+i*3+1)-.5f,hash(seed+i*3+2)-.5f};cuts.push_back({q.unit(),.27f+.20f*hash(seed+i+60)});}
  const float o1=float(seed%31),o2=float(seed%13);auto lumpy=[&](P p,float k,float o){return (Coat::grit(p.x*k+o,p.y*k+p.z*k*.6f)+Coat::grit(p.y*k+o+9,p.z*k-p.x*k*.5f)+Coat::grit(p.z*k+o+4,p.x*k+p.y*k*.4f))*.45f;};
  for(int j=0;j<=nv;j++)for(int i=0;i<=nu;i++){
   const float u=6.2831853f*(i%nu)/nu,v=3.1415927f*j/nv;P n={cosf(u)*sinf(v),sinf(u)*sinf(v),cosf(v)};if(j==0||j==nv)n={0,0,j?-1.f:1.f};
   float sum=0;for(auto& c:cuts){const float g=n.dot(c.n)/c.d;if(g>0)sum+=powf(g,worn);}
   P p=n*std::min(.66f,1/powf(std::max(1e-6f,sum),1/worn));
   {const float a1=lumpy(p,2.3f,o1),a2=lumpy(p,5.3f,o2),a3=lumpy(p,11.f,o1+3),a4=lumpy(p,21.f,o2+5);p=p*(1+.26f*a1-.20f*fabsf(a2)+.06f-.13f*fabsf(a3)+.06f*a4);}
   Coat::Out o;o.p=p;o.n={0,0,0};o.c=col(.885f-.03f*sat(.4f-fabsf(p.z)),.38f,0);      // Coat reads light, crust, dirt: written as a colour these pieces flew about as if cut from the dirtiest road bank (Snow1084, 11.8 s)
   o.u=p.x*.31f+p.z*.23f+o2*.07f;o.v=p.y*.31f+p.z*.19f;Coat::verts.push_back(o);
  }
  for(int j=0;j<nv;j++)for(int i=0;i<nu;i++){UINT a=j*(nu+1)+i,b=a+1,c=a+nu+1,e=c+1;for(UINT k:{a,c,b,b,c,e})Coat::faces.push_back(k);}
  for(size_t t=0;t<Coat::faces.size();t+=3){auto &a=Coat::verts[Coat::faces[t]],&b=Coat::verts[Coat::faces[t+1]],&c=Coat::verts[Coat::faces[t+2]];P w=(b.p-a.p).cross(c.p-a.p);if(w.dot(a.p+b.p+c.p)<0)w=w*-1.f;a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;}
  for(int j=0;j<=nv;j++){auto &a=Coat::verts[j*(nu+1)],&b=Coat::verts[j*(nu+1)+nu];a.n=b.n=a.n+b.n;}
  for(int j:{0,nv}){P sum={0,0,0};for(int i=0;i<=nu;i++)sum=sum+Coat::verts[j*(nu+1)+i].n;for(int i=0;i<=nu;i++)Coat::verts[j*(nu+1)+i].n=sum;}
  for(auto& o:Coat::verts)o.n=(o.n+o.p*1e-6f).unit();
  // The shape is one unit thick, the clod in the air two fifths of its width. Coat.h turns a normal with the sides of the piece as they are long, so every
  // small bump stood up like a wall (Snow1086, 11 s). The usual proportions go in here; Remix does it right by itself.
  if(clod&&!rx){const float t=.42f;for(auto& o:Coat::verts)o.n=P{o.n.x,o.n.y,o.n.z/(t*t)}.unit();}
}
static void lose(){for(auto& c:shapes)Coat::lose(c);for(auto& c:sheets)Coat::lose(c);cast=false;}
// In the air the white street lights a piece from below as well (Coat.h, soil.w).
static void send(int s,P o,P x,P y,P z){Coat::queue.push_back({&shapes[s],o,x,y,z,false,nullptr,true});}
static void shapesOnce(IDirect3DDevice9* d,bool rx){
 if(cast&&castRx==rx)return;cast=true;castRx=rx;for(int s=0;s<SHAPES;s++){mold(s,rx);Coat::drop(shapes[s]);Coat::upload(d,shapes[s],rx);}
}
static void burst(const Lump& q,P v,float road,bool ground){
 const float bulk=q.l*q.w*q.t;const int bits=std::min(9,2+int(bulk*300));
 for(int k=0;k<bits;k++){
  const float big=rnd()*rnd(),s=std::min(.22f,.035f+big*q.l*.50f);P at=q.p+q.x*(rnd(-.42f,.42f)*q.l)+q.y*(rnd(-.42f,.42f)*q.w)+q.z*(rnd(-.3f,.3f)*q.t);
  P kick=v*(ground?rnd(.35f,.75f):rnd(.85f,1.05f))+any()*(ground?1.1f:.7f);if(ground){kick.z=rnd(.2f,1.3f);at.z=std::max(at.z,road+s*.3f);}
  const bool plate=k<bits/3;Lump& c=lump(at,kick,s*rnd(.9f,1.35f),s*rnd(.7f,1.2f),plate?std::min(q.t,s*rnd(.35f,.6f)):s*rnd(.55f,.95f),false);if(plate)c.shape=int(rnd()*SLABS);c.spin=any()*rnd(3,13);
 }
 for(int k=0;k<4;k++){P at=q.p+any()*(q.l*.35f);puff(at,v*rnd(.3f,.7f)+any()*.6f+P{0,0,ground?.5f:.1f},{0,0,0},.12f+.22f*q.l,.8f,rnd(.6f,1.2f),.30f,SHEET);puff(at,v*rnd(.4f,.9f)+any()*.8f+P{0,0,ground?.9f:.1f},{0,0,0},.14f+.20f*q.l,.35f,rnd(.45f,.8f),.85f,SPRAY);}
}
// A clod falls apart in the air: two or three smaller ones, crumbs, and what held it together is powder.
static void crumble(const Lump& q){
 const int parts=q.l>.17f?3:2;for(int k=0;k<parts;k++){const float a=6.2831853f*(k+.7f*rnd())/parts,c=q.l*rnd(.42f,.66f);const P out=q.x*cosf(a)+q.y*sinf(a);
  Lump& n=lump(q.p+out*(q.l*.24f),q.v+out*rnd(.3f,1.2f)+any()*.5f,c*rnd(.95f,1.3f),c*rnd(.8f,1.1f),std::min(q.t*.95f,c*rnd(.5f,.85f)),c>.07f);n.x=out;n.z=(q.z+any()*.35f);n.z=(n.z-n.x*n.z.dot(n.x)).unit();n.y=n.z.cross(n.x);n.spin=q.spin*rnd(.5f,1.4f)+any()*5.f;}
 for(int k=0;k<4;k++){const float c=.010f+.030f*rnd()*rnd();lump(q.p+any()*(q.l*.4f),q.v*rnd(.9f,1.f)+any()*1.1f,c*1.4f,c,c*.8f,false).spin=any()*rnd(4,14);}
 puff(q.p,q.v*.9f+any()*.5f,q.v*.4f,.10f+.55f*q.l,.75f,rnd(.45f,.95f),.50f,SHEET);puff(q.p,q.v*.92f+any()*.7f,q.v*.4f,.09f+.50f*q.l,.35f,rnd(.40f,.75f),.95f,SPRAY);
}
// What comes loose below 60 km/h, and what a knock shakes off: small clods and dust, they roll off the edge.
static void shake(P at,P a,P b,float wide,float deep,int count,P v,P wind){
 for(int k=0;k<count;k++){const float c=.022f+.075f*rnd()*rnd();const P e=at+a*(rnd(-.5f,.5f)*wide)+b*(rnd(-.5f,.5f)*wide*.6f);lump(e,v+wind*rnd(.03f,.12f)+any()*.45f+P{0,0,rnd(.1f,.7f)},c*rnd(1.f,1.5f),c,std::min(deep,c*rnd(.6f,.9f)),c>.06f).spin=any()*rnd(2,9);
  if(k%2==0)puff(e,v+wind*rnd(.05f,.18f)+P{0,0,rnd(.1f,.6f)},v,rnd(.10f,.20f),.55f,rnd(.5f,1.f),.38f,SHEET);if(k%3==0)puff(e,v+wind*rnd(.04f,.15f)+P{0,0,rnd(.2f,.9f)},v,rnd(.10f,.18f),.28f,rnd(.4f,.8f),.85f,SPRAY);}
}
// Wind comes in gusts: a thin smoke, then half a second to two seconds of full blow, and down again within a second.
static float gustOf(int id){
 const float t=f.time*1.05f+(id&127)*3.7f,i=floorf(t),k=t-i,a=hash(UINT(i)*7u+UINT(id)*131u),b=hash(UINT(i+1)*7u+UINT(id)*131u),n=a+(b-a)*k*k*(3-2*k);
 return .06f+.94f*powf(sat((n-.22f)*1.75f),1.5f);
}
static float drift(float t,UINT k){const float i=floorf(t),u=t-i,a=hash(UINT(int(i))*13u+k*977u)*2-1,b=hash(UINT(int(i)+1)*13u+k*977u)*2-1;return a+(b-a)*u*u*(3-2*u);}
static Strand& strand(int key){
 Strand* old=&strands[0];for(auto& s:strands){if(s.car==key&&f.time-s.seen<2)return s;if(s.seen<old->seen)old=&s;}
 *old=Strand{};old->car=key;old->look=(unsigned char)(key&3);return *old;
}
static float topOf(const Coat::Source& s){float h=0;for(auto& q:s.v)h=std::max(h,q.s*.00025f);return h;}
// The slab of the whole roof. It stands on its rear edge first, still on the car, so the car moves it.
static void raftStart(int id,const Coat::Source& s,P local,float had,float load){
 Raft* r=nullptr;for(auto& q:rafts)if(!q.live){r=&q;break;}if(!r)return;const Coat::Panel& p=s.panel[0];if(p.x1-p.x0<.5f||p.y1-p.y0<.5f)return;
 *r=Raft{};r->live=true;r->car=id;r->born=f.time;r->front=local.y<=0?1.f:-1.f;r->seed=UINT(rnd()*99991);r->w=(p.x1-p.x0)*.92f;r->l=(p.y1-p.y0)*(.30f+.67f*had);r->t=std::max(.045f,std::min(.13f,load));
 const float rear=r->front>0?p.y0:p.y1,fore=rear+r->front*r->l;float zr=-9,zf=-9;
 for(auto& q:s.v){int k=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[k])k=j;if(k)continue;const float y=q.y*.00025f,h=q.s*.00025f;if(fabsf(y-rear)<.18f)zr=std::max(zr,h);if(fabsf(y-fore)<.18f)zf=std::max(zf,h);}
 if(zr<-8||zf<-8){r->live=false;return;}r->arch=std::max(0.f,topOf(s)-.5f*(zr+zf));r->p={(p.x0+p.x1)*.5f,rear,zr};r->v={0,fore,zf};const float c=castRx?.29f:.22f;r->nx=std::max(2,std::min(6,int(r->w/c+.5f)));r->ny=std::max(2,std::min(9,int(r->l/c+.5f)));
 for(int k=0;k<4;k++)if(hash(r->seed+k+500)<.6f)r->gone|=uint64_t(1)<<((k&1?r->nx-1:0)+(k&2?r->ny-1:0)*r->nx);      // no square corners
}
// Where a spot of the lifting sheet is, u across, s from the rear edge on: it bends, the front leads. along, n: the sheet's own directions there.
static P raftAt(const Raft& r,float t,float u,float s,P o,P a,P b,P z,P& along,P& n){
 const float k=std::min(1.f,t/.34f),A=1.9f*powf(k,1.6f)+.03f,base=atan2f(r.v.z-r.p.z,r.l)+.10f*k,S=s*r.l,th=base+A*s*s,mean=base+A*s*s*(1/3.f);const P x=a*r.front,y=b*r.front;const float crown=r.arch*(1-4*(s-.5f)*(s-.5f))*(1-1.6f*u*u);
 along=y*cosf(th)+z*sinf(th);n=x.cross(along);return o+a*r.p.x+b*r.p.y+z*(r.p.z+.012f+.25f*k*k*(.3f+s))+y*(S*cosf(mean)-2.6f*t*t)+z*(S*sinf(mean)+crown)+x*(u*r.w);
}
// When a spot lets go: from the front back, not in rows.
static float raftGo(const Raft& r,float u,float s){
 const float k=float(r.seed&63)*1.7f,x=u*r.w,y=s*r.l;return .07f+.19f*(1-s)+.055f*Coat::grit(x*2.7f+k,y*2.7f)+.030f*Coat::grit(x*7.f,y*7.f+k)+.02f*fabsf(u);
}
// The sheet in one piece, new in every frame of its third of a second: worn thin to nothing along its ragged rim and along the line where it is just falling apart.
static void raftMesh(Raft& r,float t,Coat::Car& to){
 constexpr int NX=24,NY=32;static float part[(NX+1)*(NY+1)];const float k=float(r.seed&63)*1.7f;Coat::verts.clear();Coat::faces.clear();
 for(int side=0;side<2;side++)for(int j=0;j<=NY;j++)for(int i=0;i<=NX;i++){
  const float u=(float(i)/NX-.5f)*1.02f,s=float(j)/NY,x=u*r.w,y=s*r.l;float& F=part[j*(NX+1)+i];const float g1=Coat::grit(x*3.1f+k,y*3.1f),g2=Coat::grit(x*8.3f,y*8.3f+k),g3=Coat::grit(x*19.f+k,y*19.f);
  if(!side){const float q=powf(powf(fabsf(2*u),6.f)+powf(fabsf(2*s-1),6.f),1/6.f);F=std::min((1.01f-q)*.5f*std::min(r.w,r.l)+.060f*g1+.030f*g2,(raftGo(r,u,s)-t)*4.5f+.02f*g2);}
  const float full=r.t*(1+.12f*g1),h=full*powf(sat(F/.085f),.45f);P along,n;const P p=raftAt(r,t,u,s,{0,0,0},{1,0,0},{0,1,0},{0,0,1},along,n);
  Coat::Out o;o.p=p+n*(side?(full-h)*.45f+.016f*g2+.012f*g3:(full-h)*.45f+h+.012f*g1+.008f*g2+.006f*g3);o.n={0,0,0};o.c=col(.885f,.40f,0);o.u=x*.31f;o.v=y*.31f+side*.4f;Coat::verts.push_back(o);}
 for(int side=0;side<2;side++)for(int j=0;j<NY;j++)for(int i=0;i<NX;i++){const UINT m=UINT(j*(NX+1)+i),w=NX+1;if(std::max(std::max(part[m],part[m+1]),std::max(part[m+w],part[m+w+1]))<=0)continue;const UINT q=m+side*(NX+1)*(NY+1);
  if((i+j)&1)for(UINT e:{q,q+w,q+1,q+1,q+w,q+w+1})Coat::faces.push_back(e);else for(UINT e:{q,q+w,q+w+1,q,q+w+1,q+1})Coat::faces.push_back(e);}
 for(size_t f1=0;f1<Coat::faces.size();f1+=3){auto &a=Coat::verts[Coat::faces[f1]],&b=Coat::verts[Coat::faces[f1+1]],&c=Coat::verts[Coat::faces[f1+2]];P w=(b.p-a.p).cross(c.p-a.p);P up1,n;raftAt(r,t,0,.5f*(a.p.y+c.p.y)>9?0:sat(fabsf(a.p.y-r.p.y)/std::max(.1f,r.l)),{0,0,0},{1,0,0},{0,1,0},{0,0,1},up1,n);
  if(Coat::faces[f1]>=UINT((NX+1)*(NY+1)))n=n*-1.f;if(w.dot(n)<0)w=w*-1.f;a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;}
 const UINT all=(NX+1)*(NY+1);for(UINT i=0;i<all;i++){auto &a=Coat::verts[i],&b=Coat::verts[i+all];if(part[i]<=.004f)a.n=b.n=a.n+b.n;a.n=(a.n+P{0,0,1e-7f}).unit();b.n=(b.n+P{0,0,-1e-7f}).unit();}
 IDirect3DDevice9* d=device;if(Coat::faces.empty()){Coat::drop(to);return;}if(castRx)Coat::drop(to);Coat::upload(d,to,castRx);
}
static void raftRide(Raft& r,P o,P a,P b,P z,P velocity,P wind){
 const float t=f.time-r.born;bool any1=false;Coat::Car& mesh=sheets[&r-rafts];if(t>.6f||t<0){r.live=false;Coat::drop(mesh);return;}
 for(int j=0;j<r.ny;j++)for(int i=0;i<r.nx;i++){const int c=j*r.nx+i;if(r.gone>>c&1)continue;const UINT h=r.seed+c*7u;
  const float u=(i+.5f+.55f*(hash(h)-.5f))/r.nx-.5f,s=(j+.5f+.55f*(hash(h+1)-.5f))/r.ny;if(t<raftGo(r,u,s)-.012f){any1=true;continue;}
  P along,n,l1,n1;const P p=raftAt(r,t,u,s,o,a,b,z,along,n)+n*(r.t*.5f),x=a*r.front;const float size=std::max(r.w/r.nx,r.l/r.ny)*(1.02f+.42f*hash(h+3)),turn1=6.2831853f*hash(h+4);const P q=x*cosf(turn1)+along*sinf(turn1),q2=n.cross(q);
  r.gone|=uint64_t(1)<<c;const P later=raftAt(r,t+.02f,u,s,o,a,b,z,l1,n1)+n1*(r.t*.5f);const P v=velocity+(later-p)*50.f+wind*rnd(.03f,.10f)+Blow::any()*.7f;
  Lump& e=lump(p,v,size*rnd(.75f,1.05f),size*rnd(.65f,.95f),r.t*1.02f,true);e.x=q;e.y=q2;e.z=n;e.spin=x*rnd(1.f,5.f)+Blow::any()*3.f;
  puff(p,v+wind*rnd(.02f,.12f),velocity,rnd(.16f,.30f),1.f,rnd(.55f,1.1f),.55f,SHEET);puff(p+along*.1f,v+wind*rnd(.02f,.1f)+Blow::any()*.5f,velocity,rnd(.14f,.26f),.45f,rnd(.45f,.85f),.95f,SPRAY);if(c&1)puff(p-along*.1f,v*.97f+wind*rnd(.05f,.16f),velocity,rnd(.2f,.34f),1.2f,rnd(.7f,1.3f),.42f,SHEET);
 }
 if(!any1&&t>.34f){r.live=false;Coat::drop(mesh);return;}
 if(!device&&!castRx)return;if(!castRx||(Coat::tick&1)||!mesh.h)raftMesh(r,t,mesh);if(mesh.ni||mesh.h)Coat::queue.push_back({&mesh,o,a,b,z,false,nullptr,true});
}
static void ride(int id,P o,P a,P b,P z,P velocity,P wind){for(auto& r:rafts)if(r.live&&r.car==id)raftRide(r,o,a,b,z,velocity,wind);}
// One car. o,a,b,z its pose in this frame.
static void car(int id,UINT shell,P o,P a,P b,P z,const float* left,float load,P bias,P velocity,P air,float stream,float slabs,int zone){
 Seen& s=cars[id];const bool fresh=s.slabs<0||f.time-s.at>1.f||f.time<s.at;const float dt=fresh?0:std::min(.1f,f.time-s.at);s.at=f.time;
 if(fresh){s.slabs=slabs;s.owed=s.edge=0;return;}
 P off=o-f.cam;const float dd=off.dot(off);
 if(dd>70*70){s.slabs=slabs;return;}
 const float had=s.had;s.had=left[0];
 ride(id,o,a,b,z,velocity,air-velocity);
 if(stream<=0&&int(slabs-s.slabs+.5f)<=0)return;
 const auto src=Coat::peek(shell,dd<225?0:1);if(!src)return;
 P wind=air-velocity;const float rel=wind.len();P flow=rel>.1f?wind*(1/rel):b*-1.f;const P local={flow.dot(a),flow.dot(b),0};
 // Where snow lets go. edge: the windward rim of what is left. Otherwise anywhere on the blanket; lee: the edge the air leaves from.
 enum{ANY,EDGE,LEE};
 auto spot=[&](int want,int where,P& at)->bool{
  float best=-9;bool got=false;
  for(int k=0;k<(where==ANY?10:26);k++){
   const Coat::V& q=src->v[UINT(rnd()*src->v.size())%src->v.size()];int top=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[top])top=j;
   if(q.w[top]<90||(want>=0&&top!=want)||want==3&&q.y>0)continue;const float have=left[top==3&&q.y<0?4:top];if(have<.03f)continue;
   const float over=Coat::order(*src,q,bias)-1.05f*(1-have);if(over<0)continue;
   const P here={q.x*.00025f,q.y*.00025f,q.s*.00025f+.10f*load};const float along=here.x*local.x+here.y*local.y;
   const float worth=where==ANY?1.f:where==EDGE?-along-4.f*over-(top==3?1.f:0.f):along+1.2f*(here.z-1.f)-(top==3?2.f:0.f);
   if(worth>best){best=worth;at=here;got=true;if(where==ANY)return true;}}
  return got;};
 // Far cars need fewer, larger pictures.
 // How dense it is follows how much goes: pulling away takes a tenth of a litre a second off the boot (a breath), 80 km/h takes ten to twenty.
 // With a floor of a third under it a car that rolled off stood in a cloud up to the boot lid (Snow1086, 33.6 s).
 const float litres=stream*4200.f,few=dd>900?.30f:dd>300?.55f:1.f,big=1/sqrtf(few),thick=std::min(1.f,powf(std::max(0.f,litres)*(1/16.f),.55f)),brisk=sat((rel-5)*(1/15.f));
 const float blow=gustOf(id);
 // The sheet: strands side by side along the edge the air leaves from, each an unbroken path. They wander slowly along the edge.
 if(stream>0&&rel>4){
  const int want=dd>1600?4:dd>400?8:14;const P across={-local.y,local.x,0};
  for(int i=0;i<want;i++){
   Strand& t=strand(id*16+i);
   if(f.time>t.until){
    float best=-99;P at={0,0,0};const float lane=((i+.5f)/want-.5f)*1.5f+rnd(-.08f,.08f);
    for(int k=0;k<40;k++){const Coat::V& q=src->v[UINT(rnd()*src->v.size())%src->v.size()];int top=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[top])top=j;if(q.w[top]<90)continue;
     const float have=left[top==3&&q.y<0?4:top];if(have<.03f||Coat::order(*src,q,bias)<1.05f*(1-have))continue;
     const P here={q.x*.00025f,q.y*.00025f,q.s*.00025f+.10f*load};const float worth=here.x*local.x+here.y*local.y+1.6f*(here.z-1.f)-(top==3?2.f:0.f)-2.6f*fabsf(here.x*across.x+here.y*across.y-lane);if(worth>best){best=worth;at=here;}}
    if(best<-90){t.until=f.time+.3f;continue;}
    t.goal=at;if(!t.n)t.base=at;t.until=f.time+rnd(1.f,2.4f);
   }
   if(t.goal.z<=0)continue;t.base=t.base+(t.goal-t.base)*(1-expf(-dt*3));t.seen=f.time;t.rel=velocity;t.tail=sat(t.base.x*local.x+t.base.y*local.y-.6f);t.head=o+a*t.base.x+b*t.base.y+z*(t.base.z+.02f);
   if(!t.n||f.time-t.node[0].born>=.05f){
    if(t.n<NODES)t.n++;memmove(t.node+1,t.node,sizeof(Node)*(t.n-1));
    // Some of it is thrown up, some rolls down behind the car: a fan, higher the harder it blows.
    const float fan=hash(UINT(i)*37u+5u),lift=(-2.4f+4.2f*fan*brisk+.9f*drift(f.time*1.9f,i))*(.35f+.65f*blow),aside=(t.base.x*across.x+t.base.y*across.y)*1.1f+.9f*drift(f.time*1.3f,i+50);
    t.node[0]={t.head,velocity+wind*.10f+z*std::max(lift,-.6f)+(a*across.x+b*across.y)*aside,f.time,
     // Every strand has its own gusts and its own way down: fourteen alike lay over each other from the side as one bar of smoke (Snow1092, 30.2 s).
     blow*thick*sat(1.15f*drift(f.time*3.1f,i+90)+.53f),std::min(0.f,lift+.6f),.185f+.135f*drift(f.time*1.7f,i+130)};
   }
  }
 }
 // Where a hard gust comes down it leaves a ragged patch a step or two long; the tyres behind and the wind take it again.
 s.fell+=dt*sat((blow-.55f)*3)*thick*(stream>0&&rel>9?2.2f:0.f);
 if(s.fell>=1){s.fell-=1;P p=o+flow*rnd(2.5f,5.f)+P{flow.y,-flow.x,0}*rnd(-1.1f,1.1f);float road,settled;if(under(p.x,p.y,road,settled)&&fabsf(road-o.z)<2.5f){p.z=road+settled+.015f;
  Puff& c=puff(p,{0,0,0},{0,0,0},rnd(.32f,.62f),0,rnd(9.f,16.f),rnd(.55f,.85f),LYING);const float w=atan2f(flow.y,flow.x)+rnd(-.3f,.3f);c.x={cosf(w),sinf(w),0};c.y={-sinf(w),cosf(w),0};}}
 s.owed+=dt*std::min(26.f,.3f+litres*2.2f)*few*(stream>0?.25f+.75f*blow:0.f);int count=std::min(5,int(s.owed));s.owed-=count;
 for(int k=0;k<count;k++){
  const float dice=rnd();P q;if(!spot(-1,dice<.36f?EDGE:dice<.76f?LEE:ANY,q))break;P at=o+a*q.x+b*q.y+z*(q.z+.02f);
  const float tail=sat(.5f+.25f*(q.x*local.x+q.y*local.y));
  if(tail<.72f){
   // On the panel it slides back in long thin tongues, hand high, at a third of the wind.
   Puff& c=puff(at+z*.015f,velocity+(flow-z*flow.dot(z))*(rel*rnd(.26f,.46f))+z*rnd(0,.10f),velocity,rnd(.13f,.26f)*big,.55f,rnd(.22f,.44f),(.10f+.62f*thick)*rnd(.7f,1.2f),CREEP);
   P along=(flow-z*flow.dot(z)).unit();c.x=along;c.y=z.cross(along);
  }
  // Off the edge it opens into the wake: thinner, wider, slower.
  puff(at+z*rnd(.02f,.08f),velocity+wind*rnd(.12f,.30f)+z*rnd(.1f,.75f)+any()*.22f,velocity,rnd(.12f,.24f)*big,(.62f+.040f*rel)*big,rnd(.75f,1.25f)+.35f*tail,(.05f+.36f*thick)*rnd(.7f,1.25f),SHEET);
  puff(at+z*rnd(.0f,.06f),velocity+wind*rnd(.08f,.26f)+z*rnd(.2f,1.1f)+any()*.35f,velocity,rnd(.13f,.26f)*big,.30f+.010f*rel,rnd(.50f,.95f),(.40f+.60f*thick)*rnd(.75f,1.f),SPRAY);
 }
 // The rim crumbles: pieces of a few centimetres break out of the windward edge as the wind eats into it.
 s.edge+=dt*sat((rel-8)*.10f)*std::min(9.f,1.2f+litres*.55f)*few;
 while(s.edge>=1){s.edge-=1;P q;if(!spot(-1,EDGE,q))break;P at=o+a*q.x+b*q.y+z*(q.z+.02f);const float c=.018f+.055f*rnd()*rnd()+.02f*sat(load*5);
  Lump& l=lump(at,velocity+wind*rnd(.05f,.16f)+z*rnd(.4f,1.5f)+any()*.3f,c*rnd(1.f,1.7f),c*rnd(.8f,1.2f),c*rnd(.35f,.8f),false);l.spin=any()*rnd(5,18);}
 int gone=int(slabs-s.slabs+.5f);s.slabs=slabs;if(zone==4&&gone>0){if(rel>16.6f)raftStart(id,*src,local,std::max(.4f,had),load);else shake(o+z*topOf(*src),a,b,1.1f,load,22,velocity,wind);return;}
 for(int k=0;k<std::min(gone,6);k++){
  P q;if(!spot(zone,EDGE,q)&&!spot(-1,EDGE,q))break;const P run=(flow-z*flow.dot(z)).unit(),side=z.cross(run),at=o+a*(q.x*.92f)+b*q.y+z*(q.z+.03f);
  if(rel<16.6f){shake(at+run*.12f,side,run,.5f,load,7,velocity,wind);continue;}
  // A patch breaks out of the edge: six to twelve clods side by side, no two alike.
  // A whole clod as wide as a plate stood alone in front of the rear window for a moment (owner, 24 Dec): it leaves already broken.
  const float l=rnd(.34f,.75f),c0=.125f,deep=std::max(.035f,std::min(.13f,load*rnd(.7f,1.f)));const int nx=std::max(2,int(l/c0+.5f)),ny=std::max(1,int(l*rnd(.5f,.9f)/c0+.5f));
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){if(nx*ny>4&&rnd()<.30f)continue;const float c=c0*rnd(.35f,1.25f);const P e=at+side*((i+.5f+rnd(-.3f,.3f))/nx*l-l*.5f)+run*((j+.6f+rnd(-.3f,.3f))*c0);
   Lump& n=lump(e,velocity+z*rnd(.3f,1.3f)+wind*rnd(.02f,.06f)+any()*.35f,c*rnd(1.f,1.3f),c,std::min(deep,c*.7f),true);n.z=z;n.x=(run*rnd(-1,1)+side*rnd(-1,1)+run*.01f).unit();n.y=n.z.cross(n.x);n.spin=side*-rnd(1.f,6.f)+any()*2.f;
   puff(e,velocity+z*rnd(.2f,1.0f)+wind*rnd(.05f,.2f),velocity,rnd(.12f,.26f),.8f,rnd(.5f,1.f),.42f,SHEET);puff(e,velocity+z*rnd(.3f,1.3f)+wind*rnd(.04f,.18f),velocity,rnd(.12f,.22f),.35f,rnd(.4f,.8f),.92f,SPRAY);}
 }
}
static std::vector<Vtx> air,band;static std::vector<UINT> order;         // single pictures; the sheet
// Draw one feathered footprint per interval. A joined strip can turn inside out
// when its tangent crosses the view ray. Keep the strand motion in 3D, project
// only the footprint, and overlap the ends without wrapping a UV through 64 s.
static void weave(float dt,P gust){
 band.clear();
 for(auto& t:strands){
  while(t.n>0&&f.time-t.node[t.n-1].born>1.35f)t.n--;if(f.time<t.seen)t.n=0;if(!t.n)continue;
  const float swift=(t.rel-gust).len()*t.tail;      // only what leaves the rear gets into the wake: off the bonnet it stood beside the car like smoke (Snow1095, 26.4 s)
  for(int i=0;i<t.n;i++){Node& q=t.node[i];const float age=f.time-q.born,ease=1-expf(-dt*4.0f);float road,settled;const bool known=under(q.p.x,q.p.y,road,settled);
   q.v=q.v+(gust+t.rel*(.30f*sat(1-age))-q.v)*ease;q.v.z+=dt*(q.lift*5.f*sat(1-age*3)-1.7f);
   // Behind the boot the air comes down at fifteen to twenty degrees and rolls; close over the road it levels out.
   const float wash=-q.down*swift*sat(age*7)*(1-Snow::smooth((age-.35f)*2.5f))*(known?sat((q.p.z-road-.25f)*1.6f):.6f);if(wash<0)q.v.z+=(wash-q.v.z)*(1-expf(-dt*8.f));
   q.v=q.v+P{sinf(q.p.y*1.3f+q.p.z*1.1f+f.time*3),sinf(q.p.x*1.2f-q.p.z*1.4f+f.time*2.6f),.8f*sinf(q.p.x*1.1f+q.p.y*1.2f+f.time*2.2f)}*(dt*3.2f*sat(age*3));
   {const float roll=t.head.x*.7f+t.head.y*.9f;q.v=q.v+P{sinf(q.p.y*3.1f+q.p.z*2.8f+f.time*3+q.born*2),sinf(q.p.x*3.1f-q.p.z*3.4f+f.time*2.6f),.8f*sinf(q.p.x*2.9f+q.p.y*3.1f+f.time*2.2f+roll*.1f)}*(dt*.60f*swift*sat(age*5));}
   q.p=q.p+q.v*dt;
   if(known&&q.p.z<road+.10f&&q.p.z>road-2){q.p.z=road+.10f;q.v.z=std::max(0.f,q.v.z);}}
  const bool tied=f.time-t.seen<.02f;
  for(int i=tied?0:1;i<t.n;i++){
   const Node& q=t.node[i];const P prev=i?t.node[i-1].p:t.head;
   const P mid=(q.p+prev)*.5f,step=q.p-prev;
   const float age=f.time-.5f*(q.born+(i?t.node[i-1].born:f.time));
   const float wide=.050f+.62f*(1-expf(-age*2.5f));      // narrow enough to stay streaks: wider ones ran together to smoke (Snow1088, 22.4 s)
   const float x=step.dot(right),y=step.dot(up),length=sqrtf(x*x+y*y);
   const float reach=.66f*length+.57f*wide;
   const float al=sat(q.dense*(.30f+.32f*t.tail))*(1-Snow::smooth((age-.16f)*(1.75f+.05f*swift)))*
     (.24f+.76f*sat(length/(wide+.01f)))/(1+2.8f*wide);
   if(al<.009f||step.dot(step)>9)continue;
   const P X=length>.002f?(right*x+up*y)*(1/length):right;
   const P Y=X.cross(f.dir);
   Storm::cloud(band,mid,X*reach,Y*wide,(t.look+UINT(q.born*17))&1,al);
  }
 }
}
static void quadIn(P p,P x,P y,DWORD c,int look,int row,bool flip){
 // Fade ground/bonnet decals before their nearest corner can cut the lens.
 const float z=(p-f.cam).dot(f.dir)-fabsf(x.dot(f.dir))-fabsf(y.dot(f.dir));
 const float face=row?1.f:Snow::smooth(fabsf(x.cross(y).unit().dot((p-f.cam).unit()))*7);
 const float fade=face*Snow::smooth((z-.35f)*1.6f);
 const float opacity=float(c>>24)*fade;
 if(opacity<1)return;
 c=(c&0xffffff)|(DWORD(opacity)<<24);
 const float u0=(look+.006f)*.25f,u1=(look+.994f)*.25f,v0=(row+.006f)*.5f,v1=(row+.994f)*.5f;const float l=flip?u1:u0,r=flip?u0:u1;
 air.push_back({p-x-y,c,l,v1});air.push_back({p+x-y,c,r,v1});air.push_back({p+x+y,c,r,v0});air.push_back({p-x+y,c,l,v0});
}
// The sheet and the pictures in the air: numbers alone, no call to the card. On the game's thread or on the helper (Beyond.h).
static void fly(bool rx,float dt){
 const P gust=Storm::sprayWind();alive=0;air.clear();
 static P eye={0,0,0},pan={0,0,0};if(dt>.001f){P go=(f.cam-eye)*(1/dt);pan=go.dot(go)<90*90?pan+(go-pan)*.35f:P{0,0,0};}eye=f.cam;weave(dt,gust);
 struct Far{float d;int i;};static std::vector<Far> list;list.clear();
 for(int i=0;i<640;i++){auto& q=puffs[i];
  const float age=f.time-q.born;if(q.life<=0||age>=q.life||age<0)continue;const float k=age/q.life;
  if(q.kind==DROP){
   q.v=q.v+(gust*.12f-q.v)*(.42f*dt);q.v.z-=9.81f*dt;
  }else if(q.kind<CREEP){
   // Speed relaxes to the free air within a quarter second; behind the body it lags in the wake, sinks and rolls.
   const float ease=1-expf(-dt*(q.kind==SPRAY?2.4f:4.2f));P goal=gust+q.rel*(.34f*(1-k));
   q.v=q.v+(goal-q.v)*ease;q.v.z-=dt*(q.kind==SPRAY?4.2f:1.15f+.10f*(q.rel-gust).len());
   const float swirl=dt*(q.kind==SPRAY?1.0f:3.0f);q.v=q.v+P{sinf(q.p.y*2.3f+q.rot+age*7),sinf(q.p.x*2.1f+q.rot*2+age*6),.55f*sinf(q.p.x*1.7f+q.p.y*1.9f+q.rot*3)}*swirl;
  }
  q.p=q.p+q.v*dt;const P v=q.p-f.cam;const float front=v.dot(f.dir);if(front<.25f||fabsf(v.dot(right))>front*1.7f+1.5f)continue;list.push_back({front,i});
 }
 std::sort(list.begin(),list.end(),[](const Far& a,const Far& b){return a.d>b.d;});
 for(auto& l:list){auto& q=puffs[l.i];const float age=f.time-q.born,k=age/q.life,front=l.d;alive++;
  const float w=q.size+q.grow*sqrtf(age)*(q.kind==CREEP?.5f:.72f);const bool flip=int(q.rot*10)&1;
  float al=q.alpha*sat(age*(q.kind==CREEP?14:22))*(1-k)*sat(front*.9f-.2f);
  if(q.kind==DROP){
   float road,h;if(under(q.p.x,q.p.y,road,h)&&q.p.z<=road){q.life=0;continue;}
   Storm::drop(q.p,q.v,q.size,al,l.i);continue;
  }
  if(q.kind==LYING){al=q.alpha*sat(age*2.5f)*sat((1-k)*3)*sat(front*.5f);quadIn(q.p,q.x*(q.size*1.7f),q.y*q.size,rx?col(.98f,.98f,.98f,al):col(.9f,1,1,al),q.look,0,flip);continue;}
  if(q.kind==CREEP){al*=1+.4f*(1-k);if(al<.012f)continue;quadIn(q.p,q.x*(w*1.75f),q.y*(w*.80f),col(1,1,1,al),q.look,0,flip);continue;}
  // The picture is drawn out along the way it crosses the view, as a film camera sees it.
  const P m=q.kind==SPRAY?q.v-pan:q.v-q.rel;const float mx=m.dot(right),my=m.dot(up),run=sqrtf(mx*mx+my*my),pull=q.kind==SPRAY?std::min(1.6f,run*.055f):sat((run-1.5f)*.10f)*(1-k*.5f);
  const float turnTo=run>.8f?atan2f(my,mx)+(q.kind==SPRAY?0:.22f*sinf(q.rot*3)):q.rot+q.spin*age;
  if(q.kind==SHEET)al*=(1-k*.35f)/(1+.50f*w*w);
  // Close to the road it lies down and thins out instead of cutting into it.
  float road,settled;if(under(q.p.x,q.p.y,road,settled)&&fabsf(q.p.z-road)<3){const float h=q.p.z-road;al*=sat(h/(.45f*w)+.15f);if(q.kind==SPRAY&&h<.02f){q.life=0;continue;}}
  if(al<.010f)continue;const P x=(right*cosf(turnTo)+up*sinf(turnTo))*(w*(1+(q.kind==SPRAY?pull:1.1f*pull))),y=(up*cosf(turnTo)-right*sinf(turnTo))*(w*(q.kind==SPRAY?1.f:.95f-.25f*pull));
  if(q.kind==SHEET)Storm::cloud(band,q.p,x,y,q.look,al);
  else quadIn(q.p,x,y,col(1,1,1,al),q.look,1,flip);
 }
}
static float step_=0;
static void render(IDirect3DDevice9* d,bool rx,bool later=false){
 device=d; static float last=0;const float dt=std::max(0.f,std::min(.1f,f.time-last));if(f.time<last){for(auto& q:puffs)q.life=0;for(auto& s:strands)s=Strand{};}last=f.time;step_=dt;      // a load sets the clock back: the old strands held every place, new cars shared one
 const P gust=Storm::sprayWind();flying=0;if(!later)fly(rx,dt);
 bool any3=false;for(auto& q:lumps)if(q.l>0){any3=true;break;}for(auto& r:rafts){any3|=r.live;if(r.live&&f.time-r.born>1){r.live=false;Coat::drop(sheets[&r-rafts]);}}
 if(!any3)return;shapesOnce(d,rx);
 for(auto& q:lumps){
  if(q.l<=0)continue;const float age=f.time-q.born;if(age<0||age>38.f){q.l=0;continue;}
  if(!q.down&&dt>0){
   flying++;P rel=gust-q.v;const float sp=rel.len();
   // Pressure per kilogram of a slab of settled snow, 230 kg/m3; the flat side catches the wind and lifts it.
   const float push=.62f*sp/(230.f*std::max(.03f,q.t)),face=.35f+.65f*fabsf(q.z.dot(rel)/std::max(.1f,sp));
   q.v=q.v+rel*(push*face*dt);if(q.soft)q.v.z+=dt*std::min(9.f,push*sp*.42f*sat(1.f-age*2.6f));q.v.z-=9.81f*dt;q.p=q.p+q.v*dt;
   const float turnBy=q.spin.len()*dt;if(turnBy>1e-5f){P ax=q.spin.unit();q.x=turn(q.x,ax,turnBy).unit();q.z=turn(q.z,ax,turnBy);q.z=(q.z-q.x*q.z.dot(q.x)).unit();q.y=q.z.cross(q.x);}
   float road,settled;const bool known=under(q.p.x,q.p.y,road,settled)&&road<q.p.z+1.5f&&road>q.p.z-14;
   if(q.soft){       // the wind files it down and it trails grains; then it falls apart
    const float wear=1-dt*std::min(2.f,.25f+.045f*sp);q.l*=wear;q.w*=wear;q.t*=wear;if(rnd()<dt*(4+60*q.l))puff(q.p,q.v*.85f+any()*.4f,q.v*.4f,.07f+.35f*q.l,.45f,rnd(.35f,.8f),q.l>.12f?.55f:.40f,rnd()<.5f?SHEET:SPRAY);
    if(age>.06f&&q.l>.075f&&(rnd()<dt*(1.2f+.16f*sp)*std::min(2.f,q.l*7)||(q.l>.13f&&age>.22f&&!q.tree))){const Lump was=q;q.l=0;crumble(was);continue;}}
   if(known){const float lie=road+.45f*(std::min(q.l,q.t));
    if(q.p.z<lie){
     if(q.tree){Lump was=q;was.tree=false;was.p.z=road;if(landed.size()<64)landed.push_back(was);if(q.l>.11f){const UINT from=nl;q.l=0;burst(was,was.v*.6f,road,true);for(UINT k=from;k!=nl;k++)lumps[k%LUMPS].early=11;continue;}q.tree=false;q.early=11;}
     if(q.soft){const Lump was=q;q.l=0;burst(was,was.v,road,true);continue;}
     q.p.z=lie;if(q.v.z<-1.6f){q.v.z*=-.18f;q.v.x*=.55f;q.v.y*=.55f;q.spin=q.spin*.6f;}else{q.v.z=0;const float stop=expf(-dt*5.5f);q.v.x*=stop;q.v.y*=stop;q.spin=q.spin*stop;if(q.v.x*q.v.x+q.v.y*q.v.y<.02f){q.down=true;q.rest=f.time;q.p.z=road+onSnow(q.p.x,q.p.y,road)+.20f*std::min(q.l,q.t);if(q.l<.06f)q.early=std::max(q.early,9.f);}}
    }
   }else if(age>5){q.l=0;continue;}
  }
  P v=q.p-f.cam;if(v.dot(v)>75*75||q.l<.0022f*v.len())continue;
  // At rest a clod sinks into the snow and is snowed over.
  const float melt=q.down?sat(1-(f.time-q.rest-14+q.early)/20):1;if(melt<=.03f){q.l=0;continue;}
  send(q.shape,q.p-P{0,0,q.down?(1-melt)*q.t*.5f:0},q.x*(q.l*melt),q.y*(q.w*melt),q.z*(q.t*melt));
 }
}
// Beside a car that has stood there since we first saw it lie the pieces its edges have lost (Coat.h broke): a lump or two and crumbs round them.
// They keep to the ground where they fell, also when the car drives off.
struct Clod{P p,x,y,z;float l=0,w=0,t=0;int shape=0;};static Clod clods[150];static UINT nc=0;struct Laid{bool moved=false,done=false;float seen=0;};static std::unordered_map<int,Laid> laid;
static void fallen(int id,P o,P a,P b,P velocity){
 auto& l=laid[id];if(l.seen>0&&f.time-l.seen>20)l=Laid{};l.seen=f.time;if(velocity.dot(velocity)>.09f)l.moved=true;if(l.moved||l.done)return;
 auto it=Coat::cars.find(id);if(it==Coat::cars.end()||!it->second.ni)return;P v=o-f.cam;if(v.dot(v)>45*45)return;l.done=true;UINT h=UINT(id)*2654435761u;auto r=[&]{h=h*1664525u+1013904223u;return float(h>>8)*(1.f/16777216.f);};
 for(int k=0;k<it->second.breaks;k++){const auto& s=it->second.broke[k];const P way=a*s.out.x+b*s.out.y,side={-way.y,way.x,0};const P at=o+a*s.p.x+b*s.p.y+way*(.10f+.16f*r());
  for(int j=0,n=4+int(r()*5);j<n;j++){const bool big=j==0;const float size=big?std::min(.24f,s.deep*(1.0f+1.1f*r())):.018f+.045f*r()*r();const P q=at+(big?P{0,0,0}:way*((r()-.3f)*.38f)+side*((r()-.5f)*.55f));float road,settled;if(!under(q.x,q.y,road,settled)||fabsf(road-o.z)>1.6f)continue;
   Clod& c=clods[nc++%150];const float w=r()*6.283f,tip=(r()-.5f)*(big?.5f:1.6f);c.l=size*(1+.5f*r());c.w=size;c.t=size*(big?.55f+.3f*r():.7f);c.shape=big&&r()<.45f?int(r()*2.99f):SLABS+int(r()*(LOOSE-SLABS-.01f));
   c.x={cosf(w)*cosf(tip),sinf(w)*cosf(tip),sinf(tip)};c.y={-sinf(w),cosf(w),0};c.z=c.x.cross(c.y);c.p={q.x,q.y,road+onSnow(q.x,q.y,road)+c.t*.22f};}}
}
static void lieThere(IDirect3DDevice9* d,bool rx){
 bool any=false;for(auto& c:clods)any|=c.l>0;if(!any)return;shapesOnce(d,rx);
 for(auto& c:clods){if(c.l<=0)continue;P v=c.p-f.cam;const float far2=v.dot(v);if(far2>90*90){c.l=0;continue;}if(c.l<.0030f*sqrtf(far2)||(rx&&(c.l<.055f||far2>18*18)))continue;Coat::queue.push_back({&shapes[c.shape],c.p,c.x*c.l,c.y*c.w,c.z*c.t,true});}
 if((Coat::tick&255)==99)for(auto i=laid.begin();i!=laid.end();)if(f.time-i->second.seen>30)i=laid.erase(i);else ++i;
}
static std::vector<Vtx>& seen(){return Storm::Later::on?Storm::Later::ready[3]:air;}
static void indices(){const auto& air=seen();const size_t want=air.size()/4*6;while(order.size()<want){const UINT b=UINT(order.size()/6*4);for(UINT k:{0u,1u,2u,0u,2u,3u})order.push_back(b+k);}}
static IDirect3DPixelShader9* ps=nullptr;static IDirect3DTexture9 *look=nullptr;
static bool picture(IDirect3DDevice9* d){
 if(!look)look=readDDS(d,"blow_a.dds",false,4);
 return look!=nullptr;
}
static bool program(IDirect3DDevice9* d){
 static int once=0;if(ps&&look)return true;
 if(once!=life){once=life;if(ps)ps->Release();ps=nullptr;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
  static const std::string whole=std::string(Sun::read)+R"(
 sampler2D look:register(s0);sampler2D city:register(s1);sampler2D behind:register(s5);float4 eye:register(c0);float4 style:register(c1);row_major float4x4 VP:register(c8);float4 known:register(c12);
 float4 main(float4 c:COLOR0,float2 uv:TEXCOORD0,float3 world:TEXCOORD1,float2 pixel:VPOS):COLOR0{
  float4 t=tex2D(look,uv);float2 at=(pixel+.5)*style.zw;float d=length(world-eye.xyz),night=eye.w,a=t.a*c.a;
  // Filmed snow clouds are four fifths as bright as the sky, never white: they hide things by taking the contrast away.
  float3 light=lerp(float3(.715,.735,.765),float3(.115,.125,.150),night)*sunlit(world,0).rgb;
  if(style.y>.5){float3 s=(tex2D(city,at+float2(.03,.04)).rgb+tex2D(city,at+float2(-.03,.04)).rgb+tex2D(city,at+float2(.0,-.05)).rgb)*.3333;float l=dot(s,float3(.3,.55,.15));
   light*=1+lerp(.35*clamp(l-.45,-.4,.4),2.2*clamp(l-.10,-.05,.6),night);light*=1+night*clamp((s-l)*float3(1,.5,1),-.05,.2);}
  // Soft where it meets the car or the road.
  if(known.x>.5&&c.r>.95)a*=smoothstep(0,uv.y>.5?.12:.035,tex2D(behind,at).r-mul(float4(world,1),VP).w);
  return float4(light*t.rgb,a);})";const char* p=whole.c_str();
  ID3DBlob *code=nullptr,*err=nullptr;if(FAILED(cc(p,strlen(p),"blow",nullptr,nullptr,"main","ps_3_0",0,0,&code,&err)))Log("snow off cars shader: %s",err?(const char*)err->GetBufferPointer():"?");
  if(err)err->Release();if(code){d->CreatePixelShader((const DWORD*)code->GetBufferPointer(),&ps);code->Release();}FreeLibrary(lib);picture(d);Log("snow off cars shader %p texture %p",ps,look);}
 return ps&&look;
}
static void raster(IDirect3DDevice9* d,bool sampledCity){
 const auto& air=seen();if(air.empty()||!program(d))return;
 float mode[]={0,sampledCity?1.f:0.f,1.f/g_bbW,1.f/g_bbH};
 d->SetPixelShaderConstantF(1,mode,1);indices();d->SetPixelShader(ps);d->SetSamplerState(0,D3DSAMP_ADDRESSV,3);
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 d->SetTexture(0,look);d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
 d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,UINT(air.size()),UINT(air.size()/2),order.data(),D3DFMT_INDEX32,air.data(),sizeof(Vtx));
}
static void report(){if(alive||flying||!band.empty())Log("snow off cars: sheet of %u quads, %d pictures, %d pieces in the air",UINT(band.size()/4),alive,flying);}
// A pane breaks: its ice comes down with the glass. Crumbs from all over the pane, most from the thick rim, a little powder; the frame stays empty.
static void falls(UINT id,int window,float ice,P o,P a,P b,P z,P going){
 if(ice<.08f)return;std::unique_lock<std::mutex> hold(Rime::shelf,std::try_to_lock);if(!hold)return;Rime::Model* m=Rime::model(id);if(!m)return;
 for(auto& p:m->panes)if(p.window==window&&!p.v.empty())for(int k=0,want=int(8+22*ice);k<want;k++){
  const Rime::Vert& q=p.v[UINT(rnd()*p.v.size())%p.v.size()];const P at=o+a*(q.x*.00025f)+b*(q.y*.00025f)+z*(q.z*.00025f),n=(a*float(q.n[0])+b*float(q.n[1])+z*float(q.n[2])).unit(),v=going+n*rnd(-.5f,.9f)+any()*.35f+P{0,0,rnd(-.6f,.3f)};
  const float c=.008f+.020f*rnd()*rnd();lump(at,v,c*rnd(1.f,1.6f),c,c*.45f,false).spin=any()*rnd(4,14);if(k%4==0)puff(at,v*.8f,going,rnd(.05f,.10f),.30f,rnd(.4f,.8f),.45f*ice,SPRAY);}
}
}
