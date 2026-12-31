// Which room is behind which window, how it stands in the house, which lamps burn at which hour, which curtain hangs there. The ONE place for it: the FusionFix renderer (RoomMesh.h) and
// the RTX renderer ask the same functions and so show the same room. No Direct3D, no Remix in here. How to use it: agents/rooms/INTERFACE.md.
// Data: RealWindows\places.bin (every window of the map, tools/rooms/winlist.py + homes.py) and RealWindows\rooms.txt (which rooms a kind of building has, tools/rooms/packmesh.py).
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <array>
#include <algorithm>
#include "Homes.h"
namespace RealWindows{namespace Rooms{
#pragma pack(push,1)
struct Place{float x,y,z;short ang;unsigned short w,h;BYTE kind,fl;unsigned short pic,block,mu,mv;short u,v,ix,iz;};static_assert(sizeof(Place)==36,"");
// x y z middle of the glass in the world; ang direction out of the house (pi/32767); w h centimetres; kind & 7: 0 flat 1 office 2 shop 3 goods, kind >> 3: what the building is (Homes.h) + 1;
// fl 1 lit piece alone, 2 lit at night, 4 the face shows its picture at another scale than the rest of the city: nothing of ours there, 8 picture runs to the left, 16 legacy section, fl >> 5 how much is decorated 0-3; ix: set by join(), number + 1 of the whole window this pane is a part of, 0 = it is one by itself
#pragma pack(pop)
// whole-number dice, the same as in the wall shader
struct Dice{int s;float operator()(int k)const{const int a=(s+k*131)%1021;return float((a*a+7*a+3)%1021)/1021;}};
static int seedOf(double x,double y,double z){auto m=[](double v,int n){const int i=int(floor(v))%n;return i<0?i+n:i;};return (m(x,64)+64*m(y,64)+4096*m(z,32))%1021;}
// ---- the rooms there are, and which kind of building has which
struct Room{std::string name;std::vector<short> also;float W,D,H,sill;int far_,with_=-1,right_=-1,same=-1;bool text=false;float wall[7]={.68f,.66f,.62f,.25f,.35f,.1f,.05f},glow[2]={1,1};};              // far_: its number in the far sheet, -1 none. with_: number of a second mesh that always stands in this room (its Christmas things), drawn with the same numbers. also: more meshes this room is made of (a shop with all its goods), it shows only when all of them are read. text: there is lettering in it, it never stands the other way round. glow: its small lamps and its television, 0 it has none, else how strong. wall: its walls, root of the colour, then the light on them by day, main, small and extra lamps
struct Use{std::vector<short> up,low,high;};                                         // number of the room, or -1 - number: the other way round. low: at street level; high: behind a window taller than 2.9 m (the lobby of a big house)
static std::vector<Room> rooms;static Use uses[40];static int curtainsOf[40];
struct Kit{std::vector<short> one,bay,tall;short end=-1,endTall=-1;};static Kit kits[20];      // for a planned room (below), by its use: whole rooms, or pieces of 5 m that stand side by side (tall: for a room two storeys high) and what stands at the ends
static int number(const char* n){for(size_t i=0;i<rooms.size();i++)if(rooms[i].name==n)return int(i);return -1;}
static bool readRooms(const std::string& path){
 rooms.clear();for(auto& u:uses)u=Use{};for(auto& k:kits)k=Kit{};FILE* f=fopen(path.c_str(),"r");if(!f)return false;char b[1024];
 while(fgets(b,sizeof b,f)){char* c=nullptr;char* w=strtok_s(b," \t\r\n",&c);if(!w||*w=='#')continue;
  if(!strcmp(w,"room")){Room r={};char* n=strtok_s(nullptr," \t\r\n",&c);if(!n)continue;r.name=n;float v[6]={0,0,0,0,-1,0};for(float& x:v)if(char* t=strtok_s(nullptr," \t\r\n",&c))x=float(atof(t));r.W=v[0];r.D=v[1];r.H=v[2];r.sill=v[3];r.far_=int(v[4]);r.text=v[5]>0;if(r.W>1&&r.H>1)rooms.push_back(r);}
  else if(!strcmp(w,"plan")){char *n=strtok_s(nullptr," \t\r\n",&c),*l=strtok_s(nullptr," \t\r\n",&c);if(!n||!l)continue;const int p=atoi(n);if(p<0||p>=20)continue;Kit& k=kits[p];const bool tall=*l=='t';auto& list=tall?k.tall:*l=='b'?k.bay:k.one;bool end=false;while(char* t=strtok_s(nullptr," \t\r\n",&c)){if(!strcmp(t,"end")){end=true;continue;}const bool o=*t=='-';const int m=number(t+o);if(m<0)continue;if(end)(tall?k.endTall:k.end)=short(m);else list.push_back(short(o?-1-m:m));}}
  else if(!strcmp(w,"glow")){char* n=strtok_s(nullptr," \t\r\n",&c);const int a=n?number(n):-1;if(a>=0)for(float& x:rooms[a].glow)if(char* t=strtok_s(nullptr," \t\r\n",&c))x=float(atof(t));}
  else if(!strcmp(w,"wall")){char* n=strtok_s(nullptr," \t\r\n",&c);const int a=n?number(n):-1;if(a>=0)for(float& x:rooms[a].wall)if(char* t=strtok_s(nullptr," \t\r\n",&c))x=float(atof(t));}
  else if(!strcmp(w,"with")){char *n=strtok_s(nullptr," \t\r\n",&c),*o=strtok_s(nullptr," \t\r\n",&c);const int a=n?number(n):-1,e=o?number(o):-1;if(a>=0&&e>=0)rooms[a].with_=e;}
  else if(!strcmp(w,"endr")||!strcmp(w,"same")){char *n=strtok_s(nullptr," \t\r\n",&c),*o=strtok_s(nullptr," \t\r\n",&c);const int a=n?number(n):-1,e=o?number(o):-1;if(a>=0&&e>=0&&a!=e)(*w=='e'?rooms[a].right_:rooms[a].same)=e;}      // endr END OTHER: at the right end of a row this mesh stands, turned round as END would be, its lettering made for that. same NAME OTHER: NAME has no pictures of its own, it takes those of OTHER
  else if(!strcmp(w,"also")){char* n=strtok_s(nullptr," \t\r\n",&c);const int a=n?number(n):-1;while(char* t=strtok_s(nullptr," \t\r\n",&c)){const int e=number(t);if(a>=0&&e>=0&&e!=a)rooms[a].also.push_back(short(e));}}
  else if(!strcmp(w,"place")){char *n=strtok_s(nullptr," \t\r\n",&c),*l=strtok_s(nullptr," \t\r\n",&c);if(!n||!l)continue;const int p=atoi(n);if(p<0||p>=40)continue;auto& list=*l=='l'?uses[p].low:*l=='h'?uses[p].high:uses[p].up;while(char* t=strtok_s(nullptr," \t\r\n",&c)){const bool o=*t=='-';const int k=number(t+o);if(k>=0)list.push_back(short(o?-1-k:k));}}}
 fclose(f);return !rooms.empty();}
// ---- one room behind one window, or behind one part of a wide or high one
// Buildings that never sleep: the game paints no light behind their windows, but there is somebody in. Their windows are lit whenever the city's are.
static bool awake(int place){using namespace Homes;return place==HOSPITAL||place==HOSPITAL_FRONT||place==POLICE||place==POLICE_FRONT||place==POLICE_BACK||place==FIRE||place==STATION;}
// The game lights about one window in five of a house of flats. More people are at home in winter: some of the others are lit too, the same ones every evening.
static bool athome(int place,const Dice& d){using namespace Homes;return place>=POOR&&place<=HOTEL&&d(47)<.30f;}
enum{ROOM,OBSCURE,GOODS,NOROOM};                                                 // OBSCURE: stairs, halls, stores have wired glass nobody sees through; GOODS: a shop front keeps what its picture shows; NOROOM: no finished room for this kind of building yet
struct Opening{
 int what,room;                                                                 // room: number in rooms[]
 double at[3];                                                                  // world place of the room's origin: floor level, in the glass plane, middle of the room
 float right[2],in[2];                                                          // world directions (level) of the room's x and y. z is up. right turns round when the room stands the other way round: the triangles are mirrored then
 float x0,x1,z0,z1;                                                             // the opening this room fills, in room metres, at y = 0
 float cx0,cx1,cz0,cz1;                                                         // the same for the whole window, when this is one pane of several: the curtain hangs over all of it
 float lift;                                                                    // higher house, higher ceiling: what lies above 2.05 m goes up by lift * (z - 2.05) / (H - 2.05). Nothing else is ever stretched
 float light[4];                                                                // day, main lamp, small lamp, extra (television, signs): how strong each light pass of the room is
 float hue[3];                                                                  // colour of the main lamp. small lamp: 1.34 .88 .46, extra: .50 .74 1.25
 int curtain;bool curtainTurned;float dye[3];                                   // 0-15 in the order of curtains.json, -1 none; colour for the heavy ones (0-2)
 int seed;bool lit;};
static const float HUE_SMALL[3]={1.34f,.88f,.46f},HUE_EXTRA[3]={.50f,.74f,1.25f},LIFT_FROM=2.05f;enum{MOST_OPENINGS=24};
struct Hour{float hour,night;bool lit;DWORD ms;float lamp;};                    // hour 0-24, night 0-1, lit: the game shows its lit windows now, clock for the television, strength of lamps (.30 for FusionFix)
// Panes that are one window: upper and lower sash, a transom over it, the parts of a triple window, the lit piece in front of a wall's own glass. Same wall, less than .6 m of frame between them (.35 m beside each other),
// together no higher than a storey and no wider than a room. They look into ONE room: same floor, same lamp, one curtain over all of them.
struct Whole{float c[3],W,H;BYTE kind,lit;unsigned short block;};static std::vector<Whole> wholes;static const float STOREY=3.4f,BREADTH=4.6f;
struct Frame{double c[3],id[3];float out[2],u[2],W,H,allW,allH;BYTE kind;bool lit;unsigned short block;Dice dice;int code;};      // one pane: middle, middle of the whole window, direction out, to the right seen from the street, size, size of the whole. code 1-125: how the wall shader knows the pane again (it gets 125 more when there is light in the room)
static Frame frameOf(const Place& p){
 Frame k;k.c[0]=p.x;k.c[1]=p.y;k.c[2]=p.z;const double g=p.ang/32767.*3.14159265358979;k.out[0]=float(cos(g));k.out[1]=float(sin(g));const float s=p.fl&8?-1.f:1.f;k.u[0]=-k.out[1]*s;k.u[1]=k.out[0]*s;k.W=p.w*.01f;k.H=p.h*.01f;
 for(int i=0;i<3;i++)k.id[i]=k.c[i];k.allW=k.W;k.allH=k.H;k.kind=p.kind;k.lit=(p.fl&3)!=0;k.block=p.block;const unsigned q=(unsigned short)p.ix;
 k.code=seedOf(k.c[0]*1.13+.37,k.c[1]*1.13+.37,k.c[2]*1.13+.37)%125+1;if(q&&q<=wholes.size()){const Whole& w=wholes[q-1];for(int i=0;i<3;i++)k.id[i]=w.c[i];k.allW=w.W;k.allH=w.H;k.kind=w.kind;k.lit=w.lit!=0;k.block=w.block;}
 k.dice.s=seedOf(k.id[0]*1.13+.37,k.id[1]*1.13+.37,k.id[2]*1.13+.37);return k;}
static std::vector<short> foot;                                                  // for every block of houses the lowest window of a kind that has other rooms at street level (z in 5 cm steps)
// which lamps burn in a room. d: its dice, bed: when its people go to bed (0-1), hh: Homes::hours. light: day, main, small, extra. true: somebody has a light on
static bool lamps(const Dice& d,float bed,const float hh[4],const Hour& t,bool office,bool isLit,float light[4]){
 const float on0=isLit?std::min(1.f,std::max(0.f,(hh[0]-bed)*300)):0,m=d(42),on=on0*t.lamp*(office?1.25f:1.9f),day=(1-t.night)*(isLit?0.f:1.f);
 light[0]=day+(isLit?0.f:.006f*t.night);light[1]=(m<hh[1]?on*.885f:0.f)+(d(43)<=hh[3]?day*.5f:0.f);light[2]=m>=hh[1]&&m<hh[2]?on*2.2f:0.f;light[3]=0;
 if(m>=hh[2]){const unsigned s=t.ms/170*2654435761u;const float tv=.62f+.5f*float(s>>20)/4096.f*(t.ms/1500*2654435761u>>31?1.f:.45f);const float q=d(44);light[3]=on*(tv+(1.45f-2*tv)*q);}
 return on0>0;}
static const float* hueOf(float te,bool office){static const float HU[6][3]={{.90f,.99f,1.10f},{1.03f,.99f,.90f},{1.14f,.95f,.74f},{1.16f,.96f,.74f},{1.25f,.94f,.60f},{1.36f,.90f,.47f}};return HU[office?(te<.42f?0:te<.75f?1:2):te<.6f?3:te<.9f?4:5];}
static const float* dyeOf(float c){static const float DY[4][3]={{.55f,.16f,.13f},{.20f,.27f,.42f},{.33f,.38f,.22f},{.95f,.85f,.68f}};return DY[c<.3f?0:c<.5f?1:c<.7f?2:3];}
static int openings(const Place& p,const Frame& k,const Hour& t,Opening out[MOST_OPENINGS]){
 const int place=(k.kind>>3)-1,kind=p.kind&7;const int pl=place<0?(kind==1?int(Homes::OFFICE_NEW):int(Homes::MIDDLE)):place;Opening& o0=out[0];o0=Opening{};o0.seed=k.dice.s;o0.curtain=-1;o0.lit=false;
 if(kind>2){o0.what=GOODS;return 1;}
 if(pl<Homes::PLACES&&Homes::kinds[pl].sort>1&&uses[pl].up.empty()){o0.what=OBSCURE;return 1;}
 const Use& use=uses[pl];const bool street=!use.low.empty()&&(use.up.empty()||(!foot.empty()&&p.z-foot[k.block]*.05f<2.2f));const auto& list=!use.high.empty()&&k.H>2.9?use.high:street?use.low:use.up;if(list.empty()){o0.what=NOROOM;return 1;}
 // which of the building's rooms: a number that steps along the wall and up the house, so that no two neighbours are alike
 const int bx=int(k.block>>8)-128,by=int(k.block&255)-128;const unsigned h=(unsigned(bx)*73856093u^unsigned(by)*19349663u)*2654435761u>>8;const float T=float(h%997)/997.f,blockWay=h&4096?1.f:-1.f;const int turn8=int(h>>16&3)*2;
 double a=(k.id[0]+k.id[1]*1.4)*.12+k.id[2]*.13+T;a-=floor(a);const int b8=std::min(7,int(a*8)),n=int(list.size());const int first=n==4?b8>>1:std::min(n-1,int(a*n));
 const int cx=std::max(1,int(ceilf(k.allW/4.4f-.05f))),high=int(std::max(2.8f,rooms[list[0]<0?-1-list[0]:list[0]].H*.87f)*100),cz=std::max(1,int(floorf(k.allH*100/(high>390?high:280)+.35f)));      // a lobby or a hall takes a high window whole
 const float w=k.allW/cx,st=k.allH/cz;float hh[4];Homes::hours(pl<Homes::PLACES?pl:int(Homes::PUBLIC),t.hour,hh);int made=0;const bool office=kind==1,isLit=(k.lit||awake(pl)||athome(pl,k.dice))&&t.lit;const double sx=(k.c[0]-k.id[0])*k.u[0]+(k.c[1]-k.id[1])*k.u[1],sz=k.c[2]-k.id[2];      // this pane in the whole window
 const Dice ten={seedOf(k.id[0]*.10+.37,k.id[1]*.10+.37,k.id[2]*.29+.37)};const float* hu=hueOf(ten(9)+(office?0:.36f),office);
 for(int j=0;j<cz;j++)for(int i=0;i<cx&&made<MOST_OPENINGS;i++){Opening& o=out[made];o=Opening{};
  Dice d={(k.dice.s+i*131+j*97)%1021};const int slot=(first+i+j)%n,r0=list[slot];const bool turned=r0<0;o.what=ROOM;o.room=turned?-1-r0:r0;const Room& r=rooms[o.room];o.seed=d.s;
  const float flip=r.text?(k.u[1]*k.out[0]-k.u[0]*k.out[1]>0?1.f:-1.f):(turned?-1.f:1.f)*blockWay,mid=((i+.5f)/cx-.5f)*k.allW,bottom=-k.allH*.5f+j*st,tall=std::min(st-(cz>1?.26f:0.f),r.H+1.45f-.28f);
  // the floor: a low window has its usual sill, a tall one reaches down to a hand above the floor
  const float sill=std::max(.10f,std::min(r.sill,2.55f-tall));o.lift=std::max(0.f,sill+tall+.18f-r.H);
  const float side=(d(15)-.5f)*std::max(r.W-w-.04f,0.f)*.7f;                      // where along the room's front the window is
  o.right[0]=k.u[0]*flip;o.right[1]=k.u[1]*flip;o.in[0]=-k.out[0];o.in[1]=-k.out[1];o.at[0]=k.id[0]+k.u[0]*mid-o.right[0]*side;o.at[1]=k.id[1]+k.u[1]*mid-o.right[1]*side;o.at[2]=k.id[2]+bottom-sill;
  o.x0=side-w*.5f;o.x1=side+w*.5f;o.z0=sill;o.z1=sill+tall;if(cx>1){o.x0+=.05f;o.x1-=.05f;}
  o.cx0=o.x0;o.cx1=o.x1;o.cz0=o.z0;o.cz1=o.z1;if(p.ix){const float a=side+float(sx-mid)*flip,b=sill+float(sz-bottom);o.x0=std::max(o.x0,a-k.W*.5f);o.x1=std::min(o.x1,a+k.W*.5f);o.z0=std::max(o.z0,b-k.H*.5f);o.z1=std::min(o.z1,b+k.H*.5f);if(o.x1-o.x0<.02f||o.z1-o.z0<.02f)continue;}
  // lamps: every window has its own moment to go on, and its own lamp
  o.lit=lamps(d,d(41),hh,t,office,isLit,o.light);
  for(int q=0;q<3;q++)o.hue[q]=hu[q];
  const int b=(b8+i*3+j*5)%8;o.curtain=pl<Homes::PLACES&&Homes::kinds[pl].sort==0?int(Homes::kinds[pl].curtain[(b+turn8)%8]):-1;o.curtainTurned=d(5)>.5f;const float* dy=dyeOf(d(6));for(int q=0;q<3;q++)o.dye[q]=o.curtain>=0&&o.curtain<3?dy[q]:1;
  made++;}
 if(!made){o0=Opening{};o0.what=NOROOM;o0.curtain=-1;return 1;}
 return made;}
// ---- every window of the map
static std::vector<BYTE> file_;static Place* place=nullptr;static const DWORD* start_=nullptr;static UINT count=0,nx=0,ny=0;static float X0=0,Y0=0;
static void join(){
 wholes.clear();struct Key{unsigned long long k;UINT i;bool operator<(const Key& o)const{return k<o.k;}};struct Pair{float gap;UINT a,b;};std::vector<Key> key;std::vector<Pair> pair;key.reserve(count);
 auto cell=[](double v,double s){return (unsigned long long)(int(floor(v/s))+4096);};auto of=[](unsigned long long x,unsigned long long y,unsigned long long z){return x<<32|y<<16|z;};
 for(UINT i=0;i<count;i++){Place& p=place[i];p.ix=p.iz=0;if((p.kind&7)<3&&!(p.fl&4))key.push_back({of(cell(p.x,BREADTH),cell(p.y,BREADTH),cell(p.z,STOREY)),i});}std::sort(key.begin(),key.end());
 for(const Key& q:key){const Place& p=place[q.i];const double g0=p.ang/32767.*3.14159265358979;const float co=float(cos(g0)),si=float(sin(g0));const unsigned long long X=q.k>>32,Y=q.k>>16&65535,Z=q.k&65535;
  for(int a=0;a<=1;a++)for(int b=a?-1:0;b<=1;b++){for(auto it=std::lower_bound(key.begin(),key.end(),Key{of(X+a,Y+b,Z-1),0});it!=key.end()&&it->k<=of(X+a,Y+b,Z+1);++it){if(it->i==q.i||(!a&&!b&&it->i<q.i))continue;const Place& s=place[it->i];const float dx=s.x-p.x,dy=s.y-p.y,dz=fabsf(s.z-p.z);if(dz>STOREY||fabsf(dx*co+dy*si)>.15f||(p.kind^s.kind)>>3||p.block!=s.block||std::abs(short(p.ang-s.ang))>900)continue;
    const float g[2]={fabsf(dy*co-dx*si)-(p.w+s.w)*.005f,dz-(p.h+s.h)*.005f};const float w=std::min(p.w,s.w)*.01f,h=std::min(p.h,s.h)*.01f;if((g[1]<.6f&&g[0]<-.5f*w)||(g[0]<.35f&&g[1]<-.5f*h))pair.push_back({std::max(g[0],g[1]),q.i,it->i});}}}
 std::sort(pair.begin(),pair.end(),[](const Pair& a,const Pair& b){return a.gap!=b.gap?a.gap<b.gap:a.a!=b.a?a.a<b.a:a.b<b.b;});
 std::vector<UINT> up(key.size()?count:0);for(UINT i=0;i<up.size();i++)up[i]=i;auto root=[&](UINT i){while(up[i]!=i)i=up[i]=up[up[i]];return i;};struct Box{float u0,u1,z0,z1;BYTE lit;};std::vector<Box> box(up.size());for(UINT i=0;i<up.size();i++){const Place& p=place[i];box[i]={-p.w*.005f,p.w*.005f,-p.h*.005f,p.h*.005f,BYTE((p.fl&3)!=0)};}      // round the root's middle
 for(const Pair& q:pair){const UINT a=root(q.a),b=root(q.b);if(a==b)continue;const Place &p=place[a],&s=place[b];const double g=p.ang/32767.*3.14159265358979;const float u=float(-(s.x-p.x)*sin(g)+(s.y-p.y)*cos(g)),z=s.z-p.z;Box x=box[a];const Box& y=box[b];x.u0=std::min(x.u0,y.u0+u);x.u1=std::max(x.u1,y.u1+u);x.z0=std::min(x.z0,y.z0+z);x.z1=std::max(x.z1,y.z1+z);x.lit|=y.lit;if(x.u1-x.u0>BREADTH||x.z1-x.z0>STOREY)continue;box[a]=x;up[b]=a;}
 std::vector<int> no(up.size(),0);for(UINT i=0;i<up.size();i++){const UINT a=root(i);if(a==i)continue;if(!no[a]&&wholes.size()<65000){const Place& p=place[a];const Box& x=box[a];const double g=p.ang/32767.*3.14159265358979;const float u=(x.u0+x.u1)*.5f;Whole w;w.c[0]=float(p.x-sin(g)*u);w.c[1]=float(p.y+cos(g)*u);w.c[2]=p.z+(x.z0+x.z1)*.5f;w.W=x.u1-x.u0;w.H=x.z1-x.z0;w.kind=p.kind;w.lit=x.lit;w.block=p.block;wholes.push_back(w);no[a]=int(wholes.size());place[a].ix=short((unsigned short)no[a]);}place[i].ix=short((unsigned short)no[a]);}
}
static bool readPlaces(const std::string& path){FILE* f=fopen(path.c_str(),"rb");if(!f)return false;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);file_.resize(n>0?n:0);const bool ok=n>32&&fread(file_.data(),1,n,f)==size_t(n);fclose(f);if(!ok)return false;
 const DWORD* h=(const DWORD*)file_.data();if(h[0]!=0x33365649||h[2]>999||h[3]>999||size_t(n)!=32+4*(size_t(h[2])*h[3]+1)+size_t(h[1])*sizeof(Place))return false;count=h[1];nx=h[2];ny=h[3];memcpy(&X0,&h[4],4);memcpy(&Y0,&h[5],4);start_=h+8;place=(Place*)(start_+size_t(nx)*ny+1);if(start_[size_t(nx)*ny]!=count)return false;
 foot.clear();bool two=false;for(const Use& u:uses)two|=!u.low.empty()&&!u.up.empty();if(two)foot.assign(65536,32767);if(two)for(UINT i=0;i<count;i++){const Place& p=place[i];const int k=(p.kind>>3)-1;if(k>=0&&!uses[k].low.empty()&&p.z>-50&&p.z<1600)foot[p.block]=std::min(foot[p.block],short(p.z*20));}
 join();return true;}
// ---- how far before (plus) or behind the place of a window its glass lies, foremost and hindmost, tenths of a millimetre (tools/rooms/depths.py): only windows with a post or a rail in their middle or panes set back. Without the file: all in one plane
struct Depth{DWORD row;short fore,back;};static std::vector<Depth> depth_;
static void depthOf(const Place& p,float& fore,float& back){const DWORD row=DWORD(&p-place);auto i=std::lower_bound(depth_.begin(),depth_.end(),row,[](const Depth& a,DWORD r){return a.row<r;});if(i!=depth_.end()&&i->row==row){fore=i->fore*1e-4f;back=i->back*1e-4f;}else fore=back=0;}
static DWORD placesSum();static bool readDepths(const std::string& path){depth_.clear();FILE* f=fopen(path.c_str(),"rb");if(!f)return false;DWORD h[4]={};bool ok=fread(h,4,4,f)==4&&h[0]==0x31504544&&h[1]<=count&&h[2]==placesSum();if(ok){depth_.resize(h[1]);ok=fread(depth_.data(),sizeof(Depth),h[1],f)==h[1];}fclose(f);if(!ok)depth_.clear();return ok;}
// ---- the plan of the houses: plan.bin (tools/rooms/plan.py, agents/rooms/PLAN_FORMAT.md). A planned room is a real box in the house and exists once; every window of it looks into it, each from its own place. Without the
// file, or with one of other windows, every window has a room of its own as above.
#pragma pack(push,1)
struct PlanRoom{float x,y,z;short ang;unsigned short w,d,h;BYTE kind,use,style,flags;unsigned short seed,household;DWORD first;unsigned short number,floor_,house,none;};static_assert(sizeof(PlanRoom)==40,"");
struct PlanWindow{DWORD room;short x;BYTE front,no;};static_assert(sizeof(PlanWindow)==8,"");
#pragma pack(pop)
enum{TURNED=1,LEFT_OPEN=2,RIGHT_OPEN=4,SOMEBODY=8,NEVER_SLEEPS=16,TALL=32,GUEST=3,NOT_PLANNED=0xffffffff};
static std::vector<BYTE> planFile;static const PlanRoom* planRoom=nullptr;static const PlanWindow* planWindow=nullptr;static const DWORD* planList=nullptr;static UINT planRooms=0;static bool planOn=true,shopsOn=true;
static DWORD placesSum(){DWORD T[256];for(DWORD i=0;i<256;i++){DWORD c=i;for(int k=0;k<8;k++)c=c&1?0xedb88320u^(c>>1):c>>1;T[i]=c;}DWORD c=~0u;for(UINT i=0;i<count;i++){const BYTE* b=(const BYTE*)&place[i];for(int k=0;k<12;k++)c=T[(c^b[k])&255]^(c>>8);}return ~c;}      // crc32 of x y z of all windows: which places.bin another table belongs to
// own.bin (winlist.py, own_panes): 5,841 windows are made of several parts, each with its own piece of the picture; the picture does not simply run on over such a window. x along the window's right, z up from its middle, slope 1: the picture runs to the right, 2: upwards
struct Part{float x,z;unsigned short w,h,pic,mu,mv;short u,v,slope;DWORD none;};static_assert(sizeof(Part)==28,"");static std::vector<BYTE> partFile;static const DWORD* partHead=nullptr;static const Part* partList=nullptr;static UINT partWindows=0,partFree=0;static const short* partCorner=nullptr;
static bool readParts(const std::string& path){partHead=nullptr;partList=nullptr;partWindows=0;if(!place)return false;FILE* f=fopen(path.c_str(),"rb");if(!f)return false;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);partFile.resize(n>0?n:0);const bool ok=n>16&&fread(partFile.data(),1,n,f)==size_t(n);fclose(f);
 const DWORD* h=(const DWORD*)partFile.data();if(!ok||h[0]!=0x324e574f||h[1]>count||size_t(n)<16+size_t(h[1])*12+size_t(h[2])*28||(size_t(n)-16-size_t(h[1])*12-size_t(h[2])*28)%40||h[3]!=placesSum()){partFile.clear();return false;}
 for(DWORD i=0;i<h[1];i++)if(h[4+i*3]>=count||size_t(h[5+i*3])+h[6+i*3]>h[2]||(i&&h[4+i*3]<=h[1+i*3])){partFile.clear();return false;}partHead=h+4;partList=(const Part*)(h+4+h[1]*3);partWindows=h[1];partCorner=(const short*)(partList+h[2]);partFree=UINT((partFile.size()-16-size_t(h[1])*12-size_t(h[2])*28)/40);return true;}
