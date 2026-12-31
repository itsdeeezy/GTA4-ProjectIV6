// Ice that gives way. Who or what goes into a frozen pond breaks it: the small plates under him leave the sheet exactly where they lay, tip, dive,
// come up again and swim apart in the dark water; the rim sags and is soaked, cracks run out, water and chips fly in a ring. After a good minute
// the hole freezes again from its rim inwards, the pieces freeze in with it, five minutes later new snow can lie there.
// Record 46 (Ice.cs) = who touches the water: a = lowest point, b = forward x y and speed, w = half width, h = half length, alpha = height,
// meta = 0 person or thing, 1 car, 2 explosion. Only near a pond, otherwise nothing here runs. Off: VIWinter.ini IceBreaks=0.
namespace Frozen {
struct Shard{P at;float wz,yaw,tx,ty;P v;float spin,wx,wy,R,thick,own,born;bool drowned,ride,still,fixed;P home;std::vector<V> v0;std::vector<UINT> t;};
struct Pusher{P at,fwd;float w,h,speed;int kind;};
static std::vector<Shard> shards;static std::vector<Pusher> pushers;static double floeMs=0,floeMost=0;static int floeFrames=0,broken=0;static bool moved=false;
static bool breaks(){static int is=-1;if(is<0){is=1;if(FILE* q=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,q)){int v=0;if(sscanf(l," IceBreaks = %d",&v)==1){is=v!=0;break;}}fclose(q);}}return is==1;}
// Every piece of the sheet this hole reaches is laid anew. The old one stays until the new one is there.
static void mark(const Hole& h,float more){
 for(auto& t:tiles)if(t.body==h.body&&h.x+h.r+more>t.at.x&&h.x-h.r-more<t.at.x+SIDE&&h.y+h.r+more>t.at.y&&h.y-h.r-more<t.at.y+SIDE){t.built=false;t.urgent=true;t.wish++;}}
