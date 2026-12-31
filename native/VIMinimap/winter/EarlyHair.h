// Hair is read before anybody is seen. Whose head wore which hairs goes into VIWinter\heads\early.txt (check number and size of the picture of the face, name of the head, name of the hairs), and when the game
// loads that picture again it is about to need this person. PeoplePics.h tells which pictures came in; NpcLive.h (without RTX) and NpcRtx.h (with it) ask for the hairs. At most two heads of hair wait like this at a
// time; what nobody wears for two minutes is put away as always.
#pragma once
#include "PeoplePics.h"
namespace EarlyHair {
struct Row{DWORD crc;UINT w,h;uint64_t first,hk;};static std::vector<Row> rows;static bool known=false;static const char* const file="VIWinter\\heads\\early.txt";
static void open(){if(known)return;known=true;PeoplePics::tell=true;FILE* f=fopen(file,"r");if(!f)return;Row r;unsigned long c;unsigned long long a,b;while(rows.size()<4000&&fscanf(f,"%lx %u %u %llx %llx",&c,&r.w,&r.h,&a,&b)==5){r.crc=c;r.first=a;r.hk=b;rows.push_back(r);}fclose(f);Log("hair: that of %zu people is read as soon as the game loads their faces",rows.size());}
static void note(DWORD crc,UINT w,UINT h,uint64_t first,uint64_t hk){open();for(auto& r:rows)if(r.crc==crc&&r.w==w&&r.h==h&&r.hk==hk)return;rows.push_back({crc,w,h,first,hk});Log("hair: noted for next time: %08lx %u %u %016llx %016llx",(unsigned long)crc,w,h,(unsigned long long)first,(unsigned long long)hk);
 if(FILE* f=fopen(file,"a")){fprintf(f,"%08lx %u %u %016llx %016llx\n",(unsigned long)crc,w,h,(unsigned long long)first,(unsigned long long)hk);fclose(f);}}
// once a frame. idle: heads of hair that are there or on their way and that nobody has worn yet; ask(hk, first): true = is being read now
template<class F> static void tick(int idle,F ask){open();std::vector<PeoplePics::Row> in;{std::lock_guard<std::mutex> l(PeoplePics::gate);in.swap(PeoplePics::fresh);}if(rows.empty())return;
 for(auto& p:in)for(auto& r:rows)if(r.crc==p.crc&&r.w==p.w&&r.h==p.h&&idle<2&&ask(r.hk,r.first)){idle++;Log("hair: %016llx is read, the game has loaded the face",(unsigned long long)r.hk);}}
}