struct Corner{double at[3];float u,v;};
// the glass of a window as pieces of its wall: f(picture, four corners: below left, below right, above right, above left)
template<class F> static void glassOf(const Place& p,const Frame& k,F f){static const int S[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};Corner q[4];
 auto put=[&](int i,float x,float z,float u,float v){for(int a=0;a<3;a++)q[i].at[a]=k.c[a]+(a<2?k.u[a]*x+k.out[a]*.002:z);q[i].u=u;q[i].v=v;};
 const DWORD row=DWORD(&p-place);UINT a=0,b=partWindows;while(a<b){const UINT m=(a+b)/2;if(partHead[m*3]<row)a=m+1;else b=m;}
 if(a>=partWindows||partHead[a*3]!=row){if(!p.mu||!p.mv)return;const float cu=p.u/16384.f,cv=1-p.v/16384.f,du=k.W*50/p.mu,dv=k.H*50/p.mv;for(int i=0;i<4;i++)put(i,S[i][0]*k.W*.5f,S[i][1]*k.H*.5f,cu+du*S[i][0],cv-dv*S[i][1]);f(p.pic,q);return;}
 const Part* t=partList+partHead[a*3+1];const int n=int(std::min<DWORD>(48,partHead[a*3+2]));struct Box{float x0,x1,z0,z1;}box[48];for(int i=0;i<n;i++)box[i]={t[i].x-t[i].w*.005f,t[i].x+t[i].w*.005f,t[i].z-t[i].h*.005f,t[i].z+t[i].h*.005f};
 // where two parts lie over each other at a post or a rail, they meet in the middle of it
 for(int i=0;i<n;i++)for(int j=0;j<n;j++)if(i!=j&&!((t[i].slope|t[j].slope)&4)){Box &l=box[i],&r=box[j];const float ox=std::min(l.x1,r.x1)-std::max(l.x0,r.x0),oz=std::min(l.z1,r.z1)-std::max(l.z0,r.z0),wx=std::min(l.x1-l.x0,r.x1-r.x0),wz=std::min(l.z1-l.z0,r.z1-r.z0);if(ox<=.001f||oz<=.001f)continue;
   if(ox<.5f*wx&&oz>.5f*wz&&l.x0<r.x0)l.x1=r.x0=(l.x1+r.x0)*.5f;else if(oz<.5f*wz&&ox>.5f*wx&&l.z0<r.z0)l.z1=r.z0=(l.z1+r.z0)*.5f;}
 for(int i=0;i<n;i++){const Part& e=t[i];const Box& o=box[i];
  // the triangles of the wall itself, where its sashes are set back or show another part of the picture
  if(e.slope&4){if(e.none>=partFree)continue;const short* c=partCorner+e.none*20;for(int i=0;i<4;i++,c+=5){for(int a=0;a<3;a++)q[i].at[a]=k.c[a]+(a<2?k.u[a]*c[0]*.002+k.out[a]*(c[1]*.001+.002):c[2]*.002);q[i].u=WORD(c[3])/4096.f;q[i].v=WORD(c[4])/4096.f;}f(e.pic,q);continue;}
  if(!e.mu||!e.mv||o.x1<=o.x0||o.z1<=o.z0)continue;for(int c=0;c<4;c++){const float x=S[c][0]<0?o.x0:o.x1,z=S[c][1]<0?o.z0:o.z1;put(c,x,z,e.u/16384.f+(x-e.x)*(e.slope&1?100.f:-100.f)/e.mu,e.v/16384.f+(z-e.z)*(e.slope&2?100.f:-100.f)/e.mv);}f(e.pic,q);}}
