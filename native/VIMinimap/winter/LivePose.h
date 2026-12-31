// Where every car is in the frame on screen, exactly. The game's update thread builds a draw list while the render thread
// still executes the last one, so a pose sent by a script belongs to neither for certain (0.3 m of slip at 20 m/s).
// Here the update thread copies the matrices of all near cars while it builds a list and drops a marker into that same
// list (Radar_hk). A marker knows its own copy: they were counted once, and each one the game never executed left all snow on
// cars one frame further behind for the rest of the game, up to seven (Snow1305: a second, half clear car beside the real one).
// What decides is the game's own draw call: it carries the place and the bones of the car. It says which copy is on screen,
// and in FusionFix the snow is drawn with that very matrix.
namespace LivePose {
struct Snap{volatile LONG seq;int n;CarRow row[128];};
static Snap ring[8];static volatile LONG made=0,done=0,counted=0;static void (*closed)()=nullptr;
static double seconds(){static LARGE_INTEGER f={};if(!f.QuadPart)QueryPerformanceFrequency(&f);LARGE_INTEGER t;QueryPerformanceCounter(&t);return double(t.QuadPart)/f.QuadPart;}
template<int K> static void __cdecl mark(){const LONG s=ring[K].seq;if(s>done)InterlockedExchange(&done,s);InterlockedIncrement(&counted);if(closed)closed();}
typedef void(__cdecl* Mark)();static const Mark marks[8]={mark<0>,mark<1>,mark<2>,mark<3>,mark<4>,mark<5>,mark<6>,mark<7>};
static void* marker(){return (void*)marks[made&7];}      // for the copy just made
// update thread, once per draw list. True: put marker() into the list.
static bool capture(P eye){
 const LONG seq=made+1;Snap& s=ring[seq&7];s.seq=0;
 s.n=CarRows(eye.x,eye.y,eye.z,70.f,s.row,128);
 InterlockedExchange(&s.seq,seq);InterlockedExchange(&made,seq);return true;
}
static LONG voted=0,votedAt=-1;
// render thread. Remix takes instances at the start of a list (its marker is still ahead), FusionFix draws after it.
static const Snap* current(bool rx){
 LONG want=T_poseold>.5f?counted-LONG(T_poselose)+(rx?1:0):votedAt==g_presents?voted:done+(rx?1:0);if(want>made)want=made;
 const Snap& s=ring[want&7];return want>0&&s.seq==want?&s:nullptr;
}
static const CarRow* row(const Snap* s,int id){if(s&&id)for(int j=0;j<s->n&&j<128;j++)if(s->row[j].handle==id)return &s->row[j];return nullptr;}
// A car as the game itself draws it. Its shaders take the place from c3 (c0 to c2 say nothing), the camera from c8 to c11 and turn with a palette of bones,
// three registers each from c64 on: the first bone is the chassis.
struct Seen{P at,o,x,y,z;float clip[16];int id;bool exact;};      // at: c3, o: with the bone's own shift; exact: one of the copies has it at this very place
static Seen seen[96];static LONG scene=-1;static int count=0,cur=-1,votes[8]={};
static LONG waiting=-1;static void (*late)()=nullptr;static int placedLate=0,lost=0,inRow=0,plain=0;      // RTX: Winter.h, placeCars
static int fixed=0,missed=0,hits=0,behind=0,off=0,looked=0;static float slip=0,was=0,wasSum=0,now=0;static bool qa=false;
static bool like(const CarRow& r,P o,P x,P y){      // no copy has it at this place: still the car, moved along its own way, and not somebody who sits in it
 const P d=o-P{r.p[0],r.p[1],r.p[2]},a={r.x[0],r.x[1],r.x[2]},b={r.y[0],r.y[1],r.y[2]},c={r.z[0],r.z[1],r.z[2]},e=x-a,g=y-b;
 return d.dot(d)<6&&fabsf(d.dot(a))<.04f&&fabsf(d.dot(c))<.05f&&e.dot(e)+g.dot(g)<.02f;
}
// Test word bonelog=1: which bones of a near car are not where the chassis has them (doors, lids, bumpers, wheels), and which are gone.
static void bones(IDirect3DDevice9* d){
 const P at={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]},v=at-f.cam;if(!d||v.dot(v)>9*9.f||v.dot(v)<.01f||fabsf(g_vsc[3][3]-1)>.001f||!CgVsBones(d))return;
 struct Was{P at;std::string t;LONG when;};static std::vector<Was> all;static int lines=0;if(lines>400)return;const float* r=g_vsc[64];char b[160];const int n=int(g_vscPal/3);std::string t;
 for(int i=1;i<n&&i<64;i++){const float* q=g_vsc[64+3*i];float turn=0,move=0,size=0;for(int k=0;k<3;k++)for(int j=0;j<4;j++){const float e=q[k*4+j]-r[k*4+j];if(j<3){turn+=e*e;size+=q[k*4+j]*q[k*4+j];}else move+=e*e;}
  if(size<.01f){sprintf(b," %d:GONE",i);t+=b;}else if(turn>1e-5f||move>1e-5f){sprintf(b," %d:%.2f/%.2f",i,sqrtf(turn),sqrtf(move));t+=b;}}
 char h[24];sprintf(h,"%d|",n);t=h+t;for(auto& w:all)if((w.at-at).dot(w.at-at)<.0004f&&w.t==t)return;if(all.size()>300)all.clear();all.push_back({at,t,g_presents});lines++;Log("bones at %.2f %.2f %.2f, %d of %u registers, first shift %.2f %.2f %.2f:%s",at.x,at.y,at.z,n,g_vscPal,r[3],r[7],r[11],t.substr(0,560).c_str());
}
// Which squares of 8 m have a car within 3 m in copy i, one bit each. Hundreds of props and walls a picture come by with a place of their own, and each was held against every car of all eight copies.
struct Squares{LONG seq=0;unsigned bit[128]={};};static Squares squares[8];
static bool carNear(int i,LONG seq,P at){
 Squares& q=squares[i];const Snap& s=ring[i];
 if(q.seq!=seq){memset(q.bit,0,sizeof q.bit);for(int j=0;j<s.n&&j<128;j++){const float* p=s.row[j].p;
   for(float x:{p[0]-3.01f,p[0]+3.01f})for(float y:{p[1]-3.01f,p[1]+3.01f}){const unsigned k=(unsigned(int(floorf(x*.125f)))&63)|(unsigned(int(floorf(y*.125f)))&63)<<6;q.bit[k>>5]|=1u<<(k&31);}}q.seq=seq;}
 const unsigned k=(unsigned(int(floorf(at.x*.125f)))&63)|(unsigned(int(floorf(at.y*.125f)))&63)<<6;return q.bit[k>>5]>>(k&31)&1;
}
static void remember(IDirect3DDevice9* device=nullptr){      // at every draw of the game
 if(!g_viewOn||T_live<.5f||T_off>.5f||!part(4)){cur=-1;return;}
 if(T_bonelog>.5f)bones(device);
 const bool rx=IsRemix();if(rx?waiting!=g_presents&&!qa:sampled!=g_presents||frame==g_presents){cur=-1;return;}
 static float key[4];const float k[4]={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2],g_vsc[8][0]};
 if(scene!=g_presents){scene=g_presents;count=0;cur=-1;key[3]=k[3]+1;memset(votes,0,sizeof votes);}
 if(!memcmp(key,k,16)){if(cur>=0&&Dents::missing(seen[cur].at))Dents::note(device,seen[cur].at,g_vsc[208][0]);return;}      // not every part of a car has a shader that bends
 memcpy(key,k,16);cur=-1;const P at={k[0],k[1],k[2]};
 if(fabsf(g_vsc[3][3]-1)>.001f||at.dot(at)<1||fabsf(g_vsc[0][0]-1)+fabsf(g_vsc[1][1]-1)+fabsf(g_vsc[2][2]-1)+fabsf(g_vsc[0][1])+fabsf(g_vsc[1][2])>.0001f)return;
 for(int i=0;i<count;i++)if(!memcmp(&seen[i].at,&at,12)){cur=i;return;}
 if(count>=96)return;
 // Lamps, props and walls go at once: only what stands where a copy has a car.
 UINT in=0;int id=0;bool near2=false;const LONG next=std::min(LONG(made),done+1);
 for(int i=0;i<8;i++){const Snap& s=ring[i];const LONG q=s.seq;if(q<=0||q<done-3||(T_sieve>.5f&&!carNear(i,q,at)))continue;for(int j=0;j<s.n&&j<128;j++){const float* p=s.row[j].p;const float a=fabsf(p[0]-at.x),b=fabsf(p[1]-at.y);if(a>3||b>3)continue;near2=true;if(a<.001f&&b<.001f&&fabsf(p[2]-at.z)<.001f){in|=1u<<i;id=s.row[j].handle;break;}}}
 if(!near2||!device||!CgVsBones(device))return;
 // Skip shadow, mirror and secondary cameras.
 if(!rx)for(int i=3;i>=0;i--)for(int j=0;j<4;j++){const float v=i<3?vp[i*4+j]:at.x*vp[j]+at.y*vp[4+j]+at.z*vp[8+j]+vp[12+j];if(!(fabsf(v-g_vsc[8+i][j])<(i==3?.018f:.001f)))return;}
 Seen& s=seen[count];s.at=at;const float *a=g_vsc[64],*b=g_vsc[65],*c=g_vsc[66];s.x={a[0],b[0],c[0]};s.y={a[1],b[1],c[1]};s.z={a[2],b[2],c[2]};s.o=at+P{a[3],b[3],c[3]};
 if(fabsf(s.x.dot(s.x)-1)+fabsf(s.y.dot(s.y)-1)+fabsf(s.z.dot(s.z)-1)>.02f)return;
 s.exact=in!=0;if(!in){const Snap& t=ring[next&7];for(int j=0;j<t.n&&j<128&&!id;j++)if(like(t.row[j],s.o,s.x,s.y))id=t.row[j].handle;if(!id)return;}
 s.id=id;memcpy(s.clip,g_vsc[8],64);cur=count++;Dents::note(device,at,g_vsc[208][0]);
 if(in){      // the copy that has most cars where they are drawn; among equals (everything stands still) the one that is due
  int best=-1;for(int i=0;i<8;i++){if(in>>i&1)votes[i]++;const LONG q=ring[i].seq;if(!votes[i]||q<=0)continue;if(best<0||votes[i]>votes[best]||(votes[i]==votes[best]&&labs(q-next)<labs(ring[best].seq-next)))best=i;}
  if(best>=0){voted=ring[best].seq;votedAt=g_presents;}}
 if(rx&&waiting==g_presents){waiting=-1;inRow=0;placedLate++;if(late)late();}
 else if(rx&&placedLate){const CarRow* r=row(current(true),id);if(r){const float e=(P{r->p[0],r->p[1],r->p[2]}-s.o).len();now=std::max(now,e);looked++;}}      // QA runs: every other car against where its snow was put
}
// RTX: the pieces are ready, they wait for the first car the game draws in this frame. False: it draws none that we know, put them down at once.
static bool wait(void (*f)()){
 if(!qa){static int t=0;if(!t){t=1;qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;}}
 if(waiting>=0){waiting=-1;lost++;if(++inRow==25)Log("car poses: 25 frames without a car we know, snow on cars is put down at the start of the frame for a while");}
 if(T_poseold>.5f||!g_viewOn||(inRow>=25&&inRow++<400)){plain++;return false;}
 if(inRow>=400)inRow=0;late=f;waiting=g_presents;return true;
}
struct Base{P o;int id;};static Base base[128];static int bases=0;
// The place a piece was given at the start of the frame, exchanged for the one the game draws its car at.
template<class Q> static void rebind(Q& queue){
 const Snap* s=current(true);
 for(auto& q:queue)for(int i=0;i<bases;i++)if(!memcmp(&base[i].o,&q.o,12)){
  const Seen* own=nullptr;for(int j=0;j<count;j++)if(seen[j].id==base[i].id)own=&seen[j];const CarRow* r=row(s,base[i].id);
  if(own){q.o=own->o;q.a=own->x;q.b=own->y;q.z=own->z;}else if(r){q.o={r->p[0],r->p[1],r->p[2]};q.a={r->x[0],r->x[1],r->x[2]};q.b={r->y[0],r->y[1],r->y[2]};q.z={r->z[0],r->z[1],r->z[2]};}
  break;}
}
static P axes[128];static int rows[128];static const Seen* exact[128];static int used=0;
static P upFor(int row,P a,P b){
 for(int i=0;i<used;i++)if(rows[i]==row)return axes[i];
 return a.cross(b).unit();
}
// From the car's own metres to the screen, by the numbers of the game's draw call: no two roundings of a place kilometres from the origin.
static const float* projection(P o,P a,P b){
 static float out[16];if(scene==g_presents)for(int i=0;i<used;i++){
  const Seen* d=exact[i];if(!d||memcmp(&d->o,&o,12)||memcmp(&d->x,&a,12)||memcmp(&d->y,&b,12))continue;
  const P r[4]={d->x,d->y,d->z,d->o-d->at};for(int k=0;k<4;k++)for(int j=0;j<4;j++)out[k*4+j]=r[k].x*d->clip[j]+r[k].y*d->clip[4+j]+r[k].z*d->clip[8+j]+(k==3?d->clip[12+j]:0);
  return out;
 }
 return nullptr;
}
static void apply(bool rx){
 used=bases=0;if(T_live<.5f)return;const bool old=T_poseold>.5f;
 const Snap* s=current(rx);
 if(rx&&s&&s->seq==(old?counted:done)&&(old||votedAt!=g_presents))s=nullptr; // A missing marker must not reuse the previous frame.
 for(int i=0;i+2<n;i++){
  Record& r=f.list[i];const Record& m=f.list[i+2];if(r.k!=8||m.k!=22)continue;
  const int id=int(m.w);const CarRow* c=row(s,id);
  P at=r.a,y={r.alpha,r.meta,r.last},z=r.b.cross(y).unit();
  if(c){
   at={c->p[0],c->p[1],c->p[2]};fixed++;slip=std::max(slip,(at-r.a).len());
   r.a=at;r.b={c->x[0],c->x[1],c->x[2]};r.alpha=c->y[0];r.meta=c->y[1];r.last=c->y[2];
   y={r.alpha,r.meta,r.last};z={c->z[0],c->z[1],c->z[2]};
  }else missed++;
  // Remix is submitted at BeginScene, before the first game draw: rebind() does the same there as soon as a car is drawn.
  const Seen* q=nullptr;if(!rx&&scene==g_presents)for(int j=0;j<count&&!q;j++)if(seen[j].id==id)q=&seen[j];
  if(q){
   hits++;const CarRow* o=row(&ring[(std::min(LONG(made),LONG(counted)))&7],id);if(o){const float e=(P{o->p[0],o->p[1],o->p[2]}-q->o).len();was=std::max(was,e);wasSum+=e;}
   if(q->exact&&ring[voted&7].seq==voted&&voted!=counted){behind++;off=std::max(off,int(labs(voted-counted)));}
   if(old)q=nullptr;
  }
  if(q){r.a=at=q->o;r.b=q->x;r.alpha=q->y.x;r.meta=q->y.y;r.last=q->y.z;z=q->z;}
  if(bases<128)base[bases++]={at,id};
  if(used<128){rows[used]=i;axes[used]=z;exact[used++]=q;}
 }
}
static void report(){
 Log("car poses: %d from the list, %d from the script, script off by up to %.3f m; lists executed %ld, counted %ld, made %ld",fixed,missed,slip,done,counted,made);
 if(hits)Log("car poses: %d cars matched with the game's own draw; counted as before, their snow would lie %.3f m beside them on average, %.3f at most (%d cars on another list, up to %d lists off)%s",hits,wasSum/hits,was,behind,off,T_poseold>.5f?" - TEST: and so it is drawn now":", now 0");
 if(placedLate||lost||plain)Log("car poses: RTX pieces put down at the first car drawn %d times, no car drawn %d, at the start of the frame %d; %d other cars looked at, at most %.4f m from their snow",placedLate,lost,plain,looked,now);
 fixed=missed=hits=behind=off=looked=placedLate=lost=plain=0;slip=was=wasSum=now=0;
}
static void observe(IDirect3DDevice9* device){remember(device);}
}
namespace Yard{static void capture(P eye);}
namespace Storm{namespace Throw{static void capture(P eye);}}
// Radar_hk, update thread
static void burn(float ms);
static bool WinterCapture(){
 lanePrep=GetCurrentThreadId();if(T_dragp>0)burn(T_dragp);
 Detail::tick(stamp&&!dead&&T_off<.5f&&(g_pauseUp||GetTickCount()-stamp<2500),T_detail);
 if(!stamp||dead||T_off>.5f)return false;
 P eye;{std::lock_guard<std::mutex> lock(m);eye=tx.cam;}
 if(RxDents::active)RxDents::expire();
 Yard::capture(eye);const bool made=LivePose::capture(eye);if(made)Storm::Throw::capture(eye);return made;
}
