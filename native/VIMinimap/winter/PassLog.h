// Render thread. One result per Present, even with several BeginScene or HUD calls.
// A disabled effect is not a lost frame. Reasons can overlap within one frame.
namespace PassLog {
static float probe=0,guard=1;
enum Reason { Missing, Packet, View, Depth, State, Lamp, StormPass, Haze, Remix, Lights, Count };
static LONG id=-1;
static bool expected=false,entered=false;
static unsigned reasons=0;
struct Totals {
 unsigned frames,skips,why[Count],haze,aux,repaired,checks,dim,miss;
 LONG lastDim;
};
static Totals sum={};
static void fail(Reason r){reasons|=1u<<r;}
static void next(){
 if(id==g_presents)return;
 if(expected){
  if(!entered&&!reasons)fail(Missing);
  ++sum.frames;
  if(reasons){
   ++sum.skips;
   for(int j=0;j<Count;j++)sum.why[j]+=(reasons>>j)&1;
  }
 }
 static DWORD last=0;
 const DWORD now=GetTickCount();
 if(!last)last=now;
 // A player gets one line a minute, and only when frames were lost; a test run gets all of it.
 static const bool qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;
 if(sum.frames&&now-last>=(qa?5000u:60000u)){
  const auto& n=sum.why;
  if(qa||sum.skips)Log("winter passes through %ld: skipped %u/%u missing %u packet %u view %u depth %u state %u lampMap %u storm %u haze %u remix %u lights %u; haze draws %u extra targets %u repaired %u; game dim %u/%u last %ld unread %u",
      id,sum.skips,sum.frames,n[Missing],n[Packet],n[View],n[Depth],n[State],n[Lamp],n[StormPass],n[Haze],n[Remix],n[Lights],sum.haze,sum.aux,sum.repaired,sum.dim,sum.checks,sum.lastDim,sum.miss);
  sum={};last=now;
 }
 id=g_presents;reasons=0;entered=false;
 const DWORD updated=stamp;
 expected=updated&&!dead&&!g_pauseUp&&T_off<.5f&&now-updated<2500;
 if(expected&&now-updated>450)fail(Packet);
}
}
