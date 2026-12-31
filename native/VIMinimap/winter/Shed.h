// Snow that comes out of trees and bushes when something shakes them: a body brushing past, a shot, a blast, a car, rotor wash, a gust.
// shed.bin (tools\winter\trees\shedbake.py) cuts every tree into 48 parts, six heights by eight directions, in the order of its own
// triangles. The lumps and the powder are those of Blowoff.h. The shaken part stays bare: the game's own draw of that one tree leaves its
// snow out and takes the same twigs without snow. After ten to twenty minutes of snowfall it is full again, never while somebody looks.
// Record 28: a = place, b = velocity or direction, w = 0 body, 1 shot, 2 blast, 3 car, 4 rotor; h = reach or jolt, last = number of the event.
namespace Shed {
typedef unsigned long long Parts;constexpr int N=48;static Parts one(int k){return Parts(1)<<k;}static constexpr Parts ALL=0xffffffffffffull,LOW=0xffffffull;      // LOW: the lower three heights
struct Cell{float low,r0,r1,p[4][3];};
struct Model{char name[28];UINT nv,pc;int tex;float height,trunk,reach,t[5];UINT kind,card[N+1],snow[N+1];Cell cell[N];};      // kind 0 conifer, 1 bare tree, 2 bush
struct Tree{float x,y,z,yaw;UINT model;};
struct Bare{Parts mask=0;float back[N]={};};
struct Live{P at;UINT tree;Parts mask;};
static std::vector<Model> models;static std::vector<Tree> trees;static std::unordered_map<int,std::pair<UINT,UINT>> grid;static std::unordered_map<UINT,Bare> bare;
static std::vector<Live> live;static UINT want[64]={};static IDirect3DTexture9* twigs[32]={};static int tried[32]={};
static float grown=0,gustAt=0,askAt=0;static int events=0,split=0,ready=0;static float worstTurn=0;
static bool asked(){
 if(Options::configured())return true; // the live master and per-feature gates are now in tick()
 static int is=-1;if(is<0){is=1;if(FILE* f=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,f)){int v=0;if(sscanf(l," TreeShed = %d",&v)==1){is=v!=0;break;}}fclose(f);}}return is==1;}
