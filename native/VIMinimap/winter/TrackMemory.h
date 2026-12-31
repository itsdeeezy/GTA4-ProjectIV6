// What has been pressed into the snow stays there while Niko is away. The field itself (SnowField.h) holds the 5,000 square metres
// around him; every mark is also noted here in 24 bytes, a straight piece of a car's track as one note however long it is: about 2 MB for
// an hour or more. When he comes back, the builder thread presses the notes of a place into the field again, each with the snowfall sum
// of its own time, so everything that has come down since lies in it. Footprints, furrows, tyres, bodies, holes of explosions: all pass here.
// VIWinter.ini TrackMemory = 0: tracks are forgotten some 150 m behind him.
namespace TrackMemory {
struct Note{float x,y,at;short z,dx,dy;unsigned char kind,w,h,load;signed char meta;unsigned char last;};static_assert(sizeof(Note)==24);
static constexpr int room=87000,grid=512,step=16;                                  // cells of 16 m, 8 km across
static std::vector<Note> note;static int next=0,held=0,back=0,joined=0;static int want=-1;static bool full=false;
static std::vector<unsigned char> here;static std::vector<int> open,early;static std::vector<Note> queue;static size_t done=0;
// The field is full in a busy street (Star Junction: 5,120 square metres within a hundred metres). What had to make room there was gone although the place counted
// as present: when the player came back, the ruts stood in square pieces of a metre or two (Snow1321). Such squares are written down and filled again when they are near.
static std::unordered_set<long long> holes,mend;static int mended=0;static bool mending=false;
namespace Places{static void open(const Note& n,int i);static void close(int i);static void miss(long long k);static void forget();static bool work9(bool& busy);static void report();static void cover(const Note& n);static bool missing(int,int);static int torn(int,int);static float runsOut(int,int,int,int);}      // TrackPlaces.h
static void hole(long long k){if(T_field>.5f){Places::miss(k);return;}if(want>0&&holes.size()<20000)holes.insert(k>>14);}      // guard is held
static int cellOf(float v){return std::max(0,std::min(grid-1,down(v/step)+grid/2));}
static void forget(){note.clear();open.clear();early.clear();queue.clear();here.clear();holes.clear();next=held=0;done=0;full=false;Places::forget();}
static void add(const Note& n){int i=next;if(int(note.size())<room){note.push_back(n);i=int(note.size())-1;next=int(note.size())%room;}else{Places::close(next);i=next;note[next]=n;next=(next+1)%room;full=true;}Places::open(n,i);
 open.push_back(i);if(open.size()>96)open.erase(open.begin(),open.begin()+48);}
static void keep(const Record& r,float tall){                         // guard is held
 if(!want||replayAt>=0||(r.k!=9&&r.k!=10&&r.k!=11&&r.k!=25))return;if(note.capacity()<4096)note.reserve(4096);
 auto byte=[](float v){return (unsigned char)(std::min(255.f,std::max(0.f,v+.5f)));};auto cm=[](float v){return short(std::min(32000.f,std::max(-32000.f,v*100+(v<0?-.5f:.5f))));};
 Note n={r.a.x,r.a.y,laid,cm(r.a.z),0,0,(unsigned char)r.k,byte(r.w*50),byte(r.h*50),byte(r.alpha*200),(signed char)(std::min(127.f,std::max(-127.f,r.meta*50))),byte(r.k==25?r.last*50:tall*250)};                          // last = how deep the snow lay there
 if(r.k==10){
  const P d={r.b.x,r.b.y,0};const float half=r.h*.5f;n.x-=d.x*half;n.y-=d.y*half;n.dx=cm(d.x*r.h);n.dy=cm(d.y*r.h);n.h=0;
  // The same wheel a little further on, in the same direction: one longer note.
  for(int q=int(open.size())-1;q>=0;q--){Note& o=note[open[q]];if(o.kind!=10||o.w!=n.w||laid-o.at>.004f||abs(int(o.load)-int(n.load))>14)continue;
   const float ex=o.x+o.dx*.01f,ey=o.y+o.dy*.01f,gx=n.x-ex,gy=n.y-ey,L=sqrtf(sq(o.dx*.01f)+sq(o.dy*.01f));if(gx*gx+gy*gy>.36f||L>14||fabsf(o.z-n.z)>60)continue;
   const float ux=o.dx*.01f/L,uy=o.dy*.01f/L;if(ux*d.x+uy*d.y<.9985f||fabsf(gx*uy-gy*ux)>.05f)continue;
   o.dx=cm(n.x+n.dx*.01f-o.x);o.dy=cm(n.y+n.dy*.01f-o.y);o.last=std::max(o.last,n.last);Places::cover(n);joined++;return;}
 }else{n.dx=short(r.b.x*10000);n.dy=short(r.b.y*10000);
  if(r.k==25)for(int q=int(open.size())-1;q>=0;q--){Note& o=note[open[q]];if(o.kind==25&&sq(o.x-n.x)+sq(o.y-n.y)<.16f){n.w=std::max(n.w,o.w);n.h=std::max(n.h,o.h);n.load=std::max(n.load,o.load);n.x=o.x;n.y=o.y;o=n;Places::cover(n);return;}}}
 add(n);if(T_field<.5f&&(here.empty()||!here[cellOf(n.x)+cellOf(n.y)*grid]))early.push_back(open.back());
}
static int partsOf(const Note& n){if(n.kind!=10)return 1;const float dx=n.dx*.01f,dy=n.dy*.01f;return std::max(1,int(sqrtf(dx*dx+dy*dy)/.72f+.5f));}
static void put(const Note& n,int from,int to){            // guard is held; pieces from .. to of a tyre's track
 Record r={float(n.kind),{n.x,n.y,n.z*.01f},{},n.w*.02f,n.h*.02f,n.load/200.f,n.meta*.02f,n.kind==25?n.last*.02f:0.f};replayAt=n.at;replayTall=n.kind==25?0.f:n.last*.004f;
 if(n.kind==10){const float dx=n.dx*.01f,dy=n.dy*.01f,L=sqrtf(dx*dx+dy*dy);const int parts=std::max(1,int(L/.72f+.5f));r.b={dx/L,dy/L,0};r.h=L/parts+.02f;for(int i=from;i<std::min(parts,to);i++){r.a.x=n.x+dx*(i+.5f)/parts;r.a.y=n.y+dy*(i+.5f)/parts;float z,q;if(Land::peek(r.a.x,r.a.y,z,q))r.a.z=z;cut(r);}}
 else{r.b={n.dx*.0001f,n.dy*.0001f,0};if(n.kind==25)react(r);else cut(r);}
 replayAt=-1;replayTall=0;if(!from)back++;
}
static void init(){                                        // from the first packet on, before anything is pressed
 if(want>=0)return;char t[16]={};GetPrivateProfileStringA("Winter","TrackMemory","1",t,sizeof(t),(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());want=atoi(t)!=0;if(want){noted=keep;erase=forget;lost=hole;}
}
static const bool prepared=(prepare=init,true);
static bool gaps(float X,float Y){                         // guard is held; true: there are squares to fill again
 static float next=0;if(holes.empty()||now<next&&now>next-5)return false;next=now+1;mend.clear();
 for(auto k=holes.begin();k!=holes.end();){const float x=float((*k>>20)-100000)+.5f,y=float((*k&0xfffff)-100000)+.5f,d=sq(x-X)+sq(y-Y);const bool present=here[cellOf(x)+cellOf(y)*grid]==1;
  if(!present||d<sq(52.f)){if(present&&mend.size()<1500)mend.insert(*k);k=holes.erase(k);}else ++k;}
 return !mend.empty();
}
static void fill(const std::vector<Note>& note,bool full,int next,std::vector<Note>& queue){
 const int n=int(note.size());
 for(int k=0;k<n;k++){const Note& o=note[full?(next+k)%n:k];if(!o.kind||.6f*(laid-o.at)>(o.kind==25?.35f:.003f*o.last))continue;
  const float dx=o.kind==10?o.dx*.01f:0,dy=o.kind==10?o.dy*.01f:0,L=sqrtf(dx*dx+dy*dy);const int parts=1+int(L/.45f);bool on=false;
  for(int i=0;i<=parts&&!on;i++)for(int c=0;c<4&&!on;c++)on=mend.count(key3(down(o.x+dx*i/parts+(c&1?.4f:-.4f)),down(o.y+dy*i/parts+(c&2?.4f:-.4f)),0)>>14)!=0;
  if(on)queue.push_back(o);}
 mended+=int(mend.size());
}
// The same search as in restore(), but the notes are copied while the field is held and looked through afterwards: 21,000 notes were searched while the picture waited.
// What is pressed after the copy goes into the field by itself, because the places count as present (2) from that moment on.
static bool look(int& row){
 static std::vector<Note> copy;static std::vector<int> fresh_,was;static std::vector<Note> found;bool all=false,round=false;int from=0;const float X=homeX,Y=homeY;fresh_.clear();found.clear();
 {Behind l(3);if(!ready)return false;if(here.empty())here.assign(grid*grid,0);
  for(int k=0;k<8;k++){row=(row+1)%grid;for(int i=0;i<grid;i++)if(here[i+row*grid]&&sq((i-grid/2+.5f)*step-X)+sq((row-grid/2+.5f)*step-Y)>sq(150.f))here[i+row*grid]=0;}
  const int cx=cellOf(X),cy=cellOf(Y);
  for(int j=std::max(0,cy-7);j<=std::min(grid-1,cy+7);j++)for(int i=std::max(0,cx-7);i<=std::min(grid-1,cx+7);i++)if(!here[i+j*grid]&&sq((i-grid/2+.5f)*step-X)+sq((j-grid/2+.5f)*step-Y)<sq(108.f)){here[i+j*grid]=2;fresh_.push_back(i+j*grid);}
  queue.clear();done=0;mending=false;all=!fresh_.empty()&&!note.empty();
  if(!all){for(int i:fresh_)here[i]=1;if(!gaps(X,Y))return false;}
  copy.assign(note.begin(),note.end());round=full;from=next;was.clear();if(all)was.swap(early);}
 if(!all)fill(copy,round,from,found);
 else{static std::unordered_set<int> place;place.clear();place.insert(fresh_.begin(),fresh_.end());std::sort(was.begin(),was.end());const int n=int(copy.size());
  for(int k=0;k<n;k++){const int at=round?(from+k)%n:k;const Note& o=copy[at];if(!o.kind||.6f*(laid-o.at)>(o.kind==25?.35f:.003f*o.last))continue;
   const float mx=o.kind==10?o.x+o.dx*.005f:o.x,my=o.kind==10?o.y+o.dy*.005f:o.y;if(place.count(cellOf(mx)+cellOf(my)*grid)&&!std::binary_search(was.begin(),was.end(),at))found.push_back(o);}}
 Behind l(3);if(here.empty())return false;      // everything was forgotten meanwhile (a game loaded)
 queue.swap(found);done=0;mending=!all&&!queue.empty();for(int i:fresh_)if(here[i]==2)here[i]=1;return !queue.empty();
}
static bool restore(){                                     // the builder thread
 if(want<1)return false;static int row=0;{bool busy=false;if(Places::work9(busy))return busy;}
 if(T_giveway>.5f&&done>=queue.size()){if(!look(row))return false;}
 if(done>=queue.size()){
  const float X=homeX,Y=homeY;if(here.empty())here.assign(grid*grid,0);Behind l(3);if(!ready)return false;
  // Places far behind are given up, one strip of the grid at a time; places that come near again are collected.
  for(int k=0;k<8;k++){row=(row+1)%grid;for(int i=0;i<grid;i++)if(here[i+row*grid]&&sq((i-grid/2+.5f)*step-X)+sq((row-grid/2+.5f)*step-Y)>sq(150.f))here[i+row*grid]=0;}
  static std::vector<int> fresh_;fresh_.clear();const int cx=cellOf(X),cy=cellOf(Y);
  for(int j=std::max(0,cy-7);j<=std::min(grid-1,cy+7);j++)for(int i=std::max(0,cx-7);i<=std::min(grid-1,cx+7);i++)if(!here[i+j*grid]&&sq((i-grid/2+.5f)*step-X)+sq((j-grid/2+.5f)*step-Y)<sq(108.f)){here[i+j*grid]=2;fresh_.push_back(i+j*grid);}
  queue.clear();done=0;mending=false;if(fresh_.empty()||note.empty()){for(int i:fresh_)here[i]=1;if(!gaps(X,Y))return false;fill(note,full,next,queue);if(!(mending=!queue.empty()))return false;}
  else{
  const int n=int(note.size());for(int k=0;k<n;k++){const Note& o=note[full?(next+k)%n:k];if(.6f*(laid-o.at)>(o.kind==25?.35f:.003f*o.last))continue;
   const float mx=o.kind==10?o.x+o.dx*.005f:o.x,my=o.kind==10?o.y+o.dy*.005f:o.y;if(here[cellOf(mx)+cellOf(my)*grid]==2&&std::find(early.begin(),early.end(),full?(next+k)%n:k)==early.end())queue.push_back(o);}        // early = pressed before this place was looked up: it is in the field already
  early.clear();
  for(int i:fresh_)here[i]=1;if(queue.empty())return false;}
 }
 for(int k=0;k<24&&done<queue.size();k++){const Note& n=queue[done++];float z,q;
  for(float t:{0.f,.5f,1.f}){const float x=n.x+(n.kind==10?n.dx*.01f*t:(t-.5f)*2),y=n.y+(n.kind==10?n.dy*.01f*t:(t-.5f)*2);Land::read(x,y,z,q,Land::load);}
  const int all=partsOf(n),each=T_giveway>.5f?3:all;for(int i=0;i<all;i+=each){Behind l(2);if(!ready)return false;only=mending?&mend:nullptr;put(n,i,i+each);only=nullptr;}}
 return true;
}
static void report(){if(want>0&&T_field>.5f){Places::report();joined=back=0;return;}if(want>0)Log("track memory: %d notes, %.0f KB, %d pieces joined to others, %d put back; %d square metres in the field, %d of them filled again, %d wait",int(note.size()),note.capacity()*sizeof(Note)/1024.,joined,back,int(cursor),mended,int(holes.size()));joined=back=mended=0;}
}
