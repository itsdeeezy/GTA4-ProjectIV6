// Dry grass that looks out of the snow: single straw-coloured blades in small tufts, mostly where a lawn ends (paths, walls, kerbs), a few in the open.
// They stand on the ground, not on the snow: deep snow buries them, thaw brings them out. No textures, one still mesh per 16 m of city, nothing per frame but
// up to sixteen small draws. A lawn is where the ground survey says so (rest depth over 1.12, no kerb). Off: VIWinter.ini DryGrass=0, live: winter_tune.txt grass=0.
namespace Stalks {
constexpr float SIDE=16,FAR_=24;
struct V{P p,n;DWORD c;float u,w;};                                       // n = sideways, u = 0 foot .. 1 tip, w = half width in metres
struct Tile{int x=0,y=0;float seen=0,again=0;UINT nv=0,nt=0;P at;IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;remixapi_MeshHandle h=nullptr;bool full=false;float deep=0;};
static std::vector<Tile> tiles;static IDirect3DVertexShader9* vs=nullptr;static IDirect3DPixelShader9* ps=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static bool tried=false;static int blades=0;static double spent=0;static int frames=0;
static bool asked(){
 if(Options::configured())return true; // the live master and per-feature gates are now in tick()
 static int is=-1;if(is<0){is=1;if(FILE* f=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,f)){int v=0;if(sscanf(l," DryGrass = %d",&v)==1){is=v!=0;break;}}fclose(f);}}return is==1;}
