// City-wide snow survey (ground.bin, IVG2, tools/winter/bakeGround.py): ground height and rest depth every 50 cm, roads included.
// The builder thread is the only writer of the tile cache. It locks to change it; other threads lock to read it.
#include <array>
namespace Land {
#pragma pack(push,1)
struct Fine{unsigned char cell,cls;short base;signed char h[25];unsigned char d[13];float away(int k)const{return (int(d[k>>1]>>(k&1?4:0)&15)-8)*.125f+.0625f;}};static_assert(sizeof(Fine)==42);      // cls bit 7: the edge in here is a wall that goes up, not a drop; a half metre read off the drawn triangles every 12.5 cm: steps, stoops, canopies, rims (tools/winter/fitSnow.py). h = cm from base, -128 nothing to lie on; d = distance to the real edge in 12.5 cm, + inside
#pragma pack(pop)
struct Layer9{unsigned short has[16]={},row[16]={};std::vector<Fine> fine;
 const Fine* at(int i,int j)const{const unsigned h=has[j];if(!(h>>i&1))return nullptr;unsigned b=h&((1u<<i)-1);b=b-(b>>1&0x5555);b=(b&0x3333)+(b>>2&0x3333);b=(b+(b>>4))&0x0f0f;return &fine[row[j]+((b+(b>>8))&31)];}};
struct Fit{Layer9 low,top;unsigned short none[16]={};      // top: the second surface of a square that holds two (a wall and the pavement at its foot)
 const Fine* at(int i,int j)const{static const Fine empty=[]{Fine f={};memset(f.h,-128,25);return f;}();return none[j]>>i&1?&empty:low.at(i,j);}
 bool knows(int i,int j)const{return (low.has[j]|none[j])>>i&1;}};
// A road deck that climbs, as one plane: height at the tile's middle and its slope. Seen from its own lane its top shows long before the eye is as high as it is.
struct Grade{float z=0,x=0,y=0;bool on=false,deck=false;};      // on: it climbs. deck: a real deck, level or not, with a street under it
struct Tile{int id=-1;UINT touched=0;float z=0;unsigned short q[289];unsigned char e[290];float edge=1e9f;Grade deck;bool below=false,full=false,low=false;unsigned char less[145],underRoof[37];Fit fit;
 float cls(int k)const{return float(q[k]&15)-(below?float(less[k>>1]>>(k&1?4:0)&15)*.0625f:0.f);}};      // cls: how much lies at a corner. Under roofs it is known in sixteenths (less), or the end of the snow in a tunnel would go down in three terraces. full: its fine squares are in memory, only near the eye
static FILE* file=nullptr;
static std::vector<UINT> where,level;                   // file offset and base height (cm) per 8 m tile
static std::vector<short> slot;
static Tile* cache=nullptr;static constexpr int room=5200;
static UINT tick=1;static std::mutex gate;static volatile float eyeX=0,eyeY=0,eyeZ=0;static std::vector<int> wanted;       // wanted = asked for and not in memory: the builder fetches it
static int cell(int x,int y){return unsigned(x)<660&&unsigned(y)<425?x+y*660:-1;}
// The pavement under a high cornice, up to the wall. The survey has the roof there. Below that edge the street's own height counts, above it the roof's.
struct Strip{int id;UINT at;};static std::vector<Strip> strips;static FILE* ledges=nullptr;static float& eaves=T_eaves;       // winter_tune.txt eaves=0: bare, as before
// fine.bin: the squares where the half metres of the survey do not lie on what is drawn there. PreciseSnow=0 in the ini or no file: as before.
static std::vector<Strip> fineAt;static FILE* fineFile=nullptr;static float fineNear=90;      // metres; the lab wants all
// Streets and pavements under an OPEN deck (elevated railway, bridge): decks.bin and decksfine.bin hold only the tiles that differ from eaves.bin and fine.bin and come before
// them (tools/winter/openDecks.py). VIWinter.ini OpenDecks = 0: bare under every cover, as before.
// Where three streets lie above each other the list has one covered street, and the lowest one comes from a second list (bit 31 of its key).
static std::vector<Strip> deckAt,deckFineAt,lowAt;static std::vector<float> lowSwitch;static FILE *deckFile=nullptr,*deckFineFile=nullptr;
static const Strip* entry(const std::vector<Strip>& v,int id){const auto s=std::lower_bound(v.begin(),v.end(),id,[](const Strip& a,int b){return a.id<b;});return s==v.end()||s->id!=id?nullptr:&*s;}
static FILE* tables(const char* name,UINT magic,UINT most,std::vector<Strip>& to,std::vector<Strip>* second=nullptr){      // the list of the tiles in such a file
 FILE* e=fopen(name,"rb");if(!e)return nullptr;UINT h[2]={};std::vector<UINT> d;
 if(fread(h,4,2,e)==2&&h[0]==magic&&h[1]<=most){d.resize(h[1]*2);if(fread(d.data(),8,h[1],e)==h[1]){to.reserve(h[1]);for(UINT i=0;i<h[1];i++)(d[2*i]>>31&&second?*second:to).push_back({cell(d[2*i]&0xffff,d[2*i]>>16&0x7fff),d[2*i+1]});}}
 if(to.empty()){fclose(e);return nullptr;}static char run[65536];while(fread(run,1,sizeof(run),e)==sizeof(run));return e;}      // once through: from here on Windows has it in memory
namespace Unpack{                                        // deflate (RFC 1951), one tile at a time
struct In{const unsigned char* p;int n,at=0,have=0;unsigned buf=0;bool bad=false;
 int bits(int k){while(have<k){if(at>=n){bad=true;return 0;}buf|=unsigned(p[at++])<<have;have+=8;}const int v=int(buf&((1u<<k)-1));buf>>=k;have-=k;return v;}};
struct Codes{short count[16],sym[288];void make(const unsigned char* len,int n){memset(count,0,sizeof(count));for(int i=0;i<n;i++)count[len[i]]++;count[0]=0;short at[16]={};for(int i=1;i<15;i++)at[i+1]=short(at[i]+count[i]);for(int i=0;i<n;i++)if(len[i])sym[at[len[i]]++]=short(i);}
 int next(In& s)const{int c=0,first=0,at=0;for(int l=1;l<16&&!s.bad;l++){c|=s.bits(1);const int k=count[l];if(c-first<k)return sym[at+c-first];at+=k;first=(first+k)<<1;c<<=1;}s.bad=true;return 256;}};
static int run(const unsigned char* p,int n,unsigned char* out,int most){In s{p,n};int m=0;
 static const short base[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258},far1[30]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
 static const unsigned char more[29]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0},more2[30]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13},order[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
 for(bool last=false;!last&&!s.bad;){last=s.bits(1)!=0;const int kind=s.bits(2);if(kind==3)return -1;
  if(!kind){s.have=0;s.buf=0;if(s.at+4>n)return -1;const int k=p[s.at]|p[s.at+1]<<8;s.at+=4;if(s.at+k>n||m+k>most)return -1;memcpy(out+m,p+s.at,k);m+=k;s.at+=k;continue;}
  unsigned char len[320]={};Codes lit,dist;int a=288,b=30;
  if(kind==1){for(int i=0;i<288;i++)len[i]=i<144?8:i<256?9:i<280?7:8;for(int i=0;i<30;i++)len[288+i]=5;}
  else{a=s.bits(5)+257;b=s.bits(5)+1;const int c=s.bits(4)+4;if(a>286||b>30)return -1;for(int i=0;i<c;i++)len[order[i]]=(unsigned char)s.bits(3);Codes h;h.make(len,19);memset(len,0,sizeof(len));
   for(int i=0;i<a+b&&!s.bad;){const int v=h.next(s);if(v<16)len[i++]=(unsigned char)v;else{const int w=v==16&&i?len[i-1]:0;int k=v==16?3+s.bits(2):v==17?3+s.bits(3):11+s.bits(7);if(i+k>a+b)return -1;while(k--)len[i++]=(unsigned char)w;}}}
  lit.make(len,a);dist.make(len+a,b);
  while(!s.bad){int v=lit.next(s);if(v==256)break;if(v<256){if(m>=most)return -1;out[m++]=(unsigned char)v;continue;}v-=257;if(v>28)return -1;const int k=base[v]+s.bits(more[v]);v=dist.next(s);if(v>29)return -1;const int d=far1[v]+s.bits(more2[v]);if(d>m||m+k>most)return -1;for(int i=0;i<k;i++,m++)out[m]=out[m-d];}}
 return s.bad?-1:m;}
}
static void refine(int id,float edge,bool below,Fit& t){ // builder thread, not in use yet
 t=Fit();FILE* from=deckFineFile;const Strip* s=entry(deckFineAt,id);if(!s){from=fineFile;s=entry(fineAt,id);}if(!s||!from)return;
 unsigned short n=0,off[32],size=0;static std::vector<Fine> all;static unsigned char in[65536],raw[66+512*sizeof(Fine)];
 if(fseek(from,s->at,SEEK_SET)||fread(&size,2,1,from)!=1||fread(in,1,size,from)!=size)return;const int got=Unpack::run(in,size,raw,sizeof(raw));memcpy(&n,raw,2);if(got<66||n>512||got!=int(66+n*sizeof(Fine)))return;
 memcpy(off,raw+2,64);all.resize(n);if(n)memcpy(all.data(),raw+66,n*sizeof(Fine));
 const int side=edge>1e8f?2:below?1:0;memcpy(t.none,off+(side==1?16:0),32);      // squares the ground has no snow on: rims, narrow ledges, roof edges over a street (Exterior.h lays those)
for(Layer9* o:{&t.low,&t.top}){int sum=0;for(const Fine& q:all)if((q.cls&64)==(o==&t.top?64:0)&&((q.cls>>4&3)==side||(q.cls>>4&3)==2)){o->has[q.cell>>4]|=1u<<(q.cell&15);sum++;}
  o->fine.reserve(sum);sum=0;for(int j=0;j<16;j++){o->row[j]=(unsigned short)sum;for(unsigned b=o->has[j];b;b&=b-1)sum++;}
  for(const Fine& q:all)if((q.cls&64)==(o==&t.top?64:0)&&((q.cls>>4&3)==side||(q.cls>>4&3)==2)){o->fine.push_back(q);o->fine.back().cls&=143;}}}      // the file has them in order of their square
