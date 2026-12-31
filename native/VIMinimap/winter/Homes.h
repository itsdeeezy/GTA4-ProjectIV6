// What each building is, and what the hour does to its windows. RealWindows\homes.bin (tools/rooms/homes.py) says for every wall of the map with windows what the building was meant to be,
// above and at street level. From that follow the rooms a window may show, the curtains, and how many of the lit windows have a lamp on at this hour. Plain numbers for the wall shader (c109-c115).
#pragma once
#include <unordered_map>
namespace RealWindows{namespace Homes{
enum{POOR,MIDDLE,RICH,PROJECT,HOUSE,BROWNSTONE,HOTEL,HOSPITAL,OFFICE_OLD,OFFICE_NEW,PUBLIC,STORE,GARAGE,HALL,STAIRS,CELLAR,SHOP,POLICE,POLICE_FRONT,POLICE_BACK,HOSPITAL_FRONT,FIRE,BANK,SCHOOL,CHURCH,STATION,COURT,MUSEUM,THEATRE,PRISON,FACTORY,PLACES};   // agents/rooms/KINDS.md; the files hold five bits: 31 kinds and no more
// rooms: 0 living room 1 kitchen 2 bedroom 3 study 4 office 5 loft, +16 the other way round. The eight curtains go with them, two to a room, in an order where no window repeats the one beside, above or below it
// (every second one is bare). Curtains: 0-2 heavy, 3-5 net, 6-8 venetian, 9-11 roller, 12-14 shutters (open, half, closed each), 15 plants on the sill, -1 nothing
struct Kind{float room[4],curtain[8];int sort;};      // sort 0 room and curtain, 2 glass nobody cleans, no furniture
static const Kind kinds[PLACES]={             // at most one curtain in eight is shut, two or three hang half open; one room after the other differs (a wide pane goes through them in this order)
 {{1,0,2,17},{-1,10,-1,3,-1,1,9,8},0},{{0,1,2,16},{-1,0,-1,4,-1,10,6,2},0},{{5,0,2,21},{-1,0,-1,13,-1,3,1,5},0},{{1,0,2,17},{-1,10,-1,4,-1,9,-1,8},0},{{0,1,2,16},{-1,12,-1,4,15,0,-1,10},0},{{0,2,1,16},{-1,13,-1,0,-1,4,12,2},0},
 {{2,18,2,18},{0,1,3,2,4,13,-1,1},0},{{4,3,20,19},{-1,7,-1,8,6,7,-1,10},0},{{3,4,19,20},{-1,7,-1,6,-1,8,10,-1},0},{{4,3,20,19},{-1,6,-1,7,-1,8,-1,10},0},{{3,4,19,20},{-1,7,-1,10,-1,6,-1,8},0},
 {{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},
 // police: venetian blinds, never a home curtain; street level bare or a blind; cells bare. Hospital street level, fire station, bank hall, school, church, station, court, museum, theatre, prison, factory
 {{4,3,20,19},{-1,6,-1,7,-1,6,8,-1},0},{{4,3,20,19},{-1,6,-1,-1,7,-1,-1,6},0},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,3,20,19},{-1,6,-1,-1,7,-1,10,-1},0},{{4,3,20,19},{-1,10,-1,9,-1,6,-1,10},0},{{4,4,20,20},{-1,-1,-1,-1,-1,-1,-1,-1},0},
 {{4,3,20,19},{-1,9,-1,10,-1,9,-1,6},0},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{3,4,19,20},{-1,7,-1,10,-1,6,-1,8},0},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2},{{4,4,4,4},{-1,-1,-1,-1,-1,-1,-1,-1},2}};
