#pragma once
// Snow moved by tools: what a shovel lifts and where it lands, and the lane of a snow plough with its bank. Uses the field (SnowField.h) only
// through base, sample, displaced and store, so everything that lands here ages, slides to rest and is drawn like any other snow. Every
// litre that leaves one place comes down in another, or stays on the blade. The caller (Snow::apply) holds the field's lock.
// record 29, last = 0: the blade takes snow. a = middle of the piece, b = forward, w = width, h = length, alpha = share, meta = who (0..7)
//            last = 1: it lands. a = place, b = the direction it was thrown, w = half length, h = half width, meta = who
//            last = 3: not snow but a flashing lamp on the truck: a = place, w = size of the glow, h = reach, alpha = strength (Winter.h draws it)
//            last = 2: a plough. a = middle of the piece of lane, b = forward, w = width, h = length, alpha = share, meta = who, + = bank to the right, - = to the left
namespace Scrape {
static constexpr float CELL=.0625f,AREA=CELL*CELL,HEAP=.16f;
static float T_plane=.94f;static float held[8]={};static float taken=0,landed=0,lost=0;static unsigned strokes=0,pieces=0;      // cubic metres
static float squash(){return std::min(.45f,.20f+.26f*sat(1-climate.loose/std::max(.01f,amount)));}
// The untouched bed in centre of a cell. It costs a microsecond to work out, so it is taken every 25 cm and shared by the pieces that follow each
// other; only where it ends (a dry strip, a wall) every cell is asked.
struct Node{int x=1<<30,y=0;float z=0,h=0,at=-9;};static Node nodes[4096];
static float node(int x,int y,float z){Node& n=nodes[(x&63)+64*(y&63)];if(n.x!=x||n.y!=y||fabsf(n.z-z)>.12f||now-n.at>4||now<n.at)n={x,y,z,base({x*CELL*4,y*CELL*4,z},amount),now};return n.h;}
static float bed(int x,int y,float z){
 const int i=x>>2,j=y>>2;const float u=(x&3)*.25f,v=(y&3)*.25f,a=node(i,j,z),b=node(i+1,j,z),c=node(i,j+1,z),d=node(i+1,j+1,z);
 if(a<=0||b<=0||c<=0||d<=0)return a+b+c+d<=0?0:base({x*CELL,y*CELL,z},amount);return (a*(1-u)+b*u)*(1-v)+(c*(1-u)+d*u)*v;}
// Thrown snow lies in pieces: the same pieces every time something lands on them, so they grow and do not turn into a rough carpet.
static float blocks(int x,int y,float lumps){float t;return .72f*rubble(x*CELL*lumps+7,y*CELL*lumps-3,t)+.28f*rubble(x*CELL*lumps*2.1f,y*CELL*lumps*2.1f+11,t);}
// Snow on top of whatever is there, up to HEAP above the untouched bed. Returns how much of it (metres) found room.
static float heap(int x,int y,float z,float add,float piece){
 const float h=bed(x,y,z);float gz,f;if(h<=0&&!(Land::peek(x*CELL,y*CELL,gz,f)&&fabsf(gz-z)<.4f))return 0;
 Grain g=sample(x,y,z);const float was=displaced(h,g),goal=std::min(h+HEAP*(.45f+.70f*piece),was+add);if(goal<=was+.0005f)return 0;
 const float low=h*squash();g.melt=0;g.sole=g.rib=0;g.wet*=.4f;
 g.press=h>.01f?std::min(g.press,sat((h-goal)/std::max(.004f,h-low))):0;                                // an old print fills first
 g.lift=std::max(-.3f,std::min(.3f,(goal-mix(h,low,g.press))/std::max(.05f,1-g.press)));g.time=when();g.tall=std::max(h,.02f);store(x,y,z,g);
 return displaced(h,g)-was;
}
static void pour(P c,P d,float half,float wide,float volume,float lumps){
 const P s={d.y,-d.x,0};
 constexpr int M=52;static float part[M*M],piece[M*M];
 for(int turn=0;turn<3&&volume>.0002f;turn++){                                             // full in the middle: it rolls further out
  const float A=half*(1+.40f*turn),B=wide*(1+.40f*turn),ax=1.2f*(fabsf(d.x)*A+fabsf(s.x)*B),ay=1.2f*(fabsf(d.y)*A+fabsf(s.y)*B);float sum=0;
  const int x0=down((c.x-ax)*16),y0=down((c.y-ay)*16),nx=std::min(M,down((c.x+ax)*16)+2-x0),ny=std::min(M,down((c.y+ay)*16)+2-y0);
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int x=x0+i,y=y0+j;const float u=x*CELL-c.x,v=y*CELL-c.y,a=(u*d.x+v*d.y)/A,b=(u*s.x+v*s.y)/B,e=a*a+b*b;float& w=part[i+j*M];w=0;if(e>=1.45f)continue;
   const float q=sqrtf(e)+.40f*(noise(x*.17f+3,y*.17f)-.5f);if(q>=1)continue;const float k=piece[i+j*M]=blocks(x,y,lumps);w=(1-q*q)*(.22f+1.5f*k);sum+=w;}
  if(sum<=0)return;const float k=volume/(sum*AREA);
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++)if(part[i+j*M]>0){const float got=heap(x0+i,y0+j,c.z,k*part[i+j*M],piece[i+j*M])*AREA;volume-=got;landed+=got;}
 }
 lost+=std::max(0.f,volume);                                                              // the rest is the powder that blows away
}
// A plough's blade rides on its shoes: a thin even layer of scraped, packed snow stays, never the asphalt. It is written as pressed snow only, which every piece of the ground takes from the map of marks in the same
// picture, near and far; written as melted snow each piece showed it when it was built again, and one of them stood white across the cleared lane (Snow1611 s187). It fills up in new snow as every track does.
// Returns what it takes: the same as when it scraped down to the road, so the wall beside it stays as high.
static float plane(const Record& r){
 const P d=r.b,s={d.y,-d.x,0};const float half=r.h*.5f,wide=r.w*.5f,R=half+wide+.4f;float got=0;
 for(int y=down((r.a.y-R)*16);y<=(r.a.y+R)*16;y++)for(int x=down((r.a.x-R)*16);x<=(r.a.x+R)*16;x++){
  const float u=x*CELL-r.a.x,v=y*CELL-r.a.y,a=u*d.x+v*d.y,b=u*s.x+v*s.y;if(fabsf(a)>half+.12f||fabsf(b)>wide+.30f)continue;
  const float rag=.22f*(noise(x*.15f+3,y*.15f)-.5f)+.12f*(noise(x*.52f,y*.52f+9)-.5f),pa=x*d.x+y*d.y,pb=x*s.x+y*s.y,in=smooth((half+.12f-fabsf(a))/.12f)*smooth((wide+.10f-fabsf(b)+rag)/.26f)*sat(r.alpha);if(in<.03f)continue;
  const float h=bed(x,y,r.a.z);if(h<=0)continue;Grain g=sample(x,y,r.a.z);const float was=displaced(h,g);if(was<=.002f)continue;const bool first=g.sole<.02f||g.sole>.06f;
  const float drawn=.62f*noise(pb*.40f+31,pa*.050f-8)+.38f*noise(pb*.85f-5,pa*.085f+17);      // lines along its way, where the edge is worn
  g.press=std::max(g.press,in*(T_plane-.16f*smooth((drawn-.45f)*4.f)));g.lift*=1-in;g.melt*=1-in;g.wet*=1-in;g.sole=mix(g.sole,.04f,in);g.rib=0;g.time=when();g.tall=std::max(h,.02f);      // sole over .02: no tyre has rolled here, so no tread is drawn (Chunks.h)
  if(h*squash()>.05f)g.melt=std::max(g.melt,in*(1-.05f/(h*squash())));      // a bank stood in the lane: no more is left of it than elsewhere
  store(x,y,r.a.z,g);const float now9=displaced(h,g);got+=std::max(0.f,was-(first?mix(now9,std::min(now9,.009f),in):now9))*AREA;      // counted once, though the pieces of the lane overlap
 }
 taken+=got;return got;
}
static float clear(const Record& r,float left){
 const P d=r.b,s={d.y,-d.x,0};const float half=r.h*.5f,wide=r.w*.5f,R=half+wide+.1f;float got=0;
 for(int y=down((r.a.y-R)*16);y<=(r.a.y+R)*16;y++)for(int x=down((r.a.x-R)*16);x<=(r.a.x+R)*16;x++){
  const float u=x*CELL-r.a.x,v=y*CELL-r.a.y,a=u*d.x+v*d.y,b=u*s.x+v*s.y,rag=.15f*(noise(x*.15f+3,y*.15f)-.5f)+.13f*(noise(x*.52f,y*.52f+9)-.5f),pa=x*d.x+y*d.y,pb=x*s.x+y*s.y;      // nobody cuts snow with a ruler
  if(fabsf(a)>half+CELL||fabsf(b)>wide+.20f)continue;
  const float in=smooth((half+CELL*.6f-fabsf(a)+.6f*rag)/CELL)*smooth((wide+.03f-fabsf(b)+rag)/.05f)*sat(r.alpha);if(in<.03f)continue;
  const float h=bed(x,y,r.a.z);if(h<=0)continue;Grain g=sample(x,y,r.a.z);const float was=displaced(h,g);if(was<=.002f)continue;
  // A blade leaves a film, thicker in lines along its way where the edge is worn or the ground dips.
  const float drawn=.62f*noise(pb*.40f+31,pa*.050f-8)+.38f*noise(pb*.85f-5,pa*.085f+17);float film=left*(.04f+1.7f*smooth((drawn-.55f)*7.5f))*(.75f+.5f*noise(x*.8f,y*.8f))+.8f*left*smooth((noise(x*.13f-7,y*.13f+2)-.60f)*6);
  // At the side the wall crumbles back: loose pieces lie at its foot.
  const float foot=smooth(1-(wide+rag-fabsf(b))/.15f);if(foot>0)film=std::max(film,foot*(.012f+.075f*blocks(x,y,5.2f)));
  const float goal=std::max(std::min(was,film),was*(1-in));
  const float body=std::max(.004f,mix(h,h*squash(),g.press));g.lift*=1-in;g.melt=std::max(g.melt,sat(1-goal/body));if(g.lift*(1-g.press)>.001f&&displaced(h,g)>goal)g.lift=0;
  g.wet=std::max(g.wet,.55f*in);g.sole*=1-in;g.rib=0;g.time=when();g.tall=std::max(h,.02f);store(x,y,r.a.z,g);got+=(was-displaced(h,g))*AREA;
 }
 taken+=got;return got;
}
static void run(const Record& r){
 if(r.last>2.5f)return;const float side=r.meta<0?-1.f:1.f;const int who=int(fabsf(r.meta)+.5f)&7;if(r.w<=0||r.h<=0||r.w>4||r.h>3||!Land::here(r.a.x,r.a.y))return;
 struct Far{Far(){touchFar=4;}~Far(){touchFar=2;}}far_;
 if(r.last<.5f){held[who]=std::min(.09f,held[who]+clear(r,.0055f));strokes++;return;}
 if(r.last<1.5f){const float v=held[who];held[who]=0;if(v>.0002f)pour(r.a,r.b,r.w,r.h,v,4.4f);return;}
 // The plough: what it takes rolls along the slanted blade and falls off its rear end. The blade itself carries at most half a cubic metre.
 held[who]+=T_bare<.5f?plane(r):clear(r,.007f);pieces++;const P s=P{r.b.y,-r.b.x,0}*side;const float full=.30f;
 if(held[who]>.02f){const float give=std::min(held[who],std::max(held[who]-full*.5f,held[who]*std::min(1.f,r.h*.9f)));held[who]-=give;
  P c=r.a+s*(r.w*.5f+.44f);float z,f;if(Land::peek(c.x,c.y,z,f)&&fabsf(z-r.a.z)<.35f)c.z=z;const float before=landed;pour(c,r.b,r.h*.5f+.22f,.60f,give,2.3f);
  const float rest=give-(landed-before);if(rest>.001f){held[who]=std::min(.5f,held[who]+rest);lost=std::max(0.f,lost-rest);}}
}
static float carried(int who){return held[who&7];}
static void report(){if(taken<=0&&landed<=0)return;Log("scraped snow: %.0f l taken, %.0f l laid down, %.0f l blown away, %u strokes, %u pieces of lane, on the blades %.0f l",taken*1000,landed*1000,lost*1000,strokes,pieces,1000*(held[0]+held[1]+held[2]+held[3]+held[4]+held[5]+held[6]+held[7]));taken=landed=lost=0;strokes=pieces=0;}
}