static std::vector<int> flipped,fitted;                  // tiles that changed sides, tiles that got their real heights: the pieces over them are built again
// The side a tile shows was asked by height alone, and that height (the lowest rim in the tile) jumps from 6 to 22 m along one ramp: from the foot of a bridge every
// second tile up the deck went over to the street below, and Exterior.h laid its flat white plates there, without a track (Snow1715, 240 -400).
// Only ever adds "from above", only for an eye over the plane, in the strip of the deck itself and within 120 m of it. Beside and under the bridge all is as before.
static std::vector<BYTE> sides;                         // per tile: 0 not in memory, 1 its upper surface is laid, 2 the street below. Exterior.h asks it from another thread
// Nobody sees the top of a deck from under its plane. The switch height is the lowest rim in the tile, often a wall or a pier far below the deck: above that rim
// the road under the deck lost its snow, 488 tiles at 137 places (count of 26 Dec). Only within 150 m, further out as before.
// The road the eye is on, followed along the connected lanes (Lanes::follow, builder thread): per tile the height at which it gets there first and the highest one, in
// centimetres, -32768 = not one of its tiles. It comes before all rules about heights: behind a crest the own lane lies under its own plane, and by the plane it came back in
// the middle of the picture.
struct Mine{short z,high;};static std::vector<Mine> mine;static std::vector<int> mineAt;static void follow();
static float over(int id,const Grade& g){const float x=eyeX-((id%660)*8.f-2315.75f),y=eyeY-((id/660)*8.f-1195.75f);return eyeZ-(g.z+g.x*x+g.y*y);}      // metres from the plane of a deck up to the eye
static int ownRoad(int id,float edge,const Grade& g,bool below){       // 1 = it runs over the deck here, 2 = below it
 if(mine.empty()||T_deckgrade<.5f||mine[id].z<-32000)return 0;const float z=mine[id].z*.01f;
 if(!g.deck)return z>edge-.6f?1:z<edge-2.5f?2:0;                            // by the lowest rim
 if(z>g.z-1.5f||(mine[id].high*.01f>g.z-1.5f&&over(id,g)>(below?.6f:.1f)))return 1;      // over and below are both its road (a ramp under its own bridge): seen from above the upper one
 return z<g.z-2.5f?2:0;
}
static float deckIn=-2.4f,deckOut=-1.8f;                // metres from the plane to the eye: below the first a tile goes to the road below, above the second it comes back
static bool underTheDeck(int id,const Grade& g,bool below){
 if(!g.deck||T_deckgrade<.5f)return false;const float x=eyeX-((id%660)*8.f-2315.75f),y=eyeY-((id/660)*8.f-1195.75f);if(x*x+y*y>(below?155.f*155.f:145.f*145.f))return false;
 return eyeZ-(g.z+g.x*x+g.y*y)<(below?deckOut:deckIn);
}
static bool downBelow(int id,bool low){                  // the eye, or the road it is on, is below the street in between
 const Strip* s=entry(lowAt,id);if(!s)return false;const float e=lowSwitch[s-lowAt.data()];
 if(!mine.empty()&&T_deckgrade>.5f&&mine[id].z>-32000)return mine[id].z*.01f<e-.5f;return eyeZ<e+(low?.3f:-.3f);
}
static bool upTheRamp(int id,const Grade& g,bool below){
 if(!g.on||T_deckgrade<.5f)return false;const float x=eyeX-((id%660)*8.f-2315.75f),y=eyeY-((id/660)*8.f-1195.75f),s=sqrtf(g.x*g.x+g.y*g.y);
 if(x*x+y*y>(below?115.f*115.f:125.f*125.f)||fabsf(x*g.y-y*g.x)>(below?11.f:13.f)*s)return false;const float over=eyeZ-(g.z+g.x*x+g.y*y);return over>(below?1.f:.4f)&&over<18;
}
static void grade(const unsigned short* data,const unsigned char* e,int base,Grade& g){       // least squares over the road's corners of the upper surface
 g=Grade();float most=-1e9f;int n=0;for(int k=0;k<289;k++)if(e[k]&&e[k]<128&&(data[k]&15)&&data[k]>>4)most=std::max(most,((data[k]>>4)+base)*.01f);
 double xx=0,xy=0,yy=0,sx=0,sy=0,sz=0,xz=0,yz=0;auto each=[&](auto f){for(int k=0;k<289;k++)if(e[k]&&e[k]<128&&(data[k]&15)&&data[k]>>4){const float z=((data[k]>>4)+base)*.01f;if(z>most-2)f((k%17)*.5f-4,(k/17)*.5f-4,z);}};
 each([&](float x,float y,float z){n++;xx+=x*x;xy+=x*y;yy+=y*y;sx+=x;sy+=y;sz+=z;xz+=x*z;yz+=y*z;});if(n<40)return;
 xx-=sx*sx/n;xy-=sx*sy/n;yy-=sy*sy/n;xz-=sx*sz/n;yz-=sy*sz/n;const double det=xx*yy-xy*xy;if(det<n*.5)return;
 g.x=float((xz*yy-yz*xy)/det);g.y=float((yz*xx-xz*xy)/det);g.z=float((sz-g.x*sx-g.y*sy)/n);double off=0;each([&](float x,float y,float z){const float d=z-g.z-g.x*x-g.y*y;off+=d*d;});
 const float s=g.x*g.x+g.y*g.y;g.deck=off/n<.12*.12&&s<.25f*.25f;g.on=g.deck&&s>.02f*.02f;
}
static bool lowNow=false;                               // of the tile ledge() has just made
static void ledge(int id,unsigned short* data,unsigned char* e,unsigned char* less,unsigned char* underRoof,int& base,float& edge,bool& below,Grade& deck){
 edge=1e9f;below=lowNow=false;deck=Grade();FILE* from=deckFile;const Strip* s=entry(deckAt,id);if(!s){from=ledges;s=entry(strips,id);}if(!s||!from)return;
 unsigned short h[2];unsigned char r[289][6];if(fseek(from,s->at,SEEK_SET)||fread(h,2,2,from)!=2||h[0]>289||fread(r,6,h[0],from)!=h[0])return;
 edge=h[1]*.01f-10;grade(data,e,base,deck);
 // The highest road in the tile can also be the one below, when the deck itself is no road here (its rim, a girder): then the plane says nothing about the deck, and
 // every eye on the lower road counted as one on the ramp (Snow1739: a wedge without snow at 1541 317). A deck's road is never under the lowest rim, a street under a deck always is.
 if(deck.z<edge-.5f)deck=Grade();else if(deck.z<edge+1)deck.deck=false;
 if(eaves<.5f)return;if(const int own=ownRoad(id,edge,deck,false)){if(own==1)return;}else if((eyeZ>=edge&&!underTheDeck(id,deck,false))||upTheRamp(id,deck,true))return;
 below=true;
 if(downBelow(id,false)){const Strip* l=entry(lowAt,id);unsigned short n[2];unsigned char q[289][6];if(!fseek(deckFile,l->at,SEEK_SET)&&fread(n,2,2,deckFile)==2&&n[0]<=289&&fread(q,6,n[0],deckFile)==n[0]){h[0]=n[0];memcpy(r,q,sizeof(r));lowNow=true;}}
 int z[289],low=1<<30;for(int k=0;k<289;k++)z[k]=data[k]?(data[k]>>4)+base:-(1<<20);
 for(int i=0;i<h[0];i++){unsigned short c,v;memcpy(&c,r[i],2);memcpy(&v,r[i]+2,2);if(c>288)continue;underRoof[c>>3]|=1u<<(c&7);z[c]=v-1000;data[c]=r[i][4]&15;e[c]=r[i][5];less[c>>1]|=(unsigned char)(r[i][4]>>4<<(c&1?4:0));}
 for(int k=0;k<289;k++)if(data[k]&15)low=std::min(low,z[k]);
 for(int k=0;k<289;k++){const int v=z[k]-low;data[k]=v<0||v>4094?0:(unsigned short)(v<<4|(data[k]&15));}      // a roof over 40 m up has no room beside the street: nobody below sees it
 base=low;}
// The height of the eye at which the ground at a place changes between the street below and what lies over it; far down where there is only one of them. Exterior.h asks
// it for the decks of bridges, so that a deck has either the ground's snow or the buildings', never both and never none. A handle of its own: another thread asks.
static int tileAt(float x,float y){return cell(int(floorf((x+2319.75f)/8)),int(floorf((y+1199.75f)/8)));}
static float switchAt(float x,float y){
 static std::mutex door;static FILE *q=nullptr,*q2=nullptr;static int last=-1;static float z=-1e9f;std::lock_guard<std::mutex> lock(door);
 if(eaves<.5f||strips.empty())return -1e9f;const int id=tileAt(x,y);if(id==last)return z;last=id;z=-1e9f;if(id<0)return z;
 const Strip* s=entry(deckAt,id);const bool open=s!=nullptr;if(!s)s=entry(strips,id);if(!s)return z;
 if(!q)q=fopen("VIWinter\\eaves.bin","rb");if(open&&!q2)q2=fopen("VIWinter\\decks.bin","rb");FILE* from=open?q2:q;unsigned short h[2];if(from&&!fseek(from,s->at,SEEK_SET)&&fread(h,2,2,from)==2)z=h[1]*.01f-10;return z;}