static bool readPlan(const std::string& path){planRoom=nullptr;planWindow=nullptr;planList=nullptr;planRooms=0;if(!place)return false;FILE* f=fopen(path.c_str(),"rb");if(!f)return false;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);planFile.resize(n>0?n:0);const bool ok=n>32&&fread(planFile.data(),1,n,f)==size_t(n);fclose(f);
 const DWORD* h=(const DWORD*)planFile.data();if(!ok||h[0]!=0x4c504956||h[1]!=1||h[3]!=count||size_t(n)!=32+size_t(h[2])*40+size_t(h[3])*8+size_t(h[5])*4){planFile.clear();return false;}
 if(placesSum()!=h[4]){planFile.clear();return false;}
 const PlanRoom* r=(const PlanRoom*)(h+8);const PlanWindow* w=(const PlanWindow*)(r+h[2]);const DWORD* l=(const DWORD*)(w+h[3]);for(DWORD i=0;i<h[2];i++)if(r[i].use>=20||r[i].w<50||size_t(r[i].first)+r[i].number>h[5]){planFile.clear();return false;}for(UINT i=0;i<count;i++)if(w[i].room!=NOT_PLANNED&&w[i].room>=h[2]){planFile.clear();return false;}
 planRoom=r;planWindow=w;planList=l;planRooms=h[2];return true;}
