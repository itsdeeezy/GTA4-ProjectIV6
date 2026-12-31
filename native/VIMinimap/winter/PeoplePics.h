#pragma once
// Pictures of people, caught on their way to the graphics card. The game writes a picture into a copy in main memory, has it sent to the one it draws with (UpdateTexture) and throws
// the copy away; what lies on the card cannot be read again. So here, and only here, somebody can see who it is and take the picture itself. NpcLive.h asks for both (look, lockTop).
// Known are the check numbers of the pictures of people (VIWinter\people.bin, tools/winter/npc/dress.py): colour, relief and gloss. Everything else passes by for the price of one check
// number of 4096 bytes. Content is kept until it was used, at most CAP bytes. Off unless one of BetterPeople, BetterHeads, BetterHair is on.
#include <mutex>
#include <memory>
#include <unordered_map>
namespace PeoplePics {
struct Pic{std::vector<BYTE> b,first;WORD w=0,h=0;bool one=true,used=false;DWORD crc=0;LONG at=0;};
struct Row{DWORD crc;WORD w,h;bool operator<(const Row& o)const{return crc<o.crc;}};
static std::vector<Row> rows,fresh;/* fresh: pictures the game has just loaded, for NpcRtx.h (Early) */static bool tell=false,wanted=false,said=false;static std::mutex gate;static std::unordered_map<const void*,std::shared_ptr<Pic>> all;static size_t bytes=0,most=0;static LONG serial=0,caught=0,sent=0,gone=0,asked=0,missed=0;static const size_t CAP=24u<<20;
struct Held{IDirect3DTexture9* t;const BYTE* bits;DWORD n;WORD w,h;bool one;};static Held held[32]={};static int turn=0;
static DWORD crc(const BYTE* b,size_t n){static DWORD T[256];if(!T[255])for(DWORD i=0;i<256;i++){DWORD c=i;for(int k=0;k<8;k++)c=c&1?0xEDB88320u^(c>>1):c>>1;T[i]=c;}DWORD c=~0u;while(n--)c=T[(c^*b++)&255]^(c>>8);return ~c;}
static void start(){
 const std::string dir=g_dir+"..\\VIWinter\\",ini=dir+"VIWinter.ini";char gone_[8];if(GetEnvironmentVariableA("IV6_WINTER_OFF",gone_,sizeof gone_)||!GetPrivateProfileIntA("Winter","Enabled",0,ini.c_str()))return;
 bool any=false;for(const char* k:{"BetterPeople","BetterHeads","BetterHair","BetterClothes"})any=any||GetPrivateProfileIntA("Winter",k,0,ini.c_str())!=0;if(!any)return;
 FILE* f=fopen((dir+"people.bin").c_str(),"rb");if(!f)return;DWORD h[4]={};if(fread(h,4,4,f)==4&&h[0]==0x3143504e&&h[1]<100000&&h[2]<100000&&h[3]<100000){for(DWORD i=0;i<h[1];i++){BYTE q[16];if(fread(q,16,1,f)!=1)break;Row r;memcpy(&r,q,8);rows.push_back(r);}fseek(f,long(16+h[1]*16+h[2]*20),SEEK_SET);for(DWORD i=0;i<h[3];i++){Row r;if(fread(&r,8,1,f)!=1)break;rows.push_back(r);}}fclose(f);
 std::sort(rows.begin(),rows.end());wanted=!rows.empty();Log("people's pictures: %zu known (%lu colour, %lu relief and gloss)",rows.size(),h[1],h[3]);
}
static bool known(DWORD c,WORD w,WORD h){for(auto i=std::lower_bound(rows.begin(),rows.end(),Row{c,0,0});i!=rows.end()&&i->crc==c;++i)if(i->w==w&&i->h==h)return true;return false;}
static void room(){while(bytes>CAP){std::shared_ptr<Pic> o;for(auto& q:all)if(!q.second->b.empty()&&(!o||(q.second->used!=o->used?q.second->used:q.second->at<o->at)))o=q.second;if(!o)break;bytes-=o->b.size();gone+=!o->used;std::vector<BYTE>().swap(o->b);}}
static void forget(const void* t){auto i=all.find(t);if(i==all.end())return;if(i->second.use_count()==1)bytes-=i->second->b.size();all.erase(i);}
static void taken(IDirect3DTexture9* t,UINT lv,const D3DLOCKED_RECT* lr,const RECT* rc,DWORD flags){
 if(!wanted||lv||rc||!lr||!lr->pBits||flags&D3DLOCK_READONLY)return;D3DSURFACE_DESC d;if(FAILED(t->GetLevelDesc(0,&d))||d.Width<32||d.Height<32||d.Width>1024||d.Height>1024||d.Format!=D3DFMT_DXT1&&d.Format!=D3DFMT_DXT5)return;
 const bool one=d.Format==D3DFMT_DXT1;const DWORD row=d.Width/4*(one?8:16),n=row*(d.Height/4);if(lr->Pitch!=LONG(row)||n<4096)return;std::lock_guard<std::mutex> l(gate);held[turn]={t,(const BYTE*)lr->pBits,n,WORD(d.Width),WORD(d.Height),one};turn=(turn+1)%32;
}
static void keep(const Held& a){const DWORD c=crc(a.bits,4096);const bool ok=known(c,a.w,a.h);std::shared_ptr<Pic> p;if(ok){p=std::make_shared<Pic>();p->first.assign(a.bits,a.bits+4096);p->b.assign(a.bits,a.bits+a.n);p->w=a.w;p->h=a.h;p->one=a.one;p->crc=c;}std::lock_guard<std::mutex> l(gate);forget(a.t);if(p){if(tell&&fresh.size()<400)fresh.push_back({c,a.w,a.h});p->at=++serial;caught++;bytes+=p->b.size();most=std::max(most,bytes);all[a.t]=p;room();}}
static void guarded(const Held& a){__try{keep(a);}__except(EXCEPTION_EXECUTE_HANDLER){wanted=false;Log("people's pictures: fault, off");}}
static void given(IDirect3DTexture9* t,UINT lv){if(!wanted||lv)return;Held a={};{std::lock_guard<std::mutex> l(gate);for(auto& h:held)if(h.t==t){a=h;h={};break;}}if(a.bits)guarded(a);}
static void moved(const void* a,const void* b){if(!wanted||!a||!b||a==b)return;std::lock_guard<std::mutex> l(gate);auto i=all.find(a);if(i==all.end()){forget(b);return;}auto p=i->second;forget(b);all.erase(a);all[b]=p;sent++;}      // the number goes along, the copy is thrown away
static std::shared_ptr<Pic> find(const void* t){if(!wanted)return nullptr;std::lock_guard<std::mutex> l(gate);auto i=all.find(t);if(i==all.end())return nullptr;return i->second;}
static bool copy(Pic& p,std::vector<BYTE>& o){std::lock_guard<std::mutex> l(gate);asked++;if(p.b.empty()){missed++;return false;}o=p.b;p.used=true;return true;}
static void report(){static DWORD told=0;if(!wanted||GetTickCount()-told<20000)return;told=GetTickCount();std::lock_guard<std::mutex> l(gate);Log("people's pictures: %ld caught, %ld sent to the card, %zu there, %.1f MB kept (at most %.1f), %ld taken, %ld asked for too late, %ld thrown away unused",caught,sent,all.size(),bytes/1048576.,most/1048576.,asked,missed,gone);}
}
