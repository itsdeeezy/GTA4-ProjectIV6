// Winter along sea and river. The waterline of the whole city comes from shore.bin (makeShore.py: the game's collision cut at the height of the sea).
// Beach: a foot of frozen slush and snow from the first dry sand into the water, boulders with snow on them. Quay: a collar of ice at the waterline, frozen
// spray running up the wall, icicles under its upper edge; piles wear collars too. In front of both a band of pancake ice in its own slush, close at the
// shore, scattered further out, on the swell. Laid in the pieces, on the thread and with the shader of Frozen.h. Off: VIWinter.ini ShoreIce=0.
namespace Frozen {
static bool shoreIce(){static int is=-1;if(is<0){is=1;if(FILE* q=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,q)){int v=0;if(sscanf(l," ShoreIce = %d",&v)==1){is=v!=0;break;}}fclose(q);}}return is==1;}
static void beginSea(){
 if(!shoreIce())return;FILE* fp=open("shore.bin");if(!fp)return;char id[4];UINT n=0;if(fread(id,4,1,fp)!=1||memcmp(id,"IVS1",4)||fread(&n,4,1,fp)!=1||n>4000){fclose(fp);return;}
 struct E{unsigned short x,y;UINT at,len;};std::vector<E> e(n);n=UINT(fread(e.data(),sizeof(E),n,fp));fclose(fp);for(UINT k=0;k<n;k++){Body* b=new Body{};b->x0=-2319.75f+64*e[k].x;b->y0=-1199.75f+64*e[k].y;b->x1=b->x0+64;b->y1=b->y0+64;b->z=0;b->salt=true;b->per=1;b->from=e[k].at;b->len=e[k].len;bodies.push_back(b);}
 Log("shore ice: %u stretches of 64 m",n);
}
static void chartSea(Body& b){
 FILE* fp=open("shore.bin");std::vector<BYTE> q(b.len);const bool ok=fp&&!fseek(fp,b.from,SEEK_SET)&&fread(q.data(),1,b.len,fp)==b.len;if(fp)fclose(fp);if(!ok||b.len<8){b.ready=2;return;}
 unsigned short c[4];memcpy(c,q.data(),8);const BYTE* p=q.data()+8;b.w=b.h=65;b.shore.clear();b.land.clear();b.shore.reserve(65*65);b.land.reserve(65*65);
 for(int k=0;k<c[0];k++,p+=3){const int s=int((signed char)p[1]);b.shore.insert(b.shore.end(),p[0]+1,short(s*25/2));b.land.insert(b.land.end(),p[0]+1,p[2]);}
 b.shore.resize(65*65,-1600);b.land.resize(65*65,0);b.edge.clear();b.post.clear();
 for(int k=0;k<c[1];k++,p+=10){short v[4];memcpy(v,p,8);b.edge.push_back({v[0]*.01f+b.x0,v[1]*.01f+b.y0,v[2]*.01f+b.x0,v[3]*.01f+b.y0,p[8]*.05f,false});}
 for(int k=0;k<c[2];k++,p+=10){short v[5];memcpy(v,p,10);b.edge.push_back({v[0]*.01f+b.x0,v[1]*.01f+b.y0,v[2]*.01f+b.x0,v[3]*.01f+b.y0,v[4]*.01f,true});}
 for(int k=0;k<c[3];k++,p+=6){short v[2];memcpy(v,p,4);b.post.push_back({v[0]*.01f+b.x0,v[1]*.01f+b.y0,p[4]*.01f});}
 b.crust.clear();b.known.clear();
 if(FILE* g=open("ground.bin")){                             // the snow of the land: its bed (mm) and how much of the metre around has snow
  const int M=2,N=129+2*M,I0=int(lroundf((b.x0+2319.75f)*2))-M,J0=int(lroundf((b.y0+1199.75f)*2))-M;std::vector<short> z(size_t(N)*N,-32768);std::vector<BYTE> rest(size_t(N)*N,0);std::vector<unsigned short> r(289);
  for(int ty=J0>>4;ty<=(J0+N-1)>>4;ty++)for(int tx=I0>>4;tx<=(I0+N-1)>>4;tx++){const int id=Snow::Land::cell(tx,ty);if(id<0||!Snow::Land::where[id]||fseek(g,Snow::Land::where[id],SEEK_SET)||fread(r.data(),2,289,g)!=289)continue;const int low=int(Snow::Land::level[id]);
   for(int j=0;j<16;j++)for(int i=0;i<16;i++){const int a=tx*16+i-I0,c1=ty*16+j-J0;if(a<0||c1<0||a>=N||c1>=N)continue;const unsigned k=r[i+17*j];const int h=low+int(k>>4);if((k&15)&&h<300&&h>-50){z[a+c1*N]=short(h*10);rest[a+c1*N]=BYTE(k&15);}}}
  fclose(g);b.crust.assign(129*129,0);b.known.assign(129*129,0);b.rest.assign(129*129,0);
  for(int j=0;j<129;j++)for(int i=0;i<129;i++){float all=0,in=0,s=0,h=0,rs=0;for(int v=-2;v<3;v++)for(int u=-2;u<3;u++){const float d2=.25f*(u*u+v*v),w=std::max(0.f,1.2f-sqrtf(d2));const short k=z[i+M+u+(j+M+v)*N];all+=w;if(k==-32768)continue;in+=w;const float e=1/sq(d2+.06f);s+=e;h+=e*k;rs+=e*rest[i+M+u+(j+M+v)*N];}
   if(s>0){b.known[i+j*129]=BYTE(255*in/all);b.crust[i+j*129]=short(h/s);b.rest[i+j*129]=BYTE(std::min(255.f,16*rs/s));}}}
 b.most=16;InterlockedExchange(&b.ready,1);
}
static float crust(const Body& b,float x,float y,float& top,float* rest=nullptr){             // 0 no snow of the land near, .5 at its edge, 1 inside it
 if(b.known.empty())return 0;const float u=std::min(127.99f,std::max(0.f,(x-b.x0)*2)),v=std::min(127.99f,std::max(0.f,(y-b.y0)*2));const int i=int(u),j=int(v);const float w[4]={(1-u+i)*(1-v+j),(u-i)*(1-v+j),(1-u+i)*(v-j),(u-i)*(v-j)};const int k[4]={i+j*129,i+1+j*129,i+j*129+129,i+j*129+130};
 float m=0,s=0,z=0,q=0;for(int e=0;e<4;e++){m+=w[e]*b.known[k[e]];if(b.known[k[e]]){s+=w[e]+1e-4f;z+=(w[e]+1e-4f)*b.crust[k[e]];q+=(w[e]+1e-4f)*b.rest[k[e]];}}if(rest){const float r=s>0?q/s/16:0;*rest=.115f*std::max(r,std::min(6.4f,r*2.2f));}top=s>0?.001f*z/s:0;return m/255;}
