// Where street furniture really stands. The map says where every bench, bin and hydrant was put; one that somebody ran into is elsewhere.
// Scripts cannot see these things (GET_CLOSEST_OBJECT_OF_TYPE finds none of them in any test run), so the game's own object list is read, a
// few times a second. Snow lies on what is there: it moves along with a thing that was pushed gently and falls off one that is hit or tipped.
namespace Yard {
struct Snap{volatile LONG seq;int n;ThingRow row[192];};
static Snap ring[4];static volatile LONG made=0;static std::vector<UINT> known;static volatile bool asked=false;      // known = the models we have snow for, sorted
static int followed=0,shed=0,away=0,most=0,looks=0;static double lookMs=0,lookMost=0;      // what reading the game's list of things costs its update thread
static void capture(P eye){                                // update thread, every fourth draw list
 static int turn=0;if(!asked||turn++&3)return;const LONG seq=made+1;Snap& s=ring[seq&3];s.seq=0;LARGE_INTEGER t0,t1,hz;QueryPerformanceCounter(&t0);
 s.n=ThingRows(eye.x,eye.y,eye.z,36.f,known.data(),int(known.size()),s.row,192);most=std::max(most,s.n);
 QueryPerformanceCounter(&t1);QueryPerformanceFrequency(&hz);const double ms=1000.*double(t1.QuadPart-t0.QuadPart)/double(hz.QuadPart);looks++;lookMs+=ms;lookMost=std::max(lookMost,ms);
 InterlockedExchange(&s.seq,seq);InterlockedExchange(&made,seq);
}
// Lamps and traffic lights that were run over: their wreaths, stars and wires go with them (posts.bin; the script looked for them with the same blind native).
struct Post{int id;UINT hash;P p;};static std::vector<Post> posts;static std::vector<UINT> postKinds;static std::vector<int> down;static int toppled=0;
static void readPosts(){
 FILE* q=fopen("VIWinter\\posts.bin","rb");if(!q)return;UINT h=0;if(fread(&h,4,1,q)==1&&h==0x31545350){Post p;while(posts.size()<40000&&fread(&p,20,1,q)==1)posts.push_back(p);}fclose(q);
 std::sort(posts.begin(),posts.end(),[](const Post& a,const Post& b){return a.p.x<b.p.x;});for(auto& p:posts)postKinds.push_back(p.hash);
 std::sort(postKinds.begin(),postKinds.end());postKinds.erase(std::unique(postKinds.begin(),postKinds.end()),postKinds.end());known.insert(known.end(),postKinds.begin(),postKinds.end());
}
static void topple(){                                      // render thread, once a frame: adds a record 23 for every post that lies on the ground, as the script would
 static LONG did=0;const LONG seq=made;const Snap& s=ring[seq&3];
 if(seq!=did&&seq>0&&s.seq==seq){did=seq;
  for(int k=0;k<s.n;k++){const ThingRow& r=s.row[k];if(!std::binary_search(postKinds.begin(),postKinds.end(),r.hash))continue;int best=-1;float near_=3.5f;
   for(auto i=std::lower_bound(posts.begin(),posts.end(),r.p[0]-3.5f,[](const Post& a,float x){return a.p.x<x;});i!=posts.end()&&i->p.x<r.p[0]+3.5f;++i)if(i->hash==r.hash){const float d=(i->p-P{r.p[0],r.p[1],r.p[2]}).len();if(d<near_){near_=d;best=int(i-posts.begin());}}
   if(best>=0&&r.z[2]>=.99f&&near_<=.25f){auto up9=std::find(down.begin(),down.end(),best);if(up9!=down.end())down.erase(up9);continue;}          // the game put it up again
   if(best>=0)Knock::pole(posts[best].p,{r.p[0],r.p[1],r.p[2]},{r.z[0],r.z[1],r.z[2]});
   if(best>=0&&std::find(down.begin(),down.end(),best)==down.end()&&down.size()<64){down.push_back(best);toppled++;}}}
 for(size_t k=0;k<down.size();){const Post& p=posts[down[k]];const P v=p.p-f.cam;if(v.dot(v)>130*130){down.erase(down.begin()+k);continue;}
  bool there=false;for(int i=0;i<n&&!there;i++)there=f.list[i].k==23&&int(f.list[i].w)==p.id;if(!there&&n<3072)f.list[n++]={23,p.p,{0,0,0},float(p.id),0,0,0,0};k++;}
}
struct Place{P last;float at=-9,since=0,base=0,moved=0;LONG seq=0;bool seen=false,fell=false;};
static std::unordered_map<int,Place> places;
static void crumble(const ThingRow& t,const std::vector<P>& tri,P v){          // the snow of a thing that was hit
 if(tri.size()<3)return;const P o={t.p[0],t.p[1],t.p[2]},x={t.x[0],t.x[1],t.x[2]},y={t.y[0],t.y[1],t.y[2]},z={t.z[0],t.z[1],t.z[2]};const P wind=Snow::climate.wind,rel=wind-P{f.wind*4.f,0,0};
 auto spot=[&](){const P& q=tri[size_t(Blow::rnd(0,float(tri.size())-.01f))];return o+x*q.x+y*q.y+z*q.z;};
 for(int k=0;k<7;k++){const float s=Blow::rnd(.045f,.10f);const P at=spot();Blow::Lump& q=Blow::lump(at,v*Blow::rnd(.2f,.7f)+Blow::any()*.7f+P{0,0,Blow::rnd(.2f,1.1f)},s*Blow::rnd(1.f,1.7f),s,s*Blow::rnd(.5f,.8f),false);q.spin=Blow::any()*Blow::rnd(1.f,5.f);q.tree=true;}
 for(int k=0;k<14;k++)Blow::puff(spot(),v*Blow::rnd(.1f,.5f)+Blow::any()*.7f+P{0,0,Blow::rnd(0,.6f)},rel,Blow::rnd(.12f,.30f),.6f,Blow::rnd(.7f,1.5f),k&1?.55f:.8f,k&1?Blow::SHEET:Blow::SPRAY);
}
static bool (*homeOf)(UINT hash,P at,P self)=nullptr;           // stands there another one of its kind? (Exterior.h with objcaps.bin; without it the list of the script says so)
// p, cs, sn go in as the map has them and come out as the thing stands now; lies = how deep the snow is on it. 0: nothing to cover, 1: done, 2: not known here.
static int where(UINT hash,int model,const std::vector<P>& tri,P& p,float& cs,float& sn,float& lies){
 const LONG seq=made;const Snap& s=ring[seq&3];if(seq<1||s.seq!=seq)return 2;
 const ThingRow* t=nullptr;float best=sqrtf(1e9f);
 for(int k=0;k<s.n;k++){const ThingRow& r=s.row[k];if(r.hash!=hash)continue;const P v=P{r.p[0],r.p[1],r.p[2]}-p;const float d=v.len();if(d>=best||d>6)continue;
  bool other=false;if(d>.3f&&homeOf)other=homeOf(hash,{r.p[0],r.p[1],r.p[2]},p);else if(d>.3f)for(int i=0;i<n&&!other;i++)if(f.list[i].k==19&&int(f.list[i].w)==model){const P u=f.list[i].a-P{r.p[0],r.p[1],r.p[2]};other=u.dot(u)<.09f;}      // it stands at the place of its neighbour
  if(!other){best=d;t=&r;}}
 if(places.size()>600)places.clear();Place& q=places[int(floorf(p.x*4+.5f))*92821^int(floorf(p.y*4+.5f))*689287^int(floorf(p.z*2))];
 if(f.time-q.at>3||f.time<q.at)q=Place{};const bool first=!q.seen;q.at=f.time;
 if(!t){if(q.seen){away++;return 0;}return 2;}                              // broken or carried off | too far to be more than a part of the map
 const P now_={t->p[0],t->p[1],t->p[2]};
 if(first){q.seen=true;q.since=f.time;q.last=now_;q.seq=seq;q.moved=f.time;}
 bool hit=t->z[2]<.97f;P v={0,0,0};
 if(q.seq!=seq){v=(now_-q.last)*(1/std::max(.02f,f.time-q.moved));hit=hit||v.len()>.9f;q.last=now_;q.seq=seq;q.moved=f.time;}          // metres a second
 if(hit&&f.time-q.since>1.5f){if(!q.fell||Snow::laid-q.base>.03f){shed++;crumble(*t,tri,v*std::min(1.f,6.f/std::max(.1f,v.len())));}q.fell=true;q.base=Snow::laid;}      // things settle a little when they come into being
 if(t->z[2]<.97f)return 0;
 if(q.fell)lies=std::min(lies,.6f*(Snow::laid-q.base));
 if((now_-p).len()>.05f)followed++;
 p=now_;cs=t->x[0];sn=t->x[1];return 1;
}
static void report(){if(asked)Log("street things: %d at most in the list, %d draws followed one that was moved, %d lost their snow, %d gone; %d posts knocked over, %d of them near; read %d times, %.3f ms each, %.3f at most",most,followed,shed,away,toppled,int(down.size()),looks,looks?lookMs/looks:0.,lookMost);looks=0;lookMs=lookMost=0;followed=shed=away=most=0;}
}
