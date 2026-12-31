// Snow that is thrown, blown off or swept along: tyre spray, crash powder, roof plumes and ground streamers.
// Record 31 = one burst, sent for as long as it lives: a = start, b = start velocity, w = radius, h = life, alpha,
// meta = type + 8 * seed, last = age. Everything about it follows from these, so nothing jitters between frames.
// Record 15 = a spot where wind lifts powder off the ground (the ground loses it there): a streamer starts from it.
namespace Storm {
enum{TYRE=1,NOSE=2,TRAFFIC=3,DUST=4,CLODS=5,KICK=6};      // KICK: a foot goes into loose snow
static float damp=0; // humidity of the snow in the air
static bool tyreSpray(){
 if(Options::configured())return Options::spray&&T_puff>0;
 static const bool on=Snow::Wet::option("TyreSpray");
 return on&&T_puff>0;
}
static float slushAt(P p){
 // The weather describes the city. Only a soaked patch under this tyre makes dark drops.
 return Snow::smooth((Chunks::waterAt(p.x,p.y,p.z)-.08f)*2.3f);
}
static UINT seedOf(const Record& r){return UINT(r.meta)>>3;}
static void grain(P p,P v,float rad,float alpha,UINT s,float px,float wet=0){
 const float e=(p-f.cam).dot(f.dir);if(e<.35f)return;
 const float one=e*px;const float show=sat(rad/one);rad=std::max(rad,one);
 P V=v-camVel;V=V-f.dir*V.dot(f.dir);
 const float vl=V.len(),run=std::min(vl*T_shutter*.42f,.060f-.012f*wet);
 P Y,X;if(run>rad*.7f){Y=V*(1/vl);X=Y.cross(f.dir);}else{
  const float a=hashf(s+5)*6.28f;X=right*cosf(a)+up*sinf(a);Y=up*cosf(a)-right*sinf(a);
 }
 const float len=rad+.5f*run;
 const float k=alpha*(.35f+.65f*show)*sqrtf(rad/len)*Snow::smooth((e-.35f)*2);
 if(k<.006f)return;
 const P lamp=f.night>.02f?lampAt(p-f.cam):P{0,0,0};
 corner(grains,p,X*rad,Y*len,run>rad?14:int(8+hashf(s+6)*5.99f),dress(.99f-.60f*wet,lamp*(1-.7f*wet),k));
}
static void drop(P p,P v,float size,float a,UINT seed){
 const float px=(w.fov>18&&w.fov<100?tanf(w.fov*.008726646f):.5f)/720;
 grain(p,v,size,a,seed,px,1);
}
static void burst(const Record& r,float px){
 const int type=int(UINT(r.meta)&7);const UINT seed=seedOf(r)*97u;const float t=r.last,life=std::max(.05f,r.h),u=t/life;if(t<0||u>=1)return;
 const P d=r.a-f.cam;const float dd=d.dot(d),e=d.dot(f.dir);if(e<-1.5f||dd>75*75||fabsf(d.dot(right))>2.5f+1.5f*std::max(0.f,e))return;
 const bool wheel=type<=TRAFFIC;const float bare=wheel||type==KICK?1-roofs.cover(r.a+P{0,0,.2f}):1;if(bare<.04f)return;      // no snow lies under a roof, none is thrown
 const P air={w.wind.x*.55f,w.wind.y*.55f,0};
 const float floor=wheel?r.a.z-.10f:type==KICK?r.a.z-.05f:-1e6f;
 const float kd=type==DUST?2.6f:3.3f,tau=(1-expf(-kd*t))/kd,open=1-expf(-2.7f*t);
 // soft powder: broad, thin lobes drawn out along the way they were thrown. Dozens of them lie over each other, so what is
 // seen is one sheet: thickest at the wheel, thinner with every metre of height, never a ball of its own.
 const float wet=wheel?slushAt(r.a):0;
 const float breakup=wheel?Snow::smooth((t-.22f)/(.29f+.32f*hashf(seed+67))):0;
 const int lobes=type==CLODS||dd>900?1:type==TRAFFIC||type==KICK?2:3;
 // The two innermost lobes start together and separate in the wake. A pressed
 // road still sends weak launch records, so preserve their lower density.
 const float core=wheel?sat((r.alpha-.12f)*3.7f)*(1-Snow::smooth((t-.055f)*6.5f)):0;
 const float ray=bare*(wheel?(1-wet)*T_puff:1);
 const float bx=r.b.dot(right),by=r.b.dot(up),lean=wheel&&bx*bx+by*by>.3f?atan2f(by*.5f,bx):0;const float leans=lean>1.5708f?lean-3.1416f:lean<-1.5708f?lean+3.1416f:lean,tilt1=std::max(-.60f,std::min(.60f,leans));      // broad, never on end: upright it looked like a flame
 for(int i=0;i<lobes&&ray>.004f&&breakup<1;i++){
  const UINT s=seed+i*11;const float close=i<2?core:0;
  const float pace=.95f+(.95f*hashf(s)-.45f)*(1-.90f*close);
  P p=r.a+r.b*(tau*pace)+air*(t-tau);p=p+P{hashf(s+1)-.5f,hashf(s+2)-.5f,.7f*(hashf(s+3)-.4f)}*(r.w*(.5f+1.5f*open)*(1-.94f*close));
  p.z-=(type==DUST?.16f:.42f+(wheel?1.9f*damp:0))*t*t;
  const float rad=r.w*(.85f+.65f*hashf(s+4))*(1+(wheel?3.1f:2.9f)*open),high=rad*(wheel?.40f:.70f)*(1+.3f*hashf(s+5));
  if(p.z<floor+.45f*high+.07f*close)p.z=floor+.45f*high+.07f*close;
  const float tall=wheel?expf(-std::max(0.f,p.z-floor-.15f)*2.1f):1,rise=std::min(1.f,.45f+t*24.f);
  const float thin=std::min(.54f,r.alpha*(wheel?.38f*(1+1.4f*expf(-9*t)):.62f)*(i?1.f:1.3f)*tall*rise*powf(1-u,1.3f)/(1+.9f*open)*(wheel?1-.35f*damp:1));
  const float a=sat((thin+(.96f-thin)*close)*ray*(1-breakup));if(a<.006f)continue;
  const float turn=tilt1+(hashf(s+6)-.5f)*(.7f+.9f*t);P X=(right*cosf(turn)+up*sinf(turn))*(rad*(wheel?1.5f:1.f)),Y=(up*cosf(turn)-right*sinf(turn))*high;
  veil(p,X,Y,wheel&&i<2?UINT(i):wheel&&lean!=0?UINT(hashf(s+7)*3.99f):UINT(hashf(s+7)*1.99f),a);
 }
 if(dd>38*38)return;
 // separate grains on their own arcs; they fall out of the cloud and land
 int count=type==CLODS?11:type==KICK?16:type==DUST?5:type==TRAFFIC?4:21;if(dd>196)count=count/2;count=int(count*bare+.5f);
 const float kg=1.05f-.64f*wet,drag=expf(-kg*t),tg=(1-drag)/kg;const P vt={w.wind.x*.30f,w.wind.y*.30f,-9.81f/kg};const float v0=r.b.len();
 for(int i=0;i<count;i++){
  const UINT s=seed+4000+i*13;const P j={hashf(s)-.5f,hashf(s+1)-.5f,hashf(s+2)-.35f};
  P v=r.b*(.55f+1.15f*hashf(s+3))+j*(.8f+(wheel?.75f:.45f)*v0);
  if(wheel)v.z=v.z*(1-.50f*wet)+(.35f+.95f*hashf(s+9))*(1-.72f*wet);
  const P p=r.a+j*(.55f*r.w)+vt*t+(v-vt)*tg;if(p.z<floor+.01f)continue;
  const float big=hashf(s+4),rad=big>.93f-.10f*damp*wheel&&type!=DUST?.007f+.011f*hashf(s+8):.0016f+(.0042f+.0022f*damp*wheel)*big*big;
  if(type==KICK&&i<11){const float lump=hashf(s+8);grain(p,vt+(v-vt)*drag,.0045f+.0125f*lump*lump,sat(.75f+.25f*lump)*(1-u*u*u),s,px);continue;}      // lumps of 1 to 3 cm that fall back into the snow
  grain(p,vt+(v-vt)*drag,rad+wet*(.0035f+.004f*big),sat(r.alpha*1.6f+.25f)*(1-u*u),s,px,wet);
 }
}
static float breeze(float t,UINT s){                          // 0..1, a gust every second or so
 const float i=floorf(t),x=t-i,k=x*x*(3-2*x);return hashf(UINT(int(i))*7+s)*(1-k)+hashf(UINT(int(i)+1)*7+s)*k;
}
// ---- streamers: loose powder sliding along the street with the wind, around cars and corners ----
struct Stream{P p,v;float born,life,seed,gust;};
static std::vector<Stream> streams;
static P flow(P p,float seed){                                // wind close to the ground at p
 const float bend=.17f*sinf(p.x*.21f+clock*.7f+seed*.2f)+.13f*sinf(p.y*.27f-clock*.53f)+.06f*sinf(p.x*.9f+p.y*.8f+clock*2.1f),c=cosf(bend),s=sinf(bend);
 P v={(w.wind.x*c-w.wind.y*s)*.68f,(w.wind.x*s+w.wind.y*c)*.68f,0};const float force=v.len();if(force<.1f)return v;
 for(int i=0;i<n;i++){
  auto& r=f.list[i];if(r.k!=8)continue;P d=p-r.a;if(fabsf(d.x)+fabsf(d.y)>7||fabsf(d.z)>2)continue;
  const P y={r.alpha,r.meta,r.last};const float a=d.dot(r.b)/1.05f,b=d.dot(y)/2.45f,q=sqrtf(a*a+b*b);if(q>2.4f)continue;
  P out=(r.b*(a/1.05f)+y*(b/2.45f));out.z=0;out=out.unit();const float in=v.dot(out),near1=sat((2.4f-q)/1.4f);
  if(in<0)v=v-out*(in*near1);                                // split around the car
  else{const float hand=out.x*w.wind.y-out.y*w.wind.x>0?1.f:-1.f;v=v*(1-.62f*near1)+P{-out.y,out.x,0}*(hand*force*.75f*near1);}      // and curl in behind it
  if(q<1)v=v+out*(force*(1-q)*2);
 }
 return v;
}
static void sweep(float px){
 static float seen=-1;
 if(seen!=f.time)for(int i=0;i<n&&streams.size()<320;i++)if(f.list[i].k==15){auto& r=f.list[i];const UINT s=UINT(r.a.x*977)^UINT(r.a.y*3571);streams.push_back({r.a,{},f.time,.9f+1.6f*hashf(s),hashf(s+1)*6.28f,sat(r.alpha)});}
 seen=f.time;
 for(size_t i=0;i<streams.size();){
  Stream& s=streams[i];const float u=(f.time-s.born)/s.life;if(u<0||u>=1){s=streams.back();streams.pop_back();continue;}
  if(dt>0){
   P v=flow(s.p,s.seed);s.v=s.v+(v-s.v)*std::min(1.f,dt*7);float z,h;P to=s.p+s.v*dt;bool ok=false;
   for(float turn:{0.f,.8f,-.8f,1.5f,-1.5f}){                 // a wall: slide along it
    const float c=cosf(turn),q=sinf(turn);P ahead={(s.v.x*c-s.v.y*q),(s.v.x*q+s.v.y*c),0};P look=s.p+ahead.unit()*.45f;
    if(Snow::Land::peek(look.x,look.y,z,h)&&fabsf(z-s.p.z)<.45f){if(turn!=0){s.v=ahead*.8f;to=s.p+s.v*dt;}ok=true;break;}
   }
   if(ok&&Snow::Land::peek(to.x,to.y,z,h)){to.z=s.p.z+(z-s.p.z)*std::min(1.f,dt*12);s.p=to;}else s.life=std::min(s.life,f.time-s.born+.12f);
  }
  const P d=s.p-f.cam;const float e=d.dot(f.dir),dist=d.len();
  if(e>.4f&&fabsf(d.dot(right))<3+1.4f*e){
   const float body=sinf(3.14159f*u);P X=s.v.len()>.2f?s.v.unit():right;const P view=d*(1/std::max(.1f,dist));
   const float wide=(.16f+.16f*hashf(UINT(s.seed*999)))*(1+.8f*u),len=.9f+.13f*s.v.len()+.5f*u,lift=.8f*wide+Snow::amount*.6f+.03f*sinf(clock*5+s.seed);
   P Y=X.cross(view);const float broad=Y.len();Y=Y.unit();if(Y.z<0)Y=Y*-1.f;P p=s.p+P{0,0,lift};
   const float a=body*s.gust*(.13f+.17f*w.gust)*T_blow*sat((46-dist)*.1f)*sat((dist-1.6f)*.35f)*sat(broad*2.2f-.2f)*(1-roofs.cover(s.p+P{0,0,.3f}));
   if(a>.01f)for(int k=0;k<2;k++)soft(powder,p-X*(k*len*.8f)+Y*(k*.12f*sinf(clock*3+s.seed)),X*len,Y*(wide*(1+.5f*k)),2|((UINT(s.seed*7)+k)&1),dusty(a*(k?.7f:1.f)));
   if(dist<14)for(UINT k=0;k<5;k++){const UINT q=UINT(s.seed*50000)+k*17;const float go=hashf(q)*2-1;
     grain(p+X*(go*len)+Y*((hashf(q+1)-.5f)*wide*2.5f)+P{0,0,.16f*hashf(q+2)*fabsf(sinf(clock*6+k*2.f+s.seed))},s.v*1.3f,.0014f+.0026f*hashf(q+3),body*.85f,q,px);}
  }
  ++i;
 }
}
// ---- roofs: gusts tear plumes off the snow that lies up there ----
struct Plume{P p,v;float born,life,size;UINT seed;};
static std::vector<Plume> plumes;
static void peel(float px){
 static float due=0;const float gust=sat((w.wind.len()-6.f)*.12f);
 if(gust>0&&dt>0){due+=dt*gust*(9+16*w.bliz)*T_blow;
  for(;due>=1;due-=1){
   if(plumes.size()>90)continue;static UINT turn=0;turn+=7;const auto& r=Exterior::pool[UINT(hashf(turn)*191.99f)];if(r.id<0||r.mesh.empty())continue;
   const P o=Exterior::chunks[r.id].o,d=o-f.cam;if(d.dot(d)>60*60||d.dot(f.dir)<-6)continue;
   const size_t q=size_t(hashf(turn+1)*(r.mesh.size()/3-1))*3;P a=o+r.mesh[q].p;if(r.mesh[q+1].p.z>r.mesh[q].p.z)a.z=o.z+r.mesh[q+1].p.z;
   if(a.z<f.cam.z+1.2f&&a.z<17)continue;
   plumes.push_back({a+P{0,0,.05f},{w.wind.x*.35f,w.wind.y*.35f,.5f+.9f*hashf(turn+2)},f.time,1.5f+1.3f*hashf(turn+3),.22f+.38f*hashf(turn+4),turn*31u});
  }}
 for(size_t i=0;i<plumes.size();){
  auto& q=plumes[i];const float t=f.time-q.born;if(t<0||t>=q.life){q=plumes.back();plumes.pop_back();continue;}
  Record r={31,q.p,q.v,q.size,q.life,.40f*T_blow,float(DUST+8*(q.seed&0xffff)),t};
  burst(r,px);++i;
 }
}
// ---- curtains: in a strong wind the snow of a roof runs over the edge on the far side and hangs down the wall, thin and torn, until the street's
// own wind takes it. Each one empties from the top. Drawn with the powder and the grains, so it costs no object of its own. ----
struct Veil{P a,along,out;float half,born,life;UINT seed;};
static std::vector<Veil> veils;
static void curtains(float px){
 static int on=-1;if(on<0)on=GetPrivateProfileIntA("Winter","RoofCurtains",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;
 static constexpr float falls=5.5f;static float due=0;const float speed=w.wind.len(),gust=(Options::configured()?Options::curtains>.5f:on!=0)?sat((speed-6)*.14f)*(.45f+.55f*w.gust)*T_blow:0;if(roofs.sky>30){veils.clear();return;}
 if(gust>0&&dt>0&&f.fall>0){due=std::min(3.f,due+dt*gust*(2.2f+3.4f*w.bliz));const P to=w.wind*(1/speed);
  for(;due>=1;due-=1)for(int go=0;go<14&&veils.size()<16;go++){
   static UINT turn=0;turn+=5;const auto& r=Exterior::pool[UINT(hashf(turn+40000)*191.99f)];if(r.id<0||r.brinks.empty())continue;
   const auto& e=r.brinks[size_t(hashf(turn+40001)*(r.brinks.size()-.01f))];const P out{e.along.y,-e.along.x,0};if(out.dot(to)<-.1f)continue;        // sheltered walls and those along the wind
   const float half=std::min(4.5f,e.len*.5f);const P a=Exterior::chunks[r.id].o+e.a+e.along*(half+hashf(turn+40002)*(e.len-2*half)),d=a-f.cam;if(out.dot(d)>-.8f)continue;                     // its wall must face the camera
   if(d.z<2.5f||d.len()>18+70*hashf(turn+40004)||d.x*f.dir.x+d.y*f.dir.y<-4)continue;
   bool twin=false;for(auto& v:veils)twin|=(v.a-a).len()<half+v.half;if(twin)continue;
   veils.push_back({a+P{0,0,.06f},e.along,out,half,f.time,falls+2.5f+4*hashf(turn+40003),turn*13u});break;
  }}
 for(size_t i=0;i<veils.size();){
  const Veil q=veils[i];const float t=f.time-q.born;if(t<0||t>=q.life){veils[i]=veils.back();veils.pop_back();continue;}++i;
  const P d=q.a-f.cam;const float dist=d.len();if(d.dot(f.dir)<-6)continue;
  const int m=int(std::min(56.f,24+9*q.half)*sat(1.25f-dist*.008f));const float body=.95f*T_blow*(1-.45f*f.night)*sat((95-dist)*.05f);
  for(int j=0;j<m;j++){
   const float turn=(j+hashf(q.seed+j)*.8f)/m+t/falls,lap=floorf(turn),a=(turn-lap)*falls,left=t-a;if(left<0||left>q.life-falls)continue;       // when it went over the edge
   const UINT s=q.seed+j*17u+UINT(lap)*131u;const float along=(hashf(s+1)*2-1)*q.half,tear=.25f+1.1f*sat(1.7f*Snow::noise((along+q.seed%97)*1.6f,left*.9f+q.seed%31)-.35f),drop=.85f+.35f*hashf(s+2),slip=1-expf(-a*.9f);
   const P run=w.wind*(.05f+.026f*a),v{run.x+w.wind.x*.026f*a,run.y+w.wind.y*.026f*a,-3.6f*slip*drop};       // the wall keeps the wind off at first; it falls faster and faster up to 3.6 m/s
   P p=q.a+q.along*(along+.25f*a*wave(clock*1.7f+s))+q.out*(.12f+.2f*a)+run*a;p.z-=3.6f*drop*(a-slip*1.111f);
   const float size=(.26f+.36f*a)*(.8f+.5f*hashf(s+3)),k=body*tear*sat(a*5)*sat((falls-a)*.45f)/(1+.16f*a)*(1-roofs.cover(p));if(k<.012f||p.z<f.cam.z-6)continue;
   const P view=(p-f.cam)*(1/std::max(.5f,(p-f.cam).len()));P Y=v-view*v.dot(view)*.8f;Y=Y*(1/std::max(.01f,Y.len()));const P X=Y.cross(view).unit();
   soft(powder,p,X*(size*(.55f+.09f*a)),Y*(size*std::max(1.3f,3.4f-.42f*a)),s,dusty(k));       // threads at the edge, veils lower down
   if(dist<38)for(UINT g=0;g<3;g++){const UINT h=s+g*7+50;grain(p+X*((hashf(h)*2-1)*size)+Y*((hashf(h+1)*2-1)*1.6f*size),v,.0022f+.0035f*hashf(h+2),std::min(1.f,2.2f*k),h,px);}
  }
 }
}
// ---- calm air: big flakes, several crystals hooked together, sink slowly through the light of the street lamps ----
static void lampFlakes(float px){
 glints.clear();const size_t own=grains.size();
 const float calm=sat((5-w.wind.len())*.5f)*(1-sat(w.bliz*4))*sat(f.fall*w.rate*1.4f)*sat(f.night*2)*std::min(1.5f,T_flake);if(calm<=.02f||!part(1)||roofs.sky>12)return;
 for(int i=0;i<nl;i++){
  const P top=lamps[i].p;const float dist=top.len();if(dist>48||top.dot(f.dir)<-5)continue;
  const P at=f.cam+top;const UINT s0=UINT(int(floorf(at.x*.5f+.25f))*73856093)^UINT(int(floorf(at.y*.5f+.25f))*19349663);
  const int m=int((dist<16?340:200)*calm*sat((48-dist)*.1f));const float high=std::min(8.5f,std::max(4.f,top.z+2.2f));
  for(int k=0;k<m;k++){
   const UINT s=s0+k*11u;const float u=hashf(s),turn=6.2831f*hashf(s+1),r=3.2f*sqrtf(hashf(s+2)),slow=.50f+.38f*u,z=high*(hashf(s+3)+clock*slow/high-floorf(hashf(s+3)+clock*slow/high));
   const float ph=clock*(.55f+.5f*hashf(s+4))+6.28f*hashf(s+5),drift=z/slow;
   P p=at+P{cosine(turn)*r+.26f*wave(ph)+.09f*wave(2.7f*ph+u*5)+w.wind.x*.22f*(drift-4),wave(turn)*r+.26f*cosine(ph*.87f+u*4)+w.wind.y*.22f*(drift-4),.35f-z};
   const float a=sat(z*3)*sat((high-z)*2)*sat(lit(p-f.cam)*2.6f);if(a<.04f||dry(p,hashf(s+6)))continue;
   const P v{.26f*(.55f+.5f*hashf(s+4))*cosine(ph)+w.wind.x*.22f,-.2f*wave(ph)+w.wind.y*.22f,-slow};
   grain(p,v,.0070f+.0075f*u*u,.95f*a,s,px);
  }
 }
 if(!g_rx){glints.assign(grains.begin()+own,grains.end());grains.resize(own);for(auto& q:glints)q.c=(q.c&0xff000000)|0xffe0ae;}      // the ray tracer lights them itself
}
// ---- crystals that flash (ray tracing; FusionFix does it in the snow's shader): points a pixel wide on the snow round a lamp. By day the facets in the ground pieces do it (Chunks.h) ----
static void crystals(float px){
 if(!g_rx)return;glints.clear();if(!Snow::Wet::glitter()||Snow::amount<.02f||f.night<.1f||(!nl&&!nb))return;
 constexpr float cell=.20f,FAR1=9.f;P h=f.dir;h.z=0;h=h.unit();const P mid=f.cam+h*4.4f;const int x0=int(floorf((mid.x-4.6f)/cell)),y0=int(floorf((mid.y-4.6f)/cell));
 for(int j=0;j<46;j++)for(int i=0;i<46;i++){
  const UINT s=UINT(x0+i)*73856093u^UINT(y0+j)*19349663u;for(UINT k=0;k<3;k++){                         // three to a cell, one in seven of them awake at any moment
   const UINT q=s+k*7717u;const float x=(x0+i+hashf(q))*cell,y=(y0+j+hashf(q+1))*cell,dx=x-f.cam.x,dy=y-f.cam.y;if(dx*dx+dy*dy>FAR1*FAR1)continue;
   const P v=P{dx,dy,-1.6f}.unit();float t=hashf(q+2)*57.3f+(v.x*3.1f+v.y*4.7f+v.z*2.3f)*.75f;t=fabsf((t-floorf(t))*2-1);if(t<.86f)continue;
   float z;if(!Chunks::surface(x,y,f.cam.z-1.6f,z))continue;const P p{x,y,z+.005f};const P r=p-f.cam;const float d=r.len(),e=r.dot(f.dir);if(e<.5f)continue;
   const float light=sat(lit(r)*1.4f),a=Snow::smooth((t-.86f)/.12f)*light*sat(1.5f-d*.16f);if(a<.06f)continue;
   const float rad=std::max(.0009f,1.35f*e*px),w1=hashf(q+3);corner(glints,p,right*rad,up*rad,8+int(w1*5.99f),col(1,.95f+.04f*w1,.86f+.14f*w1,a));}}
}
// ---- breath and steam (record 6): two thin lobes that turn slowly and drift apart ----
static void breath(const Record& r){
 const P d=r.a-f.cam;const float e=d.dot(f.dir);if(e<.25f||d.dot(d)>45*45||fabsf(d.dot(right))>1+1.4f*e)return;
 const UINT s=UINT(std::max(0.f,r.meta)/11)*53u+7;const float t=r.meta-11*floorf(r.meta/11);
 for(UINT i=0;i<2;i++){
  const float turn=hashf(s+i)*6.28f+(hashf(s+i+2)-.5f)*.9f*t,c=cosf(turn),q=sinf(turn),big=r.w*(i?.72f:1.f);
  const P p=r.a+(right*(hashf(s+i+4)-.5f)+up*(hashf(s+i+6)-.4f))*(r.w*.7f);
  soft(powder,p,(right*c+up*q)*big,(up*c-right*q)*(r.h*(i?.72f:1.f)),UINT(hashf(s+i+8)*3.99f),dusty(r.alpha*(i?.5f:.7f)*(g_rx?.55f*sat((e-.9f)*1.4f):sat((e-.25f)*2))));
 }
}
}
#include "Throw.h"
namespace Storm {
static void spray(){
 Lap lap1(SPRAYS); powder.clear();grains.clear();if(!part(32)){glints.clear();Throw::clear();return;}damp=Snow::wetness();damp=damp*damp;
 const float ty=w.fov>18&&w.fov<100?tanf(w.fov*.008726646f):.5f,px=ty/540.f*.75f;
 const bool wheels=tyreSpray();
 for(int i=0;i<n;i++)if(f.list[i].k==31&&grains.size()<48000&&(UINT(f.list[i].meta)&7)>TRAFFIC)burst(f.list[i],px);
 for(auto& r:Frozen::splashes)burst(r,px);                                                    // water and chips where ice breaks
 for(int i=0;i<n;i++)if(f.list[i].k==6)breath(f.list[i]);
 if(wheels)Throw::step(g_rx!=nullptr,px);else Throw::clear();
 sweep(px);peel(px);curtains(px);lampFlakes(px);crystals(px);
}
}