// halls of public houses have rooms of their own: 17 the police's, 18 the hospital's
static const Kit& kitOf(const PlanRoom& r){const int k=r.use!=7?r.use:r.kind==Homes::POLICE||r.kind==Homes::POLICE_FRONT||r.kind==Homes::POLICE_BACK?17:r.kind==Homes::HOSPITAL||r.kind==Homes::HOSPITAL_FRONT?18:7;return kits[k];}
// the planned room behind this window, nullptr: none (or no finished rooms of that use): openings() as before
static const PlanRoom* roomOf(const Place& p){if(!planRoom||!planOn)return nullptr;const PlanWindow& w=planWindow[&p-place];if(w.room==NOT_PLANNED||w.front>=GUEST)return nullptr;const PlanRoom& r=planRoom[w.room];if(r.use==13&&!shopsOn)return nullptr;const Kit& k=kitOf(r);return k.one.empty()&&k.bay.empty()&&k.tall.empty()?nullptr:&r;}
static bool shopRoom(const Place& p){return roomOf(p)!=nullptr;}       // a shop front with a planned room behind it, whatever its use; every other one keeps the goods of its picture
struct Piece{int room;double at[3];float right[2],in[2],spread,lift,gone;int seed;};       // one mesh of a planned room at its place in the world. spread: its side walls and what leans on them (fourth number of a point, RoomMesh.h make()) stand this much further out than in the model; nothing is stretched. gone: which side wall is taken out of the model, because the house has windows there (-1 left, 1 right, 2 both, seen in the model). lift as in Opening
struct Panel{double at[3];float right[2],in[2],x0,x1,z0,z1;bool window;DWORD place;float wide,high;};      // a piece of a wall seen from inside, for rooms with windows in two walls. The pieces leave the openings free; window: such an opening, place: which window; wide, high: the whole wall
struct Inside{Piece piece[20];int n;Panel panel[72];int np;float light[4],hue[3];bool lit;int curtain;float dye[3];int blind;float glow[2];bool signs;};      // curtain: the same at every window of the room, -1 none; glow: how strong the small lamps and the television of its pieces burn (not what falls on the curtains). blind: 6 venetian, 9 roller, let down at every window as somebody left it (blindAt), -1 none
static int blindAt(int blind,int seed,int window){const Dice d={(seed+window*131)%1021};const float a=d(5);return blind<0||a<.50f?-1:blind+(a<.78f?0:a<.95f?1:2);}
// who is in, what is lit, what hangs at the windows: the same from near and from far
static void living(const PlanRoom& r,const Hour& t,Inside& o){
 const Dice d={r.seed%1021},st={(r.style*37+r.house*7)%1021},home={r.household%1021};const int pl=r.kind<Homes::PLACES?r.kind:int(Homes::PUBLIC);const bool office=pl>Homes::HOTEL;
 float hh[4];Homes::hours(pl,t.hour,hh);
 // only the lamps this room has: a bath without a television was dark with its light on, and its window frame shone
 const Kit& k=kitOf(r);const auto& list=!k.one.empty()?k.one:!k.bay.empty()?k.bay:k.tall;const int first=list.empty()?-1:list[&list==&k.one?r.style%list.size():0];const float* glow=list.empty()?nullptr:rooms[first<0?-1-first:first].glow;if(glow){if(glow[1]<=0)hh[2]=2;if(glow[0]<=0)hh[1]=hh[2];}
 if(r.use==13)hh[1]=hh[3]=2;                                                  // a shop that is open always has its ceiling lights on
 const float bed=.8f*home(41)+.2f*d(41);// Offices: some floors have somebody in all night (the plan says which); the others go home one floor after the other between half past five and nine, and come from six.
 const bool still=pl>=Homes::OFFICE_OLD&&pl<=Homes::PUBLIC&&(r.use==1||r.use==2||r.use==16)&&(t.hour>12?t.hour<17.5f+3.5f*d(43):t.hour>6+1.5f*d(43));
 o.lit=lamps(d,bed,hh,t,office,((r.flags&(SOMEBODY|NEVER_SLEEPS))||still)&&t.lit,o.light);o.glow[0]=glow?glow[0]:1;o.glow[1]=glow?glow[1]:1;o.signs=r.use==13;if(o.signs)o.light[3]=o.lit||t.night<.5f?.9f:0;      // a shop: its extra light is neon and strings of bulbs, on by day too, in their own colours (white lamp)
 const float* hu=hueOf(st(9)+(office?0:.36f),office);for(int q=0;q<3;q++)o.hue[q]=hu[q];
 const bool hall=r.use==7||r.use==8||r.use>=12;o.curtain=(r.use==7||r.use==8)&&(pl==Homes::HOTEL||pl==Homes::RICH||(pl==Homes::HALL&&r.flags&32))?0:!hall&&!office?int(Homes::kinds[pl].curtain[int(st(12)*7.99f+(r.use==4?3:r.use==5?5:0))&7]):-1;o.blind=office&&!hall&&Homes::kinds[pl].sort==0?st(13)<.7f?6:9:-1;static const float HALL[2][3]={{.62f,.13f,.11f},{.66f,.45f,.17f}};const float* dy=r.use==7||r.use==8?HALL[st(6)>.5f]:dyeOf(st(6));for(int q=0;q<3;q++)o.dye[q]=o.curtain>=0&&o.curtain<3?dy[q]:1;}
