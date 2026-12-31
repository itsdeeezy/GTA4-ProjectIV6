// Winter water. Ponds, pools and fountains freeze: a real sheet with thickness over the game's own water, which stays where it is. From the
// shore inwards: a ragged ring of slush frozen again, white ice with blown snow on it, then clear black ice with cracks that go down into it.
// Big ponds stay open in the middle: there the sheet breaks into plates, and floes swim in the dark water. Nothing to stand on: the ice is thin.
// Built once per 16 m of water on a thread of its own (three levels of detail), then only drawn. No water near = one look at a short list.
// Loose plates ride on a low swell and drift by a hand's breadth; what breaks and swims free is in Floes.h.
namespace Frozen {
using Snow::noise;using Snow::smooth;using Snow::mix;using Snow::down;using Snow::sq;
static float SIDE=16;static bool rxNow=false;constexpr float FARTHEST=260;      // Remix: every piece is a draw for its one busy thread, so there they are 32 m wide
struct Body{float x0,y0,x1,y1,z;int w=0,h=0;std::vector<short> shore,crust;std::vector<BYTE> known,rest;float most=0,open=1e9f;bool fountain=false;std::vector<Snow::Waters::Sheet> part;volatile LONG ready=0;bool salt=false;int per=2;UINT from=0,len=0;std::vector<BYTE> land;struct Edge{float x0,y0,x1,y1,z;bool top;};std::vector<Edge> edge;std::vector<P> post;};      // shore = cm from the shore, minus on land, every half metre
struct V{P p;DWORD n,m;short c[2]={-32768,1000};};                                   // n = normal, a = 0 top .. 1 side of a plate; m = snow, white ice, slush, a = 1 dry .. 0 wet and dark; c = middle of a loose plate in 1/800 m, or -32768 and how far the ice has frozen again (1000 = whole)
// A round spot where something went through: open for OPEN seconds, then it freezes over from the rim in HEAL seconds. kind 0 one more step, 1 the first, 2 car, 3 explosion.
struct Hole{float x,y,r,born,drawn;UINT seed;BYTE kind;int body;};static std::vector<Hole> holes;static std::vector<Record> splashes;constexpr float C2=.54f,OPEN=75,HEAL=300;
struct Tile{int body,x,y,lv;UINT seen=0;P at;remixapi_MeshHandle h=nullptr,edge=nullptr,loose[2]={};bool urgent=false;UINT wish=0;UINT nv=0,nt=0;IDirect3DVertexBuffer9* vb=nullptr;IDirect3DIndexBuffer9* ib=nullptr;bool built=false;};
static std::vector<Body*> bodies;static std::vector<Tile> tiles;static float wide(const Body& b){return b.salt?32.f:SIDE;}      // a piece of shore is always 32 m wide: it is long, so there are many
struct Skin{std::vector<remixapi_HardcodedVertex> v;std::vector<UINT> t;};      // Remix: 0 black ice, 1 white ice and the sides of plates, 2 snow, 3 stones and reeds; with a mask: 4 white ice, 5 the last of the snow
// skin 6.. and 12..: the loose plates in two groups that ride the swell
struct Job{int body,x,y,lv;float deep;P at;std::vector<V> v;std::vector<UINT> t;Skin skin[18];std::vector<int> seat[18];std::vector<Hole> holes;float now=0;UINT wish=0;bool shards=false;};static Job job;static volatile LONG state=0;static HANDLE bell=nullptr;static bool begun=false;
static void (*laid)(Tile&)=nullptr;                       // the lab looks at what Remix would get
static double drawMs=0,buildMs=0,upMost=0;static int draws=0,frames=0,built=0;
static float cellular(int i,int j,int s){return hash(UINT(i)*73856093u^UINT(j)*19349663u^UINT(s)*83492791u);}
// --- the shape of a body of water, from the survey of its bed
static void chart(Body& b){
 FILE* fp=open("ground.bin");if(!fp){b.ready=2;return;}
 b.w=int((b.x1-b.x0)*2)+1;b.h=int((b.y1-b.y0)*2)+1;const int w=b.w,h=b.h;std::vector<short> z(size_t(w)*h,-32768);std::vector<unsigned short> q(289);
 const int I0=int(lroundf((b.x0+2319.75f)*2)),J0=int(lroundf((b.y0+1199.75f)*2));
 for(int ty=J0>>4;ty<=(J0+h-1)>>4;ty++)for(int tx=I0>>4;tx<=(I0+w-1)>>4;tx++){
  const int id=Snow::Land::cell(tx,ty);if(id<0||!Snow::Land::where[id]||fseek(fp,Snow::Land::where[id],SEEK_SET)||fread(q.data(),2,289,fp)!=289)continue;const int base=int(Snow::Land::level[id]);
  for(int j=0;j<16;j++)for(int i=0;i<16;i++){const int a=tx*16+i-I0,c=ty*16+j-J0;if(a<0||c<0||a>=w||c>=h)continue;const unsigned k=q[i+17*j];if(k&15)z[a+c*w]=short(std::max(-32000,std::min(32000,base+int(k>>4))));}}
 fclose(fp);const int level=int(b.z*100+.5f);std::vector<char> wet(size_t(w)*h,0);
 for(auto& s:b.part)for(int j=std::max(0,int((s.y0-b.y0)*2));j<=std::min(h-1,int((s.y1-b.y0)*2));j++)for(int i=std::max(0,int((s.x0-b.x0)*2));i<=std::min(w-1,int((s.x1-b.x0)*2));i++){const int k=z[i+j*w];wet[i+j*w]=k==-32768?2:k<level-2?1:k>level+190?3:0;}
 // A bridge or a boathouse is all the survey knows there: water on both sides of it means water below it.
 {const int far1=26,dx[4]={1,1,0,-1},dy[4]={0,1,1,1};std::vector<char> was=wet;for(int j=0;j<h;j++)for(int i=0;i<w;i++)if(was[i+j*w]>1){bool in=false;
   for(int e=0;e<4&&!in;e++){int side=0;for(int s=-1;s<2;s+=2)for(int k=1;k<=far1;k++){const int a=i+s*k*dx[e],c=j+s*k*dy[e];if(a<0||c<0||a>=w||c>=h)break;if(was[a+c*w]==1){side++;break;}if(was[a+c*w]==0)break;}in=side==2;}
   wet[i+j*w]=in?1:0;}}
 std::vector<float> d(size_t(w)*h);std::vector<float> o(size_t(w)*h);
 auto spread=[&](std::vector<float>& a,char what){for(size_t k=0;k<a.size();k++)a[k]=wet[k]==what?1e4f:0;
  for(int j=0;j<h;j++)for(int i=0;i<w;i++){float& v=a[i+j*w];if(i)v=std::min(v,a[i-1+j*w]+.5f);if(j){v=std::min(v,a[i+(j-1)*w]+.5f);if(i)v=std::min(v,a[i-1+(j-1)*w]+.707f);if(i<w-1)v=std::min(v,a[i+1+(j-1)*w]+.707f);}}
  for(int j=h-1;j>=0;j--)for(int i=w-1;i>=0;i--){float& v=a[i+j*w];if(i<w-1)v=std::min(v,a[i+1+j*w]+.5f);if(j<h-1){v=std::min(v,a[i+(j+1)*w]+.5f);if(i)v=std::min(v,a[i-1+(j+1)*w]+.707f);if(i<w-1)v=std::min(v,a[i+1+(j+1)*w]+.707f);}}};
 spread(d,1);spread(o,0);b.shore.resize(size_t(w)*h);
 for(size_t k=0;k<d.size();k++)o[k]=wet[k]==1?std::min(d[k],300.f)-.25f:-std::min(o[k],300.f)+.25f;
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){float s=0,n=0;for(int c=-1;c<2;c++)for(int a=-1;a<2;a++){const int u=i+a,v=j+c;if(u<0||v<0||u>=w||v>=h)continue;const float g=(a?1.f:2.f)*(c?1.f:2.f);s+=g*o[u+v*w];n+=g;}
  s/=n;b.shore[i+j*w]=short(s*100);b.most=std::max(b.most,s);}
 b.open=b.most<9?1e9f:std::max(6.5f,b.most*.46f);Log("frozen water: %.0f %.0f, %d x %d half metres, %.1f m to the shore at most, open beyond %.1f",b.x0,b.y0,w,h,b.most,std::min(b.open,999.f));InterlockedExchange(&b.ready,1);
}
static float shore(const Body& b,float x,float y){
 float u=(x-b.x0)*b.per,v=(y-b.y0)*b.per;if(b.salt){u=std::min(63.99f,std::max(0.f,u));v=std::min(63.99f,std::max(0.f,v));}const int i=down(u),j=down(v);if(i<0||j<0||i>=b.w-1||j>=b.h-1)return -9;const short* q=&b.shore[i+j*b.w];return .01f*mix(mix(q[0],q[1],u-i),mix(q[b.w],q[b.w+1],u-i),v-j);}
