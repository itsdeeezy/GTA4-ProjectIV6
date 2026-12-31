// Hair under Remix: over the game's own head and hair piece go some thousands of real, closed, tapering hairs, one mesh per person that hangs on the person's bones.
// The hairs are the ones NpcStrands.h combs for FusionFix, taken as geometry instead of paint: light, shadow and shine between them are Remix's own. The game's draw stays as it is.
// RxFolk.h calls over() behind the game's draw of a skinned piece. VIWinter.ini BetterHair = 0: nothing is made, nothing is sent.
namespace NpcRx {
namespace RxFolk=People::RxFolk;
struct Rx{int state=0,seen=0;UINT bones=0,tris=0;remixapi_MeshHandle mesh=nullptr;remixapi_MaterialHandle mat=nullptr,dull=nullptr;IDirect3DTexture9* pic=nullptr;LONG used=0,since=0;};      // state 0 not asked, 1 asked, 2 sent, -1 no hair
static std::map<uint64_t,Rx> all;struct Piece{uint64_t shape=0;const WORD* ids=nullptr;WORD nv=0;bool bad=false;};static std::map<const void*,Piece> pieces;static float reach=6.5f;static int shown=0,now=0;static double ms=0;static long long tris=0;
static bool wants(const void*){if(!NpcLive::hair()||!g_rx||!RxFolk::world||dead||T_off>.5f)return false;const float* w=RxFolk::world;const float x=w[12]-f.cam.x,y=w[13]-f.cam.y,z=w[14]-f.cam.z;return x*x+y*y+z*z<reach*reach;}
static bool corners(const RxFolk::Gm& g,std::vector<BYTE>& v,std::vector<WORD>& ix){
 if(g.type!=3||!g.vb[0]||!g.ib[0]||g.vb[0]->stride!=60||g.nv<8||g.nv>20000||g.ni<12||g.ni>90000||!g.ids||!g.bones||g.bones>85)return false;const BYTE* a=g.vb[0]->cpu;const WORD* t=g.ib[0]->cpu;void *lv=nullptr,*lt=nullptr;if(!a&&g.vb[0]->d3d&&SUCCEEDED(g.vb[0]->d3d->Lock(0,0,&lv,D3DLOCK_READONLY)))a=(const BYTE*)lv;if(!t&&g.ib[0]->d3d&&SUCCEEDED(g.ib[0]->d3d->Lock(0,0,&lt,D3DLOCK_READONLY)))t=(const WORD*)lt;
 bool ok=a&&t;if(ok){v.assign(a,a+size_t(g.nv)*60);ix.assign(t,t+g.ni/3*3);for(WORD i:ix)if(i>=g.nv){ok=false;break;}}if(lv)g.vb[0]->d3d->Unlock();if(lt)g.ib[0]->d3d->Unlock();return ok;
}
// the game's own piece is not drawn when ours takes its place with everything (shell and hairs)
static bool instead(const void* shader,const RxFolk::Gm& g){
 if(now>=10)return false;const float* w=RxFolk::world;IDirect3DBaseTexture9* t=RxFolk::picture(shader);if(!t||t->GetType()!=D3DRTYPE_TEXTURE)return false;auto s=NpcLive::seen.find(t);if(s==NpcLive::seen.end()||s->second.bad||!s->second.known||s->second.d.head||s->second.d.a!=NpcPic::Hair)return false;auto p=pieces.find(&g);if(p==pieces.end()||p->second.bad||p->second.ids!=g.ids||p->second.nv!=g.nv)return false;
 (void)w;auto r=all.find(s->second.key^p->second.shape*0x9E3779B97F4A7C15ull^(0*0xC2B2AE3D27D4EB4Full^0x5269627300000002ull));return r!=all.end()&&r->second.state==2&&g_presents-r->second.since>=20&&r->second.bones<=g.bones;
}
static void over(const void* shader,const RxFolk::Gm& g,const BYTE* m){
 const double t0=nowMs();struct Clock{double t;~Clock(){ms+=nowMs()-t;}}clock{t0};const float* w=RxFolk::world;IDirect3DBaseTexture9* t=RxFolk::picture(shader);if(!t||t->GetType()!=D3DRTYPE_TEXTURE)return;NpcLive::list();if(NpcLive::dress.empty())return;
 NpcLive::Seen& c=NpcLive::look((IDirect3DTexture9*)t);if(c.bad||!c.known)return;const bool head=c.d.head!=0,piece=!head&&c.d.a==NpcPic::Hair;if(!head&&!piece)return;
 Piece& p=pieces[&g];if(p.ids!=g.ids||p.nv!=g.nv)p=Piece{};if(p.bad)return;std::vector<BYTE> v;std::vector<WORD> ix;if(!p.ids){p.ids=g.ids;p.nv=g.nv;if(!corners(g,v,ix)){p.bad=true;static int said=0;if(said++<8)Log("better hair for Remix: a piece with %u corners of %u bytes cannot be read",g.nv,g.vb[0]?g.vb[0]->stride:0);return;}p.shape=NpcShape::key(v.data(),v.size(),ix.data(),ix.size()*2);}
 const uint64_t me=c.key^p.shape;uint64_t salt=0;if(piece){NpcLive::wears(me,w+12);if(!NpcLive::wigs.count(me)){auto q=std::make_shared<NpcLive::Wig>();if((!v.empty()||corners(g,v,ix))&&NpcLive::lockTop((IDirect3DTexture9*)t,q->c,~0u)){q->v=v;q->ix=ix;q->nv=g.nv;}else q.reset();NpcLive::wigs[me]=q;}}else salt=NpcLive::wigOf(w+12);
 const uint64_t lk=c.key^p.shape*0x9E3779B97F4A7C15ull^(salt*0xC2B2AE3D27D4EB4Full^0x5269627300000002ull);Rx& r=all[lk];r.used=g_presents;if(r.state==0){if(r.seen++<6)return;NpcLive::Job j;if((v.empty()&&!corners(g,v,ix))||!NpcLive::lockTop((IDirect3DTexture9*)t,j.c,~0u)){r.state=-1;return;}
  j.hair=j.ribs=true;j.key=lk;j.v.swap(v);j.ix.swap(ix);j.nv=g.nv;j.d=c.d;if(head&&salt){auto i=NpcLive::wigs.find(salt);if(i!=NpcLive::wigs.end())j.wig=i->second;}r.state=1;NpcLive::ask(std::move(j));return;}
 if(r.state!=2||g_presents-r.since<20||now>=10)return;      // the mesh has had time to arrive
 static remixapi_Transform bone[85];const UINT n=std::min<UINT>(r.bones,g.bones);for(UINT i=0;i<n;i++)memcpy(&bone[i],m+48*g.ids[i],48);if(n<r.bones)return;
 remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestCompareOp=7;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 remixapi_InstanceInfoBoneTransformsEXT bt={};bt.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BONE_TRANSFORMS_EXT;bt.boneTransforms_values=bone;bt.boneTransforms_count=n;bl.pNext=&bt;
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=r.mesh;ob.doubleSided=TRUE;ob.categoryFlags=T_hairbit>.5f?REMIXAPI_INSTANCE_CATEGORY_BIT_HAIR_CARDS:0;auto& o=ob.transform.matrix;for(int k=0;k<3;k++){o[k][k]=1;o[k][3]=w[12+k];}
 if(g_rx->DrawInstance(&ob)==REMIXAPI_ERROR_CODE_SUCCESS){now++;shown++;tris+=r.tris;}
}
// the colours of one head of hair: across from a dark to a light hair, down from the root to the tip
static IDirect3DTexture9* palette(IDirect3DDevice9* d,const float* mean){
 IDirect3DTexture9* t=nullptr;if(FAILED(d->CreateTexture(64,16,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,nullptr)))return nullptr;D3DLOCKED_RECT q;if(FAILED(t->LockRect(0,&q,nullptr,0))){t->Release();return nullptr;}
 for(int y=0;y<16;y++)for(int x=0;x<64;x++){const float k=(.55f+.9f*(x+.5f)/64)*(.80f+.20f*NpcHair::ease(0,.4f,y/13.f));BYTE* z=(BYTE*)q.pBits+y*q.Pitch+x*4;for(int e=0;e<3;e++)z[2-e]=y==15?BYTE(78-5*e):NpcHair::by(mean[e]*NpcHair::shaded(k,e,NpcHair::warm(mean))*255);z[3]=255;}      // last row: a band in the hair
 t->UnlockRect(0);return t;
}
static void drop(Rx& r){if(r.mesh)g_rx->DestroyMesh(r.mesh);if(r.mat)g_rx->DestroyMaterial(r.mat);if(r.dull)g_rx->DestroyMaterial(r.dull);if(r.pic)r.pic->Release();r=Rx{};}
static bool sendMesh(IDirect3DDevice9* d,Rx& r,const NpcLive::Done& o){
 const size_t nv=o.hv.size()/60,ni=o.hl.empty()?o.hi.size():o.hl.size();if(!o.ok||nv<100||!ni)return false;r.pic=palette(d,&o.m[0][0]);if(!r.pic)return false;r.mat=RxFolk::cloth(r.pic,.74f);if(!r.mat)return false;const size_t in=o.shell<ni?o.shell:0;if(in){r.dull=RxFolk::cloth(r.pic,1.f);if(!r.dull)return false;}      // what lies below the hairs has no shine of its own
 std::vector<remixapi_HardcodedVertex> v(nv);std::vector<float> w(nv*4);std::vector<uint32_t> b(nv*4),f;if(o.hl.empty())f.assign(o.hi.begin(),o.hi.end());else f.assign(o.hl.begin(),o.hl.end());UINT most=0;for(size_t i=0;i<nv;i++){const BYTE* q=&o.hv[i*60];auto& z=v[i];z={};memcpy(z.position,q,12);memcpy(z.normal,q+20,12);memcpy(z.texcoord,q+36,8);z.color=0xffffffff;int sum=0;for(int k=0;k<4;k++)sum+=q[12+k];for(int k=0;k<4;k++){w[i*4+k]=sum?q[12+k]/float(sum):k==0;b[i*4+k]=q[12+k]?q[16+k]:0;most=std::max<UINT>(most,b[i*4+k]);}}if(most>=85)return false;
 remixapi_MeshInfoSurfaceTriangles t={};t.vertices_values=v.data();t.vertices_count=nv;t.indices_values=f.data();t.indices_count=f.size()-in;t.material=r.mat;t.skinning_hasvalue=TRUE;t.skinning_value.bonesPerVertex=4;t.skinning_value.blendWeights_values=w.data();t.skinning_value.blendWeights_count=UINT(w.size());t.skinning_value.blendIndices_values=b.data();t.skinning_value.blendIndices_count=UINT(b.size());
 remixapi_MeshInfoSurfaceTriangles two[2]={t,t};std::vector<remixapi_HardcodedVertex> v2;std::vector<float> w2;std::vector<uint32_t> b2,f2;      // every surface sends its whole list of corners: each gets only its own
 if(in){uint32_t lo=~0u;for(size_t i=f.size()-in;i<f.size();i++)lo=std::min(lo,f[i]);for(size_t i=0;i<f.size()-in;i++)if(f[i]>=lo){lo=0;break;}f2.assign(f.end()-in,f.end());if(lo){for(auto& i:f2)i-=lo;v2.assign(v.begin()+lo,v.end());w2.assign(w.begin()+lo*4,w.end());b2.assign(b.begin()+lo*4,b.end());two[0].vertices_count=lo;two[0].skinning_value.blendWeights_count=two[0].skinning_value.blendIndices_count=lo*4;auto& q=two[1];q.vertices_values=v2.data();q.vertices_count=v2.size();q.skinning_value.blendWeights_values=w2.data();q.skinning_value.blendWeights_count=UINT(w2.size());q.skinning_value.blendIndices_values=b2.data();q.skinning_value.blendIndices_count=UINT(b2.size());}two[1].indices_values=f2.data();two[1].indices_count=f2.size();two[1].material=r.dull;}
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;static UINT serial=0;me.hash=0x4956364852000000ull+(++serial);me.surfaces_count=in?2:1;me.surfaces_values=two;Pieces::took(UINT(nv)*Pieces::corner);if(g_rx->CreateMesh(&me,&r.mesh)!=REMIXAPI_ERROR_CODE_SUCCESS)return false;r.bones=most+1;r.tris=UINT(f.size()/3);return true;
}
static void tick(IDirect3DDevice9* d){      // once a frame, render thread
 now=0;if(!RxFolk::npcOver){RxFolk::npcOver=over;RxFolk::npcInstead=instead;RxFolk::npcWants=wants;}
 if(Pieces::room()){std::shared_ptr<NpcLive::Done> o;{std::lock_guard<std::mutex> l(NpcLive::gate);if(!NpcLive::done.empty()){o=NpcLive::done.front();NpcLive::done.pop_front();}}if(o){Rx& r=all[o->key];if(sendMesh(d,r,*o)){r.state=2;r.since=g_presents;Log("better hair for Remix: %016llx %zu corners, %u triangles, %u bones",(unsigned long long)o->key,o->hv.size()/60,r.tris,r.bones);}else{drop(r);r.state=-1;}}}
 static LONG turn=0;if(++turn%120==0)for(auto i=all.begin();i!=all.end();){if(i->second.state!=1&&g_presents-i->second.used>2400){drop(i->second);i=all.erase(i);}else ++i;}
 if(turn%1200==0&&shown){Log("better hair for Remix: a frame %.1f pieces, %.0f triangles, %.3f ms",shown/1200.,tris/1200.,ms/1200);shown=0;tris=0;ms=0;}
}
static void safe(IDirect3DDevice9* d){__try{if(NpcLive::hair())tick(d);}__except(EXCEPTION_EXECUTE_HANDLER){T_hair=0;Log("better hair for Remix: fault, off");}}
}
