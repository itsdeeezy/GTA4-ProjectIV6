// QA runs only (winter_test.flag): how much of RTX Remix' memory is ours. Every mesh handed over is counted by the picture of its material: how many live, their vertices and
// indices as Remix keeps them (its acceleration structures come on top, about as much again), how many were made so far. One line every 10 s. Without the flag nothing is touched.
namespace RxCount{
struct Kind{std::string name;int live=0,made=0;double mb=0,most=0;UINT tris=0;};struct One{int kind;double mb;UINT tris;int who=20,parts=0;};
static std::vector<Kind> kinds;static std::unordered_map<uint64_t,One> live;static std::unordered_map<uint64_t,int> skin;static int on=-1,again=0,unknown=0;static double top=0;static std::mutex lock;
static double clockMs(){static LARGE_INTEGER f={};if(!f.QuadPart)QueryPerformanceFrequency(&f);LARGE_INTEGER t;QueryPerformanceCounter(&t);return 1000.*double(t.QuadPart)/f.QuadPart;}
static PFN_remixapi_CreateMesh make=nullptr;static PFN_remixapi_DestroyMesh drop=nullptr;static PFN_remixapi_CreateMaterial paint=nullptr;
static int kindOf(const std::string& n){for(size_t i=0;i<kinds.size();i++)if(kinds[i].name==n)return int(i);Kind k;k.name=n;kinds.push_back(k);return int(kinds.size()-1);}
static void off(std::unordered_map<uint64_t,One>::iterator i){auto& k=kinds[i->second.kind];k.live--;k.mb-=i->second.mb;k.tris-=i->second.tris;live.erase(i);}
static remixapi_ErrorCode REMIXAPI_CALL paint_(const remixapi_MaterialInfo* m,remixapi_MaterialHandle* h){
 const auto e=paint(m,h);if(e!=REMIXAPI_ERROR_CODE_SUCCESS||!h||!*h)return e;std::string n;
 if(m->albedoTexture&&*m->albedoTexture){const wchar_t* w=wcsrchr(m->albedoTexture,L'\\');const wchar_t* s=wcsrchr(m->albedoTexture,L'/');w=std::max(w,s);for(w=w?w+1:m->albedoTexture;*w&&*w!=L'.';w++)n+=char(*w);}else n="plain";
 std::lock_guard<std::mutex> g(lock);skin[uint64_t(uintptr_t(*h))]=kindOf(n);return e;
}
// Who made it: every part of ours numbers its meshes in a range of its own (the third to the fifth byte of the number).
struct Src{const char* name;int made=0,most=0,now=0;double mb=0,ms=0,worst=0;long moving=0,movingParts=0;int still=0,stillParts=0;};      // handed over: moving = every frame anew, still = kept by Remix (Keep.h); parts = materials in the mesh, each is a thing of its own for Remix
static Src src[]={{"ground pieces"},{"car snow"},{"spray, old models"},{"snow field"},{"salt film"},{"decorations"},{"shelves"},{"light strings"},{"building snow"},{"ruts behind wheels"},{"near flakes"},{"glints"},{"blown snow"},{"far flakes"},{"water"},{"people snow"},{"parked cars"},{"grass"},{"plaza"},{"loose snow"},{"others"}};
static int frameMade=0;static double frameMB=0,frameMs=0;
static int from(uint64_t h){const UINT hi=UINT(h>>32)&255,lo=UINT(h),two=lo>>24;switch(hi){case 0x5b:return 0;case 0x58:return lo&0x80000000u?1:2;case 0x59:return 3;case 0x5a:return 4;case 0x44:return lo&0x80000000u||two==0x4b?5:6;case 0x4c:return 7;case 0x45:return 8;
  case 0x52:return two==0x54?9:two==0x4b?18:20;case 0x60:return 10;case 0x68:return 11;case 0x69:return 12;case 0x5f:return 13;case 0x57:return two==0x53||two==0x43?20:14;case 0x50:return 15;case 0x43:return 16;case 0x53:return two==0x4b?18:17;case 0x4b:return 19;}return 20;}
static remixapi_ErrorCode REMIXAPI_CALL make_(const remixapi_MeshInfo* m,remixapi_MeshHandle* h){
 const double t0=clockMs();const auto e=make(m,h);const double took=clockMs()-t0;if(e!=REMIXAPI_ERROR_CODE_SUCCESS||!h||!*h)return e;One o;o.kind=0;o.mb=0;o.tris=0;o.who=from(m->hash);o.parts=int(m->surfaces_count);
 for(uint32_t i=0;i<m->surfaces_count;i++){auto& s=m->surfaces_values[i];o.mb+=(double(s.vertices_count)*sizeof(remixapi_HardcodedVertex)+double(s.indices_count)*4)/1048576;o.tris+=UINT(s.indices_count/3);}
 std::lock_guard<std::mutex> g(lock);{auto& f=src[from(m->hash)];f.made++;f.now++;f.mb+=o.mb;f.ms+=took;f.worst=std::max(f.worst,took);frameMade++;frameMB+=o.mb;frameMs+=took;}auto k=m->surfaces_count?skin.find(uint64_t(uintptr_t(m->surfaces_values[0].material))):skin.end();o.kind=k==skin.end()?kindOf("?"):k->second;
 const uint64_t id=uint64_t(uintptr_t(*h));auto old=live.find(id);if(old!=live.end()){again++;off(old);}live[id]=o;auto& q=kinds[o.kind];q.live++;q.made++;q.mb+=o.mb;q.tris+=o.tris;q.most=std::max(q.most,q.mb);return e;
}
static remixapi_ErrorCode REMIXAPI_CALL drop_(remixapi_MeshHandle h){{std::lock_guard<std::mutex> g(lock);auto i=live.find(uint64_t(uintptr_t(h)));if(i!=live.end())off(i);else unknown++;}return drop(h);}
static PFN_remixapi_DrawInstance give=nullptr;static int frames9=0;
static remixapi_ErrorCode REMIXAPI_CALL give_(const remixapi_InstanceInfo* i){if(i){std::lock_guard<std::mutex> g(lock);auto o=live.find(uint64_t(uintptr_t(i->mesh)));auto& s=src[o==live.end()?20:o->second.who];s.moving++;s.movingParts+=o==live.end()?1:o->second.parts;}return give(i);}
static void still(remixapi_MeshHandle h,bool first){if(on<=0)return;std::lock_guard<std::mutex> g(lock);if(first)for(auto& s:src)s.still=s.stillParts=0;auto o=live.find(uint64_t(uintptr_t(h)));auto& s=src[o==live.end()?20:o->second.who];s.still++;s.stillParts+=o==live.end()?1:o->second.parts;}
static void frame(){frames9++;for(auto& f:src){f.most=std::max(f.most,f.now);f.now=0;}frameMade=0;frameMB=frameMs=0;}
static void tick(){      // whenever the interface is there; the first time it takes the three functions over in our own copy of the table
 if(!on||!g_rx||!g_rx->CreateMesh||!g_rx->DestroyMesh||!g_rx->CreateMaterial)return;
 if(on<0){on=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(!on)return;make=g_rx->CreateMesh;drop=g_rx->DestroyMesh;paint=g_rx->CreateMaterial;g_rx->CreateMesh=make_;g_rx->DestroyMesh=drop_;g_rx->CreateMaterial=paint_;give=g_rx->DrawInstance;if(give)g_rx->DrawInstance=give_;return;}
 static DWORD said=0;if(GetTickCount()-said<10000)return;said=GetTickCount();std::lock_guard<std::mutex> g(lock);double mb=0;UINT tris=0;int made=0;std::vector<const Kind*> v;for(auto& k:kinds){mb+=k.mb;tris+=k.tris;made+=k.made;if(k.made)v.push_back(&k);}
 top=std::max(top,mb);std::sort(v.begin(),v.end(),[](const Kind* a,const Kind* b){return a->mb>b->mb;});char b[900];int n=sprintf(b,"remix meshes of ours: %u live, %.0f MB, %.2f M triangles (most %.0f MB), %d made, %d over an old one, %d unknown dropped |",UINT(live.size()),mb,tris/1e6,top,made,again,unknown);
 static DWORD since=0;const double secs=since?(said-since)/1000.:10;since=said;char w[900];int nw=sprintf(w,"remix meshes made a second, by part:");std::vector<Src*> z;for(auto& f:src)if(f.made)z.push_back(&f);std::sort(z.begin(),z.end(),[](Src* a,Src* b){return a->made>b->made;});
 for(auto* f:z){if(nw<820)nw+=sprintf(w+nw," %s %.1f (%.2f MB, %.2f ms, at most %.1f ms, %d in a frame)",f->name,f->made/secs,f->mb/secs,f->ms/secs,f->worst,f->most);f->made=f->most=0;f->mb=f->ms=f->worst=0;}Log("%s",w);
 {int a=0,b=0,c9=0,d9=0;nw=sprintf(w,"handed to remix a frame, by part (moving things/materials + standing things/materials):");const double F=std::max(1,frames9);for(auto& f:src)if(f.moving||f.still){if(nw<800)nw+=sprintf(w+nw," %s %.1f/%.1f + %d/%d,",f.name,f.moving/F,f.movingParts/F,f.still,f.stillParts);a+=f.moving;b+=f.movingParts;c9+=f.still;d9+=f.stillParts;f.moving=f.movingParts=0;}
  Log("%s all %.1f/%.1f + %d/%d",w,a/F,b/F,c9,d9);frames9=0;}
 for(auto k:v)if(n<780)n+=sprintf(b+n," %.24s %d %.1f MB (most %.0f, made %d)",k->name.c_str(),k->live,k->mb,k->most,k->made);Log("%s",b);
}
}