static int key(float x,float y){return int(floorf(x/16))*4096+int(floorf(y/16));}
static bool load(){
 if(ready)return ready>0;ready=-1;FILE* fp=open("shed.bin");if(!fp){Log("winter trees: shed.bin missing, no snow falls out of them");return false;}
 char tag[4]={};UINT n[2]={};bool ok=fread(tag,1,4,fp)==4&&!memcmp(tag,"SHD1",4)&&fread(n,4,2,fp)==2&&n[0]<200&&n[1]<200000;
 if(ok){models.resize(n[0]);trees.resize(n[1]);ok=fread(models.data(),sizeof(Model),n[0],fp)==n[0]&&fread(trees.data(),sizeof(Tree),n[1],fp)==n[1];}fclose(fp);
 for(auto& t:trees)if(t.model>=models.size())ok=false;
 if(!ok){models.clear();trees.clear();Log("winter trees: shed.bin not readable");return false;}
 for(auto& m:models){m.trunk=std::min(m.trunk,2.4f);m.name[27]=0;}
 for(UINT i=0;i<trees.size();i++){auto& g=grid[key(trees[i].x,trees[i].y)];if(!g.second)g.first=i;g.second++;}
 ready=1;Log("winter trees: snow can fall out of %u trees and bushes, %u kinds",UINT(trees.size()),UINT(models.size()));return true;
}
template<class F> static void around(P p,float r,F f){
 const int x0=int(floorf((p.x-r)/16)),x1=int(floorf((p.x+r)/16)),y0=int(floorf((p.y-r)/16)),y1=int(floorf((p.y+r)/16));
 for(int x=x0;x<=x1;x++)for(int y=y0;y<=y1;y++){auto g=grid.find(x*4096+y);if(g==grid.end())continue;for(UINT i=g->second.first,e=i+g->second.second;i<e;i++){const float X=trees[i].x-p.x,Y=trees[i].y-p.y;if(X*X+Y*Y<r*r)f(i);}}
}
static P local(const Tree& t,P p){const float c=cosf(t.yaw),s=sinf(t.yaw),x=p.x-t.x,y=p.y-t.y;return {x*c+y*s,y*c-x*s,p.z-t.z};}
static P world(const Tree& t,const float* q){const float c=cosf(t.yaw),s=sinf(t.yaw);return {t.x+q[0]*c-q[1]*s,t.y+q[0]*s+q[1]*c,t.z+q[2]};}
// Parts whose twigs an upright body of radius r between z0 and z1 touches.
static Parts touch(const Model& m,const Tree& t,P p,float r,float tall){
 const P q=local(t,p);const float d=sqrtf(q.x*q.x+q.y*q.y),a=atan2f(q.y,q.x);Parts mask=0;
 for(int k=0;k<N;k++){const Cell& c=m.cell[k];if(c.low>1e8f||q.z+tall<c.low||q.z>(k<40?m.t[k/8]:m.height)||d<c.r0-r||d>c.r1+r)continue;
  float turn=a-(k%8+.5f)*.7853982f;turn-=6.2831853f*roundf(turn/6.2831853f);if(d*(fabsf(turn)-.3926991f)<r)mask|=one(k);}
 return mask;
}
static float rnd(float a,float b){return Blow::rnd(a,b);}
static int drop(UINT i,Parts mask,P push,float force,int most,float hang=1){
 const Tree& t=trees[i];if(t.z<9.5f&&t.x>-131.9f&&t.x<-109.5f&&t.y>459.f&&t.y<483.f&&Court::ours())return 0;      // two birches of the old court stood where the ice is: a skater brushed snow out of them (Snow1164)
 const Model& m=models[t.model];for(int k=0;k<N;k++)if(m.cell[k].low>1e8f)mask&=~one(k);
 auto old=bare.find(i);if(old!=bare.end())mask&=~old->second.mask;if(!mask)return 0;if(old==bare.end()&&bare.size()>=256)return 0;
 Bare& b=bare[i];b.mask|=mask;int list[N],n=0;for(int k=0;k<N;k++)if(mask>>k&1){list[n++]=k;b.back[k]=grown+rnd(600,1200);}
 events++;P off=P{t.x,t.y,t.z}-f.cam;if(off.dot(off)>75*75)return n;
 {float z=0;for(int k=0;k<n;k++)z+=m.cell[list[k]].low/n;const float h=std::max(.3f,z);if(off.dot(off)<34*34&&(m.kind!=2||n>2))Hear::fell({t.x,t.y,t.z},sat(n*(m.kind==0?.055f:m.kind==1?.040f:.02f)*(.5f+.5f*force)),sqrtf(h*.204f)*1.25f);}      // it is heard when it reaches the ground
 const P wind=Storm::w.wind,rel=wind-P{f.wind*4.f,0,0};const int lumps=std::min(most,3+int((2.f+n)*force*rnd(.8f,1.3f)));const float big=m.kind==0?.19f:m.kind==1?.115f:.080f;
 for(int k=0;k<lumps;k++){
  const P at=world(t,m.cell[list[int(rnd(0,n-.01f))]].p[int(rnd(0,3.99f))])+Blow::any()*.10f;const float s=big*rnd(.6f,1.5f);
  Blow::Lump& q=Blow::lump(at,push*rnd(.1f,.35f)+Blow::any()*(.25f+.5f*force)-P{0,0,rnd(0,.5f)},s*(m.kind==2?rnd(1.f,1.6f):rnd(1.f,1.7f)),s*rnd(.8f,1.1f),s*rnd(.5f,.8f),false);q.spin=Blow::any()*rnd(1.f,5.f);q.tree=true;
  Blow::puff(at,push*.1f+wind*.2f-P{0,0,rnd(.3f,1.f)},rel,rnd(.10f,.2f),.5f,rnd(.7f,1.4f),.55f,Blow::SHEET);Blow::puff(at,push*.15f+Blow::any()*.4f-P{0,0,rnd(.2f,1.f)},rel,rnd(.12f,.22f),.3f,rnd(.6f,1.1f),.85f,Blow::SPRAY);
 }
 const int veil=std::min(34,8+n*2+int(12*force));                          // the fine part hangs behind and drifts off
 for(int k=0;k<veil;k++){
  const P at=world(t,m.cell[list[k%n]].p[k&3])+Blow::any()*.25f;const float w=m.kind==2?.6f:1.f;
  Blow::puff(at,push*rnd(.05f,.2f)+wind*rnd(.15f,.4f)+Blow::any()*.35f-P{0,0,rnd(.1f,.6f)},rel,rnd(.24f,.44f)*w,.50f*w,rnd(.9f,1.7f)*hang,rnd(.42f,.62f),Blow::SHEET);
  if(k%2)Blow::puff(at,wind*rnd(.1f,.3f)+Blow::any()*.4f-P{0,0,rnd(.2f,.9f)},rel,rnd(.18f,.34f)*w,.5f,rnd(.7f,1.3f)*hang,.75f,Blow::SPRAY);
 }
 return n;
}
static void body(P p,P v){
 around(p,14,[&](UINT i){const Model& m=models[trees[i].model];const Parts k=touch(m,trees[i],p,.38f,1.95f);if(k)drop(i,k,v,sat(.25f+v.len()*.10f),m.kind==2?4:6);});
}
static void shot(P p,P dir,float far_){
 float best=far_;UINT tree=0;int cell=-1;const P mid=p+dir*(far_*.5f);
 around(mid,far_*.5f+14,[&](UINT i){const Tree& t=trees[i];const Model& m=models[t.model];P q=P{t.x,t.y,t.z+m.height*.5f}-p;const float along=q.dot(dir);if(along<-m.reach||along>best+m.reach)return;P side=q-dir*along;if(side.dot(side)>(m.reach+m.height*.5f)*(m.reach+m.height*.5f))return;
  for(int k=0;k<N;k++)if(m.cell[k].low<1e8f)for(int j=0;j<4;j++){P e=world(t,m.cell[k].p[j])-p;const float a=e.dot(dir);if(a<1||a>best)continue;e=e-dir*a;const float r=m.kind==2?.35f:1.15f;if(e.dot(e)<r*r){best=a;tree=i;cell=k;}}});
 if(cell>=0)drop(tree,one(cell),dir*2.f,.5f,5,1.7f);
}
static void blast(P p,float r){
 around(p,r+13,[&](UINT i){const Tree& t=trees[i];const Model& m=models[t.model];Parts k=0;for(int c=0;c<N;c++)if(m.cell[c].low<1e8f){P e=world(t,m.cell[c].p[0])-p;if(e.dot(e)<r*r)k|=one(c);}
  if(k){P away=P{t.x,t.y,t.z+2}-p;const float d=std::max(1.f,away.len());drop(i,k,away*(6.f/d),1,14,1.7f);}});
}
static void car(P p,P v,float jolt){
 const float speed=v.len();
 around(p,6,[&](UINT i){const Tree& t=trees[i];const Model& m=models[t.model];if(fabsf(t.z-p.z)>3)return;const float X=t.x-p.x,Y=t.y-p.y,d=sqrtf(X*X+Y*Y);
  if(m.kind==2){if(speed>2&&d<m.reach*.7f+1.3f)drop(i,ALL,v,.6f,10);}
  else if(jolt>2.5f&&d<2.9f+m.trunk)drop(i,jolt>8?ALL:LOW,v*.2f,sat(jolt*.1f),24);});
}
static void rotor(P p){
 UINT pick=0;int n=0;around(p,17,[&](UINT i){const Tree& t=trees[i];const float under=p.z-t.z-models[t.model].height;if(under<-2||under>26)return;auto b=bare.find(i);if(b!=bare.end()&&(b->second.mask|0xffff)==ALL)return;n++;if(rnd(0,float(n))<1)pick=i;});
 if(n){const Tree& t=trees[pick];P out=P{t.x,t.y,t.z}-p;out.z=0;drop(pick,one(int(rnd(16,N-.01f))),out*(3/std::max(1.f,out.len())),.7f,8);}
}
static void gust(){                                                      // a hard gust takes the upper parts on the windward side, a tree now and then
 if(Storm::w.gust<.55f||f.time<gustAt)return;gustAt=f.time+rnd(.35f,1.2f)/Storm::w.gust;UINT pick=0;float n=0;const P mid=f.cam+P{f.dir.x,f.dir.y,0}*22.f;
 around(mid,30,[&](UINT i){auto b=bare.find(i);if(b!=bare.end()&&(b->second.mask|0xff)==ALL)return;const float X=trees[i].x-f.cam.x,Y=trees[i].y-f.cam.y,w=1/(40+X*X+Y*Y)*(models[trees[i].model].kind==2?.15f:1.f);n+=w;if(rnd(0,n)<w)pick=i;});if(n<=0)return;      // near ones first: far ones nobody sees
 const Tree& t=trees[pick];const Model& m=models[t.model];const P w=Storm::w.wind;const float a=atan2f(-w.y,-w.x)-t.yaw+rnd(-.9f,.9f);const int s=int(floorf(a/.7853982f))&7;drop(pick,one(8*int(rnd(m.height>12?1.f:3.f,5.99f))+s),w*.4f,.9f,m.kind==2?3:9,1.9f);
}
static void lands(){                                                     // shallow uneven dimples where the lumps hit: loose snow gives way and closes over them, it throws up no wall
 if(Blow::landed.empty())return;std::unique_lock<std::mutex> l(Snow::guard,std::try_to_lock);if(!l)return;
 for(auto& q:Blow::landed){
  const float r=std::min(.34f,.09f+q.l*.95f),deep=sat(q.l*3.2f+.12f),seed=hash(UINT(int(q.p.x*97)*31+int(q.p.y*89)))*40;const int x0=int(floorf((q.p.x-r)*16)),y0=int(floorf((q.p.y-r)*16)),x1=int(ceilf((q.p.x+r)*16)),y1=int(ceilf((q.p.y+r)*16));
  for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){const float X=x*.0625f-q.p.x,Y=y*.0625f-q.p.y,d=sqrtf(X*X+Y*Y)/(r*(.62f+.76f*Snow::noise(X*7.f/(r*4+.3f)+seed,Y*7.f/(r*4+.3f)-seed)));if(d>=1)continue;Snow::Grain a=Snow::sample(x,y,q.p.z);
   const float in=Snow::smooth(1.15f-d*1.35f),bits=Snow::smooth(Snow::noise(X*19+seed,Y*19)*3.f-1.5f)*sat(4*d*(1-d));a.press=std::max(a.press,.40f*deep*in);a.lift=std::max(a.lift,.012f*bits*deep*(1-a.press));a.time=Snow::laid;Snow::store(x,y,q.p.z,a);}
 }
 Blow::landed.clear();
}
// whole: gta4-rtx makes the cut-out of the twigs ready for ONE draw of the game and forgets it after it. A tree drawn in parts lost it from the second part on: its crown
// stood there as solid plates (Snow1134). Under RTX a shaken tree keeps its snow and stays one draw; the lumps and the powder fall all the same.
static void tick(IDirect3DDevice9* d,bool on,bool whole){
 static float last=0,looked=0;static int seen[24]={},turn=0;static float took=0;
 if(!on||!asked()){if(!bare.empty()){bare.clear();live.clear();memset(want,0,sizeof want);}g_shedOn=false;return;}
 if(!load())return;LARGE_INTEGER t0,t1,hz;QueryPerformanceCounter(&t0);
 if(f.time<last){bare.clear();live.clear();gustAt=0;looked=0;memset(seen,0,sizeof seen);}
 const float dt=std::max(0.f,std::min(1.f,f.time-last));last=f.time;grown+=dt*std::min(2.5f,f.fall*Storm::w.rate);
 if(dt>0){
  for(int j=0;j<n;j++)if(f.list[j].k==28){auto& r=f.list[j];const int id=int(r.last);if(id){bool old=false;for(int s:seen)if(s==id)old=true;if(old)continue;seen[turn++%24]=id;}
   switch(int(r.w)){case 0:body(r.a,r.b);break;case 1:shot(r.a,r.b,r.h);break;case 2:blast(r.a,r.h);break;case 3:car(r.a,r.b,r.h);break;case 4:rotor(r.a);break;}}
  gust();lands();
 }
 if(f.time>=looked){looked=f.time+.25f;live.clear();memset(want,0,sizeof want);
  for(auto i=bare.begin();i!=bare.end();){const Tree& t=trees[i->first];const Model& m=models[t.model];P v=P{t.x,t.y,t.z+m.height*.5f}-f.cam;const float d2=v.dot(v),front=v.dot(f.dir),side=sqrtf(std::max(0.f,d2-front*front));const bool away=d2>40*40||side*.64f-front*.77f>m.height*.6f;      // snow comes back where nobody looks; under one's eyes much later
   for(int k=0;k<N;k++)if((i->second.mask>>k&1)&&grown>i->second.back[k]+(away?0.f:900.f))i->second.mask&=~one(k);
   if(!i->second.mask){i=bare.erase(i);continue;}
   if(d2<160*160){live.push_back({{t.x,t.y,t.z},i->first,i->second.mask});want[(m.pc>>5)&63]|=1u<<(m.pc&31);}++i;}}
 g_shedOn=!live.empty()&&!whole;QueryPerformanceCounter(&t1);QueryPerformanceFrequency(&hz);took=took*.98f+.02f*float(double(t1.QuadPart-t0.QuadPart)*1000/hz.QuadPart);
 if(f.time>=askAt||f.time<askAt-31){askAt=f.time+30;if(events||split)Log("winter trees: %d shaken, %u with bare parts, %u near, %d split draws, %.3f ms, turned wrong by %.2f",events,UINT(bare.size()),UINT(live.size()),split,took,worstTurn);split=0;}
}
// The game's own draw of a shaken tree, part by part.
static bool draw(IDirect3DDevice9* d,INT base,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){
 if(live.empty()||!(want[(pc>>5)&63]>>(pc&31)&1))return false;
 float at[3][4];if(SetVSCF_og){memcpy(at[0],g_vsc[0],16);memcpy(at[2],g_vsc[3],16);}else if(FAILED(d->GetVertexShaderConstantF(0,at[0],1))||FAILED(d->GetVertexShaderConstantF(3,at[2],1)))return false;
 const Live* hit=nullptr;for(auto& l:live){const P v=l.at-P{at[2][0],at[2][1],at[2][2]};if(v.dot(v)<.04f&&models[trees[l.tree].model].pc==pc){hit=&l;break;}}
 if(!hit)return false;const Tree& t=trees[hit->tree];const Model& m=models[t.model];if(m.nv!=nv)return false;
 float turn=atan2f(at[0][1],at[0][0])-t.yaw;turn-=6.2831853f*roundf(turn/6.2831853f);worstTurn=std::max(worstTurn,fabsf(turn));
 hr=D3D_OK;IDirect3DTexture9* dry=nullptr;if(m.tex>=0&&m.tex<32){if(!twigs[m.tex]&&tried[m.tex]!=life){tried[m.tex]=life;char s[24];sprintf_s(s,"shed%d.dds",m.tex);twigs[m.tex]=readDDS(d,s);}dry=twigs[m.tex];}
 auto run=[&](const UINT* part,bool gone){for(int k=0;k<N;){if(bool(hit->mask>>k&1)!=gone||part[k]==part[k+1]){k++;continue;}int e=k;while(e<N&&(bool(hit->mask>>e&1)==gone||part[e]==part[e+1]))e++;
  const HRESULT h=DIP_og(d,D3DPT_TRIANGLELIST,base,mi,nv,si+3*part[k],part[e]-part[k]);if(FAILED(h))hr=h;if(g_smoothOn)SmoothNote(d,base,mi,nv,si+3*part[k],part[e]-part[k],gone?2:1);split++;k=e;}};
 run(m.card,false);run(m.snow,false);
 {UINT from=0,n=0;if(Turn::band(nv,pc,at[0][0],at[0][1],from,n)){const HRESULT h=DIP_og(d,D3DPT_TRIANGLELIST,base,mi,nv,si+3*from,n);if(FAILED(h))hr=h;if(g_smoothOn)SmoothNote(d,base,mi,nv,si+3*from,n,1);split++;}}      // what the wind drove into the bark stays
 if(dry){IDirect3DBaseTexture9* was=nullptr;d->GetTexture(0,&was);d->SetTexture(0,dry);run(m.card,true);d->SetTexture(0,was);if(was)was->Release();}else run(m.card,true);
 return true;
}
}
