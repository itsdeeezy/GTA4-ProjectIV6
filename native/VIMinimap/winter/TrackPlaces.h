// Old tracks come back into a field that is full (tune word field). The city is divided into places of 16 m. Each knows which of its 256 square metres were ever pressed (had), which of
// them the field does not hold although the player is near (gone), and the notes that begin in it. So nothing has to search all 87,000 notes any more: one place at a time, the nearest
// first, is filled from the notes of the nine places around it, and of those only from the last three that crossed each 25 cm. What the field cannot hold is not begun (SnowField.h, worth):
// it comes to rest and the work does not grow with the time driven. Under FusionFix the card keeps its picture of a square that had to leave (TrackMap.h); from 34 m on that is enough.
namespace TrackMemory{namespace Places{
struct Place{unsigned short had[16]={},gone[16]={},done[16]={};int first=-1,final=-1,count=0,missing=0,most=384;double retry=0;bool present=false,thick=false;};
static std::unordered_map<int,Place> places;static std::vector<int> after,near9,thick;static unsigned written=0;static std::atomic<int> era{0};static bool (*onCard)(int,int)=nullptr;
static constexpr float comes=108.f,goes=150.f,close9=34.f;static constexpr int spare9=320;      // spare9: square metres that old tracks never take, for what the own car presses
static int id(int cx,int cy){return std::max(0,std::min(grid-1,cx+grid/2))+std::max(0,std::min(grid-1,cy+grid/2))*grid;}
static P middle(int i){return {(i%grid-grid/2+.5f)*step,(i/grid-grid/2+.5f)*step,0};}
static float away(int i){const P m=middle(i);return sq(m.x-homeX)+sq(m.y-homeY);}
static Place& at(int i){auto it=places.find(i);if(it!=places.end())return it->second;Place& p=places[i];if(away(i)<comes*comes){p.present=true;near9.push_back(i);}return p;}      // a new place near the player has nothing older
static bool bit(const unsigned short* m,int x,int y){return (m[y&15]>>(x&15)&1)!=0;}
static bool missing(int x,int y){auto it=places.find(id(x>>4,y>>4));return it!=places.end()&&it->second.present&&bit(it->second.gone,x,y);}
static bool full9(int x,int y){auto it=places.find(id(x>>4,y>>4));return it==places.end()?sq(x+.5f-homeX)+sq(y+.5f-homeY)<comes*comes:it->second.present&&!bit(it->second.gone,x,y);}
static bool stays(int x,int y){return missing(x,y)&&sq(x+.5f-homeX)+sq(y+.5f-homeY)>close9*close9&&onCard&&onCard(x,y);}
static const bool hooked=(complete=full9,leave=stays,true);
static void miss(long long k){                             // guard is held: a square metre had to leave or could not come in
 const int x=int(k>>34)-100000,y=int((k>>14)&0xfffff)-100000;if(mend9.on&&mend9.has(x,y))mend9.failed[y&15]|=1<<(x&15);
 auto it=places.find(id(x>>4,y>>4));if(it==places.end()||!it->second.present||!bit(it->second.had,x,y)||bit(it->second.gone,x,y))return;it->second.gone[y&15]|=1<<(x&15);it->second.missing++;
}
static void had(int x,int y){at(id(x>>4,y>>4)).had[y&15]|=1<<(x&15);}
// How far beside its middle a wheel has changed the snow: further where it lay deep, because the side of the rut leans back there (SnowField.h, wheel).
static float beside9(const Note& n){return .4f+std::min(.44f,1.1f*std::max(0.f,n.last*.004f-.14f));}
static void cover(const Note& n){
 if(n.kind==10){const float dx=n.dx*.01f,dy=n.dy*.01f;const int parts=1+int(sqrtf(dx*dx+dy*dy)/.45f);const float R=beside9(n);for(int i=0;i<=parts;i++){for(int c=0;c<4;c++)had(down(n.x+dx*i/parts+(c&1?R:-R)),down(n.y+dy*i/parts+(c&2?R:-R)));if(R>.5f)had(down(n.x+dx*i/parts),down(n.y+dy*i/parts));}return;}
 const float r=std::min(6.f,std::max(.4f,n.w*.02f*(n.kind==25&&n.last>=25?2.1f:.8f)+.2f));for(int y=down(n.y-r);y<=down(n.y+r);y++)for(int x=down(n.x-r);x<=down(n.x+r);x++)had(x,y);
}
static int home9(const Note& n){return id(down(n.x)>>4,down(n.y)>>4);}      // a note belongs to the place where it begins; that never moves when it grows
static void unlink(Place& p,int i){
 if(p.first==i){p.first=after[i];if(p.first<0)p.final=-1;p.count--;return;}
 for(int k=p.first;k>=0;k=after[k])if(after[k]==i){after[k]=after[i];if(p.final==i)p.final=k;p.count--;return;}
}
static void close(int i){const Note& n=note[i];if(!n.kind||i>=int(after.size()))return;auto it=places.find(home9(n));if(it==places.end())return;unlink(it->second,i);if(!it->second.count&&!it->second.present)places.erase(it);}
static void open(const Note& n,int i){
 if(int(after.size())<=i)after.resize(i+1,-1);after[i]=-1;written++;const int h=home9(n);Place& p=at(h);if(p.final>=0)after[p.final]=i;else p.first=i;p.final=i;p.count++;cover(n);
 if(p.count>p.most&&!p.thick){p.thick=true;thick.push_back(h);}if(p.count>1200){const int f=p.first;unlink(p,f);note[f].kind=0;}
}
static void forget(){places.clear();after.clear();near9.clear();thick.clear();written=0;era++;memset(whole9,0,sizeof whole9);}
// ---- the builder thread
struct Old{Note n;unsigned seq;int i;};
static struct{bool on=false;int place=0,era=0,squares=0;size_t next=0;std::vector<Note> notes;std::vector<int> levels;}job;
static double clock9(){return now*1000.;}      // the clock of the snow: it stands while the game stands
static float under=1e9f;static double helperMs=0,searchMs=0;static int putBack=0,putAgain=0,notesPut=0,chosen=0,gaveUp=0,looked=0;
static bool buried(const Note& o){return .6f*(laid-o.at)>(o.kind==25?.35f:.003f*o.last);}
static void collect(int i,std::vector<Old>& out){          // guard is held
 auto it=places.find(i);if(it==places.end())return;const int nx=next;for(int k=it->second.first;k>=0;k=after[k])out.push_back({note[k],written-1u-unsigned((nx-1-k+2*room)%room),k});
}
// Crossed three times by something newer: nobody can see any more what lay there before.
struct Crossed{int x0,y0,w;std::vector<unsigned char> mid,side;std::vector<unsigned> a,b;void clear(int x,int y,int n){x0=x;y0=y;w=n;mid.assign(n*n,0);side.assign(n*n,0);a.assign(n*n,~0u);b.assign(n*n,~0u);}
 bool tell(std::vector<unsigned char>& c,std::vector<unsigned>& s,float x,float y,unsigned who){const int i=down(x*4)-x0,j=down(y*4)-y0;if(i<0||j<0||i>=w||j>=w)return false;const int k=i+j*w;if(s[k]==who)return false;s[k]=who;if(c[k]>=3)return false;c[k]++;return true;}};
static void survey(){
 static double last=0;const double t=clock9();const float dt=std::max(0.f,std::min(1.f,float((t-last)*.001)));last=t;const float k=1-expf(-dt/3.f);calmX=calmX+(viewX-calmX)*k;calmY=calmY+(viewY-calmY)*k;
 Behind l(3);for(size_t i=0;i<near9.size();){auto it=places.find(near9[i]);if(it!=places.end()&&away(near9[i])<goes*goes){i++;continue;}
  if(it!=places.end()){Place& p=it->second;p.present=false;p.missing=0;memset(p.gone,0,sizeof p.gone);memset(p.done,0,sizeof p.done);}near9[i]=near9.back();near9.pop_back();}
 const int cx=down(homeX)>>4,cy=down(homeY)>>4;bool came=false;
 for(int j=-7;j<=7;j++)for(int i=-7;i<=7;i++){const int q=id(cx+i,cy+j);auto it=places.find(q);if(it==places.end()||it->second.present||away(q)>=comes*comes)continue;
  Place& p=it->second;p.present=true;near9.push_back(q);memcpy(p.gone,p.had,sizeof p.gone);p.missing=0;for(int y=0;y<16;y++)for(int m=p.had[y];m;m&=m-1)p.missing++;came=true;}
 // What has stayed in the field all the time needs nothing.
 if(came)for(unsigned i=0;i<cursor;i++){const long long k=keyOf[i];if(k<=0||!whole9[i])continue;const int x=int(k>>34)-100000,y=int((k>>14)&0xfffff)-100000;if(sq(x-homeX)+sq(y-homeY)<sq(80.f))continue;
  auto it=places.find(id(x>>4,y>>4));if(it!=places.end()&&it->second.present&&bit(it->second.gone,x,y)){it->second.gone[y&15]&=~(1<<(x&15));it->second.missing--;}}
}
static void plan(){                                        // who goes next, the highest first
 static std::vector<long long> keys;static std::vector<Victim> list;unsigned n;{Behind l(3);n=cursor;keys.assign(keyOf,keyOf+n);}
 const int room9=int(most9())-int(n);if(room9>spare9){under=1e9f;Behind l(3);victims.clear();victimAt=0;return;}
 list.clear();for(unsigned i=0;i<n;i++)list.push_back({i,keys[i],worth(keys[i])});auto higher=[](const Victim& a,const Victim& b){return a.worth>b.worth;};
 const size_t most=std::min<size_t>(768,list.size());std::partial_sort(list.begin(),list.begin()+most,list.end(),higher);list.resize(most);under=list[std::min(most-1,size_t(spare9-room9))].worth/1.2f;
 Behind l(3);victims.swap(list);victimAt=0;
}
static bool choose(){
 plan();static std::vector<std::pair<float,int>> order;order.clear();const double t=clock9();
 {Behind l(3);for(int i:near9){const Place& p=places[i];if(!p.missing||(t<p.retry&&p.retry<t+2000))continue;const P m=middle(i);const float dx=m.x-homeX,dy=m.y-homeY,ex=dx-std::max(-8.f,std::min(8.f,dx)),ey=dy-std::max(-8.f,std::min(8.f,dy)),w=worth(ex,ey);if(w<under)order.push_back({w,i});}}
 std::sort(order.begin(),order.end());int found=-1;
 for(auto& o:order){Behind l(3);auto it=places.find(o.second);if(it==places.end()||!it->second.present)continue;const Place& p=it->second;const int X=(o.second%grid-grid/2)*16,Y=(o.second/grid-grid/2)*16;Mend m;m.cx=X>>4;m.cy=Y>>4;int n=0;
  for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(bit(p.gone,x,y)){const float dx=X+x+.5f-homeX,dy=Y+y+.5f-homeY;if(worth(dx,dy)>=under||(dx*dx+dy*dy>close9*close9&&onCard&&onCard(X+x,Y+y)))continue;m.want[y]|=1<<x;n++;}
  if(n){mend9=m;found=o.second;job.squares=n;break;}}
 if(found<0)return false;job.on=true;job.place=found;job.era=era;job.next=0;job.notes.clear();job.levels.clear();looked++;
 static std::vector<Old> old;old.clear();for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){Behind l(3);collect(id(mend9.cx+i,mend9.cy+j),old);}
 std::sort(old.begin(),old.end(),[](const Old& a,const Old& b){return int(a.seq-b.seq)>0;});      // the newest first
 static Crossed seen;seen.clear(mend9.cx*64,mend9.cy*64,64);unsigned who=0;int other=0;
 for(const Old& e:old){const Note& o=e.n;if(!o.kind||buried(o))continue;who++;bool on=false,wanted=false;const float dx=o.kind==10?o.dx*.01f:0,dy=o.kind==10?o.dy*.01f:0;const int parts=o.kind==10?1+int(sqrtf(dx*dx+dy*dy)/.25f):0;
  if(o.kind==25||o.kind==11){const float r=std::min(6.f,std::max(.4f,o.w*.02f*(o.kind==25&&o.last>=25?2.1f:.8f)+.2f));for(int y=down(o.y-r);y<=down(o.y+r);y++)for(int x=down(o.x-r);x<=down(o.x+r);x++)on|=mend9.has(x,y);wanted=on&&++other<=200;}
  else for(int i=0;i<=parts;i++){const float x=o.x+(parts?dx*i/parts:0),y=o.y+(parts?dy*i/parts:0);if(mend9.has(down(x),down(y)))wanted|=seen.tell(seen.mid,seen.a,x,y,who);
   for(int c=0;c<4;c++){const float R=o.kind==10?beside9(o):.4f,u=x+(c&1?R:-R),v=y+(c&2?R:-R);if(mend9.has(down(u),down(v)))wanted|=seen.tell(seen.side,seen.b,u,v,who);}}
  if(wanted){job.notes.push_back(o);const int lv=down(o.z*.005f);for(int q=lv-1;q<=lv+1;q++)if(job.levels.size()<12&&std::find(job.levels.begin(),job.levels.end(),q)==job.levels.end())job.levels.push_back(q);}}
 std::reverse(job.notes.begin(),job.notes.end());chosen+=int(job.notes.size());return true;
}
static bool nearMend(float x,float y,float r){for(int b=down(y-r);b<=down(y+r);b++)for(int a=down(x-r);a<=down(x+r);a++)if(mend9.has(a,b))return true;return false;}
static void press9(){
 for(int k=0;k<24&&job.next<job.notes.size();k++){const Note& n=job.notes[job.next++];float z,q;const float dx=n.kind==10?n.dx*.01f:0,dy=n.kind==10?n.dy*.01f:0;const int all=partsOf(n);notesPut++;
  for(int i=0;i<all;i++){const float x=n.x+dx*(i+.5f)/all,y=n.y+dy*(i+.5f)/all;if(n.kind==10&&!nearMend(x,y,.8f+beside9(n)-.4f))continue;
   for(int c=0;c<4;c++)Land::read(x+(c&1?1.f:-1.f),y+(c&2?1.f:-1.f),z,q,Land::load);Behind l(2);if(!ready||job.era!=era)return;mend9.on=true;put(n,i,i+1);mend9.on=false;}}
}
static void finish(){
 for(int y=0;y<16;y++){if(!mend9.want[y])continue;Behind l(2);if(job.era!=era)break;auto it=places.find(job.place);if(it==places.end()||!it->second.present)break;Place& p=it->second;
  for(int x=0;x<16;x++)if(bit(mend9.want,x,y)){if(bit(mend9.failed,x,y)){p.retry=clock9()+1500;gaveUp++;continue;}
   if(bit(p.gone,x,y)){p.gone[y]&=~(1<<x);p.missing--;}const int X=mend9.cx*16+x,Y=mend9.cy*16+y;bool held9=false;
   for(int lv:job.levels){auto f9=lookup.find(key3(X,Y,lv));if(f9!=lookup.end()){whole9[f9->second]=true;held9=true;if(changed)changed(f9->second);}
    for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++)if((a||b)&&!mend9.has(X+a,Y+b)){auto g9=lookup.find(key3(X+a,Y+b,lv));if(g9!=lookup.end()&&softEdge[g9->second]&&changed)changed(g9->second);}}
   if(held9){putBack++;putAgain+=bit(p.done,x,y);p.done[y]|=1<<x;}else p.had[y]&=~(1<<x);}}
 job.on=false;
}
// A place where cars pass all the time: what newer tracks have covered three times over is let go.
static void thin(){
 int h;static std::vector<Old> old;old.clear();{Behind l(3);if(thick.empty())return;h=thick.back();thick.pop_back();collect(h,old);}const int e0=era;
 static Crossed seen;const P m=middle(h);seen.clear(down((m.x-24)*4),down((m.y-24)*4),192);static std::vector<int> dead;dead.clear();unsigned who=0;
 for(size_t k=old.size();k--;){const Note& o=old[k].n;who++;if(buried(o)){dead.push_back(old[k].i);continue;}if(o.kind!=10&&o.kind!=9)continue;const float dx=o.kind==10?o.dx*.01f:0,dy=o.kind==10?o.dy*.01f:0;const int parts=o.kind==10?1+int(sqrtf(dx*dx+dy*dy)/.2f):0;
  bool wanted=false;for(int i=0;i<=parts;i++)wanted|=seen.tell(seen.mid,seen.a,o.x+(parts?dx*i/parts:0),o.y+(parts?dy*i/parts:0),who);if(!wanted)dead.push_back(old[k].i);}
 std::sort(dead.begin(),dead.end());Behind l(3);if(era!=e0)return;auto it=places.find(h);if(it==places.end())return;Place& p=it->second;p.thick=false;
 int before=-1;for(int k=p.first;k>=0;){const int to=after[k];if(note[k].kind&&home9(note[k])==h&&std::binary_search(dead.begin(),dead.end(),k)){note[k].kind=0;p.count--;if(before<0)p.first=to;else after[before]=to;if(p.final==k)p.final=before;}else before=k;k=to;}
 p.most=std::max(384,p.count+p.count/2);
}
static void minute(){
 static double from=0;static int number=0;const double t=clock9();if(!from||t<from)from=t;if(t-from<60000)return;const float s=float((t-from)*.001);from=t;int n9=0,all=0,held9,notes9=0;size_t p9;
 {Behind l(3);for(int i:near9){const Place& p=places[i];all+=p.missing;if(away(i)<close9*close9)n9+=p.missing;}held9=int(cursor);p9=places.size();notes9=int(note.size());}
 Log("snow field: minute %d (%.0f s): %d square metres held, %d wait within 34 m, %d in all; put back %d, of them again %d, from %d notes at %d places; %d not let in, %d thrown out, %d of them in view for one behind the camera; helper %.0f ms, longest search %.2f; %d notes, %d places, %.0f KB",
  ++number,s,held9,n9,all,putBack,putAgain,notesPut,looked,refused9,thrown9,thrownWrong,helperMs,searchMs,notes9,int(p9),(note.capacity()*sizeof(Note)+after.capacity()*4+p9*(sizeof(Place)+24))/1024.);
 putBack=putAgain=notesPut=looked=refused9=thrown9=thrownWrong=gaveUp=0;helperMs=searchMs=0;
}
static void report(){}
static bool work9(bool& busy){                              // the builder thread; false: the old way
 static int was=-1;const int mode=T_field>.5f;
 if(mode!=was){Behind l(3);if(!ready)return mode!=0;was=mode;for(auto& e:places){Place& p=e.second;p.present=false;p.missing=0;memset(p.gone,0,sizeof p.gone);memset(p.done,0,sizeof p.done);}near9.clear();job.on=false;
  std::fill(here.begin(),here.end(),(unsigned char)0);early.clear();holes.clear();queue.clear();TrackMemory::done=0;mending=false;memset(whole9,0,sizeof whole9);for(unsigned i=0;i<cursor;i++)patches[i].key=-1;memset(keyOf,0,sizeof keyOf);lookup.clear();cursor=0;victims.clear();victimAt=0;}
 if(!mode)return false;const double t0=nowMs(),c0=clock9();static double surveyed=0,nextLook=0;
 if(job.on&&job.era!=era)job.on=false;
 if(c0-surveyed>250||c0<surveyed){surveyed=c0;survey();if(!thick.empty())thin();minute();}
 if(job.on){if(job.next<job.notes.size())press9();else finish();busy=true;}
 else if(c0>=nextLook||nextLook>c0+1000){busy=choose();const double t=nowMs()-t0;searchMs=std::max(searchMs,t);if(!busy)nextLook=c0+200;}
 helperMs+=nowMs()-t0;return true;
}
// ---- the track map
static int torn(int x,int y){                              // guard is held: which of the eight neighbours are missing and not on the card either
 static const int dx[8]={-1,1,0,0,-1,1,-1,1},dy[8]={0,0,-1,1,-1,-1,1,1};int m=0;for(int k=0;k<8;k++)if(missing(x+dx[k],y+dy[k])&&!(onCard&&onCard(x+dx[k],y+dy[k])))m|=1<<k;return m;
}
static float runsOut(int m,int x,int y,int i){
 const float u=((i&15)+.5f)/16,v=((i>>4)+.5f)/16,X=float(x*16+(i&15)),Y=float(y*16+(i>>4)),U=1-u,V=1-v;const float d[8]={u,U,v,V,std::max(u,v),std::max(U,v),std::max(u,V),std::max(U,V)};float e=1;for(int k=0;k<8;k++)if(m>>k&1)e=std::min(e,d[k]);
 return smooth((e-.30f+.55f*(noise(X*.30f,Y*.30f)-.5f)+.20f*(noise(X*.9f+17,Y*.9f)-.5f))*2.4f);
}
}}