static int baysOf(float W){return std::max(1,std::min(18,int(ceilf(W/5-.02f))));}
static void inside(const PlanRoom& r,const Hour& t,const double eye[3],Inside& o){
 const double g=r.ang/32767.*3.14159265358979;const float out[2]={float(cos(g)),float(sin(g))},u[2]={-out[1],out[0]},W=r.w*.01f,H=r.h*.01f;const Kit& k=kitOf(r);
 o.n=o.np=0;const double ex=(eye[0]-r.x)*u[0]+(eye[1]-r.y)*u[1],ey=-((eye[0]-r.x)*out[0]+(eye[1]-r.y)*out[1]);
 auto put=[&](int m,float x,bool turn,float spread,int seed){if(o.n>=20)return;Piece& p=o.piece[o.n++];const float s=turn?-1.f:1.f;p.room=m;p.at[0]=r.x+u[0]*x;p.at[1]=r.y+u[1]*x;p.at[2]=r.z;p.right[0]=u[0]*s;p.right[1]=u[1]*s;p.in[0]=-out[0];p.in[1]=-out[1];p.spread=spread;p.lift=std::max(0.f,H-rooms[m].H);p.gone=0;p.seed=seed;};
 const bool tall=!k.tall.empty()&&H>4.2f;const auto& bay=tall?k.tall:k.bay;
 // Bays keep their 5 m: squeezed together the back of their edges showed as a black strip between them, drawn apart the floor smears. The room ends a little further along on its closed side, where nobody sees it.
 // Only between two walls with windows it has to fit.
 if(!bay.empty()){const int open=(r.flags&LEFT_OPEN?1:0)+(r.flags&RIGHT_OPEN?2:0),n=open==3?std::max(1,std::min(18,int(W/5+.5f))):baysOf(W);const float pitch=open==3?W/n:5,from=open==3||open==1?0:open==2?W-5*n:(W-5*n)*.5f;const int s=r.seed%int(bay.size());for(int i=0;i<n;i++){const int q=bay[(s+i)%bay.size()];put(q<0?-1-q:q,from+(i+.5f)*pitch,q<0,(pitch-5)*.5f,(r.seed+i*131)%1021);}
  const int e=tall?k.endTall:k.end;if(e>=0){if(!(r.flags&LEFT_OPEN))put(e,from,false,0,r.seed);if(!(r.flags&RIGHT_OPEN))put(rooms[e].right_>=0?rooms[e].right_:e,from+n*pitch,true,0,r.seed);}}
 else{const auto& one=k.one.empty()?k.tall:k.one;const int q=one[r.style%one.size()],m=q<0?-1-q:q;const bool turn=!rooms[m].text&&((q<0)!=((r.flags&TURNED)!=0));put(m,W*.5f,turn,std::max(0.f,(W-rooms[m].W)*.5f),r.seed);const int open=(r.flags&LEFT_OPEN?1:0)+(r.flags&RIGHT_OPEN?2:0);o.piece[0].gone=open==3?2.f:open==0?0.f:(open==1)!=turn?-1.f:1.f;}
 // windows round the corner: the walls as they look from inside, where the eye is on their inner side
 if(r.flags&(LEFT_OPEN|RIGHT_OPEN)){const float D=std::max(r.d*.01f,rooms[o.piece[0].room].D);
  for(int side=0;side<3;side++){const bool there=side==0?ey>.05:side==1?(r.flags&LEFT_OPEN)&&ex>.05:(r.flags&RIGHT_OPEN)&&ex<W-.05;if(!there||o.np>=72)continue;Panel w={};w.at[0]=r.x+(side==2?u[0]*W:0);w.at[1]=r.y+(side==2?u[1]*W:0);w.at[2]=r.z;if(side){w.right[0]=-out[0];w.right[1]=-out[1];w.in[0]=side==1?u[0]:-u[0];w.in[1]=side==1?u[1]:-u[1];w.x1=D;}else{w.right[0]=u[0];w.right[1]=u[1];w.in[0]=-out[0];w.in[1]=-out[1];w.x1=W;}w.z1=H;w.wide=w.x1;w.high=H;const int first=o.np;
   for(int i=0;i<r.number&&o.np<28;i++){const DWORD j=planList[r.first+i];const PlanWindow& q=planWindow[j];if(q.front!=side)continue;const Place& p=place[j];Panel v=w;v.window=true;v.place=j;v.x0=q.x*.01f-p.w*.005f;v.x1=q.x*.01f+p.w*.005f;v.z0=p.z-r.z-p.h*.005f;v.z1=v.z0+p.h*.01f;o.panel[o.np++]=v;}
   // the wall round them, from edge to edge
   const int last=o.np;float cut[64];int nc=0;cut[nc++]=0;cut[nc++]=w.wide;for(int i=first;i<last&&nc<62;i++)for(float x:{o.panel[i].x0,o.panel[i].x1})if(x>.01f&&x<w.wide-.01f)cut[nc++]=x;std::sort(cut,cut+nc);
   for(int c=0;c+1<nc&&o.np<72;c++){const float x0=cut[c],x1=cut[c+1],m=(x0+x1)*.5f;if(x1-x0<.002f)continue;float z=0;while(z<H-.002f&&o.np<72){const Panel* hole=nullptr;for(int i=first;i<last;i++){const Panel& h=o.panel[i];if(h.x0<m&&h.x1>m&&h.z1>z+.002f&&(!hole||h.z0<hole->z0))hole=&h;}
     const float z1=hole?std::min(H,hole->z0):H;if(z1>z+.002f){Panel v=w;v.x0=x0;v.x1=x1;v.z0=z;v.z1=z1;o.panel[o.np++]=v;}if(!hole)break;z=std::max(z+.002f,hole->z1);}}}}
 living(r,t,o);}
