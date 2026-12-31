// 1.2.0.59. A38DCE passes the finished deformation map to A36EF0 before
// A39275 unmaps it. A3C645 passes the neutral map after a repair. Never keep
// the game's pointer, request a mapping, or wait for another thread.
namespace RxDents {
using Dents::Table;
struct Slot {
 BYTE* owner=nullptr;
 int handle=0;
 Table pending;
 bool dirty=false;std::atomic<bool> discard{false};
};
static Slot slots[16];
static std::mutex gate,writer;
static std::atomic<bool> active{false},fault{false};
static BYTE* owner(int k){return *(BYTE**)VA(0x12E1EE0+48*k);}
static void capture(BYTE* self,const float* data,bool reset){
 const int k=*(int*)(self+0x84);
 if(unsigned(k)>=16||owner(k)!=self)return;
 Slot& s=slots[k];
 std::unique_lock<std::mutex> lock(writer,std::try_to_lock);if(!lock){s.discard=true;return;}
 if(s.discard.exchange(false)||reset||s.owner!=self){s.handle=0;s.owner=nullptr;s.dirty=true;}
 if(reset||!data)return;
 // Inverse of the pool lookup at 499D20, including the generation byte.
 BYTE* pool=*(BYTE**)VA(0x12E22A4);if(!pool)return;
 const UINT stride=*(UINT*)(pool+12),count=*(UINT*)(pool+8);
 const UINT offset=UINT(uintptr_t(self)-0x10E0-*(uintptr_t*)pool);
 if(!stride||count>4096||offset%stride||offset/stride>=count)return;
 const UINT i=offset/stride,flag=(*(BYTE**)(pool+4))[i];
 const float inv=*(float*)(self+0x8C); // A3C527: length * inverse radius
 if(flag>=128||!(inv>.05f&&inv<2.f))return;
 const int id=int(i*256+flag);
 // The writer may run many times in one crash. Keep the last complete
 // image in the existing slot, rate-limit publication instead of capture.
 memcpy(s.pending.raw.data(),data,65536);
 s.pending.R=1.f/inv;s.handle=id;s.owner=self;s.dirty=true;
}
typedef void(__fastcall* Finish_t)(BYTE*,void*,const float*);
static Finish_t finishMap=nullptr;
static void __fastcall finished(BYTE* self,void* edx,const float* data){
 if(active&&stamp&&!dead&&T_off<.5f&&GetTickCount()-stamp<2500){
  __try{capture(self,data,_ReturnAddress()==(void*)VA(0xA3C64A));}
  __except(EXCEPTION_EXECUTE_HANDLER){active=false;fault=true;}
 }
 finishMap(self,edx,data);
}
// Update thread. A3AD40 also drops a slot on eviction, without a repair.
static void expire(){
 std::unique_lock<std::mutex> lock(writer,std::try_to_lock);if(!lock)return;
 for(int k=0;k<16;k++){Slot& s=slots[k];if(s.handle&&s.owner!=owner(k)){s.handle=0;s.owner=nullptr;s.dirty=true;}}
}
struct View{int id=0;std::shared_ptr<const Table> table;};
static View view[16]; // render thread writes under gate, script reads under gate
static bool installed=false;
// S8b4, once while the game starts, never later: with Remix, winter on and both switches of VIWinter.ini on. Checked in our exe: A36EF0 takes this + one argument
// and cleans it up itself (ret 4), A38DCE and A3C645 are its only callers, both test the locked pointer first, and the repair writes 0x4000 floats to the same lock.
static void arm(){
 const std::string ini=g_dir+"..\\VIWinter\\VIWinter.ini";
 if(!IsRemix()||!g_exeOk||g_safety.safeMode||!GetPrivateProfileIntA("Winter","Enabled",0,ini.c_str())||!GetPrivateProfileIntA("Winter","RtxSnowDents",1,ini.c_str())||!GetPrivateProfileIntA("Winter","SnowDents",1,ini.c_str()))return;
 for(auto& s:slots)s.pending.raw.resize(16384);
 const BYTE sig[]={0x53,0x8B,0xDC,0x83,0xEC,0x08,0x83,0xE4,0xF0};
 installed=Site::hook(0xA36EF0,sig,sizeof sig,(void*)&finished,(void**)&finishMap,"RTX snow dents","Winter falls back to hard hits",false);
 Log("RTX snow dents: writer %s",installed?"ready":"unavailable");
}
static void begin(){
 if(fault||T_rxdents<.5f||Dents::T_dents<.5f||!part(4)||T_carcoat<.5f||!g_exeOk||g_safety.safeMode){
  active=false;return;
 }
 if(!installed)return;
 std::unique_lock<std::mutex> lock(gate,std::try_to_lock);if(!lock)return;
 std::unique_lock<std::mutex> pending(writer,std::try_to_lock);if(!pending)return;
 static DWORD times[4];static UINT cursor=0,next=0;
 if(!active){for(auto& s:slots)s.discard=true;cursor=0;active=true;}
 // Always retire every reset and eviction first, even during a pile-up.
 for(UINT k=0;k<16;k++){
  Slot& s=slots[k];
  if(s.discard&&s.discard.exchange(false)){s.handle=0;s.dirty=true;}
  if(s.dirty&&s.handle!=view[k].id)view[k]={};
  if(!s.handle)s.dirty=false;
 }
 const DWORD now=GetTickCount();
 for(UINT i=0;i<16;i++){
  const UINT k=(next+i)%16;
  Slot& s=slots[k];if(!s.dirty)continue;
  View& v=view[k];
  DWORD& last=times[cursor%4];
  if(cursor>=4&&now-last<1000)continue;
  s.dirty=false;
  if(v.table&&v.table->R==s.pending.R&&!memcmp(v.table->raw.data(),s.pending.raw.data(),65536))continue;
  // Swap with preallocated storage. Do not hold the writer during the
  // validation scan, allocation of the immutable copy or logging.
  static Table snapshot;
  if(snapshot.raw.empty())snapshot.raw.resize(16384);
  snapshot.raw.swap(s.pending.raw);snapshot.R=s.pending.R;
  last=now;cursor++;next=(k+1)%16;
  v={};v.id=s.handle;pending.unlock();
  float peak=0;bool valid=true;
  for(float x:snapshot.raw){
   if(!(x>=0&&x<16777216.f)){valid=false;break;}
   if(x!=8421504.f){const P d=Table::whole(x);peak=std::max(peak,d.dot(d));}
  }
  if(!valid||peak==0){v={};return;}
  static UINT serial=0x80000000u;snapshot.serial=++serial;snapshot.most=.5f*sqrtf(peak);
  v.table=std::make_shared<Table>(snapshot);
  lock.unlock();
  static int said=0;if(said++<24)Log("RTX snow dents: car %d slot %d shape %u radius %.2f peak %.1f cm",v.id,k,serial,v.table->R,100*v.table->most);
  return; // at most one new shape per frame
 }
}
// Script uses a scalar. The .NET native bridge never copies the scratch
// Vector3 out of the call context. -1 means no map, -2 means try later.
extern "C" __declspec(dllexport) float __cdecl IV6Dent(int id,float x,float y,float z){
 if(!active||!id)return -1;
 std::unique_lock<std::mutex> lock(gate,std::try_to_lock);if(!lock)return -2;
 for(const auto& v:view)if(v.id==id&&v.table)return x==0&&y==0&&z==0?0.f:v.table->at({x,y,z}).len();
 return -1;
}
static void get(int id,P o,std::shared_ptr<const Table>& out){
 if(!active){if(out&&(out->serial&0x80000000u))out.reset();Dents::of(o,out);return;}
 for(const auto& v:view)if(v.id==id&&v.table){out=v.table;return;}
 out.reset();
}
}