// share of the lit windows with a lamp on now | up to where it is the ceiling lamp, up to where a table lamp (the rest: only the television) | ceiling lights by day
static void hours(int p,float h,float* o){
 auto up=[&](float a,float b){return std::min(1.f,std::max(0.f,(h-a)/(b-a)));};const bool eve=h>12;const bool home=p<=HOTEL;o[0]=1;o[1]=1;o[2]=1;o[3]=0;
 if(home){const float late=eve?up(23.5f,24):1,deep=eve?0:up(0,1.5f);                                     // one by one from 17:00, one by one to bed from 23:30 to 1:30, a few up again from 6
  o[0]=eve?up(17,20.5f)*(1-.25f*late):.75f-.55f*deep+.15f*up(6,7);o[1]=.60f-.30f*std::max(late*.5f,deep);o[2]=.85f-.20f*std::max(late*.5f,deep);if(!eve&&h>5.5f){o[1]=.8f;o[2]=.95f;}return;}
 if(p==OFFICE_OLD||p==OFFICE_NEW||p==HOSPITAL||p==PUBLIC){o[1]=.93f;o[3]=.9f*up(7,9)*(1-up(17,19.5f));if(p==HOSPITAL)o[3]=.8f;return;}
 if(p==POLICE||p==POLICE_FRONT||p==POLICE_BACK||p==HOSPITAL_FRONT){o[1]=p==POLICE?.86f:.97f;o[3]=.85f;return;}                                  // these never sleep: the tubes burn day and night
 if(p==FIRE){const float deep=eve?up(23,24):1-up(5.5f,7);o[1]=.80f-.45f*deep;o[3]=.55f;return;}                                                     // the watch room stays lit, the men sleep
 if(p==BANK||p==SCHOOL||p==COURT){o[0]=eve?1-.55f*up(19,22):.45f+.55f*up(6,8);o[1]=.93f;o[3]=.9f*up(7,9)*(1-up(17,19.5f));return;}
 if(p==STORE||p==GARAGE||p==CELLAR||p==FACTORY||p==CHURCH||p==MUSEUM||p==THEATRE){o[0]=.25f;return;}
 if(p==STATION||p==PRISON){o[3]=.6f;return;}
 if(p==HALL||p==STAIRS)o[3]=.35f;}
#pragma pack(push,1)
struct Wall{float x,y,z;WORD pic;BYTE up,low;float split;};
#pragma pack(pop)
static_assert(sizeof(Wall)==20,"");
static std::unordered_map<unsigned long long,Wall> walls;static unsigned count=0;
static unsigned long long key(const float* p,int pic){auto q=[](float v,int m){return (unsigned long long)(unsigned(int(floorf(v*2+.5f)))&m);};return q(p[0],0x3fff)<<34|q(p[1],0x3fff)<<20|q(p[2],0xfff)<<8^(unsigned long long)pic*0x9E3779B1ull<<13;}
static bool load(const std::string& path){FILE* f=fopen(path.c_str(),"rb");if(!f)return false;DWORD h[2]={};bool ok=fread(h,4,2,f)==2&&h[0]==0x314D4F48&&h[1]<200000;if(ok){std::vector<Wall> w(h[1]);ok=fread(w.data(),sizeof(Wall),h[1],f)==h[1];if(ok){walls.reserve(h[1]*2);for(auto& e:w)walls[key(&e.x,e.pic)]=e;count=h[1];}}fclose(f);return ok;}
static Wall find(const float* at,int pic,int kind){auto w=walls.find(key(at,pic));if(w!=walls.end())return w->second;Wall o={at[0],at[1],at[2],WORD(pic),BYTE(kind==1?OFFICE_NEW:MIDDLE),BYTE(kind==1?OFFICE_NEW:MIDDLE),-1e6f};return o;}
// T: the block's number and which way round (c108 when no shop), C: c109-c115
static void numbers(const Wall& w,int bx,int by,float hour,DWORD ms,float* T,float* C){
 const unsigned h=(unsigned(bx)*73856093u^unsigned(by)*19349663u)*2654435761u>>8;T[0]=float(h%997)/997.f;T[1]=h&4096?1.f:-1.f;T[2]=T[3]=0;const int turn=int(h>>16&3)*2;const Kind &a=kinds[w.up<PLACES?w.up:MIDDLE],&b=kinds[w.low<PLACES?w.low:MIDDLE];
 memcpy(C,a.room,16);memcpy(C+4,b.room,16);C[8]=w.split;C[9]=float(a.sort);C[10]=float(b.sort);
 const unsigned s=ms/170*2654435761u;C[11]=.62f+.5f*float(s>>20)/4096.f*(ms/1500*2654435761u>>31?1.f:.45f);                                        // television: cuts and moving pictures
 hours(w.up,hour,C+12);hours(w.low,hour,C+16);for(int i=0;i<8;i++)C[20+i]=a.curtain[(i+turn)%8];}
}}
