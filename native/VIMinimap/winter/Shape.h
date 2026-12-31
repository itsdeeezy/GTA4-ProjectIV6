// How the snow on one car came to lie. Included by Coat.h, inside its namespace, after Source.
// A car has a past (scripts/VIWinter/Past.cs: how long it has stood, which wind, what its owner did). From it a height field is grown in
// the car's own space: large forms first, then wind and settling, then what was taken away, torn edges last. Nothing here comes from a
// tile or from the bake, so two equal cars share nothing but their paint.
static float grit(float x,float y);
static void survey(Source& s,int lod){
 Plan& g=s.plan;float x0=9,x1=-9,y0=9,y1=-9;for(auto& q:s.v){const float x=q.x*.00025f,y=q.y*.00025f;x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
 g.cell=lod?.08f:.04f;while((x1-x0)*(y1-y0)/(g.cell*g.cell)>7800)g.cell*=1.15f;
 g.x0=x0-g.cell;g.y0=y0-g.cell;g.nx=int((x1-x0)/g.cell)+4;g.ny=int((y1-y0)/g.cell)+4;const int nx=g.nx,N=nx*g.ny;
 g.at.assign(N,Plan::Spot{});static std::vector<int> n;n.assign(N,0);
 for(auto& q:s.v){const int i=int((q.x*.00025f-g.x0)/g.cell+.5f)+nx*int((q.y*.00025f-g.y0)/g.cell+.5f);auto& c=g.at[i];c.h+=q.h*.00025f;c.e+=q.e*.00125f-.05f;float sum=0;for(int k=0;k<4;k++)sum+=q.w[k];for(int k=0;k<4;k++)c.w[k]+=q.w[k]/std::max(1.f,sum);n[i]++;}
 for(int i=0;i<N;i++)if(n[i]){auto& c=g.at[i];const float k=1.f/n[i];c.h*=k;c.e*=k;for(float& w:c.w)w*=k;}else g.at[i].e=-1;
 for(int pass=0;pass<4;pass++){static std::vector<int> had;had=n;for(int j=1;j+1<g.ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(had[o])continue;Plan::Spot c={};int m=0;
   for(int q:{o-1,o+1,o-nx,o+nx})if(had[q]){const auto& p=g.at[q];c.h+=p.h;c.e+=p.e-g.cell*.7f;for(int k=0;k<4;k++)c.w[k]+=p.w[k];m++;}
   if(m){const float k=1.f/m;c.h*=k;c.e*=k;for(float& w:c.w)w*=k;g.at[o]=c;n[o]=1;}}}
 for(int j=1;j+1<g.ny;j++)for(int i=1;i+1<nx;i++){auto& c=g.at[j*nx+i];c.on=n[j*nx+i]&&c.e>-.09f;}
 // The shape under it: steepness, and how deep a place lies below its surroundings.
 for(int j=1;j+1<g.ny;j++)for(int i=1;i+1<nx;i++){auto& c=g.at[j*nx+i];if(!c.on)continue;
  auto d=[&](int a){const auto &p=g.at[j*nx+i+a],&q=g.at[j*nx+i-a];const float v=(p.on?p.h:c.h)-(q.on?q.h:c.h);return fabsf(v)<.35f?v/(((p.on?1:0)+(q.on?1:0))*g.cell+1e-6f):0.f;};c.gx=d(1);c.gy=d(nx);
  float sum=0;int m=0;const int R=std::max(1,int(.12f/g.cell));for(int b=-R;b<=R;b+=R)for(int a=-R;a<=R;a+=R){const int x=i+a,y=j+b;if(x<0||y<0||x>=nx||y>=g.ny)continue;const auto& p=g.at[y*nx+x];if(p.on&&fabsf(p.h-c.h)<.3f){sum+=p.h;m++;}}c.low=m?sum/m-c.h:0;}
}
struct Cell {float T=0,top=0,f=-1,dust=0,ao=0;};
static std::vector<Cell> field;
// Metres to the zero line of c, from any smooth function: sub-cell beside the line, two sweeps for the rest.
static void metric(const Plan& g,std::vector<float>& c){
 const int nx=g.nx,ny=g.ny;static std::vector<float> d;d.assign(c.size(),3.f);
 for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(!g.at[o].on)continue;const bool in=c[o]>0;bool line=false;for(int q:{o-1,o+1,o-nx,o+nx})if(g.at[q].on&&(c[q]>0)!=in)line=true;if(!line)continue;
  float best=9;for(int q:{o-1,o+1,o-nx,o+nx})if(g.at[q].on&&(c[q]>0)!=in)best=std::min(best,fabsf(c[o])/std::max(1e-6f,fabsf(c[o]-c[q])));d[o]=std::max(.02f,best)*g.cell*.92f;}
 const float a=g.cell,b=a*1.4142f;
 for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;d[o]=std::min(d[o],std::min(std::min(d[o-1],d[o-nx])+a,std::min(d[o-nx-1],d[o-nx+1])+b));}
 for(int j=ny-2;j>0;j--)for(int i=nx-2;i>0;i--){const int o=j*nx+i;d[o]=std::min(d[o],std::min(std::min(d[o+1],d[o+nx])+a,std::min(d[o+nx+1],d[o+nx-1])+b));}
 for(size_t o=0;o<c.size();o++)c[o]=c[o]>0?d[o]:-d[o];
}
static std::vector<P> stands;      // where the man with the broom stood; his smears run round these
static float around(float x,float y){float d=9;for(auto& q:stands)d=std::min(d,sqrtf((x-q.x)*(x-q.x)+(y-q.y)*(y-q.y)));return d;}
struct Print {float x,y,at;int cat;};static std::vector<Print> prints;      // a bird or a cat walked over it (drawn by Coat.h)
// What a drive takes from a coat never comes back by itself. The wind on it, its depth and its plates all have a say in the order in which it goes,
// and each new build used to deal that order anew: bare places closed again and others opened, two or three times a second. Now a build that only
// takes away starts from the one before.
struct Kept {int nx=0,ny=0,kind=0;UINT seed=0;float loss[7]={},base=0;std::vector<float> raw,C,T;};
static const Dents::Table* dented=nullptr;      // the dents of the car this coat is for (Coat.h): snow does not stay on metal that was struck
static void grow(const Source& s,const float* share,float depth,P bias,const Past& p,const void* blades,const Kept* was=nullptr,Kept* now=nullptr){
 float loss[7];for(int k=0;k<7;k++)loss[k]=std::max(0.f,share[k]);const bool off=share[1]<0||share[2]<0||share[3]<0||share[4]<0;      // below nothing: that panel stands open
 const Plan& g=s.plan;const int nx=g.nx,ny=g.ny,N=nx*ny;static std::vector<float> T,C,K,Z,U,F,D,M,rank,E;for(auto* v:{&T,&C,&K,&Z,&U,&F,&D,&rank})v->assign(N,0);E.assign(N,9);M.assign(N,1);field.assign(N,Cell{});
 auto r=[&](int k){return Frost::hash(p.seed*0x9e3779b1u^UINT(k)*0x85ebca6bu);};
 // Two layers: what lay there when things happened to it, and what has fallen since. A first thin fall is all new.
 const bool first=.13f*depth<.006f;const float base=first?0.f:.13f*depth,news=p.since+(first?.13f*depth*std::max(loss[0],std::max(loss[1],loss[2])):0.f),turn=r(1)*6.2832f,ca=cosf(turn),sa=sinf(turn),kx=.7f+.7f*r(2),ky=.7f+.7f*r(3),ox=20+r(4)*90,oy=20+r(5)*90;
 const float wx=cosf(p.wind),wy=sinf(p.wind),hw=std::max(.35f,s.hw),half=std::max(.6f,.5f*(g.ny*g.cell));
 const float blow=std::min(1.f,1.3f*sqrtf(bias.x*bias.x+bias.y*bias.y)),bx=blow>.02f?bias.x/std::max(.05f,sqrtf(bias.x*bias.x+bias.y*bias.y)):0,by=blow>.02f?bias.y/std::max(.05f,sqrtf(bias.x*bias.x+bias.y*bias.y)):0;
 const float fresh=1-p.age,cool=p.heat<.2f?1.f:0.f,hotX=(r(6)-.5f)*(.34f+1.3f*cool*hw),hotY=(r(7)-.5f)*(.34f+.9f*cool),hotA=.34f+.26f*r(8),hotB=.26f+.22f*r(9);
 const Panel &roof=s.panel[0],&lid=s.panel[1];const float cy=.5f*(lid.y0+lid.y1),ly=std::max(.3f,lid.y1-lid.y0);
 stands.clear();prints.clear();
 // Where a panel began to lose its snow, when no engine warmed it: at a corner, along a side, from the end, in a hole anywhere, in a slanting strip. Each panel of each car its own way.
 struct Loss {int how;float cx,cy,hx,hy,sx,sy,A,B,ca,sa,tilt;};Loss go[3];for(int k=0;k<3;k++){const Panel& q=s.panel[k];auto h=[&](int z){return r(700+k*16+z);};const float turn2=h(6)*6.2832f;
  go[k]={int(h(0)*5.99f),.5f*(q.x0+q.x1),.5f*(q.y0+q.y1),std::max(.2f,.5f*(q.x1-q.x0)),std::max(.2f,.5f*(q.y1-q.y0)),h(1)<.5f?-1.f:1.f,h(2)<.5f?-1.f:1.f,.14f+.42f*h(3),.12f+.30f*h(4),cosf(turn2),sinf(turn2),(h(5)-.5f)*1.1f};if(go[k].how==3||go[k].how==5){go[k].cx+=go[k].hx*1.7f*(h(7)-.5f);go[k].cy+=go[k].hy*1.7f*(h(8)-.5f);}}
 auto stays=[&](int k,float x,float y,float edge)->float{const Loss& l=go[k];const float X=x-l.cx,Y=y-l.cy;switch(l.how){
  case 0:{const float a=X-l.sx*l.hx,b=(Y-l.sy*l.hy)*(.6f+l.A);return .04f+.90f*std::min(1.f,sqrtf(a*a+b*b)/(.60f*(l.hx+l.hy)));}
  case 1:return .04f+.90f*sat(.5f-.5f*l.sx*X/l.hx+.45f*l.tilt*Y/l.hy);
  case 2:return .04f+.90f*sat(.5f-.5f*l.sy*Y/l.hy+.60f*l.tilt*X/l.hx);
  case 3:{const float a=(X*l.ca+Y*l.sa)/l.A,b=(Y*l.ca-X*l.sa)/l.B;return 1-.96f*expf(-a*a-b*b);}
  case 5:return .06f+.88f*std::min(1.f,fabsf(X*l.ca+Y*l.sa)/.52f);}
  return .40f+.30f*edge;};
 const int kind=p.kind;const float leeTo=wx<0?-1.f:1.f;
 // On the glass it lets go to one side, or first in the middle, or keeps the middle longest.
 const float slip[2][2]={{(r(72)-.5f)*1.1f,(r(73)-.45f)*1.0f},{(r(74)-.5f)*1.1f,(r(75)-.45f)*1.0f}},heavyX=(r(76)-.5f)*.56f*std::max(.35f,cool),heavyY=(r(77)-.5f)*.44f*std::max(.35f,cool),leeA=(r(78)-.5f)*1.7f,leeC=cosf(leeA),leeS=sinf(leeA)*.55f,leeN=.24f+.32f*r(79);
  // The wind has laid a drift or two across it: a long slope, a crest, a short drop with a hollow behind.
 const int dunes=cool>0&&kind!=SCOUR&&kind!=THAW?int(2.99f*r(97)*(.45f+.9f*p.drift+(kind==DEEP||kind==LAYER?.4f:0.f))):0;float dune[4][7]={};
 for(int k=0;k<std::min(4,dunes);k++){const float w=p.wind+(r(601+k*8)-.5f)*1.5f;const float v[7]={(r(602+k*8)-.5f)*1.5f*hw,(r(603+k*8)-.5f)*1.5f*half,cosf(w),sinf(w),.30f+.55f*r(604+k*8),(r(605+k*8)-.5f)*1.1f,.35f+.65f*r(606+k*8)};memcpy(dune[k],v,sizeof v);}
 // 1. Large forms: swells as long as an arm, thinner on slopes, thick in the lee of what stands up, scoured where the wind strikes.
 for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;
  float u=(ca*x-sa*y)*kx+ox,v=(sa*x+ca*y)*ky+oy;const float qx=grit(u*1.15f+9,v*1.15f),qy=grit(u*1.15f,v*1.15f+31);u+=.38f*qx;v+=.38f*qy;
  const float big=.62f*grit(u*1.0f,v*1.0f)+.38f*grit(u*2.3f+3,v*2.3f),mid=grit(u*4.9f,v*4.9f+7),other=.6f*grit(u*1.5f+50,v*1.5f)+.4f*grit(u*3.6f,v*3.6f+50);
  float lee=0,hit=0;for(float t:{.16f,.36f,.70f}){const int a=int(lroundf(wx*t/g.cell)),b=int(lroundf(wy*t/g.cell));if(i-a<0||j-b<0||i-a>=nx||j-b>=ny)continue;const auto& q=g.at[(j-b)*nx+i-a];if(!q.on)continue;const float up=q.h-c.h;lee=std::max(lee,sat((up-.10f*t)*5));hit=std::max(hit,sat((-up-.12f*t)*4));}
  const float slope=sqrtf(c.gx*c.gx+c.gy*c.gy),along=(wx*x/hw+wy*y/half)*.75f,m[4]={1.f,.96f,.97f,.74f};float panel=0;for(int k=0;k<4;k++)panel+=c.w[k]*m[k];
  const float ripple=p.drift>.25f?grit((wx*x+wy*y)*2.1f+ox,(wx*y-wy*x)*8.5f+oy)*(p.drift-.25f)*.30f:0;
  const float wind=std::max(.06f,1+p.drift*(.92f*along+1.05f*lee-.85f*hit)+ripple);
  F[o]=panel*(1-.50f*sat((slope-.22f)*1.1f))*std::max(.35f,1+(.30f+.16f*p.age)*big+.07f*mid)*wind;F[o]*=std::max(.4f,1+heavyX*x/hw+heavyY*y/half);
  for(int k=0;k<dunes;k++){const float a=(x-dune[k][0])*dune[k][2]+(y-dune[k][1])*dune[k][3],b=(y-dune[k][1])*dune[k][2]-(x-dune[k][0])*dune[k][3],d=a+dune[k][5]*b*b+.07f*grit(b*2.6f+ox,oy+k*9);F[o]*=1+dune[k][4]*expf(-b*b/(dune[k][6]*dune[k][6]))*(d<0?expf(-d*d/.075f):expf(-d*d/.012f)-.45f*expf(-(d-.24f)*(d-.24f)/.02f));}T[o]=base*F[o]+std::min(.05f,std::max(0.f,c.low))*sat(base*14)*.8f;
  // The order in which it goes. A warm engine opens the bonnet, wind takes it from the windward edge in tongues, glass lets go from the top.
  const float along2=.5f+.62f*(bx*x/hw+by*(y-.5f*(c.w[1]>.5f?lid.y0+lid.y1:c.w[2]>.5f?s.panel[2].y0+s.panel[2].y1:roof.y0+roof.y1))/std::max(.5f,c.w[1]>.5f?ly:roof.y1-roof.y0)),hot=expf(-(x-hotX)*(x-hotX)/(hotA*hotA)-(y-cy-hotY)*(y-cy-hotY)/(hotB*hotB*2.2f));
  const float edge=sat(c.e*4.f),streak=blow*fabsf(by)*.30f*grit(x*5.7f+ox,y*.75f+oy);
  const bool screen=c.w[3]>.2f&&y>0;const float fall=c.w[3]<=.2f?0:screen?sat((y-s.back)/std::max(.1f,s.front-s.back)):sat((s.panel[4].y1-y)/std::max(.1f,s.panel[4].y1-s.panel[4].y0));
  const float still[3]={cool>0?(c.w[0]>0?stays(0,x,y,edge):0.f):.35f+.35f*edge,cool>0?(c.w[1]>0?stays(1,x,y,edge):0.f):1-.95f*hot,cool>0?(c.w[2]>0?stays(2,x,y,edge):0.f):.45f+.25f*edge};float q=0;for(int k=0;k<3;k++)q+=c.w[k]*(still[k]+(along2-still[k])*blow*(k==1?.55f:.85f)*(1-.6f*cool));q+=c.w[3]*(.06f+.88f*sat(fall+slip[screen?0:1][0]*x/hw+slip[screen?0:1][1]*(x*x/(hw*hw)-.35f)+.22f*grit(x*1.7f+oy,y*1.1f+ox)));
  float seam=0;for(int k=0;k<4;k++)seam=std::max(seam,4*c.w[k]*(1-c.w[k]));
  rank[o]=q+(.30f*other+.16f*big+.10f*mid)*(1-.72f*c.w[3])+streak*(1-.5f*c.w[3])-.16f*seam;
  if(kind==SCOUR){      // packed hard and carved: ribs along the wind, bare tongues between them, a wedge behind whatever stands up
   const float a=wx*x+wy*y,b=wx*y-wy*x,b2=b+.30f*grit(b*1.3f+oy,a*.6f+ox)+.07f*grit(a*2.1f,b*2.6f),wild=.55f+.75f*grit(b*1.1f+ox,a*1.3f+oy),rib=sat(.42f+wild*(1.15f*grit(b2*3.3f+ox,a*1.15f+oy)+.42f*grit(b2*8.3f+oy,a*2.1f+ox)));      // each its own width and length
   F[o]=panel*(.24f+1.05f*rib*rib+1.55f*lee)*(1-.55f*hit);T[o]=base*F[o];rank[o]=.10f+.66f*rib+.95f*lee-.60f*hit+.18f*along+.10f*other;}
  // Roof, glass, bonnet and boot each lose it at their own line, and the line wanders: one cut from the roof to the boot looked sawn (owner, 24 Dec).
  const float own=c.w[0]*(r(81)-.5f)*.75f+c.w[1]*(r(82)-.5f)*.9f+c.w[2]*(r(83)-.5f)*.9f+c.w[3]*((r(y>0?84:85)-.5f)*.8f-.55f*(1-fall)),stray=.34f*grit(y*1.5f+ox,x*1.2f+oy)+.20f*grit(y*3.7f+oy,x*3.1f+ox)+.10f*grit(y*8.3f+ox,x*7.7f);
  if(kind==LEE){        // only the side the wind did not reach
   const float to=(leeTo*x*leeC+y*leeS)/hw+leeN*grit(y*(.8f+leeN)+ox,x*.9f+3.f)+own+stray;rank[o]=.45f+.62f*to+.10f*mid;F[o]=panel*(.10f+1.45f*ease((to+.45f)/1.5f))*(1+.18f*big);T[o]=base*F[o];}
  if(kind==THAW){rank[o]+=.50f*grit(u*4.1f+7,v*4.1f)+.46f*grit(u*8.3f,v*8.3f+13);T[o]*=.75f+.5f*sat(.5f+grit(u*6.f+5,v*6.f));}
  if(kind==SHADE){      // the sun came from one side: it is gone there, thin and holed along the line, whole where the roof's own shade lay
   const float to=(wx*x+wy*y*.55f)/hw+.28f*(1-c.w[0])*(c.w[1]+c.w[2])+own+stray;rank[o]=.42f+.80f*to+.14f*grit(u*8.1f,v*8.1f+5)*sat(1-2*fabsf(to));F[o]=panel*(.12f+1.23f*ease((to+.35f)/1.3f));T[o]=base*F[o];}
  // The rear window of a car that drives empties from the top, whatever the coat looked like: the sheet slides down and ends in a low bank at the foot.
  if(c.w[3]>.2f&&y<0){const float m=c.w[3]*sat((.42f-loss[4])/.2f);if(m>0){rank[o]+=(.06f+.88f*fall+.10f*grit(x*2.3f+ox,y*1.3f+oy)-rank[o])*m;T[o]*=1-.45f*m*(1-fall);}}
  if(kind==DEEP)T[o]=base*panel*(1-.35f*sat((slope-.30f)*1.1f))*(1+.17f*big+.05f*mid)*std::max(.5f,1+heavyX*x/hw+heavyY*y/half);
  K[o]=.5f+.42f*other+.20f*mid+std::min(.5f,c.low*22)-.24f*seam-(.35f*p.heat+.10f)*c.w[1]*hot-.20f*c.w[3]*(1-fall)+.35f*lee*p.drift-.45f*hit*p.drift;}
 // 2. It settles: a deep coat bridges hollows and joints, its top is far smoother than the car.
 const int passes=int(std::min(6.f,base/.022f*(.04f/g.cell)+.4f));
 for(int o=0;o<N;o++)Z[o]=g.at[o].h+T[o];
 for(int k=0;k<passes;k++){U=Z;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(!g.at[o].on)continue;float sum=U[o]*2,n=2;for(int q:{o-1,o+1,o-nx,o+nx})if(g.at[q].on&&fabsf(g.at[q].h-g.at[o].h)<.30f){sum+=U[q];n++;}Z[o]=sum/n;}}
 for(int o=0;o<N;o++)if(g.at[o].on)T[o]=std::max(T[o]*.45f,Z[o]-g.at[o].h);
 // Swells and dunes on a thick coat piled up to twice its height: a mountain on the roof that stood up like a flag (Snow1445 n_60_behind). Wind planes the top of a car that drives.
 {const float blown=sat(8*std::max(loss[0],std::max(loss[1],loss[2]))-.4f),most=1.12f*base+.02f,top=most+(std::min(most,.125f)-most)*blown,from=.62f*top,room=top-from;for(int o=0;o<N;o++)if(g.at[o].on&&T[o]>from)T[o]=from+room*(1-expf(-(T[o]-from)/room));}
 // 3. What is gone: exactly the share of each panel that the script says, taken in that order.
 if(was){bool on=was->nx==nx&&was->ny==ny&&was->seed==p.seed&&was->kind==p.kind&&int(was->raw.size())==N&&fabsf(loss[6]-was->loss[6])<.002f;for(int k=0;k<5;k++)on&=loss[k]<=was->loss[k]+.004f;if(!on)was=nullptr;}
 float cutAt[5];for(int k=0;k<5;k++){const float gone=1-loss[k];if(gone<.006f){cutAt[k]=-1.5f;continue;}if(gone>.994f){cutAt[k]=2.6f;continue;}
  int bin[96]={},n=0;for(int o=0;o<N;o++){const auto& c=g.at[o];if(!c.on||c.e<0||c.w[std::min(3,k)]<.5f||(k>2&&(g.y0+(o/nx)*g.cell<0)!=(k==4)))continue;bin[was&&was->raw[o]<0?0:std::min(95,std::max(0,int((rank[o]+1)*32)))]++;n++;}      // what is gone already counts first
  int want=int(gone*n),b=0;while(b<95&&want>=bin[b])want-=bin[b++];cutAt[k]=b/32.f-1+(bin[b]?float(want)/bin[b]/32.f:0);}
 // Snow that has only begun to fall: specks, then islands from the hollows outwards, joints and warm metal last.
 const float closed=sat(news/.021f);const bool young=closed<1;float line=-9;
 if(young&&news>.0006f){int bin[96]={},n=0;for(int o=0;o<N;o++)if(g.at[o].on&&g.at[o].e>0){bin[std::min(95,std::max(0,int((K[o]+1)*32)))]++;n++;}int want=int((1-closed*closed)*n),b=0;while(b<95&&want>=bin[b])want-=bin[b++];line=b/32.f-1+(bin[b]?float(want)/bin[b]/32.f:0);}
 for(int o=0;o<N;o++){const auto& c=g.at[o];if(!c.on)continue;const float y=g.y0+(o/nx)*g.cell;float at=0,left=0;for(int k=0;k<4;k++){const int n=k==3&&y<0?4:k;at+=c.w[k]*cutAt[n];left+=c.w[k]*loss[n];}
  C[o]=base>0?rank[o]-at:-1;if(was&&was->raw[o]<0)C[o]=std::min(C[o],was->raw[o]);T[o]*=.46f+.54f*left;
  if(dented&&dented->most>.02f){const float hit0=sat((dented->at({g.x0+(o%nx)*g.cell,y,c.h}).len()-.018f-.02f*(.5f+.5f*rank[o]))/.055f),hit=hit0*hit0*(3-2*hit0);if(hit>0){C[o]-=2.4f*hit;T[o]*=1-.5f*hit;}}}
 if(now){now->nx=nx;now->ny=ny;now->seed=p.seed;now->kind=p.kind;memcpy(now->loss,loss,sizeof loss);now->base=base;now->raw=C;}
 // Where blades have been, the old coat is gone, and what falls now comes there last.
 if(loss[5]>.004f&&p.veil>=.02f&&s.hw>.3f&&s.front-s.back>.17f)for(int o=0;o<N;o++){const auto& c=g.at[o];const float y=g.y0+(o/nx)*g.cell;if(!c.on||c.w[3]<.2f||y<0)continue;const float out=swept(s,blades,g.x0+(o%nx)*g.cell,y,c.h,loss[5]);C[o]=std::min(C[o],out*4);if(out<0){M[o]=p.veil;K[o]-=(1-p.veil)*.55f;}}
 // Where it ends: on one side the wind has eaten it back a hand's width, on another it still reaches the rim, and somewhere a piece has dropped off. The
 // ledge under the side windows loses its strip when a door is opened, a mirror when somebody turns it.
 if(base>.012f&&hw>.3f){float amp[4],lost[4];for(int k=0;k<4;k++){const float h=r(81+k);amp[k]=h<.16f?0.f:(h-.16f)*(kind==DEEP?.21f:.34f);lost[k]=(r(85+k)-.50f)*1.4f;}
  struct Piece {float x,y,A,B;};Piece piece[8];const int m=int((kind==DEEP?2.99f:6.99f)*r(89)*(.5f+.5f*r(96)));for(int k=0;k<m;k++){const Panel& q=s.panel[int(r(720+k*6)*2.99f)];const bool end=r(721+k*6)<.35f;const float far2=.06f+.15f*r(722+k*6),wide=.09f+.32f*r(723+k*6)*r(724+k*6);
   piece[k]=end?Piece{q.x0+(q.x1-q.x0)*r(725+k*6),r(724+k*6)<.5f?q.y0:q.y1,wide,far2}:Piece{r(724+k*6)<.5f?q.x0:q.x1,q.y0+(q.y1-q.y0)*r(725+k*6),far2,wide};}
  // What has fallen since does not close all of it again: the next gust takes its own places.
  const bool again=news>=.021f&&cool>0;float amp2[4];for(int k=0;k<4;k++){const float h=r(610+k);amp2[k]=h<.30f?0.f:(h-.30f)*.30f;}Piece fresh2[6];const int m2=again?int(5.99f*r(616)):0;for(int k=0;k<m2;k++){const Panel& q=s.panel[int(r(620+k*5)*2.99f)];const float e=r(621+k*5);fresh2[k]={e<.4f?q.x0+(q.x1-q.x0)*r(622+k*5):e<.7f?q.x0:q.x1,e<.4f?(r(623+k*5)<.5f?q.y0:q.y1):q.y0+(q.y1-q.y0)*r(622+k*5),.08f+.26f*r(623+k*5),.08f+.26f*r(624+k*5)};}
  const float doorAt=s.back+(s.front-s.back)*0,cab0=std::min(roof.y0,roof.y1)-.45f,cab1=s.front-.02f,mid2=.5f*(cab0+cab1);(void)doorAt;float ledge[2],cap[2];int strip[2];for(int k=0;k<2;k++){const float h=r(90+k);strip[k]=h<.30f?0:h<.55f?1:h<.82f?2:3;ledge[k]=.45f+.75f*r(92+k);const float w=r(94+k);cap[k]=w<.36f?0.f:.25f+1.2f*(w-.36f);}
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;
   const float n=.9f*grit(x*1.9f+ox+9,y*1.9f+oy)+.5f*grit(x*4.7f+oy,y*4.7f+ox),w4[4]={sat((-x/hw-.35f)*4),sat((x/hw-.35f)*4),sat((y-lid.y1+.45f)*6),sat((s.panel[2].y0+.45f-y)*6)};float back=0;for(int k=0;k<4;k++)back=std::max(back,amp[k]*w4[k]*sat(.35f+n+lost[k]));
   if(back>.006f&&c.e<.26f)C[o]=std::min(C[o],(c.e-back)*4);
   if(again){float b2=0;const float n2=.9f*grit(x*1.6f+oy+31,y*1.6f+ox)+.5f*grit(x*5.1f+ox,y*5.1f+oy+17);for(int k=0;k<4;k++)b2=std::max(b2,amp2[k]*w4[k]*sat(.40f+n2+lost[3-k]));if(b2>.006f&&c.e<.26f)E[o]=std::min(E[o],c.e-b2);
    for(int k=0;k<m2;k++){const float dx=(x-fresh2[k].x)/fresh2[k].A,dy=(y-fresh2[k].y)/fresh2[k].B;if(dx*dx+dy*dy<4)E[o]=std::min(E[o],(sqrtf(dx*dx+dy*dy)-1)*std::min(fresh2[k].A,fresh2[k].B)+.075f*grit(x*2.9f+k*7,y*2.9f+oy)+.040f*grit(x*7.3f+oy,y*7.3f+k*5));}}
   for(int k=0;k<m;k++){const float dx=(x-piece[k].x)/piece[k].A,dy=(y-piece[k].y)/piece[k].B;if(dx*dx+dy*dy<4)C[o]=std::min(C[o],((sqrtf(dx*dx+dy*dy)-1)*std::min(piece[k].A,piece[k].B)+.055f*grit(x*3.1f+k*9,y*3.1f+ox)+.028f*grit(x*8.f+k*9,y*8.f+ox))*4);}
   const int sd=x<0?0:1;
   if(roof.x1-roof.x0>.5f&&(x<roof.x0-.05f||x>roof.x1+.05f)&&y>cab0&&y<cab1&&c.w[1]<.4f&&c.w[2]<.4f&&c.w[3]<.4f&&fabsf(x)<hw+.03f){const float bit=grit(y*2.7f+ox+sd*31,oy)+.45f*grit(y*7.3f+oy,ox+sd*17);
    float in=9;if(strip[sd]==0)in=-.12f+.17f*sat(bit);else if(strip[sd]==1)in=(y-mid2)*(r(98+sd)<.5f?1.f:-1.f)+.10f*bit;else if(strip[sd]==2)in=.16f*(bit+.22f);C[o]=std::min(C[o],in*4);E[o]=std::min(E[o],in+.02f);T[o]*=ledge[sd]*(1+.35f*bit);}
   if(fabsf(x)>hw+.012f&&y<s.front+.06f&&y>s.back-.25f){if(cap[sd]<=0){C[o]=std::min(C[o],-.2f);E[o]=-.05f;}else T[o]=std::min(T[o],.052f)*cap[sd];}}}
 // 4. Its owner has been at it with a broom, from one side or from both: strokes, a torn bank where the arm ended, rests along the gutters.
 // The first dust gathers in hollows, in the lee and on cold metal; a windy edge or a warm lid stays bare far longer.
 if(news>.0006f)for(int o=0;o<N;o++)D[o]=powf(sat(news*M[o]/.0135f*(closed<1?.10f+1.9f*sat(K[o]*1.15f-.12f)*sat(K[o]*1.15f-.12f):1.f)),.8f);
 if(p.brush>.03f){const float side=r(20)<.5f?-1.f:1.f,reach=(.25f+.85f*p.brush)*2*hw,both=r(21)<.35f?1.f:0.f,ends=(r(22)-.5f)*.5f;
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on||c.w[3]>.6f)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;
   const float arm=.16f*grit(y*2.3f+ox,x*.8f)+.07f*grit(y*6.f+oy,x*2),away=side*x+hw;      // 0 at the far edge, 2 hw where the owner stood
   float c1=(2*hw-reach)-away+arm+(c.w[2]>.5f?ends:0)+(c.w[1]>.5f?-ends:0);if(both>0)c1=std::min(c1,away-(2*hw-reach*.55f)*.5f+arm);
   const float rest=(.030f+.045f*sat(grit(x*3.1f+oy,y*3.1f+ox)*2))-c.e;      // what the bristles never reach
   if(rest>c1){c1=rest;T[o]=std::min(T[o],.018f+.03f*sat(rest*20));}else T[o]*=1+.38f*expf(-c1*c1/.012f)*(c1>0?1:0);
   C[o]=std::min(C[o]>.2f?9.f:C[o],c1*4);const float a1=c.w[0]>.5f?y:x,b1=c.w[0]>.5f?x*side:y,bow=a1+.30f*b1*b1+.16f*grit(b1*1.7f+ox,a1*.9f),bent=bow+.22f*grit(bow*1.4f+ox,b1*.7f+oy),sweep=(grit(bent*12.f+oy,b1*1.9f+ox)*.6f+grit(bent*4.3f,b1*1.3f+oy)*.9f)*(.35f+1.0f*sat(.5f+1.1f*grit(bow*1.7f+oy,b1*1.5f+ox)));U[o]=c1<0?sat(.02f+.60f*sweep+.25f*grit(x*2.1f+oy,y*2.1f)):0;}}
 else std::fill(U.begin(),U.end(),0.f);
  if(kind==OWNER||kind==RIDGE){
  // He stands beside the car and sweeps round his shoulder: a few wide arcs that overlap, half a metre long, each with its own pressure. Where one
  // stops lies what it pushed; the corners and the middle he cannot reach are left.
  struct Arc {float px,py,nx,ny,R,w,L,way,press,seed;int top;};static std::vector<Arc> arcs;arcs.clear();
  const float side=r(20)<.5f?-1.f:1.f,mid0=(r(25)-.5f)*.35f*hw,lazy=r(26);int id=600;
  for(int top=0;top<3;top++){const Panel& q=s.panel[top];const float len=q.y1-q.y0;if(len<.3f||q.x1-q.x0<.4f||top==2&&lazy<.40f)continue;      // the boot he left as it was
   const int spots=std::max(1,int(ceilf((len-.3f)/1.55f)));
   for(int from=-1;from<=1;from+=2){if(kind==OWNER&&from!=int(side))continue;
    for(int k=0;k<spots;k++){const float sx=from*(hw+.20f+.18f*r(id)),sy=q.y0+len*(k+.5f)/spots+(r(id+1)-.5f)*.45f;id+=2;stands.push_back({sx,sy,0});
     const float in=std::max(.30f,fabsf(sx)-.5f*(q.x1-q.x0)),stop=kind==RIDGE?fabsf(sx-mid0)-.09f-.10f*r(id):fabsf(sx)+(top?.26f:.02f)*r(id)-.03f;const int m=4+int(2.99f*r(id+1));id+=2;
     for(int n=0;n<m;n++){auto h=[&](int z){return Frost::hash(p.seed*31u+UINT(id+n*11+z)*7919u);};const float w=.13f+.075f*h(0),ang=((n+.15f+.7f*h(1))/m-.5f)*1.75f,deep2=n%2?.30f*h(2):.72f+.28f*h(2),rc=std::max(in*.8f+w*.6f,in+w*.7f+(stop-w-in-w*.7f)*deep2),tilt=(h(3)-.5f)*.95f,R=.62f+.75f*h(4),cx=sx-from*rc*cosf(ang),cy2=sy+rc*sinf(ang);
      const float dx=(sx-cx)/rc,dy=(sy-cy2)/rc,ex=dx*cosf(tilt)-dy*sinf(tilt),ey=dx*sinf(tilt)+dy*cosf(tilt);
      arcs.push_back({cx+ex*R,cy2+ey*R,-ex,-ey,R,w,.40f+.32f*h(5),h(6)<.5f?-1.f:1.f,.30f+.75f*h(7),20+h(8)*60,top});}
     id+=m*11;}}}
  // No order: a later stroke crosses an earlier one anywhere.
  for(size_t k=arcs.size();k>1;k--)std::swap(arcs[k-1],arcs[size_t(r(560+int(k))*.999f*k)]);
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on||c.w[3]>.55f)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;const int top=c.w[0]>.5f?0:c.w[1]>.5f?1:2;
   float cc=C[o]>.2f?2.25f:C[o]*.25f,TT=T[o],heap=0,u=0;bool been=false;
   for(const Arc& a:arcs){if(a.top!=top)continue;const float qx=x-a.px,qy=y-a.py,rr=sqrtf(qx*qx+qy*qy),t=rr-a.R;if(fabsf(t)>a.w+.16f)continue;const float at=atan2f(a.nx*qy-a.ny*qx,a.nx*qx+a.ny*qy)*a.R*a.way+a.L*.5f;if(at<-.12f||at>a.L+.38f)continue;
    const float end=a.L+.13f*grit(t*7.5f+a.seed,a.seed)+.025f*grit(t*15.f,a.seed+9),start=.05f*grit(t*8.f,a.seed+31),wide=a.w+.022f*grit(at*5.f+a.seed,t*3.f+4)-.05f*sat((at-.6f*a.L)/(.5f*a.L)),inside=std::min(wide-fabsf(t),std::min(at-start,end-at));
    if(inside>0){been=true;const float press=a.press*(1-.65f*ease((at/a.L-.50f)/.55f)),hair=.66f*grit(at*1.5f+a.seed,t*8.5f+a.seed)+.42f*grit(at*3.3f,t*16.f+a.seed),stay=.055f*(hair-.10f-.85f*press);      // smears drawn out along the stroke, more of them as the arm gives out
     cc=std::min(cc,std::max(-inside,stay));TT=std::min(TT,.004f+.020f*(1-std::min(1.f,press))+.30f*std::max(0.f,stay));heap=0;u=sat(.12f+.80f*hair+.55f*(.75f-press)+.30f*expf(-inside*inside/.0008f));}
    else {const float on=sat((a.w+.07f-fabsf(t))/.09f),past2=at-end,beside=fabsf(t)-wide,push=on*(past2>-.01f?expf(-(past2-.055f)*(past2-.055f)/.0058f):0.f)*(.62f+.55f*grit(t*6.f+a.seed,a.seed+3))*(.55f+.75f*a.press),row=at>0&&past2<0&&beside>0?.42f*expf(-beside*beside/.0022f)*sat(.35f+1.2f*grit(at*4.2f+a.seed,a.seed+5)):0.f;
     heap=std::max(heap,std::max(push,row));}}
   const float load=std::min(.065f,.85f*base)*heap,rest=been?(.012f+.070f*sat(grit(x*2.1f+oy,y*2.1f+ox)*1.9f-.15f))-c.e:-1.f;      // the gutter the bristles jump over
   if(!been&&heap<=0)continue;
   if(rest>cc){cc=rest;TT=std::min(TT,.010f+.26f*std::min(.05f,rest));}
   if(load>.010f&&cc<.02f){cc=std::max(cc,(load-.010f)*1.4f);TT=std::max(been?0.f:TT,.6f*load);}      // pushed on to a place already clean
   T[o]=TT+load;C[o]=std::min(9.f,cc*4);U[o]=cc<0?u:0.f;}}
 // Hands have been in it: bites out of the rim, for snowballs.
 if(kind==BITES){const int m=3+int(5*r(50));for(int b=0;b<m;b++){const Panel& q=s.panel[int(r(400+b*5)*2.99f)];if(q.x1-q.x0<.4f)continue;const bool end=r(401+b*5)<.3f;const float sx=r(402+b*5)<.5f?-1.f:1.f,px=end?(q.x0+q.x1)*.5f+(r(403+b*5)-.5f)*(q.x1-q.x0)*.8f:sx*(hw-.05f-.12f*r(403+b*5)),py=end?(sx>0?q.y1-.05f:q.y0+.05f):q.y0+(q.y1-q.y0)*r(404+b*5),A=.10f+.13f*r(405+b*5),B=A*(.55f+.5f*r(406+b*5));
   for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;if(!g.at[o].on)continue;const float dx=(g.x0+i*g.cell-px)/A,dy=(g.y0+j*g.cell-py)/B,d=(sqrtf(dx*dx+dy*dy)-1)*B+.022f*grit(dx*2.3f+b*9,dy*2.3f+ox);if(d>.14f)continue;C[o]=std::min(C[o],d*4);if(d<0)U[o]=.45f*sat(.5f+grit(dx*4,dy*4));else T[o]*=1+.14f*(1-d/.14f);}}}
 auto panel0=[](const Plan::Spot& c){return .96f-.2f*c.w[3];};
 // A slammed lid breaks a crusted coat into plates: they part, tip, and some are gone.
 if(kind==PLATES){const float S=.36f+.26f*r(51),wide=.004f+.012f*r(52);auto site=[&](int a,int b,int k){return Frost::hash(p.seed*17u+UINT(a+400)*7919u+UINT(b+400)*104729u+UINT(k)*1299709u);};
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on||C[o]<-.02f)continue;/* where a crash has cleared the metal no powder is left in the cracks: it stayed as a white net (Snow1550 s193) */const float x=g.x0+i*g.cell+.030f*grit(i*.31f+ox,j*.31f),y=g.y0+j*g.cell+.030f*grit(i*.31f,j*.31f+oy);const int a0=int(floorf(x/S)),b0=int(floorf(y/S));float d1=9,d2=9,mx=0,my=0,nx2=0,ny2=0;int ma=0,mb=0;
   for(int b=b0-1;b<=b0+1;b++)for(int a=a0-1;a<=a0+1;a++){const float sx=(a+.5f+.86f*(site(a,b,1)-.5f))*S,sy=(b+.5f+.86f*(site(a,b,2)-.5f))*S,d=(sx-x)*(sx-x)+(sy-y)*(sy-y);if(d<d1){d2=d1;nx2=mx;ny2=my;d1=d;mx=sx;my=sy;ma=a;mb=b;}else if(d<d2){d2=d;nx2=sx;ny2=sy;}}
   const float far2=std::max(.02f,sqrtf((mx-nx2)*(mx-nx2)+(my-ny2)*(my-ny2))),edge=(d2-d1)/(2*far2),gap=wide+.040f*site(ma,mb,3)*site(ma,mb,3)*site(ma,mb,3),lost=(.10f+.32f*sat(sqrtf(c.gx*c.gx+c.gy*c.gy)*1.6f));
   if(site(ma,mb,4)<lost){C[o]=std::min(C[o],-(edge+gap+.012f)*4);U[o]=.35f*sat(.3f+grit(x*7+ox,y*7));}else{C[o]=std::min(C[o],(edge-gap)*4);T[o]=std::max(.014f,.35f*T[o]+base*panel0(c)*(.38f+.42f*site(ma,mb,5))+(x-mx)*(site(ma,mb,6)-.5f)*.26f+(y-my)*(site(ma,mb,7)-.5f)*.26f);if(edge<gap)U[o]=.5f;}}}
 if(p.hole>.02f){const float px=-(.28f+.12f*r(23))*hw,py=s.front-(.46f+.1f*r(24))*(s.front-s.back),ax=(.25f+.95f*p.hole)*hw*.62f,ay=(.36f+.5f*p.hole)*.62f*(s.front-s.back);
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;if(!c.on||c.w[3]<.3f||y<0)continue;const float u=(x-px)/ax,v=(y-py)/ay,out=(sqrtf(u*u+v*v)-1)*std::min(ax,ay)+.05f*grit(x*8+ox,y*3+oy)+.03f*grit(x*3,y*9+oy);C[o]=std::min(C[o],out*4);if(out<0)U[o]=.30f*sat(.4f+grit(x*13+ox,y*3));}}
 // 5. A sheet that has let go: it slides off the roof over one of the screens, a corner first. Bare metal opens behind a torn step.
 float slid=loss[6];int way=1;if(slid<.004f&&p.creep>.5f&&roof.y1-roof.y0>.5f){slid=kind==GONE?1.02f+.12f*r(30):kind==SLAB?.42f+.45f*r(30):(p.creep-.5f)*(.35f+.75f*r(30));way=kind==SLAB||kind==GONE||r(31)<.55f?1:-1;}
 // Or the whole sheet has slid sideways, one end further than the other, and leans out over the side windows.
 if(kind==SLAB&&loss[6]<.004f&&hw>.3f&&r(35)<.42f){slid=0;static std::vector<float> T1,C1;T1=T;C1=C;const float sg=r(37)<.5f?-1.f:1.f,go1=(.16f+.62f*r(38))*hw,turn4=(r(39)-.5f)*1.5f,len=std::max(.5f,roof.y1-roof.y0),mid4=.5f*(roof.y0+roof.y1),edge0=sg>0?roof.x0:roof.x1,edge1=sg>0?roof.x1:roof.x0;
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on||c.w[0]<.45f)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell,go2=std::max(.03f,go1*(1+turn4*(y-mid4)/len)+.045f*grit(y*3.4f+ox,oy)+.02f*grit(y*9.f+oy,ox)),in=(x-edge0)*sg-go2;const int f=j*nx+std::min(nx-1,std::max(0,i-int(lroundf(sg*go2/g.cell))));
   if(in>0){if(g.at[f].on&&g.at[f].w[0]>.3f){const float e=(edge1-x)*sg;T[o]=T1[f]*(1+.45f*expf(-e*e/.03f));C[o]=std::min(C1[f],in*4);}}else{C[o]=in*4;U[o]=std::max(U[o],.22f*sat(.25f+grit(x*2.f+ox,y*9.f)));}}}
 if(slid>.004f&&hw>.3f){static std::vector<float> T0,C0;T0=T;C0=C;const float len=roof.y1-roof.y0,sag=(r(32)<.5f?-1:1)*(.10f+.55f*r(36)),skew=loss[6]>.004f?0.f:(r(34)-.5f)*1.25f,split=(loss[6]>.004f?.02f:kind==GONE?.04f+.26f*r(33)*r(33):kind==SLAB?.04f+.56f*r(33):.10f+.45f*r(33))*len,travel=slid*(kind==GONE&&loss[6]<.004f?1.5f*len:way>0?std::max(.5f,(s.front-s.back)*1.15f):.75f);const float lip=way>0?roof.y1:roof.y0;
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;const bool top=c.w[0]>.45f,glass=(c.w[3]>.3f||kind==SLAB&&c.w[1]<.3f&&c.w[2]<.3f)&&(y>0)==(way>0);if(!top&&!glass)continue;if(fabsf(x)>hw+.03f)continue;
   const float go=travel*std::max(.05f,1+sag*x/hw*(1-.6f*std::min(1.f,slid)))+.05f*grit(x*3.1f+ox,oy),tear=(way>0?roof.y0+split:roof.y1-split)+skew*x+.16f*grit(x*1.7f+oy,ox)+.05f*grit(x*6.f+ox,oy),from=y-way*go,past=(y-tear)*way;
   const int f=std::min(ny-1,std::max(0,j-way*int(lroundf(go/g.cell))))*nx+i;
   if(top){if(past<0){C[o]=std::min(C0[o],-past*4);continue;}
    if((from-tear)*way>=0&&g.at[f].on&&g.at[f].w[0]>.3f){T[o]=T0[f];C[o]=std::min(C0[f],(from-tear)*way*4);}else{C[o]=-std::min(past,std::max(.01f,(tear-from)*way))*4;U[o]=std::max(U[o],.16f*sat(.3f+grit(x*7+ox,y*2)));}}
   else if(kind==GONE&&loss[6]<.004f){      // only a smear is left on the upper glass; the sheet has piled up where the screen meets the bonnet
    const float foot=s.front-y+.05f*grit(x*4.7f+ox,oy)+.02f*grit(x*13.f+oy,ox),high=.16f+.20f*r(43);if(foot<high){const float t=1-sat(foot/high);T[o]=base*(.55f+1.10f*ease(t))*(1+.22f*grit(x*7.f+ox,y*9.f+oy));C[o]=std::min(1.f,(high-foot)*4);}else{C[o]=-(foot-high)*4;U[o]=std::max(U[o],.26f*sat(.2f+grit(x*3.f+ox,y*11.f)));}}
   else{const float over=(lip-from)*way+.035f*grit(x*6.3f,oy)+.02f*grit(x*15.f,ox);if(over>0){const int e=std::min(ny-1,std::max(0,int(lroundf(((way>0?std::min(from,lip-.05f):std::max(from,lip+.05f))-g.y0)/g.cell))))*nx+i;T[o]=std::max(T[o]*.6f,(g.at[e].on?T0[e]:base)*(1+.30f*expf(-over*over/.02f)));C[o]=std::max(C[o],over*4);}}}}
 // What came down lies on the bonnet as well: a broken heap, highest against the glass, blocks running out over the untouched blanket.
 if(kind==GONE&&loss[6]<.004f&&hw>.3f){const float reach=.22f+.30f*r(44),mid5=(r(45)-.5f)*.7f*hw;for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on||c.w[1]<.4f)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell,out=y-s.front+.09f*grit(x*4.1f+ox,y*3.f+oy)+.04f*grit(x*11.f,y*10.f+ox),wide=1-sat((fabsf(x-mid5)-.62f*hw)/(.35f*hw)),k=ease(1-out/(reach*(.45f+.55f*wide)));
   if(k>0){T[o]=std::min(T[o]+base*.85f*k*wide*(1+.35f*grit(x*8.f+oy,y*8.f+ox)),.30f);C[o]=std::max(C[o],k*.6f*wide);}}}
 // 6. Old deep snow creeps: thicker at the foot of a slope, a step or a crack along the hinge lines.
 if(p.creep>.12f&&base+news>.05f){const float a=std::min(1.f,p.creep*1.5f),jump=(r(40)-.35f)*.5f*a,at1=lid.y0+(.05f+.3f*r(41))*ly;
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on||c.w[0]>.6f||c.w[2]>.6f)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell;if(y<0)continue;const float d=y-at1-.17f*grit(x*1.6f+ox,oy)-.05f*grit(x*5.f,oy);F[o]*=1-.3f*a*expf(-d*d/.0025f);T[o]*=(d>0?1-.5f*jump:1+.6f*jump*expf(-d*d*30))*(1-.62f*a*expf(-d*d/.0016f)*sat(.4f+grit(x*2.2f+oy,ox)*1.6f));}}
 // 7. Under a tree: what the branches let fall lies as lumps, and has punched pits.
 if(p.tree>.05f){const int lumps=int(4+22*p.tree),pits=int(10+44*p.tree);
  for(int k=0;k<lumps+pits;k++){const float x=(r(100+k*4)*2-1)*hw*1.05f,y=g.y0+r(101+k*4)*ny*g.cell,R=k<lumps?.045f+.10f*r(102+k*4)*r(103+k*4):.022f+.030f*r(102+k*4);const int n=int(R*1.5f/g.cell)+1,ci=int((x-g.x0)/g.cell),cj=int((y-g.y0)/g.cell);
   for(int j=std::max(1,cj-n);j<=std::min(ny-2,cj+n);j++)for(int i=std::max(1,ci-n);i<=std::min(nx-2,ci+n);i++){const int o=j*nx+i;if(!g.at[o].on||g.at[o].w[3]>.5f)continue;const float dx=g.x0+i*g.cell-x,dy=g.y0+j*g.cell-y,d=sqrtf(dx*dx+dy*dy)+R*.35f*grit(dx*19+k*3,dy*19);if(k<lumps){const float up=R*.62f*sqrtf(std::max(0.f,1-d*d/(R*R)));if(up>0){T[o]=std::max(T[o]*sat(C[o]>0?1.f:0.f),0.f)+up;C[o]=std::max(C[o],(R-d)*4);}}else if(d<R*1.6f)T[o]*=1-.42f*(1-ease(d/(R*1.6f)));}}}
 // 8. Something that happened to this car alone: a hand or a sleeve wiped over it, a snowball hit, a branch let go its load, a bag stood on it, a bird walked there.
 if(cool>0&&base>.02f)for(int turn3=0;turn3<2;turn3++){const float ev=r(200+turn3*40);if(turn3&&r(239)>.40f)break;auto h=[&](int z){return r(201+turn3*40+z);};const int which=ev<.17f?1:ev<.32f?2:ev<.46f?3:ev<.55f?4:ev<.74f?5:0;if(!which)continue;
  const Panel& q=s.panel[h(0)<.30f?0:h(0)<.75f?1:2];if(q.x1-q.x0<.4f||q.y1-q.y0<.3f)continue;const float sd=h(1)<.5f?-1.f:1.f,cx=.5f*(q.x0+q.x1)+sd*.5f*(q.x1-q.x0)*(which==1?.35f+.5f*h(2):.95f*h(2)),cy2=q.y0+(q.y1-q.y0)*(.12f+.76f*h(3)),at=h(4)*6.2832f,ca2=cosf(at),sa2=sinf(at);
  if(which==5){float x=cx,y=cy2,a=at;const int cat=h(5)<.45f?1:0,steps=5+int(11*h(6));const float bend=(h(7)-.5f)*.5f;for(int k=0;k<steps;k++){const float sideways=(k&1?1.f:-1.f)*(cat?.042f:.022f);prints.push_back({x-sinf(a)*sideways,y+cosf(a)*sideways,a+(r(260+k)-.5f)*.3f,cat});const float len=(cat?.150f:.095f)*(.8f+.4f*r(280+k));x+=cosf(a)*len;y+=sinf(a)*len;a+=bend*.5f+(r(300+k)-.5f)*.35f;}continue;}
  if(which==2){const int hits=1+int(2.6f*h(5));for(int k=0;k<hits;k++){const float hx=cx+(k?(r(320+k)-.5f)*1.1f:0),hy=cy2+(k?(r(330+k)-.5f)*1.4f:0),R=.045f+.035f*r(340+k);
     for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;if(!g.at[o].on)continue;const float dx=g.x0+i*g.cell-hx,dy=g.y0+j*g.cell-hy,d2=dx*dx+dy*dy;if(d2>.09f)continue;const float d=sqrtf(d2),star=.5f+.5f*grit(atan2f(dy,dx)*2.2f+k*7+ox,oy),dome=1-d/(R*(.8f+.5f*star));if(C[o]>.05f&&d<R*2.4f&&dome<0)T[o]*=1-.35f*(1-ease((d-R)/(R*1.4f)));if(dome>0){T[o]=(C[o]>0?T[o]:0)+R*.75f*sqrtf(dome);C[o]=std::max(C[o],dome*R*4);}else if(C[o]<0)U[o]=std::max(U[o],sat(1.1f*star-(d-R)*7));}}continue;}
  const float L=which==1?.17f+.24f*h(5):which==3?.26f+.42f*h(5):.13f+.13f*h(5),W=which==1?.045f+.055f*h(6):which==3?.09f+.11f*h(6):.10f+.12f*h(6),arc=(h(7)-.5f)*2.4f,up=(.035f+.065f*h(8))*std::min(1.f,base*12),less=h(9);
  for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;const auto& c=g.at[o];if(!c.on)continue;const float x=g.x0+i*g.cell,y=g.y0+j*g.cell,dx=x-cx,dy=y-cy2,a=dx*ca2+dy*sa2,b=dy*ca2-dx*sa2-(which==1?arc*a*a:0.f);if(fabsf(a)>L+.25f||fabsf(b)>W+.2f)continue;
   if(which==1){const float in=std::min(W+.016f*grit(a*9+ox,oy)-fabsf(b),L+.035f*grit(b*14.f+oy,ox)-fabsf(a));if(in>0){if(less<.45f)T[o]=std::min(T[o],.010f+.22f*T[o]);else{C[o]=std::min(C[o],-in*4);U[o]=sat(.10f+.7f*grit(a*2.2f+ox,b*17.f+oy)+.5f*ease((a+L)/(2*L))-.2f);}}else if(C[o]>0){const float e=a-L-.045f,f=fabsf(b)-W-.02f;T[o]*=1+.75f*expf(-e*e/.0030f)*sat((W+.05f-fabsf(b))/.05f)+.28f*expf(-f*f/.0012f)*(fabsf(a)<L?1.f:0.f);}}
   else if(which==3){const float d=sqrtf(a*a/(L*L)+b*b/(W*W))+.30f*grit(x*5.3f+ox,y*5.3f+oy)+.16f*grit(x*12.f+oy,y*12.f);if(d<1){T[o]=(C[o]>0?T[o]:0)+up*(1-d*d)*(.7f+.5f*sat(.5f+grit(x*9+oy,y*9+ox)));C[o]=std::max(C[o],(1-d)*W*4);}}
   else {const float in=std::min(W-fabsf(b),L-fabsf(a));if(in>0&&C[o]>0)T[o]=std::min(T[o],.008f+T[o]*(.16f+.30f*less)*(1-.25f*ease(in/.06f)));}}}
 metric(g,C);
 // Snow breaks along the lumps it has set into, a hand or less across, never along a drawn line (Deezy's picture of 24 December: half a slab gone, its edge as if cut).
 if(base>.02f){static std::vector<float> cut1;cut1=C;const float size=std::max(.085f,g.cell*1.6f);for(int o=0;o<N;o++){if(!g.at[o].on||fabsf(cut1[o])>.09f)continue;const float x=(g.x0+(o%nx)*g.cell)/size+500,y=(g.y0+(o/nx)*g.cell)/size+500;const int i0=int(x),j0=int(y);float best=9;UINT which=0;
   for(int j=j0-1;j<=j0+1;j++)for(int i=i0-1;i<=i0+1;i++){const UINT k=UINT(i)*73856093u^UINT(j)*19349663u^p.seed*83492791u;const float dx=i+Frost::hash(k)-x,dy=j+Frost::hash(k+1)-y,d=dx*dx+dy*dy;if(d<best){best=d;which=k;}}C[o]+=.085f*(Frost::hash(which+2)-.62f);}metric(g,C);}
 // Old crust breaks into plates: a few lie before the edge they came from, tilted.
 if(p.age>.28f&&base>.03f){const int want=int((2+9*p.age*r(60))*(kind==SLAB||kind==GONE?.3f:1.f));for(int k=0,t=0;k<want&&t<400;t++){const int o=int(r(1000+t*3)*N);if(o<nx||o>=N-nx||!g.at[o].on||g.at[o].e<.05f||g.at[o].w[3]>.4f||C[o]>-.05f||C[o]<-.24f)continue;
   const float px=g.x0+(o%nx)*g.cell,py=g.y0+(o/nx)*g.cell,R=.055f+.075f*r(1001+t*3),lean=(r(1002+t*3)-.5f)*.34f,at=r(2000+t)*6.283f,high=.013f+.4f*std::min(.05f,base)*r(2400+t);const int n=int(R*1.5f/g.cell)+1,ci=o%nx,cj=o/nx;k++;
   for(int j=std::max(1,cj-n);j<=std::min(ny-2,cj+n);j++)for(int i=std::max(1,ci-n);i<=std::min(nx-2,ci+n);i++){const int c=j*nx+i;if(!g.at[c].on||C[c]>-.012f)continue;const float dx=g.x0+i*g.cell-px,dy=g.y0+j*g.cell-py;float in=9;for(int f=0;f<5;f++){const float w=at+f*1.257f+(r(3000+t*5+f)-.5f)*.8f;in=std::min(in,R*(.62f+.38f*r(5000+t*5+f))-dx*cosf(w)-dy*sinf(w));}
     if(in>-.02f){C[c]=in;T[c]=std::max(.008f,high+lean*(dx*cosf(at)+dy*sinf(at)));}}}}
 // Small things settle too: what stands alone and thin is worn down before it can become a spike.
 if(kind==OWNER||kind==RIDGE||kind==THAW||kind==SHADE||kind==SCOUR||kind==BITES)for(int k=0;k<(kind==OWNER||kind==RIDGE?4:2);k++){rank=T;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(!g.at[o].on||C[o]<=0)continue;float sum=rank[o]*2,n=2;for(int q:{o-1,o+1,o-nx,o+nx})if(g.at[q].on){sum+=C[q]>0?rank[q]:.3f*rank[o];n++;}T[o]=std::min(T[o],sum/n);}}
 // One blanket with a broken rim, not a row of cushions: what has come loose from it and is small is gone, what is middling has sunk. Thin plates and crumbs stay.
 if(base>.03f&&kind!=PLATES&&kind!=THAW){static std::vector<int> isle,todo;isle.assign(N,0);int m=0;for(int o0=0;o0<N;o0++)if(g.at[o0].on&&C[o0]>0&&!isle[o0]){todo.clear();todo.push_back(o0);isle[o0]=++m;float sum=0;for(size_t k=0;k<todo.size();k++){const int o=todo[k];sum+=T[o];for(int q:{o-1,o+1,o-nx,o+nx})if(q>=0&&q<N&&g.at[q].on&&C[q]>0&&!isle[q]){isle[q]=m;todo.push_back(q);}}
   const float area=todo.size()*g.cell*g.cell,high=sum/todo.size();float pane=0;for(int o:todo)pane+=g.at[o].w[3];pane/=todo.size();      // on glass and across the rim of the boot nothing holds a piece that stands alone
   if(area>.55f+.25f*pane||high<.030f&&area>.012f)continue;if(area<.11f+.29f*sat(pane*3))for(int o:todo){C[o]=-.004f;U[o]=std::max(U[o],.45f);}else{const float k=.35f+.65f*(area-.11f)/.44f;for(int o:todo)T[o]=.012f+(T[o]-.012f)*k;}}}
 // The shoulder under the side windows leans outwards: what is left of the coat there lay on it like a loaf, through 100 km/h and a crash (Snow1307 s26). It hangs together
 // with the snow on the boot, so it is found place by place: a shelf less than 29 cm wide with a whole window rising beside it (the wall of a truck bed is lower: its wings keep their snow). A trace of powder stays.
 static std::vector<unsigned char> shoulder;shoulder.assign(N,0);
 {const int most=int(.29f/g.cell+.5f)+1;for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){const int o=j*nx+i;if(!g.at[o].on)continue;const int in=g.x0+i*g.cell>0?-1:1;int up=99,low=99,edge=99;const float h=g.at[o].h;
   for(int k=1;k<=most+1;k++){const int q=i+in*k;if(q<0||q>=nx)break;if(g.at[j*nx+q].on&&g.at[j*nx+q].h-h>.09f)low=std::min(low,k);if(g.at[j*nx+q].on&&g.at[j*nx+q].h-h>.26f){up=k;break;}}
   if(low>most)continue;for(int k=1;k<=most+1;k++){const int q=i-in*k;if(q<0||q>=nx||!g.at[j*nx+q].on||h-g.at[j*nx+q].h>.07f){edge=k;break;}}
   if(up+edge-1<=most)shoulder[o]=1;else if(low+edge-1<=most)shoulder[o]=2;}
  // Towards the rear pillar the window is lower than that, but it is the same shoulder: it goes on for up to 60 cm where the metal does.
  for(int k=int(.60f/g.cell+.5f);k>0;k--){static std::vector<int> more;more.clear();for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(shoulder[o]!=2)continue;for(int q:{o-1,o+1,o-nx,o+nx,o-nx-1,o-nx+1,o+nx-1,o+nx+1})if(shoulder[q]==1&&fabsf(g.at[q].h-g.at[o].h)<.06f){more.push_back(o);break;}}if(more.empty())break;for(int o:more)shoulder[o]=1;}
  for(int o=0;o<N;o++){if(shoulder[o]==2)shoulder[o]=0;if(shoulder[o]&&C[o]>-.004f)C[o]=-.004f;}}
 // A narrow rest cannot stand as tall as the coat it was part of: no higher than it is wide.
 for(int o=0;o<N;o++)Z[o]=g.at[o].on?std::min(C[o],g.at[o].e+.02f):-1;
 for(int k=0;k<(g.cell<.06f?3:2);k++){rank=Z;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;Z[o]=std::max(rank[o],std::max(std::max(rank[o-1],rank[o+1]),std::max(rank[o-nx],rank[o+nx])));}}
 for(int o=0;o<N;o++)if(C[o]>0){if(Z[o]<.034f&&C[o]<.12f&&g.at[o].e>.05f)C[o]=-.004f;else T[o]=std::min(T[o],.010f+(.62f+.53f*sat((Z[o]-.05f)/.05f))*std::max(0.f,Z[o]));}      // and a crumb is no hill
 if(was){const float more=.0004f+1.3f*std::max(0.f,base-was->base);for(int o=0;o<N;o++){C[o]=std::min(C[o],was->C[o]);if(C[o]>0)T[o]=std::min(T[o],was->T[o]+more);}}
 if(now){now->C=C;now->T=T;}
 // The new layer on top: islands first, then a closed coat in which the old steps show through, softer and softer.
 if(news>.0006f){if(young){for(int o=0;o<N;o++)K[o]-=line;metric(g,K);}else for(int o=0;o<N;o++)K[o]=std::min(3.f,E[o]);
  for(int o=0;o<N;o++){if(!g.at[o].on)continue;const float add=news*F[o]*M[o]*(young?.10f+1.05f*ease(K[o]*5.5f):1.f);if(K[o]>0){float old=0;if(C[o]>0){const float w=1-std::min(1.f,C[o]/(.02f+.46f*T[o]));old=T[o]*sqrtf(1-w*w);}T[o]=old+std::max(.0022f,add);C[o]=std::max(C[o],K[o]);}else if(C[o]>0)T[o]+=add*(young?1.f:.3f);}
  const int soft=int(std::min(6.f,news/.016f*(.04f/g.cell)));if(soft){for(int o=0;o<N;o++)Z[o]=g.at[o].h+T[o];
   for(int k=0;k<soft;k++){rank=Z;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(!g.at[o].on||C[o]<=0)continue;float sum=rank[o]*2,n=2;for(int q:{o-1,o+1,o-nx,o+nx})if(g.at[q].on&&C[q]>0&&fabsf(g.at[q].h-g.at[o].h)<.30f){sum+=rank[q];n++;}Z[o]=sum/n;}}
   for(int o=0;o<N;o++)if(g.at[o].on&&C[o]>0)T[o]=std::max(T[o]*.4f,Z[o]-g.at[o].h);}}
 // On the rear glass no tongue narrower than a hand; first, so that what it leaves on the rim counts as a piece of its own.
 if(T_glassrest>.5f&&T_carhold>.5f&&base>.02f&&news<.0006f){for(int o=0;o<N;o++)Z[o]=g.at[o].on?C[o]:-1;const int wide=std::max(1,int(.07f/g.cell+.5f));for(int k=0;k<wide;k++){rank=Z;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;Z[o]=std::max(rank[o],std::max(std::max(rank[o-1],rank[o+1]),std::max(rank[o-nx],rank[o+nx])));}}
  for(int o=0;o<N;o++){const auto& c=g.at[o];if(!c.on||C[o]<=0||c.w[3]<.6f)continue;if(Z[o]<.045f){C[o]=-.02f;D[o]=std::max(D[o],.60f);T[o]=std::min(T[o],.010f);}else T[o]=std::max(T[o],std::min(.030f,.006f+.45f*C[o]));}}
 // What is left of a coat in pieces smaller than two hands was a white patch with a cut edge (Snow1620 s96). The smaller a piece, the thinner and narrower it gets, and frost stays in its place.
 if(T_carhold>.5f&&base>.02f&&news<.0006f){static std::vector<int> piece,heap;piece.assign(N,0);int no=0;for(int from=0;from<N;from++){if(piece[from]||!g.at[from].on||C[from]<=0)continue;heap.clear();heap.push_back(from);piece[from]=++no;float deep=0;
   for(size_t k=0;k<heap.size();k++){const int o=heap[k];deep=std::max(deep,C[o]);for(int q:{o-1,o+1,o-nx,o+nx})if(q>=0&&q<N&&!piece[q]&&g.at[q].on&&C[q]>0&&fabsf(g.at[q].h-g.at[o].h)<.30f){piece[q]=no;heap.push_back(q);}}
   const float size=sqrtf(heap.size()*g.cell*g.cell/3.1416f);float stays=sat((size-.12f)/.14f);
   // Made thinner and narrower it was a flat white disc on the dark rear window, three of them a face (Snow1668 s28). On glass it is thick and wide, or it is gone and frost is left.
   if(T_glassrest>.5f){float pane=0,high=0;for(int o:heap){pane+=g.at[o].w[3];high+=T[o];}pane/=heap.size();high/=heap.size();if(pane>.35f){stays=size<.19f||deep<.055f||high<.014f?0.f:1.f;}else if(stays<.5f)stays=0;
    if(stays<=0){for(int o:heap){D[o]=std::max(D[o],.60f);C[o]=std::min(-.02f,-.02f-.5f*C[o]);T[o]=std::min(T[o],.010f);}continue;}}
   if(stays<1)for(int o:heap){D[o]=std::max(D[o],.55f+.25f*(1-stays));C[o]-=(1-stays)*(deep+.03f);T[o]*=.4f+.6f*stays;}}}
 if(off)for(int o=0;o<N;o++){const auto& c=g.at[o];const float y=g.y0+(o/nx)*g.cell;float no=0;for(int k=1;k<4;k++)if(share[k==3&&y<0?4:k]<0)no+=c.w[k];if(no>.45f){C[o]=std::min(C[o],-.08f);D[o]=U[o]=0;}}
 // Bare places take the height of what lies beside them: a corner between the two reads both, and a full coat's height made spikes of small rests.
 {static std::vector<unsigned char> set;set.resize(N);for(int o=0;o<N;o++)set[o]=C[o]>0;for(int pass=0;pass<3;pass++){static std::vector<unsigned char> was;was=set;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(was[o]||!g.at[o].on)continue;float sum=0,m=0;for(int q:{o-1,o+1,o-nx,o+nx,o-nx-1,o-nx+1,o+nx-1,o+nx+1})if(was[q]){sum+=T[q];m++;}if(m){T[o]=sum/m;set[o]=1;}}}
  for(int o=0;o<N;o++)if(!set[o])T[o]=std::min(T[o],.02f);}
 // Hollow light: how far a place lies under its surroundings, snow and all.
 for(int o=0;o<N;o++)Z[o]=g.at[o].h+(C[o]>0?T[o]:0);K=Z;
 for(int k=0;k<(g.cell<.06f?3:2);k++){rank=K;for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(!g.at[o].on)continue;float sum=rank[o],n=1;for(int q:{o-1,o+1,o-nx,o+nx,o-nx-1,o-nx+1,o+nx-1,o+nx+1})if(g.at[q].on&&fabsf(g.at[q].h-g.at[o].h)<.30f){sum+=rank[q];n++;}K[o]=sum/n;}}
 for(int o=0;o<N;o++){auto& c=field[o];if(!g.at[o].on){c.f=0;continue;}c.T=T[o];c.top=g.at[o].h+T[o];c.f=C[o];c.ao=std::max(-.5f,std::min(1.f,(K[o]-Z[o])*16));
  // Crumbs lie before a torn edge; a hot bonnet keeps a rim of slush.
  if(C[o]<0&&base>.02f){const float x=g.x0+(o%nx)*g.cell,y=g.y0+(o/nx)*g.cell,e=std::max(0.f,g.at[o].e);D[o]=std::max(D[o],(.13f*sat(.15f+1.3f*grit(x*3.1f+oy,y*3.1f+ox))+.62f*expf(-e/.035f)*sat(.35f+1.2f*grit(x*4.3f+ox,y*4.3f+oy)))*(1-.8f*p.heat*g.at[o].w[1]));}      // a film stays, and rests along the rim: no clean line
  const float crumbs=C[o]<0?expf(C[o]/(.045f+.06f*p.heat)):1;c.dust=std::max(std::max(D[o],U[o]),(.55f+.33f*(1-sat((T[o]-.012f)/.026f)))*crumbs)*sat(1.2f-1.2f*(1-loss[g.at[o].w[1]>.5f?1:0])*p.heat);}
 for(int o=0;o<N;o++)if(shoulder[o]){auto& c=field[o];c.f=std::min(c.f,-.075f);c.T=std::min(c.T,.010f);c.dust=std::min(c.dust,.45f);}      // new snow does not stay there either. Lower than the broken edge of Coat.h reaches (4 cm), or it grows back there as a pillow (Schafter)
 // The roof's snow lies one place further in and 40 cm higher. A corner of the metal between the two reads both: the bare one has to weigh more.
 for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(!shoulder[o])continue;float most=0;for(int q:{o-1,o+1,o-nx,o+nx,o-nx-1,o-nx+1,o+nx-1,o+nx+1})if(g.at[q].on&&!shoulder[q]&&g.at[q].h-g.at[o].h>.15f)most=std::max(most,field[q].f);if(most>0)field[o].f=std::min(field[o].f,-.075f-3*most);}
 // Outside the panels the values carry on, so that a corner of the mesh never reads nothing.
 for(int j=1;j+1<ny;j++)for(int i=1;i+1<nx;i++){const int o=j*nx+i;if(g.at[o].on)continue;Cell c;int n=0;c.f=0;for(int q:{o-1,o+1,o-nx,o+nx})if(g.at[q].on){const auto& k=field[q];c.T+=k.T;c.top+=k.top;c.f+=k.f;c.dust+=k.dust;c.ao+=k.ao;n++;}if(n){const float k=1.f/n;field[o]={c.T*k,c.top*k,c.f*k,c.dust*k,c.ao*k};}}
}
static Cell look(const Plan& g,float x,float y){
 const float u=std::min(g.nx-1.001f,std::max(0.f,(x-g.x0)/g.cell)),v=std::min(g.ny-1.001f,std::max(0.f,(y-g.y0)/g.cell));const int i=int(u),j=int(v);const float a=u-i,b=v-j;const Cell* q=&field[j*g.nx+i];const Cell* t=q+g.nx;Cell c;
 const float* s[4]={&q[0].T,&q[1].T,&t[0].T,&t[1].T};float* o=&c.T;for(int k=0;k<5;k++)o[k]=(s[0][k]*(1-a)+s[1][k]*a)*(1-b)+(s[2][k]*(1-a)+s[3][k]*a)*b;return c;
}
