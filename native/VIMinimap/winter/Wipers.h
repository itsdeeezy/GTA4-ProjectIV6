// Working windscreen wipers. GTA IV never moves them: arms and blades are welded into the body mesh. While a car wipes, its draws
// go out with those triangles switched off, and the same triangles, bent along the glass by tools/winter/bakeWipers.py, swing on
// their real pivots. A parked or dry car keeps the game's own mesh untouched. The snow on the glass goes exactly where a blade went.
namespace Wipers {
struct Cut{UINT nv,tris,stride,hash;std::vector<unsigned short> off;};
struct Arm{P piv,ax,dir;float sweep,rin,rout;std::vector<short> key;std::vector<signed char> n;std::vector<unsigned short> t;UINT nv;Coat::Car mesh[13];UINT made=0;};
struct Kind{std::vector<Cut> cuts;std::vector<Arm> arms;};
struct State{float t=0,rest=0,swept=0,last=0,script=0;int fight=0;      // strokes still needed against a sheet that came down from the roof
 bool on=false,out=false;UINT seen=0;P at;UINT model=0;};
// Reading a car's index buffer brings it over from the program that draws (RTX Remix, or DXVK with IV6 Render64) and the drawing thread waits until everything before it is worked off: 8 to 15 ms.
// Every car in view was read again every four seconds, because the game may have put another model into the same buffer. Whoever writes into a buffer locks it, and GameBuffers.h sees
// every lock: a buffer that was read is now read again after it was written, and once a minute. Without those hooks, or with the tune word reread=1, every four seconds as before.
namespace Unwritten{static std::atomic<void*> seen[96];static std::atomic<bool> written[96];static thread_local int reading=-1;static int reads=0;
 static void lock(void* b,DWORD f){if(f&D3DLOCK_READONLY){if(reading>=0){written[reading]=false;seen[reading]=b;}return;}for(int i=0;i<96;i++)if(seen[i].load(std::memory_order_relaxed)==b)written[i]=true;}
 static bool still(int i,DWORD age){return seen[i]&&T_reread<.5f?!written[i]&&age<60000+DWORD(i)*97:age<4000;}
}
struct Swap{UINT model=0,tris=0;IDirect3DIndexBuffer9 *from=nullptr,*to=nullptr;bool ours=false;DWORD when=0,used=0;const Cut* cut=nullptr;};static DWORD ended=0;
static std::unordered_map<UINT,Kind> kinds;static std::unordered_map<int,State> states;static unsigned char known[65536];
static Swap swaps[96];static UINT turnTo=0;static bool tried=false,rxWas=false;static int moving=0,cutDraws=0;
static float field(const void* kind,P q,float swept);
static void load(){
 if(tried)return;tried=true;Coat::bladeField=field;FILE* fp=open("wipers.bin");if(!fp)return;UINT h[2]={};bool ok=fread(h,4,2,fp)==2&&h[0]==0x31575649&&h[1]<1024;
 for(UINT i=0;ok&&i<h[1];i++){
  struct{UINT id;unsigned char arms,cuts;unsigned short z;} c;ok=fread(&c,8,1,fp)==1&&c.arms<4&&c.cuts<16;if(!ok)break;Kind k;
  for(int j=0;ok&&j<c.cuts;j++){unsigned short a[2],b[2];UINT q[2];Cut u;ok=fread(a,2,2,fp)==2&&fread(q,4,2,fp)==2&&fread(b,2,2,fp)==2&&b[0]&&b[0]<=a[1];if(!ok)break;
   u.nv=a[0];u.tris=a[1];u.stride=q[0];u.hash=q[1];u.off.resize(b[0]+(b[0]&1));ok=fread(u.off.data(),2,u.off.size(),fp)==u.off.size();u.off.resize(b[0]);for(auto t:u.off)ok&=t<u.tris;
   known[u.nv]=1;g_kindNv[u.nv&65535]|=4;k.cuts.push_back(std::move(u));}
  for(int j=0;ok&&j<c.arms;j++){Arm a;float f[10];unsigned short m[2];ok=fread(f,4,10,fp)==10&&fread(m,2,2,fp)==2&&m[0]&&m[0]<4000&&m[1]<8000;if(!ok)break;
   a.piv={f[0],f[1],f[2]};a.ax={f[3],f[4],f[5]};a.sweep=f[6];a.rin=f[7];a.rout=f[8];P d={cosf(f[9]),sinf(f[9]),0};d.z=-(d.x*a.ax.x+d.y*a.ax.y)/std::max(.05f,a.ax.z);a.dir=d.unit();
   a.nv=m[0];a.key.resize(13*4*m[0]);a.n.resize(4*m[0]);a.t.resize(3*m[1]+((3*m[1])&1));
   ok=fread(a.key.data(),2,a.key.size(),fp)==a.key.size()&&fread(a.n.data(),1,a.n.size(),fp)==a.n.size()&&fread(a.t.data(),2,a.t.size(),fp)==a.t.size();a.t.resize(3*m[1]);for(auto t:a.t)ok&=t<m[0];
   k.arms.push_back(std::move(a));}
  if(ok&&c.id!=0x72435a19)kinds[c.id]=std::move(k);          // not the garbage truck: its arms came out as two upright sticks, its own ones stay
 }
 fclose(fp);if(!ok){kinds.clear();memset(known,0,sizeof known);}Log("wipers: %u cars, ready %d",UINT(kinds.size()),ok);
}
static P spin(P v,P ax,float a){float c=cosf(a),s=sinf(a);return v*c+ax.cross(v)*s+ax*(ax.dot(v)*(1-c));}
static void make(IDirect3DDevice9* d,Arm& a,int k,bool rx){      // the shape for one step of the sweep, when it is first needed
 a.made|=1u<<k;
 {
  Coat::verts.clear();Coat::faces.clear();const float turn=a.sweep*k/12;
  for(UINT i=0;i<a.nv;i++){const short* q=&a.key[4*(k*a.nv+i)];const signed char* n=&a.n[4*i];const bool rubber=(unsigned char)n[3]>200;Coat::Out o;o.p={q[0]*.00025f,q[1]*.00025f,q[2]*.00025f};
   o.n=spin(P{n[0]/127.f,n[1]/127.f,n[2]/127.f},a.ax,turn).unit();o.c=rubber?col(.030f,.030f,.032f):col(.060f,.062f,.066f);o.u=o.p.x;o.v=o.p.y;Coat::verts.push_back(o);}
  for(auto t:a.t)Coat::faces.push_back(t);
  Coat::drop(a.mesh[k]);Coat::upload(d,a.mesh[k],rx);
 }
}
// 0 at rest .. 1 at the end of the sweep; arms slow down at both ends.
static float place(float t){return .5f-.5f*cosf(t*6.2831853f);}
// Against a sheet of snow the first stroke only opens a slot along the bottom, the second lifts it half way, the third throws it off.
static float reach(const State& s){return s.fight>2?.24f:s.fight>1?.62f:1.f;}
// Before the glass is rebuilt: how far the blades have cleaned it. want = the script says these wipers run, wipe = its own fill state.
static Kind* step(int id,UINT model,P o,bool want,float wipe,float& swept){
 if(!tried)load();auto it=kinds.find(model);if(it==kinds.end())return nullptr;
 State& s=states[id];const bool fresh=!s.model||s.model!=model||f.time<s.last||f.time-s.last>1.5f;const float dt=fresh?0:std::min(.1f,f.time-s.last);s.last=f.time;s.seen=Coat::tick;s.at=o;s.model=model;
 if(fresh){s.t=want?hash(id*7+3):0;s.swept=want?1.f:wipe;s.out=want;s.script=wipe;s.rest=0;}
 if(s.script-wipe>.5f&&!fresh)s.fight=3;
 if(wipe<s.script-.0005f)s.swept=std::max(0.f,std::min(s.swept,s.swept-(s.script-wipe)));s.script=wipe;      // snow slid or fell onto the glass
 if(s.rest>0)s.rest-=dt;
 else if(want||s.t>0){const float was=s.t;s.t+=dt/1.28f;if(s.t>=1){s.t=want?s.t-1:0;if(want&&f.fall<.35f){s.t=0;s.rest=2.4f;}}
  if(was<.5f||s.t<was)s.swept=std::max(s.swept,place(std::min(.5f,s.t))*reach(s));if(s.t<was&&s.fight>0)s.fight--;}
 s.on=want||s.t>0;swept=s.swept;return s.on||swept>.01f?&it->second:nullptr;
}
// Distance (metres) from a point of the glass to the swept field, negative inside.
static float blend(float a,float b,float k){const float h=sat(.5f+.5f*(b-a)/k);return b+(a-b)*h-k*h*(1-h);}      // smooth minimum
static float field(const void* kind,P q,float swept){const Kind& k=*(const Kind*)kind;
 float best=9;Coat::strokeEnd=0;for(auto& a:k.arms){P d=q-a.piv;const float r=d.len();P side=a.ax.cross(a.dir);const float sg=a.sweep<0?-1.f:1.f;float ang=atan2f(d.dot(side)*sg,d.dot(a.dir));
  // Rubber never leaves a sharp corner in snow: ends and overlaps of the two arcs are rounded, thin wedges between them go with the blade.
  const float sides=-blend(-(ang-fabsf(a.sweep)*swept)*r,(ang+.05f)*r,.08f),ends=-blend(r-a.rin,a.rout-r,.08f);
  const float one=-blend(-sides,-ends,.09f);if(one<best&&swept>.05f)Coat::strokeEnd=sat(.5f+(sides-ends)/.10f)*sat(ang*2);best=blend(best,one,.16f);}
 return best;
}
static void draw(IDirect3DDevice9* d,int id,UINT model,P o,P a,P b,P z,bool rx){
 if(rx!=rxWas){for(auto& k:kinds)for(auto& w:k.second.arms)w.made=0;rxWas=rx;}
 auto it=states.find(id);if(it==states.end()||!it->second.on)return;auto k=kinds.find(model);if(k==kinds.end())return;moving++;
 const float at=place(it->second.t)*reach(it->second);
 for(auto& w:k->second.arms){
  const int key=std::max(0,std::min(12,int(at*12+.5f)));if(!(w.made>>key&1))make(d,w,key,rx);const float rest=w.sweep*(at-key/12.f);
  // The nearest bent shape, turned by what is left: never more than four degrees.
  P ex=spin({1,0,0},w.ax,rest),ey=spin({0,1,0},w.ax,rest),ez=spin({0,0,1},w.ax,rest),off=w.piv-(ex*w.piv.x+ey*w.piv.y+ez*w.piv.z)+w.ax*.004f;
  auto world=[&](P v){return a*v.x+b*v.y+z*v.z;};if(!w.mesh[key].ni)continue;
  // The near glass does not write Z. Draw the opaque moving arms before
  // frost, so a rear view sees them through the ice. Front arms still win Z.
  (!rx&&T_bladefirst>.5f?Coat::bladesBehind:Coat::queue).push_back({&w.mesh[key],o+world(off),world(ex),world(ey),world(ez)});
 }
}
static void endFrame(){ended=GetTickCount();
 // a copy goes when its buffer got another model, or when no car has used it for a minute
 if((Coat::tick&127)==0)for(auto& s:swaps)if(s.from&&(Unwritten::written[&s-swaps]||ended-s.used>60000)){if(s.to)Coat::bin.push_back({Coat::tick,s.to});Unwritten::seen[&s-swaps]=nullptr;s=Swap{};}
 if((Coat::tick&127)==0)for(auto i=states.begin();i!=states.end();)if(Coat::tick-i->second.seen>300)i=states.erase(i);else ++i;
 bool any=false;for(auto& s:states){if(s.second.seen!=Coat::tick)s.second.on=false;any|=s.second.on;}g_wipersOn=any;}
static void lose(){for(auto& s:swaps){if(s.to)s.to->Release();s=Swap{};}for(auto& k:kinds)for(auto& w:k.second.arms){for(auto& m:w.mesh)Coat::lose(m);w.made=0;}}
// The game's own draw of a wiping car, without the welded blades.
static bool swapped(IDirect3DDevice9* d,INT base,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){
 if(states.empty()||base||mi||si||nv>65535||pc>65535||!known[nv])return false;
 if(!g_wipersOn||T_off>.5f||GetTickCount()-ended>450)return false;float at[4];      // winter off: the game's own blades
 if(SetVSCF_og)memcpy(at,g_vsc[3],16);else if(FAILED(d->GetVertexShaderConstantF(3,at,1)))return false;UINT model=0;for(auto& s:states)if(s.second.on){P v=s.second.at-P{at[0],at[1],at[2]};if(v.dot(v)<1.7f){model=s.second.model;break;}}
 if(!model)return false;
 IDirect3DIndexBuffer9* ib=nullptr;if(FAILED(d->GetIndices(&ib))||!ib)return false;
 const DWORD now=GetTickCount();Swap* hit=nullptr;for(auto& s:swaps)if(s.from==ib&&s.tris==pc&&s.model==model&&Unwritten::still(int(&s-swaps),now-s.when)){hit=&s;break;}
 if(!hit){
  hit=nullptr;for(auto& s:swaps)if(s.from==ib&&s.tris==pc&&s.model==model)hit=&s;if(!hit)hit=&swaps[turnTo++%96];
  D3DINDEXBUFFER_DESC desc={};void* p=nullptr;const Kind& k=kinds[model];const Cut* cut=nullptr;static std::vector<WORD> copy;Unwritten::seen[hit-swaps]=nullptr;Unwritten::reading=int(hit-swaps);Unwritten::reads++;
  if(SUCCEEDED(ib->GetDesc(&desc))&&desc.Format==D3DFMT_INDEX16&&desc.Size>=pc*6&&SUCCEEDED(ib->Lock(0,pc*6,&p,D3DLOCK_READONLY))){
   copy.assign((WORD*)p,(WORD*)p+pc*3);ib->Unlock();const DWORD h=WheelHash(copy.data(),pc*6);for(auto& c:k.cuts)if(c.nv==nv&&c.tris==pc&&c.hash==h)cut=&c;}
  Unwritten::reading=-1;
  if(!(hit->from==ib&&hit->to&&hit->cut==cut&&cut)){
   if(hit->to)Coat::bin.push_back({Coat::tick,hit->to});*hit=Swap{};
   if(cut&&SUCCEEDED(Raw::of(d)->CreateIndexBuffer(pc*6,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&hit->to,nullptr))){
    for(auto t:cut->off)copy[3*t+1]=copy[3*t+2]=copy[3*t];
    if(SUCCEEDED(hit->to->Lock(0,0,&p,0))){memcpy(p,copy.data(),pc*6);hit->to->Unlock();}else{hit->to->Release();hit->to=nullptr;}}
  }
  hit->from=ib;hit->tris=pc;hit->model=model;hit->cut=cut;hit->when=now;
 }
 hit->used=now;bool did=false;if(hit->to&&SUCCEEDED(d->SetIndices(hit->to))){hr=DIP_og(d,D3DPT_TRIANGLELIST,0,0,nv,0,pc);did=true;cutDraws++;d->SetIndices(ib);}
 ib->Release();return did;
}
static void report(){if(moving||cutDraws||Unwritten::reads)Log("wipers: %d cars swinging, %d body draws without their welded blades, %d index buffers read",moving,cutDraws,Unwritten::reads);moving=cutDraws=Unwritten::reads=0;}
}
static bool WiperHere(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& hr){return Wipers::swapped(d,b,mi,nv,si,pc,hr);}