static float brink(const Body& b,float a,float x,float y){return b.open>900?-99.f:a-b.open+5.2f*(noise(x*.13f+5,y*.13f)-.5f)+2.2f*(noise(x*.47f,y*.47f+9)-.5f);}     // over 0 = open water
struct Top{float h,s,w,g;};
static Top top(const Body& b,float x,float y,float a,float deep,float e){        // height over the water, snow on it, white ice, slush
 const float u=x*.83f+y*.56f,v=y*.83f-x*.56f,n1=noise(u*.065f+3,v*.17f),n2=noise(u*.31f,v*.83f+7),n3=noise(x*2.3f,y*2.3f),q=n1*.60f+n2*.40f,some=std::min(1.f,deep/.07f);Top o;
 const float bare=mix(.36f,.57f,smooth((a-1)/11));o.s=smooth((q-bare)*6.f+.10f*(n3-.5f))*some*(e>-1.6f?.35f+.65f*sat(-e*.6f):1);
 o.h=.045f+o.s*(.018f+.30f*std::max(0.f,q-bare)+.012f*n3)*std::min(1.6f,.5f+deep*4);o.w=sat(1.15f-a/7.5f+(n1-.5f)*1.5f+(n2-.5f)*.5f);o.g=0;
 if(a<2.6f){o.g=smooth((1.75f-a+1.5f*(noise(x*.75f,y*.75f)-.5f))*1.25f);if(o.g>0){float t;const float r=Snow::rubble(x*2.7f,y*2.7f,t),r2=Snow::rubble(x*6.1f+3,y*6.1f,t);o.h+=o.g*(.01f+(.075f*r+.030f*r2)*(.35f+.9f*noise(x*.5f+30,y*.5f)));o.s=std::max(o.s,o.g*.75f*some*smooth(r*2.2f-.8f));}
  if(a<0)o.h+=std::min(.10f,-a*.07f);}
 return o;
}
static P centre(int i,int j,float c){return {(i+.15f+.7f*cellular(i,j,1))*c,(j+.15f+.7f*cellular(i,j,2))*c,0};}
// The waves of the game under the shore ice: a net of 6 x 6 points five metres apart before the camera. The script asks the game for four of them a frame
// (IV6Swell, IV6SwellSet); between two looks each point goes on as fast as it last moved. Without an answer the sea is flat and only our own swell is left.
struct Swell{float x=0,y=0,h[36]={},v[36]={},t[36]={};int next=0;float low=9,high=-9;double at=-99;
 float now(int k)const{return std::min(1.5f,std::max(-1.5f,h[k]+v[k]*std::min(.35f,f.time-t[k])));}
 float level(float X,float Y)const{if(f.time-at>1.5)return 0;const float u=(X-x)*.2f,w=(Y-y)*.2f,far1=std::max(fabsf(u-2.5f),fabsf(w-2.5f));if(far1>=2.5f)return 0;const int i=int(u),j=int(w);return sat((2.5f-far1)*2)*mix(mix(now(i+6*j),now(i+1+6*j),u-i),mix(now(i+6*j+6),now(i+7+6*j),u-i),w-j);}
 int ask(float* p){bool near1=false;for(auto& t1:tiles)if(bodies[t1.body]->salt&&t1.nt&&sq(t1.at.x+16-f.cam.x)+sq(t1.at.y+16-f.cam.y)<45*45){near1=true;break;}if(!near1||f.cam.z>30)return 0;
  const float X=floorf((f.cam.x+f.dir.x*9)*.2f)*5-10,Y=floorf((f.cam.y+f.dir.y*9)*.2f)*5-10;if(fabsf(X-x)>7||fabsf(Y-y)>7||f.time-at>1.5){Swell o=*this;for(int j=0;j<6;j++)for(int i=0;i<6;i++){const int a=i+int(lroundf((X-x)*.2f)),c=j+int(lroundf((Y-y)*.2f)),k=i+6*j;const bool in=a>=0&&c>=0&&a<6&&c<6&&f.time-at<1.5;h[k]=in?o.h[a+6*c]:0;v[k]=in?o.v[a+6*c]:0;t[k]=in?o.t[a+6*c]:-99;}x=X;y=Y;}
  for(int k=0;k<4;k++){const int q=(next+k*9)%36;p[k*2]=x+5*(q%6);p[k*2+1]=y+5*(q/6);}return 4;}
 void set(int k,float z){const int q=(next+k*9)%36;const float g=f.time-t[q];if(z>-3&&z<3){v[q]=g>.02f&&g<.8f?std::min(1.5f,std::max(-1.5f,(z-h[q])/g)):0;h[q]=z;t[q]=f.time;at=f.time;low=std::min(low,z);high=std::max(high,z);}if(k==3)next=(next+1)%9;}
};static Swell waves;
static float sea(){return .010f+.013f*std::min(1.f,Snow::climate.wind.len()/9);}      // height of the swell
// Is the big plate at this spot gone? One missing between whole ones has frozen again.
static bool missing(const Body& b,float x,float y){
 if(b.open>900)return false;constexpr float C=2.1f;const int i=down(x/C),j=down(y/C);int a=i,c=j;float best=1e9f;for(int v=-2;v<3;v++)for(int u=-2;u<3;u++){const P q=centre(i+u,j+v,C);const float d=sq(q.x-x)+sq(q.y-y);if(d<best){best=d;a=i+u;c=j+v;}}
 int n=0;bool own=false;for(int v=-1;v<2;v++)for(int u=-1;u<2;u++){const P q=centre(a+u,c+v,C);const bool out=brink(b,shore(b,q.x,q.y),q.x,q.y)>0;if(u||v)n+=out;else own=out;}return own&&n>3;}
// What is left of one small plate: -1 whole, 0 open water, above 0 freezing again.
static float remains(const std::vector<Hole>& H,float t,int i,int j){
 const P q=centre(i,j,C2);float a=1e9f;const float k=.80f+.40f*cellular(i,j,50);for(auto& h:H)if(sq(q.x-h.x)+sq(q.y-h.y)<sq(h.r*k))a=std::min(a,t-h.born);return a>OPEN+HEAL?-1:a<OPEN?0:(a-OPEN)/HEAL+.001f;}
// No broken edge is a ruled line: near open water and round a hole the whole pattern is bent, here and in the pieces that leave it.
static void bend(const Body& b,const std::vector<Hole>& H,float x,float y,float e,float& px,float& py){
 px=x;py=y;if(b.open<900&&e>-6.5f){const float k=smooth((e+6.5f)*.4f);px+=k*(.62f*(noise(x*1.15f+40,y*1.15f)-.5f)+.20f*(noise(x*3.9f,y*3.9f+40)-.5f)+.07f*(noise(x*11.f+9,y*11.f)-.5f));py+=k*(.62f*(noise(x*1.15f,y*1.15f+80)-.5f)+.20f*(noise(x*3.9f+80,y*3.9f)-.5f)+.07f*(noise(x*11.f,y*11.f+9)-.5f));}
 float d=9;for(auto& h:H)d=std::min(d,sqrtf(sq(h.x-x)+sq(h.y-y))-h.r);if(d<1.3f){const float k=smooth((1.3f-d)*1.6f);px+=k*(.13f*(noise(x*3.1f+7,y*3.1f)-.5f)+.06f*(noise(x*9.f,y*9.f+3)-.5f));py+=k*(.13f*(noise(x*3.1f,y*3.1f+17)-.5f)+.06f*(noise(x*9.f+5,y*9.f)-.5f));}}
