// Remix: the same story as Marks.h told with thin things lying on the ice, because the sheet itself is read from files there. White lines 4 mm
// wide for the blades, and behind the machine a skin of fresh, almost mirror-like ice that covers the old lines. Short pieces are made as
// they come and put together to long ones, so that few things have to be placed; the old lines go when the machine has been everywhere.
namespace Trace {
struct Four{P p[4];DWORD c,d;};struct Bit{remixapi_MeshHandle h=nullptr;std::vector<Four> q;};
struct Pile{std::vector<Bit> bit,whole,all;std::vector<Four> now_;size_t small_,join,level2,most;int mat;};      // fresh pieces, joined ones, and those joined once more: a lap of the machine is five things to place, not seventy
static Pile lines={{},{},{},{},256,8,4,3,0},film={{},{},{},{},5,16,8,8,1};static int level_=0;static bool drove=false;static std::vector<std::pair<LONG,remixapi_MeshHandle>> gone;static UINT serial=0;
static remixapi_MaterialHandle stuff(int k){
 static remixapi_MaterialHandle m[2]={};static bool tried[2]={};if(tried[k])return m[k];tried[k]=true;static wchar_t file[2][MAX_PATH*2];
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={.90f,.93f,.96f};op.opacityConstant=1;op.roughnessConstant=k?.018f:.62f;op.alphaTestType=7;op.useDrawCallAlphaState=!k;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x495636524b530080ull+k;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;if(k)mi.albedoTexture=SnowStuff::file(file[0],L"VIWinter\\ice_a.dds");
 if(g_rx->CreateMaterial(&mi,&m[k])!=REMIXAPI_ERROR_CODE_SUCCESS)m[k]=nullptr;return m[k];
}
static remixapi_MeshHandle make(const std::vector<Four>& q,int mat){
 auto mt=stuff(mat);if(!mt||q.empty())return nullptr;std::vector<remixapi_HardcodedVertex> v(q.size()*4);std::vector<UINT> f;f.reserve(q.size()*6);
 for(size_t i=0;i<q.size();i++){for(int k=0;k<4;k++){auto& o=v[i*4+k];memset(&o,0,sizeof o);const P p=q[i].p[k];o.position[0]=p.x+120.8f;o.position[1]=p.y-470.9f;o.position[2]=p.z-Skate::level;o.normal[2]=1;o.texcoord[0]=(p.x+131.62f)/21.64f;o.texcoord[1]=(p.y-459.56f)/22.62f;o.color=k==1||k==2?q[i].d:q[i].c;}const UINT b=UINT(i*4);if(mat==0&&T_cuts>.5f)for(UINT k:{0u,2u,1u,0u,3u,2u})f.push_back(b+k);else for(UINT k:{0u,1u,2u,0u,2u,3u})f.push_back(b+k);}      // Remix sees a decal only from its front: clockwise, looked at from above
 remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=v.data();t.vertices_count=v.size();t.indices_values=f.data();t.indices_count=f.size();t.material=mt;remixapi_MeshInfo m={};m.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;m.hash=0x495636524b600000ull+(++serial);m.surfaces_count=1;m.surfaces_values=&t;remixapi_MeshHandle h=nullptr;if(g_rx->CreateMesh(&m,&h)!=REMIXAPI_ERROR_CODE_SUCCESS)h=nullptr;return h;
}
static void drop(Bit& b){if(b.h)gone.push_back({g_presents,b.h});b=Bit{};}
static void clear(Pile& p){for(auto& b:p.bit)drop(b);for(auto& b:p.whole)drop(b);for(auto& b:p.all)drop(b);p.bit.clear();p.whole.clear();p.all.clear();p.now_.clear();}
static void merge(std::vector<Bit>& from,std::vector<Bit>& to,int mat){Bit w;for(auto& b:from)w.q.insert(w.q.end(),b.q.begin(),b.q.end());w.h=make(w.q,mat);if(!w.h)return;for(auto& b:from)drop(b);from.clear();to.push_back(std::move(w));}
static void grow(Pile& p){
 if(p.now_.size()>=p.small_){Bit b;b.h=make(p.now_,p.mat);b.q.swap(p.now_);p.bit.push_back(std::move(b));}
 else if(p.bit.size()>=p.join)merge(p.bit,p.whole,p.mat);
 else if(p.whole.size()>=p.level2){merge(p.whole,p.all,p.mat);if(p.all.size()>p.most){drop(p.all.front());p.all.erase(p.all.begin());}}
 else if(p.mat&&!drove&&p.now_.empty()){                      // the lap is over: one thing for all of it
  if(!p.bit.empty())merge(p.bit,p.whole,p.mat);else if(!p.whole.empty())merge(p.whole,p.all,p.mat);else if(p.all.size()>1){std::vector<Bit> x;x.swap(p.all);merge(x,p.all,p.mat);if(!x.empty())p.all.swap(x);}}
}
static void place(const Pile& p){for(auto* L:{&p.bit,&p.whole,&p.all})for(auto& b:*L){if(!b.h)continue;
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaBlendEnabled=p.mat==0;bl.alphaTestCompareOp=7;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;bl.textureColorOperation=3;bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=b.h;ob.doubleSided=TRUE;if(p.mat==0&&T_cuts>.5f)ob.categoryFlags=REMIXAPI_INSTANCE_CATEGORY_BIT_DECAL_NO_OFFSET|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP;auto& t=ob.transform.matrix;t[0][0]=t[1][1]=t[2][2]=1;t[0][3]=-120.8f;t[1][3]=470.9f;t[2][3]=Skate::level;g_rx->DrawInstance(&ob);}}
// What a blade cuts (test word cuts, 0 = the old way: a straight strip from step to step, 2 to 15 mm above the ice. That was a dark groove with hard bends
// and chopped ends: the mirror under it showed its unlit side, Snow1620). Now a decal in the ice itself, a smooth curve through the middles between the
// points, that begins and runs out thin; a foot that turns on the spot ends its line. The curve is always one step behind, so its end is known.
struct Cut{int n=0;P from,b,u;float al=0,w=0,had=0;};
static void curve(P a,P c,P e,float w0,float w1,float a0,float a1){
 const P s=(c-a).unit(),t=(e-c).unit();const int n=std::min(4,1+int(acosf(std::max(-1.f,std::min(1.f,s.dot(t))))/.11f));P was=a,wd=P{-s.y,s.x,0};
 auto ink=[](float x){return DWORD(255*std::max(0.f,std::min(1.f,x))+.5f)<<24|0xffffff;};
 for(int i=1;i<=n;i++){const float k=float(i)/n,h=float(i-1)/n;const P p=a*((1-k)*(1-k))+c*(2*k*(1-k))+e*(k*k),q=(s*(1-k)+t*k).unit(),d=P{-q.y,q.x,0};const float x=w0+(w1-w0)*h,y=w0+(w1-w0)*k;
  lines.now_.push_back({{was-wd*x,p-d*y,p+d*y,was+wd*x},ink(a0+(a1-a0)*h),ink(a0+(a1-a0)*k)});was=p;wd=d;}
}
static void end(Cut& c){if(c.n>2){const P e=c.b+c.u*.14f;curve(c.from,(c.from+e)*.5f,e,c.w,c.w*.4f,c.had,0);}c.n=0;}
static void on(Cut& c,P p){
 if(!c.n){c.n=1;c.b=p;return;}const P s=p-c.b;const float l=s.len();if(l<.26f)return;if(l>.9f){end(c);c.n=1;c.b=p;return;}const P t=s*(1/l);
 if(c.n>1&&t.dot(c.u)<.86f){const P b=c.b;end(c);c.n=1;c.b=b;}
 if(c.n==1){c.from=c.b;c.b=p;c.u=t;c.n=2;c.al=.22f+.34f*Party::rnd();c.w=.0014f+.0012f*Party::rnd();c.had=0;return;}
 const P m=(c.b+p)*.5f;const float now_=c.al*(.8f+.4f*Party::rnd());curve(c.from,c.b,m,c.n==2?c.w*.4f:c.w,c.w,c.had,now_);c.had=now_;c.from=m;c.b=p;c.u=t;c.n++;
}
struct Foot{int id=0;P p[2];bool on[2]={};Cut cut[2];};static Foot foot[96];
static void show(){
 for(size_t i=0;i<gone.size();)if(g_presents-gone[i].first>8){g_rx->DestroyMesh(gone[i].second);gone[i]=gone.back();gone.pop_back();}else i++;
 const float z=Skate::level+.0025f+.003f*level_;{static float way=T_cuts;if((way>.5f)!=(T_cuts>.5f))clear(lines);way=T_cuts;}
 for(int i=0;i<96;i++){auto& w=Skate::all[i];Foot& o=foot[i];if(!w.id||w.own>.4f||g_presents-w.walked>2){if(o.id)for(auto& c:o.cut)end(c);o.id=0;continue;}if(o.id!=w.id){if(o.id)for(auto& c:o.cut)end(c);o=Foot{};o.id=w.id;}
  for(int e=0;e<2;e++){const float* m=w.m[Skate::BladeL+e];const P a=Skate::flip(Skate::frames[w.woman].ank,e)+P{0,.03f,-.19f};P p={m[0]*a.x+m[1]*a.y+m[2]*a.z+m[3]+w.at.x,m[4]*a.x+m[5]*a.y+m[6]*a.z+m[7]+w.at.y,m[8]*a.x+m[9]*a.y+m[10]*a.z+m[11]+w.at.z};
   const bool on=p.z-Skate::level<.024f;p.z=z;if(T_cuts>.5f){if(on)Trace::on(o.cut[e],p);else end(o.cut[e]);continue;}if(!on){o.on[e]=false;continue;}if(!o.on[e]){o.on[e]=true;o.p[e]=p;continue;}const P s=p-o.p[e];const float l=s.len();if(l<.22f)continue;
   if(l<.8f){const P t=s*(1/l),n=P{-t.y,t.x,0}*(.0016f+.0012f*Party::rnd());const DWORD al=DWORD(70+110*Party::rnd())<<24|0xffffff;lines.now_.push_back({{o.p[e]-n,p-n,p+n,o.p[e]+n},al,al});}o.p[e]=p;}}
 {static P last={},side={};static bool on=false;const auto& m=Party::machine;const P y={-sinf(m.yaw),cosf(m.yaw),0},x={y.y,-y.x,0};P p=m.at-y*2.5f;p.z=z+.0016f;
  if(Party::live&&m.wet){if(!drove){drove=true;clear(film);}if(!on){on=true;last=p;side=x;}else if((p-last).len()>.10f){film.now_.push_back({{last+side,p+x,p-x,last-side},0xffffffff,0xffffffff});last=p;side=x;}}else on=false;}
 if(drove&&!Party::live){drove=false;clear(lines);level_=level_%4+1;while(!film.now_.empty()&&film.now_.size()<film.small_)film.now_.push_back(film.now_.back());}
 if(!Party::live&&(!film.whole.empty()||!film.all.empty())){clear(film);clear(lines);level_=0;}
 grow(lines);grow(film);place(lines);place(film);
}
}
