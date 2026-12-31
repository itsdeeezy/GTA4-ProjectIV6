#pragma once
// Clothes, everything in four calls. The same four in the lab, in FusionFix and under Remix.
//   Cloth q; begin(q,...)      right after the game's colour and normal picture are unpacked: takes the painted light and what is painted on out of them
//   finish(q,big,rel,mask,sp)  after NpcPic::colour, relief and mask, before packing: seams, stitches, stuff of the sewn-on parts. rel comes back at the size of big
//   how(q,h,near_)             before NpcShape::make: round lips at the edges, small triangles only where something bends
//   sew(q,mesh,L,near_)        after NpcShape::make: buttons, belts, buckles as bodies
// Not for heads. If begin() says false nothing has been touched and the old way goes on. sewn() true: NpcButton must not add its buttons as well.
#include "NpcPart.h"
namespace NpcDress {
static bool wanted=true;      // off: begin() says no and everything goes the old way
using NpcPic::Pic;using NpcPic::Rect;using NpcShape::Layout;
struct Cloth{bool on=false;NpcCloth::Geo geo;const std::vector<NpcPart::Item>* items=nullptr;std::vector<NpcPart::Spot> spots;std::vector<uint8_t> still;std::vector<Rect> rc;int a=0,b=0;float took=0;bool sewn()const{return on&&items;}};
static void load(const char* parts){NpcPart::load(parts);}      // VIWinter\parts.bin; without it seams and edges still work
// c may be empty (the shape only needs the normal picture): then the folds that are only painted stay out of the mesh
static bool begin(Cloth& q,const uint8_t* v,uint32_t nv,const Layout& L,const uint16_t* ix,uint32_t ni,const std::vector<Rect>& rc,int a,int b,uint64_t key,Pic& c,Pic& n){
 q=Cloth();if(!wanted)return false;const int W=c.w?c.w:n.w,H=c.w?c.h:n.h;if(!n.w||W<64||H<64||NpcCloth::style[a].calm<=0&&NpcCloth::style[b].calm<=0||!q.geo.make(v,nv,L,ix,ni,W,H))return false;q.on=true;q.rc=rc;q.a=a;q.b=b;q.items=NpcPart::of(key);NpcPic::even(n);
 std::vector<uint8_t> gone;if(q.items)NpcPart::holes(*q.items,q.geo,W,H,gone);if(c.w)NpcPart::beyond(c,q.geo,gone);if(!gone.empty()){if(c.w)NpcPart::heal(c,q.geo,gone);if(n.w==W&&n.h==H)NpcPart::heal(n,q.geo,gone);}if(q.items)q.spots=NpcPart::spots(q.geo,*q.items);
 if(n.w==W&&n.h==H){NpcCloth::folds(n,q.geo,rc,a,b);if(q.items){NpcPart::still(*q.items,q.geo,W,H,q.still);NpcPart::gather(*q.items,q.geo,n);}}if(c.w)q.took=NpcCloth::light(c,n,q.geo,rc,a,b);return true;}
static void finish(Cloth& q,Pic& big,Pic& rel,Pic& mask,Pic& spec){if(!q.on)return;
 // the shade in folds that NpcPic::mask guesses from the relief: the colour and the mesh carry it now, a quarter is enough
 for(int y=0;y<mask.h;y++)for(int x=0;x<mask.w;x++)if(NpcCloth::style[NpcCloth::kindAt(q.rc,q.a,q.b,(x+.5f)/mask.w,(y+.5f)/mask.h)].calm>0){uint8_t& a=mask.p[(size_t(y)*mask.w+x)*4+3];a=uint8_t(230+(int(a)-230)/4);}
NpcCloth::finish(big,rel,q.geo,q.rc,q.a,q.b,[&](NpcCloth::Geo::Near& o){if(q.items)NpcPart::edges(*q.items,q.geo,o,24.f);});if(q.items){NpcPart::contact(*q.items,q.geo,big);NpcPart::paint(q.spots,big,rel,mask,spec);}}
static void how(const Cloth& q,NpcShape::How& h,bool near_){if(!q.on)return;h.rims=&q.geo.rims;h.still=q.still.empty()?nullptr:&q.still;h.round=.0032f;h.rows=near_?2:1;h.adapt=near_?.0012f:.006f;h.level=near_?3:1;h.hold=0;h.soft=NPC_KNOB("soft",.020f);h.flat=.022f;h.relief=NPC_KNOB("relief",1.f);h.deep=.012f;}
static int sew(const Cloth& q,NpcShape::Mesh& m,const Layout& L,bool near_){return q.sewn()?NpcPart::add(m,L,*q.items,q.geo,near_):0;}
}
