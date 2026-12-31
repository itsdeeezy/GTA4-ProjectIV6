// FusionFix: every mark in the snow within 94 m on the graphics card, 6.25 cm a texel, 192 x 192 m around the eye.
// The marks stay where they always were (SnowField.h: press, rim, melt, time of each cell); a square metre that changed is copied over,
// with its own smaller levels, so far tracks have exactly the shape of near ones. The texture is used round and round: a place on the map
// always has the same texel, nothing moves when the eye does. Near pieces (rings 0 to 2) carry their marks as real geometry; from 21 m on
// the shader lowers and shades the snow by this map, and no piece is built again because a car drove past.
// VIWinter.ini WinterTrackMap = 0: as before, marks far away only as geometry.
// Near pieces take from here what their own mesh does not have yet: each point knows how far marks have lowered it when it was built, the shader does the
// rest, and when the new mesh comes the rest is nothing. So a track stands behind the wheel in the same frame. TrailsAtOnce = 0: near tracks wait for their mesh.
// B = how fresh the last wheel is: the floor it has just pressed is darker and smooth, in slush it is a wet band that closes again.
// A = which way the tyre rolled there (SnowField.h, ways): the shader draws its tread in that direction. Read it only at the middle of a texel.
namespace TrackMap {
using namespace Snow;
static constexpr int TILES=192,SIDE=TILES*16,LEVELS=5,ATLAS=16,ring=3;            // ring = the first one that takes its marks from here
static IDirect3DTexture9 *map=nullptr,*level=nullptr,*stage=nullptr,*levelStage=nullptr;static IDirect3DSurface9 *to[LEVELS]={},*from[LEVELS]={},*levelTo=nullptr,*levelFrom=nullptr;
static int again=0;static float apartMost=0;                  // copies nothing had asked for, and how far two sheets of one place lay apart
static int want=-1;static std::atomic<bool> on{false};static bool bad=false;static int copied=0,cleared=0,calls=0,smalls=0,smallAge=0;static double cost=0,worst=0;static int framesSeen=0;
struct Cell{int x=INT_MIN,y=0,patch=-1;float laidAt=0,z=0;int full=0;bool warm=false;};      // full = texels with a mark, of 256
static std::vector<unsigned> mine;static size_t head=0;      // urgent ones the helper has taken over
static std::vector<Cell> cell;static std::vector<unsigned> urgent;static unsigned hand=0;static unsigned char queued[limit]={};static float queuedAt[limit]={};      // each square metre once in the list
static constexpr float fresh9=.012f;                    // this much new snow (about a minute of it) and the floor of a rut looks like before the wheel
static std::atomic<bool> helperGone{false};static void settle();
static void lose(){settle();
 for(auto& s:to)if(s){s->Release();s=nullptr;}for(auto& s:from)if(s){s->Release();s=nullptr;}for(auto s:{&levelTo,&levelFrom})if(*s){(*s)->Release();*s=nullptr;}
 for(auto t:{&map,&level,&stage,&levelStage})if(*t){(*t)->Release();*t=nullptr;}cell.clear();smalls=0;urgent.clear();mine.clear();head=0;memset(queued,0,sizeof queued);on=bad=false;
}
static bool ready(IDirect3DDevice9* d){
 if(want<0){char t[16]={};GetPrivateProfileStringA("Winter","WinterTrackMap","1",t,sizeof(t),(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());want=atoi(t)!=0;}
 if(!want||bad)return false;if(map)return true;
 IDirect3DDevice9* r=Raw::of(d);bool ok=SUCCEEDED(r->CreateTexture(SIDE,SIDE,LEVELS,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&map,nullptr))&&SUCCEEDED(r->CreateTexture(TILES,TILES,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&level,nullptr))
  &&SUCCEEDED(r->CreateTexture(ATLAS*16,ATLAS*16,LEVELS,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&stage,nullptr))&&SUCCEEDED(r->CreateTexture(ATLAS,ATLAS,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&levelStage,nullptr));
 for(int i=0;i<LEVELS&&ok;i++)ok=SUCCEEDED(map->GetSurfaceLevel(i,&to[i]))&&SUCCEEDED(stage->GetSurfaceLevel(i,&from[i]));
 ok=ok&&SUCCEEDED(level->GetSurfaceLevel(0,&levelTo))&&SUCCEEDED(levelStage->GetSurfaceLevel(0,&levelFrom));
 if(!ok){lose();bad=true;Log("track map: no texture, off");return false;}
 // A new texture holds anything: empty it once, in pieces as large as the copy buffer.
 for(int i=0;i<LEVELS;i++){D3DLOCKED_RECT q;const int n=(ATLAS*16)>>i;if(SUCCEEDED(from[i]->LockRect(&q,nullptr,0))){for(int y=0;y<n;y++)memset((char*)q.pBits+y*q.Pitch,0,n*4);from[i]->UnlockRect();}
  for(int y=0;y<SIDE>>i;y+=n)for(int x=0;x<SIDE>>i;x+=n){POINT p={x,y};r->UpdateSurface(from[i],nullptr,to[i],&p);}}
 cell.assign(TILES*TILES,Cell{});on=true;Log("track map: %d x %d, %.1f cm a texel, %.0f MB on the card",SIDE,SIDE,6.25f,SIDE*double(SIDE)*4*1.332/1048576);return true;
}
static int wrap(int v){v%=TILES;return v<0?v+TILES:v;}
static bool shows(int x,int y){if(!on||cell.empty())return false;const Cell& c=cell[wrap(x)+wrap(y)*TILES];return c.x==x&&c.y==y&&c.patch>=0;}      // guard is held: the card has a picture of this square metre
static const bool told=(TrackMemory::Places::onCard=shows,true);
static void touch(unsigned patch){if(!on||patch>=limit||queued[patch])return;queued[patch]=1;queuedAt[patch]=pressedAt;urgent.push_back(patch);}          // guard is held
// The marks at one point exactly as the vertex shader reads them from the map (its smaller level for ring 2), and how far its formula lowers snow of that depth. Builder thread, guard is held.
static void seen(P p,bool coarse,float& press,float& lift){
 const float u=coarse?p.x*8-.25f:p.x*16,v=coarse?p.y*8-.25f:p.y*16;const int i=down(u),j=down(v),n=coarse?2:1;const float a[2]={1-(u-i),u-i},b[2]={1-(v-j),v-j};press=lift=0;
 if(!tile(i*n>>4,j*n>>4,p.z,false)&&!tile((i*n+2*n-1)>>4,j*n>>4,p.z,false)&&!tile(i*n>>4,(j*n+2*n-1)>>4,p.z,false)&&!tile((i*n+2*n-1)>>4,(j*n+2*n-1)>>4,p.z,false))return;
 for(int y=0;y<2*n;y++)for(int x=0;x<2*n;x++){const float w=a[x/n]*b[y/n]/(n*n);if(w<=1e-4f)continue;const Grain g=sample(i*n+x,j*n+y,p.z);press+=w*sat(g.press);lift+=w*.16f*sat(g.lift/.16f);}
}
static float lowers(float deep,float press,float lift){const float share=std::min(.45f,.20f+.26f*sat(1-climate.loose/std::max(.01f,amount)));return deep*press*(1-share)-lift*(1-press)*sat(deep*40);}
// A handful of changed square metres on their way to the card, with their smaller levels (256 + 64 + 16 + 4 + 1 texels).
struct Batch{struct Job{int x,y,patch;float z;};static constexpr int most=48;int n=0;Job job[most];unsigned px[most][341];};static Batch box;
// Which square metres to copy, and their texels. slices: a helper, that lets go of the field between small portions; else the field is held already (or, held = false, somebody else has it).
static void gather(Batch& b,int cx,int cy,float eyeZ,bool slices,bool held){
 constexpr int most=Batch::most;int& n=b.n;n=0;
 auto inside=[&](int x,int y){return x>=cx-TILES/2+1&&x<cx+TILES/2-1&&y>=cy-TILES/2+1&&y<cy+TILES/2-1;};
 auto portion=[&](auto work){if(slices){Behind l(4);work();}else work();};
 if(slices||held){
  const float falls=T_trails>.01f?std::min(1.f,T_trails)*(climate.rate>1e-5f?1.f:.45f):0.f;
  auto take=[&](unsigned ix,bool changed){
   if(changed){queued[ix]=0;if(queuedAt[ix]>0){Rolling::arrived(now-queuedAt[ix]);queuedAt[ix]=0;}}
   const Patch& p=patches[ix];if(p.key<0||!p.key)return;const int x=int(p.key>>34)-100000,y=int((p.key>>14)&0xfffff)-100000;if(!inside(x,y))return;
   Cell& c=cell[wrap(x)+wrap(y)*TILES];const bool same=c.x==x&&c.y==y;
   // Its old tracks are still being put back: until they are all in it the card keeps the picture it has of the place.
   if(T_field>.5f&&!whole9[ix]&&same&&c.patch>=0&&TrackMemory::Places::missing(x,y))return;
   const bool had=same&&c.patch>=0&&patches[c.patch].key>=0&&(patches[c.patch].key>>14)==(p.key>>14);        // its sheet may have been given to another place since
   // Two sheets over one square metre (a street and the bridge above it, a lane and what a van has left at the height of its body). Less than
   // a storey apart they are one picture, else the one nearer to the eye counts. An empty sheet never wipes out the other one: the two used
   // to take turns several times a second, and the lanes in the distance blinked.
   if(had&&c.patch!=int(ix)){const float dz=fabsf(patches[c.patch].z-p.z);if(dz<1.3f){if(!changed)return;}else if(fabsf(patches[c.patch].z-eyeZ)<=fabsf(p.z-eyeZ))return;}
   if(had&&c.patch==int(ix)&&!changed&&(laid-c.laidAt)*refill<(c.warm?.0055f:.02f))return;
   const Patch* sheet[3]={&p};int sheets=1;const int level=int(p.key&16383);for(int k:{-1,1}){auto it=lookup.find((p.key&~16383ll)|((level+k)&16383));if(it!=lookup.end()&&fabsf(patches[it->second].z-p.z)<1.3f){apartMost=std::max(apartMost,fabsf(patches[it->second].z-p.z));sheet[sheets++]=patches+it->second;}}
 const int torn=T_field>.5f?TrackMemory::Places::torn(x,y):0;softEdge[ix]=torn!=0;      // sides where the tracks go on but nothing of them is held: there they run out over most of a metre, ragged
   unsigned char any=0,warm=0;unsigned* q=b.px[n];int low=int(ix);memset(q,0,1024);
   for(int s=0;s<sheets;s++){const Patch& p=*sheet[s];unsigned char mine=0;
   for(int i=0;i<256;i++){const Grain g=p.g[i].open();const Age a=age(g);const float keep=torn?TrackMemory::Places::runsOut(torn,x,y,i):1.f,fade=a.fade*keep,pit=a.pit*keep;
    const unsigned R=unsigned(255*sat(g.press*pit)+.5f),G=unsigned(255*sat(g.lift*fade/.16f)+.5f),B=unsigned(255*falls*sat(g.press*1.5f)*sat(1-a.fresh/fresh9)*keep+.5f),A=ways[&p-patches][i];mine|=(R|G)!=0;warm|=B>3;
    if(!s)q[i]=(R|G|B?A:0)<<24|R<<16|G<<8|B;else{const unsigned o=q[i];q[i]=(R>(o>>16&255)?A:o>>24)<<24|std::max(R,o>>16&255)<<16|std::max(G,o>>8&255)<<8|std::max(B,o&255);}}
    if(mine&&(!any||p.z<patches[low].z))low=int(&p-patches);any|=mine;}
   if(!any&&!(had&&fabsf(patches[c.patch].z-p.z)<1.3f))return;
   if(!changed&&had)again++;
   if(SnowMarks::on()){                                  // S place, sheet before>after, their heights, marked texels before>after: a square that blinks shows up here as a pair that repeats
    int full=0;for(int i=0;i<256;i++)full+=q[i]!=0;const int next=any?low:-1;if(same&&(c.patch!=next||abs(full-c.full)>24))SnowMarks::put("S%d,%d %d>%d z%.2f>%.2f %d>%d/%d",x,y,c.patch,next,c.z,patches[low].z,c.full,full,sheets);c.full=full;}
   const float z=patches[low].z;c.x=x;c.y=y;c.laidAt=laid;c.z=z;c.warm=warm!=0;c.patch=any?low:-1;b.job[n++]={x,y,c.patch,z};};
  portion([&]{if(head>=mine.size()){mine.clear();head=0;}mine.insert(mine.end(),urgent.begin(),urgent.end());urgent.clear();});
  while(head<mine.size()&&n<most)portion([&]{const int to=n+6;for(int k=0;k<200&&n<to&&n<most&&head<mine.size();k++)take(mine[head++],true);});
  if(head>4096){mine.erase(mine.begin(),mine.begin()+head);head=0;}
  static UINT turn=0;if(++turn&1)for(int r=0;r<4;r++)portion([&]{for(int k=0;k<40&&n<most&&cursor;k++){      // how old prints fill in: every other frame is often enough. New ones (urgent) come at once
   hand=(hand+1)%cursor;take(hand,false);}});
 }
 // Places that have gone out of reach are emptied before the same texels come round again on the other side.
 static int row=0;for(int r=0;r<2;r++)portion([&]{for(int k=0;k<3;k++){row=(row+1)%TILES;for(int i=0;i<TILES&&n<most;i++){Cell& c=cell[i+row*TILES];if(c.patch<0||(inside(c.x,c.y)&&patches[c.patch].key>=0&&(laid-c.laidAt<.06f||patches[c.patch].key>>14==key3(c.x,c.y,0)>>14)))continue;memset(b.px[n],0,1024);b.job[n++]={c.x,c.y,-1,c.z};c.patch=-1;cleared++;}}});
 for(int k=0;k<n;k++){const unsigned* a=b.px[k];unsigned* o=b.px[k]+256;for(int w=8;w;w>>=1){for(int y=0;y<w;y++)for(int x=0;x<w;x++){const unsigned p=a[2*x+2*y*2*w],q=a[2*x+1+2*y*2*w],c=a[2*x+(2*y+1)*2*w],e=a[2*x+1+(2*y+1)*2*w];unsigned v=0;for(int s=0;s<32;s+=8)v|=(((p>>s&255)+(q>>s&255)+(c>>s&255)+(e>>s&255)+2)>>2)<<s;o[x+y*w]=v;}a=o;o+=w*w;}}
}
// The drawing thread: into the copy buffer and over to the card. mapstrip: 0 = every square and every level by itself, as before.
// 1: neighbours go over as one strip: a wheel changes a row of square metres, and each of them took six calls. Laid in the copy buffer along x or along y,
// whichever gives fewer strips. 2: also the smaller levels, which only far snow reads, in every fourth picture, each square once however often it has changed since.
struct Sheet{int x,y;const unsigned* px;};struct Run{int from,many;};struct Way{int order[Batch::most];Run run[Batch::most];int n=0;bool up=false;};
static struct{int x,y;unsigned px[85];} lesser[Batch::most];
static void ways_(Way& out,const Sheet* job,int n){
 static Way w[2];const bool strip=T_mapstrip>.5f;int best=0;
 for(int way=0;way<(strip?2:1);way++){
  Way& q=w[way];int* o=q.order;q.n=0;q.up=way!=0;for(int k=0;k<n;k++)o[k]=k;
  if(strip)std::stable_sort(o,o+n,[&](int a,int c){const int a0=way?job[a].x:job[a].y,c0=way?job[c].x:job[c].y;return a0!=c0?a0<c0:(way?job[a].y<job[c].y:job[a].x<job[c].x);});      // stable: of two pictures of one place the later stays the later
  for(int k=0;k<n;k++){if(strip&&k%ATLAS&&q.n){const Sheet &p=job[o[k-1]],&c=job[o[k]];const bool next=way?c.x==p.x&&c.y==p.y+1&&wrap(c.y):c.y==p.y&&c.x==p.x+1&&wrap(c.x);if(next){q.run[q.n-1].many++;continue;}}q.run[q.n++]={k,1};}
  if(way&&q.n<w[0].n)best=1;}
 out=w[best];
}
static int col(const Way& w,int k){return w.up?k/ATLAS:k%ATLAS;}static int row(const Way& w,int k){return w.up?k%ATLAS:k/ATLAS;}
static void over(IDirect3DDevice9* r,const Way& way,const Sheet* job,IDirect3DSurface9* a,IDirect3DSurface9* z,int w){
 for(int i=0;i<way.n;i++){const Run& u=way.run[i];const int x=col(way,u.from),y=row(way,u.from);const RECT s={x*w,y*w,(x+(way.up?1:u.many))*w,(y+(way.up?u.many:1))*w};const Sheet& j=job[way.order[u.from]];const POINT p={wrap(j.x)*w,wrap(j.y)*w};r->UpdateSurface(a,&s,z,&p);calls++;}
}
static bool carry(IDirect3DDevice9* r,const Way& way,const Sheet* job,int n,int first,int last){
 size_t from9=0;for(int i=first;i<=last;i++){
  D3DLOCKED_RECT q;const int w=16>>i,most=std::min(n,ATLAS)*w,lines=((n+ATLAS-1)/ATLAS)*w;const RECT part={0,0,way.up?lines:most,way.up?most:lines};      // only what is filled: the 64-bit bridge sends whatever was locked
  if(FAILED(from[i]->LockRect(&q,T_mapstrip>.5f?&part:nullptr,0)))return false;
  for(int k=0;k<n;k++){const unsigned* px=job[way.order[k]].px+from9;char* at=(char*)q.pBits+row(way,k)*w*q.Pitch+col(way,k)*w*4;for(int y=0;y<w;y++)memcpy(at+y*q.Pitch,px+y*w,w*4);}
  from[i]->UnlockRect();from9+=w*w;over(r,way,job,from[i],to[i],w);}
 return true;
}
static void sendSmall(IDirect3DDevice9* r){
 smallAge=0;if(!smalls)return;Sheet job[Batch::most];for(int k=0;k<smalls;k++)job[k]={lesser[k].x,lesser[k].y,lesser[k].px};static Way way;ways_(way,job,smalls);carry(r,way,job,smalls,1,LEVELS-1);smalls=0;
}
static void send(IDirect3DDevice9* d,const Batch& b){
 const int n=b.n;IDirect3DDevice9* r=Raw::of(d);const bool rare=T_mapstrip>1.5f;if(smalls&&(++smallAge>=4||!rare||smalls+n>Batch::most))sendSmall(r);if(!n)return;
 Sheet job[Batch::most];for(int k=0;k<n;k++)job[k]={b.job[k].x,b.job[k].y,b.px[k]};static Way way;ways_(way,job,n);
 if(!carry(r,way,job,n,0,rare?0:LEVELS-1))return;
 if(rare)for(int k=0;k<n;k++){int i=0;while(i<smalls&&(wrap(lesser[i].x)!=wrap(job[k].x)||wrap(lesser[i].y)!=wrap(job[k].y)))i++;if(i==smalls)smalls++;lesser[i].x=job[k].x;lesser[i].y=job[k].y;memcpy(lesser[i].px,job[k].px+256,sizeof lesser[i].px);}
 D3DLOCKED_RECT q;if(SUCCEEDED(levelFrom->LockRect(&q,nullptr,0))){for(int k=0;k<n;k++){const auto& j=b.job[way.order[k]];const unsigned v=unsigned(down(j.z*4+.5f))&255;((unsigned*)((char*)q.pBits+row(way,k)*q.Pitch))[col(way,k)]=0xff000000|v<<16|(j.patch>=0?0xff00:0);}levelFrom->UnlockRect();
  over(r,way,job,levelFrom,levelTo,1);}
 copied+=n;if(SnowMarks::on())SnowMarks::put("T%d",n);
}
// The helper: 0 nothing to do, 1 asked, 2 a batch is ready. Whoever finds its number owns the batch, the cells and the list.
static std::atomic<int> stage9{0};static struct{int cx,cy;float z;}wish9;static HANDLE bell9=nullptr;
static void settle(){while(stage9==1&&!helperGone)Sleep(0);stage9=0;}      // the pictures go: whatever it has gathered is gathered again
static DWORD WINAPI gatherer(void*){Short::guard("track map",[]{for(;;){WaitForSingleObject(bell9,INFINITE);if(stage9.load(std::memory_order_acquire)!=1)continue;gather(box,wish9.cx,wish9.cy,wish9.z,true,false);stage9.store(2,std::memory_order_release);}});helperGone=true;stage9=0;return 0;}
// The drawing thread, once a frame.
static void step(IDirect3DDevice9* d){
 if(!ready(d))return;const auto t0=std::chrono::steady_clock::now();
 const int cx=down(f.cam.x),cy=down(f.cam.y);const bool helps=fast(4)&&!helperGone&&!SnowMarks::on();const int at=stage9.load(std::memory_order_acquire);
 if(at==2){send(d,box);stage9=0;}
 if(at!=1){
  if(helps){
   if(!bell9){bell9=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE h=bell9?CreateThread(nullptr,0,gatherer,nullptr,0,nullptr):nullptr;if(h)CloseHandle(h);else helperGone=true;}
   if(!helperGone){wish9={cx,cy,f.cam.z};stage9.store(1,std::memory_order_release);SetEvent(bell9);}
  }else{std::unique_lock<std::mutex> l(guard,std::try_to_lock);gather(box,cx,cy,f.cam.z,false,l.owns_lock());if(l.owns_lock())l.unlock();send(d,box);}
 }
 const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();cost+=ms;worst=std::max(worst,ms);framesSeen++;
}
static void bind(IDirect3DDevice9* d){
 const float share=std::min(.45f,.20f+.26f*sat(1-climate.loose/std::max(.01f,amount))),c[4]={share,on?1.f:0.f,1.f/TILES,1.f/SIDE};
 d->SetVertexShaderConstantF(6,c,1);d->SetPixelShaderConstantF(5,c,1);if(!on)return;
 const DWORD v0=D3DVERTEXTEXTURESAMPLER0;d->SetTexture(v0,map);d->SetTexture(v0+1,level);d->SetTexture(8,map);
 for(DWORD s:{v0,v0+1,DWORD(8)}){d->SetSamplerState(s,D3DSAMP_ADDRESSU,1);d->SetSamplerState(s,D3DSAMP_ADDRESSV,1);const DWORD k=s==v0+1?1:s==v0?2:3;d->SetSamplerState(s,D3DSAMP_MINFILTER,k);d->SetSamplerState(s,D3DSAMP_MAGFILTER,k==1?1:2);d->SetSamplerState(s,D3DSAMP_MIPFILTER,k==1?0:2);
  d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(s,D3DSAMP_MIPMAPLODBIAS,0);d->SetSamplerState(s,D3DSAMP_MAXMIPLEVEL,0);d->SetSamplerState(s,D3DSAMP_MAXANISOTROPY,s==8?16:1);}
}
static void unbind(IDirect3DDevice9* d){if(!on)return;const DWORD v0=D3DVERTEXTEXTURESAMPLER0;d->SetTexture(v0,nullptr);d->SetTexture(v0+1,nullptr);d->SetTexture(8,nullptr);}
static void report(){if(framesSeen&&on)Log("track map: %d square metres copied with %d calls, %d of them only because snow has fallen on them, %d emptied, %.3f ms a frame, %.2f at most; two sheets of one place up to %.2f m apart",copied,calls,again,cleared,cost/framesSeen,worst,apartMost);copied=calls=again=cleared=framesSeen=0;apartMost=0;cost=worst=0;}
}
