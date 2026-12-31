#pragma once
// People under Remix. gta4-rtx hands every person to Remix itself and takes the bones from the game's own matrix set, before a shader constant
// is set; what we changed in the constants never got there (skaters stood upright in shoes beside our skates).
// So the pose goes into that matrix set while the piece is drawn and out of it again.
namespace RxFolk {
typedef void(__fastcall* DrawSkinned)(void*,void*,void*,int,void*,int,UINT);static DrawSkinned og=nullptr;static const float* world=nullptr;static bool tried=false,inside=false,drawn_=false;static const void* fx=nullptr;static Geo* hatG=nullptr;static Skate::Who* hatW=nullptr;static int posed_=0,sent=0,made=0,lost_=0;
// rage::grmGeometryQB of 1.2.0.59
struct Vb{void* vt;WORD n;BYTE a,b;void* l;UINT stride;void* f;UINT t;void* r;IDirect3DVertexBuffer9* d3d;const BYTE* cpu;};struct Ib{void* vt;UINT n;void* r;IDirect3DIndexBuffer9* d3d;const WORD* cpu;};struct Vd{IDirect3DVertexDeclaration9* d3d;UINT refs,freq;D3DVERTEXELEMENT9 el[1];};
struct Gm{void* vt;Vd* decl;int pad;Vb* vb[4];Ib* ib[4];UINT ni,np;WORD nv,type;const WORD* ids;WORD stride,bones;void *decl2,*vb2;UINT twice;};static_assert(sizeof(Gm)==0x4C);
static const BYTE* find(const BYTE* a,size_t n,const char* p){std::vector<int> w;for(const char* c=p;*c;){while(*c==' ')c++;if(!*c)break;if(*c=='?'){w.push_back(-1);while(*c=='?')c++;}else{w.push_back(int(strtoul(c,nullptr,16)));c+=2;}}
 for(size_t i=0;i+w.size()<n;i++){size_t k=0;while(k<w.size()&&(w[k]<0||a[i+k]==w[k]))k++;if(k==w.size())return a+i;}return nullptr;}
// ---- the picture a piece of clothing wears: the first drawn time says which of the shader's pictures lies on stage 0
struct Fx{struct K{void** v;void* d;UINT n;int total;const signed char* count;}k;};static std::unordered_map<const void*,int> front;
static IDirect3DBaseTexture9* pictureOf(const void* tex){if(!tex)return nullptr;typedef const void*(__thiscall* R)(const void*);const void* t=((R)(*(void***)tex)[15])(tex);return t?*(IDirect3DBaseTexture9**)((const BYTE*)t+0x18):nullptr;}
// The game reads its shaders again with every load, and another one may then lie where a known one lay: what stood on stage 0 is a number in it, and taking it
// for a picture was a fault that switched off everybody's snow, the skates and the company (Snow1163, RTX, from one episode to the other).
static IDirect3DBaseTexture9* pictureHere(const void* tex){__try{IDirect3DBaseTexture9* t=pictureOf(tex);return t&&t->GetType()==D3DRTYPE_TEXTURE?t:nullptr;}__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}}
static IDirect3DBaseTexture9* picture(const void* shader){const auto& k=((const Fx*)((const BYTE*)shader+0x14))->k;auto q=front.find(k.d);if(!k.v||!k.count||q==front.end())return nullptr;IDirect3DBaseTexture9* t=UINT(q->second)<k.n&&!k.count[q->second]?pictureHere(k.v[q->second]):nullptr;if(!t)front.erase(q);return t;}
static void learn(const void* shader,IDirect3DDevice9* d){const auto& k=((const Fx*)((const BYTE*)shader+0x14))->k;if(!k.v||!k.count||front.count(k.d))return;IDirect3DBaseTexture9* t=nullptr;d->GetTexture(0,&t);if(!t)return;for(UINT i=0;i<k.n;i++)if(!k.count[i]&&k.v[i]&&pictureOf(k.v[i])==t){front[k.d]=int(i);break;}t->Release();}
static bool hairy(const void* shader){const char* n=*(const char* const*)((const BYTE*)shader+0x14+0x34);return n&&(strstr(n,"hair")||strstr(n,"alpha"));}
// ---- the game's mesh, from the copy it keeps in memory (or from the card)
static const void* lies=nullptr;static UINT liesN=0;      // set by NpcRtx.h when clothes of ours stand in for the piece just drawn: its corners, moved onto our surface (NpcWearFile.h, Own). The snow is sewn to them, else it lay inside our cloth and came out in dark cracks (Snow1348)
static Geo* geoOf(const Gm& g,const void* own=nullptr){
 const uint64_t h=(uint64_t(size_t(&g))<<32)^(own?0x4f574e58u:0x52584758u);Geo& o=geo[h];o.used=turn;o.key=h;if(o.own&&(o.own!=g.ids||o.ownN!=g.nv)){for(auto& l:o.layer)People::drop(l);o=Geo{};o.used=turn;o.key=h;}if(o.bad)return nullptr;if(o.src)return &o;o.own=g.ids;o.ownN=g.nv;o.bad=true;
 if(g.type!=3||!g.vb[0]||!g.ib[0]||!g.decl||!g.ids||!g.bones||g.bones>48||g.nv<8||g.nv>20000||g.ni<12||g.ni>90000)return nullptr;const UINT st=g.vb[0]->stride;int at[5]={-1,-1,-1,-1,-1};
 for(int i=0;i<16&&g.decl->el[i].Stream!=0xff;i++){const auto& e=g.decl->el[i];if(e.Stream||e.UsageIndex)continue;const int k=e.Usage==0&&e.Type==2?0:e.Usage==1&&(e.Type==4||e.Type==8)?1:e.Usage==2?2:e.Usage==3&&e.Type==2?3:e.Usage==5&&e.Type==1?4:-1;if(k>=0)at[k]=e.Offset;}
 for(int a:at)if(a<0||UINT(a)+4>st)return nullptr;
 const BYTE* v=g.vb[0]->cpu;const WORD* t=g.ib[0]->cpu;void *lv=nullptr,*lt=nullptr;if(!v&&g.vb[0]->d3d&&SUCCEEDED(g.vb[0]->d3d->Lock(0,0,&lv,D3DLOCK_READONLY)))v=(const BYTE*)lv;if(!t&&g.ib[0]->d3d&&SUCCEEDED(g.ib[0]->d3d->Lock(0,0,&lt,D3DLOCK_READONLY)))t=(const WORD*)lt;
 if(v&&t){auto s=std::make_shared<Cloth::Src>();s->v.resize(g.nv);o.uv.resize(g.nv*2);bool ok=true;for(UINT i=0;i<g.nv;i++){const BYTE* q=v+i*st;Cloth::In& c=s->v[i];memcpy(&c.p,q+at[0],12);memcpy(&c.n,q+at[3],12);memcpy(c.w,q+at[1],4);memcpy(c.i,q+at[2],4);memcpy(&o.uv[i*2],q+at[4],8);ok=ok&&c.p.dot(c.p)<16;for(int j=0;j<4;j++)if(c.w[j])o.bones=std::max(o.bones,int(c.i[j])+1);}
  o.posAt=at[0];s->t.resize(g.ni/3*3);for(size_t i=0;i<s->t.size();i++){if(t[i]>=g.nv){ok=false;break;}s->t[i]=t[i];}if(own){static_assert(sizeof(Cloth::In)==32,"");memcpy(s->v.data(),own,size_t(g.nv)*32);}if(ok&&o.bones<=g.bones){s->profile=Cloth::inspect(*s);survey(*s,o.legs);o.src=s;o.bad=false;}}
 if(lv)g.vb[0]->d3d->Unlock();if(lt)g.ib[0]->d3d->Unlock();static int said=0;if(said++<20)Log("people for Remix: mesh %u corners %u triangles %d bones, %s",g.nv,g.ni/3,g.bones,o.bad?"not readable":lv?"read from the card":"read");return o.bad?nullptr:&o;
}
// a material with a picture of the game
static UINT serial=0;
static remixapi_MaterialHandle cloth(IDirect3DBaseTexture9* pic,float rough=.72f){
 remixapi_MaterialInfoGameTexturesEXT gt={};gt.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_GAME_TEXTURES_EXT;gt.colorTexture=(IDirect3DTexture9*)pic;
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.pNext=&gt;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=rough;op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956465300000000ull+(++serial);mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 remixapi_MaterialHandle m=nullptr;return g_rx->CreateMaterial(&mi,&m)==REMIXAPI_ERROR_CODE_SUCCESS?m:nullptr;
}
// NpcRx.h: hair over the game's heads. A picture is only known after one draw of ours has looked at what was bound.
static bool(*npcInstead)(const void*,const Gm&)=nullptr;static bool mute=false;      // mute: the draw goes through the game but not to the card
static bool(*npcWants)(const void*)=nullptr;static void(*npcOver)(const void*,const Gm&,const BYTE*)=nullptr;
static void npc(const void* shader,const Gm& g,const BYTE* m){__try{npcOver(shader,g,m);}__except(EXCEPTION_EXECUTE_HANDLER){T_hair=0;Log("better hair for Remix: fault in a draw, off");}}
static void plain(void* shader,void* e,void* model,int gi,void* set,int lod,UINT last){
 const bool ask=npcWants&&!inside&&shader&&model&&set&&npcWants(shader);if(ask&&npcInstead){const Gm* g=(*(const Gm***)((BYTE*)model+4))[gi];__try{mute=g&&!g->vb2&&npcInstead(shader,*g);}__except(EXCEPTION_EXECUTE_HANDLER){mute=false;}}
 if(ask&&!front.count(((const Fx*)((const BYTE*)shader+0x14))->k.d)){inside=true;drawn_=false;hatG=nullptr;fx=shader;og(shader,e,model,gi,set,lod,last);inside=false;}else og(shader,e,model,gi,set,lod,last);
 mute=false;if(ask){const Gm* g=(*(const Gm***)((BYTE*)model+4))[gi];if(g&&!g->vb2)npc(shader,*g,(const BYTE*)set+0x20);}
}
// NpcRtx.h: better(...) true = our own mesh of this piece went to Remix, the game's order is not passed on; watch(...) looks once at the pictures of a material
static bool(*better)(const void*,const void*,int,const void*,const float*)=nullptr;static void(*watch)(const void*,IDirect3DDevice9*)=nullptr;static const void* watched=nullptr;static int load=0;/* 0..6: snow on the shoulders of the person that is just drawn */static bool headTaken=false;      // the piece just sent is a finished head of ours: no layer of snow from the game's mesh
static void newWorld(){static LONG known=0;if(known==g_worldLoads)return;known=g_worldLoads;front.clear();for(auto& g:geo)if(g.second.own)g.second.ownN=0;}      // meshes too: read again before they are used
static void __fastcall hk(void* shader,void* e,void* model,int gi,void* set,int lod,UINT last){
 newWorld();load=0;Body who;P at;const Gm* gm=nullptr;Geo* g=nullptr;float kept_[48][12];uint64_t turned=0;BYTE* m=(BYTE*)set+0x20;
 if(!inside&&any&&set&&model&&shader&&!(T_people<.5f||T_off>.5f)&&GetTickCount()-told<2500){at={world[12],world[13],world[14]};
  __try{if(whois(at,2,who)&&(who.at-at).len()<.6f){gm=(*(const Gm***)((BYTE*)model+4))[gi];if(gm&&!gm->vb2)g=geoOf(*gm);}}__except(EXCEPTION_EXECUTE_HANDLER){g=nullptr;static bool said=false;if(!said){said=true;Log("people for Remix: fault while reading a mesh");}}}
 if(!g){if(better&&set&&model&&shader&&!inside&&better(shader,model,gi,set,world))return;watched=watch?shader:nullptr;plain(shader,e,model,gi,set,lod,last);watched=nullptr;return;}
 const int n=std::min(g->bones,48);
 __try{memcpy(g_vsc[0],world,64);for(int j=0;j<n;j++)memcpy(g_vsc[64+3*j],m+48*gm->ids[j],48);inside=true;const bool was=wading;moved=0;if(who.knee<0||(was&&fabsf(who.knee)>=.02f&&!who.mode)){turned=bend(nullptr,*g,who,at)?moved:0;}
  for(int j=0;j<n;j++)if(turned>>j&1){memcpy(kept_[j],m+48*gm->ids[j],48);memcpy(m+48*gm->ids[j],g_vsc[64+3*j],48);}moved=0;if(turned)posed_++;}__except(EXCEPTION_EXECUTE_HANDLER){any=false;T_people=0;inside=false;turned=0;Log("people for Remix: fault, off");}
 drawn_=false;fx=shader;hatG=nullptr;if(who.knee<0&&turned&&g->fit[who.knee<-1.5f].head){hatG=g;hatW=&Skate::of(who.id,who.knee<-1.5f);}headTaken=false;lies=nullptr;load=who.key.a;const bool ours_=!hatG&&better&&better(shader,model,gi,set,world);if(ours_)drawn_=true;else{watched=watch&&!hatG?shader:nullptr;og(shader,e,model,gi,set,lod,last);watched=nullptr;}hatG=nullptr;      // head and hair of a skater are drawn from the copy that fits under the hat
 __try{for(int j=0;j<n;j++)if(turned>>j&1)memcpy(m+48*gm->ids[j],kept_[j],48);if(who.knee<0&&turned){
   // The order itself counts, not whether a draw came past our hook (drawn_): after some pictures gta4-rtx draws a person from a copy of its own and nothing comes past any more. Then nobody
   // had skates, scarf or hat, all through the session (Snow1561). Whoever the game does not order, behind the camera or gone, still gets none.
   Skate::Who& s=Skate::of(who.id,who.knee<-1.5f);Skate::orders++;Skate::seenOrders+=drawn_;s.observe(g->regions);if(s.shown==g_presents&&s.hung!=g_presents){Skate::whole++;if(Skate::dress)Skate::dress(s);}}if(T_people>.5f&&!(ours_&&headTaken)){if(who.key.any()||who.hit){Geo* to=ours_&&lies&&gm&&liesN==gm->nv?geoOf(*gm,lies):nullptr;if(!to)to=g;clothe(nullptr,*to,who,at,2,to->key);}}}__except(EXCEPTION_EXECUTE_HANDLER){static int bad=0;if(++bad>=8){any=false;T_people=0;}Log("people for Remix: fault behind the drawing, %d of 8%s",bad,bad<8?"":", off");}
 inside=false;if(!ours_&&npcWants&&npcWants(shader)&&gm&&!gm->vb2)npc(shader,*gm,m);
}
static void start(){
 if(tried)return;tried=true;const BYTE* b=(const BYTE*)GetModuleHandleW(nullptr);const auto* nt=(const IMAGE_NT_HEADERS*)(b+((const IMAGE_DOS_HEADER*)b)->e_lfanew);const auto* s=IMAGE_FIRST_SECTION(nt);const BYTE* a=b+s->VirtualAddress;const size_t n=s->Misc.VirtualSize;
 // gta4-rtx has its own jump over the first five bytes, so the search starts behind them
 const BYTE* p=find(a,n,"00 53 55 8B 6C 24 0C 56 57 8B 7C 24 18 8B D9 74");const BYTE* q=find(a,n,"C7 80 ? ? ? ? ? ? ? ? C7 80 ? ? ? ? ? ? ? ? C7 80 ? ? ? ? ? ? ? ? C7 80 ? ? ? ? ? ? ? ? C7 80 ? ? ? ? ? ? ? ? 83 C0 ? 3D");
 bool ok=p&&q;if(ok){world=*(const float* const*)(q+2);void* at=(void*)(p-6);ok=MH_CreateHook(at,(void*)&hk,(void**)&og)==MH_OK&&MH_EnableHook(at)==MH_OK;}Log("people for Remix: %s (%p %p)",ok?"ready":"left alone",p,q);
}
}