static void splash(P at,P v,float r,float life,float alpha,int type,UINT seed){if(splashes.size()<160)splashes.push_back({31,at,v,r,life,alpha,float(type+8*(seed&0xffff)),0});}
// One small plate of the pattern becomes a body of its own, with the rim it had in the sheet.
static bool loosen(const Body& b,int i,int j,bool thin,float t,int half=0){      // half 1, 2: the two parts of a plate that breaks once more
 const P c=centre(i,j,C2);Cut q[24]={{{c.x-2.4f,c.y-2.4f,0},-1},{{c.x+2.4f,c.y-2.4f,0},-1},{{c.x+2.4f,c.y+2.4f,0},-1},{{c.x-2.4f,c.y+2.4f,0},-1}};int s=4;
 for(int v=-3;v<4&&s>2;v++)for(int u=-3;u<4&&s>2;u++)if(u||v)s=clip(q,s,c,centre(i+u,j+v,C2),0);if(s<3)return false;
 if(half){P m={0,0,0};for(int r=0;r<s;r++)m=m+q[r].p*(1.f/s);const float g=6.283f*cellular(i,j,52);const P d=P{cosf(g),sinf(g),0}*(half==1?.5f:-.5f);s=clip(q,s,m+d,m-d,0);if(s<3)return false;}
 std::vector<P> rim;for(int r=0;r<s;r++){const P a=q[r].p,d=q[(r+1)%s].p-a;const int k=std::min(3,1+int(d.len()/.30f));for(int y=0;y<k;y++)rim.push_back(a+d*(float(y)/k));}
 P m={0,0,0};for(auto& p:rim){float x=p.x,y=p.y;bend(b,holes,x,y,brink(b,shore(b,x,y),x,y),x,y);p={x,y,0};m=m+p*(1.f/rim.size());}
 const int M=int(rim.size());float wide=0;for(auto& p:rim)wide+=(p-m).len()/M;if(wide<.12f)return false;
 Shard k={};auto surface=[&](P p){const float a=shore(b,p.x,p.y);return top(b,p.x,p.y,a,Snow::amount,brink(b,a,p.x,p.y));};const Top mid=surface(m);const UINT id=UINT(i)*7919u^UINT(j)*104729u^UINT(half)*977u;
 k.home=k.at={m.x,m.y,thin?.012f:mid.h};k.wz=b.z;k.R=wide;k.thick=thin?.03f:.09f+.06f*hash(id);k.own=6.283f*hash(id+1);k.born=t;
 auto add=[&](P p,P n,float side,float snow,float white,float wet){k.v0.push_back({p,Bench::way(n,side),D3DCOLOR_ARGB(int(255*(1-sat(wet))),int(255*sat(snow)),int(255*sat(white)),0)});return UINT(k.v0.size()-1);};
 const float snow=thin?0:1.f;const P U={0,0,1};const UINT hub=add({0,0,0},U,0,mid.s*snow,thin?.10f:std::max(.12f,mid.w),0);std::vector<UINT> in(M),ed(M);std::vector<P> e(M);
 for(int r=0;r<M;r++){const P l=rim[r]-m;const Top z=surface(m+l*.80f);const float bite=sq(hash(id+11*r+3));in[r]=add({l.x*.80f,l.y*.80f,thin?0:z.h-mid.h},U,0,z.s*snow,thin?.12f:std::max(.22f,z.w),.05f);
  const float cut=1-std::min(.2f,(.006f+.045f*bite)/std::max(.1f,l.len()));e[r]={l.x*cut,l.y*cut,(thin?0:z.h-mid.h)-.006f-.018f*bite};ed[r]=add(e[r],U,0,z.s*snow*.45f,.95f,.15f);}
 for(int r=0;r<M;r++){const int o=(r+1)%M;for(UINT x:{hub,in[r],in[o],in[r],ed[r],in[o],in[o],ed[r],ed[o]})k.t.push_back(x);
  const P d=e[o]-e[r],n=P{d.y,-d.x,0}.unit();const P lo1={e[r].x*.96f,e[r].y*.96f,-k.thick},lo2={e[o].x*.96f,e[o].y*.96f,-k.thick};
  const UINT x[4]={add(e[r],n,1,0,.95f,.1f),add(e[o],n,1,0,.95f,.1f),add(lo1,n,1,0,.25f,.4f),add(lo2,n,1,0,.25f,.4f)};for(int y:{0,1,2,2,1,3})k.t.push_back(x[y]);
  const P D={0,0,-1};const UINT z[3]={add({0,0,-k.thick*1.15f},D,1,0,.2f,.3f),add(lo1,D,1,0,.25f,.3f),add(lo2,D,1,0,.25f,.3f)};for(int y:{0,1,2})k.t.push_back(z[y]);}
 if(shards.size()>=240)shards.erase(shards.begin());shards.push_back(std::move(k));broken++;return true;
}
static void breakAt(const Body& b,int body,float x,float y,float r,int kind,P from,float speed,float t){
 const float a=shore(b,x,y);if(a<.75f)return;const float e=brink(b,a,x,y);if(e>13)return;
 bool first=true;for(auto& h:holes){const float d=sqrtf(sq(h.x-x)+sq(h.y-y));if(d<.55f*std::max(h.r,r)&&t-h.born<OPEN){if(t-h.born>4)h.born=t-2;return;}if(d<h.r+2.2f&&t-h.born<OPEN)first=false;}
 const UINT seed=UINT(x*977)*31u^UINT(y*1499);const std::vector<Hole> before=holes;if(holes.size()>=160){const Hole old=holes.front();holes.erase(holes.begin());mark(old,3);}
 holes.push_back({x,y,r,t,t,seed,BYTE(e>.5f?0:kind==2?3:kind==1?2:first?1:0),body});const Hole& h=holes.back();
 const int R=2+int(r*1.2f/C2),ci=down(x/C2),cj=down(y/C2);
 for(int v=-R;v<=R;v++)for(int u=-R;u<=R;u++){const int i=ci+u,j=cj+v;const P q=centre(i,j,C2);const float d=sqrtf(sq(q.x-x)+sq(q.y-y));if(d>=r*(.80f+.40f*cellular(i,j,50)))continue;
  const float was=remains(before,t,i,j);if(was==0||shore(b,q.x,q.y)<.3f)continue;const bool sheet=!missing(b,q.x,q.y);if(!sheet&&cellular(i,j,51)>.40f)continue;
  if(was>0)for(size_t k=0;k<shards.size();)if(sq(shards[k].at.x-q.x)+sq(shards[k].at.y-q.y)<.16f){shards.erase(shards.begin()+k);}else k++;      // what was frozen in here breaks up with it
  const bool two=cellular(i,j,53)<.42f;for(int half=two?1:0;half<(two?3:1);half++){if(!loosen(b,i,j,was>0&&was<.7f,t,half))continue;Shard& s=shards.back();
  P away={s.at.x-from.x,s.at.y-from.y,0};const float l=away.len();away=l>.05f?away*(1/l):P{hash(seed+i)-.5f,hash(seed+j)-.5f,0}.unit();const float g=hash(UINT(i*37+j+half*501)^seed),hard=kind==2?3.2f:kind==1?1.5f:.7f+.12f*speed;
  s.v=away*(hard*(.25f+.6f*g));s.v.z=kind==2?hard*(.5f+1.3f*g)*std::max(.2f,1.2f-d/r):-(.25f+.5f*g)*std::min(1.6f,hard);
  s.wx=away.x*hard*(1.2f+2.2f*g)*(kind==2?-1.f:1.f);s.wy=away.y*hard*(1.2f+2.2f*g)*(kind==2?-1.f:1.f);s.spin=(g-.5f)*1.6f*std::min(2.f,hard);s.drowned=hash(UINT(i*53+j*7+half*77)^seed)<(kind==1?.34f:.18f);}}
 // A ring of water and chips
 const int spots=kind==2?16:kind==1?9:first?9:4;const float force=kind==2?2.2f:kind==1?1.35f:.55f+.09f*std::min(6.f,speed);
 for(int k=0;k<spots;k++){const float g=6.283f*(k+.6f*hash(seed+k))/spots,u=.65f+.6f*hash(seed+k+40);const P o={cosf(g),sinf(g),0};splash({x+o.x*r*.7f,y+o.y*r*.7f,b.z+.05f},P{o.x*1.5f*u,o.y*1.5f*u,2.3f*u}*force,.10f+.06f*force,.55f+.35f*force,.75f,k%3==2?5:6,seed+k*17);}
 if(kind)splash({x,y,b.z+.1f},{0,0,2.6f*force},r*.35f,1.1f,.5f,4,seed+99);
 mark(h,kind==2?7:first||kind?4.f:2.f);
}
static void touch(const Record& r,float t){
 for(int k=0;k<int(bodies.size());k++){const Body& b=*bodies[k];if(b.salt||b.ready!=1||barred(b)||r.a.x<b.x0||r.a.x>b.x1||r.a.y<b.y0||r.a.y>b.y1)continue;
  const int kind=int(r.meta);if(kind<2&&(r.a.z>b.z+.04f||r.a.z+r.alpha<b.z-.20f))continue;if(kind==2&&fabsf(r.a.z-b.z)>2.5f)continue;
  P w={r.b.x,r.b.y,0};w=w.len()>.01f?w.unit():P{0,1,0};pushers.push_back({{r.a.x,r.a.y,b.z},w,r.w,r.h,r.b.z,kind});
  if(kind==2){breakAt(b,k,r.a.x,r.a.y,r.w,2,r.a,6,t);continue;}
  const float radius=kind==1?r.w*1.25f:std::max(r.w*1.6f,.56f)+.12f*hash(UINT(r.last)+UINT(r.a.x*3))+std::min(.22f,.05f*r.b.z);const int parts=kind==1?std::max(1,int(r.h*2/(radius*1.15f)+.99f)):1;
  for(int p=0;p<parts;p++){const float s=parts>1?(p/float(parts-1)*2-1)*std::max(0.f,r.h-radius*.6f):0;breakAt(b,k,r.a.x+w.x*s,r.a.y+w.y*s,radius,kind,{r.a.x+w.x*s,r.a.y+w.y*s,0},r.b.z,t);}}
}
static void swim(float dt,float t,bool rx){
 for(auto& s:shards){if(s.fixed)continue;
  const float eq=(s.drowned?-.42f:.12f*s.thick+.006f)+(s.ride?.8f*s.thick:0);const bool falls=s.at.z>eq+.24f;
  if(falls)s.v.z-=9.81f*dt;else{s.v.z+=(-(s.at.z-eq)*58-s.v.z*5.2f)*dt;s.wx+=(-s.tx*38-s.wx*3.f)*dt;s.wy+=(-s.ty*38-s.wy*3.f)*dt;const float k=expf(-1.15f*dt);s.v.x*=k;s.v.y*=k;s.spin*=expf(-.9f*dt);}
  s.at=s.at+s.v*dt;s.tx=std::min(1.6f,std::max(-1.6f,s.tx+s.wx*dt));s.ty=std::min(1.6f,std::max(-1.6f,s.ty+s.wy*dt));s.yaw+=s.spin*dt;
  for(auto& p:pushers){if(p.kind==2)continue;const P side={p.fwd.y,-p.fwd.x,0},q={s.at.x-p.at.x,s.at.y-p.at.y,0};const float u=q.dot(side),v=q.dot(p.fwd),cu=std::min(p.w,std::max(-p.w,u)),cv=std::min(p.h,std::max(-p.h,v));
   P n=side*(u-cu)+p.fwd*(v-cv);float d=n.len();if(d>s.R*.85f)continue;if(d<.02f){n=fabsf(u)/std::max(.1f,p.w)>fabsf(v)/std::max(.1f,p.h)?side*(u<0?-1.f:1.f):p.fwd*(v<0?-1.f:1.f);d=0;}else n=n*(1/d);const float deep=s.R*.85f-d;
   s.at=s.at+n*(deep*std::min(1.f,dt*6));s.v=s.v+n*(deep*7*dt)+p.fwd*(p.speed*.25f*std::min(1.f,dt*2));s.wx+=n.x*deep*26*dt;s.wy+=n.y*deep*26*dt;s.still=false;}
 }
 for(size_t i=0;i<shards.size();i++){Shard& a=shards[i];if(a.drowned)continue;for(size_t j=i+1;j<shards.size();j++){Shard& c=shards[j];if(c.drowned||(a.fixed&&c.fixed)||(a.still&&c.still))continue;const float dx=c.at.x-a.at.x,dy=c.at.y-a.at.y,r=.80f*(a.R+c.R),d2=dx*dx+dy*dy;if(d2>=r*r)continue;
   const float d=sqrtf(d2)+1e-3f,o=r-d,k=.5f*o*std::min(1.f,dt*2.6f)/d;if(!a.fixed){a.at.x-=dx*k;a.at.y-=dy*k;}if(!c.fixed){c.at.x+=dx*k;c.at.y+=dy*k;}
   if(o>.42f*std::min(a.R,c.R)&&!a.ride&&!c.ride){Shard& up1=a.R<c.R?a:c;const float s=&up1==&a?1.f:-1.f;up1.ride=true;up1.wx+=s*dx/d*.5f;up1.wy+=s*dy/d*.5f;}}}
 // They stay in their hole; what is driven against the rim slides up on it or goes under.
 for(auto& s:shards){float best=-9,age=1e9f;const Hole* in=nullptr;for(auto& h:holes){const float g=h.r*1.04f-sqrtf(sq(h.x-s.at.x)+sq(h.y-s.at.y));if(g>-.8f)age=std::min(age,t-h.born);if(t-h.born<OPEN+HEAL&&g>best){best=g;in=&h;}}
  s.fixed=age>OPEN&&!s.drowned;if(s.fixed){s.v={0,0,0};if(age>OPEN+HEAL)s.at.z-=.006f*dt;continue;}
  const float out=s.R*.55f-best;if(in&&out>0&&!missing(*bodies[in->body],s.at.x,s.at.y)){const P n=P{in->x-s.at.x,in->y-s.at.y,0}.unit();s.at=s.at+n*std::min(out,.7f*dt);const float k=s.v.dot(n);if(k<0)s.v=s.v-n*k;}
  s.still=t-s.born>5&&fabsf(s.v.x)+fabsf(s.v.y)+fabsf(s.v.z)<.02f&&fabsf(s.wx)+fabsf(s.wy)<.03f&&pushers.empty();}
 (void)rx;
}
static void sweep(){                                      // nothing of the old fountain stays where the rink is
 if(!(T_rinkdry>.5f?Snow::Land::court:knew))return;int went=0;
 for(size_t i=0;i<tiles.size();)if(barred(*bodies[tiles[i].body])){drop(tiles[i]);tiles[i]=tiles.back();tiles.pop_back();went++;}else i++;
 for(size_t i=0;i<holes.size();)if(barred(*bodies[holes[i].body])){holes.erase(holes.begin()+i);went++;}else i++;
 for(size_t i=0;i<shards.size();)if(shards[i].wz>1&&Snow::Waters::atCourt(shards[i].at.x,shards[i].at.y,shards[i].at.x,shards[i].at.y)){shards.erase(shards.begin()+i);went++;}else i++;
 if(went)Log("frozen water: %d things of the old fountain taken off the rink",went);
}
static std::vector<V> dv;static std::vector<UINT> di;static float ax=0,ay=0;static remixapi_MeshHandle shardMesh=nullptr;static Job* swum=nullptr;
// Where each corner is now. c = the way back to where it lay in the sheet: the pictures on the ice must not slide.
static void gather(float t,bool swell){
 dv.clear();di.clear();ax=floorf(f.cam.x);ay=floorf(f.cam.y);const float A=sea(),px=A*.6f,qx=A*.4f;
 for(auto& s:shards){const P d={s.at.x-f.cam.x,s.at.y-f.cam.y,0};if(d.dot(d)>70*70)continue;if(!rxNow&&(d.dot(f.dir)<-2||fabsf(d.dot(right))>3+1.5f*std::max(0.f,d.dot(f.dir))))continue;
  float h=0,gx=s.tx,gy=s.ty;if(swell&&!s.fixed){const float a=s.at.x*.62f+s.at.y*.31f+t*1.15f,b=-s.at.x*.27f+s.at.y*.55f+t*.83f+1.7f;h=px*sinf(a)+qx*sinf(b)+A*.3f*sinf(t*1.9f+s.own);gx+=px*cosf(a)*.62f-qx*cosf(b)*.27f+A*.8f*sinf(t*1.31f+s.own);gy+=px*cosf(a)*.31f+qx*cosf(b)*.55f+A*.8f*cosf(t*1.07f+s.own*1.7f);}
  const P N=P{-gx,-gy,1}.unit(),K={-N.y,N.x,0};const float C=1/(1+N.z),cs=cosf(s.yaw),sn=sinf(s.yaw);auto turn=[&](P v){v={v.x*cs-v.y*sn,v.x*sn+v.y*cs,v.z};const P k=K.cross(v);return v+k+K.cross(k)*C;};
  const UINT o=UINT(dv.size());for(auto& v:s.v0){V q=v;const P p=turn(v.p);const float X=s.at.x+p.x,Y=s.at.y+p.y;q.p={X-ax,Y-ay,s.wz+s.at.z+h+p.z};q.c[0]=short(std::min(32000.f,std::max(-32000.f,(s.home.x+v.p.x-X)*1000)));q.c[1]=short(std::min(32000.f,std::max(-32000.f,(s.home.y+v.p.y-Y)*1000)));
   const P n=turn({(((v.n>>16)&255)-127.5f)/127.f,(((v.n>>8)&255)-127.5f)/127.f,((v.n&255)-127.5f)/127.f});q.n=Bench::way(n.unit(),(v.n>>24)/255.f);dv.push_back(q);}
  for(UINT i:s.t)di.push_back(o+i);}
}
static void floes(IDirect3DDevice9*,bool rx){
 static float last=-1;const float t=f.time;float dt=last<0?0:t-last;last=t;const double t0=nowMs();if(!breaks())return;
 if(dt<0){for(auto& h:holes)mark(h,7);holes.clear();shards.clear();splashes.clear();dt=0;}dt=std::min(dt,.12f);
 pushers.clear();for(int i=0;i<n;i++)if(f.list[i].k==46)touch(f.list[i],t);
 for(size_t i=0;i<splashes.size();){splashes[i].last+=dt;if(splashes[i].last>=splashes[i].h){splashes[i]=splashes.back();splashes.pop_back();}else i++;}
 if(holes.empty()&&shards.empty()){if(shardMesh){Coat::grave.push_back({Coat::tick,shardMesh});shardMesh=nullptr;}return;}
 for(size_t i=0;i<holes.size();){Hole& h=holes[i];const float a=t-h.born;if(a>OPEN+HEAL){const Hole old=h;holes.erase(holes.begin()+i);mark(old,4);continue;}if(a>OPEN&&t-h.drawn>(rx?20.f:8.f)){h.drawn=t;mark(h,.8f);}i++;}
 for(size_t i=0;i<shards.size();)if(shards[i].at.z<-.36f&&t-shards[i].born>3){shards[i]=std::move(shards.back());shards.pop_back();}else i++;
 if(dt>0){const int steps=int(dt/.034f)+1;for(int k=0;k<steps;k++)swim(dt/steps,t,rx);}
 if(rx){bool now=pushers.size()>0;for(auto& s:shards)now|=!s.still&&!s.fixed;static size_t count=0;static float cx=0,cy=0;if(now||moved||count!=shards.size()||sq(cx-f.cam.x)+sq(cy-f.cam.y)>100){moved=now;count=shards.size();cx=f.cam.x;cy=f.cam.y;
   gather(t,now);static Job j;swum=&j;j.v.swap(dv);j.t.swap(di);j.lv=0;j.shards=true;j.at={ax,ay,0};skins(j);remixapi_MeshHandle h=nullptr;if(g_rx&&!j.t.empty()&&GroundShade::materials()&&materials())make(j,0,{0,1,2,3,4,5},0,h);if(shardMesh)Coat::grave.push_back({Coat::tick,shardMesh});shardMesh=h;at0={ax,ay,0};}}
 const double ms=nowMs()-t0;floeMs+=ms;floeMost=std::max(floeMost,ms);floeFrames++;
}
static void floesDraw(IDirect3DDevice9* d){
 if(shards.empty()||!breaks())return;gather(f.time,true);if(di.empty())return;const float o[4]={ax,ay,0,0},w[4]={f.time,sea(),0,1};d->SetVertexShaderConstantF(7,o,1);d->SetVertexShaderConstantF(8,w,1);
 d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,UINT(dv.size()),UINT(di.size()/3),di.data(),D3DFMT_INDEX32,dv.data(),sizeof(V));
}
static void floesPlace(unsigned kind){if(!shardMesh||shards.empty())return;const Item at{at0,1,0,1,0};g_solidMesh=false;place(shardMesh,7,at,nullptr,kind);placed++;}
static void floesReport(){if(!floeFrames)return;Log("broken ice: %u holes, %u pieces afloat, %d broken off, %.3f ms a frame, %.2f at most",UINT(holes.size()),UINT(shards.size()),broken,floeMs/floeFrames,floeMost);floeMs=floeMost=0;floeFrames=broken=0;}
}