struct Bench{std::vector<V>& v;std::vector<UINT>& t;const Body& b;P o;float deep,step;const std::vector<Hole>& H;float now;
 DWORD what(const Top& q){return D3DCOLOR_ARGB(255,int(255*sat(q.s)),int(255*sat(q.w)),int(255*sat(q.g)));}
 static DWORD way(P n,float side){return D3DCOLOR_ARGB(int(255*side),int(127.5f+127*n.x),int(127.5f+127*n.y),int(127.5f+127*n.z));}
 UINT put(float x,float y,int layer=0){                     // layer 1 = where the hole freezes again
  const float a=shore(b,x,y),e=brink(b,a,x,y);Top q=top(b,x,y,a,deep,e);float px,py,wet=0,heal=1;bend(b,H,x,y,e,px,py);
  for(auto& h:H){const float d=sqrtf(sq(h.x-x)+sq(h.y-y))-h.r,g=now-h.born;if(d<.9f)wet=std::max(wet,smooth((.9f-d)*1.5f)*(1-smooth((g-OPEN)/(HEAL*.8f))));if(layer&&d<h.r*.4f)heal=std::min(heal,sat((g-OPEN)/HEAL*1.6f-.6f*sat(-d/h.r)));}
  if(layer){const float k=smooth(heal*1.4f-.4f);q.h=mix(.007f,q.h,k);q.s*=smooth(heal*2.2f-1.2f);q.w*=heal*heal;q.g=0;wet=0;}
  else if(wet>0){q.s*=1-sat(1.25f*wet*(.45f+.9f*noise(x*4.3f,y*4.3f)));q.h-=.016f*wet;wet*=.72f;}                      // the rim sags and stands in water
  P n={0,0,1};if(!layer){const float r=std::max(.10f,step*.5f);auto H1=[&](float X,float Y){const float a1=shore(b,X,Y);return top(b,X,Y,a1,deep,brink(b,a1,X,Y)).h;};const float h0=top(b,x,y,a,deep,e).h;n=P{h0-H1(x+r,y),h0-H1(x,y+r),r}.unit();}
  v.push_back({{px-o.x,py-o.y,q.h},way(n,0),(what(q)&0xffffff)|DWORD(255*(1-wet))<<24});v.back().c[1]=short(1000*heal);return UINT(v.size()-1);}
};
struct Cut{P p;int by;};                                   // by = which neighbour the edge that starts here belongs to, -1 = none
static int clip(Cut* q,int n,P a,P c,int by){            // keep what is nearer to a than to c
 Cut o[24];int m=0;const P d=c-a,h=(a+c)*.5f;for(int i=0;i<n;i++){const Cut &s=q[i],&e=q[(i+1)%n];const float u=(s.p-h).dot(d),w=(e.p-h).dot(d);if(u<=0){o[m++]=s;if(w>0){o[m++]={s.p+(e.p-s.p)*(u/(u-w)),by};}}else if(w<=0)o[m++]={s.p+(e.p-s.p)*(u/(u-w)),s.by};if(m>20)break;}
 memcpy(q,o,sizeof(Cut)*m);return m;
}
static void wall(Bench& w,UINT a,UINT c,float thick){V p=w.v[a],q=w.v[c];const P n=P{q.p.y-p.p.y,p.p.x-q.p.x,0}.unit();p.n=q.n=Bench::way(n,1);const UINT k=UINT(w.v.size());w.v.push_back(p);w.v.push_back(q);p.p.z-=thick;q.p.z-=thick;w.v.push_back(p);w.v.push_back(q);for(UINT i:{0u,1u,2u,2u,1u,3u})w.t.push_back(k+i);}
static DWORD between(DWORD a,DWORD b,float t){DWORD r=0;for(int s=0;s<32;s+=8)r|=DWORD(mix(float((a>>s)&255),float((b>>s)&255),t)+.5f)<<s;return r;}
static float e0(const Body& b,float x,float y){return brink(b,shore(b,x,y),x,y);}
static void build(Job& J){
 const Body& b=*bodies[J.body];J.v.clear();J.t.clear();const float x0=b.x0+J.x*SIDE,y0=b.y0+J.y*SIDE,step=(J.lv==0?.25f:J.lv==1?.5f:1.f)*(rxNow?2:1),C=2.1f;const int n=int(SIDE/step);J.at={x0,y0,b.z};Bench w{J.v,J.t,b,J.at,J.deep,step,J.holes,J.now};
 // Round a hole the sheet falls into small plates: whole, gone or freezing again.
 static std::vector<float> fine;int fi=0,fj=0,fw=0,fh=0;const bool hurt=!J.holes.empty()&&J.lv<2;auto little=[&](int i,int j){i-=fi;j-=fj;return i<0||j<0||i>=fw||j>=fh?-1.f:fine[i+j*fw];};
 if(hurt){fi=down(x0/C2)-6;fj=down(y0/C2)-6;fw=down((x0+SIDE)/C2)+7-fi;fh=down((y0+SIDE)/C2)+7-fj;fine.assign(size_t(fw)*fh,-1);for(auto& h:J.holes){const int R=2+int(h.r*1.2f/C2),a=down(h.x/C2)-fi,c=down(h.y/C2)-fj;for(int v=std::max(0,c-R);v<=std::min(fh-1,c+R);v++)for(int u=std::max(0,a-R);u<=std::min(fw-1,a+R);u++)if(fine[u+v*fw]<0)fine[u+v*fw]=remains(J.holes,J.now,fi+u,fj+v);}}
 static std::vector<int> seat;const size_t LAYER=size_t(n+1)*(n+1);seat.assign(LAYER*2,-1);
 const int K0=down(x0/C)-4,L0=down(y0/C)-4,KN=down((x0+SIDE)/C)+5-K0,LN=down((y0+SIDE)/C)+5-L0;static std::vector<float> lot;static std::vector<char> out;lot.assign(size_t(KN)*LN,-99);out.assign(size_t(KN)*LN,0);
 if(b.open<900){for(int j=0;j<LN;j++)for(int i=0;i<KN;i++){const P q=centre(K0+i,L0+j,C);lot[i+j*KN]=brink(b,shore(b,q.x,q.y),q.x,q.y);}
  for(int j=1;j<LN-1;j++)for(int i=1;i<KN-1;i++){int n1=0;for(int v=-1;v<2;v++)for(int u=-1;u<2;u++)if((u||v)&&lot[i+u+(j+v)*KN]>0)n1++;out[i+j*KN]=lot[i+j*KN]>0&&n1>3;}}            // a single missing plate has frozen again
 auto corner=[&](int i,int j,int layer=0){int& k=seat[i+j*(n+1)+LAYER*layer];if(k<0)k=int(w.put(x0+i*step,y0+j*step,layer));return UINT(k);};
 // What lies on a line of the grid lies on the straight line between its two corners, else a slit opens against the square next door.
 auto vert=[&](P p,int layer){const float gx=(p.x-x0)/step,gy=(p.y-y0)/step;const int i=int(floorf(gx+.5f)),j=int(floorf(gy+.5f));const bool onx=fabsf(gx-i)<2e-3f,ony=fabsf(gy-j)<2e-3f;if(onx&&ony)return corner(i,j,layer);if(!onx&&!ony)return w.put(p.x,p.y,layer);
  const int u=onx?i:down(gx),v=ony?j:down(gy);const float t=onx?gy-v:gx-u;const V a=J.v[corner(u,v,layer)],b1=J.v[onx?corner(u,v+1,layer):corner(u+1,v,layer)];J.v.push_back({a.p+(b1.p-a.p)*t,between(a.n,b1.n,t),between(a.m,b1.m,t)});J.v.back().c[1]=short(mix(a.c[1],b1.c[1],t));return UINT(J.v.size()-1);};
 bool gone[25];int wi=0,wj=0;struct Bit{Cut q[24];int s;};static Bit bit[25];int bits=0;
 auto lay=[&](Cut* q,int s,int layer){UINT f0=0,last=0,at[24];for(int r=0;r<s;r++){const UINT v=at[r]=vert(q[r].p,layer);if(r==0)f0=v;else if(r>1&&v!=last&&v!=f0&&last!=f0){J.t.push_back(f0);J.t.push_back(last);J.t.push_back(v);}last=v;}
  if(!layer)for(int r=0;r<s;r++){const int by=q[r].by;if(by>=0&&(by<100?gone[by]:by>100)&&at[r]!=at[(r+1)%s]){wall(w,at[r],at[(r+1)%s],by<100?.17f:.12f);if(by>=100)for(UINT z:{at[r],at[(r+1)%s]}){V& q1=J.v[z];q1.m=(q1.m&0xff000000)|(rxNow?0xb400:0xf000);}}}};
 for(int j=0;j<n;j++)for(int i=0;i<n;i++){
  const float x=x0+(i+.5f)*step,y=y0+(j+.5f)*step,a=shore(b,x,y);if(a<-1.1f-step)continue;const float e=brink(b,a,x,y);if(e>4)continue;
  bool zone=false;if(hurt){wi=down(x/C2);wj=down(y/C2);const int R=2+int(1.5f*step/C2);for(int v=-R;v<=R&&!zone;v++)for(int u=-R;u<=R&&!zone;u++)zone=little(wi+u,wj+v)>=0;}
  const float h2=.5f*step;const Cut whole[4]={{{x-h2,y-h2,0},-1},{{x+h2,y-h2,0},-1},{{x+h2,y+h2,0},-1},{{x-h2,y+h2,0},-1}};bits=0;
  if(e<-6.6f-step&&!zone){const UINT k[4]={corner(i,j),corner(i+1,j),corner(i,j+1),corner(i+1,j+1)};for(int q:{0,1,2,2,1,3})J.t.push_back(k[q]);continue;}
  if(e<-6.6f-step){memcpy(bit[0].q,whole,sizeof whole);bit[0].s=4;bits=1;}else{
  // Near the open water the sheet is broken: every plate is whole or gone.
  const int ci=down(x/C),cj=down(y/C);P c[25];float d[25],least=1e9f;int m=0;
  for(int v=-2;v<3;v++)for(int u=-2;u<3;u++){const P q=centre(ci+u,cj+v,C);const float r=sqrtf(sq(q.x-x)+sq(q.y-y));if(r>C*1.9f)continue;c[m]=q;d[m]=r;least=std::min(least,r);gone[m++]=out[ci+u-K0+(cj+v-L0)*KN]!=0;}
  int near1=0,own=0;for(int k=0;k<m;k++){if(d[k]<least+1.5f*step)near1++;if(d[k]==least)own=k;}
  if(near1==1){if(gone[own])continue;if(zone){memcpy(bit[0].q,whole,sizeof whole);bit[0].s=4;bits=1;}else{const UINT k[4]={corner(i,j),corner(i+1,j),corner(i,j+1),corner(i+1,j+1)};for(int q:{0,1,2,2,1,3})J.t.push_back(k[q]);continue;}}
  else for(int k=0;k<m;k++){if(gone[k]||d[k]>=least+1.5f*step)continue;Bit& B=bit[bits];memcpy(B.q,whole,sizeof whole);int s=4;
   for(int o=0;o<m&&s>2;o++)if(o!=k&&d[o]<least+1.5f*step)s=clip(B.q,s,c[k],c[o],o);if(s<3)continue;B.s=s;if(zone)bits++;else lay(B.q,s,0);}}
  if(!zone)continue;
  const int R=2+int(1.5f*step/C2);P c[121];float d[121],least=1e9f;int id[121][2],m=0;
  for(int v=-R;v<=R;v++)for(int u=-R;u<=R;u++){const P q=centre(wi+u,wj+v,C2);const float r=sqrtf(sq(q.x-x)+sq(q.y-y));if(r>C2*1.9f+1.5f*step)continue;c[m]=q;d[m]=r;least=std::min(least,r);id[m][0]=wi+u;id[m++][1]=wj+v;}
  for(int k=0;k<m;k++){if(d[k]>=least+1.5f*step)continue;const float state=little(id[k][0],id[k][1]);if(state==0)continue;
   for(int z=0;z<bits;z++){Cut q[24];int s=bit[z].s;memcpy(q,bit[z].q,sizeof(Cut)*s);for(int o=0;o<m&&s>2;o++)if(o!=k&&d[o]<least+1.5f*step)s=clip(q,s,c[k],c[o],100+o);if(s<3)continue;
    for(int r=0;r<s;r++)if(q[r].by>=100)q[r].by=100+(little(id[q[r].by-100][0],id[q[r].by-100][1])>=0?1:0);lay(q,s,state>0?1:0);}}
 }
 // The open part: plates that broke off, from hand to room size, sharp-cornered, thinned out towards the middle. Some ride up on others, a few stand on edge.
 if(b.open<900&&J.lv<2){const float B=4.6f;for(int j=down(y0/B);j<=down((y0+SIDE)/B);j++)for(int i=down(x0/B);i<=down((x0+SIDE)/B);i++){
  const P c=centre(i,j,B);if(c.x<x0||c.x>=x0+SIDE||c.y<y0||c.y>=y0+SIDE)continue;const float a=shore(b,c.x,c.y),e=brink(b,a,c.x,c.y);if(e<=.6f||e>13||a<1)continue;
  const float kind=cellular(i,j,3),thin=1-e/13;if(kind>.35f+.65f*thin)continue;
  Cut q[24]={{{c.x-6,c.y-6,0},-1},{{c.x+6,c.y-6,0},-1},{{c.x+6,c.y+6,0},-1},{{c.x-6,c.y+6,0},-1}};int s=4;for(int v=-2;v<3&&s>2;v++)for(int u=-2;u<3&&s>2;u++)if(u||v)s=clip(q,s,c,centre(i+u,j+v,B),0);if(s<3)continue;
  std::vector<std::vector<P>> part(1);for(int r=0;r<s;r++)part[0].push_back(q[r].p);
  const int cuts=kind<.22f*thin+.05f?0:kind<.65f?3+int(4*cellular(i,j,4)):8+int(6*cellular(i,j,4));                       // whole, a few big shards, or rubble
  for(int k=0;k<cuts;k++){size_t big=0;float most=0;for(size_t z=0;z<part.size();z++){float A=0;for(size_t r=0;r<part[z].size();r++){const P &g=part[z][r],&h=part[z][(r+1)%part[z].size()];A+=g.x*h.y-g.y*h.x;}A=fabsf(A)*(.45f+.55f*cellular(i*31+int(z),j*17+k,5));if(A>most){most=A;big=z;}}
   const std::vector<P> from=part[big];P m={0,0,0};for(auto& p:from)m=m+p*(1.f/from.size());const float t=6.283f*cellular(i*5+k,j,6);const P d={cosf(t),sinf(t),0};m=m+P{.5f*(cellular(i+k*3,j,7)-.5f),.5f*(cellular(i,j+k*3,7)-.5f),0};
   Cut A[24],C2[24];int na=0;for(auto& p:from)if(na<20)A[na++]={p,-1};memcpy(C2,A,sizeof A);int nb=clip(C2,na,m-d,m+d,0);na=clip(A,na,m+d,m-d,0);if(na<3||nb<3)continue;part[big].clear();for(int r=0;r<na;r++)part[big].push_back(A[r].p);part.push_back({});for(int r=0;r<nb;r++)part.back().push_back(C2[r].p);}
  for(size_t z=0;z<part.size();z++){auto& g=part[z];const int R=int(g.size()),id=i*131+int(z);if(R<3||(cuts&&cellular(id,j,8)>.45f+.55f*thin))continue;P m={0,0,0};for(auto& p:g)m=m+p*(1.f/R);float wide=0;for(auto& p:g)wide=std::max(wide,(p-m).len());if(wide<.16f)continue;
   const float turn=(cuts?.9f:.3f)*(cellular(id,j,9)-.5f),cs=cosf(turn),sn=sinf(turn),luck=cellular(id,j,10),shrink=cuts?.90f:.94f,thick=wide<.6f?.09f:.16f;P mid=m+(m-c)*(cuts?.10f+.25f*(1-thin):0.f)+P{.35f*(cellular(id,j,11)-.5f),.35f*(cellular(id,j,12)-.5f),0};
   const bool stands=cuts&&luck<.045f&&wide<1.3f,rides=cuts&&!stands&&luck<.24f;const float lean=stands?.5f+.75f*cellular(id,j,13):rides?.05f+.10f*cellular(id,j,13):.022f*cellular(id,j,13),w0=6.283f*cellular(id,j,14);if(rides)mid=mid+(c-m)*.30f;
   bool hit=false;for(auto& h:J.holes)hit|=sq(mid.x-h.x)+sq(mid.y-h.y)<sq(h.r*.9f+wide*.7f);if(hit)continue;                                    // somebody went in here: its pieces swim on their own
   const P ax={cosf(w0),sinf(w0),0},N={ax.x*sinf(lean),ax.y*sinf(lean),cosf(lean)};const float cover=stands?0:sat(cellular(id,j,15)*1.5f-.30f)*std::min(1.f,J.deep/.07f),lift=stands?wide*sinf(lean)*.45f:rides?.05f+wide*sinf(lean)*.8f:0;
   auto at3=[&](P p,float down1){const P f=(p-m)*shrink;P o={f.x*cs-f.y*sn,f.x*sn+f.y*cs,0};const float t=o.dot(ax);o=o-ax*(t*(1-cosf(lean)));return P{mid.x+o.x-x0-N.x*down1,mid.y+o.y-y0-N.y*down1,.04f+lift-t*sinf(lean)-N.z*down1};};
   auto add=[&](P p,float s1,float w1,float wet,P n1,float side){J.v.push_back({p,Bench::way(n1,side),D3DCOLOR_ARGB(int(255*(1-sat(wet))),int(255*sat(s1)),int(255*sat(w1)),0)});J.v.back().c[0]=short((mid.x-x0)*800);J.v.back().c[1]=short((mid.y-y0)*800);return UINT(J.v.size()-1);};
   std::vector<P> rim;for(int r=0;r<R;r++){const P &p=g[r],&n1=g[(r+1)%R];rim.push_back(p);const float l=(n1-p).len();if(l>.5f){const int k=std::max(1,std::min(J.lv?2:9,int(l/.24f)));for(int y=1;y<=k;y++){P d=n1-p;const P o={d.y/l,-d.x/l,0};rim.push_back(p+d*((y-.2f+.4f*cellular(id*7+r,j+y,16))/(k+1))+o*(.09f*std::min(1.f,wide)*(cellular(id*7+r,j+y,17)-.5f)));}}}
   const int M=int(rim.size());const float white=.15f+.75f*cellular(id,j,18),border=std::min(.30f,.13f/std::max(.2f,wide)+.05f);const UINT hub=add(at3(m,-.02f*cover),cover*1.25f,white,0,N,0);std::vector<UINT> in(M),ed(M);std::vector<P> chip;std::vector<float> low;
   for(int r=0;r<M;r++){in[r]=add(at3(m+(rim[r]-m)*(1-border*(.6f+.8f*cellular(id*3+r,j,19))),-.018f*cover),cover*1.05f,white,.15f,N,0);const float bite=sq(cellular(id*9+r,j,20)),l=(rim[r]-m).len();chip.push_back(m+(rim[r]-m)*(1-std::min(.3f,(.008f+.075f*bite)/std::max(.1f,l))));low.push_back(.004f+.030f*bite);ed[r]=add(at3(chip[r],low[r]),0,white*.5f,1,N,0);}
   for(int r=0;r<M;r++){const int k=(r+1)%M;for(UINT t:{hub,in[r],in[k],in[r],ed[r],in[k],in[k],ed[r],ed[k]})J.t.push_back(t);P d=rim[k]-rim[r];P n1={d.y*cs+d.x*sn,d.y*sn-d.x*cs,0};n1=n1.unit();
    const P n2=(n1+N*.9f).unit();const float f0=low[r]+.022f+.03f*cellular(id*9+r,j,21),f1=low[k]+.022f+.03f*cellular(id*9+k,j,21);
    const UINT t[8]={add(at3(chip[r],low[r]),0,1,0,n2,1),add(at3(chip[k],low[k]),0,1,0,n2,1),add(at3(rim[r],f0),0,.85f,0,n2,1),add(at3(rim[k],f1),0,.85f,0,n2,1),add(at3(rim[r],f0),0,.7f,.1f,n1,1),add(at3(rim[k],f1),0,.7f,.1f,n1,1),add(at3(rim[r],thick),0,.1f,.7f,n1,1),add(at3(rim[k],thick),0,.1f,.7f,n1,1)};for(int o:{0,1,2,2,1,3,4,5,6,6,5,7})J.t.push_back(t[o]);}}
 }}
 // Cracks run out from where the ice gave way: crushed white in the middle, what lies there anyway at the sides, so the grain of the ice draws their edge.
 auto lost=[&](P q){const int a=down(q.x/C2),c=down(q.y/C2);float best=1e9f,is=-1;for(int v=-2;v<3;v++)for(int u=-2;u<3;u++){const P z=centre(a+u,c+v,C2);const float d=sq(z.x-q.x)+sq(z.y-q.y);if(d<best){best=d;is=little(a+u,c+v);}}return is>=0;};
 if(hurt)for(auto& h:J.holes){const int many=h.kind==0?1:h.kind==1?6:h.kind==2?6:12;const float far1=h.kind==0?.9f:h.kind==1?2.1f:h.kind==2?2.6f:5.5f,fade=1-smooth((J.now-h.born-OPEN)/(HEAL*.7f));if(fade<=0||e0(b,h.x,h.y)>.3f)continue;
  for(int k=0;k<many;k++){float a=6.283f*(k+.8f*hash(h.seed+k))/many;P p={h.x+cosf(a)*h.r*.85f,h.y+sinf(a)*h.r*.85f,0};const float L=far1*(.45f+.9f*hash(h.seed+k+20)),wide=.011f+.013f*hash(h.seed+k+30);const int steps=1+int(L/.13f);float turn=0;
   for(int s=0;s<steps;s++){turn=turn*.72f+.62f*(hash(h.seed+k*61+s*7)-.5f);a+=turn+(hash(h.seed+k*67+s*5)<.03f?1.1f*(hash(h.seed+k*71+s)-.5f):0);const P d={cosf(a),sinf(a),0},q=p+d*.13f,m=(p+q)*.5f,n1={-d.y,d.x,0};const P from=p;p=q;if(m.x<x0||m.x>=x0+SIDE||m.y<y0||m.y>=y0+SIDE)continue;
    if(lost(from)||lost(q))continue;if(shore(b,q.x,q.y)<.4f||missing(b,q.x,q.y))break;
    const float w0=wide*(1-.7f*s/float(steps)),w1=wide*(1-.7f*(s+1)/float(steps));const UINT v=UINT(J.v.size());for(int z=-1;z<2;z++)w.put(from.x+n1.x*w0*z,from.y+n1.y*w0*z);for(int z=-1;z<2;z++)w.put(q.x+n1.x*w1*z,q.y+n1.y*w1*z);const float end=fade*sat(1.4f*(1-s/float(steps))+.15f);
    for(UINT e=0;e<6;e++){V& z=J.v[v+e];z.p.z+=e%3==1?(rxNow?.007f:.004f):rxNow?-.005f:-.002f;if(e%3==1){const float s1=float((z.m>>16)&255);z.m=D3DCOLOR_ARGB(235,int(s1*(1-.62f*end)),int(std::max(float((z.m>>8)&255),(255-.6f*s1)*end)),0);}}for(UINT e:{0u,1u,3u,3u,1u,4u,1u,2u,4u,4u,2u,5u})J.t.push_back(v+e);}}}
 // The bank of a natural pond: stones and dry reeds stand in the frozen slush. side = .5 stone, .75 reed.
 if(b.most>9&&J.lv<2)for(int j=down(y0/.7f);j<=down((y0+SIDE)/.7f);j++)for(int i=down(x0/.7f);i<=down((x0+SIDE)/.7f);i++){
  const float luck=cellular(i,j,30);if(luck>.62f)continue;const P c=centre(i,j,.7f);if(c.x<x0||c.x>=x0+SIDE||c.y<y0||c.y>=y0+SIDE)continue;const float a=shore(b,c.x,c.y);if(a<-.5f||a>3.2f)continue;const float bed=noise(c.x*.11f+50,c.y*.11f),h0=top(b,c.x,c.y,a,J.deep,-9).h;
  if(luck<.17f*smooth((.62f-bed)*5)&&a<1.5f){                        // a stone: twelve corners round, three rows, snow on its back
   const float r=.10f+.42f*sq(cellular(i,j,31)),tall=r*(.55f+.5f*cellular(i,j,32));const UINT o=UINT(J.v.size());const float row[4][2]={{1,-.25f},{.93f,.35f},{.62f,.82f},{0,1}};
   for(int y=0;y<4;y++)for(int k=0;k<(y==3?1:9);k++){const float t=k*.6981f+y*.3f,q=r*row[y][0]*(.78f+.44f*cellular(i*13+k,j+y,33));const P n1=P{cosf(t)*(1.1f-row[y][1]),sinf(t)*(1.1f-row[y][1]),.15f+row[y][1]}.unit();J.v.push_back({{c.x-x0+cosf(t)*q*1.2f,c.y-y0+sinf(t)*q,h0+tall*row[y][1]},Bench::way(n1,.5f),D3DCOLOR_ARGB(255,int(255*(y>1?std::min(1.f,J.deep/.05f):0.f)),int(120+100*cellular(i,j,34)),0)});}
   for(int y=0;y<3;y++)for(int k=0;k<9;k++){const UINT p=o+y*9+k,q=o+y*9+(k+1)%9;if(y==2){for(UINT t:{p,q,o+27})J.t.push_back(t);}else for(UINT t:{p,q,p+9,q,o+(y+1)*9+(k+1)%9,p+9})J.t.push_back(t);}
  }else if(bed>.52f&&a>.1f&&a<2.9f&&luck<.62f*smooth((bed-.50f)*7)){       // a tuft of reeds
   const int n=5+int(9*cellular(i,j,35));for(int k=0;k<n;k++){const float t=6.283f*cellular(i*17+k,j,36),q=.32f*cellular(i*17+k,j,37),L=(.55f+.95f*cellular(i*17+k,j,38)),lean=.04f+.28f*sq(cellular(i*17+k,j,39)),w=(J.lv?.010f:rxNow?.006f:.0045f)*(.8f+.6f*cellular(i,j+k,40));const bool snapped=cellular(i*17+k,j,41)<.28f,head=!snapped&&cellular(i*17+k,j,42)<.22f;
    const P f={c.x-x0+cosf(t)*q,c.y-y0+sinf(t)*q,h0-.05f},d={cosf(t+2*cellular(i,j,43)),sinf(t+2*cellular(i,j,43)),0},s1={-d.y,d.x,0},m1=f+d*(L*lean*.4f)+P{0,0,L*(snapped?.45f:.6f)},e1=snapped?m1+d*(L*.42f)-P{0,0,L*.12f}:m1+d*(L*lean*.7f)+P{0,0,L*.4f};const DWORD tone=D3DCOLOR_ARGB(255,0,int(110+120*cellular(i*17+k,j,44)),0),nn=Bench::way(P{d.x*.5f,d.y*.5f,.8f}.unit(),.75f);
    for(int face=0;face<2;face++){const P z=face?P{d.x,d.y,0}:s1;const UINT o=UINT(J.v.size());J.v.push_back({f-z*w,nn,tone});J.v.push_back({f+z*w,nn,tone});J.v.push_back({m1-z*w,nn,tone});J.v.push_back({m1+z*w,nn,tone});J.v.push_back({e1,nn,tone});for(UINT u:{0u,1u,2u,2u,1u,3u,2u,3u,4u})J.t.push_back(o+u);
     if(head){const P h=(e1-m1).unit(),p0=e1-h*.17f,p1=e1-h*.02f;const DWORD brown=D3DCOLOR_ARGB(255,0,20,0);const UINT u0=UINT(J.v.size());for(P p:{p0-z*.009f,p0+z*.009f,p1-z*.007f,p1+z*.007f})J.v.push_back({p,nn,brown});for(UINT u:{0u,1u,2u,2u,1u,3u})J.t.push_back(u0+u);}}}
  }}
}
// Remix: every triangle has one opaque material; where snow or white ice ends, a second one lies over it with a mask that eats a ragged edge.
static void skins(Job& J){
 for(auto& s:J.skin){s.v.clear();s.t.clear();}for(auto& s:J.seat)s.clear();auto& seat=J.seat;int g=0;const P o=J.at;
 auto way=[](DWORD n){return P{(((n>>16)&255)-127.5f)/127.f,(((n>>8)&255)-127.5f)/127.f,((n&255)-127.5f)/127.f}.unit();};
 auto put=[&](int s,UINT i,float up,DWORD c,float tu,float tv){s+=g;if(seat[s].empty())seat[s].assign(J.v.size(),-1);int& at=seat[s][i];if(at<0){at=int(J.skin[s].v.size());remixapi_HardcodedVertex q={};const V& v=J.v[i];const P n=way(v.n);memcpy(q.position,&v.p,12);q.position[2]+=up;memcpy(q.normal,&n,12);q.texcoord[0]=tu;q.texcoord[1]=tv;q.color=c;J.skin[s].v.push_back(q);}J.skin[s].t.push_back(UINT(at));};
 // whole tiles only: the coordinates of a piece start where the pattern repeats, so they stay small and meet at the seams
 const float ox=o.x-6*floorf(o.x/6),oy=o.y-6*floorf(o.y/6),sx=o.x-2*floorf(o.x/2),sy=o.y-2*floorf(o.y/2);
 auto wallU=[&](const V& v){return v.c[0]>-32766&&v.c[0]<-32000?(v.c[0]+32765)/256.f:(v.p.x+v.p.y+sx+sy)*.5f;};
 for(size_t t=0;t+2<J.t.size();t+=3){const UINT* i=&J.t[t];const int kind=int(J.v[i[0]].n>>24);float snow[3],white[3],s0=9,s1=-9,w0=9,w1=-9;const short c0=J.v[i[0]].c[0];g=J.shards||c0<-31000?0:bodies[J.body]->salt?6:J.lv?0:6+6*((c0*31^J.v[i[0]].c[1]*17)>>4&1);
  if(!J.shards&&c0<=-32767&&J.v[i[0]].c[1]<1000&&kind<90){const float h=(J.v[i[0]].c[1]+J.v[i[1]].c[1]+J.v[i[2]].c[1])/3000.f;if(h<.05f)continue;if(h<.62f||c0==-32767){const bool sea1=c0==-32767;for(int e=0;e<3;e++){const V& v=J.v[i[e]];put(4,i[e],0,sea1?col(.60f,.635f,.65f,sat(v.c[1]*.0024f)):col(.44f,.485f,.50f,sat(v.c[1]*.0024f)),(v.p.x+ox)/6,(v.p.y+oy)/6);}continue;}}      // a hole closes: ragged thin ice first
  if(kind>90&&kind<230){const bool reed=kind>160;for(int e=0;e<3;e++){snow[e]=reed?0:sat(.42f+2.0f*(((J.v[i[e]].m>>16)&255)/255.f*1.55f-.34f));s0=std::min(s0,snow[e]);s1=std::max(s1,snow[e]);}
   for(int e=0;e<3;e++){const V& v=J.v[i[e]];const float g=((v.m>>8)&255)/255.f,dry=((v.m>>24)&255)/255.f,X=v.p.x+v.p.z*.8f+sx,Y=v.p.y-v.p.z*.6f+sy;if(s0>.99f){put(2,i[e],0,col(.97f*T_ground,.97f*T_ground,.98f*T_ground),X*.5f,Y*.5f);continue;}
    const float k=(.55f+.45f*dry)*(.75f+.5f*hash(i[e]*7919u));put(3,i[e],0,reed?col(.60f*(.45f+.7f*g),.50f*(.45f+.7f*g),.35f*(.45f+.7f*g)):col((.20f+.14f*g)*k,(.195f+.13f*g)*k,(.19f+.12f*g)*k),0,0);if(s1>.25f)put(5,i[e],.006f,col(.97f*T_ground,.97f*T_ground,.98f*T_ground,snow[e]),X*.5f,Y*.5f);}continue;}
  if(kind>=230){const P n=way(J.v[i[0]].n);P a={-n.y,n.x,0};a=a.unit();const int least=std::min(std::min(J.v[i[0]].c[1],J.v[i[1]].c[1]),J.v[i[2]].c[1]),most1=std::max(std::max(J.v[i[0]].c[1],J.v[i[1]].c[1]),J.v[i[2]].c[1]);
   if(kind>=240&&kind<250&&c0<-31000&&least<1000){if(most1>60)for(int e=0;e<3;e++){const V& v=J.v[i[e]];const float g=((v.m>>8)&255)/255.f,k=.72f+.27f*g;put(5,i[e],0,col(k*.95f,k*.985f,k,sat(v.c[1]*.0022f)),wallU(v),v.p.z*.5f+.13f);}continue;}      // its edge: a mask eats it
   for(int e=0;e<3;e++){const V& v=J.v[i[e]];const float g=((v.m>>8)&255)/255.f,k=.50f+.50f*g;if(kind>=240&&kind<250)put(2,i[e],0,col((.72f+.27f*g)*.95f,(.72f+.27f*g)*.985f,.72f+.27f*g),wallU(v),v.p.z*.5f+.13f);else if(kind<250)put(1,i[e],0,col(.94f,.98f,1),v.p.dot(a)*.9f,v.p.z*.06f);else put(1,i[e],0,col(k*.94f,k,k*.99f),v.p.dot(a)*.05f,v.p.z*1.1f);}continue;}      // stretched along the plate: layers
  for(int e=0;e<3;e++){const DWORD m=J.v[i[e]].m;snow[e]=sat(.42f+2.0f*(((m>>16)&255)/255.f*1.55f-.34f));white[e]=sat(((m>>8)&255)/255.f*1.7f-.50f+(m&255)/255.f*1.4f);s0=std::min(s0,snow[e]);s1=std::max(s1,snow[e]);w0=std::min(w0,white[e]);w1=std::max(w1,white[e]);}
  const bool far1=J.lv>1;const float sm=(snow[0]+snow[1]+snow[2])/3,wm=(white[0]+white[1]+white[2])/3;const bool all=far1?sm>.5f:s0>.99f,some=!all&&!far1&&s1>.25f,pale=far1?wm>.5f:w0>.99f,part=!pale&&!far1&&w1>.25f;       // the masks never fall below one quarter: full cover has no holes, so the two kinds of triangle meet unseen
  for(int e=0;e<3;e++){const V& v=J.v[i[e]];const float dry=((v.m>>24)&255)/255.f,k=.55f+.45f*dry,kw=(.80f+.20f*dry)*(.50f+.50f*smooth(white[e]*1.25f-.2f)),X=v.p.x+(J.shards?v.c[0]*.001f:0),Y=v.p.y+(J.shards?v.c[1]*.001f:0);
   if(all){put(2,i[e],.005f,col(.97f*T_ground,.97f*T_ground,.98f*T_ground),(X+sx)*.5f,(Y+sy)*.5f);continue;}
   if(pale&&g&&bodies[J.body]->salt)put(2,i[e],.0015f,col(.74f*kw,.775f*kw,.79f*kw),(X+sx)*.5f,(Y+sy)*.5f);      // a pancake is grey snow ice
   else if(pale)put(1,i[e],.0015f,col(kw*.95f,kw*.985f,kw),(X+ox)/6,(Y+oy)/6);else put(0,i[e],0,col(k,k,k),(X+ox)/6,(Y+oy)/6);
   if(part)put(4,i[e],.0015f,col(kw*.95f,kw*.985f,kw,white[e]),(X+ox)/6,(Y+oy)/6);
   if(some)put(5,i[e],.005f,col(.97f*T_ground,.97f*T_ground,.98f*T_ground,snow[e]),(X+sx)*.5f,(Y+sy)*.5f);}}
}
static remixapi_MaterialHandle stuff[5]={};              // black ice, white ice, the same with a mask, stones and reeds, snow with a grainy mask
static bool materials(int most=99){
 static const wchar_t* leaf[3][3]={{L"VIWinter\\pond_a.dds",L"VIWinter\\pond_n.dds",L"VIWinter\\pond_r.dds"},{L"VIWinter\\pondw_a.dds",L"VIWinter\\pond_n.dds",L"VIWinter\\pondw_r.dds"},{L"VIWinter\\drift_a.dds",L"VIWinter\\ground_n.dds",L"VIWinter\\ground_r.dds"}};
 for(int m=0;m<5;m++)if(!stuff[m]){if(most--<=0)return false;static wchar_t file[5][3][MAX_PATH*2];const int k=m==4?2:m?1:0;
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.metallicTexture=op.heightTexture=op.roughnessTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.85f;op.alphaTestType=7;op.useDrawCallAlphaState=TRUE;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365766000000ull+m;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
  if(m!=3){op.roughnessTexture=SnowStuff::file(file[m][2],leaf[k][2]);mi.albedoTexture=SnowStuff::file(file[m][0],leaf[k][0]);mi.normalTexture=SnowStuff::file(file[m][1],leaf[k][1]);op.roughnessConstant=k?.55f:.08f;}
  if(g_rx->CreateMaterial(&mi,&stuff[m])!=REMIXAPI_ERROR_CODE_SUCCESS){stuff[m]=nullptr;return false;}}
 return true;
}
static void bury(Tile& t){for(auto h:{t.h,t.edge,t.loose[0],t.loose[1]})if(h)Coat::grave.push_back({Coat::tick,h});t.h=t.edge=t.loose[0]=t.loose[1]=nullptr;}
static void make(Job& J,int from,std::initializer_list<int> which,int plain,remixapi_MeshHandle& h){
 static UINT serial=0;remixapi_MeshInfoSurfaceTriangles tri[6]={};UINT n=0;for(int s:which){auto& q=J.skin[from+s];if(q.t.empty())continue;auto& a=tri[n++];a.vertices_values=q.v.data();a.vertices_count=q.v.size();a.indices_values=q.t.data();a.indices_count=q.t.size();a.material=s==0?stuff[0]:s==1?stuff[1]:s==2?GroundShade::mat[plain]:s==3?stuff[3]:s==4?stuff[2]:stuff[4];}
 h=nullptr;if(!n)return;remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365700000000ull+(++serial);me.surfaces_count=n;me.surfaces_values=tri;if(g_rx->CreateMesh(&me,&h)!=REMIXAPI_ERROR_CODE_SUCCESS)h=nullptr;}
