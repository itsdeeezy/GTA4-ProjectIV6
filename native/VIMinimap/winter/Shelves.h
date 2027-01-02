// The snow bed's vertex format and material on static building geometry.
// Included by Exterior.h. A resident owns immutable buffers until eviction.
// The one unfinished pair has never been drawn. Slice large copies and wait
// four frames between locks on the same buffer, as for the ground parcels.
using Slim=Chunks::Slim;
struct Board {
 IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;
 UINT nv=0,ni=0;
 UINT bytes()const{return nv*sizeof(Slim)+ni*2;}
 void drop(){if(vb)vb->Release();if(ib)ib->Release();*this=Board{};}
};
struct DeckAt{int tile;float z;};      // a deck's tile of the ground survey, and the height at which it changes sides
struct Resident {std::vector<DeckAt> decks;
 std::vector<Brink> brinks;
 std::vector<unsigned short> models;
 UINT tris=0,things=0;float deep=1;UINT gen=0;int id=-1;UINT used=0;
 Mesh mesh;remixapi_MeshHandle h=nullptr;bool fine=false;BYTE stitchMode=0; // Open edges only. 0 absent, 1 legacy, 2 stitched
 UINT eaves=0;
 Board board;UINT state=0;
};
static Resident pool[192];
static std::vector<Resident*> visible;
static UINT tick=0,video=0,copies=0;static double high=0,total=0;
// Live props can turn or move. Rotate their cached local normals alongside
// the positions. Five independent pages, no relock of the previous draw.
static constexpr UINT liveVerts=3600,liveIndices=13500;
static Board pages[5];static Board* currentPage=nullptr;
static std::vector<Slim> live;static std::vector<unsigned short> order;
static IDirect3DPixelShader9* coverage=nullptr;
// Keep the unused lane flag below the road shader's 0.0167 roll threshold
// even if CreatePixelShader fails and the bed program is used directly.
static const unsigned short inside=Chunks::half(.01f);
static void addProp(const Item& a,const Mesh& b,const std::vector<unsigned short>& ix){
 if(live.size()+b.size()>liveVerts||order.size()+ix.size()>liveIndices)return;
 const unsigned short base=(unsigned short)live.size();
 const float wet=Snow::wetness()*.06f;
 for(const auto& v:b){
  const P p=a.at+P{a.cs*v.p.x-a.sn*v.p.y,a.sn*v.p.x+a.cs*v.p.y,v.p.z};
  const float x=a.cs*v.u-a.sn*v.v,y=a.sn*v.u+a.cs*v.v;
  const float shade=T_ground*(v.c&255)/255.f;
  live.push_back({p,{short(x*32767),short(y*32767)},col(shade,0,0,(v.c>>24)/255.f),col(0,wet,0,1),
                  0,inside,0,0,v.p.x*.5f,(v.p.y+.5f*v.p.z)*.5f});
 }
 for(auto i:ix)order.push_back(base+i);
}
static void release(Resident& r){
 if(r.board.vb||r.board.ib){video-=r.board.bytes();r.board.drop();}
 if(r.h){Coat::grave.push_back({Coat::tick,r.h});r.h=nullptr;}
}
// The new buffers belong to the job until they are full. The cell keeps drawing
// its old snow so long: freeing it first made whole cells blink at the 27 m border.
struct Pending {
 std::vector<Slim> v;std::vector<unsigned short> i;
 Resident* dst=nullptr;UINT done=0,last=0;Board board;
 void clear(){if(board.vb||board.ib){video-=board.bytes();board.drop();}dst=nullptr;done=0;if(v.capacity()>8192){std::vector<Slim>().swap(v);std::vector<unsigned short>().swap(i);}else{v.clear();i.clear();}}
} static pending;
// FusionFix, fast 64: a helper reads the cell and lays its snow; two cells took the picture 2.2 ms and more. The drawing thread only hands it a cell and takes over what is finished. While it works
// (state 1) nothing it reads is changed: the shapes that came from the disk, the depth of the snow and the workbench of the loose things wait for the next picture.
struct Job{std::atomic<int> state{0};int id=-1,slot=-1;UINT base=1;bool fine=false,ok=false,mesh=false;Resident r;};static Job job;static std::atomic<bool> noHelper{false};
static bool laying(){return job.state.load(std::memory_order_acquire)==1;}
static void untilLaid(){while(laying()&&!noHelper)Sleep(0);}
static void drawShelves(IDirect3DDevice9* d){
 if(!currentPage&&visible.empty())return;
 static int tried=-1;
 if(!coverage&&Brew::shelfCode&&tried!=life){
  tried=life;
  HRESULT hr=Brew::snow(d,Brew::shelfCode->GetBufferPointer(),Brew::shelfCode->GetBufferSize(),&coverage);
  Log("shelf coverage shader ready %d",SUCCEEDED(hr));
 }
 if(coverage)d->SetPixelShader(coverage);
 // Street joints and blood stains sit on the road surface alone. The
 // projected image of a dark railing should never punch holes in a cap.
 const float air[4]={Chunks::horizon,Chunks::reachOut,0,fmodf(f.time,2000.f)},empty[4]={};
 d->SetPixelShaderConstantF(2,air,1);d->SetPixelShaderConstantF(20,empty,1);
 d->SetRenderState(D3DRS_ALPHAREF,0);
 // Trilinear filtering at 1.5x the texture footprint on grazing steel.
 const float bias=.5849625f;DWORD bits;memcpy(&bits,&bias,4);
 d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,bits);
 // World right cross screen up points at the eye. Front faces are CCW.
 d->SetRenderState(D3DRS_CULLMODE,D3DCULL_CW);
{const float eye[4]={f.cam.x,f.cam.y,f.cam.z,0};d->SetVertexShaderConstantF(8,eye,1);}
 if(currentPage){
  auto& t=*currentPage;float at[4]={0,0,0,T_steady>1.5f?-2.f:0.f},cell[4]={0,0,0,1000};
  d->SetVertexShaderConstantF(9,at,1);d->SetVertexShaderConstantF(7,cell,1);
  d->SetStreamSource(0,t.vb,0,sizeof(Slim));d->SetIndices(t.ib);
  d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,t.nv,0,t.ni/3);
 }
 for(auto r:visible){
  const auto& t=r->board;const auto o=chunks[r->id].o;
  float at[4]={Chunks::place(o.x),Chunks::place(o.y),0,T_steady>1.5f?-2.f:0.f},cell[4]={o.x,o.y,o.z,1000};
  d->SetVertexShaderConstantF(9,at,1);d->SetVertexShaderConstantF(7,cell,1);
  d->SetStreamSource(0,t.vb,0,sizeof(Slim));d->SetIndices(t.ib);
  d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,t.nv,0,t.ni/3);
 }
 d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
 d->SetSamplerState(0,D3DSAMP_MIPMAPLODBIAS,0);
 if(coverage)d->SetPixelShader(GroundShade::psh);
}
static void noteTime(double start){
 double dt=Chunks::nowMs()-start;total+=dt;high=std::max(high,dt);++copies;
}
static void uploadProps(IDirect3DDevice9* d){
 if(order.empty())return;
 const double start=Chunks::nowMs();auto& b=pages[tick%5];
 if(!b.vb){
  if(FAILED(Raw::of(d)->CreateVertexBuffer(liveVerts*sizeof(Slim),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&b.vb,nullptr))||
     FAILED(Raw::of(d)->CreateIndexBuffer(liveIndices*2,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&b.ib,nullptr))){b.drop();return;}
 }
 auto write=[](auto* buf,const void* src,UINT bytes){
  void* p=nullptr;if(FAILED(buf->Lock(0,bytes,&p,anew())))return false;
  memcpy(p,src,bytes);return SUCCEEDED(buf->Unlock());
 };
 b.nv=UINT(live.size());b.ni=UINT(order.size());
 if(write(b.vb,live.data(),b.nv*sizeof(Slim))&&write(b.ib,order.data(),b.ni*2))currentPage=&b;
 noteTime(start);
}
static void transfer(IDirect3DDevice9* d){
 auto& p=pending;if(!p.dst||tick-p.last<4)return;
 auto& r=*p.dst;auto& b=p.board;const auto start=Chunks::nowMs();
 // No vertex data lives in the 32-bit managed pool.
 if(!b.vb){
  const UINT nv=UINT(p.v.size()),ni=UINT(p.i.size()),size=nv*sizeof(Slim)+ni*2;
  if(video+size>7u<<20){
   for(auto& other:pool)if(&other!=&r&&other.board.vb&&tick-other.used>6){
    release(other);chunks[other.id].slot=-1;other.id=-1;if(video+size<=7u<<20)break;
   }
  }
  if(video+size>7u<<20||FAILED(Raw::of(d)->CreateVertexBuffer(nv*sizeof(Slim),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&b.vb,nullptr))||
     FAILED(Raw::of(d)->CreateIndexBuffer(ni*2,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&b.ib,nullptr))){
   b.drop();release(r);chunks[r.id].slot=-1;r.id=-1;p.clear();return;
  }
  b.nv=nv;b.ni=ni;video+=size;
 }
 const UINT end=b.nv*sizeof(Slim);UINT room=96u<<10;void* data=nullptr;
 auto copy=[&](auto* buf,const void* src,UINT off,UINT bytes){
  UINT size=std::min(room,bytes);
  if(size&&SUCCEEDED(buf->Lock(off,size,&data,0))){
   memcpy(data,(const BYTE*)src+off,size);
   if(SUCCEEDED(buf->Unlock())){p.done+=size;room-=size;return true;}
  }
  return !size;
 };
 bool ok=true;
 if(p.done<end)ok=copy(b.vb,p.v.data(),p.done,end-p.done);
 if(ok&&p.done>=end)ok=copy(b.ib,p.i.data(),p.done-end,b.bytes()-p.done);
 if(!ok){release(r);chunks[r.id].slot=-1;r.id=-1;p.clear();}
 else if(p.done==b.bytes()){release(r);r.board=b;b=Board{};p.clear();}
 else p.last=tick;
 noteTime(start);
}
static void lose(){
 if(coverage){coverage->Release();coverage=nullptr;}
 untilLaid();job.state=0;pending.clear();visible.clear();
 for(auto& b:pages)b.drop();currentPage=nullptr;
 for(auto& r:pool)if(r.id>=0&&!r.h){release(r);chunks[r.id].slot=-1;r.id=-1;}
}
#ifdef SNOW_SCAN
static Mesh* sink=nullptr;      // tools/winter/lab/scan.cpp takes the finished snow of a section from here
#endif
static void prepare(Resident& r,Mesh& desk,P origin,bool rx){
#ifdef SNOW_SCAN
 if(sink){*sink=desk;return;}
#endif
 // Keep just a few roof samples for the gust emitter. Smooth the shared
 // ridges once, independent of camera and time of day.
 r.mesh.assign(desk.begin(),desk.begin()+std::min<size_t>(desk.size(),12));
 r.tris=0;if(desk.empty()){release(r);return;}
 std::unordered_map<uint64_t,UINT> id;std::vector<P> pos,norm;std::vector<UINT> ix;std::vector<BYTE> cuts;
 auto key=[](P p){
  auto q=[](float v){return uint64_t(int(roundf(v*4096))&0x1fffff);};
  return q(p.x)|(q(p.y)<<21)|(q(p.z)<<42);
 };
 for(size_t j=0;j<desk.size();j+=3){
  P a=desk[j].p,b=desk[j+1].p,c=desk[j+2].p,n=(b-a).cross(c-a);
  if((n.z<0&&!((~desk[j].c>>24&4)&&(~desk[j+1].c>>24&4)&&(~desk[j+2].c>>24&4)))||n.dot(n)<1e-15f)continue;      // bit 2: the underside of a roof's lip
  n=n.unit();
  for(unsigned k=0;k<3;k++){
   P p=desk[j+k].p;auto u=id.emplace(key(p),UINT(pos.size()));
   if(u.second){pos.push_back(p);norm.push_back({});if(!rx)cuts.push_back(BYTE(~(desk[j+k].c>>24)&3));}
   auto i=u.first->second;norm[i]=norm[i]+n;ix.push_back(i);
  }
 }
 if(ix.empty()||pos.size()>65535){release(r);return;}
 const auto count=pos.size();const float wet=Snow::wetness()*.06f;
 std::vector<remixapi_HardcodedVertex> v;
 if(rx)v.resize(count);else pending.v.resize(count);
 for(UINT i=0;i<count;i++){
  const P p=pos[i],w=p+origin,nn=norm[i].unit();
  const float tone=(1-.05f*Snow::noise(w.x*.31f+2,w.y*.31f)-.03f*Snow::noise(w.x*1.7f,w.y*1.7f-8))*T_ground;
  if(rx){
   auto& s=v[i];memcpy(s.position,&p,12);memcpy(s.normal,&nn,12);
   s.texcoord[0]=.5f*(Chunks::place(origin.x)+p.x);s.texcoord[1]=.5f*(Chunks::place(origin.y)+p.y);
   s.color=col(tone,tone,tone);
  }else pending.v[i]={p,{short(nn.x*32767),short(nn.y*32767)},col(tone,0,0,cuts[i]&1?0.f:1.f),col(0,wet,0,1),
    0,(cuts[i]&2)?(unsigned short)0:inside,0,0,.5f*(Chunks::place(origin.x)+p.x),.5f*(Chunks::place(origin.y)+p.y)};
 }
 r.tris=UINT(ix.size()/3);
 if(!rx){
  pending.i.assign(ix.begin(),ix.end());if(&r==&job.r){job.mesh=true;return;}pending.dst=&r;pending.last=tick-4;
  return;
 }
 if(!GroundShade::materials()){r.tris=0;return;}
 remixapi_MeshInfoSurfaceTriangles tri={};tri.vertices_values=v.data();tri.indices_values=ix.data();
 tri.vertices_count=UINT(count);tri.indices_count=UINT(ix.size());tri.material=GroundShade::mat[r.fine?0:8];
 static UINT serial=0;remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956364400000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&tri;
 const double start=Chunks::nowMs();if(g_rx->CreateMesh(&me,&r.h)!=REMIXAPI_ERROR_CODE_SUCCESS){r.h=nullptr;r.tris=0;}noteTime(start);
}