static bool postedges=true;
static bool pavinggaps=true;
static bool hallcuts=false;
static bool softBorders=true,softRoadBorders=true;
static bool plazaDriftBlend=true;
static void init(){
 if(file)return;Roofs::open();
 plazaDriftBlend=GetPrivateProfileIntA("Winter","PlazaDriftBlend",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 postedges=GetPrivateProfileIntA("Winter","postedges",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 pavinggaps=GetPrivateProfileIntA("Winter","pavinggaps",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 hallcuts=GetPrivateProfileIntA("Winter","hallcuts",0,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 softRoadBorders=GetPrivateProfileIntA("Winter","SoftRoadBorders",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 softBorders=GetPrivateProfileIntA("Winter","SoftSnowBorders",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 FILE* file=fopen("VIWinter\\ground.bin","rb");if(!file){Log("winter ground survey missing");return;}      // the scripts ask for heights from their own thread: ours is set last
 UINT head[2]={};std::vector<UINT> dir;
 bool ok=fread(head,4,2,file)==2&&head[0]==0x32475649&&head[1]<=280500;
 if(ok){dir.resize(head[1]*2);ok=fread(dir.data(),8,head[1],file)==head[1];}
 if(!ok){fclose(file);return;}
 where.assign(660*425,0);level.assign(660*425,0);slot.assign(660*425,0);sides.assign(660*425,0);cache=new Tile[room];
 for(UINT i=0;i<head[1];i++){int id=cell(dir[2*i]&0xffff,dir[2*i]>>16);if(id>=0){where[id]=8+8*head[1]+868*i;level[id]=dir[2*i+1];}}
 if(FILE* e=fopen("VIWinter\\eaves.bin","rb")){                      // tools/winter/fillCornice.py
  UINT h[2]={};if(fread(h,4,2,e)==2&&h[0]==0x31455649&&h[1]<=head[1]){std::vector<UINT> d(h[1]*2);if(fread(d.data(),8,h[1],e)==h[1]){strips.reserve(h[1]);for(UINT i=0;i<h[1];i++)strips.push_back({cell(d[2*i]&0xffff,d[2*i]>>16),d[2*i+1]});}}
  if(!strips.empty()){static char run[65536];while(fread(run,1,sizeof(run),e)==sizeof(run));}       // once through: from here on Windows has it in memory, no tile waits for the disk twice
  if(strips.empty())fclose(e);else ledges=e;}
 {wchar_t ini[MAX_PATH*2];int on=1;if(FILE* s=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,s))if(sscanf(l," PreciseSnow = %d",&on)==1)break;fclose(s);}(void)ini;
  if(getenv("SNOW_NOFINE"))on=0;
  if(FILE* e=on?fopen("VIWinter\\fine.bin","rb"):nullptr){UINT h[2]={};if(fread(h,4,2,e)==2&&h[0]==0x32465649&&h[1]<=head[1]){std::vector<UINT> d(h[1]*2);if(fread(d.data(),8,h[1],e)==h[1]){fineAt.reserve(h[1]);for(UINT i=0;i<h[1];i++)fineAt.push_back({cell(d[2*i]&0xffff,d[2*i]>>16),d[2*i+1]});}}
   if(fineAt.empty())fclose(e);else fineFile=e;Log("snow fitted to steps, rims and canopies in %u tiles",UINT(fineAt.size()));}
  if(ledges&&!getenv("SNOW_NODECKS")&&GetPrivateProfileIntA("Winter","OpenDecks",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())){
   deckFile=tables("VIWinter\\decks.bin",0x31455649,head[1],deckAt,&lowAt);for(auto& l:lowAt){unsigned short n[2]={};if(fseek(deckFile,l.at,SEEK_SET)||fread(n,2,2,deckFile)!=2)n[1]=0;lowSwitch.push_back(n[1]*.01f-10);}if(deckFile&&fineFile)deckFineFile=tables("VIWinter\\decksfine.bin",0x32465649,head[1],deckFineAt);
   Log("streets under open decks: %u tiles, %u with their own heights, %u with two streets under each other",UINT(deckAt.size()),UINT(deckFineAt.size()),UINT(lowAt.size()));}}
 Land::file=file;Log("winter ground survey %u tiles, pavement under cornices in %u",head[1],UINT(strips.size()));
}
static const Tile* find(int id){
 if(id<0)return nullptr;if(slot[id])return cache+slot[id]-1;
 if(where[id]&&wanted.size()<64)wanted.push_back(id);return nullptr;
}
static float far9(int id){const float x=(id%660)*8.f-2315.75f-eyeX,y=(id/660)*8.f-1195.75f-eyeY;return sqrtf(x*x+y*y);}
static const Tile* load(int id){                        // builder thread only
 if(id<0||!where[id])return nullptr;
 if(slot[id]){Tile& t=cache[slot[id]-1];t.touched=tick;
  if(!t.full&&fineFile&&far9(id)<fineNear){Fit fit;if(!t.low)refine(id,t.edge,t.below,fit);std::lock_guard<std::mutex> lock(gate);std::swap(t.fit,fit);t.full=true;fitted.push_back(id);}      // after a jump across the map: no piece near the eye is built on the coarse grid
  return &t;}
 static int filled=0,hand=0;int pick=filled<room?filled++:-1;
 if(pick<0){                                            // what lies farthest from the player makes room
  float worst=-1;for(int k=0;k<64;k++){hand=(hand+1)%room;const int q=cache[hand].id;const float x=(q%660)*8.f-2315.75f-eyeX,y=(q/660)*8.f-1195.75f-eyeY,d=q<0?1e12f:x*x+y*y;if(d>worst){worst=d;pick=hand;}}}
 unsigned short data[434];
 if(fseek(file,where[id],SEEK_SET)||fread(data,2,434,file)!=434)return nullptr;
 int base=int(level[id]);float edge=1e9f;Grade deck;bool below=false;unsigned char less[145]={},underRoof[37]={};if(ledges)ledge(id,data,(unsigned char*)(data+289),less,underRoof,base,edge,below,deck);
 Fit fit;const bool full=far9(id)<fineNear;if(full&&!lowNow)refine(id,edge,below,fit);
 std::lock_guard<std::mutex> lock(gate);
 Tile& t=cache[pick];if(t.id>=0){slot[t.id]=0;sides[t.id]=0;}sides[id]=edge>1e8f?0:below?2:1;t.deck=deck;std::swap(t.fit,fit);t.full=full;
 t.id=id;t.touched=tick;t.z=base*.01f;t.edge=edge;t.below=below;t.low=lowNow;memcpy(t.less,less,145);memcpy(t.underRoof,underRoof,37);memcpy(t.q,data,578);memcpy(t.e,data+289,290);slot[id]=short(pick+1);return &t;
}
// More than this between two places a hand apart is a wall, not a slope: no sheet of snow is laid up it. The low walls along the bridges are 36 to 40 cm high; at .36 they were
// covered here and bare there, a row of teeth along every one of them (Snow1402). Over the whole map fewest jumps are 32 to 35 cm high.
static const float wall9=getenv("SNOW_WALL")?float(atof(getenv("SNOW_WALL"))):.33f;
static bool here(float x,float y){                       // false = the survey knows the place but it is not in memory yet
 if(!file)return true;const int i=down((x+2319.75f)*2),j=down((y+1199.75f)*2);if(i<0||j<0)return true;const int id=cell(i>>4,j>>4);return id<0||!where[id]||slot[id];
}
// The sunken court below the plaza tree is a skating rink: swept clean, the snow pushed into a low ragged bank along its edge.
static bool rink=false;
// The survey was made with the old fountain and planters standing. Where our court has none, snow and caps on them are void.
static bool court=false;
static bool gone(float x,float y,float z){return court&&z>8.62f&&z<12.6f&&x>-137.6f&&x<-111.f&&y>460.9f&&y<478.7f;}
// Caps and ledges (Exterior.h) that must not lie there: all of the above, and the strips on the inlays of the court's own floor, which now lies under the ice
// and under the swept way round it. The floor's snow comes from the survey.
// Over the ice and 30 cm round it, up to three metres, no snow of the old plaza lies at all, whatever table it comes from (its planters and steps are not there).
static bool overIce(float x,float y,float z){return court&&x>-132.05f&&x<-109.55f&&y>459.2f&&y<482.6f&&z>8.3f&&z<11.6f;}
static bool bare(float x,float y,float z){
 if(gone(x,y,z)||overIce(x,y,z))return true;if(!court||x<-143.4f||x>-104.6f)return false;
 return(z>8.3f&&z<8.77f&&y>459.f&&y<482.6f)                            // strips over the ice
  ||(y>485.2f&&y<487.42f&&z>11.4f&&z<13.3f&&x>-129.4f&&x<-112.8f)       // the café's awnings have their own snow (rock.bin)
  ||(y>459.4f&&y<459.95f&&z>12.3f&&z<13.3f)                            // so have the piers and the coping of the long wall
  ||(x>-123.4f&&x<-122.4f&&y>449.1f&&y<450.1f&&z>13.76f&&z<13.9f);}    // one lost patch in the air over the pavement
static bool aside(float x,float y){return rink&&x>-143.4f&&x<-104.6f&&y>459.f&&y<487.7f&&(x<-131.75f||x>-109.85f||y>482.30f);}
static float swept(float x,float y,float z){
 if(!rink||x<-143.4f||x>-104.6f||y<459.f||y>482.6f||z<8.3f||z>8.77f)return 1;
 const float d=std::min(std::min(x+142.9f,-105.1f-x),std::min(y-459.5f,482.5f-y)),n=noise(x*.9f+4,y*.9f-7),m=noise(x*3.7f,y*3.7f);
 if(aside(x,y))return std::max(.16f+.30f*smooth(n*2.4f-.5f),1.75f*smooth((.42f+.50f*n+.16f*m-d)*3.f));                          // round the boards: walked thin
 // On the ice side a low bank that runs out thin and crumbly: as thick as before it ended like a cut sheet of paper (Snow954 s33, s38).
 if(d>1.f)return 0;const float k=smooth((.34f+.36f*n+.20f*m+.13f*noise(x*9.3f+2,y*9.3f)-d)*1.9f);return 1.15f*k*sqrtf(k);
 }
static void fetch(){                                      // builder thread
 Roofs::warm(eyeX,eyeY);
 // The fine squares come at 90 m, well before the ring that draws them, and go at 140 m: some hundred tiles instead of five thousand.
 if(fineFile){static float lx=1e9f,ly=1e9f;static bool more=false;if(more||fabsf(eyeX-lx)+fabsf(eyeY-ly)>5){lx=eyeX;ly=eyeY;more=false;int left=40;
   for(int k=0;k<room;k++){Tile& t=cache[k];if(t.id<0)continue;const float d=far9(t.id);if(!t.full&&d<fineNear){if(!left--){more=true;break;}Fit fit;if(!t.low)refine(t.id,t.edge,t.below,fit);std::lock_guard<std::mutex> lock(gate);std::swap(t.fit,fit);t.full=true;fitted.push_back(t.id);}
    else if(t.full&&d>fineNear+50){Fit none;std::lock_guard<std::mutex> lock(gate);std::swap(t.fit,none);t.full=false;}}}}
 std::vector<int> list;
 {static float lastZ=0,lastX=0,lastY=0,lastOn=1;const float on=eaves+2*T_deckgrade;if(ledges&&(fabsf(eyeZ-lastZ)>.5f||fabsf(eyeX-lastX)+fabsf(eyeY-lastY)>4||on!=lastOn)){lastZ=eyeZ;lastX=eyeX;lastY=eyeY;lastOn=on;follow();std::vector<int> turn;       // the eye rose over a roof's edge or sank below it
   {std::lock_guard<std::mutex> lock(gate);for(int k=0;k<room;k++){Tile& t=cache[k];if(t.id<0||t.edge>1e8f)continue;const int own=ownRoad(t.id,t.edge,t.deck,t.below);const bool now=eaves>.5f&&(own?own==2:(lastZ<t.edge+(t.below?.3f:-1.5f)||underTheDeck(t.id,t.deck,t.below))&&!upTheRamp(t.id,t.deck,t.below));if(now==t.below&&(!now||downBelow(t.id,t.low)==t.low))continue;turn.push_back(t.id);slot[t.id]=0;sides[t.id]=0;t.id=-1;}}
   for(int id:turn)load(id);
   if(!turn.empty()){std::lock_guard<std::mutex> lock(gate);flipped.insert(flipped.end(),turn.begin(),turn.end());}}}
 {std::lock_guard<std::mutex> lock(gate);if(wanted.empty())return;list.swap(wanted);}
 for(int id:list)load(id);
}
// height and rest factor; a corner without snow lends the height of its neighbours and a factor of zero
template<class G> static bool read(float x,float y,float& z,float& f,G get,float* kerb=nullptr,float* sure=nullptr){      // sure 0..1: how far from here the distance to the kerb is still known
 float u=(x+2319.75f)*2,v=(y+1199.75f)*2;int i=down(u),j=down(v);if(i<0||j<0)return false;
 const Tile* t=get(cell(i>>4,j>>4));if(!t)return false;
 u-=i;v-=j;const unsigned short* q=t->q+(i&15)+17*(j&15);
 const int k0=(i&15)+17*(j&15);unsigned c[4]={q[0],q[1],q[17],q[18]};const float lies[4]={t->cls(k0),t->cls(k0+1),t->cls(k0+17),t->cls(k0+18)};const float w[4]={(1-u)*(1-v),u*(1-v),(1-u)*v,u*v};const Fine* fit=t->fit.at(i&15,j&15);
 float sum=0;z=f=0;
 if(fit){                                                  // the real heights: a jump of more than a hand and a half is a rim, less is one blanket over the steps
  float a=u*4,b=v*4;const int A=std::min(3,int(a)),B=std::min(3,int(b));a-=A;b-=B;const int at[4]={A+5*B,A+1+5*B,A+5*B+5,A+5*B+6};const float g[4]={(1-a)*(1-b),a*(1-b),(1-a)*b,a*b};float in=0;
  // Two levels can meet in here (a kerb wall, a stoop beside the pavement): the upper one goes as far as its own edge, the lower one starts behind it.
  auto patch=[&](const Fine* fit){int h[4],hi=-999,low9=-999;float s[4];in=z=sum=0;for(int k=0;k<4;k++){h[k]=fit->h[at[k]];s[k]=fit->away(at[k]);if(h[k]>-128)hi=std::max(hi,h[k]);}
   if(hi==-999){z=float(fit->base);sum=1;return;}
   for(int k=0;k<4;k++){if(h[k]>-128&&hi-h[k]<=wall9*100){const float r=g[k]+.0001f;sum+=r;z+=r*(fit->base+h[k]);in+=g[k]*s[k];}else{if(h[k]>-128)low9=std::max(low9,h[k]);in-=g[k]*fabsf(s[k]);}}
   if(in<=0&&low9>-999){float all=0,q=0,t=0;for(int k=0;k<4;k++)if(h[k]>-128&&abs(low9-h[k])<=wall9*100){const float r=g[k]+.0001f;all+=r;q+=r*(fit->base+h[k]);t+=g[k]*s[k];}else t+=h[k]>-128?.1f*g[k]:-g[k]*fabsf(s[k]);z=q;sum=all;in=t;}};
  const Fine* top=t->fit.top.at(i&15,j&15);if(top)patch(top);if(in<=0)patch(fit);
  if(z!=float(fit->base)||in>0){
   float k9=0,all9=0;for(int k=0;k<4;k++)if(c[k]&15){const float r=w[k]+.0001f;k9+=r*lies[k];all9+=r;}k9=all9>0?k9/all9:float(fit->cls&15);      // how deep it lies comes from the corners as next door, or a square stands out like a block
   f=in>0?std::max(k9,std::min(6.4f,k9*2.2f)):0;}      // full depth to the edge: build() brings it down there over the real distance. Rounded here too, the steps in which the distance is stored (16 mm) stood in every rim as scallops
 }else{
 // Pavement and roof in one half metre: the nearer one counts. Blended, the snow climbed from one to the other in thin white threads and spikes.
 {int near1=-1;for(int k=0;k<4;k++)if((c[k]&15)&&(near1<0||w[k]>w[near1]))near1=k;if(near1>=0){const int h=int(c[near1]>>4);for(unsigned& k:c)if((k&15)&&abs(int(k>>4)-h)>150)k=0;}}
 for(int k=0;k<4;k++)if(c[k]&15){float a=w[k]+.0001f;sum+=a;z+=a*(c[k]>>4);f+=w[k]*lies[k];}
 if(sum<=0)return false;
 if(f>0){const float all=sum-.0004f;f=f/std::max(.2f,all);f=std::max(f,std::min(6.4f,f*2.2f))*smooth((all-.30f)*5.f);}}      // full depth right up to a wall, then an end
 // metres from the kerb: positive on the road, negative on the pavement, -99 on neither
 if(kerb){
  const unsigned char* e=t->e+(i&15)+17*(j&15);const int s[4]={e[0],e[1],e[17],e[18]};float a=0,b=0;
  for(int k=0;k<4;k++)if(s[k]){a+=w[k]+.0001f;b+=(w[k]+.0001f)*(s[k]<128?s[k]*.1f:-(s[k]-128)*.1f);}
  *kerb=a>.3f?b/a:-99.f;if(sure)*sure=smooth((a-.3f)/.68f);
 }
 z=t->z+.01f*z/sum;if(gone(x,y,z)){z=8.57f;f=std::max(f,6.4f);}
 f*=.115f*swept(x,y,z);return true;
}
// builder thread: the snow below an overhang (the rim of a planter, a sill, a bench): read() knows one height for a place, the upper one
static bool below(float x,float y,float above,float& z){
 for(int turn=0;turn<4;turn++){const float u=(x+2319.75f)*2-(turn&1?.002f:0),v=(y+1199.75f)*2-(turn&2?.002f:0);const int i=down(u),j=down(v);if(i<0||j<0)continue;const Tile* t=load(cell(i>>4,j>>4));if(!t)continue;const Fine* f=t->fit.low.at(i&15,j&15);if(!f||!t->fit.top.at(i&15,j&15))continue;
  float a=(u-i)*4,b=(v-j)*4;const int A=std::min(3,int(a)),B=std::min(3,int(b));a-=A;b-=B;const int at[4]={A+5*B,A+1+5*B,A+5*B+5,A+5*B+6};const float g[4]={(1-a)*(1-b),a*(1-b),(1-a)*b,a*b};int lo=999;for(int k:at)if(f->h[k]>-128)lo=std::min(lo,int(f->h[k]));if(lo==999)continue;
  float all=0,q=0;for(int k=0;k<4;k++)if(f->h[at[k]]>-128&&f->h[at[k]]-lo<=wall9*100){all+=g[k];q+=g[k]*(f->base+f->h[at[k]]);}if(all<.6f)continue;z=t->z+.01f*q/all;if(above-z>.36f&&above-z<2.2f)return true;}
 return false;
}
// A weak exposure by itself also occurs at free edges. Require an
// actual replacement under an eave on this floor, as in RoadBorders.
static bool shelteredFloor(float x,float y,float z){
 const int i=down((x+2319.75f)*2),j=down((y+1199.75f)*2);
 if(i<0||j<0)return false;
 const Tile* t=load(cell(i>>4,j>>4));
 if(!t||!t->below||z>=t->edge-2)return false;
 for(int d:{0,1,17,18}){
  const int h=(i&15)+17*(j&15)+d;
  if((t->underRoof[h>>3]>>(h&7)&1)&&(t->q[h]&15)&&
     fabsf(t->z+.01f*(t->q[h]>>4)-z)<.30f)return true;
 }
 return false;
}
// Builder only. A missing fit proves neither a free edge nor a wall.
static int rimType(float x,float y){
 const int i=down((x+2319.75f)*2),j=down((y+1199.75f)*2);
 if(i<0||j<0)return false;
 const Tile* t=load(cell(i>>4,j>>4));if(!t)return false;
 const Fine* f=t->fit.top.at(i&15,j&15);
 if(!f)f=t->fit.low.at(i&15,j&15);
 return !f?0:(f->cls&128)?1:-1;
}
static bool drop(float x,float y){return rimType(x,y)<0;}
static bool exact(float x,float y){                       // builder thread: does this place have its real heights?
 const int i=down((x+2319.75f)*2),j=down((y+1199.75f)*2);if(i<0||j<0)return false;const Tile* t=load(cell(i>>4,j>>4));return t&&t->fit.knows(i&15,j&15);
}
static bool peek(float x,float y,float& z,float& f,float* kerb=nullptr,float* sure=nullptr){    // any thread
 if(!file)return false;std::lock_guard<std::mutex> lock(gate);return read(x,y,z,f,find,kerb,sure);
}
// Ground under a roof, an awning or a bridge: all four corners of the half metre have a height but no snow, and they lie level. Stairs, ledges
// and walls are dry too, but steep. read() knows only corners with snow. Under an open deck there is snow on the ground as well: there the mark
// "something is over this corner" counts. Any thread.
// Is a place inside a building, by the map alone: over all four corners there is only a roof, and no street or yard below it is known. 1 yes, 0 no, -1 not read yet. Any thread.
static int roofOnly(float x,float y,float z){
 if(!file)return 0;std::lock_guard<std::mutex> lock(gate);
 const int i=down((x+2319.75f)*2),j=down((y+1199.75f)*2);if(i<0||j<0)return 0;const Tile* t=find(cell(i>>4,j>>4));if(!t)return -1;
 for(int n=0;n<4;n++){const unsigned k=t->q[(i&15)+17*(j&15)+(n&1)+17*(n>>1)];if(!k||t->z+.01f*(k>>4)<z+.5f)return 0;}
 return 1;
}
static bool under(float x,float y,float& z){
 if(!file)return false;std::lock_guard<std::mutex> lock(gate);
 const int i=down((x+2319.75f)*2),j=down((y+1199.75f)*2);if(i<0||j<0)return false;const Tile* t=find(cell(i>>4,j>>4));if(!t)return false;
 const unsigned short* q=t->q+(i&15)+17*(j&15);const unsigned c[4]={q[0],q[1],q[17],q[18]};unsigned lo=~0u,hi=0;
 for(int n=0;n<4;n++){const unsigned k=c[n];const int h=(i&15)+17*(j&15)+(n&1)+17*(n>>1);if(!k||((k&15)&&!(t->below&&(t->underRoof[h>>3]>>(h&7)&1))))return false;lo=std::min(lo,k>>4);hi=std::max(hi,k>>4);}
 z=t->z+.005f*(lo+hi);return hi-lo<=12;}
}
// Wheel tracks of the whole city (lanes.bin, tools/winter/bakeLanes.py): straight in the lanes, arcs at the junctions.
namespace Lanes {
struct Piece{float x0,y0,x1,y1,z0,z1,half,wear,half1,wear1,full,from=0,sign=1;};           // half, wear at the beginning, half1, wear1 at the end; full = half the width of the whole street; from, sign = how far along its street it begins, and which way that is counted
struct Packed{float x,y;short dx,dy,z,dz;unsigned short half,wear;            // 20 bytes in the file and in memory: millimetres, centimetres, millimetres, 1/20000
 Piece open()const{return {x,y,x+dx*.001f,y+dy*.001f,z*.01f,(z+dz)*.01f,half*.001f,wear*.00005f,half*.001f,wear*.00005f,half*.001f};}};
// wear 1..2 = a street and how busy, 2.6 = only kept clear, 3..3.2 = a quiet street no plough has been in, 0..1 of it (bakeLanes.py chooses them; UnploughedStreets=0 in the ini: ploughed like the others)
static bool kept(float wear){return wear>2.1f&&wear<2.8f;}      // 2.6 = kept clear for cars, 2.2 = a heap of the plough stood there alone: no bank (loneBanks.py)
static bool snowedIn(){static int on=-1;if(on<0){char t[8]={};GetPrivateProfileStringA("Winter","UnploughedStreets","1",t,sizeof(t),(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());on=atoi(t)!=0;}return on==1;}
static std::vector<Packed> all;static std::vector<UINT> first,index;static constexpr int cells=400,cellSize=16,edge=-3200;       // which pieces touch a square of 16 m
static int cell(float v){return std::max(0,std::min(cells-1,down((v-edge)/cellSize)));}
static float rutLimit=100.f;
static void measure();
static void init(){
 if(!all.empty())return;FILE* fp=fopen("VIWinter\\lanes.bin","rb");if(!fp){Log("winter lanes missing");return;}
 UINT h[2]={};if(fread(h,4,2,fp)==2&&h[0]==0x324c5649&&h[1]<2000000){all.resize(h[1]);if(fread(all.data(),sizeof(Packed),h[1],fp)!=h[1])all.clear();}fclose(fp);
 first.assign(cells*cells+1,0);
 for(int pass=0;pass<2;pass++){
  for(UINT k=0;k<all.size();k++){const Piece p=all[k].open();const float m=std::max(1.1f,p.half+(p.half>1?p.wear>2.8f?6.5f:2.f:.8f));
   const int a=cell(std::min(p.x0,p.x1)-m),b=cell(std::max(p.x0,p.x1)+m),c=cell(std::min(p.y0,p.y1)-m),d=cell(std::max(p.y0,p.y1)+m);
   for(int y=c;y<=d;y++)for(int x=a;x<=b;x++){const int q=x+y*cells;if(pass)index[--first[q]]=k;else first[q]++;}}
  if(!pass){UINT sum=0;for(auto& f:first){sum+=f;f=sum;}index.resize(sum);}}
 measure();Log("winter lanes %u, %u entries",UINT(all.size()),UINT(index.size()));
}
// The heights of the lanes in each tile of 8 m, up to three storeys, worked out once: what touches in the next tile at nearly the same height is the same road, side roads and
// the other carriageway too. From the road under the eye 300 m outwards, the nearest way first, a level one before a ramp: on a loop the road under the wheels counts, not the one that leads over it later.
struct Storeys{short z[3];};static std::vector<Storeys> storeys;
static void storey(){
 struct Sum{float z;int n;};std::vector<std::array<Sum,3>> sum(660*425);
 for(auto& a:all){const Piece p=a.open();const float dx=p.x1-p.x0,dy=p.y1-p.y0,l=std::max(.01f,sqrtf(dx*dx+dy*dy));const int n=std::max(1,int(l/3)+1);
  for(int i=0;i<=n;i++)for(int e=-2;e<=2;e++){const float t=float(i)/n,w=e*.5f*(p.half+1.5f)/l,z=p.z0+t*(p.z1-p.z0);const int id=Land::tileAt(p.x0+t*dx-w*dy,p.y0+t*dy+w*dx);if(id<0)continue;
   for(auto& q:sum[id])if(!q.n||fabsf(q.z/q.n-z)<1.3f){q.z+=z;q.n++;break;}}}
 storeys.resize(sum.size());for(size_t i=0;i<sum.size();i++)for(int k=0;k<3;k++)storeys[i].z[k]=sum[i][k].n?short(sum[i][k].z/sum[i][k].n*100):-32768;
}
static void follow(){
 auto& mine=Land::mine;auto& at=Land::mineAt;if(all.empty())return;if(storeys.empty()){storey();mine.assign(660*425,{-32768,-32768});}for(int id:at)mine[id]={-32768,-32768};at.clear();
 static std::vector<UINT> seen;static UINT turn=0;if(seen.empty())seen.assign(storeys.size()*3,0);turn++;
 struct Go{float cost,way;int id,k;};static std::vector<Go> heap;heap.clear();auto later=[](const Go& a,const Go& b){return a.cost>b.cost;};
 const int home=Land::tileAt(Land::eyeX,Land::eyeY);if(home<0)return;const float Z=Land::eyeZ*100;
 auto reach=[&](int id,float cost,float way,float z,float most,float least){for(int k=0;k<3;k++){const float h=storeys[id].z[k];if(h<-32000)break;if(h-z>most||h-z<least||seen[id*3+k]==turn)continue;seen[id*3+k]=turn;heap.push_back({cost+fabsf(h-z)*.04f,way,id,k});std::push_heap(heap.begin(),heap.end(),later);}};
 float best=-1e9f;for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){const int id=home+x+y*660;if(id<0||id>=660*425)continue;for(short h:storeys[id].z)if(h>-32000&&h<Z+30&&h>Z-600)best=std::max(best,float(h));}      // the highest road the eye is over
 if(best<-1e8f)return;for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){const int id=home+x+y*660;if(id>=0&&id<660*425)reach(id,0,0,best,100,-100);}
 while(!heap.empty()){std::pop_heap(heap.begin(),heap.end(),later);const Go g=heap.back();heap.pop_back();const float z=storeys[g.id].z[g.k];auto& m=mine[g.id];if(m.z<-32000){m.z=short(z);at.push_back(g.id);}m.high=std::max(m.high,short(z));
  if(g.way>300)continue;const int X=g.id%660,Y=g.id/660;
  for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)if((x||y)&&X+x>=0&&X+x<660&&Y+y>=0&&Y+y<425)reach((Y+y)*660+X+x,g.cost+(x&&y?11.3f:8.f),g.way+(x&&y?11.3f:8.f),z,x&&y?290.f:220.f,x&&y?-290.f:-220.f);}
}
// Where along its street each driven strip begins: tread, ruts and dirt are laid out by that length and run on over the joints. (By the place on the map every bend of
// a degree moved them by metres, and all tracks paused at every joint, in bars across the road.)
// Over a junction too: strips that go straight on into each other are one street, whichever way round they were written down.
struct Way{UINT k;float from,sign;UINT street;};static std::vector<Way> ways;static bool joined(UINT a,UINT b);      // from, sign: length = from + sign x way along this piece; streets: how long each of the file's strips is
static void measure(){
 ways.clear();std::vector<float> streets;struct End{float x,y,z,dx,dy;UINT strip;bool last;};std::vector<End> ends;UINT last=0;
 for(UINT k=0;k<all.size();k++){const Packed& p=all[k];if(p.half<=1000||p.wear<20000||(p.wear>48000&&p.wear<56000))continue;const float x=p.dx*.001f,y=p.dy*.001f,l=sqrtf(x*x+y*y),X=x/l,Y=y/l;
  if(ways.empty()||last+1!=k||!joined(k-1,k)){streets.push_back(0);ends.push_back({p.x,p.y,p.z*.01f,-X,-Y,UINT(streets.size()-1),false});ends.push_back({});}
  ways.push_back({k,streets.back(),1,UINT(streets.size()-1)});streets.back()+=l;ends.back()={p.x+x,p.y+y,(p.z+p.dz)*.01f,X,Y,UINT(streets.size()-1),true};last=k;}
 std::vector<UINT> row(ends.size());for(UINT i=0;i<row.size();i++)row[i]=i;std::sort(row.begin(),row.end(),[&](UINT a,UINT b){return ends[a].x<ends[b].x;});
 std::vector<int> on(ends.size(),-1);for(size_t i=0;i<row.size();i++){const End& a=ends[row[i]];float best=-.90f;if(on[row[i]]>=0)continue;int with=-1;
  for(int way:{-1,1})for(long long j=(long long)i+way;j>=0&&j<(long long)row.size();j+=way){const End& b=ends[row[size_t(j)]];if(fabsf(b.x-a.x)>.3f)break;if(fabsf(b.y-a.y)>.3f||fabsf(b.z-a.z)>.6f||b.strip==a.strip||on[row[size_t(j)]]>=0)continue;const float d=a.dx*b.dx+a.dy*b.dy;if(d<best){best=d;with=int(row[size_t(j)]);}}
  if(with>=0){on[row[i]]=with;on[size_t(with)]=int(row[i]);}}
 // Offsets in bakeLanes are per chain. Two ends at the same node can miss
 // laterally by a lane, even though the traffic and number of wheels agree.
 // Repair in place, before propagating street distances. The old 16 m index
 // remains conservative (nearby queries a 6 m halo, maximum shift 3 m).
 const bool continuousRuts=GetPrivateProfileIntA("Winter","ContinuousRoadRuts",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 T_softruts=GetPrivateProfileIntA("Winter","SoftRutEdges",0,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0?1.f:0.f;
 rutLimit=continuousRuts?1.15f:100.f;
 if(continuousRuts){
  auto beginWay=[&](UINT s){return std::lower_bound(ways.begin(),ways.end(),s,[](const Way& w,UINT i){return w.street<i;});};
  struct Path{UINT first,last;float x,y,side;};
  // Main wheel pairs have half width 300 mm. The other marks wander and
  // fade to zero at the ends. Never pull an unrelated turn into the join.
  auto paths=[&](const End& a,Path* out){
   auto it=beginWay(a.strip);const UINT lo=it->k,hi=(beginWay(a.strip+1)-1)->k;
   int n=0;
   for(UINT k=lo;k<all.size()&&(k<=hi||all[k].half<=1000);){
    if(k>hi&&all[k].half!=300){++k;continue;}
    const UINT first=k;
    if(k==lo)k=hi;
    else while(k+1<all.size()&&all[k+1].half==300&&fabsf(all[k].x+.001f*all[k].dx-all[k+1].x)<.03f&&fabsf(all[k].y+.001f*all[k].dy-all[k+1].y)<.03f)++k;
    const Piece p=all[a.last?k:first].open();float x=a.last?p.x1:p.x0,y=a.last?p.y1:p.y0;
    if(n==5||fabsf((a.last?p.z1:p.z0)-a.z)>.1f||sq(x-a.x)+sq(y-a.y)>36)return 0;
    out[n++]={first,k,x,y,(x-a.x)*a.dy-(y-a.y)*a.dx};++k;
   }
   std::sort(out+1,out+n,[](const Path& p,const Path& q){return p.side<q.side;});return n;
  };
  auto shift=[&](const Path& p,bool last,float dx,float dy,bool apply){
   float d=0;
   for(UINT i=0;i<=p.last-p.first&&d<24;i++){
    Packed& q=all[last?p.last-i:p.first+i];float a=smooth((24-d)/20);
    d+=.001f*sqrtf(sq(float(q.dx))+sq(float(q.dy)));float b=smooth((24-d)/20);
    if(last)std::swap(a,b);
    int x=q.dx+int(roundf(1000*(b-a)*dx)),y=q.dy+int(roundf(1000*(b-a)*dy));
    if(abs(x)>32767||abs(y)>32767||(!x&&!y))return false;
    if(apply){q.x+=a*dx;q.y+=a*dy;q.dx=short(x);q.dy=short(y);}
   }
   return d>=24;
  };
  for(size_t i=0;i<row.size();i++){
   const UINT u=row[i];const End& a=ends[u];if(on[u]>=0||streets[a.strip]<49)continue;
   for(size_t j=i+1;j<row.size();j++){
    const UINT v=row[j];const End& b=ends[v];const float dx=b.x-a.x,dy=b.y-a.y;
    if(dx>5.5f)break;
    if(on[v]>=0||a.strip==b.strip||streets[b.strip]<49||fabsf(dy)>5.5f||fabsf(a.z-b.z)>.35f||
       a.dx*b.dx+a.dy*b.dy>-.985f||fabsf(dx*a.dx+dy*a.dy)>.45f||fabsf(dx*b.dx+dy*b.dy)>.45f)continue;
    Path A[5],B[5];int n=paths(a,A);if(n<3||n!=paths(b,B))continue;
    const Packed& p=all[a.last?A[0].last:A[0].first];const Packed& q=all[b.last?B[0].last:B[0].first];
    if(p.wear!=q.wear||p.wear<=20000||abs(int(p.half)-q.half)>1000||dx*dx+dy*dy>sq(.001f*(p.half+q.half)))continue;
    auto movePair=[&](bool apply){
     for(int k=0;k<n;k++){
      const Path& l=A[k];const Path& r=B[k?n-k:0];const float x=.5f*(r.x-l.x),y=.5f*(r.y-l.y);
      if(x*x+y*y>9||!shift(l,a.last,x,y,apply)||!shift(r,b.last,-x,-y,apply))return false;
     }return true;
    };
    if(!movePair(false))continue;
    movePair(true);on[u]=v;on[v]=u;break;
   }
  }
  for(auto& w:ways){const Packed& p=all[w.k];float& d=streets[w.street];if(w.from==0)d=0;w.from=d;d+=sqrtf(sq(.001f*p.dx)+sq(.001f*p.dy));}
 }
 std::vector<float> at(streets.size(),0),sign(streets.size(),0);std::vector<UINT> todo;
 for(UINT k=0;k<streets.size();k++){if(sign[k]!=0)continue;sign[k]=1;at[k]=0;todo.push_back(k);
  while(!todo.empty()){const UINT c=todo.back();todo.pop_back();for(int e=0;e<2;e++){const int o=on[2*c+e];if(o<0)continue;const End& b=ends[size_t(o)];if(sign[b.strip]!=0)continue;
    const float here=at[c]+(e?sign[c]*streets[c]:0.f);sign[b.strip]=b.last==(e==1)?-sign[c]:sign[c];at[b.strip]=here-(b.last?sign[b.strip]*streets[b.strip]:0.f);todo.push_back(b.strip);}}}
 for(auto& w:ways){w.from=at[w.street]+sign[w.street]*w.from;w.sign=sign[w.street];}
 int linked=0;for(int o:on)linked+=o>=0;ways.shrink_to_fit();Log("winter lanes: %u pieces of %u driven strips, %d ends go on in another",UINT(ways.size()),UINT(streets.size()),linked);
}
// The file has one width and one traffic for each piece of a street. Read piece by piece they made a stair of every rut where a street
// narrows into a junction (all ruts jumped sideways every 1.4 m). Here neighbours share the value at their joint, and the ruts are
// placed by the width of the whole street: they run straight on while the driven strip narrows around them.
static bool joined(UINT a,UINT b){const Packed& p=all[a];const Packed& q=all[b];return p.half>1000&&q.half>1000&&p.wear>=20000&&q.wear>=20000&&!(p.wear>48000&&p.wear<56000)&&!(q.wear>48000&&q.wear<56000)&&(p.wear>56000)==(q.wear>56000)&&fabsf(p.x+p.dx*.001f-q.x)<.03f&&fabsf(p.y+p.dy*.001f-q.y)<.03f;}
static Piece smoothed(UINT k){
 Piece p=all[k].open();if(p.half<=1||p.wear<1)return p;{auto w=std::lower_bound(ways.begin(),ways.end(),k,[](const Way& a,UINT b){return a.k<b;});if(w!=ways.end()&&w->k==k){p.from=w->from;p.sign=w->sign;}}const float h=p.half,w=p.wear;
 if(k>0&&joined(k-1,k)){p.half=.5f*(h+all[k-1].half*.001f);p.wear=.5f*(w+all[k-1].wear*.00005f);}
 if(k+1<all.size()&&joined(k,k+1)){p.half1=.5f*(h+all[k+1].half*.001f);p.wear1=.5f*(w+all[k+1].wear*.00005f);}
 float way=0;for(UINT i=k;i>0&&way<12&&joined(i-1,i);i--){p.full=std::max(p.full,all[i-1].half*.001f);way+=sqrtf(sq(all[i-1].dx*.001f)+sq(all[i-1].dy*.001f));}
 way=0;for(UINT i=k;i+1<all.size()&&way<12&&joined(i,i+1);i++){p.full=std::max(p.full,all[i+1].half*.001f);way+=sqrtf(sq(all[i+1].dx*.001f)+sq(all[i+1].dy*.001f));}
 return p;
}
// A junction is felt some way up the streets that meet there: its crossings and their ramps lie outside the box itself.
static float reach(const Piece& p){return p.half>1?(p.wear<1?p.half+5.5f:std::max(p.half,p.half1)*1.3f+(p.wear>2.8f?6.5f:2)):1.1f;}
static bool nearby(float x0,float y0,float x1,float y1,std::vector<Piece>& out){      // true: a track reaches in here; the list also has streets a few metres off (beside)
 bool in9=false;out.clear();if(all.empty())return false;static thread_local std::vector<UINT> hit;hit.clear();
 for(int y=cell(y0-6);y<=cell(y1+6);y++)for(int x=cell(x0-6);x<=cell(x1+6);x++){const int q=x+y*cells;hit.insert(hit.end(),index.begin()+first[q],index.begin()+first[q+1]);}
 std::sort(hit.begin(),hit.end());hit.erase(std::unique(hit.begin(),hit.end()),hit.end());
 for(UINT k:hit){const Piece p=smoothed(k);const auto far9=[&](float r){return std::max(p.x0,p.x1)<x0-r||std::min(p.x0,p.x1)>x1+r||std::max(p.y0,p.y1)<y0-r||std::min(p.y0,p.y1)>y1+r;};const bool near9=!far9(reach(p));
  if(!near9&&(p.half<=1||p.wear<1||far9(p.full+6)))continue;in9|=near9;out.push_back(p);}
 return in9;
}
// 0..1: the driven width of a street ends within five metres of here, at this height. A plough leaves its bank only there: not along the edge of a promenade, a yard or a roof.
static float beside(float x,float y,float z,const std::vector<Piece>& list){
 float most=0;for(auto& p:list){if(p.half<=1||p.wear<1||kept(p.wear))continue;const float dx=p.x1-p.x0,dy=p.y1-p.y0,L=dx*dx+dy*dy,u=sat(((x-p.x0)*dx+(y-p.y0)*dy)/L),X=p.x0+dx*u-x,Y=p.y0+dy*u-y,off=sqrtf(X*X+Y*Y)-mix(p.half,p.half1,u);
  if(off<5.6f)most=std::max(most,smooth((5.6f-off)/1.6f)*smooth((.62f-fabsf(p.z0+(p.z1-p.z0)*u-z))/.20f));}      // the lanes know their height to a centimetre: up to a kerb, not up a wall
 return most;
}
// The pieces of a list that reach into a small square.
static void pick(const std::vector<Piece>& from,float x0,float y0,float x1,float y1,std::vector<Piece>& out,bool streets=false){      // streets: driven widths only, as far as beside() looks
 out.clear();for(auto& p:from){if(streets&&(p.half<=1||p.wear<1||kept(p.wear)))continue;const float r=streets?std::max(p.half,p.half1)+5.7f:reach(p);if(std::max(p.x0,p.x1)<x0-r||std::min(p.x0,p.x1)>x1+r||std::max(p.y0,p.y1)<y0-r||std::min(p.y0,p.y1)>y1+r)continue;
  // the box of a slanting piece is mostly empty: distance of the square's middle from its line
  const float dx=p.x1-p.x0,dy=p.y1-p.y0,L=sqrtf(dx*dx+dy*dy),X=.5f*(x0+x1),Y=.5f*(y0+y1);if(fabsf((X-p.x0)*dy-(Y-p.y0)*dx)>L*(r+.71f*(x1-x0)))continue;out.push_back(p);}
}
// cover 0..1 = how much the tyres have pressed here, all tracks together; in = metres inside the driven width, busy = how much
// traffic the street has, area = middle of a junction; s, a = across and along the nearest track, line = how much of its tread shows.
struct Roll{float cover=0,churn=0,s=0,a=0,line=0,area=0,in=-9,busy=0,bs=0,ba=0,cross=0,bs2=0,ba2=0,mix2=0,seam=1,half=2,road=0,drive=-9,deep=0,lone=0;};           // bs, ba = across and along the street, drive = metres inside the strip cars need, whatever the snow looks like there; deep = 0..1 nobody has ploughed this street
// step = spacing of the samples: a track narrower than that is averaged, so it fades with distance and never breaks into dashes
static Roll at(float x,float y,float z,float step,const std::vector<Piece>& list,bool taper=false){
 Roll r;if(list.empty())return r;const float wander=.52f*(noise(x*.083f+61,y*.083f-9)-.5f)+.20f*(noise(x*.29f-4,y*.29f+27)-.5f);float next=-90,past=9,ox=0,oy=0,nx=0,ny=0,nh=0,jag=-9,sway=-9,close=9,open=1,whole9=0,wide=0,cleared=-9,own=-90,edge=-9,ex=0,ey=0,eX=0,eY=0,room9=0,X9=0,Y9=0;bool twin9=false,same9=false;      // room9 = how far the ends of the own piece are, below 0 beyond them; twin9 = the next one is a lane beside it, same9 = the next piece of the same street
 for(auto& piece:list){const Piece* p=&piece;
  const float dx=p->x1-p->x0,dy=p->y1-p->y0,L=dx*dx+dy*dy,u=((x-p->x0)*dx+(y-p->y0)*dy)/L,run=sqrtf(L);const bool band=p->half>1&&p->wear>=1;
  // Pieces run into each other: no line across a street where one ends and the next begins, and the last one fades out.
  // Integrate a longer, quieter footprint across adjoining segments. Shares still sum to one.
  const float tip=taper?.9f:.5f;
  const float over=band?3.f/run:p->half>1?5.5f/run:(taper?.98f:.66f)/run,t9=p->half>1?0.f:u*run+(taper?.12f:.32f)*(noise(x*5.3f+3,y*5.3f-8)-.5f),with=p->half>1?1.f:std::max(0.f,std::min(t9+tip,run)-std::max(t9-tip,0.f))/(2*tip);if(u<-over||u>=1+over)continue;      // with = how much of this piece lies within half a metre: all pieces of a track together make one, however short (one of 10 cm pressed the snow twice, a dark bar across the lane)
  const float side=((x-p->x0)*dy-(y-p->y0)*dx)/sqrtf(L);float s=fabsf(p->half>1?side:side+wander);
  if(s>reach(piece)||fabsf(p->z0+(p->z1-p->z0)*sat(u)-z)>2.6f)continue;
  if(p->half>1&&kept(p->wear)){if(p->wear<2.4f){r.lone=std::max(r.lone,smooth((p->half-std::max(0.f,s)-.8f*std::max(0.f,std::max(-u,u-1)*run))*2.f));continue;}if(T_keep<.5f)continue;r.drive=std::max(r.drive,p->half-s-.8f*std::max(0.f,std::max(-u,u-1)*run));continue;}      // a place cars drive over that no street of the file covers: kept clear, nothing drawn on it
  if(band){                                      // the driven width of a street
   r.drive=std::max(r.drive,p->full-s-.8f*std::max(0.f,std::max(-u,u-1)*run));
   if(sway<-8)sway=1.7f*(noise(x*.17f+3,y*.17f)-.5f)+.8f*(noise(x*.61f,y*.61f+17)-.5f);
   const float past1=std::max(0.f,std::max(-u,u-1)*run),in=mix(p->half,p->half1,sat(u))-s+sway-(.5f+2.f*fabsf(p->half1-p->half)/run)*std::max(0.f,past1-.15f),snowed=p->wear>2.8f?1.f:0.f,b=(snowed>0?.12f:mix(p->wear,p->wear1,sat(u))-1)-.35f*past1;if(snowed>0){if(snowedIn())r.deep=std::max(r.deep,sat((mix(p->wear,p->wear1,sat(u))-3)*5.f)*smooth(1.6f-past1)*smooth((p->full+6.f-s)*.7f));}else cleared=std::max(cleared,in);/* beyond its end the neighbour counts */r.in=std::max(r.in,in);
   const float fit=in-40*std::max(0.f,std::max(-u,u-1))*sqrtf(L);          // in the wedge between two pieces the nearer one counts
   const float bs=p->sign*side,ba=p->from+p->sign*u*run,out=std::max(0.f,std::max(-u,u-1)*run);
   // Two lanes side by side are one street: no ridge of untouched snow stands in the gap between them.
   // Only beside each other: in a bend the pieces of one lane overlap too, and a groove a hand wide ran across the street at every joint (Snow1482 s48).
   if(out<=0){if(edge>-1&&in>-1&&fabsf(ex*dx+ey*dy)>.9f*run&&fabsf((p->x0-eX)*ey-(p->y0-eY)*ex)>.9f)r.in=std::max(r.in,std::min(edge,in)+.9f);if(in>edge){edge=in;ex=dx/run;ey=dy/run;eX=p->x0;eY=p->y0;}}
   // Where both ways of driving have a line of their own, two pieces cover the same ground for their whole length. That was taken for a bend, and the tracks stopped at a
   // straight line across the road until the next piece began (bridge to the north, 24 Dec). On the same line: the first one counts. Side by side: two lanes.
   const float ends9=std::min(u,1-u)*run;const bool kin9=own>-80&&fabsf(r.ba-ba)<.8f&&fabsf(r.bs-bs)<.8f,along9=!kin9&&room9>-.5f&&fabsf(ox*dx+oy*dy)>.97f*run;
   if(along9&&fabsf(fabsf(bs)-fabsf(r.bs))<.35f&&fabsf((p->x0-X9)*oy-(p->y0-Y9)*ox)<.35f+.05f*run){r.busy=std::max(r.busy,b);continue;}
   if(fit>own){if(own>next){next=own;nx=ox;ny=oy;nh=r.half;r.bs2=r.bs;r.ba2=r.ba;past=std::max(0.f,ends9);twin9=along9;same9=kin9;}own=fit;room9=ends9;X9=p->x0;Y9=p->y0;r.bs=bs;r.ba=ba;r.half=p->full;ox=dx/run;oy=dy/run;}
   else if(fit>next){next=fit;nx=dx/run;ny=dy/run;nh=p->full;r.bs2=bs;r.ba2=ba;past=out>0?out:std::max(0.f,room9);twin9=along9;same9=kin9;}r.busy=std::max(r.busy,b);continue;}
  if(p->half>1){
   const float len=sqrtf(L),in=std::min((p->half-s)/p->half,2.2f*std::min(u,1-u)*len/p->half);
   r.cross=std::max(r.cross,smooth((5.3f-std::max(s-p->half,std::max(-u,u-1)*len))*.5f));
   r.area=std::max(r.area,smooth((in-.05f+.8f*(noise(x*.21f+12,y*.21f)-.5f)+.3f*(noise(x*.9f,y*.9f+31)-.5f))*1.8f));continue;}
  if(jag<-8){jag=.10f*(noise(x*1.3f,y*1.3f)-.5f)+.05f*(noise(x*3.7f+9,y*3.7f)-.5f);wide=noise(x*.19f+40,y*.19f);}
  if(!taper&&s<p->half*1.35f)whole9+=with;          // a track that begins or ends does so over a metre and raggedly, not on a straight line across it
  if(s<close){close=s;r.line=smooth(1.35f-s/std::max(.1f,p->half))*sat(p->wear*1.5f);}
  // Snow gives way in a round-shouldered trough, never with a cut edge.
  const float swell=noise(x*.075f+p->half*50,y*.075f+13),half=p->half*(.50f+.55f*wide+.45f*swell),soft=std::max(.17f+.16f*wide,1.6f*step);
  float in=smooth((half+.5f*soft-s-jag)/soft);in*=std::min(1.f,2*half/soft*1.2f);
  if(taper)whole9+=with*sat(2*in);
  open*=powf(1-std::min(.97f,in*p->wear*(.28f+.62f*noise(x*.29f+p->half*90,y*.29f-7)+.70f*noise(x*.055f-p->half*70,y*.055f+4))),with);          // each track is stronger here and fainter there
  r.churn=std::max(r.churn,with*p->wear*smooth(1.25f-s*1.4f));
 }
  // Where the street bends two pieces meet, each with its own measure along the street: one runs over into the other, and what is drawn along it pauses.
  // A lane that only comes in from the side is no bend: the tracks of the street run on past it.
  if(!twin9&&next>own-60&&next>-80&&fabsf(ox*nx+oy*ny)>.55f&&fabsf(nh-r.half)<1.2f){r.mix2=.5f*sat(1-past/1.4f);r.seam=1-sat(same9?(fabsf(r.ba-r.ba2)-.25f)*4+(fabsf(r.bs-r.bs2)-.12f)*3:fabsf(r.ba-r.ba2)*6+fabsf(r.bs-r.bs2)*3)*(1-smooth(past/1.1f-.15f));}
  else if(next>-1&&own<2)r.seam=smooth(fabsf(own-next)*2.4f-.35f);          // each lane measures across itself: nothing is drawn along the line where they meet
  r.deep*=1-smooth((cleared+1.2f)*.6f);r.cover=1-open;
  if(taper&&whole9<1){const float fade=smooth(whole9);r.cover*=fade;r.churn*=fade;r.line*=fade;}
  r.s=r.bs;r.a=r.ba;
  // Half and half at the joint, from both sides: with a jump of 4 cm there the tread was squeezed into one cell of the mesh, a thin dark line across the lane.
  if(r.mix2>0&&fabsf(r.ba-r.ba2)<.6f&&fabsf(r.bs-r.bs2)<.4f){r.s=mix(r.bs,r.bs2,r.mix2);r.a=mix(r.ba,r.ba2,r.mix2);}
  if(own<-80)r.line=0;            // the grain runs along the street, one pattern for all its tracks
 r.line*=.72f*std::min(1.f,whole9)*sat(r.cover*2.2f)*(1-.7f*sat(r.area));return r;
}
}
static void Land::follow(){Lanes::follow();}
// How the wind has worked on the bed. eroded = metres taken off the open ground so far (mean), all of it lies in the lee.
// open = 0 while it snows .. 1 after a long dry spell or drizzle: then the traffic has worn the streets down to a grey film.
struct Weather{float loose=.06f,eroded=0,rate=0,blizzard=0,open=0,glaze=0;P wind={4.f,1.1f,0};int sector=0;};
static Weather climate;
// How wet the snow is, 0 = dry powder .. 1 = just above zero. VIWinter.ini WinterWetness; a blizzard is colder and drier than quiet snowfall.
static float wetness(){
 static float set=-1;if(set<0){char t[32]={};GetPrivateProfileStringA("Winter","WinterWetness","0.8",t,sizeof(t),(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());set=sat(float(atof(t)));Log("winter wetness %.2f",set);}
 return set*(1-.30f*sat(climate.blizzard));}
static P WindNow(){float s=sqrtf(climate.wind.x*climate.wind.x+climate.wind.y*climate.wind.y);return s>.5f?climate.wind*(1/s):P{.964f,.267f,0};}
// Shelter from the wind at a spot: up to 1 in the lee of a wall and at the foot of one facing it, 0 in the open.
template<class R> static float shelter(float x,float y,float z,R known){
 const P w=WindNow();float best=0;
 static const float reach[]={.5f,1.f,1.7f,2.6f,3.8f};
 // A narrow deck with open air on both sides has no wall to shelter it.
 auto shut=[&](P v){for(float d:{.8f,1.7f,2.6f})if(!known(x+v.x*d,y+v.y*d,z))return true;return false;};
 if((shut(w)&&shut(w*-1.f))||(shut({-w.y,w.x,0})&&shut({w.y,-w.x,0})))return 0;
 for(int k=0;k<5;k++){const float d=reach[k];
  if(!known(x-w.x*d,y-w.y*d,z)){best=std::max(best,1.f-.19f*d);break;}}
 // In front of a wall the wind digs a trench against it and heaps the snow a step further out.
 static const float foot[]={.4f,.9f,1.5f,2.3f},heap[]={-.55f,.15f,.62f,.30f};
 for(int k=0;k<4;k++)if(!known(x+w.x*foot[k],y+w.y*foot[k],z)){if(best<.3f)best=heap[k];break;}
 for(int k=0;k<2;k++){const float d=k?.9f:.45f;if(!known(x-w.y*d,y+w.x*d,z)||!known(x+w.y*d,y-w.x*d,z)){if(best>=0)best=std::max(best,.55f-.45f*d);break;}}
 return best;
}
// Undisturbed bed: rest factor of the place, soft undulation, and what the wind took or brought.
static float blanket(float x,float y,float scale,float factor,float lee,float z=-1e6f){
 if(factor<=0)return 0;
 // A roof that the ground draws (all that is seen from above): waves, drifts and swept strips worked out from the tops of the houses.
 float roof=0,groundWeight=0;
 if(factor<=1.17f&&T_roofs>.5f){
  const float r=Roofs::at(x,y,z);
  if(r>=0){
   roof=r*scale/.12f*std::min(1.f,factor);
   // At plaza level only the east 16 m sections admit roof drifts. Join the ordinary
   // bed at x=-160 and recover the full drift by the kerb. Feather the ends too.
   if(!Land::plazaDriftBlend||x< -160.f||x>=-157.f||y<=444.f||y>=516.f||fabsf(z-13.71f)>=.30f)return roof;
   groundWeight=smooth((-157.f-x)/3.f)*smooth((36.f-fabsf(y-480.f))*.25f)*smooth((.30f-fabsf(z-13.71f))*10.f);
  }
 }
 const float a=noise(x*.23f+y*.09f,y*.26f-x*.07f),b=noise(x*.83f-7.1f,y*.79f+3.3f),c=noise(x*2.1f,y*2.3f);
 float h=scale*factor*(.88f+.15f*a+.08f*b+.01f*c);
 // Lawns, parks and yards: nobody walks or drives there, so it lies knee-deep while streets and pavements stay shallow. WinterDeepParks=0: even everywhere.
 static float deep=-1;if(deep<0){char t[16]={};GetPrivateProfileStringA("Winter","WinterDeepParks","1",t,sizeof(t),(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());deep=std::min(1.5f,std::max(0.f,float(atof(t))));}
 const float lawn=sat((factor-1.17f)*14)*(factor>1.45f||(Land::rink&&x>-145&&x<-103&&y>457&&y<485)?0.f:deep);
 if(lawn>0)h+=lawn*smooth((scale-.045f)/.09f)*std::min(std::min(.27f,1.75f*scale),std::max(0.f,.45f-scale*factor))*(.84f+.22f*a+.10f*b);
 const float took=climate.eroded;
 if(took>.0005f){
  // Thinner, harder patches in the open, metres wide and without any direction; the same snow lies where it is sheltered.
  const float patch=smooth(noise(x*.21f+3,y*.21f-8)*2.1f-.45f),bare=std::min(std::min(climate.loose*.9f,h*.8f),took*(.45f+1.3f*patch));
  h-=bare*(1-sat(1.6f*lee));
  h=lee<0?h*(1+lee*std::min(1.f,took*28.f)):h+took*6.5f*lee*(.75f+.5f*b)*std::min(1.f,factor*2);
 }
 return groundWeight>0?mix(roof,h,groundWeight):h;
}
// Broken blocks of ploughed snow: height 0..1 of the piece at this point, tone = its own shade.
static float rubble(float x,float y,float& tone){
 const int i=down(x),j=down(y);float f1=9,f2=9;UINT id=0;float px=0,py=0;
 for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){
  const UINT k=UINT(i+a)*7919u+UINT(j+b)*104729u;const float cx=i+a+.12f+.76f*hash(k),cy=j+b+.12f+.76f*hash(k+77),d=sq(x-cx)+sq(y-cy);
  if(d<f1){f2=f1;f1=d;id=k;px=x-cx;py=y-cy;}else if(d<f2)f2=d;}
 const float edge=sqrtf(f2)-sqrtf(f1),top=.25f+.75f*hash(id+5);tone=hash(id+9);
 return sat(top*(1-.5f*(1-smooth(edge*3.2f)))*smooth(edge*5.5f+.12f)+.55f*(hash(id+11)-.5f)*px+.55f*(hash(id+13)-.5f)*py);
}
// Pieces that have rolled off a bank and been snowed in since: soft little mounds, each on its own, 6 to 22 cm wide, none where the grid is too coarse to
// draw it round. (Until 24 Dec a lattice of facets cut off at the same height: angular, flat-topped lumps, also far from any bank.)
static float strewn(float x,float y,float step,float many){
 constexpr float cs=.27f;const float X=x+.034f*(noise(x*9.f,y*9.f+3)-.5f),Y=y+.034f*(noise(x*9.f+17,y*9.f)-.5f);const int i=down(X/cs),j=down(Y/cs);float most=0;
 for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){const UINT k=UINT(i+a)*7349u+UINT(j+b)*92821u;if(hash(k)>many)continue;
  const float R=.030f+.080f*sq(hash(k+3)),fine=sat(R/(1.5f*step)-.35f);if(fine<=0)continue;
  const float u=X-(i+a+.15f+.7f*hash(k+1))*cs,v=Y-(j+b+.15f+.7f*hash(k+2))*cs,t=6.283f*hash(k+4),c=cosf(t),s=sinf(t),d=sqrtf(sq(u*c+v*s)+sq((v*c-u*s)*(1.1f+.5f*hash(k+5))));if(d>=1.5f*R)continue;
  most=std::max(most,fine*R*(.34f+.22f*hash(k+6))*smooth(1-d/(1.5f*R)));}
 return most;
}
// How much rim stands along a track here: 0 on stretches where it fell back in, up to 1.4 where it piled up.
static float ragged(float x,float y){
 const float a=smooth(noise(x*.71f+31,y*.71f-12)*2.3f-.62f),b=noise(x*3.9f-5,y*3.9f+23);
 return a*(.25f+1.15f*smooth(b*2.2f-.55f));
}
// Broken pieces of 1 to 6 cm lying on and beside a rim, metres high.
static float crumbs(float x,float y,float step){
 if(step>.05f)return 0;float t=0,u=0;const float a=rubble(x*14.f+3,y*14.f,t);float h=t>.50f?.030f*std::max(0.f,a-.34f):0;
 if(step<.03f){const float b=rubble(x*31.f,y*31.f+9,u);if(u>.45f)h=std::max(h,.014f*std::max(0.f,b-.30f));}return h;
}
// Places where somebody keeps the kerb free: a gate, a garage, a bus stop. beside = the snow shovelled out of it, to both sides.
static float driveway(float x,float y,float& beside){
 const float c=8.5f;const int i=down(x/c),j=down(y/c);float gap=0;
 for(int v=-1;v<2;v++)for(int u=-1;u<2;u++){const UINT k=UINT(i+u)*73856093u^UINT(j+v)*19349663u;if(hash(k+5)>.80f)continue;
  const float X=(i+u+.1f+.8f*hash(k+6))*c-x,Y=(j+v+.1f+.8f*hash(k+7))*c-y,d=sqrtf(X*X+Y*Y)-1.2f-.7f*hash(k+8);if(d>1.7f)continue;gap=std::max(gap,1-smooth(d/.42f));beside=std::max(beside,sat(1-fabsf(d-.85f)/.8f));}
 return gap;
}
#include "Wet.h"
// broken = share of loose clods on the surface; s, a = across and along the lane here, line = how much of its rolled grain shows
struct Bed{float h=0,slush=0,wet=0,packed=0,dirt=0,broken=0,s=0,a=0,line=0,foot=0,way=0,rut=0;};           // foot = how many people walk here, way = metres across their path
// What traffic, ploughs and people make of the bed at one place. step = sample spacing.
// pond = depth of the hollow in the road here, in centimetres to its brim; shore = the same a little to the side, for a ragged water's edge.
static Bed street(float x,float y,float h,float scale,float kerb,const Lanes::Roll& r,float step,float pond=0,float shore=0,BYTE* protectedRoad=nullptr){
 Bed o;o.h=h;
 if(h>0&&Land::aside(x,y)){                            // where people queue, sit and carry their skates: trodden thin, worn through in places, salt and grit on it
  const float a=noise(x*.62f+31,y*.62f),b=noise(x*2.9f,y*2.9f+17),worn=smooth((a*.75f+b*.25f)*3.2f-1.35f);
  o.h=h*(1-.62f*worn);o.packed=.70f+.25f*worn;o.foot=.55f+.40f*worn;o.dirt=.10f+.24f*worn;o.broken=.25f*smooth(b*2.6f-1.1f)*(1-worn);return o;}
 if(h<=0||(kerb<-90&&(r.drive<=.05f||T_keep<.5f)))return o;if(kerb<-90)kerb=1.3f;if(kerb>0){o.s=r.s;o.a=r.a;o.line=r.line;}
 // Where cars drive no bank, no meadow and no pavement counts, whatever the survey calls the ground there: at the mouths of streets the kerb line of the survey runs straight across, and the plough's bank
 // stood knee-high in the way of the traffic (Deezy, 24 Dec; 3000 places in the city, tools/winter/checkDriven.py).
 const float clear=T_keep>.5f?smooth((r.drive-.05f)*2.f):0;if(clear>0){h=std::min(h,mix(h,scale,clear));if(kerb<1.3f)kerb=std::max(kerb,mix(kerb,1.3f,clear));}
 const float deep9=r.deep*sat(kerb*3.f);const float way=noise(x*.115f+3,y*.115f-6),fine=noise(x*.61f-4,y*.61f+13);
 const float damp=wetness(),fresh=sat(climate.rate*900.f)*(1-.45f*damp),
  op=std::max(sat(climate.open*(.55f+.80f*r.busy)),.40f*sq(sat(r.busy*1.2f))*damp*(1-.8f*fresh));       // the wheels of an avenue keep their bands wet in anything but a storm
 if(kerb>0){
  const float road=smooth(.5f+(r.in-.5f)/std::max(1.3f,1.2f*step)),k=sat(r.area),driven=std::max(road,.9f*k),tyre=r.cover;
  const float patch=noise(x*.23f+21,y*.23f+5),heap=smooth(noise(x*.67f+15,y*.67f-44)*2.4f-.7f);
  const float crumb=step<.13f?noise(x*6.3f,y*6.3f)-.5f:0,along9=road*(1-k)*r.seam;       // where one way of driving rules, nothing runs across it
  auto drawn=[&](float f,float lx,float ly,float sf,float af,float o9){return along9>.98f?noise(r.bs*sf+o9,r.ba*af)-.5f:along9<.02f?noise(x*f+lx,y*f+ly)-.5f:mix(noise(x*f+lx,y*f+ly),noise(r.bs*sf+o9,r.ba*af),along9)-.5f;};
  const float lumpy=step<.5f?drawn(2.1f,11,0,2.7f,.21f,11):0;
  const float wind1=.5f*noise(x*.13f+8,y*.13f);auto lines=[&](float s,float a){const float slip=4.3f*noise(s*1.7f+50,3.5f);return .55f*noise(s*1.9f+7+3*wind1,a*.21f+slip)+.45f*noise(s*4.3f+5*wind1,a*.56f+40-.8f*slip)-.5f;};
  const float streak=step<.3f?road*(1-k)*(r.mix2>.01f?mix(lines(r.bs,r.ba),lines(r.bs2,r.ba2),r.mix2):lines(r.bs,r.ba)):0;       // everything a street full of tyres leaves runs along it
  // While it snows the whole street is white. Traffic settles it a little and leaves wide shallow bands with round shoulders.
  const float crush=driven*sat(op*1.45f)*(.55f+.75f*fine);         // a street in use has no banks between its ruts: what lies there is crushed flat, grey and full of holes
  float hs=h*(1-std::min(.78f,driven*(.24f+.22f*patch*(.4f+r.busy))+.52f*crush))+driven*(.018f*(noise(x*.47f+30,y*.47f)-.5f)+.010f*lumpy*(.5f+patch)+(step<.26f?.010f*drawn(5.1f,0,3,7.3f,.62f,3):0)+.007f*crumb);
  // Between the ruts lies what the wheels threw out: matt crushed snow with crumbs and plates. Where it meets a rut the edge is torn and pushed up, never a slope.
  // Torn spots follow the lane and lean across it: on the map's own grid, 37 cm, every spot of a street that runs due north ended in a straight line across the lane.
  auto tear=[&](float f,float g,float o9){auto at=[&](float u,float v){return noise(u*f+v*g*.6f+o9,v*g-u*f*.45f+o9);};return (along9>.98f?at(r.bs,r.ba):along9<.02f?at(x,y):mix(at(x,y),at(r.bs,r.ba),along9))-.5f;};
  const float torn=step<.26f?.62f*tear(2.7f,.80f,6)+(step<.13f?.46f*tear(7.1f,2.6f,4):0):0,rut=smooth((tyre+torn*smooth(4.2f*tyre-.45f)*sat(6*(1.1f-tyre))-.22f)*std::min(1.9f,.32f/step));
  hs-=std::min(.034f,hs*.36f)*mix(tyre,rut,.6f)*(.80f+.4f*fine);
  hs+=std::min(.011f,hs*.13f)*4*rut*(1-rut)*(1-.6f*k)*smooth((step<.26f?noise(x*6.7f-9,y*6.7f):.5f)*2.6f-.65f);
  hs+=std::min(.012f,h*.12f)*driven*heap*sat(5.f*tyre*(.45f-tyre))*(1-.7f*along9);
  hs+=.007f*streak;
  // Single cars that did not keep to a lane: narrow, sharp, with a flat rolled floor and a rim broken into lumps. They drift across the
  // soft bands of the others, come and go, and are what makes a street look driven on instead of combed.
  float cut=0,rim1=0,thin9=0;
  if(road>.25f&&k<.8f&&r.seam>.05f){
   // A wider approach must not spread the same wandering wheel pair apart at a join.
   const float wide1=std::min(Lanes::rutLimit,std::max(.5f,r.half-1.5f)),soft=std::max((T_softruts>.5f?.18f:.055f),1.5f*step),wob=(T_softruts>.5f?.105f:.035f)*(noise(x*2.3f,y*2.3f+5)-.5f),thin=std::min(1.f,.21f/soft);
   for(int j=0;j<4;j++){
    const float on=smooth((noise(r.ba*.031f+j*13.7f,j*5.3f+1)-.36f)*4.5f)*r.seam*road*(1-k);if(on<.03f)continue;
    const float mid=(noise(r.ba*.027f+j*41.7f,j*9.1f+2)*2.5f-1.25f+.34f*(noise(r.ba*.11f+j*17.3f,j*3.7f)-.5f))*wide1,d=fabsf(fabsf(r.bs-mid)-.77f),in=smooth((.105f+.5f*soft-d+wob)/soft)*thin*on;
    cut=std::max(cut,in);rim1=std::max(rim1,(1-in)*sat(1-(d-.10f)/.13f)*on);}
   // Keep a low shoulder between the lumps even where the old mask went to zero.
   const float bits=smooth(noise(x*7.3f+3,y*7.3f)*(T_softruts>.5f?1.15f:2.6f)+(T_softruts>.5f?.20f:-1.f));
   hs-=std::min(.036f,hs*(T_softruts>.5f?.22f:.50f))*cut*(1-.45f*tyre);hs+=std::min(.020f,hs*.2f)*rim1*bits*(step<.13f?1.f:.4f);rim1*=bits;
  }
  float ps=std::max(.78f*tyre,.19f*driven+.25f*std::max(0.f,-streak)),ds=.20f*std::max(0.f,-streak)+driven*(.03f+.06f*patch*(.4f+r.busy))+tyre*(.13f+.13f*fine*(.5f+.6f*r.busy)),bs=.55f*heap*sat(5.f*tyre*(.5f-tyre))*driven;
  ps=std::max(ps,std::max(.85f*cut,.58f*crush));ds+=.04f*cut+.07f*crush;bs=std::max(bs,.62f*rim1);o.line=std::max(o.line,.85f*cut);
  thin9=.42f*smooth(-4.6f*streak-.30f)*(1-.5f*k);const float gash=std::max(std::max(rut,cut),thin9),bare1=1-.55f*fresh;o.rut=driven*gash*(1-.25f*fresh);
  // The tread a tyre prints runs on for metres: the spots where the snow has torn out of a rut do not switch it off and on. In ragged spots it flashed at 100 km/h, 46 cm of road from one picture to the next.
  o.line=std::max(.30f*o.line,.80f*driven*(1-.25f*fresh)*std::max(std::max(smooth((tyre-.22f)*1.9f),cut),thin9));
  bs=std::max(bs,bare1*.62f*std::min(1.f,driven*(1-gash)*(.10f+.10f*patch)+.95f*4*gash*(1-gash)*(1-.5f*k)+.95f*(1-gash)*smooth(tyre*6-.35f)*smooth(patch*2.2f-.45f)));o.wet=std::max(o.wet,o.rut*(.22f+.42f*damp));
  if(k>0){                                       // crossing: trodden and driven every way, rough, with loose crumbs lying along its rim
   const float rough=.55f*lumpy+.45f*(step<.26f?noise(x*4.7f-3,y*4.7f)-.5f:0);hs=std::max(hs*.5f,hs+k*(1-.6f*tyre)*(.034f*rough-.008f));
   ps=std::max(ps,k*(.22f+.40f*sat(-3.f*rough)));ds+=k*.10f*patch;const float rim=4*k*(1-k);bs=std::max(bs,.42f*smooth(rim*1.6f-.55f)*heap*smooth(noise(x*1.7f+5,y*1.7f)*2.4f-.6f));}
  hs=std::max(hs,h*std::min(.30f,h*7.f));              // unevenness never digs through snow that lies there; a dusting does wear away
  h=hs;o.packed=ps;o.dirt=ds*(1-.25f*fresh);         // a storm street is brown-grey crushed snow in long stripes, never grey paint
  o.broken=bs;
  // Without new snow the wheels wear it down, their own bands first: thin grey slush, the road shining through, white only at the edges.
  const float worn=driven*smooth(1.55f*op-1.62f+.95f*mix(tyre,std::max(rut,std::max(.8f*cut,.7f*thin9)),.45f)+.95f*(patch-.5f)+.62f*(fine-.5f)+.70f*torn*sat(3*tyre+.7f*crush)+.30f*crush*(.15f+.85f*sat(r.busy))*(.40f+1.2f*patch));      // white packed snow; only the busiest tracks wear through
  if(worn>.004f){
   const float film=sat(1.0f+.40f*(patch-.5f)+.25f*(fine-.5f)+.15f*lumpy+1.0f*streak-.50f*tyre-.08f*r.busy*op),s=std::min(1-.74f*film,.34f+.24f*r.busy);
   if(T_bare>.5f){h=mix(h,.003f+.013f*film,worn);o.slush=s*worn;o.wet=std::max(worn,.30f*damp*sat(4*worn*(1-worn)));o.packed*=1-worn;o.dirt=mix(o.dirt,.16f*film,worn);o.broken=std::max(mix(o.broken,.05f*film*heap,worn),1.7f*worn*(1-worn));o.line=mix(o.line,.46f*road,worn);o.rut*=1-worn;}
   // The road never shows: black patches with a crumbly rim, up to 1.5 m, lay in every lane (Snow1482). Where most cars drive it is pressed to thin grey ice, and it runs out softly.
   else{h=mix(h,std::max(.016f,.45f*h),worn);o.wet=std::max(o.wet,.18f*worn);o.packed=std::max(o.packed,.70f*worn);o.dirt=mix(o.dirt,.13f+.05f*fine,worn);o.broken*=1-.8f*worn;o.line=std::max(o.line,.55f*road*worn);}
  }
  // Everything a street leaves is smeared along the way the cars go: half see-through slush in streaks of 4 to 15 cm, the narrower ones are in the material.
  if(driven>.02f&&step<.6f){
   const float nearRut=driven*(1-.55f*k)*std::max(.30f,smooth(3.4f*tyre+.9f*cut+.6f*thin9)),smear=step<.26f?.55f*noise(r.bs*2.7f+9,r.ba*.95f)+(step<.13f?.45f*noise(r.bs*6.3f,r.ba*2.6f+3):.225f):.5f;
   const float film9=nearRut*(1-.45f*fresh)*(.03f+.72f*smooth((smear-.45f)*4.2f))*(.55f+.45f*sat(op*1.6f));
   o.slush=std::max(o.slush,(T_bare>.5f?.24f:.13f)*film9);o.wet=std::max(o.wet,.30f*film9);h=std::max(.35f*h,h-.010f*film9*(1-worn)+.004f*nearRut*(smear-.5f));
   o.line=std::max(o.line,driven*(1-.8f*k)*(.11f+.09f*nearRut));}
  // Black ice: at night the bare wet asphalt freezes over. packed marks frozen water for the shader.
  if(climate.glaze>0&&worn>.05f){
   // It is the worn tracks that freeze, not the slush beside them: long, broken along the lane, in some places wide enough to join.
   const float where=.42f*noise(x*.151f+y*.107f-33,y*.158f-x*.113f+8)+.58f*noise(x*.43f+y*.31f,y*.47f-x*.29f-12);
   const float glass=climate.glaze*smooth((o.slush-.60f+.85f*(where-.5f)+.16f*(fine-.5f)+.30f*crumb+.06f*lumpy)*3.4f);
   if(glass>.01f&&T_bare<.5f){h=mix(h,std::max(.016f,.8f*h),glass);o.packed=std::max(o.packed,.95f*glass);o.dirt=mix(o.dirt,.10f,glass);o.broken*=1-glass;}      // under T_bare 0 no asphalt shows, so none can freeze: a smooth floor of grey ice
   else if(glass>.01f){h=mix(h,.004f,glass);o.slush=std::max(o.slush,.97f*glass);o.wet=std::max(o.wet,glass);o.packed=std::max(o.packed,glass);o.dirt*=1-glass;o.broken*=1-glass;o.line*=1-.7f*glass;}
  }
  // At the ramps of a crossing slush stands even while it snows: a dark field some metres long, trodden and driven through.
  const float melted=smooth(op*2.4f-.5f)*smooth(damp*2.2f),ramp=sat(r.cross)*smooth((2.9f-kerb)/1.3f)*smooth((noise(x*.17f+40,y*.17f-22)-.43f)*4.5f+.35f*crumb)*smooth(damp*1.7f)*sat(scale*16-.3f);
  if(!Wet::ids.empty()&&Wet::lakes()){if(ramp>.01f){const float wade=(T_bare>.5f?.70f:.20f)*ramp;h=mix(h,.014f+.012f*lumpy,wade);o.slush=std::max(o.slush,.62f*wade);o.wet=std::max(o.wet,.85f*wade);o.packed*=1-wade;o.dirt=mix(o.dirt,.34f,wade);o.line*=1-wade;o.broken=std::max(o.broken,.30f*4*wade*(1-wade));}}
  else if(melted>.01f||ramp>.01f){
   const float bow=.30f*(noise(x*.9f+7,y*.9f-3)-.5f)+.10f*(noise(x*3.1f,y*3.1f+9)-.5f),where=(noise(x*.105f+61,y*.105f-17)-.60f+.22f*damp)*5.f;
   const float pool=melted*std::max(smooth(where)*smooth((.62f-fabsf(kerb-.92f)+bow)*3.2f),.6f*k*smooth((noise(x*.38f-31,y*.38f+12)-.74f+.12f*damp)*3.f+bow)),wade=(T_bare>.5f?.88f:.20f)*ramp;
   o.wet=std::max(o.wet,.9f*melted*smooth(where+.25f)*smooth((.95f-fabsf(kerb-.92f)+bow)*3.f));       // the snow round it is soaked
   if(wade>.01f){h=mix(h,.012f+.010f*lumpy,wade);o.slush=std::max(o.slush,.80f*wade);o.wet=std::max(o.wet,.85f*wade);o.packed*=1-wade;o.dirt=mix(o.dirt,.30f,wade);o.line*=1-wade;o.broken=std::max(o.broken,.30f*4*wade*(1-wade));}
   if(pool>.01f&&T_bare>.5f){h=mix(h,.005f,pool);o.slush=std::max(o.slush,pool);o.wet=std::max(o.wet,smooth(pool*2.4f));o.dirt*=1-.5f*pool;o.line*=1-pool;}
  }
  // Slush lakes: water stands level in the real hollows of the street, grey-brown, with floes of slush on it and soaked snow round it.
  if(pond+shore>0&&Wet::lakes()){
   const float full=sat(scale*16-.3f),low=Wet::missing(damp,melted)+20*(1-full),deep=pond-low,edge=1.1f*(noise(x*.9f+7,y*.9f-3)-.5f)+(step<.26f?.7f*(noise(x*3.7f,y*3.7f+9)-.5f):0),in=smooth(shore*(.55f+.42f*edge)),lake=in*smooth((shore-low+edge-.5f)/1.2f)*smooth((shore+edge-4.7f)/1.5f),soft=in*smooth((shore-low+edge+2.4f)/2.2f);          /* in: nothing left where the hollow ends, or the soaked snow stops on a ruler line. A hollow under 5 cm holds only soaked snow, no open water: a film on the bare asphalt read as a hole in the snow (Snow1481 s48) */
   // No open water, no soaked slush: both read as holes torn into deep snow, flat asphalt with a hard edge (Snow1611 s08), and every wheel in the soaked snow drew the road free (s13). The hollow is filled with snow
   // that has settled wet and frozen: a little lower, pressed, a shade greyer, and it runs out over a metre of uneven ground.
   if(T_bare<.5f){const float sunk=full*smooth((shore+.9f*edge)*.16f)*(.45f+.55f*patch);
    if(sunk>.01f){h=mix(h,std::max(std::min(h,.022f),.72f*h),sunk);o.packed=std::max(o.packed,.55f*sunk);o.dirt=std::max(o.dirt,.12f*sunk);o.wet=std::max(o.wet,.30f*sunk);}}
   else if(soft>.01f){
    const float calm=1-sat(tyre*1.2f),wx=.9f*(noise(x*1.1f+40,y*1.1f)-.5f),wy=.9f*(noise(x*1.1f,y*1.1f-23)-.5f),blot=.62f*noise(x*.93f+y*.88f+3+wx,y*.91f-x*.86f-8+wy)+.38f*(step<.5f?noise(x*3.1f-y*3.6f+wy,y*3.2f+x*3.5f+2-wx):.5f);
    const float floe=smooth((blot-.60f+.13f*(1-melted)+.05f*calm-.022f*std::max(0.f,deep-2))*9.f),frozen=climate.glaze*calm*smooth((noise(x*.55f+17,y*.55f)-.30f)*5.f);
    h=mix(h,std::min(h,.45f*h+.006f),soft*(1-lake));o.wet=std::max(o.wet,soft);o.slush=std::max(o.slush,.30f*soft*(1-lake));o.packed*=1-soft;
    h=mix(h,std::max(.004f,deep*.01f)+floe*(.015f+.012f*lumpy),lake);o.slush=mix(o.slush,mix(1.f,.37f,floe),lake);o.dirt=mix(o.dirt,mix(sat(.42f+.07f*deep),.30f,floe),lake);
    o.packed=std::max(o.packed,frozen*lake*(1-floe));o.broken=mix(o.broken,step<.13f?1.2f*floe*(1-floe):0.f,lake);o.line*=1-lake;}
  }
  o.line*=r.seam;
  // A quiet street the plough has not been in: even snow from kerb to kerb, the kerb hardly to be seen, a few narrow ruts with a soft crown between them, and here and there a low heap at the side
  // where somebody has dug out his car (ORDER20, wanted by Deezy).
  if(deep9>.01f){
   const float ruts=smooth(tyre*1.9f-.22f+.30f*(step<.26f?noise(x*2.3f+15,y*2.3f)-.5f:0)),full=std::min(.25f,1.32f*scale)*(.88f+.17f*way+.09f*fine),side=smooth(1-fabsf(kerb-1.15f)/1.05f)*smooth((.65f*noise(x*.17f+44,y*.17f-8)+.35f*noise(x*.55f-21,y*.55f+6)-.62f)*7.f)*(1-clear)*(1-ruts),rim=4*ruts*(1-ruts);
   const float hd=full*(1-.62f*ruts)+rim*(.008f+.020f*smooth(fine*2.6f-.8f))*sat(scale*12)+side*std::min(.24f,1.5f*scale)*(.75f+.5f*fine);
   h=mix(h,hd,deep9);const float left=1-deep9;o.slush*=left;o.wet*=1-.85f*deep9;o.dirt=mix(o.dirt,.04f+.07f*ruts,deep9);o.packed=mix(o.packed,.80f*ruts,deep9);o.broken=mix(o.broken,.55f*rim+.35f*side,deep9);o.line=mix(o.line,.62f*ruts*r.seam,deep9);o.rut=mix(o.rut,.45f*ruts,deep9);
  }
 }
 // The plough's bank along the kerb, knee-high on the avenues, lower in side streets, cut steeper towards the street, clean on top and grey
 // along its foot. It stops at crossings and driveways, where the shovelled snow stands a little higher on both sides.
 // Height, width, line and slopes each wander by themselves over 1 to 20 metres, and the pieces come in four sizes, single or in heaps: with one
 // lattice of lumps on one profile it lay along the street like a braided rope (Snow1145).
 const float busy=sat(r.busy*1.25f),bw=mix(.46f,.66f,busy)+.24f*way;float open=0,bank=0,stands=0;
 if(r.road>.02f&&kerb>-90&&kerb>-2.6f*bw-1.2f*step-.4f&&kerb<2.f*bw+.8f*step+.5f){
  const float n1=noise(x*.052f+71,y*.052f+9),n2=noise(x*.157f+y*.031f-13,y*.149f-x*.037f+27),n3=noise(x*.39f-y*.17f+33,y*.41f+x*.15f-5),n4=noise(x*1.05f+y*.37f-7,y*1.09f-x*.41f+19);
  const float much=smooth((.42f*n1+.34f*n2+.24f*n3-.5f)*3.1f+.5f),wide=smooth((.50f*noise(x*.083f-40,y*.083f+6)+.30f*noise(x*.27f+y*.09f+2,y*.27f-x*.08f)+.20f*n4-.5f)*3.f+.5f),slid=smooth((noise(x*.33f+y*.11f+90,y*.31f-x*.12f-44)-.66f)*6.f);
  const float q=kerb-.12f+.62f*(noise(x*.19f+58,y*.19f-3)-.5f)+.30f*(n3-.5f)+.17f*(noise(x*1.7f-y*.6f,y*1.6f+x*.5f+31)-.5f);
  float beside=0;const float gap=driveway(x,y,beside);open=r.road*(1-clear)*(1-r.lone)*(1-r.deep)*(1-.9f*smooth(r.cover*3.5f-.35f))*(1-smooth(r.cross*2.6f-.40f))*(1-gap)*smooth((noise(x*.061f+17,y*.061f+2)-mix(.34f,.21f,busy))*4.5f)*(1-.72f*smooth((noise(x*.44f-61,y*.44f+12)-.72f)*4.f));      // the last: somebody has stepped through. Both run out over metres: a row that broke off within 20 cm looked cut (South Bohan railway)
  const float w=std::max(bw*(.58f+.80f*wide)*(1+.45f*slid),.62f*step),steep=noise(x*.23f+7,y*.23f+66),gentle=noise(x*.17f-29,y*.17f+3),flat=.30f*sq(noise(x*.29f+4,y*.29f-37));
  const float high=std::min(3.1f*scale,std::min(.75f,.37f+1.1f*std::max(0.f,scale-.13f))),top=high*mix(.80f,1.f,busy)*(.58f+.92f*much)*(1-.30f*slid)*open*(1+.22f*beside),tall=bw*(.58f+.80f*wide)/w*top*(1+.45f*slid),run9=tall*1.25f/w;stands=smooth((top-.07f)*9.f);      // a high piece needs its foot: loose snow stands no steeper than about 50 degrees
  const float body=q>0?1-smooth((q/w-.5f*flat)/std::max(run9,mix(.66f,1.30f,steep))):1-smooth((-q/w-flat)/std::max(run9,mix(1.00f,1.85f,gentle)));
  if(body>0&&open>0){bank=smooth(body*2.2f)*open;
   const float soft=smooth((climate.loose-.09f)*7.f);
   float tone=n4,lumps=0;const float heap9=smooth((.6f*noise(x*.55f+y*.2f-3,y*.51f-x*.23f+81)+.4f*n4-.46f)*4.2f);      // where the pieces lie; between those the snow is blown smooth
   if(step<.26f){
    const float wx=.16f*(noise(x*2.3f+5,y*2.3f)-.5f),wy=.16f*(noise(x*2.3f-9,y*2.3f+4)-.5f),X=x+wx,Y=y+wy;float t=0;      // each size on a lattice of its own that lies at another angle; most places of it stay empty
    float b=rubble(X*1.06f+Y*.52f,Y*1.06f-X*.52f,t);if(t>.68f-.20f*heap9){lumps=.150f*b*(.45f+.85f*hash(UINT(t*65535)));tone=mix(tone,t,.5f);}
    b=rubble(X*1.31f-Y*2.23f+7,Y*1.31f+X*2.23f,t);if(t>.74f-.42f*heap9)lumps=std::max(lumps,.6f*lumps+.088f*b*(.4f+.9f*hash(UINT(t*65535))));
    if(step<.13f){b=rubble(X*5.6f+Y*2.1f,Y*5.6f-X*2.1f+3,t);if(t>.80f-.45f*heap9)lumps=std::max(lumps,.7f*lumps+.046f*b);}
    if(step<.05f){b=rubble(X*7.1f-Y*9.7f,Y*7.1f+X*9.7f,t);if(t>.62f-.25f*heap9)lumps+=.017f*b;}
    lumps*=std::min(1.15f,high/.34f)*sat(body*3.f)*open*(.35f+.65f*sat(top/(.6f*high)))*(1-.55f*soft);
   }
   const float rise=tall*(sq(body)*.35f+body*.65f)*(.90f+.24f*(n4-.5f)+(step<.26f?.10f*(noise(x*3.1f+2,y*3.1f-6)-.5f):0))+lumps;
   o.broken=std::max(o.broken,.70f*(1-.9f*sat(o.slush*1.4f))*sat(body*2.2f)*open*(.30f+.70f*sat(q*1.6f+.3f))*(.30f+.70f*std::max(heap9,sat(lumps*14.f)))*(1-.85f*soft));
   if(rise>h*.5f){if(protectedRoad)*protectedRoad=1;const float k=smooth((rise-h*.5f)/(.4f*scale+.01f)),foot=sat(q*2.4f+.45f)*smooth((.23f-rise)/.15f);h=std::max(h,h*.45f+rise);
    o.dirt=mix(o.dirt,(.02f+(T_bare>.5f?.70f:.30f*(step<.13f?.35f+1.1f*smooth(noise(x*7.3f+3,y*7.3f)*3.2f-1.4f):.75f))*foot*(.55f+.75f*noise(x*.41f+60,y*.41f))*(.55f+.45f*busy)*(.45f+.95f*tone))*(1-.6f*fresh)*(1-.5f*soft),k);o.slush*=1-k;o.wet*=1-k;o.packed*=1-k;o.line*=1-k;}
  }
 }
 // Snow lies in the corner at the foot of the kerb stone, or its lit face shows as a line.
 if(kerb>-.22f&&kerb<std::max(.34f,1.3f*step))h+=std::min(.13f,.9f*scale)*(1-.9f*bank)*(kerb<0?smooth(1+kerb/.22f):sq(1-kerb/std::max(.34f,1.3f*step)))*(1-sat(o.slush*1.5f))*sat(scale*20-.3f);
 // Pieces that rolled off the bank towards the street
 if(kerb>.25f&&kerb<1.7f&&step<.13f&&(open=std::max(open,.6f*(1-smooth(r.cross*2.6f-.40f))))>0){
  const float some=smooth(noise(x*.83f+90,y*.83f)*2.8f-1.25f);
  if(some>.02f){if(stands>.02f){const float up=strewn(x,y,step,stands*some*.62f*sq(sat(1.25f-.66f*kerb)))*std::min(1.f,scale*12);h+=up;o.dirt=std::max(o.dirt,2.f*up);}
   o.broken=std::max(o.broken,.55f*some*open*sat(1.9f-kerb));}
 }
 // Untouched snow between the ways of a junction: the wheels round it throw grains over it, the wind has left low waves. Bare it read as a painted field (Snow1543 s03).
 if(kerb>.6f&&h>.03f){const float calm=sat(1-o.packed*2.6f)*sat((kerb-.6f)*1.4f);if(calm>.02f){
  const float spot=smooth(noise(x*.83f+y*.31f+17,y*.83f-x*.31f-5)*2.4f-.60f);o.broken=std::max(o.broken,calm*(.16f+.38f*spot));o.dirt=std::max(o.dirt,.05f*calm*spot);
  if(step<.26f)h+=calm*std::min(1.f,h*14)*(.016f*(noise(x*1.5f+y*.7f+3,y*1.5f-x*.7f)-.5f)+(step<.13f?.008f*(noise(x*4.7f-y*1.9f,y*4.7f+x*1.9f+8)-.5f):0));}}
 // The path people have trodden along the pavement, and single trails across anything
 o.way=kerb;
 if(kerb<-.9f){
  const float m=(kerb+2.35f+1.2f*(way-.5f))/.62f,tread=expf(-m*m)*(.72f+.28f*fine)*(1-.4f*fresh),rim=smooth(1-fabsf(fabsf(m)-1.35f)*2.2f)*smooth(noise(x*.8f+3,y*.8f)*2.4f-.7f);
  h*=1-.58f*tread;h+=std::min(.016f,h*.16f)*rim;o.packed=std::max(o.packed,.95f*tread);o.dirt=std::max(o.dirt,.27f*tread);o.foot=.95f*tread;o.broken=std::max(o.broken,.30f*rim);
 }
 if(step<.3f){
  const float u=noise(x*.071f+140,y*.071f-60),e=.35f,gx=noise((x+e)*.071f+140,y*.071f-60)-u,gy=noise(x*.071f+140,(y+e)*.071f-60)-u,slope=sqrtf(gx*gx+gy*gy)/e;
  if(slope>.008f){const float off=(u-.47f)/slope,on=smooth(1.5f-fabsf(off)/.30f)*smooth(noise(x*.043f-9,y*.043f+70)*4.f-1.5f)*(1-.5f*fresh);
   if(on>.05f&&on*.5f>o.foot){o.foot=.5f*on;o.way=off;o.packed=std::max(o.packed,.18f*on);h*=1-.10f*on;}}
 }
 o.h=h;return o;
}