// width of every wall picture against its height as it hangs on the walls of the map (middle of all its windows), 0 = no window with it. A face that shows the picture squeezed against that is a jamb or a sill, no front.
static void aspects(std::vector<std::array<float,2>>& a,size_t n){a.assign(n,{0.f,0.f});std::vector<std::vector<float>> q(n);for(UINT i=0;i<count;i++){const Place& p=place[i];if(p.pic<n&&p.mu&&p.mv&&q[p.pic].size()<999)q[p.pic].push_back(float(p.mu)/p.mv);}
 for(size_t i=0;i<n;i++)if(!q[i].empty()){auto m=q[i].begin()+q[i].size()/2;std::nth_element(q[i].begin(),m,q[i].end());a[i][0]=*m;}
 for(UINT i=0;i<count;i++){const Place& p=place[i];if(p.pic<n&&p.mu&&p.mv&&p.fl&4&&float(p.mu)/p.mv>2.2f*a[p.pic][0])a[p.pic][1]=1;}}      // second number: there are whole fronts with the picture drawn out broad (winlist.py gives them flag 4: no room)
// f(place, distance squared) for every window nearer than R
template<class F> static void around(const double eye[3],float R,F f){if(!place)return;
 const int x0=std::max(0,int(floor((eye[0]-R-X0)/64))),x1=std::min(int(nx)-1,int(floor((eye[0]+R-X0)/64))),y0=std::max(0,int(floor((eye[1]-R-Y0)/64))),y1=std::min(int(ny)-1,int(floor((eye[1]+R-Y0)/64)));
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++)for(DWORD i=start_[y*nx+x];i<start_[y*nx+x+1];i++){const Place& p=place[i];const double a=p.x-eye[0],b=p.y-eye[1],c=p.z-eye[2],d=a*a+b*b+c*c;if(d<=double(R)*R)f(p,d);}}
}}