static float land(const Body& b,float x,float y){const float u=std::min(63.99f,std::max(0.f,x-b.x0)),v=std::min(63.99f,std::max(0.f,y-b.y0));const int i=int(u),j=int(v);const BYTE* q=&b.land[i+j*65];return .04f*mix(mix(float(q[0]>>1),float(q[1]>>1),u-i),mix(float(q[65]>>1),float(q[66]>>1),u-i),v-j);}
static bool quay(const Body& b,float x,float y){const int i=std::min(64,std::max(0,int(x-b.x0+.5f))),j=std::min(64,std::max(0,int(y-b.y0+.5f)));return b.land[i+j*65]&1;}      // is the shore next to this a wall?
static P off(const Body& b,float x,float y){const float e=.7f;const P g={shore(b,x+e,y)-shore(b,x-e,y),shore(b,x,y+e)-shore(b,x,y-e),0};return g.len()>.05f?g.unit():P{1,0,0};}      // away from the shore
static float swept(float x,float y){return 3.5f+8.f*smooth(noise(x*.021f+11,y*.021f)*1.5f-.25f);}      // how far out the pancakes reach
constexpr float WIDE=32;
struct Coast{Job& J;const Body& b;float x0,y0,step;std::vector<P> rock;
 UINT add(P p,P n,float side,float s,float w,float g,float wet=0,int cx=-32768,int cy=1000){V q;q.p={p.x-x0,p.y-y0,p.z};q.n=Bench::way(n,side);q.m=D3DCOLOR_ARGB(int(255*(1-sat(wet))),int(255*sat(s)),int(255*sat(w)),int(255*sat(g)));q.c[0]=short(cx);q.c[1]=short(cy);J.v.push_back(q);return UINT(J.v.size()-1);}
 void tri(UINT a,UINT c,UINT d){if(a!=c&&c!=d&&a!=d){J.t.push_back(a);J.t.push_back(c);J.t.push_back(d);}}
 float width(float x,float y){return .45f+1.7f*noise(x*.09f+3,y*.09f)+.55f*(noise(x*.62f,y*.62f+5)-.5f)+.22f*(noise(x*2.1f+9,y*2.1f)-.5f);}      // of the foot on a beach
 float lies(float x,float y){float top;return smooth(crust(b,x,y,top)*5);}
 float some(){return std::min(1.f,J.deep/.07f);}
 // Surface of the foot: snow over the sand, a ridge of frozen slush where the waves throw it, flat where it swims.
 float foot(float x,float y,float a,float w,float& ridge){
  const float g=land(b,x,y),r1=noise(x*.48f+20,y*.48f);float t;ridge=smooth((a+1.5f)*.9f)*(1-smooth((a-w*.55f)*1.6f));const float lump=Snow::rubble(x*2.3f,y*2.3f,t);
  float top,rest;const float m=quay(b,x,y)?0:crust(b,x,y,top,&rest),near1=smooth(m*3.4f)*(1-smooth((g-.38f)*7))*(1-smooth((top-.60f)*4));if(near1>0)ridge*=1-near1;
  const float own=std::max(g,.045f)+mix(.095f,-.06f,smooth((g-.35f)*7))+ridge*(.04f+.24f*sq(r1)+.11f*lump*(.4f+r1))+(a>0?.025f:0)+.03f*(noise(x*1.3f,y*1.3f)-.5f);
  // The snow of the land ends on the half metres of its survey: the foot runs up over that edge and dives below the snow behind it.
  return near1>0?mix(own,top+Snow::blanket(x,y,J.deep,rest,.2f)+mix(.040f,-.12f,smooth((m-.72f)*4.2f)),near1):own;}
 void beach(){
  const int n=int(WIDE/step);std::vector<float> f1(size_t(n+1)*(n+1)),h(f1.size()),r(f1.size());std::vector<int> id(f1.size(),-1);bool any=false;
  for(int j=0;j<=n;j++)for(int i=0;i<=n;i++){const float x=x0+i*step,y=y0+j*step,a=shore(b,x,y);const int k=i+j*(n+1);if(a>4||a<-15.5f){f1[k]=9;continue;}const float g=land(b,x,y),w=width(x,y);
   float v=a-w;if(a<.6f)v=std::max(v,g-.68f);if(a>1.3f&&g>.10f)v=std::max(v,g);{float top;const float m=crust(b,x,y,top);if(m>.02f&&top<.70f&&v<.4f&&a>-7)v=m>.91f?std::max(v,(m-.91f)*4):std::min(v,(fabsf(m-.48f)-.43f)*1.6f+std::max(0.f,v)*2.4f);}
   if(quay(b,x,y)||(a<-3&&g<.02f))v=std::max(v,.3f);      // none under a deck, none along a wall, none where the height of the land is not known
   if(v<step)for(auto& q:b.post)if(sq(q.x-x)+sq(q.y-y)<sq(q.z+1.6f)){float low=9;for(int e=0;e<8;e++)low=std::min(low,shore(b,q.x+1.6f*cosf(e*.7854f),q.y+1.6f*sinf(e*.7854f)));if(low>-.6f)v=std::max(v,.3f);}      // a pile is no beach
   f1[k]=v;if(v<step*1.5f){h[k]=foot(x,y,a,w,r[k]);any|=v<0;}}
  if(!any)return;
  auto node=[&](int i,int j){const int k=i+j*(n+1);if(id[k]<0){const float x=x0+i*step,y=y0+j*step,e=std::max(.12f,step*.5f),a=shore(b,x,y);float q;const float hx=foot(x+e,y,shore(b,x+e,y),width(x+e,y),q),hy=foot(x,y+e,shore(b,x,y+e),width(x,y+e),q);
    const float sn=smooth((noise(x*.55f+31,y*.55f)-.22f)*3.4f)*(1-.25f*r[k])*(a>0?.9f:1);id[k]=int(add({x,y,h[k]},P{h[k]-hx,h[k]-hy,e}.unit(),0,std::max(sn,std::max(smooth(-a*.9f-.2f),std::max(smooth((land(b,x,y)-.03f)*7),lies(x,y))))*some()*.80f+.20f*some(),1,smooth(r[k]*1.3f)*.8f));}return UINT(id[k]);};
  auto between1=[&](int i,int j,int u,int v,UINT& low){                     // where the edge of the foot crosses a side of the grid
   if(u<i||v<j){std::swap(i,u);std::swap(j,v);}const float a=f1[i+j*(n+1)],c=f1[u+v*(n+1)],t=std::min(.97f,std::max(.03f,a/(a-c)));const float x=x0+(i+(u-i)*t)*step,y=y0+(j+(v-j)*t)*step;float q;const float a1=shore(b,x,y),w=width(x,y),z=foot(x,y,a1,w,q);const P o=off(b,x,y);const float px=x+.10f*(noise(x*5,y*5)-.5f),py=y+.10f*(noise(x*5+7,y*5)-.5f);
   const bool wet=a1>-.2f;low=add({px+o.x*.02f,py+o.y*.02f,wet?-.10f:z-.16f},o,1,0,.35f,0,.45f);add({px,py,z-.02f},o,1,0,.95f,0,.05f);return add({px,py,z-.015f},P{o.x*.5f,o.y*.5f,1}.unit(),0,.1f,.9f,.5f,.35f);};
  for(int j=0;j<n;j++)for(int i=0;i<n;i++){const int ci[4]={i,i+1,i+1,i},cj[4]={j,j,j+1,j+1};int in=0;for(int k=0;k<4;k++)in+=f1[ci[k]+cj[k]*(n+1)]<0;if(!in)continue;if(in==4){const UINT k[4]={node(i,j),node(i+1,j),node(i+1,j+1),node(i,j+1)};tri(k[0],k[1],k[2]);tri(k[0],k[2],k[3]);continue;}
   UINT q[8],low[8];bool cutAt[8];int m=0;for(int k=0;k<4;k++){const int o=(k+1)%4;const bool a=f1[ci[k]+cj[k]*(n+1)]<0,c=f1[ci[o]+cj[o]*(n+1)]<0;if(a){q[m]=node(ci[k],cj[k]);cutAt[m++]=false;}if(a!=c){q[m]=between1(ci[k],cj[k],ci[o],cj[o],low[m]);cutAt[m++]=true;}}
   for(int k=2;k<m;k++)tri(q[0],q[k-1],q[k]);for(int k=0;k<m;k++){const int o=(k+1)%m;if(cutAt[k]&&cutAt[o]){tri(low[k]+1,low[k],low[o]+1);tri(low[o]+1,low[k],low[o]);}}}
 }
 // Ice on something that stands in the water, from station to station. Spray freezes thickest just above the waves and thins out upward: a belt, out of
 // it tongues of every height where water ran back down, some no wider than a hand's edge, bare wall between them, some metres with nothing at all.
 // The tongues hang on points of the plan, so they agree where two walls meet and close round a pile. Below them a shelf at the waterline.
 struct Rib{P p,o;float s;};      // s = how sure ice is here whatever the place says: corners and piles
 void collar(const std::vector<Rib>& R,float thick,float tall){
  constexpr float C=.46f;const int rows=J.lv==0?9:J.lv==1?5:3,n=int(R.size());struct Stand{float gate,top,z1,w,n2,n3,n4;bool on;};std::vector<Stand> S(n);std::vector<P> at(size_t(n)*(rows+1));std::vector<float> T(at.size());
  for(int k=0;k<n;k++){const float x=R[k].p.x,y=R[k].p.y;Stand& s=S[k];const float n1=noise(x*.33f+y*.21f+3,y*.35f-x*.2f);s.n2=noise(x*1.45f+y*.9f,y*1.45f-x*.9f+9);s.n3=noise(x*4.9f+y*2.7f+5,y*4.9f-x*2.7f);s.n4=noise(x*10.f+y*6,y*10.f-x*6+2);
   const float g=s.gate=sat(smooth((noise(x*.17f+40,y*.17f+7)-.27f)*4.2f)*(1-R[k].s)+R[k].s);s.w=thick*(.35f+1.15f*n1)*(.60f+.8f*s.n2)*smooth(g*1.6f-.1f);s.z1=(.09f+.13f*s.n2)*std::min(1.f,thick*3.4f)*std::min(1.f,g*2);
   const float belt=(.14f+.42f*n1)*(.35f+1.2f*s.n2)*(.80f+.4f*s.n3)*std::min(1.f,tall*1.5f)*g,deep=thick*(.16f+.55f*n1*s.n2)*g;struct{float q,h,t,r;}l[9];int m=0;const float bent=.07f*(noise(x*2.3f+11,y*2.3f)-.5f);s.top=belt;
   const int ci=down(x/C),cj=down(y/C);for(int v=-1;v<2;v++)for(int u=-1;u<2;u++){const int a=ci+u,c=cj+v;if(cellular(a,c,90)>.16f+.74f*g)continue;const bool thin=cellular(a,c,91)<.42f;const float r=cellular(a,c,92),r2=cellular(a,c,93);
     const P d={x+bent-(a+.1f+.8f*cellular(a,c,94))*C,y-bent-(c+.1f+.8f*cellular(a,c,95))*C,0};const float w=thin?.07f+.06f*r2:.24f+.26f*r2,q=(d.x*d.x+d.y*d.y)/(w*w);if(q>=1)continue;const float up1=thin?.30f+.70f*r:.22f+.60f*r*r;l[m++]={1-q,tall*up1*(.45f+.55f*g)*powf(1-q,thin?.24f:.42f)*(.90f+.2f*s.n3),(thin?.040f:.05f+.11f*r2)*std::min(1.f,thick*4)*(.6f+.4f*g),r};s.top=std::max(s.top,l[m-1].h);}
   s.on=s.top>.03f;for(int r=0;r<=rows;r++){const float f1=r/float(rows),z=s.on?s.top*f1*(.72f+.28f*f1):.02f;float sum=z<belt?sq(deep*powf(1-z/belt,1.2f)):0;for(int e=0;e<m;e++)if(z<l[e].h){const float v=z/l[e].h;sum+=sq(l[e].t*sqrtf(l[e].q)*powf(1-v,.6f)*(1+.30f*sinf(v*(5+9*l[e].r)+l[e].r*40)*(1-v)));}
     const float o=s.on?sqrtf(sum)+.012f*s.n4*(1-f1)*std::min(1.f,s.top*4):0;const float knob=1+.75f*(noise(x*5.1f+z*2.f,y*5.1f+z*6.3f)-.5f)+.45f*(noise(x*11.f-z*5,y*11.f+z*13.f)-.5f);const float o1=o*knob;T[k*(rows+1)+r]=r==rows?0:o1;at[k*(rows+1)+r]=R[k].p+R[k].o*(.004f+(r==rows?0:o1))+P{0,0,z};}}
  std::vector<UINT> was;float gone=R[0].p.x*R[0].o.y-R[0].p.y*R[0].o.x;
  for(int k=0;k<n;k++){const Rib& q=R[k];if(k)gone+=(q.p-R[k-1].p).len();const float lap=gone/11.8f-floorf(gone/11.8f);const int along=-32765+int(11.8f*128*(lap<.5f?lap:1-lap));const Stand& s=S[k];const int a=k?k-1:0,c=k+1<n?k+1:k,N1=rows+1;std::vector<UINT> id;
   auto put=[&](float o,float z,P nn,float side,float snow,float white,float wet){id.push_back(add(q.p+q.o*o+P{0,0,z},nn,side,snow,white,0,wet,side>.9f?along:-32768));};
   for(int r=rows;r>=0;r--){const P across=at[c*N1+r]-at[a*N1+r],up1=at[k*N1+std::min(rows,r+1)]-at[k*N1+std::max(0,r-1)];P nn=across.cross(up1);nn=nn.len()>1e-7f?nn.unit():q.o;if(nn.dot(q.o)<0)nn=nn*-1.f;const float th=T[k*N1+r];
    id.push_back(add(at[k*N1+r],(nn+q.o*.15f).unit(),.95f,0,.34f+.60f*sat(th*11)+.22f*(s.n4-.4f),0,0,along,int(1000*sat(th/.020f))));}
   const float sn=smooth((s.n2-.30f)*3)*some(),w=s.w,z1=s.z1,in=std::min(w*.6f,T[k*N1]*.7f);put(in,z1+.012f,{0,0,1},0,sn,.9f,0);put(std::max(in,w*.62f),z1-.015f+.03f*s.n3*std::min(1.f,w*8),P{q.o.x*.3f,q.o.y*.3f,1}.unit(),0,sn*.9f,.9f,.05f);put(w*.94f,z1*.62f,P{q.o.x,q.o.y,.9f}.unit(),0,.05f,.95f,.3f);
   put(w*.94f,z1*.62f,P{q.o.x,q.o.y,.3f}.unit(),.95f,0,.80f,.05f);put(w+.02f*s.n4*std::min(1.f,w*8),.02f,q.o,.95f,0,.50f,.30f);if(J.lv<2)put(w*.8f,-.12f,q.o,.95f,0,.1f,.8f);
   const bool shelf=w>.035f;if(k){const bool up1=s.on||S[k-1].on,lip=shelf||S[k-1].w>.035f;for(size_t r=0;r+1<id.size();r++){const bool wall=int(r)<rows;if(int(r)==rows||int(r)==rows+3||(wall?!up1:!lip))continue;tri(was[r],was[r+1],id[r]);tri(id[r],was[r+1],id[r+1]);}}
   was.swap(id);}
 }
 void quays(){
  const float X1=x0+WIDE,Y1=y0+WIDE,pace=J.lv==0?.075f:J.lv==1?.22f:.9f;
  for(auto& e:b.edge){const P p={e.x0,e.y0,0},q={e.x1,e.y1,0},m=(p+q)*.5f;if(m.x<x0||m.x>=X1||m.y<y0||m.y>=Y1)continue;const P d=q-p;const float L=d.len();if(L<.05f)continue;const P u=d*(1/L),face={-u.y,u.x,0};
   if(!e.top){const float tall=std::min(1.05f,e.z*.42f);if(tall<.12f)continue;const int n=std::max(1,int(L/pace+.5f));std::vector<Rib> R;for(int k=0;k<=n;k++){const P s=p+d*(k/float(n));P o=face;if(k==0||k==n){o=off(b,s.x+face.x*.3f,s.y+face.y*.3f);const float c=o.dot(face);o=c>.35f?o*(1/std::max(.6f,c)):face;}const float turned=1-std::min(1.f,o.dot(face));R.push_back({s,o,k==0||k==n?sat(turned*5):0});}
    for(int side=0;side<2;side++){const float c=side?R.back().s:R[0].s;if(c>.05f)for(int k=0;k<=n;k++){const float d=(side?n-k:k)*L/n;R[k].s=std::max(R[k].s,c*.8f*sat(1-d*1.4f));}}
    collar(R,.36f,tall);continue;}
   // Under the upper edge: a bead of ice, and icicles where the water came down
   const float s0=p.x*u.x+p.y*u.y;if(J.lv<2||e.z>.8f){const int n=std::max(1,int(L/(J.lv==0?.22f:J.lv==1?.6f:1.6f)+.5f));std::vector<UINT> was;for(int k=0;k<=n;k++){const P s=p+d*(k/float(n));const float c=smooth((noise(s.x*.42f+60,s.y*.42f)-.30f)*3.2f),n3=noise(s.x*3.7f,s.y*3.7f+8);const float drop1=.03f+.16f*c*n3;
      const P o=P{face.x,face.y,.2f}.unit();std::vector<UINT> r={add(s+face*-.05f+P{0,0,e.z+.03f},{0,0,1},.95f,0,.9f,0),add(s+face*(.02f+.05f*c*n3)+P{0,0,e.z+.012f},P{face.x*.5f,face.y*.5f,1}.unit(),.95f,0,.95f,0),add(s+face*(.012f+.05f*c*n3)+P{0,0,e.z-drop1*.6f},o,.95f,0,.8f,0),add(s+face*-.02f+P{0,0,e.z-drop1-.02f},o,.95f,0,.5f,0)};
      if(!was.empty())for(int z=0;z<3;z++){tri(was[z],was[z+1],r[z]);tri(r[z],was[z+1],r[z+1]);}was.swap(r);}}
   if(J.lv<2){const float gap=J.lv?.21f:.105f;for(int k=int(ceilf(s0/gap));k*gap<s0+L;k++){const float t=k*gap-s0,r=cellular(k,int(e.z*20)+int(p.x+p.y),70);const P s=p+u*(t+.05f*(r-.5f));const float c=smooth((noise(s.x*.42f+60,s.y*.42f)-.34f)*3.2f);if(cellular(k,int(p.x*3),71)>.25f+.65f*c)continue;
      const float len=std::min(e.z*.5f,(.07f+.62f*r*r*r+.16f*cellular(k,int(p.y*3),72))*(.35f+.9f*c)),rad=(.010f+.034f*len)*(J.lv?1.5f:1);const int sides=J.lv?3:5,rows=J.lv?1:3;const P at=s+face*(.022f+.04f*c*noise(s.x*3.7f,s.y*3.7f+8));const P sway={.05f*len*(cellular(k,1,73)-.5f),.05f*len*(cellular(k,2,73)-.5f),0};
      const float white=.25f+.6f*cellular(k,3,74);UINT was=0;for(int y=0;y<rows;y++){const float v=y/float(rows),g=y?(1-v)*(1+.18f*(cellular(k,y,75)-.5f)):1.35f;const UINT o=UINT(J.v.size());for(int z=0;z<sides;z++){const float a=6.2832f*z/sides+r*6;const P n={cosf(a),sinf(a),.1f};add(at+P{n.x*rad*g+sway.x*v,n.y*rad*g+sway.y*v,e.z-.02f-drop0(c)-len*v},n.unit(),.93f,0,y?white:.8f,0);}
       if(y)for(int z=0;z<sides;z++){const int z1=(z+1)%sides;tri(was+z,o+z,was+z1);tri(was+z1,o+z,o+z1);}was=o;}
      const UINT tip=add(at+sway+P{0,0,e.z-.02f-drop0(c)-len},{0,0,-1},.93f,0,white*.6f,0);for(int z=0;z<sides;z++)tri(was+z,tip,was+(z+1)%sides);}}}
  if(J.lv<2)for(auto& q:b.post){if(q.x<x0||q.x>=X1||q.y<y0||q.y>=Y1)continue;const int n=J.lv?9:20;std::vector<Rib> R;for(int k=0;k<=n;k++){const float a=6.2832f*(k%n)/n;const P o={cosf(a),sinf(a),0};R.push_back({P{q.x,q.y,0}+o*(q.z-.01f),o,.35f+.6f*hash(UINT(int(q.x*10))*7919u^UINT(int(q.y*10)))});}std::reverse(R.begin(),R.end());collar(R,.17f,.80f);}
 }
 static float drop0(float c){return .02f*c;}
 // A boulder: rough all over, wet and dark at the foot, snow where it faces the sky.
 void boulders(){
  constexpr float C=1.9f;for(int j=down((y0-3)/C);j<=down((y0+WIDE+3)/C);j++)for(int i=down((x0-3)/C);i<=down((x0+WIDE+3)/C);i++){const P c=centre(i,j,C);const float a=shore(b,c.x,c.y);if(a<-2.2f||a>4.6f)continue;const float bed=noise(c.x*.055f+70,c.y*.055f);if(cellular(i,j,80)>.85f*smooth((bed-.40f)*4)*(1-.6f*smooth((a-1)*.5f)))continue;
   const float g=land(b,c.x,c.y);if(quay(b,c.x,c.y)||g>.6f||(a>1&&g>.05f))continue;const float r=.22f+.62f*sq(cellular(i,j,81));rock.push_back({c.x,c.y,r});
   if(c.x<x0||c.x>=x0+WIDE||c.y<y0||c.y>=y0+WIDE||(J.lv==2&&r<.4f))continue;
   const int M=J.lv==0?(rxNow?19:14):J.lv==1?9:6,rows=J.lv==0?(rxNow?9:6):J.lv==1?4:3;const float tall=r*(.62f+.5f*cellular(i,j,82)),sink=a>0?.22f:.10f,wide=.75f+.5f*cellular(i,j,83),yaw=6.28f*cellular(i,j,84),cs=cosf(yaw),sn=sinf(yaw),tone=cellular(i,j,85);
   auto at=[&](float t,float v){const P d={cosf(t),sinf(t),0};const float s=sinf(v*1.5708f),q=cosf(v*1.5708f);const float k=.80f+.42f*noise(d.x*1.7f*q+i*3.1f+9,d.y*1.7f*q+s*1.9f+j*2.7f)+.16f*noise(d.x*4.3f*q+j,d.y*4.3f*q+s*4+i);P p={d.x*q*r*k*wide,d.y*q*r*k/wide,s*tall*k};return P{p.x*cs-p.y*sn,p.x*sn+p.y*cs,p.z};};
   std::vector<UINT> was;for(int y=0;y<=rows;y++){std::vector<UINT> k;const float v=y==rows?1:powf(y/float(rows),.85f)*.98f-.0f;for(int z=0;z<(y==rows?1:M);z++){const float t=6.2832f*(z+.5f*(y&1))/M;const P p=at(t,v),n=(at(t+.15f,v)-at(t-.15f,v)).cross(at(t,std::min(1.f,v+.1f))-at(t,std::max(0.f,v-.1f)));P N=n.len()>1e-6f?n.unit():P{0,0,1};if(N.z<-.1f||y==rows)N={0,0,1};
     const float s=smooth((N.z-.55f+.22f*(noise(p.x*4+i,p.y*4+j)-.5f))*6)*smooth((p.z-.10f)*9)*some(),up1=s*std::min(.09f,J.deep*.8f);k.push_back(add({c.x+p.x,c.y+p.y,g-sink*(y?0:1)+p.z*(y?1.f:0)+up1},N,.5f,s,.25f+.55f*tone,0,p.z<.12f?.8f:0));}
    if(!was.empty()){if(y==rows)for(int z=0;z<M;z++)tri(was[z],was[(z+1)%M],k[0]);else for(int z=0;z<M;z++){const int z1=(z+1)%M;if(y&1){tri(was[z],was[z1],k[z]);tri(was[z1],k[z1],k[z]);}else{tri(was[z],k[z1],k[z]);tri(was[z],was[z1],k[z1]);}}}was.swap(k);}
   if(a>.2f)cake({c.x,c.y,0},[&](float t){return (r*1.12f+.10f)*(1+.35f*(noise(cosf(t)*1.6f+i,sinf(t)*1.6f+j)-.4f));},UINT(i*31+j),false,.6f);}
 }
 // One pancake: round from rubbing against the others, its rim thrown up by them.
 template<class R> void cake(P c,R radius,UINT id,bool swims,float cover){
  const int cx=swims?int((c.x-x0)*800):-32768,cy=swims?int((c.y-y0)*800):1000;const float mid=radius(id*.37f);const int M=J.lv==0?(mid<.24f?8:13):J.lv==1?8:6;const float s=(.16f+.84f*cover)*some(),w=.80f+.20f*hash(id+1),lift=(.028f+.030f*hash(id+2))*std::min(1.f,mid*2.6f+.25f),h0=.045f+.02f*hash(id+3),turn=6.28f*hash(id+4);const P tilt={.05f*(hash(id+5)-.5f),.05f*(hash(id+6)-.5f),0};
  auto rise=[&](P p){return p.x*tilt.x+p.y*tilt.y;};const UINT hub=add({c.x,c.y,h0+.012f*s},{0,0,1},0,s,w*.8f,.35f,0,cx,cy);const int rows=J.lv==0?4:J.lv==1?3:1;const UINT o=UINT(J.v.size());
  for(int k=0;k<M;k++){const float t=turn+6.2832f*k/M,r=radius(t)*(1+.05f*(hash(id*7+k)-.5f)),l=lift*(.55f+.9f*hash(id*13+k));const P d={cosf(t),sinf(t),0};auto put=[&](float q,float z,P n,float side,float s1,float w1,float g1,float wet){const P p=d*(r*q);add({c.x+p.x,c.y+p.y,z+rise(p)},n.unit(),side,s1,w1,g1,wet,cx,cy);};
   if(J.lv==0){put(.77f,h0+l*.60f,{-d.x*.55f,-d.y*.55f,1},0,s*.75f,1,.7f,0);put(.91f,h0+l,{d.x*.1f,d.y*.1f,1},0,s*.6f+.34f,1,.8f,0);put(1,h0*.55f,{d.x*1.3f,d.y*1.3f,1},0,0,.95f,.5f,.35f);put(.97f,-.07f,d,1,0,.4f,0,.6f);}
   else if(J.lv==1){put(.80f,h0+l*.9f,{-d.x*.25f,-d.y*.25f,1},0,s*.8f,1,.6f,0);put(1,h0*.6f,{d.x,d.y,1},0,.05f,.95f,.5f,.3f);put(.98f,-.05f,d,1,0,.4f,0,.6f);}
   else put(.97f,h0+l*.5f,{d.x*.15f,d.y*.15f,1},0,s*.6f,.9f,.5f,.1f);}
  for(int k=0;k<M;k++){const int z=(k+1)%M;tri(hub,o+k*rows,o+z*rows);for(int y=0;y+1<rows;y++){tri(o+k*rows+y,o+k*rows+y+1,o+z*rows+y);tri(o+z*rows+y,o+k*rows+y+1,o+z*rows+y+1);}}
 }
 void cakes(){
  constexpr float C=1.12f;for(int j=down(y0/C)-1;j<=down((y0+WIDE)/C)+1;j++)for(int i=down(x0/C)-1;i<=down((x0+WIDE)/C)+1;i++){const P c=centre(i,j,C);if(c.x<x0||c.x>=x0+WIDE||c.y<y0||c.y>=y0+WIDE)continue;const float a=shore(b,c.x,c.y);if(a<.25f||a>13)continue;
   const float far1=swept(c.x,c.y);if(cellular(i,j,60)>.97f-.95f*smooth((a-far1*.45f)/(far1*.6f)))continue;const float g=land(b,c.x,c.y);if(a>1&&g>.05f&&g<.8f)continue;const float room=a-(quay(b,c.x,c.y)?.34f:width(c.x,c.y))+.10f;if(room<.17f)continue;bool hit=false;for(auto& q:rock)hit|=sq(q.x-c.x)+sq(q.y-c.y)<sq(q.z+.45f);for(auto& q:b.post)hit|=sq(q.x-c.x)+sq(q.y-c.y)<sq(q.z+.5f);if(hit)continue;
   P to[24];float half1[24];int m=0;for(int v=-2;v<3;v++)for(int u=-2;u<3;u++)if(u||v){const P d=centre(i+u,j+v,C)-c;const float l=d.len();to[m]=d*(1/l);half1[m++]=2/l;}
   auto whole=[&](float t){const P d={cosf(t),sinf(t),0};float s=powf(1/.68f,8);for(int k=0;k<m;k++){const float q=d.dot(to[k])*half1[k];if(q>.6f){const float q2=q*q,q4=q2*q2;s+=q4*q4;}}return std::min(room,.94f*powf(s,-.125f));};
   const UINT id=UINT(i)*7919u^UINT(j)*104729u;const float cover=sat(cellular(i,j,62)*1.5f-.35f);
   if(cellular(i,j,61)<.30f&&J.lv<2){const float r=whole(1)*.5f+whole(4)*.5f,k0=6.28f*cellular(i,j,63);const int k=3+int(2.99f*cellular(i,j,64));for(int z=0;z<k;z++){const float t=k0+6.2832f*z/k,R1=r*(k>4?.36f:.42f)*(.75f+.35f*hash(id+z*5));cake({c.x+cosf(t)*r*.60f,c.y+sinf(t)*r*.60f,0},[&](float q){return R1*(1+.12f*(noise(cosf(q)*2+z,sinf(q)*2+i)-.5f));},id+z*977u,true,cover*.6f);}}
   else cake(c,whole,id,true,cover);}
 }
 // Between them grease ice and slush: thin, grey, ragged where it ends.
 void slush(){
  const float s=J.lv<1?std::max(.5f,step):J.lv==1?1:2;const int n=int(WIDE/s);std::vector<int> id(size_t(n+1)*(n+1),-1);auto thick=[&](float x,float y,float a){return sat(.86f-.80f*(a-.4f)/(.72f*swept(x,y))+.30f*(noise(x*.35f+4,y*.35f)-.5f));};
  auto node=[&](int i,int j){int& k=id[i+j*(n+1)];if(k<0){const float x=x0+i*s,y=y0+j*s;k=int(add({x,y,rxNow?.014f:.007f},{0,0,1},0,0,.35f,.85f,.1f,-32767,int(1000*std::min(.93f,thick(x,y,shore(b,x,y))))));}return UINT(k);};
  for(int j=0;j<n;j++)for(int i=0;i<n;i++){const float x=x0+(i+.5f)*s,y=y0+(j+.5f)*s,a=shore(b,x,y);if(a<-.3f-s*.5f||a>13||thick(x,y,a)<.03f)continue;const UINT k[4]={node(i,j),node(i+1,j),node(i,j+1),node(i+1,j+1)};for(int q:{0,1,2,2,1,3})J.t.push_back(k[q]);}
 }
};
static void coast(Job& J){
 const Body& b=*bodies[J.body];J.v.clear();J.t.clear();Coast c{J,b,b.x0+J.x*WIDE,b.y0+J.y*WIDE,(J.lv==0?.25f:J.lv==1?.5f:1.f)*(rxNow?2:1)};J.at={c.x0,c.y0,0};
 bool near1=false;for(float y=0;y<=WIDE&&!near1;y+=4)for(float x=0;x<=WIDE&&!near1;x+=4){const float a=shore(b,c.x0+x,c.y0+y);near1=a>-15&&a<15.5f;}if(!near1)return;
 c.boulders();c.beach();c.quays();c.cakes();c.slush();
}
}
