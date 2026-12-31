// What a road in winter leaves on a car that is driven on it: a haze of dried salt low down, a fan of it behind every wheel and over the tail,
// wet grey slush at the sills, packed slush in the wheel arches, small icicles under the sills, and glass that is clear only where the blades
// go. It grows with the way a car has driven (scripts/VIWinter Winter.cs, c.grime). VIWinter.ini CarGrime=0 leaves only the old salt line.
// grime.bin (tools/winter/bakeGrime.py) knows for each vehicle how much comes where. All cars of one kind share one mesh: FusionFix gives the
// amount to the shader, RTX takes one of sixteen steps.
namespace Grime {
using Rime::Vert;using Rime::Pane;struct Model{std::vector<Pane> panes;UINT used=0;};struct Sheet{Coat::Car mesh;UINT seen=0;};struct Draw{Sheet* s;P o,a,b,z;float level,off;Calm* calm;};
static std::unordered_map<UINT,long> where;static std::unordered_map<UINT,Model> models;static std::unordered_map<uint64_t,Sheet> sheets,clots;struct Face:Calm{std::shared_ptr<const Dents::Table> bent;Coat::Stay stay;int step=-1,fat=-1;uint64_t shown=0;UINT odd=0;};static std::unordered_map<int,Face> calms;static std::vector<Draw> queue;
static std::unordered_map<UINT,Skin::Print> prints;      // FusionFix: what the road throws up, one picture per model for the car's own paint (Skin.h)
static FILE* file=nullptr;static bool tried=false,wasRx=false;static int budget=0,drawn=0,made=0;static double spent=0,worst=0,given=0;static remixapi_MaterialHandle film=nullptr,mist=nullptr;static IDirect3DTexture9* look=nullptr;
// One mesh at a time is made, on the thread of Coat.h. Until it says so (oddState 3) verts, faces, models and file are its own.
// Which parts are left out, one bit each: 0, 1 the screens, 2 to 5 the doors, 6 bonnet, 7 boot (open or gone).
// A crash takes no dirt: bumpers and wings keep theirs, and the film is bent by the same table as the metal (Dents.h).
static int without(const Record& glass){return (int(glass.last)/2&63)|(glass.a.y>.5f?64:0)|(glass.a.z>.5f?128:0);}
struct Task{float deep=0,high=0;uint64_t key=0;UINT id=0,seed=0;float level=1;int gone=0;bool rx=false,clot=false,good=false,skin=false,plate=false;Skin::Atlas atlas;std::vector<Pane> glass;const void* blades=nullptr;double ms=0;std::shared_ptr<const Dents::Table> bent;};
static Task task;static std::vector<Coat::Out> verts;static std::vector<UINT> faces;static std::vector<remixapi_HardcodedVertex> vv;
static void index(){
 tried=true;file=open("grime.bin");if(!file)return;UINT h[2]={};bool ok=fread(h,4,2,file)==2&&h[0]==0x314c4749&&h[1]<1024;
 for(UINT i=0;ok&&i<h[1];i++){UINT c[2];const long at=ftell(file);ok=fread(c,4,2,file)==2&&c[1]&&c[1]<65;
  if(ok&&c[1]==64){UINT o=0;ok=fread(&o,4,1,file)==1&&where.count(o);if(ok)where[c[0]]=where[o];continue;}      // built like that one
  for(UINT j=0;ok&&j<c[1];j++){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;ok=fread(&p,12,1,file)==1&&p.nv&&p.ni%3==0&&p.ni<300000&&!fseek(file,long(p.nv)*16+long(p.ni+(p.ni&1))*2,SEEK_CUR);}
  if(ok)where[c[0]]=at;}
 if(!ok)where.clear();Log("winter grime: %u vehicles, ready %d",UINT(where.size()),ok);
}
static bool knows(UINT id){if(!tried)index();return where.count(id)!=0;}
static UINT clock=0;
static Model* model(UINT id){
 auto m=models.find(id);if(m!=models.end()){m->second.used=++clock;return &m->second;}
 auto w=where.find(id);if(w==where.end())return nullptr;
 if(models.size()>=3){auto old=models.begin();for(auto k=models.begin();k!=models.end();++k)if(k->second.used<old->second.used)old=k;models.erase(old);}
 UINT c[2];if(fseek(file,w->second,SEEK_SET)||fread(c,4,2,file)!=2){where.erase(w);return nullptr;}
 Model& out=models[id];out.used=++clock;out.panes.resize(c[1]);
 for(auto& q:out.panes){struct{unsigned char w,z;unsigned short nv;UINT ni;float wide;} p;bool ok=fread(&p,12,1,file)==1;
  if(ok){q.window=p.w;q.wide=p.wide;q.v.resize(p.nv);q.t.resize(p.ni+(p.ni&1));ok=fread(q.v.data(),16,p.nv,file)==p.nv&&(q.t.empty()||fread(q.t.data(),2,q.t.size(),file)==q.t.size());q.t.resize(p.ni);for(auto t:q.t)ok&=t<p.nv;}
  if(!ok){models.erase(id);where.erase(id);return nullptr;}}
 return &out;
}
static bool material(){static bool once=false;if(!once){once=true;film=Film::make(L"VIWinter\\grime_a.dds",L"VIWinter\\grime_e.dds",0x4956365347524d45ull,.40f,.86f);
 wchar_t at[MAX_PATH*2];if(GetFileAttributesW(SnowStuff::file(at,L"VIWinter\\grime_s.dds"))!=INVALID_FILE_ATTRIBUTES)mist=Film::make(L"VIWinter\\grime_s.dds",L"VIWinter\\grime_e.dds",0x4956365347524d53ull,.40f,.86f);}return film!=nullptr;}
// RTX: where on the picture a spot lies. Each metre to the side also goes up in the picture by an odd piece: upright runs stay upright, and no two metres of a car are alike.
static void lay(Coat::Out& o,float u,float v,float tile){o.u=u/tile;o.v=v/tile+.383f*o.u;}
static std::vector<float> fringe;      // for each corner of the paint: how much spray stands there, only where the veil runs out
// How much one spot shows at a level, and how much of that is slush. RTX has it in the corners of the mesh; FusionFix does the same per pixel (Coat.h, GRIME).
static DWORD ink(float much,float wet,float level,bool rx,P at,bool paint=false){
 if(!rx)return col(sat(much),sat(wet),0,1);
 // On paint the corners give only how much there is, evenly. They lie up to 18 cm apart: every noise worked out here became a cloud (Snow1229, Snow1324 Challenger). Single drops
 // are in the picture (makeGrime.py). Dried salt is a light grey, not white: lamps made the tail of a pick-up glow (Snow1307 s22).
 const float n=paint?0.f:.6f*Coat::grit(at.x*2.1f+at.y*2.3f,at.z*2.6f)+.4f*Coat::grit(at.x*6.f+at.y*6.3f+5,at.z*7.f),want=much*level*1.25f+n*.28f*sat(much*level*4),soak=Coat::ease((wet*level*1.25f+n*.45f-.30f)*2.2f);
 const float tone=paint?.80f-.30f*soak:.96f-.36f*soak,cover=std::max((paint?.90f:.95f)*Coat::ease((want-.02f)/.95f),.96f*soak);return paint?Film::skin(tone,cover):Film::tint(tone,cover);
}
static void body(const Pane& p,float level,bool rx){
 static std::vector<UINT> to;to.assign(p.v.size(),~0u);
 // It thins out upwards: thick on the sills and behind the wheels, a breath at the waist line (lead, 24 Dec: it climbed evenly). The tail is dirty all over.
 float z0=9,z1=-9;for(auto& q:p.v){z0=std::min(z0,q.z*.00025f);z1=std::max(z1,q.z*.00025f);}const float up1=1/std::max(.2f,z1-z0);
 auto corner=[&](UINT i)->UINT{if(to[i]!=~0u)return to[i];const auto& q=p.v[i];Coat::Out o;o.p=P{q.x*.00025f,q.y*.00025f,q.z*.00025f};o.n=P{q.n[0]/127.f,q.n[1]/127.f,q.n[2]/127.f}.unit();
  const float much=q.e/255.f*(1.12f-(.30f+.55f*std::min(1.f,o.n.x*o.n.x*1.6f))*Coat::ease(((o.p.z-z0)*up1-.16f)/.60f));
  o.c=ink(much,q.o/255.f,level,rx,o.p,true);if(rx){lay(o,q.u*.00025f,q.v*.00025f,1.2f);const float w=much*level*1.25f;fringe.push_back(Coat::ease((w-.02f)/.13f)*(1-Coat::ease((w-.24f)/.40f)));}else{o.u=q.u*.00025f;o.v=q.v*.00025f;}to[i]=UINT(verts.size());verts.push_back(o);return to[i];};
 // Keep the same indices as the dirt builds up. Opacity belongs to the film.
 for(UINT i:p.t)faces.push_back(corner(i));
}
// Windscreen and rear glass: a grey veil, cleared where the blades go; along the end of their arc stays a thin bank of what they pushed.
static void pane(const Pane& p,float level,bool rx,const void* blades){
 float lo=9,hi=-9;for(auto& q:p.v){lo=std::min(lo,q.z*.00025f);hi=std::max(hi,q.z*.00025f);}const float tall=std::max(.05f,hi-lo),fine=rx?.022f:.050f;
 struct Pt{P p,n;float u,v,r;};auto far1=[&](P at){return blades?Coat::bladeField(blades,at,1.f):1.f;};
 auto put=[&](const Pt& q){Coat::Out o;o.p=q.p-q.n*.0008f;o.n=q.n;const float low=sat(1-(q.p.z-lo)/tall),a=(p.window==1?.42f:.30f)+.22f*low;
  if(!rx)o.c=col(a,0,sat(.5f+q.r*8),blades?0.f:1.f);
  else{const float r=q.r+.006f*Coat::grit(q.p.x*38,q.p.z*38);o.c=ink(blades?a*Coat::ease((r+.012f)/.022f)+.30f*expf(-(r-.014f)*(r-.014f)/.00022f)+.035f:a,0,level,true,q.p);}
  if(rx)lay(o,q.u,q.v,1.2f);else{o.u=q.u;o.v=q.v;}verts.push_back(o);return UINT(verts.size()-1);};
 auto tri=[&](auto& self,const Pt& a,const Pt& b,const Pt& c,int deep)->void{
  if(blades){const Pt* q[3]={&a,&b,&c};int k=0;float far2=0;for(int i=0;i<3;i++){const P d=q[(i+1)%3]->p-q[i]->p;const float l=d.dot(d);if(l>far2){far2=l;k=i;}}
   if(deep<8&&far2>fine*fine&&std::min(fabsf(a.r),std::min(fabsf(b.r),fabsf(c.r)))<.03f+sqrtf(far2)*.6f){const Pt &x=*q[k],&y=*q[(k+1)%3],&z=*q[(k+2)%3];Pt m={(x.p+y.p)*.5f,x.n,(x.u+y.u)*.5f,(x.v+y.v)*.5f,0};m.r=far1(m.p);self(self,x,m,z,deep+1);self(self,m,y,z,deep+1);return;}}
  if(verts.size()<58000)for(const Pt* q:{&a,&b,&c})faces.push_back(put(*q));};
 for(size_t t=0;t+2<p.t.size();t+=3){Pt c[3];for(int k=0;k<3;k++){const auto& q=p.v[p.t[t+k]];c[k]={P{q.x*.00025f,q.y*.00025f,q.z*.00025f},P{q.n[0]/127.f,q.n[1]/127.f,q.n[2]/127.f}.unit(),q.u*.001f,q.v*.001f,0};c[k].r=far1(c[k].p);}tri(tri,c[0],c[1],c[2],0);}
}
// Packed slush: a lumpy bead along a line. in: into the body or arch, away: the side it bulges to, both unit; thick, wide, room in metres; dirt 0..1.
static void bead(const std::vector<P>& at0,const std::vector<P>& away0,P in,const std::vector<float>& thick0,float wide,float tone,float dirt,float seed,const std::vector<float>* room0=nullptr){
 constexpr int K=6;static std::vector<P> line,away;static std::vector<float> thick,room;line.clear();away.clear();thick.clear();room.clear();float run=0;
 for(size_t i=0;i+1<at0.size();i++){const P d=at0[i+1]-at0[i];const bool torn=d.len()>.22f;const int m=std::min(12,std::max(1,int(d.len()/.020f+.5f)));for(int k=0;k<m;k++){const float w=float(k)/m;line.push_back(at0[i]+d*w);away.push_back((away0[i]*(1-w)+away0[i+1]*w).unit());thick.push_back(torn?0.f:thick0[i]*(1-w)+thick0[i+1]*w);room.push_back(room0?(*room0)[i]*(1-w)+(*room0)[i+1]*w:9.f);}}
 const UINT at=UINT(verts.size());const size_t n=line.size();
 for(size_t i=0;i<n;i++){if(i)run+=(line[i]-line[i-1]).len();const float end=Coat::ease(std::min(i,n-1-i)/5.f),clod=1+.75f*Coat::grit(run*9+seed,1.3f)+.45f*Coat::grit(run*24,seed),deep=wide*(.75f+.4f*Coat::grit(run*12,seed+9));
  for(int k=0;k<K;k++){const float w=k*3.14159f/(K-1),lump=clod+.45f*Coat::grit(run*42+seed,k*1.7f);const float t=std::min(thick[i]*lump,room[i])*sinf(w)*end;
   verts.push_back({line[i]+in*(deep*(.5f-.5f*cosf(w))-.001f)+away[i]*(t-.008f),{0,0,0},col(tone*(1+.16f*Coat::grit(run*30+seed,k*1.1f)),.95f,sat(dirt+.25f*Coat::grit(run*17,k+seed)),1),run,k*.012f});}}
 for(size_t i=0;i+1<n;i++){if(thick[i]<.003f&&thick[i+1]<.003f)continue;for(int k=0;k+1<K;k++){const UINT a=at+UINT(i)*K+k,b=a+K;for(UINT q:{a,b,b+1,a,b+1,a+1})faces.push_back(q);}}
}
static void pack(const Model& m,float level,UINT seed,bool rx){
 auto r=[&](int k){return Frost::hash(seed*0x9e3779b1u^UINT(k)*0x85ebca6bu);};const size_t first=faces.size();
 for(auto& p:m.panes){if(p.window<30||p.window>42)continue;const size_t n=p.v.size();std::vector<P> at(n),to(n);std::vector<float> t(n),room(n);for(size_t i=0;i<n;i++){at[i]={p.v[i].x*.00025f,p.v[i].y*.00025f,p.v[i].z*.00025f};to[i]=P{p.v[i].n[0]/127.f,p.v[i].n[1]/127.f,p.v[i].n[2]/127.f};}
  const float sg=at[0].x<0?-1.f:1.f;
  if(p.window<40){      // the arch: most behind the wheel and at the top, torn off here and there, never as far as the tyre
   for(size_t i=0;i<n;i++){const float w=float(i)/(n-1);room[i]=sat(p.v[i].e*.001f-.007f);t[i]=std::min(room[i],(.010f+.030f*level)*(1.15f-.55f*w)*sat(.55f+1.4f*Coat::grit(i*.55f+r(p.window)*40,p.window*3.f)+.5f*(level-.5f)))*sat(level*2.2f-.25f);}
   bead(at,to,P{-sg,0,0},t,.050f+.035f*level,.56f,.80f,r(p.window+7)*50,&room);continue;}
  // Under the sill and the tail: a thin frozen rim, icicles in groups on it.
  const bool tail=p.window==42;const P in=tail?P{0,1,0}:P{-sg,0,0};for(size_t i=0;i<n;i++){to[i]={0,0,-1};t[i]=(.004f+.012f*level)*sat(.25f+1.3f*Coat::grit(i*.42f+r(p.window+3)*40,2.f))*sat(level*2-.4f);at[i]=at[i]+in*.006f;}
  bead(at,to,in,t,.030f,.66f,.45f,r(p.window+11)*50);
  const int want=int((tail?13:24)*sat(level*1.7f-.55f));
  for(int k=0;k<want;k++){const float w=r(100+p.window*64+k*3)*(n-1.01f);const size_t i=size_t(w);const float group=Coat::grit(w*.33f+r(p.window)*30,7.f);if(group<-.05f)continue;const P a=at[i]+(at[i+1]-at[i])*(w-i)+in*(.004f+.016f*r(101+p.window*64+k*3));const float s=r(102+p.window*64+k*3),l=(.018f+.085f*s*s*s)*(.7f+.6f*sat(group*2))*(.5f+.5f*level),R=.0035f+.030f*l;
   const UINT b=UINT(verts.size());for(int j=0;j<5;j++){const float q=j*1.2566f+k;verts.push_back({a+P{cosf(q)*R,sinf(q)*R,.002f},{0,0,0},col(.66f,.9f,.30f,1),a.y+.02f*j,a.z});}verts.push_back({a+P{0,-.12f*l,-l},{0,0,0},col(.74f,.9f,.12f,1),a.y,a.z-l});
   for(int j=0;j<5;j++)for(UINT q:{b+j,b+5u,b+(j+1)%5u})faces.push_back(q);}
 }
 // Every face looks away from the car or down: that is where it is seen from.
 for(size_t t=first;t+2<faces.size();t+=3){auto &a=verts[faces[t]],&b=verts[faces[t+1]],&c=verts[faces[t+2]];P w=(b.p-a.p).cross(c.p-a.p);const float sx=a.p.x<0?-1.f:1.f;if(w.x*sx*.6f-w.z<0){w=w*-1.f;std::swap(faces[t+1],faces[t+2]);}a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;}
 for(auto& v:verts){v.n=(v.n+P{0,0,1e-9f}).unit();if(rx){const float l=((v.c>>16)&255)/255.f,k=(v.c&255)/255.f;v.c=col(l*(1-.42f*k),l*(1-.46f*k),l*(1-.52f*k),1);}}
}
// Snow against a car that has stood in it: a ragged little bank round its footprint, leaning on sills, bumper and tyres, with gaps where the wind
// goes through under it. deep: how high it lies on open ground, metres; high 0..1. It stays behind when the car drives off.
static void bank(const Model& m,float deep,float high,UINT seed,bool rx){
 auto r=[&](int k){return Frost::hash(seed*0x9e3779b1u^UINT(k)*0x85ebca6bu);};
 for(auto& p:m.panes){if(p.window!=50)continue;const int n=int(p.v.size());const float road=p.wide,top=road+deep,off=r(1)*90,lee=r(2)*6.283f;constexpr int K=6;UINT cols=0;float run=0;static std::vector<float> have;have.clear();const UINT at=UINT(verts.size());
  auto spot=[&](int i){const auto& q=p.v[(i+n)%n];return P{q.x*.00025f,q.y*.00025f,q.z*.00025f};};auto way=[&](int i){const auto& q=p.v[(i+n)%n];return P{q.n[0]/127.f,q.n[1]/127.f,0};};
  for(int i=0;i<n;i++){const P a=spot(i),b=spot(i+1);P e=b-a;e.z=0;const int parts=std::min(12,std::max(1,int(e.len()/.045f+.5f)));
   for(int k=0;k<parts;k++){const float w=float(k)/parts;const P o=a*(1-w)+b*w,u=(way(i-1)+way(i)*(2+0.f)+way(i+1)*(1+w)).unit();run+=e.len()/parts;
    const float blown=.62f+.38f*(u.x*cosf(lee)+u.y*sinf(lee)),noise=.55f+.75f*Coat::grit(run*1.15f+off,3)+.40f*Coat::grit(run*3.3f+off,9)+.05f*Coat::grit(run*8,off),meets=sat((top+.13f-o.z)*12),h=std::max(-.02f,-.02f*(1-meets)+meets*(.035f+.085f*high)*(noise*1.25f-.12f)*blown*(.7f+.3f*fabsf(u.x)));
    const float W=.10f+1.9f*std::max(0.f,h)+.05f*Coat::grit(run*2.1f+off,21);have.push_back(h);cols++;
    const float s[K]={-.16f,-.03f,.28f*W,.62f*W,W,W+.10f},t[K]={road+.35f*deep,top+h,top+h*.80f,top+h*.30f,top-.012f,road-.03f};
    for(int j=0;j<K;j++){const float g=j&&j<K-1?(.014f*Coat::grit((o.x+u.x*s[j])*7+off,(o.y+u.y*s[j])*7)+.006f*Coat::grit((o.x+u.x*s[j])*19,(o.y+u.y*s[j])*19+off))*sat(h*30):0.f;P v=o+u*(s[j]+g);v.z=t[j]+g*.8f;verts.push_back({v,{0,0,0},col(.885f*(rx?1.f:1-.50f*expf(-90*std::max(0.f,s[j]+.02f)*std::max(0.f,s[j]+.02f))),.28f,sat(.05f+.10f*Coat::grit(run*2,j+off)),1),v.x,v.y});}}}
  for(UINT i=0;i<cols;i++){const UINT i2=(i+1)%cols;if(have[i]<.006f&&have[i2]<.006f)continue;for(int k=0;k+1<K;k++){const UINT a=at+i*K+k,b=at+i2*K+k;for(UINT q:{a,b,b+1,a,b+1,a+1})faces.push_back(q);}}}
 for(size_t t=0;t+2<faces.size();t+=3){auto &a=verts[faces[t]],&b=verts[faces[t+1]],&c=verts[faces[t+2]];P w=(b.p-a.p).cross(c.p-a.p);if(w.z<0){w=w*-1.f;std::swap(faces[t+1],faces[t+2]);}a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;}
 for(auto& v:verts){v.n=(v.n+P{0,0,1e-9f}).unit();if(rx)v.c=col(.885f,.882f,.878f,1);}
}
static size_t skinV=0,skinF=0;      // RTX: so many corners and faces of the dirt belong to the paint (Film.h), the rest lies on glass
static void build(){
 const double t0=LivePose::seconds();verts.clear();faces.clear();fringe.clear();task.good=false;skinV=skinF=0;
 try{if(Model* m=model(task.id)){
  if(task.high>0)bank(*m,task.deep,task.high,task.seed,task.rx);
  else if(task.clot)pack(*m,task.level,task.seed,task.rx);
  else{if(task.plate){for(auto& p:m->panes)if(p.window<30)body(p,1,false);Skin::lay(task.atlas,128,verts,faces);verts.clear();faces.clear();}
   if(!task.skin)for(auto& p:m->panes)if(p.window<30&&(p.window==8||!(task.gone>>(p.window-8)&1)))body(p,task.level,task.rx);
   const size_t flat=verts.size();if(task.rx&&task.bent)for(auto& v:verts)task.bent->bend(v.p,v.n);
   if(task.rx&&Film::inPaint()){Coat::sheer(verts,faces);Film::turn(faces,[&](UINT i){return verts[i].p;},[&](UINT i){return verts[i].n;});skinV=verts.size();skinF=faces.size();}
   for(auto& p:task.glass)if(!(task.gone>>p.window&1))pane(p,task.level,task.rx,p.window==0&&Coat::bladeField?task.blades:nullptr);
   if(task.rx&&task.bent)for(size_t i=flat;i<verts.size();i++)task.bent->bend(verts[i].p,verts[i].n);}
  if(task.rx&&!task.clot&&task.high<=0){Coat::sheer(verts,faces,skinF);static std::vector<UINT> g;g.assign(faces.begin()+skinF,faces.end());Film::turn(g,[&](UINT i){return verts[i].p;},[&](UINT i){return verts[i].n;});std::copy(g.begin(),g.end(),faces.begin()+skinF);}
  if(task.rx){vv.assign(verts.size(),remixapi_HardcodedVertex{});for(size_t i=0;i<verts.size();i++){auto& o=vv[i];const auto& v=verts[i];memcpy(o.position,&v.p,12);memcpy(o.normal,&v.n,12);o.texcoord[0]=v.u;o.texcoord[1]=v.v;o.color=task.clot?v.c|0xff000000:v.c;}}
  task.good=true;}}catch(...){}
 task.ms=1000*(LivePose::seconds()-t0);
}
static void take(IDirect3DDevice9* d){
 made++;spent+=task.ms;worst=std::max(worst,task.ms);if(task.rx!=wasRx)return;const double t0=LivePose::seconds();auto& c=(task.clot?clots:sheets)[task.key].mesh;auto& s=(task.clot?clots:sheets)[task.key];s.seen=Coat::tick;
 bool up=task.good;if(up&&task.plate){Skin::Print& p=prints[task.id];if(Skin::make(d,p,task.atlas))p.used=Coat::tick;else prints.erase(task.id);}
 if(up&&task.rx&&skinV){static std::vector<remixapi_HardcodedVertex> part;static std::vector<UINT> to;part.assign(vv.begin(),vv.begin()+skinV);up=material()&&Coat::rayMesh(c.haze,part,faces.data(),skinF,film);
  if(up&&mist&&fringe.size()==skinV){to.clear();for(size_t t=0;t+2<skinF;t+=3)if(std::max(fringe[faces[t]],std::max(fringe[faces[t+1]],fringe[faces[t+2]]))>.02f)to.insert(to.end(),{faces[t],faces[t+1],faces[t+2]});
   static std::vector<UINT> as;as.assign(skinV,~0u);std::vector<remixapi_HardcodedVertex> few;for(auto& i:to){if(as[i]==~0u){as[i]=UINT(few.size());auto w=part[i];for(int k=0;k<3;k++)w.position[k]+=w.normal[k]*.0005f;w.texcoord[0]*=1.5f;w.texcoord[1]*=1.5f;w.color=Film::skin(.90f,fringe[i]);few.push_back(w);}i=as[i];}
   if(!to.empty())Coat::rayMesh(c.film,few,to.data(),to.size(),mist);}
  part.assign(vv.begin()+skinV,vv.end());to.assign(faces.begin()+skinF,faces.end());for(auto& i:to)i-=UINT(skinV);up=up&&Coat::rayMesh(c.h,part,to.data(),to.size(),film);}
 else if(up&&!faces.empty())up=task.rx?(task.clot?Coat::rxMaterial():material())&&Coat::rayMesh(c.h,vv,faces.data(),faces.size(),task.clot?Coat::snow:film):Coat::buffers(d,c,verts,faces);
 c.nv=UINT(verts.size());c.ni=c.solid=up?UINT(faces.size()):0;if(!up&&task.good){Coat::drop(c);(task.clot?clots:sheets).erase(task.key);}given=std::max(given,1000*(LivePose::seconds()-t0));
}
// Asks for a mesh. The glass is copied, for its owner (Rime.h) may throw it away while the other thread reads.
static bool ask(IDirect3DDevice9* d,uint64_t key,UINT id,float level,int gone,bool rx,bool clot,UINT seed,float deep=0,float high=0,std::shared_ptr<const Dents::Table> bent=nullptr){
 if(budget<=0)return false;{std::lock_guard<std::mutex> hold(Coat::gate);if(Coat::oddState)return false;}
 task.key=key;task.bent=bent;task.id=id;task.level=level;task.gone=gone;task.rx=rx;task.clot=clot;task.seed=seed;task.deep=deep;task.high=high;task.skin=!rx&&!clot&&Skin::wanted();task.plate=task.skin&&!prints.count(id);task.glass.clear();task.blades=nullptr;
 if(!clot){std::unique_lock<std::mutex> hold(Rime::shelf,std::try_to_lock);if(!hold)return false;      // the ice is being made from it: next frame
  auto* g=Rime::model(id);if(!g&&Rime::where.count(id))return false;if(g){if(!Wipers::tried)Wipers::load();for(auto& p:g->panes)if(p.window<2)task.glass.push_back(p);auto w=Wipers::kinds.find(id);if(w!=Wipers::kinds.end())task.blades=&w->second;}}
 budget--;if(Coat::direct){build();take(d);return true;}
 {std::lock_guard<std::mutex> hold(Coat::gate);Coat::oddJob=build;Coat::oddState=1;}Coat::wake();return false;
}
// level 0..1. gone: doors that stand open or are lost, bit = window; 1, 2: windscreen, rear glass.
static void add(IDirect3DDevice9* d,int car,UINT id,float level,int gone,P o,P a,P b,P z,bool rx){
 if(level<.04f||!knows(id))return;const P v=o-f.cam;const float dd=v.dot(v);if(dd>(rx?18*18.f:36*36.f))return;if(rx&&!material())return;
 if(rx!=wasRx){for(auto* m:{&sheets,&clots})for(auto& s:*m)Coat::drop(s.second.mesh);sheets.clear();clots.clear();for(auto& p:prints)Skin::let(p.second);prints.clear();wasRx=rx;}
 // Asked for: this level, or for the time being what is there of the same car with other doors or one step cleaner.
 // Until it is there the last one stays, or the whole car would be clean for some frames each time a door opens.
 Face& me=calms[car];const int step=me.step=std::max(1,Coat::settle(me.step,level*16));if(rx)RxDents::get(car,o,me.bent);const UINT dent=rx&&me.bent?1+(me.bent->serial*37u+UINT(car)*977u)%65535u:0;      // a bent car has a film of its own
 const uint64_t key=uint64_t(dent)<<48|uint64_t(id)<<16|uint64_t(gone&511)<<5|(rx?step|(Film::inPaint()?0x4000:0):Skin::wanted()?0x4000:0);
 auto it=sheets.find(key);if(it==sheets.end()){if(ask(d,key,id,rx?step/16.f:1.f,gone,rx,false,0,0,0,dent?me.bent:nullptr))it=sheets.find(key);else if(rx)for(int k=1;k<step&&it==sheets.end();k++)it=sheets.find(key-k);}
 if(it!=sheets.end()){me.shown=it->first;me.odd=0;}
 else if(UINT(me.shown>>16)==id&&me.stay.keeps(UINT(me.shown>>48),dent)&&(T_snowparts<.5f||!(key&~me.shown&(511ull<<5)))){if(!me.odd)me.odd=Coat::tick;if((me.shown>>5&511)==UINT(gone&511)||Coat::tick-me.odd<20)it=sheets.find(me.shown);}
 if(it!=sheets.end()){it->second.seen=Coat::tick;if(it->second.mesh.ni)queue.push_back({&it->second,o,a,b,z,level,(car&63)*.137f,&me});}
 if(!rx&&Skin::wanted()){auto p=prints.find(id);if(p!=prints.end()&&p->second.t){p->second.used=Coat::tick;Skin::soil(car,&p->second,level*sat((36-sqrtf(dd))/6),(car&63)*.137f,(car&63)*.137f*1.7f);}}
 // The solid part, near only.
 if(dd>(rx?11*11.f:20*20.f)||level<.2f)return;const int fat=me.fat=std::max(1,Coat::settle(me.fat,level*4));const uint64_t k2=uint64_t(id)<<16|UINT(car*7&3)<<8|fat;auto c=clots.find(k2);
 if(c==clots.end()){if(!ask(d,k2,id,fat*.25f,0,rx,true,UINT(k2*2654435761u>>7)))return;c=clots.find(k2);if(c==clots.end())return;}
 c->second.seen=Coat::tick;if(c->second.mesh.ni)Coat::queue.push_back({&c->second.mesh,o,a,b,z,false,&me});
}
struct Ring{UINT model=0,seen=0;uint64_t key=0;float deep=0,high=0;P o,a,b,z;Calm calm;};static std::unordered_map<int,Ring> rings;
// high 0..1: how much has banked up against this car (0: it moves, or came just now).
static void stand(int car,UINT id,float high,P o,P a,P b,P z){
 static const bool wanted=GetPrivateProfileIntA("Winter","CarBanks",0,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;      // off: they still look like slabs somebody left there (Snow1032, Snow1033)
 if(!wanted||high<.05f||!knows(id))return;const P v=o-f.cam;if(v.dot(v)>32*32.f||Snow::amount<.05f||z.z<.96f)return;
 Ring& r=rings[car];const P d=r.o-o;if(r.model!=id||d.dot(d)>.09f){r=Ring{};r.model=id;r.o=o;r.a=a;r.b=b;r.z=z;}
 const int up=std::min(3,1+int(high*3)),deep=std::min(2,std::max(1,int(Snow::amount*50+.5f)));if(!r.key||fabsf(r.high-up)>.5f||fabsf(r.deep-deep)>1.5f){r.high=float(up);r.deep=float(deep);r.key=uint64_t(id)<<16|0x8000|UINT(car*11&7)<<8|UINT(deep)<<4|UINT(up);}
}
static void banks(IDirect3DDevice9* d,bool rx){
 for(auto i=rings.begin();i!=rings.end();){Ring& r=i->second;const P v=r.o-f.cam;const float dd=v.dot(v);if(dd>48*48.f){i=rings.erase(i);continue;}
  if(dd<(rx?16*16.f:32*32.f)){auto c=clots.find(r.key);if(c==clots.end()&&ask(d,r.key,r.model,1,0,rx,true,UINT(r.key*2654435761u>>5),r.deep*.02f,r.high*.3333f))c=clots.find(r.key);if(c!=clots.end()){c->second.seen=Coat::tick;if(c->second.mesh.ni)Coat::queue.push_back({&c->second.mesh,r.o,r.a,r.b,r.z,false,&r.calm});}}
  ++i;}
}
static void lose(){queue.clear();for(auto* m:{&sheets,&clots}){for(auto& s:*m)Coat::lose(s.second.mesh);for(auto& s:*m)Coat::drop(s.second.mesh);m->clear();}}
static void begin(IDirect3DDevice9* d=nullptr){queue.clear();budget=1;
 bool done=false;{std::lock_guard<std::mutex> hold(Coat::gate);done=Coat::oddState==3;}if(done&&d){take(d);std::lock_guard<std::mutex> hold(Coat::gate);Coat::oddState=0;}
 if((Coat::tick&63)==37){for(auto* m:{&sheets,&clots})for(auto i=m->begin();i!=m->end();)if(Coat::tick-i->second.seen>300){Coat::drop(i->second.mesh);i=m->erase(i);}else ++i;if(calms.size()>200)calms.clear();if(prints.size()>40)for(auto i=prints.begin();i!=prints.end();)if(Coat::tick-i->second.used>2000){Skin::let(i->second);i=prints.erase(i);}else ++i;}}
static void placeAll(){const float glow=Film::T_ice*Film::day();for(auto& q:queue){drawn++;const bool still=q.calm->still(q.o,q.a,q.b,q.z);const P v=f.cam-q.o;Film::place(q.s->mesh.h,q.o,q.a,q.b,q.z,glow,still,false,false,fabsf(v.dot(q.a))<1.05f&&fabsf(v.dot(q.b))<2.2f&&v.dot(q.z)>-.5f&&v.dot(q.z)<1.4f);Film::place(q.s->mesh.haze,q.o,q.a,q.b,q.z,0,still,false,true);Film::place(q.s->mesh.film,q.o,q.a,q.b,q.z,0,still,false,true);}}
// FusionFix: first of all that lies on a car. The ice, the driven snow and the coat come over it.
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back){
 if(!Coat::program(d)||!Coat::soiled)return;static int once=0;if(!look&&once!=life){once=life;look=readDDS(d,"grime_ff.dds");}if(!look||queue.empty())return;
 Lamps::bind(d);{float g[4]={T_lamp,T_carred,0,0};d->SetPixelShaderConstantF(7,g,1);}
 d->SetVertexShader(Coat::vsh);d->SetPixelShader(Coat::soiled);d->SetTexture(0,Coat::grain?Coat::grain:tex[2]);Coat::bindDrive(d);d->SetTexture(2,look);d->SetSamplerState(0,D3DSAMP_ADDRESSU,1);d->SetSamplerState(0,D3DSAMP_ADDRESSV,1);d->SetSamplerState(1,D3DSAMP_ADDRESSU,3);d->SetSamplerState(1,D3DSAMP_ADDRESSV,3);
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 float mode[4]={0.f,1.f,1.f/g_bbW,1.f/g_bbH};d->SetPixelShaderConstantF(1,mode,1);d->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 for(auto& q:queue){auto& c=q.s->mesh;if(!c.vb||!c.ib)continue;P v=q.o-f.cam;float front=v.dot(f.dir);if(front<-4.8f||fabsf(v.dot(right))>4.6f+1.45f*std::max(front,0.f))continue;drawn++;
  float m[16]={q.a.x,q.a.y,q.a.z,0,q.b.x,q.b.y,q.b.z,0,q.z.x,q.z.y,q.z.z,0,q.o.x,q.o.y,q.o.z,1},k[4]={q.level,q.off,q.off*1.7f,0};Coat::carMatrix(d,m,q.o,q.a,q.b);d->SetPixelShaderConstantF(4,m,3);d->SetPixelShaderConstantF(2,k,1);
  d->SetStreamSource(0,c.vb,0,36);d->SetIndices(c.ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,c.nv,0,c.ni/3);}
 d->SetTexture(7,nullptr);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);
}
static void report(){if(drawn){UINT b=0;for(auto* m:{&sheets,&clots})for(auto& s:*m)b+=s.second.mesh.vcap*36+s.second.mesh.icap*2;Log("winter grime: %d drawn, %d meshes built beside the game in %.1f ms, worst %.1f, on its thread at most %.2f; %u sheets, %u packed, %.1f MB on the card",drawn,made,spent,worst,given,UINT(sheets.size()),UINT(clots.size()),b/1048576.);}drawn=made=0;spent=worst=given=0;}
}