static void cast(Tile& t){
 if(!g_rx||!GroundShade::materials()||!materials())return;const int plain=t.lv?8:0;bury(t);if(bodies[t.body]->salt){make(job,0,{0,1,2,3,4,5},plain,t.edge);make(job,6,{0,1,2,3,4,5},plain,t.loose[0]);return;}make(job,0,{0,1,2,3},plain,t.h);make(job,0,{4,5},plain,t.edge);for(int g=0;g<2;g++)make(job,6+6*g,{0,1,2,3,4,5},plain,t.loose[g]);
}
static void missed(){for(auto& t:tiles)if(t.nt&&!t.h&&(!t.vb||!t.ib))t.built=false;}      // pieces there was no memory for
static void coast(Job&);static void chartSea(Body&);static void beginSea();                                     // Shore.h
static DWORD WINAPI work(void*){
 Short::guard("ice",[]{for(;;){WaitForSingleObject(bell,INFINITE);if(state!=1)continue;const double t0=nowMs();Body& b=*bodies[job.body];try{if(!b.ready){if(b.salt)chartSea(b);else chart(b);}if(b.ready==1){if(b.salt)coast(job);else build(job);if(rxNow)skins(job);}else{job.v.clear();job.t.clear();}buildMs+=nowMs()-t0;built++;InterlockedExchange(&state,2);}catch(const std::bad_alloc&){std::vector<V>().swap(job.v);std::vector<UINT>().swap(job.t);Short::hit("ice");InterlockedExchange(&state,0);}}});return 0;
}
static bool knew=false;
static void begin(){
 begun=true;knew=Snow::Land::court;for(auto& s:Snow::Waters::sheets){const bool old=Snow::Waters::atCourt(s.x0,s.y0,s.x1,s.y1);Body* in=nullptr;for(auto b:bodies)if(b->fountain==old&&fabsf(b->z-s.z)<.05f&&s.x0<b->x1+2.5f&&s.x1>b->x0-2.5f&&s.y0<b->y1+2.5f&&s.y1>b->y0-2.5f)in=b;
  if(!in){in=new Body{s.x0,s.y0,s.x1,s.y1,s.z};in->fountain=old;bodies.push_back(in);}in->part.push_back(s);in->x0=std::min(in->x0,s.x0);in->y0=std::min(in->y0,s.y0);in->x1=std::max(in->x1,s.x1);in->y1=std::max(in->y1,s.y1);}
 for(auto b:bodies){b->x0=floorf((b->x0+2319.75f)*2)*.5f-2319.75f-1;b->y0=floorf((b->y0+1199.75f)*2)*.5f-1199.75f-1;b->x1+=1;b->y1+=1;}      // on the grid of the survey, a metre of land round it
 beginSea();bell=CreateEventA(nullptr,FALSE,FALSE,nullptr);if(HANDLE h=CreateThread(nullptr,1<<18,work,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr)){SetThreadPriority(h,THREAD_PRIORITY_BELOW_NORMAL);CloseHandle(h);}Log("frozen water: %u bodies of water",UINT(bodies.size()));
}
static void drop(Tile& t){bury(t);if(t.vb)t.vb->Release();if(t.ib)t.ib->Release();t.vb=nullptr;t.ib=nullptr;}
static void clear(){for(auto& t:tiles)drop(t);tiles.clear();}
// The old fountain of the sunken court lies where our rink is. The list of waters is made once, and in Snow1710 it was made before anybody had asked for the rink (HUD hidden from the
// start): two frozen sheets hung over the ice for the whole session, skaters broke floes out of them. So the rink is asked for at every picture, and what was there goes at once.
static bool barred(const Body& b){return b.fountain&&(T_rinkdry>.5f?Snow::Land::court:knew);}      // knew = what was known when the list was made: the old way
static void sweep();                                      // Floes.h
static int level(float d,int was){return d<(was==0?36:32)?0:d<(was>=0&&was<2?96:90)?1:2;}
static void floes(IDirect3DDevice9*,bool);static void floesDraw(IDirect3DDevice9*);static void floesPlace(unsigned);static void floesReport();static P at0={0,0,0};      // Floes.h
static void tick(IDirect3DDevice9* d,bool rx){
 static float deepAt=0;if(T_water<.5f||!Snow::Waters::wanted()){if(!tiles.empty())clear();return;}if(!begun)begin();if(bodies.empty())return;sweep();
 if(rx!=rxNow){if(state!=0){if(state==2)InterlockedExchange(&state,0);return;}clear();rxNow=rx;SIDE=rx?32.f:16.f;}
 static UINT turn=0;turn++;if(!rx&&turn%300==0)missed();floes(d,rx);
 if(state==2){                                              // one finished piece goes to the card
  const double t0=nowMs();Tile* t=nullptr;for(auto& q:tiles)if(q.body==job.body&&q.x==job.x&&q.y==job.y)t=&q;
  if(t){drop(*t);t->built=t->wish==job.wish;t->urgent=!t->built;t->lv=job.lv;t->at=job.at;t->nv=UINT(job.v.size());t->nt=UINT(job.t.size()/3);void* p;
   if(t->nt&&rx){cast(*t);if(laid)laid(*t);}else if(t->nt){if(SUCCEEDED(Raw::of(d)->CreateVertexBuffer(t->nv*sizeof(V),D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&t->vb,nullptr))&&SUCCEEDED(t->vb->Lock(0,0,&p,0))){memcpy(p,job.v.data(),t->nv*sizeof(V));t->vb->Unlock();}
    const bool small16=t->nv<65536;if(SUCCEEDED(Raw::of(d)->CreateIndexBuffer(t->nt*(small16?6:12),D3DUSAGE_WRITEONLY,small16?D3DFMT_INDEX16:D3DFMT_INDEX32,D3DPOOL_MANAGED,&t->ib,nullptr))&&SUCCEEDED(t->ib->Lock(0,0,&p,0))){if(small16)for(UINT i=0;i<t->nt*3;i++)((WORD*)p)[i]=WORD(job.t[i]);else memcpy(p,job.t.data(),t->nt*12);t->ib->Unlock();}}}
  upMost=std::max(upMost,nowMs()-t0);InterlockedExchange(&state,0);
 }
 if(state!=0)return;static bool idle=false;
 if((tiles.empty()&&(turn&15))||(idle&&(turn&3)&&holes.empty()))return;
 if(!(turn&255))for(int k=0;k<int(bodies.size());k++){Body& b=*bodies[k];if(!b.salt||!b.ready)continue;bool used=false;for(auto& t:tiles)used|=t.body==k;if(!used){std::vector<short>().swap(b.shore);std::vector<BYTE>().swap(b.land);std::vector<Body::Edge>().swap(b.edge);std::vector<P>().swap(b.post);std::vector<short>().swap(b.crust);std::vector<BYTE>().swap(b.known);std::vector<BYTE>().swap(b.rest);b.ready=0;}}
 if(fabsf(Snow::amount-deepAt)>.03f){deepAt=Snow::amount;for(auto& t:tiles)t.built=false;}          // more snow: laid anew, one after another, the old one stays until then
 float best=1e9f;int pick=-1;struct{int body,x,y,lv;UINT wish;}want={};const P e=f.cam;
 for(int k=0;k<int(bodies.size());k++){const Body& b=*bodies[k];if(b.fountain&&barred(b))continue;const float dx=std::max(0.f,std::max(b.x0-e.x,e.x-b.x1)),dy=std::max(0.f,std::max(b.y0-e.y,e.y-b.y1));const float most=b.salt?(rx?110.f:190.f):FARTHEST;if(dx*dx+dy*dy>most*most)continue;
  const float W=wide(b);const int nx=int((b.x1-b.x0)/W)+!b.salt,ny=int((b.y1-b.y0)/W)+!b.salt;
  for(int y=0;y<ny;y++)for(int x=0;x<nx;x++){const float cx=b.x0+(x+.5f)*W,cy=b.y0+(y+.5f)*W,r=std::max(0.f,sqrtf(sq(cx-e.x)+sq(cy-e.y))-W*.5f);if(r>most)continue;
   Tile* t=nullptr;for(auto& q:tiles)if(q.body==k&&q.x==x&&q.y==y){t=&q;break;}if(!t){tiles.push_back({k,x,y,-1});t=&tiles.back();t->at={b.x0+x*W,b.y0+y*W,b.z};}t->seen=GetTickCount();
   const int lv=level(b.salt?r*(rx?2.4f:1.35f):r,t->lv);if(t->built&&t->lv==lv)continue;const float need=t->urgent&&t->lv==lv?r*.01f-1:r+(t->lv>=0?30.f:0.f);if(need<best){best=need;pick=1;want.body=k;want.x=x;want.y=y;want.lv=lv;want.wish=t->wish;}}}
 for(size_t i=0;i<tiles.size();)if(GetTickCount()-tiles[i].seen>6000){drop(tiles[i]);tiles[i]=tiles.back();tiles.pop_back();}else i++;
 idle=pick<0;if(pick>=0){job.body=want.body;job.x=want.x;job.y=want.y;job.lv=want.lv;job.deep=Snow::amount;job.wish=want.wish;job.now=f.time;job.holes.clear();{const Body& b=*bodies[want.body];const float X=b.x0+want.x*SIDE,Y=b.y0+want.y*SIDE;for(auto& h:holes)if(!b.salt&&h.body==want.body&&h.x+h.r+7>X&&h.x-h.r-7<X+SIDE&&h.y+h.r+7>Y&&h.y-h.r-7<Y+SIDE)job.holes.push_back(h);}InterlockedExchange(&state,1);SetEvent(bell);}
}
static UINT placed=0,looks=0;
static void placeAll(){
 if(!rxNow||tiles.empty())return;const unsigned kind=REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP;Keep::now=true;looks++;
 for(auto& t:tiles){if(!t.h&&!t.edge&&!t.loose[0]&&!t.loose[1])continue;const P v=t.at+P{SIDE*.5f,SIDE*.5f,0}-f.cam;const float front=v.dot(f.dir),r=SIDE*.75f;if(front<-r-8||fabsf(v.dot(right))>r*1.3f+1.6f*std::max(front,0.f)+6)continue;
  const Item at{{t.at.x,t.at.y,t.at.z},1,0,1,0};g_solidMesh=true;if(t.h){place(t.h,7,at,nullptr,kind);placed++;}g_solidMesh=false;if(t.edge){place(t.edge,7,at,nullptr,kind);placed++;}
  // The loose plates of a piece in two groups, each rides the swell of its own spot.
  for(int g=0;g<2;g++)if(t.loose[g]){Item to=at;const float x=t.at.x+SIDE*(.35f+.3f*g),y=t.at.y+SIDE*(.6f-.2f*g),A=sea(),q=f.time;if(bodies[t.body]->salt)to.at.z+=A+waves.level(x,y);to.at.z+=A*(.6f*sinf(x*.62f+y*.31f+q*1.15f)+.4f*sinf(-x*.27f+y*.55f+q*.83f+1.7f));to.at.x+=.16f*sinf(q*.045f+x*.05f+y*.11f);to.at.y+=.16f*cosf(q*.037f+x*.13f-y*.04f);place(t.loose[g],7,to,nullptr,kind);placed++;}}
 floesPlace(kind);
 Keep::now=false;
}
static bool busy(){for(auto& t:tiles)if(!t.built)return true;return state!=0;}
static IDirect3DVertexShader9* vsh=nullptr;static IDirect3DPixelShader9* psh=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static IDirect3DTexture9* ice=nullptr;
static int tries=0;
static void lose(){if(ice)ice->Release();ice=nullptr;tries=0;if(!rxNow)missed();}
static bool program(IDirect3DDevice9* d){
 static int tried=0;if(vsh&&psh&&decl){if(!ice){if(tries<40){tries++;ice=readDDS(d,"ice_ff.dds",true);}}return ice!=nullptr;}if(tried==life)return false;tried=life;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* v=R"(row_major float4x4 VP:register(c0);float4 O:register(c7);float4 sea:register(c8);float4 net:register(c9);float4 node[9]:register(c10);      // O.w = 1 the sea; net: corner, 1 = the game told us its waves
 float at4(float k){float r=floor(k*.25);float4 q=node[r];return dot(q,step(abs(k-r*4-float4(0,1,2,3)),.5));}
 float wave(float2 p){float2 u=(p-net.xy)*.2,i=clamp(floor(u),0,4),t=saturate(u-i);float2 e=abs(u-2.5);float k=i.x+6*i.y;return saturate((2.5-max(e.x,e.y))*2)*lerp(lerp(at4(k),at4(k+1),t.x),lerp(at4(k+6),at4(k+7),t.x),t.y);}
 struct Out{float4 p:POSITION;float4 m:COLOR0;float4 n:TEXCOORD0;float3 world:TEXCOORD1;float heal:TEXCOORD2;};
 // c: loose plates know their middle and ride the swell on it; the pictures on them stay where they were (world), only the corner moves.
 Out main(float3 p:POSITION,float4 n:NORMAL,float4 m:COLOR0,float2 c:TEXCOORD0){
  Out o;float3 w=p+O.xyz,N=n.xyz*2-1;o.world=w;o.heal=1;
  if(sea.w>.5)o.world.xy+=c*.001;
  else if(c.x<-32766.5&&c.x>-32767.5){o.heal=c.y*.001;w.z+=sea.y;[branch]if(net.z>.5)w.z+=wave(w.xy);w.z+=sea.y*(.6*sin(dot(w.xy,float2(.62,.31))+sea.x*1.15)+.4*sin(dot(w.xy,float2(-.27,.55))+sea.x*.83+1.7));}      // slush of the sea
  else if(c.x<-32000)o.heal=c.y*.001;
  else{
   float2 C=O.xy+c*.00125,q=w.xy-C;float own=frac(dot(c,float2(.0131,.0177)))*6.283,a=dot(C,float2(.62,.31))+sea.x*1.15,b=dot(C,float2(-.27,.55))+sea.x*.83+1.7,s=.03*sin(sea.x*.05+own);
   float2 g=sea.y*(.6*cos(a)*float2(.62,.31)+.4*cos(b)*float2(-.27,.55)+.8*float2(sin(sea.x*1.31+own),cos(sea.x*1.07+own*1.7)));
   w.xy=C+float2(q.x-q.y*s,q.y+q.x*s)+sea.z*float2(sin(sea.x*.045+dot(C,float2(.05,.11))),cos(sea.x*.037+dot(C,float2(.13,-.04))));
   w.z+=O.w*sea.y;[branch]if(net.z*O.w>.5){float h=wave(C);g+=float2(wave(C+float2(1.2,0))-h,wave(C+float2(0,1.2))-h)*.7;w.z+=h;}
   w.z+=sea.y*(.6*sin(a)+.4*sin(b)+.3*sin(sea.x*1.9+own))+dot(g,q);N=normalize(N-float3(g*N.z,0));}
  o.p=mul(float4(w,1),VP);o.m=m;o.n=float4(N,n.w);return o;})";
 static const std::string whole=std::string(Lamps::read)+Sun::read+GroundShade::snowDay+R"(
 sampler2D snow:register(s0);sampler2D city:register(s1);sampler2D ice:register(s2);
 float4 eye:register(c0);float4 style:register(c1);float4 far:register(c2);float4 glow:register(c4);
 static const float3 L=float3(-.446,.603,.661);
 float vn(float2 p){float2 i=floor(p),f=p-i;f*=f*(3-2*f);float4 X=i.x+float4(0,1,0,1),Y=i.y+float4(0,0,1,1);X-=97*floor(X/97);Y-=89*floor(Y/89);float4 a=frac(X*.1031+.013),b=frac(Y*.1137+.071),d=a*(b+33.33)+b*(a+33.33)+a*(a+33.33);a+=d;b+=d;float4 k=frac((a+b)*a);return lerp(lerp(k.x,k.y,f.x),lerp(k.z,k.w,f.x),f.y);}
 float around(float3 p,float3 x,float3 y,float3 w,float k){p*=k;x*=k;y*=k;return w.x*tex2Dgrad(ice,p.yz,x.yz,y.yz).a+w.y*tex2Dgrad(ice,p.xz,x.xz,y.xz).a+w.z*tex2Dgrad(ice,p.xy,x.xy,y.xy).a;}
 float4 main(float4 m:COLOR0,float4 n4:TEXCOORD0,float3 world:TEXCOORD1,float heal:TEXCOORD2,float2 pixel:VPOS):COLOR0{
  float3 v=world-eye.xyz,n=normalize(n4.xyz);float d=length(v),night=eye.w,side=n4.w;v/=d;float close=saturate(1.3-d*.05),stone=step(.4,side)*step(side,.6),reed=step(.65,side)*step(side,.85);side=step(.9,side);float runs=side*step(n4.w,.975);
  float4 shone=sunlit(world,n);                                              // asked first: further down no register is free
  float2 at=world.xy*(1./6),e=float2(1./512,0);float4 i0=tex2D(ice,at),i1=tex2D(ice,at*3.7+.31);
  // Snow on the ice ends in a ragged edge of grains, not in a veil.
  float2 uv=world.xy*.5;float4 g0=tex2D(snow,uv),g1=tex2D(snow,float2(uv.x*.7986-uv.y*.6018,uv.x*.6018+uv.y*.7986)*3.7);
  float cover=m.r*1.55-.34+(i0.a-.5)*.42+(i1.a-.5)*.13+(g1.r-.5)*.10*close;float2 wx=ddx(world.xy),wy=ddy(world.xy);float cx=ddx(cover),cy=ddy(cover),det=wx.x*wy.y-wx.y*wy.x;det=abs(det)<1e-9?1e-9:det;
  float2 slope=float2(cx*wy.y-cy*wx.y,cy*wx.x-cx*wy.x)/det;                 // which way the drift ends: its edge is one to three centimetres high
  float s=saturate(cover/max(fwidth(cover)*1.2,.07))*(1-side)*(1-reed),lip=saturate(1-cover*2.6)*s*saturate(1.4-d*.04);
  // Ripples the wind has left: crests across it, twenty centimetres apart, never quite straight.
  const float2 W=float2(.83,.56);float ph=dot(world.xy,W)*27+13*vn(world.xy*.8)+5.5*vn(world.xy*2.3+7),rip=saturate(cover*1.6-.25)*step(m.g,.998)*smoothstep(.45,.80,vn(world.xy*.45+20))*saturate(1.5-d*.045)*s;float2 ripple=W*cos(ph+.6*sin(ph))*.12*rip;
  float w=saturate(m.g*1.5-.25+(i0.a-.5)*.8+(i0.g-.45)*.6),g=saturate(m.b*1.5-.25+(i1.a-.5)*.7);
  // Looking into clear ice: the same cracks again and again at greater depth, so that they stand in it like walls.
  float2 bend=v.xy/1.31,run=bend/sqrt(1-dot(bend,bend));float crack=saturate(i0.r*1.7-.30),cloud=min(i0.g,.5),bubble=saturate(i0.g*2.6-1.45),sheet=0;
  // One soft pale sheet below each crack: four looks, each blurred more than the last and shifted from pixel to pixel, so none shows as a line.
  float dither=frac(52.9829*frac(dot(pixel,float2(.06711,.00584))))-.5;
  [unroll]for(int k=1;k<5;k++){float t=k+dither;float4 q=tex2Dbias(ice,float4(at+run*(t*.024+t*t*.006)*(1./6),0,k*.55+.6));sheet+=saturate(q.r*1.9)*(.40-.07*k);bubble=max(bubble,saturate(tex2D(ice,at+run*k*.030*(1./6)+k*.37).g*2.6-1.45)*(.62-.13*k));}
  float dust=smoothstep(.50,.72,tex2D(ice,at*.17+.4).a+.25*(i1.a-.5))*saturate(tex2Dbias(ice,float4(at,0,3.2)).r*5-.25)*saturate(i1.a*2.2-.55)*(1-side);
  float h1=tex2D(ice,at+e).b-i0.b,h2=tex2D(ice,at+e.yx).b-i0.b;float2 bump=-float2(h1,h2)*lerp(.10,.55,w)*close;
  float3 nn=normalize(n+float3(bump*(1-s),0)+float3(((g0.ag*2-1)*lerp(.12,.20,close)+(g1.ag*2-1)*.24*close)*s-slope*.075*lip-ripple,0)*(1-side)*(1-reed));
  // Light, as on the snow of the streets.
  // Spray ice bulges every way: its picture comes from three sides, or it would be drawn out like hair where the surface turns.
  float3 px=float3(wx,ddx(world.z)),py=float3(wy,ddy(world.z)),W3=n*n;W3*=W3;W3/=W3.x+W3.y+W3.z;float knob=.5,fine=.5,film=.5;
  [branch]if(runs>.5){float3 T3=float3(-n.y,n.x,0)/max(length(n.xy),.05);knob=around(world,px,py,W3,.9);nn=normalize(nn+(T3*(knob-around(world+T3*.006,px,py,W3,.9))+float3(0,0,knob-around(world+float3(0,0,.006),px,py,W3,.9)))*1.0*close);fine=around(world,px,py,W3,2.7);film=around(world+.37,px,py,W3,4.3);}
  float up=.5+.5*nn.z,raw=dot(nn,L),sun=saturate((raw+.30)/1.30)*.94,sky=1-.35*g*(1-i1.a);
  float3 day=snowDay(up,sun,sky,1)*(1+sunShade.w);
  float3 dark=snowNight(up,sun)*lerp(.45,1,sky);
  day*=shone.rgb;dark*=shone.rgb;
  float4 lamp=snowLamp(world,nn,glow.x*lerp(.5,1,sky),night);float3 light=lerp(day,dark+lamp.rgb*lamp.w,night);
  // Clear black ice over dark water, white ice full of air, frozen slush, snow.
  float3 o=lerp(float3(.022,.036,.043),float3(.105,.145,.160),cloud*cloud*2.2);o+=float3(.33,.425,.455)*saturate(sheet)*.95+float3(.56,.66,.70)*crack*.85+float3(.46,.55,.58)*bubble*close*.75;
  o=lerp(o,float3(.500,.560,.590)*(.80+.40*i0.g)+crack*.10,w);o=lerp(o,float3(.60,.635,.655)*(.72+.5*i1.a),g);
  float2 q5=float2(dot(world.xy,normalize(float2(-n.y,n.x)+1e-4)),world.z),qx=ddx(q5),qy=ddy(q5);
  float thin=1;[branch]if(side>.5){                                                  // a broken edge: ice grew downwards, so its layers lie flat; white above, clear and green-blue below
   const float2 k1=float2(.10,2.3),k2=float2(.45,5.1);thin=lerp(1,saturate(heal*2.6-1.25*film+.12)*(.55+.45*heal),runs);float a1=tex2Dgrad(ice,q5*k1,qx*k1,qy*k1).a,a2=tex2Dgrad(ice,q5*k2+.3,qx*k2,qy*k2).a;
   float b1=tex2Dgrad(ice,q5*1.3,qx*1.3,qy*1.3).a;o=lerp(float3(.20,.315,.345),float3(.62,.72,.75),saturate(m.g*.75+(a1-.5)*1.5+(a2-.5)*.7))*(.80+.4*b1);o=lerp(o,lerp(float3(.50,.575,.605),float3(.90,.92,.932),saturate(m.g*.95+(knob-.5)*.60+(fine-.5)*.45))*(.86+.28*film),runs);}
  o=lerp(o,float3(.70,.735,.755),saturate(m.r*1.5-.05)*.30*(.5+i1.a)*(1-side));        // a breath of powder round every drift
  o=lerp(o,float3(.80,.825,.84),dust*.8);
  // A hole freezing over: long thin crystals grow out from the rim, between them open water; the new ice is black and clear.
  float grown=heal*1.30-.10-(.55*i1.a+.45*tex2D(ice,at*float2(1.9,.55)+.7).a)*.62,young=saturate(1.15-heal*1.15)*step(heal,.999)*(1-runs);o=lerp(o,lerp(float3(.020,.033,.039)+float3(.30,.36,.385)*saturate(1-abs(grown*7-.5))*(.35+.65*i1.a),float3(.375,.420,.440)*(.66+.34*i0.a+.26*i1.a)*lerp(.72,1,saturate(heal*1.3-.15)),g),young);
  o*=lerp(1,float3(.40,.45,.48),(1-m.a)*(1-side*.5));                     // where water washes over the rim
  [branch]if(stone>.5){float2 k3=(world.xy+world.z*float2(.83,-.61))*.55;float a3=tex2Dgrad(ice,k3,ddx(world.xy)*.55,ddy(world.xy)*.55).a;o=float3(.255,.247,.238)*(.55+.9*m.g)*(.50+1.0*a3);}o=lerp(o,float3(.50,.415,.285)*(.35+.9*m.g),reed);
  o=lerp(o,float3(.925,.935,.945)*(1+(g0.r-.5)*.14+(g1.r-.5)*.10*close+.05*rip*sin(ph)),s)*(1-.16*lip);o*=(1-.45*smoothstep(-.20,0,cover)*(1-s)*(1-side)*(1-reed)*(1-stone)*step(.999,heal));o*=light;
  // Mirror: sharp in clear ice, a dull shine on white ice, none on snow.
  float rough=saturate(w*.8+g),F=.022+.978*pow(1-saturate(dot(nn,-v)),5);F*=(1-s)*(1-.62*rough)*(1-.6*side*(1-.5*runs))*(1-reed)*(1-.8*stone)*(1-dust);
  float3 mirror=lerp(float3(.66,.70,.74),float3(.10,.12,.16),night);
  if(style.y>.5){
   float2 a=(pixel+.5)*style.zw;float turned=2*far.x-a.y;float2 q=float2(a.x+nn.x*.10,clamp(turned+nn.y*.05,.012,max(far.x-.004,.02)));float3 clear=tex2Dlod(city,float4(q,0,0)).rgb,wide=0;
   [unroll]for(int i4=0;i4<4;i4++)wide+=tex2Dlod(city,float4(q.x+(i4%2-.5)*.022,clamp(q.y+(i4-1.5)*.034,.012,max(far.x-.004,.02)),0,0)).rgb*.25;
   mirror=lerp(mirror,lerp(clear,wide,saturate(rough+.35)),saturate(turned*9));}
  o=lerp(o,mirror,F);float3 h=normalize(L-v);o+=(1-night)*style.x*shone.w*(1-s)*pow(saturate(dot(nn,h)),lerp(420,40,rough))*.5;
  float haze=1-exp2(-max(0,d-6)*(.0085+.006*night));float3 air=lerp(float3(.60,.64,.68),float3(.125,.145,.180),night);
  if(style.y>.5){float3 s0=0;float w0=0;[unroll]for(int i3=0;i3<6;i3++){float3 q=tex2Dlod(city,float4(.08+.168*i3,saturate(far.x-.02-.025*(i3%2)),0,0)).rgb;float k=.05+dot(q,.3333);k*=k;s0+=q*k;w0+=k;}air=lerp(air,s0/w0,.85);}
  return float4(lerp(o,air,haze),(1-smoothstep(far.y-50,far.y-5,d))*lerp(1,saturate(grown*9),step(heal,.999)*(1-runs))*thin);
 })";const char* p=whole.c_str();bool ok=true;
 for(int i=0;i<2;i++){ID3DBlob *code=nullptr,*err=nullptr;const char* s=i?p:v;if(FAILED(cc(s,strlen(s),"frozen",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&code,&err))){Log("frozen water shader: %s",err?(const char*)err->GetBufferPointer():"?");ok=false;if(err)err->Release();break;}
  if(err)err->Release();ok&=SUCCEEDED(i?d->CreatePixelShader((const DWORD*)code->GetBufferPointer(),&psh):d->CreateVertexShader((const DWORD*)code->GetBufferPointer(),&vsh));code->Release();}
 FreeLibrary(lib);D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_NORMAL,0},{0,16,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,20,D3DDECLTYPE_SHORT2,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
 ok&=SUCCEEDED(d->CreateVertexDeclaration(el,&decl));Log("frozen water shader ready %d",ok);return false;
}
static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* back,float horizon,bool sampled){
 if(rxNow||tiles.empty()||!program(d)||!GroundShade::snow)return;const double t0=nowMs();
 Lamps::bind(d);d->SetVertexDeclaration(decl);d->SetVertexShader(vsh);d->SetPixelShader(psh);d->SetTexture(0,GroundShade::snow);d->SetTexture(2,ice);
 for(int s:{0,2}){d->SetSamplerState(s,D3DSAMP_ADDRESSU,1);d->SetSamplerState(s,D3DSAMP_ADDRESSV,1);d->SetSamplerState(s,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(s,D3DSAMP_MAXANISOTROPY,8);d->SetSamplerState(s,D3DSAMP_MINFILTER,3);d->SetSamplerState(s,D3DSAMP_MAGFILTER,2);d->SetSamplerState(s,D3DSAMP_MIPFILTER,2);}
 d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 const float hz[4]={horizon,FARTHEST,0,0},mode[4]={Chunks::sunlight,sampled?1.f:0.f,1.f/g_bbW,1.f/g_bbH},g[4]={T_lamp,0,0,0};d->SetPixelShaderConstantF(2,hz,1);d->SetPixelShaderConstantF(1,mode,1);d->SetPixelShaderConstantF(4,g,1);const float move[4]={f.time,sea(),.16f,0};d->SetVertexShaderConstantF(8,move,1);const bool told=f.time-waves.at<1.5;bool netOn=false;{float q[40]={waves.x,waves.y,0,0};for(int k=0;k<36;k++)q[4+k]=waves.now(k);d->SetVertexShaderConstantF(9,q,10);}
 for(auto& t:tiles){if(!t.vb||!t.ib||!t.nt)continue;const float W=wide(*bodies[t.body]);const P v=t.at+P{W*.5f,W*.5f,0}-f.cam;const float front=v.dot(f.dir),r=W*.78f;
  if(front<-r||fabsf(v.dot(right))>r*1.3f+1.45f*std::max(front,0.f)||fabsf(v.dot(up))>r*1.3f+std::max(front,0.f))continue;
  const float o[4]={t.at.x,t.at.y,t.at.z,bodies[t.body]->salt?1.f:0.f};d->SetVertexShaderConstantF(7,o,1);const bool on=told&&o[3]>0&&t.at.x<waves.x+25&&t.at.x+W>waves.x&&t.at.y<waves.y+25&&t.at.y+W>waves.y;if(on!=netOn){netOn=on;const float q[4]={waves.x,waves.y,on?1.f:0.f,0};d->SetVertexShaderConstantF(9,q,1);}d->SetStreamSource(0,t.vb,0,sizeof(V));d->SetIndices(t.ib);d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,t.nv,0,t.nt);draws++;}
 floesDraw(d);
 d->SetTexture(2,nullptr);d->SetTexture(7,nullptr);d->SetSamplerState(0,D3DSAMP_MINFILTER,2);d->SetVertexShader(back);d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);drawMs+=nowMs()-t0;frames++;
}
static void report(){floesReport();if(waves.high>waves.low){Log("waves of the game at the shore: %.3f to %.3f m",waves.low,waves.high);waves.low=9;waves.high=-9;}if(looks){Log("frozen water: %u pieces, %.1f Remix instances a frame; %d built, %.1f ms each, hand-over %.2f ms at most",UINT(tiles.size()),placed/double(looks),built,built?buildMs/built:0,upMost);placed=looks=0;buildMs=upMost=0;built=0;}if(!frames)return;size_t b=0;for(auto& t:tiles)b+=t.nv*sizeof(V)+t.nt*(t.nv<65536?6:12);Log("frozen water: %u pieces, %.1f MB, %.1f drawn a frame, %.3f ms a frame; %d built, %.1f ms each, upload %.2f ms at most",UINT(tiles.size()),b/1048576.,draws/double(frames),drawMs/frames,built,built?buildMs/built:0,upMost);drawMs=buildMs=upMost=0;draws=frames=built=0;}
}