static float h01(int x,int y,int s){UINT h=UINT(x)*73856093u^UINT(y)*19349663u^UINT(s)*83492791u;h^=h>>13;h*=0x5bd1e995u;h^=h>>15;return (h&0xffffff)/16777216.f;}
static bool lawn(float x,float y,float& z,bool& known){float q=0,k=0;if(!Snow::Land::peek(x,y,z,q,&k)){known=false;return false;}return q>=1.12f&&k<=0;}
static void freeTile(Tile& t){if(t.vb)t.vb->Release();if(t.ib)t.ib->Release();if(t.h&&g_rx&&g_rx->DestroyMesh)g_rx->DestroyMesh(t.h);t.vb=nullptr;t.ib=nullptr;t.h=nullptr;}
static void build(IDirect3DDevice9* d,bool rx,Tile& t){
 static std::vector<V> v;static std::vector<UINT> f3;v.clear();f3.clear();t.full=true;t.deep=Snow::amount;const float step=.8f;const int m=int(SIDE/step);float z0=0;bool have=false;
 static std::vector<P> foot_;foot_.clear();if(Shed::load())Shed::around({t.at.x,t.at.y,f.cam.z},13,[&](UINT i){const auto& q=Shed::trees[i];if(Shed::models[q.model].kind!=2)foot_.push_back({q.x,q.y,Shed::models[q.model].trunk});});
 for(int j=0;j<m;j++)for(int i=0;i<m;i++){
  const int X=t.x*m+i,Y=t.y*m+j;const float a=h01(X,Y,1);if(a>.62f)continue;                                                          // cheap no first
  const float x=(X+.15f+.7f*h01(X,Y,2))*step,y=(Y+.15f+.7f*h01(X,Y,3))*step;float z=0;if(!lawn(x,y,z,t.full))continue;
  int off=0;for(int k=0;k<8;k++){float q;const float r=k&1?1.35f:.7f,w=k*.7854f;if(!lawn(x+cosf(w)*r,y+sinf(w)*r,q,t.full)||fabsf(q-z)>.5f)off++;}
  bool stem=false;for(auto& q:foot_){const float dx=q.x-x,dy=q.y-y,l=q.z+.9f;if(dx*dx+dy*dy<l*l)stem=true;}
  const float patch=h01(X>>3,Y>>3,4),chance=stem?.55f:off?.18f+.055f*off:patch>.80f?.16f:.022f;if(a>chance)continue;
  if(!have){have=true;z0=z;}float rest=1,kb=0,zz=z;Snow::Land::peek(x,y,zz,rest,&kb);const float deep=Snow::amount>.01f?Snow::blanket(x,y,Snow::amount,rest,0)/Snow::amount:rest;      // knee-deep on lawns: how far the snow lifts what one sees of the tuft
  const int n=6+int(h01(X,Y,5)*9);const float tall=(off?1.f:.88f)*(.75f+.5f*h01(X,Y,6)),tone=h01(X,Y,7);
  for(int b=0;b<n;b++){
   const float r=h01(X,Y,20+b),turn=6.2832f*h01(X,Y,40+b),lean=(.10f+.55f*h01(X,Y,60+b)),L=tall*(.13f+.25f*h01(X,Y,80+b)),w=.0026f+.0022f*r;const P out={cosf(turn),sinf(turn),0},side={-out.y,out.x,0},lift={0,0,deep},foot={x-t.at.x+out.x*.05f*r+(h01(X,Y,100+b)-.5f)*.10f,y-t.at.y+out.y*.05f*r+(h01(X,Y,120+b)-.5f)*.10f,z-z0};
   const float g=.72f+.4f*h01(X,Y,140+b);const DWORD c=col(g*(.45f+.09f*tone),g*(.375f+.06f*tone),g*(.275f+.01f*tone));const UINT o=UINT(v.size());
   const P mid=foot+out*(L*lean*.35f)+P{0,0,L*.62f},tip=foot+out*(L*lean)+P{0,0,L*(1-.35f*lean)};
   v.push_back({foot-P{0,0,.07f},side+lift,c,0,w});v.push_back({foot-P{0,0,.07f},side*-1.f+lift,c,0,w});v.push_back({mid,side+lift,c,.6f,w*.8f});v.push_back({mid,side*-1.f+lift,c,.6f,w*.8f});v.push_back({tip,side+lift,c,1,0});
   for(UINT q:{0u,1u,2u,2u,1u,3u,2u,3u,4u})f3.push_back(o+q);}}
 t.at.z=z0;t.nv=UINT(v.size());t.nt=UINT(f3.size()/3);if(!t.nt)return;
 if(!rx){void* p;if(SUCCEEDED(d->CreateVertexBuffer(t.nv*sizeof(V),D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&t.vb,nullptr))&&SUCCEEDED(t.vb->Lock(0,0,&p,0))){memcpy(p,v.data(),t.nv*sizeof(V));t.vb->Unlock();}
  if(SUCCEEDED(d->CreateIndexBuffer(t.nt*12,D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,D3DPOOL_MANAGED,&t.ib,nullptr))&&SUCCEEDED(t.ib->Lock(0,0,&p,0))){memcpy(p,f3.data(),t.nt*12);t.ib->Unlock();}if(!t.vb||!t.ib)t.full=false;return;}
 if(!g_rx||!g_rx->CreateMesh||!g_rx->CreateMaterial)return;static remixapi_MaterialHandle mat=nullptr;
 if(!mat){remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={.40f,.32f,.21f};op.opacityConstant=1;op.roughnessConstant=.85f;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365354410001ull;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;if(g_rx->CreateMaterial(&mi,&mat)!=REMIXAPI_ERROR_CODE_SUCCESS){mat=nullptr;return;}}
 static std::vector<remixapi_HardcodedVertex> hv;hv.assign(v.size(),{});for(size_t i=0;i<v.size();i++){const P sd={v[i].n.x,v[i].n.y,0},q=v[i].p+sd*std::max(v[i].w,v[i].u<1?.0032f:0.f)+P{0,0,v[i].n.z*Snow::amount*.93f},n=P{v[i].n.y*.3f,-v[i].n.x*.3f,.95f};memcpy(hv[i].position,&q,12);memcpy(hv[i].normal,&n,12);hv[i].color=v[i].c|0xff000000;}
 remixapi_MeshInfoSurfaceTriangles s={};s.vertices_values=hv.data();s.vertices_count=hv.size();s.indices_values=f3.data();s.indices_count=f3.size();s.material=mat;remixapi_MeshInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;mi.hash=0x4956365300000000ull^(uint64_t(UINT(t.x)&0xffff)<<16)^(UINT(t.y)&0xffff)^(t.full?0:0x100000000ull)^(uint64_t(UINT(Snow::amount*1000)&0xffff)<<34);mi.surfaces_count=1;mi.surfaces_values=&s;if(g_rx->CreateMesh(&mi,&t.h)!=REMIXAPI_ERROR_CODE_SUCCESS)t.h=nullptr;
}
static void tick(IDirect3DDevice9* d,bool rx,bool on){                                      // at most one tile made per frame
 if(!on||!asked()){for(auto& t:tiles)freeTile(t);tiles.clear();return;}
 const int x0=int(floorf((f.cam.x-FAR_)/SIDE)),x1=int(floorf((f.cam.x+FAR_)/SIDE)),y0=int(floorf((f.cam.y-FAR_)/SIDE)),y1=int(floorf((f.cam.y+FAR_)/SIDE));bool made=false;
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){Tile* t=nullptr;for(auto& q:tiles)if(q.x==x&&q.y==y){t=&q;break;}
  if(!t){if(made)continue;tiles.push_back({});t=&tiles.back();t->x=x;t->y=y;t->at={(x+.5f)*SIDE,(y+.5f)*SIDE,0};build(d,rx,*t);t->again=f.time+1.5f;made=true;}
  else if((!t->full||rx&&fabsf(t->deep-Snow::amount)>.03f)&&!made&&(f.time>t->again||f.time<t->again-3)){freeTile(*t);build(d,rx,*t);t->again=f.time+1.5f;made=true;}
  t->seen=f.time;
  if(rx&&t->h){remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.mesh=t->h;ob.doubleSided=TRUE;auto& m=ob.transform.matrix;m[0][0]=m[1][1]=m[2][2]=1;m[0][3]=t->at.x;m[1][3]=t->at.y;m[2][3]=t->at.z;g_rx->DrawInstance(&ob);}}
 for(size_t i=0;i<tiles.size();)if(f.time-tiles[i].seen>8||f.time<tiles[i].seen-1){freeTile(tiles[i]);tiles[i]=tiles.back();tiles.pop_back();}else i++;
}
static bool soft=true;
static bool program(IDirect3DDevice9* d){
 static int life_=0;if(!(vs&&ps&&decl)&&life_!=life){life_=life;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
  const char* src[2]={R"(row_major float4x4 VP:register(c0);float4 O:register(c4);float4 eye:register(c5);float4 wind:register(c6);float4 how:register(c7);
 struct Out{float4 p:POSITION;float4 c:COLOR0;float3 e:TEXCOORD0;float3 w:TEXCOORD1;};
 Out main(float3 p:POSITION,float3 n:NORMAL,float4 c:COLOR0,float2 k:TEXCOORD0){
  Out o;float3 w=p+O.xyz;float d=length(w-eye.xyz),want=d*eye.w,wide=max(k.y,want*step(k.x,.99));                 // never thinner than a pixel ...
  w.xy+=wind.xy*k.x*k.x*(.6+.4*sin(wind.z*5+dot(w.xy,float2(3.1,2.3))));w.z-=.55*smoothstep(15,23,d);
  float tip=step(k.x,.99),out_=wide+how.x*want*tip;o.e=float3((dot(n.xy,float2(.8,.6))>0?1:-1)*out_*tip,wide,want+1e-6);       // half a pixel more on each side for the soft edge
  w+=float3(n.xy*out_,n.z*wind.w*.93);o.p=mul(float4(w,1),VP);o.w=w;
  float thin=saturate(1-k.y/max(want,1e-5))*step(k.x,.99);o.c=float4(lerp(c.rgb,float3(.70,.69,.68),.75*thin*(1-how.x)),1-thin*how.x);return o;})",      // ... but paler in the same measure
  R"(float4 light:register(c2);float4 how:register(c7);float4 main(float4 c:COLOR0,float3 e:TEXCOORD0,float3 w:TEXCOORD1):COLOR0{float a=how.x>.5?c.a*saturate((e.y+e.z-abs(e.x))/(2*e.z)):1;clip(a-how.y);return float4(c.rgb*light.rgb*sunlit(w,float3(0,0,1)).rgb,a);})"};
  ID3DBlob *b=nullptr,*e=nullptr;for(int i=0;i<2;i++){b=e=nullptr;const std::string all=i?std::string(Sun::read)+src[i]:std::string(src[i]);if(FAILED(cc(all.c_str(),all.size(),"stalks",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&b,&e)))Log("dry grass shader: %s",e?(const char*)e->GetBufferPointer():"?");if(e)e->Release();if(b){i?d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps):d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vs);b->Release();}}
  FreeLibrary(lib);D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,0},{0,24,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,28,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};d->CreateVertexDeclaration(el,&decl);}
 return vs&&ps&&decl;
}
static void raster(IDirect3DDevice9* d){
 // Only tiles that hold blades and lie in the picture; without one of them nothing is set either.
 auto seen=[&](const Tile& t){if(!t.vb||!t.ib)return false;const P q=t.at-f.cam;const float front=q.dot(f.dir);return front>=-12&&q.x*q.x+q.y*q.y<=(FAR_+12)*(FAR_+12)&&(T_treehide<.5f||fabsf(q.dot(right))<=14+1.7f*std::max(front,0.f));};
 if(tiles.empty())return;bool any=T_treehide<.5f;for(auto& t:tiles)any|=seen(t);blades=0;if(!any||!program(d))return;const double t0=nowMs();
 d->SetVertexDeclaration(decl);d->SetVertexShader(vs);d->SetPixelShader(ps);d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
 const float g=std::min(1.f,Storm::w.wind.len()/12),e[]={f.cam.x,f.cam.y,f.cam.z,.00048f},w[]={Storm::w.wind.x*.010f*(1-.4f*g),Storm::w.wind.y*.010f*(1-.4f*g),fmodf(f.time,1000.f),Snow::amount},l[]={1.05f+(.17f-1.05f)*f.night,1.05f+(.18f-1.05f)*f.night,1.07f+(.21f-1.07f)*f.night,1};d->SetVertexShaderConstantF(5,e,1);d->SetVertexShaderConstantF(6,w,1);d->SetPixelShaderConstantF(2,l,1);blades=0;
 // soft: the edge of a blade covers its pixels in parts. The colour goes on without depth, then the core of the blades alone writes depth.
 auto how=[&](bool core){const float h[]={soft?1.f:0.f,soft?(core?.5f:.02f):0.f,0,0};d->SetVertexShaderConstantF(7,h,1);d->SetPixelShaderConstantF(7,h,1);if(soft){d->SetRenderState(D3DRS_ALPHABLENDENABLE,core?FALSE:TRUE);d->SetRenderState(D3DRS_ZWRITEENABLE,core?TRUE:FALSE);d->SetRenderState(D3DRS_COLORWRITEENABLE,core?0:15);}};
 how(false);if(soft){d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);}
 for(auto& t:tiles){if(!seen(t))continue;const float o[]={t.at.x,t.at.y,t.at.z,0};d->SetVertexShaderConstantF(4,o,1);d->SetStreamSource(0,t.vb,0,sizeof(V));d->SetIndices(t.ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,t.nv,0,t.nt);if(soft){how(true);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,t.nv,0,t.nt);how(false);}blades+=t.nt/3;}
 if(soft){d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);}
 spent+=nowMs()-t0;frames++;
}
static void report(){if(frames)Log("dry grass: %u tiles, %d blades in view, %.3f ms",UINT(tiles.size()),blades,spent/frames);spent=0;frames=0;}
}
