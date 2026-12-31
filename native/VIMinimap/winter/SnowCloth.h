#pragma once
// Snow lying on a person: one thin raised layer per piece of clothing, made once from the game's own mesh in its rest pose and then
// carried by the same bones as the cloth below it. Pure arithmetic, no Direct3D (tools/winter/people_lab.cpp builds it alone).
// a = snow that fell on clothing, b = snow picked up on the ground in a fall
// (knees, forearms, front), c = powder on boots and trousers up to the depth walked through. 0..6 / 0..3 / 0..4.
namespace Cloth {
struct In{P p,n;unsigned char w[4],i[4];};
enum class Surface { Unknown, Clothing, Skin, Hair, Cap };
struct Profile{Surface type=Surface::Unknown;float top=0;bool scalp=false;};      // scalp: a head whose hair or cap is only painted on it
struct Src{std::vector<In> v;std::vector<UINT> t;bool rigid=false;P up={0,0,1};Profile profile;std::vector<float> hairUV;};
// Many heads and both hands share one draw. Bounds alone would mistake it
// for a jacket. Look for a real torso and a dense face below the crown.
// An ambiguous scalp gets no coating. Hair needs a separate crown surface.
static Profile inspect(const Src& s){
 if(s.profile.type!=Surface::Unknown)return s.profile;
 float bottom=9,top=-9,width=0,back=9,front=-9;
 int chest=0;
 for(auto& q:s.v){
  const P p=q.p;const float x=fabsf(p.x);
  bottom=std::min(bottom,p.z);top=std::max(top,p.z);width=std::max(width,x);
  back=std::min(back,p.y);front=std::max(front,p.y);
  if(p.z>.10f&&p.z<.32f&&x<.225f)chest++;
 }
 if(s.rigid)return {Surface::Clothing,top};
 if(top<.36f)return {bottom>-.40f&&top<.06f?Surface::Skin:Surface::Clothing,top};
 int face=0,roof=0;
 for(auto& q:s.v){
  const P p=q.p;
  if(p.z>.48f&&p.z<top-.06f&&p.y>.10f&&fabsf(p.x)<.035f)face++;
  if(p.z>top-.055f&&q.n.z>.3f)roof++;
 }
 const bool scalp=top>=.65f&&roof>=8&&face>=12&&chest<6;
 if(width>.26f)return {chest>=6?Surface::Clothing:Surface::Skin,top,scalp};
 if(top<.65f||width<.047f||roof<8||face>=40||size_t(face)*10>=s.v.size())return {Surface::Skin,top,scalp};
 if(top>.82f||front>.237f)return {Surface::Cap,top};
 if(width<=.165f&&back<.012f&&front>.055f)return {Surface::Hair,top};
 return {Surface::Skin,top};
}
struct Vert{P p;unsigned char w[4],i[4];short n[4];DWORD c;float u,v;};static_assert(sizeof(Vert)==40);      // c: alpha = how far inside the snow (EDGE = its limit, below it only dust), red = thickness (30 mm = 255), green = dust, blue = hollow .. crest
struct Mesh_{std::vector<Vert> v;std::vector<UINT> t;};
constexpr float EDGE=.52f,SPAN=1.25f;                         // alpha = EDGE + SPAN * field
struct Key{int a=0,b=0,c=0,s=0,still=0;bool any()const{return a||b||c;}int id()const{return a+b*8+c*64+(s<<9)+(still<<10);}};     // s = picked up lying on the back, still = number of the pose somebody lies in
struct Lying{float bone[48*12];P up;};                          // the pose of a body that does not get up: then all that points at the sky takes snow
struct Pt{P p,n;float m[3];float w[4];unsigned char i[4];};
static float ss(float a,float b,float x){x=std::min(1.f,std::max(0.f,(x-a)/(b-a)));return x*x*(3-2*x);}
static float rnd(int x,int y,int z){UINT k=UINT(x)*73856093u^UINT(y)*19349663u^UINT(z)*83492791u;k^=k>>16;k*=0x7feb352d;k^=k>>15;k*=0x846ca68b;k^=k>>16;return float(k&0xffffff)/8388608.f-1.f;}
static float noise(P p){const float fx=floorf(p.x),fy=floorf(p.y),fz=floorf(p.z);const int i=int(fx),j=int(fy),k=int(fz);float x=p.x-fx,y=p.y-fy,z=p.z-fz;x=x*x*(3-2*x);y=y*y*(3-2*y);z=z*z*(3-2*z);
 auto r=[&](int c){const float a=rnd(i,j,k+c),b=rnd(i+1,j,k+c),e=rnd(i,j+1,k+c),f=rnd(i+1,j+1,k+c);return a+(b-a)*x+(e-a)*y+(a-b-e+f)*x*y;};const float a=r(0),b=r(1);return a+(b-a)*z;}
// how readily each place takes snow, 0..1. Rest pose: z up, y forward, x to the side, origin at the pelvis, arms held out
static void masks(Pt& q,bool rigid,P up,float top,float front){
 q.m[0]=q.m[1]=q.m[2]=0;const float U=q.n.dot(up);
 if(rigid){q.m[0]=ss(.10f,.80f,U);return;}
 const float x=fabsf(q.p.x),y=q.p.y,z=q.p.z;
 if(z>.52f&&x<.17f){                                                             // head: hair and hat, never the face
  const float face=ss(.02f,.07f,y)*(1-ss(top-.085f,top-.05f,z));q.m[0]=ss(.18f,.80f,U)*(1-face);if(front<0)q.m[1]=.85f*ss(.1f,.8f,-q.n.y)*(1-face);}
 else if(z>.02f||x>.24f){
  const float back=std::max(0.f,-q.n.y)*ss(.12f,.42f,z),arm=ss(.20f,.27f,x);
  const float body=ss(.08f,.80f,U+.30f*back)*(.40f+.60f*ss(.16f,.36f,z)),sleeve=ss(.28f,.95f,U)*(1-.55f*ss(.25f,.62f,x));
  q.m[0]=body+(sleeve-body)*arm;
  q.m[1]=std::max(arm*ss(.35f,.55f,x)*(.55f+.45f*ss(-.2f,.6f,-U)),(front<0?.95f:.75f)*ss(.1f,.8f,front*q.n.y)*(1-arm)*ss(.02f,.12f,z)*(1-(front<0?0.f:ss(.36f,.5f,z))));}
 else if(z>-.80f){const float d=(z+.44f)/.13f;q.m[1]=front<0?.72f*ss(.1f,.8f,-q.n.y):ss(.0f,.7f,q.n.y)*exp2f(-d*d)+.35f*ss(.3f,.9f,q.n.y);}
 q.m[2]=z<-.35f?1.f:0.f;
}
// Legs that walked through snow: no white boots, but clumps that cling to toes, laces and hems and get rarer up the shin, to the depth walked through.
static float leg(const Pt& q,float line,float c){
 const float under=std::min(1.f,std::max(0.f,(line-q.p.z)/.13f)),h=(q.p.z+.865f)/.045f,hem=exp2f(-h*h),shoe=ss(-.875f,-.915f,q.p.z),upper=ss(.15f,.75f,q.n.z);
 return -.98f+under*(.50f+.055f*c)+.20f*hem+shoe*(.40f*upper-.10f)+.10f*std::max(0.f,q.n.y);}
// A snowball that burst: chest right and left, belly, back right, left and low, back of the head, right and left arm, right and left thigh, behind the knee.
// A lump as wide as a hand stays, thick in the middle; round it single crumbs and dust, more of both below, where it fell down along the cloth. As it wears
// off the lump gets smaller and thinner and slides, first slowly, then faster.
struct Mark{float u,v,side,R;bool on;};                       // metres right of and above the middle of the lump as it sits now
static Mark mark(const Pt& q,int hit,int wear){
 static const float at[13][4]={{},{.075f,.35f,1,.058f},{-.085f,.29f,1,.060f},{.02f,.13f,1,.058f},{.07f,.37f,-1,.060f},{-.08f,.29f,-1,.060f},{.01f,.11f,-1,.058f},{0,.68f,-1,.050f},{0,.40f,2,.052f},{0,.40f,-2,.052f},{.10f,-.22f,1,.053f},{-.10f,-.24f,1,.053f},{.10f,-.30f,-1,.053f}};
 const float* c=at[hit];const float W=float(wear);Mark m={0,q.p.z-c[1]+.003f*W+.0017f*W*W,0,c[3]*(1-.095f*W),true};
 if(fabsf(c[2])>1.5f){m.side=q.n.x*(c[2]>0?1:-1);m.on=q.p.x*c[2]>=0;m.u=q.p.y;}else{m.side=q.n.y*c[2];m.u=q.p.x-c[0];}
 if(q.p.z>.56f&&hit!=7||q.p.z<.50f&&hit==7)m.on=false;return m;}
static float burst(const Mark& m,int hit,int wear){
 if(!m.on)return -9;const float v=m.v<0?m.v/(1.20f+.10f*wear):m.v,w=atan2f(v,m.u),d=sqrtf(m.u*m.u+v*v)/(m.R*(1+.50f*noise(P{cosf(w)*2.3f+hit*3.f,sinf(w)*2.3f,1.7f})));
 return std::min(ss(-.15f,.35f,m.side)*2-1.2f,.86f-.92f*d*sqrtf(d)-.05f*wear);}
static float fallen(const Mark& m,int wear){                    // dust round it and in a trail down the cloth
 if(!m.on)return 0;const float r=sqrtf(m.u*m.u+m.v*m.v)/m.R,e=m.u/(m.R*(.75f+.5f*ss(0,-.25f,m.v))),k=ss(-.1f,.4f,m.side)*(1-.09f*wear);
 return k*std::max(.92f*exp2f(-.62f*r*r),m.v<0?.52f*exp2f(-1.3f*e*e)*ss(-.36f,-.10f,m.v):0.f);}
// A small round body: 12 corners and 20 triangles, or with every side cut once more 42 and 80. Bent by noise it is a crumb of snow.
struct Ball_{P p[42];UINT t[240];int n=0,m=0;};
static const int ico[60]={0,11,5,0,5,1,0,1,7,0,7,10,0,10,11,1,5,9,5,11,4,11,10,2,10,7,6,7,1,8,3,9,4,3,4,2,3,2,6,3,6,8,3,8,9,4,9,5,2,4,11,6,2,10,8,6,7,9,8,1};
static const Ball_& ball(){
 static const Ball_ made=[]{Ball_ b;const float g=1.618034f;const P o[12]={{-1,g,0},{1,g,0},{-1,-g,0},{1,-g,0},{0,-1,g},{0,1,g},{0,-1,-g},{0,1,-g},{g,0,-1},{g,0,1},{-g,0,-1},{-g,0,1}};for(auto& q:o)b.p[b.n++]=q.unit();
  std::unordered_map<int,int> e;auto h=[&](int i,int j){const int key=std::min(i,j)*64+std::max(i,j);auto q=e.find(key);if(q!=e.end())return q->second;b.p[b.n]=(b.p[i]+b.p[j]).unit();e[key]=b.n;return b.n++;};
  for(int i=0;i<60;i+=3){const int x=ico[i],y=ico[i+1],z=ico[i+2],u=h(x,y),v=h(y,z),w=h(z,x);for(int q:{x,u,w,u,y,v,w,v,z,u,v,w})b.t[b.m++]=UINT(q);}return b;}();
 return made;}
// The game's mesh with its double corners joined.
static void weld(const Src& s,std::vector<Pt>& v,std::vector<UINT>& t,float& top){
 static thread_local std::vector<UINT> to;static thread_local std::unordered_map<uint64_t,UINT> at;
 v.clear();at.clear();to.resize(s.v.size());top=-9;
 for(size_t i=0;i<s.v.size();i++){const In& q=s.v[i];
  auto f=[](float a){return uint64_t(int(roundf(a*8192))&0x1fffff);};const uint64_t h=f(q.p.x)|(f(q.p.y)<<21)|(f(q.p.z)<<42);
  auto a=at.find(h);if(a==at.end()){Pt o={};o.p=q.p;o.n=q.n;float sum=0;for(int j=0;j<4;j++)sum+=q.w[j];for(int j=0;j<4;j++){o.w[j]=q.w[j]/std::max(1.f,sum);o.i[j]=q.i[j];}at[h]=to[i]=UINT(v.size());v.push_back(o);}
  else{to[i]=a->second;v[a->second].n=v[a->second].n+q.n;}
  top=std::max(top,q.p.z);}
 t.clear();for(size_t i=0;i+2<s.t.size();i+=3){const UINT a=to[s.t[i]],b=to[s.t[i+1]],c=to[s.t[i+2]];if(a==b||b==c||a==c)continue;t.push_back(a);t.push_back(b);t.push_back(c);}
}
// Splits along the longest edges until a lump of a centimetre can be shaped. edgeOf: how long an edge may stay there, 0 = never any snow, dropped.
template<class E> static void refine(std::vector<Pt>& v,std::vector<UINT>& t,E edgeOf){
 static thread_local std::vector<UINT> u;static thread_local std::unordered_map<uint64_t,UINT> mid;
 for(int pass=0;pass<6;pass++){
  u.clear();mid.clear();bool more=false;
  auto half=[&](UINT a,UINT b){const uint64_t h=(uint64_t(std::min(a,b))<<32)|std::max(a,b);auto f=mid.find(h);if(f!=mid.end())return f->second;
   Pt o={};const Pt A1=v[a],B1=v[b];o.p=(A1.p+B1.p)*.5f;o.n=(A1.n+B1.n).unit();float w[8];unsigned char id[8];int n=0;
   auto add=[&](const Pt& q){for(int j=0;j<4;j++){if(q.w[j]<=0)continue;int e=0;while(e<n&&id[e]!=q.i[j])e++;if(e==n){id[n]=q.i[j];w[n++]=0;}w[e]+=q.w[j]*.5f;}};add(A1);add(B1);
   float sum=0;for(int j=0;j<4;j++){int best=-1;for(int e=0;e<n;e++)if(w[e]>0&&(best<0||w[e]>w[best]))best=e;if(best<0){o.w[j]=0;o.i[j]=0;continue;}o.w[j]=w[best];o.i[j]=id[best];sum+=w[best];w[best]=0;}
   for(int j=0;j<4;j++)o.w[j]/=std::max(.0001f,sum);for(int j=0;j<3;j++)o.m[j]=.5f*(A1.m[j]+B1.m[j]);
   const UINT r=UINT(v.size());v.push_back(o);mid[h]=r;return r;};
  for(size_t i=0;i<t.size();i+=3){UINT q[3]={t[i],t[i+1],t[i+2]};
   const float edge=edgeOf(q,pass);if(edge<=0)continue;
   float l[3];int split=0;for(int j=0;j<3;j++){l[j]=(v[q[j]].p-v[q[(j+1)%3]].p).len();if(l[j]>edge&&pass<5)split|=1<<j;}
   if(!split||v.size()>30000){u.insert(u.end(),q,q+3);continue;}more=true;
   auto tri=[&](UINT a,UINT b,UINT c){u.push_back(a);u.push_back(b);u.push_back(c);};
   if(split==7){const UINT a=half(q[0],q[1]),b=half(q[1],q[2]),c=half(q[2],q[0]);tri(q[0],a,c);tri(a,q[1],b);tri(c,b,q[2]);tri(a,b,c);continue;}
   int r=0;while(!((split>>r)&1)||(((split>>((r+2)%3))&1)))r=(r+1)%3;const UINT a=q[r],b=q[(r+1)%3],c=q[(r+2)%3],m=half(a,b);      // edge a-b is split, c-a is not
   if((split>>((r+1)%3))&1){const UINT n=half(b,c);tri(m,b,n);tri(a,m,n);tri(a,n,c);}else{tri(a,m,c);tri(m,b,c);}}
  t.swap(u);if(!more)break;}
}
static float dice(P g,int k){return rnd(int(floorf(g.x*2000))+7*k,int(floorf(g.y*2000)),int(floorf(g.z*2000))+5*k);}      // -1..1, always the same at one spot
template<class S> static void crumb(const Pt& q,P at,P g,float size,float more,std::vector<UINT>& ix,UINT first,S put){
 const Ball_& b=ball();const float x=.5f+.5f*dice(g,1),r=size*(.7f+.6f*x)+more*x*x*x*x,sx=1+.30f*dice(g,2),sz=1+.30f*dice(g,3);const P n=q.n,o0=at+n*(r*.30f),off={float(int(floorf(g.x*2000))&63),float(int(floorf(g.y*2000))&63),float(int(floorf(g.z*2000))&63)};const bool fine=r>.0036f;
 unsigned char w4[4];int rest=255;for(int j=3;j>0;j--){w4[j]=(unsigned char)(q.w[j]*255+.5f);rest-=w4[j];}w4[0]=(unsigned char)std::max(0,rest);
 for(int j=0;j<(fine?42:12);j++){const P d=b.p[j];const float bump=1+.46f*noise(d*1.5f+off)+.24f*noise(d*3.3f+off*1.7f);P o=P{d.x*sx,d.y,d.z*sz}*(r*bump);o=o-n*(o.dot(n)*.22f);
  put(o0+o,(d*.8f+n*.35f).unit(),0xff000000u|(DWORD(160)<<16)|DWORD(std::min(255.f,std::max(0.f,(.42f+.30f*d.dot(n)+.9f*(bump-1))*255))),w4);}
 if(fine)for(int j=0;j<b.m;j++)ix.push_back(first+b.t[j]);else for(int j:ico)ix.push_back(first+UINT(j));
}
// Keep the exact vertices, weights and split seams of the game. Inserting a midpoint
// and averaging its weights bends it *away* from the skinned triangle at a moving joint.
// Reject only whole regions here. Coverage inside them is evaluated per pixel.
static void fabric(const Src& s,Key k,std::vector<Vert>& out,std::vector<UINT>& ix){
 out.clear();ix.clear();const Profile profile=inspect(s);
 const bool hair=profile.type==Surface::Hair,cap=profile.type==Surface::Cap;
 if(s.v.size()>65535||profile.type==Surface::Skin||((hair||cap)&&!k.a))return;
 std::vector<int> used(s.v.size(),-1);
 for(size_t i=0;i+2<s.t.size();i+=3){
  const P a=s.v[s.t[i]].p,b=s.v[s.t[i+1]].p,c=s.v[s.t[i+2]].p;
  if(!s.rigid){
   const float lo=std::min(a.z,std::min(b.z,c.z)),hi=std::max(a.z,std::max(b.z,c.z));
   if(hair&&hi<profile.top-.060f)continue;
   if(!(k.a&&hi>.025f)&&!(k.b&&hi>-.80f&&lo<.55f)&&!(k.c&&lo<-.51f))continue;
   if(std::min(a.x,std::min(b.x,c.x))>.43f||std::max(a.x,std::max(b.x,c.x))<-.43f)continue;
  }else if(!k.a)continue;
  for(int j=0;j<3;j++){
   const UINT index=s.t[i+j];int& u=used[index];
   if(u<0){
    const In& q=s.v[index];Vert o={};o.p=q.p;memcpy(o.w,q.w,4);memcpy(o.i,q.i,4);
    const P n=q.n.unit();o.n[0]=short(n.x*32767);o.n[1]=short(n.y*32767);o.n[2]=short(n.z*32767);o.n[3]=32767;
    o.c=0x00000080;
    // Constant per draw. No vertex threshold or interpolated outline.
    if(hair||cap){
     o.c|=(DWORD(std::min(255.f,profile.top*255+.5f))<<24)|(hair?0xff00u:0xff0000u);
     if(2*index+1<s.hairUV.size()){o.u=s.hairUV[2*index];o.v=s.hairUV[2*index+1];}
    }
    if(s.rigid)o.c|=DWORD(ss(.06f,.86f,n.dot(s.up))*255)<<16;u=int(out.size());out.push_back(o);
   }
   ix.push_back(UINT(u));
  }
 }
}
// The same, worked out per corner for Remix: alpha = one half + half of what lies there (People.h, powderReady). Everything the shader does with places is here too.
static float lies(const Src& s,const Profile& f,P p,P n,Key k){
 const float x=fabsf(p.x),z=p.z,A=k.a/6.f;
 if(f.type==Surface::Hair)return .50f*A*ss(f.top-.075f,f.top-.012f,z)*(1-ss(.055f,.090f,x))*ss(.12f,.85f,n.z);
 const float up=ss(-.18f,.90f,n.z+.17f*std::max(0.f,-n.y));
 if(f.type==Surface::Cap)return A*up*ss(f.top-.145f,f.top-.045f,z);
 if(s.rigid)return A*ss(.06f,.86f,n.dot(s.up));
 const float arm=ss(.17f,.28f,x),sleeve=1-ss(.34f,.425f,x),yoke=ss(.035f,.14f,z)*(.07f+.91f*ss(.04f,.40f,z))*(1-.38f*arm)*sleeve,neck=1-ss(.425f,.505f,z)*(1-ss(.095f,.145f,x))*ss(-.075f,-.035f,p.y);
 float m=yoke*up*neck;m=std::max(m,.83f*up*ss(.46f,.575f,z)*(1-ss(.10f,.18f,x))*ss(.080f,.135f,-p.y));m=std::max(m,.83f*up*ss(.765f,.83f,z)*(1-ss(.10f,.17f,x)));
 float fall=ss(.06f,.65f,k.s?-n.y:n.y)*sleeve*(1-ss(.39f,.51f,z))*ss(-.80f,-.54f,z);fall*=z<-.12f?.45f+.90f*exp2f(-(z+.47f)*(z+.47f)*70):.78f+.40f*arm;
 const float c=k.c/4.f,boot=std::min(1.f,c*6)*std::min(1.f,std::max(0.f,(-.985f+.45f*c-z)*11))*(.44f+.26f*c+.25f*up);
 return std::max(A*m,std::max(k.b/3.f*fall*.62f,boot));
}
// Where the picture lies: measured outward from the spine, so that it stretches along neither arm; the left side a little larger, or the back would be a mirror.
static void laid(P p,float& u,float& v){const float y=fabsf(p.y);u=((p.x<0?-1.13f*p.x:p.x)-.6f*y)*2.3f;v=(p.z-.55f*y)*2.3f;}      // |y|: on the chest the cloth falls away the other way than on the back, there the grains became streaks
static float powderShare=.66f;                                  // never a closed plate: at most four fifths of the cloth are covered, the rest shows through between the grains
// A soft decal on the actual folds. Sample the large shapes in 3D so they
// survive UV seams. Only the small breakup at the rim uses a picture.
static void bootCover(const Src& s,const Profile& f,Key k,std::vector<Vert>& out,std::vector<UINT>& ix){
 // The first cached step represents a dusting. The scripted amount is
 // rounded to quarters in People::take, with hysteresis between steps.
 const float depth=k.c==1?.15f:k.c*.25f;
 std::vector<Pt> v(s.v.size());std::vector<UINT> t=s.t;
 for(size_t i=0;i<v.size();i++){
  auto& q=v[i];const auto& a=s.v[i];q.p=a.p;q.n=a.n.unit();
  for(int j=0;j<4;j++){q.w[j]=a.w[j]/255.f;q.i[j]=a.i[j];}
 }
 refine(v,t,[&](const UINT* tri,int pass){
  const float z=std::min(v[tri[0]].p.z,std::min(v[tri[1]].p.z,v[tri[2]].p.z));
  if(z>-.985f+.45f*depth+.03f)return k.b||k.a?1e3f:0.f;
  return pass>=2?1e3f:.028f;
 });
 std::vector<Vert> base(v.size());std::vector<int> use(v.size()*4,-1);
 Key other=k;other.c=0;
 for(size_t i=0;i<v.size();i++){
  const auto& q=v[i];const P p=q.p,n=q.n;
  const float up=ss(-.18f,.90f,n.z+.17f*std::max(0.f,-n.y));
  const float toe=ss(-.065f,.09f,p.y)*ss(.80f,.91f,-p.z);
  const float reach=std::clamp((-.985f+.45f*depth-p.z)*11,0.f,1.f);
  // A vertical sole is rubbed clean first. Its upward lip keeps its cap.
  const float wear=.183f*ss(.934f,.968f,-p.z)*(1-ss(-.35f,.24f,n.z));
  const float heel=.078f*(1-toe)*(1-up)*ss(.81f,.93f,-p.z);
  const float held=.44f+.26f*depth+.25f*up+.035f*toe-heel-wear;
  const float load=std::max(lies(s,f,p,n,other),reach*std::min(1.f,5.15f*depth)*held);
  const float broad=noise(p*19.f),fold=noise(p*43.f+P{2,5,7}),fine=noise(p*85.f+P{7,1,4});
  const float edge=load*1.815f-.80f+(.37f*broad+.44f*fold+.26f*fine)*(1-.28f*load);
  const float fill=ss(-.35f,.50f,edge);
  const float snow=std::max(fill*(.80f+.17f*fill),(.05f+.30f*load*load)*(.50f+.38f*load))*ss(0,.1f,load);
  // Blend like soft coat snow. Dry vertices clamp even at the lightest
  // texel. Near full cover the tile has almost no influence.
  const float clear=(1-snow)*(.408f+.592f*(1-ss(0,.14f,snow)));
  auto& o=base[i];o.p=p+n*.0008f;o.c=(DWORD(255*clear+.5f)<<24)|0xffffff;
  int left=255;for(int j=3;j>0;j--){o.w[j]=(BYTE)(255*q.w[j]);left-=o.w[j];}
  o.w[0]=BYTE(left);memcpy(o.i,q.i,4);
  o.n[0]=short(n.x*32767);o.n[1]=short(n.y*32767);o.n[2]=short(n.z*32767);o.n[3]=32767;
 }
 // Project only the fine rim onto the largest face plane. Reuse corners
 // within each plane. Limit foreshortening even where the toe turns down.
 for(size_t i=0;i+2<t.size();i+=3){
  UINT a=t[i],b=t[i+1],c=t[i+2];
  if((std::min(base[a].c,std::min(base[b].c,base[c].c))>>24)>=237)continue;
  const P N=(v[b].p-v[a].p).cross(v[c].p-v[a].p);
  if(N.dot(v[a].n+v[b].n+v[c].n)>0)std::swap(b,c);
  int axis=fabsf(N.x)>fabsf(N.y)?0:1;
  // Keep the upper on a common plane past the rounded lace panel.
  if(fabsf(N.z)*1.4f>std::max(fabsf(N.x),fabsf(N.y)))axis=2;
  // Unfold the toe and both sides continuously when projected area
  // stays large enough. A steep heel or a folded cuff uses the best plane.
  auto side=[](P p){return fabsf(fabsf(p.x)-.14f)-p.z;};
  const P A=v[a].p,B=v[b].p,C=v[c].p;
  const float area=(side(B)-side(A))*(C.y-A.y)-(side(C)-side(A))*(B.y-A.y);
  if(std::max(A.z,std::max(B.z,C.z))<-.86f&&fabsf(area)>.62f*N.len())axis=3;
  for(UINT j:{a,b,c}){
   int& id=use[j*4+axis];
   if(id<0){Vert o=base[j];const P p=v[j].p;
    o.u=(axis==3?side(p):axis==0?p.y:p.x)/.64f;o.v=(axis>=2?p.y:p.z)/.64f;
    id=int(out.size());out.push_back(o);}
   ix.push_back(UINT(id));
  }
 }
}
static void powder(const Src& s,Key k,std::vector<Vert>& out,std::vector<UINT>& ix,bool boot=false){
 out.clear();ix.clear();const Profile f=inspect(s);if(f.type==Surface::Skin||s.v.size()>65535||((f.type==Surface::Hair||f.type==Surface::Cap)&&!k.a))return;
 if(boot){bootCover(s,f,k,out,ix);return;}
 std::vector<float> m(s.v.size());for(size_t i=0;i<s.v.size();i++)m[i]=std::min(1.f,powderShare*lies(s,f,s.v[i].p,s.v[i].n.unit(),k));std::vector<int> used(s.v.size(),-1);
 for(size_t i=0;i+2<s.t.size();i+=3){const UINT* t=&s.t[i];if(std::max(m[t[0]],std::max(m[t[1]],m[t[2]]))<.07f)continue;      // the picture's first grain lies at .07: no triangle ends where there is still snow
  for(int j=0;j<3;j++){int& u=used[t[j]];if(u<0){const In& q=s.v[t[j]];Vert o={};const P n=q.n.unit();o.p=q.p+n*(f.type==Surface::Hair?.0009f:.0013f+.0040f*m[t[j]]*std::max(0.f,n.z));memcpy(o.w,q.w,4);memcpy(o.i,q.i,4);
    o.n[0]=short(n.x*32767);o.n[1]=short(n.y*32767);o.n[2]=short(n.z*32767);o.n[3]=32767;o.c=(DWORD(127.5f+127.5f*m[t[j]])<<24)|0xffffff;
    u=int(out.size());out.push_back(o);}ix.push_back(UINT(u));}
 }
}
// Remix without that picture. Place small separate crystals, not
// alpha-tested triangles of the garment. Keep candidates fixed as the level
// changes. The radius and the acceptance probability vary independently.
static void crystals(const Src& s,Key k,UINT seed,std::vector<Vert>& out,std::vector<UINT>& ix){
 out.clear();ix.clear();const Profile profile=inspect(s);
 const bool hair=profile.type==Surface::Hair,cap=profile.type==Surface::Cap;
 if(profile.type==Surface::Skin||((hair||cap)&&!k.a))return;
 constexpr UINT limit=480;UINT seen=0,replace=seed;
 auto sample=[&](){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f;};
 for(size_t i=0;i+2<s.t.size();i+=3){
  const In *v[3]={&s.v[s.t[i]],&s.v[s.t[i+1]],&s.v[s.t[i+2]]};
  const P a=v[0]->p,b=v[1]->p,c=v[2]->p;
  const float area=.5f*(b-a).cross(c-a).len();
  const int count=int((hair?12500.f:3250.f)*area+sample());
  for(int j=0;j<count;j++){
   const float r=sqrtf(sample()),t=sample(),cut=sample(),size=.00085f+.00115f*sample();
   const float w[]={1-r,r*(1-t),r*t};
   const P p=a*w[0]+b*w[1]+c*w[2],n=(v[0]->n*w[0]+v[1]->n*w[1]+v[2]->n*w[2]).unit();
   const float x=fabsf(p.x),z=p.z;
   float load=0;
   if(hair){
    const float crown=ss(profile.top-.049f,profile.top-.016f,z)*(1-ss(.058f,.092f,x));
    load=k.a/6.f*crown*ss(.24f,.89f,n.z)*.69f;
   }else if(cap)load=k.a/6.f*ss(profile.top-.145f,profile.top-.045f,z)*ss(.08f,.82f,n.z);
   else if(s.rigid)load=k.a/6.f*ss(.06f,.86f,n.dot(s.up));
   else{
    if(x>.425f||(x<.13f&&z>.49f&&p.y>-.05f&&z<.77f))continue;
    const float up=ss(-.18f,.9f,n.z-.17f*std::min(0.f,n.y)),sleeve=1-ss(.34f,.425f,x);
    const float yoke=ss(.045f,.40f,z)*(1-.38f*ss(.17f,.28f,x))*sleeve;
    const float fall=ss(.06f,.65f,k.s?-n.y:n.y)*sleeve*(1-ss(.39f,.51f,z))*ss(-.80f,-.54f,z);
    const float boot=k.c?ss(-.99f+.11f*k.c,-1.12f+.11f*k.c,z)*(.26f+.44f*up):0;
    load=std::max(k.a/6.f*up*yoke,std::max(boot,k.b/3.f*fall*.62f));
   }
   if(load<=0||cut>=load*(.65f+.52f*noise(p*31.f)+.27f*noise(p*73.f)))continue;
   // Interpolate up to four influences; decline grains spanning a sharp
   // weight change, where skinning a midpoint can pull it off the sleeve.
   float weights[48]={};unsigned char ids[12]={};int len=0;
   for(int h=0;h<3;h++)for(int k_=0;k_<4;k_++)if(v[h]->w[k_]&&v[h]->i[k_]<48){
    const auto id=v[h]->i[k_];if(!weights[id]&&w[h]>0)ids[len++]=id;
    weights[id]+=v[h]->w[k_]*w[h];
   }
   Vert o={};int total=0;
   for(int h=0;h<len&&h<4;h++){
    for(int l=h+1;l<len;l++)if(weights[ids[l]]>weights[ids[h]])std::swap(ids[l],ids[h]);
    o.i[h]=ids[h];o.w[h]=(unsigned char)weights[ids[h]];total+=o.w[h];
   }
   if(total<250)continue;o.w[0]+=255-total;
   float shift=0;
   for(int h=0;h<3;h++)for(int l=0;l<4;l++){
    float original=0;for(int m=0;m<4;m++)if(v[h]->i[m]==o.i[l])original+=v[h]->w[m];
    if(o.w[l])shift+=w[h]*fabsf(original-o.w[l])*(v[h]->p-p).len();
   }
   if(shift>1.6f)continue;
   const P u=n.cross(fabsf(n.z)<.8f?P{0,0,1}:P{0,1,0}).unit(),v_=n.cross(u);
   // Reservoir sampling avoids a hard edge at the last visited triangle.
   UINT slot=seen++;
   if(slot>=limit){replace=1664525u*replace+1013904223u;slot=(replace>>8)%seen;if(slot>=limit)continue;}
   const UINT start=slot*5;UINT index=start;
   for(P dir:{u,v_*.86f,u*-1.f,v_*(-.86f),n*.7f}){
    const P normal=(n+dir*.8f).unit();o.p=p+n*(hair?.00012f:.00042f)+dir*(hair?size*.74f:size);
    o.n[0]=short(normal.x*32767);o.n[1]=short(normal.y*32767);o.n[2]=short(normal.z*32767);o.n[3]=32767;
    o.c=0xff000080;if(index<out.size())out[index]=o;else out.push_back(o);index++;
   }
   if(seen<=limit)for(UINT h=0;h<4;h++){ix.push_back(start+h);ix.push_back(start+(h+1)%4);ix.push_back(start+4);}
  }
 }
}
static Pt between(const Pt& a,const Pt& b,float t){
 Pt o={};o.p=a.p*(1-t)+b.p*t;o.n=(a.n*(1-t)+b.n*t).unit();float w[8];unsigned char id[8];int n=0;
 auto add=[&](const Pt& q,float g){for(int j=0;j<4;j++){if(q.w[j]<=0)continue;int e=0;while(e<n&&id[e]!=q.i[j])e++;if(e==n){id[n]=q.i[j];w[n++]=0;}w[e]+=q.w[j]*g;}};add(a,1-t);add(b,t);float sum=0;
 for(int j=0;j<4;j++){int best=-1;for(int e=0;e<n;e++)if(w[e]>0&&(best<0||w[e]>w[best]))best=e;if(best<0)continue;o.w[j]=w[best];o.i[j]=id[best];sum+=w[best];w[best]=0;}
 for(int j=0;j<4;j++)o.w[j]/=std::max(.0001f,sum);for(int j=0;j<3;j++)o.m[j]=a.m[j]*(1-t)+b.m[j]*t;return o;}
// Snow that fell on a person: one layer over the whole piece of clothing, hat or hair, the same for both renderers. Every corner knows how open it lies to the
// sky and how well snow stays there (0..1); times the amount that is the load. From the load follow the share of the cloth that is covered (1-e^-load, as with
// any rain of flakes) and the thickness. Which spots are covered first says the picture coat_ff / coat_rx (tools/winter/coatSnow.py), so the snow ends in heaps and
// single flakes; the layer itself has no edge that could be seen. Vert: n[3] 16384 = this layer, a open, r lumps, g filling of hollows (12 mm), b shade, u v picture.
static bool capsOn=true;
constexpr float GAIN=4.3f,DEEP=.0088f,FILL=.012f,TILE=.21f;
static float coverOf(float load){return load<=0?0:1-expf(-powf(load,1.15f));}
static float deepOf(float load,float lumps){return DEEP*(1-expf(-.42f*load))*(.45f+1.1f*lumps);}
constexpr int POSES=10;
struct Pose{std::vector<float> bone;int n=0;bool on=false;      // how he stood and walked when the layer was made: between two of the game's corners the cloth is flat, ours must be too
 void add(const float* b){bone.insert(bone.end(),b,b+48*12);n++;on=true;}const float* at(int k)const{return bone.data()+size_t(k)*48*12;}};
// Where a corner of ours lies on the game's cloth: on the flat triangle between up to three of its corners.
struct Tie{UINT c[3];float g[3];};
static Tie halfway(const Tie& a,const Tie& b){Tie o={{0,0,0},{0,0,0}};int n=0;auto add=[&](const Tie& q){for(int j=0;j<3;j++){if(q.g[j]<=0)continue;int e=0;while(e<n&&o.c[e]!=q.c[j])e++;if(e==n){if(n==3)continue;o.c[n++]=q.c[j];}o.g[e]+=q.g[j]*.5f;}};add(a);add(b);return o;}
// Bones bend a corner of ours along a curve, but the cloth between the game's corners stays flat: up to a centimetre apart at shoulders and armpits, the snow
// went under the cloth and came out again with every step. With a place in rest of its own for each bone (the mean of the game's corners that hang on that bone)
// the sum over the bones is exactly the point on the flat triangle, in every pose. SEAT metres = 32767, order of the bones as in Vert.
constexpr float SEAT=.25f;
struct Seat{short at[4][4];};static_assert(sizeof(Seat)==32);
static P turned(const float* b,P p,bool back){return back?P{b[0]*p.x+b[4]*p.y+b[8]*p.z,b[1]*p.x+b[5]*p.y+b[9]*p.z,b[2]*p.x+b[6]*p.y+b[10]*p.z}:P{b[0]*p.x+b[1]*p.y+b[2]*p.z,b[4]*p.x+b[5]*p.y+b[6]*p.z,b[8]*p.x+b[9]*p.y+b[10]*p.z};}
static void mixed(const Pt& q,const float* bone,float* m){for(int k=0;k<12;k++)m[k]=0;for(int j=0;j<4;j++)if(q.w[j]>0&&q.i[j]<48)for(int k=0;k<12;k++)m[k]+=q.w[j]*bone[12*q.i[j]+k];}
// Standing or walking upright? Only then his pose is worth keeping. bone: rows as the game sends them.
static bool upright(const Src& s,const float* bone){
 if(s.rigid)return true;float up=0;int n=0;for(size_t i=0;i<s.v.size();i+=7){const In& q=s.v[i];if(fabsf(q.p.x)>.13f||q.p.z<.02f)continue;int b=0;for(int j=1;j<4;j++)if(q.w[j]>q.w[b])b=j;if(q.i[b]>=48)return false;const float* m=bone+12*q.i[b];const float l=P{m[8],m[9],m[10]}.len();if(!(l>.5f&&l<2))return false;up+=m[10]/l;n++;}
 return n>0&&up/n>.93f;}
static float open(const Src& s,const Profile& f,const Pt& q,P up){
 const float x=fabsf(q.p.x),y=q.p.y,z=q.p.z,U=q.n.dot(up);auto lies=[](float u,float e){return powf(std::min(1.f,std::max(0.f,(u+.08f)/1.08f)),e);};
 const float n0=noise(q.p*8.f+P{2,9,4}),n1=noise(q.p*29.f+P{5,1,3}),patch=expf(.52f*n0+.30f*n1);
 if(s.rigid)return std::min(1.f,lies(U,1.6f)*patch);
 if(f.scalp)return std::min(1.f,.29f*lies(U,1.3f)*ss(f.top-.125f,f.top-.005f,z)*(1-ss(.050f,.100f,x))*(1-ss(.095f,.135f,y))*patch);
 if(f.type==Surface::Hair)return std::min(1.f,.34f*lies(U,1.3f)*ss(f.top-.130f,f.top-.005f,z)*(1-ss(.055f,.105f,x))*patch);
 if(f.type==Surface::Cap)return std::min(1.f,.9f*lies(U,1.7f)*ss(f.top-.20f,f.top-.07f,z)*patch);
 // Cloth: tops of the shoulders, the back of the collar, hoods, the seat of the collar. The head keeps some of it off the neck; nothing on throat and shirt, nothing below the hip.
 const float back=ss(.05f,.6f,-q.n.y)*ss(.16f,.34f,z),throat=(1-ss(.055f,.10f,x))*ss(.24f,.30f,z)*ss(-.045f,.010f,y),neck=ss(.425f,.505f,z)*(1-ss(.095f,.145f,x))*ss(-.075f,-.035f,y);
 const float head=1-.45f*(1-ss(.09f,.17f,sqrtf(x*x+(y-.02f)*(y-.02f))))*(1-q.m[1]);
 const float breast=ss(-.03f,.04f,y)*(1-ss(.15f,.22f,x));      // what hangs down the breast is steep, warm and always moving: only its flat places keep snow
 float e=lies(U+.06f*back,2.5f+2.6f*breast)*head*ss(-.02f,.12f,z)*(1-ss(.42f,.52f,x));
 e+=.55f*std::max(0.f,q.m[0])*ss(.05f,.45f,U)*(1-.7f*breast)+.70f*q.m[1]*ss(.10f,.7f,U+.25f)*(1-ss(-.03f,.03f,y)*(1-ss(.18f,.25f,x))*(1-ss(.45f,.75f,U)));      // the open front of a coat stands upright: next to nothing holds there
 // folds across the sleeve and in the small of the back hold a little
 e+=(.05f+.10f*ss(.18f,.27f,x))*ss(.30f,.75f,noise(P{q.p.x*11.f,q.p.y*11.f,q.p.z*31.f}+P{8,2,6}))*ss(-.05f,.45f,U)*ss(.02f,.2f,z)*(1-ss(.36f,.46f,x));
 const float r=std::min(1.f,std::max(0.f,e*patch*(1-throat)*(1-neck)));return r*ss(.03f,.19f,r);}      // snow lies on top: hanging cloth holds not even single grains, they looked like spilled paint
// Single flakes that hang on upright cloth, more of them near the shoulders and on the back. Drawn small and see-through they are flakes; cut out
// hard (the old way under Remix) they looked like spilled paint.
static float strewn(const Src& s,const Profile& f,const Pt& q,P up){
 if(s.rigid||f.type!=Surface::Clothing)return 0;const float x=fabsf(q.p.x),y=q.p.y,z=q.p.z,U=q.n.dot(up);
 const float throat=(1-ss(.055f,.10f,x))*ss(.24f,.30f,z)*ss(-.045f,.010f,y),neck=ss(.425f,.505f,z)*(1-ss(.095f,.145f,x))*ss(-.075f,-.035f,y);
 return .046f*ss(-.45f,.30f,U)*ss(-.05f,.32f,z)*(.5f+.5f*ss(-.4f,.3f,-q.n.y))*(1-throat)*(1-neck)*(1-ss(.46f,.56f,x))*expf(.42f*noise(q.p*8.f+P{4,1,7})+.34f*noise(q.p*29.f+P{3,9,2}));}
// Cuts the triangles until every edge is as short as asked. The edge alone decides, so both its sides are cut and no gap opens.
template<class E,class N> static void subdivide(std::vector<Pt>& v,std::vector<P>& at,std::vector<Tie>& tie,std::vector<UINT>& t,size_t most,N fresh,E limit){
 static thread_local std::vector<UINT> u;static thread_local std::unordered_map<uint64_t,UINT> mid;
 for(int pass=0;pass<7&&v.size()<most;pass++){u.clear();mid.clear();
  auto half=[&](UINT a,UINT b){const uint64_t h=(uint64_t(std::min(a,b))<<32)|std::max(a,b);auto g=mid.find(h);if(g!=mid.end())return g->second;const float l=(v[a].p-v[b].p).len();UINT r=UINT(-1);
   if(l>limit(v[a],v[b])){r=UINT(v.size());Pt q=between(v[a],v[b],.5f);q.m[2]=fresh(q);v.push_back(q);at.push_back((at[a]+at[b])*.5f);tie.push_back(halfway(tie[a],tie[b]));}mid[h]=r;return r;};
  bool more=false;for(size_t i=0;i<t.size();i+=3){const UINT q[3]={t[i],t[i+1],t[i+2]};UINT m[3];int n=0;for(int j=0;j<3;j++){m[j]=half(q[j],q[(j+1)%3]);n+=m[j]!=UINT(-1);}
   auto tri=[&](UINT a,UINT b,UINT c){u.push_back(a);u.push_back(b);u.push_back(c);};more|=n>0;
   if(!n){tri(q[0],q[1],q[2]);continue;}if(n==3){tri(q[0],m[0],m[2]);tri(m[0],q[1],m[1]);tri(m[2],m[1],q[2]);tri(m[0],m[1],m[2]);continue;}
   int r=0;if(n==1){while(m[r]==UINT(-1))r++;const UINT a=q[r],b=q[(r+1)%3],c=q[(r+2)%3];tri(a,m[r],c);tri(m[r],b,c);continue;}
   while(m[(r+2)%3]!=UINT(-1))r++;r%=3;const UINT a=q[r],b=q[(r+1)%3],c=q[(r+2)%3],x=m[r],y=m[(r+1)%3];tri(x,b,y);if((v[a].p-v[y].p).len()<(v[x].p-v[c].p).len()){tri(a,x,y);tri(a,y,c);}else{tri(a,x,c);tri(x,y,c);}}
  t.swap(u);if(!more)break;}
}
static void caps(const Src& s,std::vector<Vert>& out,std::vector<UINT>& ix,const Pose* pose=nullptr,float edge=.0085f,std::vector<Seat>* seats=nullptr,std::vector<Tie>* ties=nullptr,bool grains=false){      // seats: FusionFix, exact in every pose. Without: the best single place for the poses given
 if(seats)seats->clear();if(ties)ties->clear();
 out.clear();ix.clear();const Profile prof=inspect(s);if(s.v.empty()||(prof.type==Surface::Skin&&!prof.scalp)||prof.type==Surface::Unknown)return;const bool hairy=prof.type==Surface::Hair||prof.scalp;
 static thread_local std::vector<Pt> v;static thread_local std::vector<UINT> t;float top;weld(s,v,t,top);for(auto& q:v){q.n=q.n.unit();q.m[0]=q.m[1]=q.m[2]=0;}
 // m[0]: hollow, m[1]: the open or folded edge on top of a collar
 if(!s.rigid&&prof.type==Surface::Clothing){std::unordered_map<uint64_t,int> e;std::vector<float> n(v.size(),0),low(v.size(),0),high(v.size(),0);for(size_t i=0;i<t.size();i+=3)for(int j=0;j<3;j++){const UINT a=t[i+j],b=t[i+(j+1)%3];e[(uint64_t(std::min(a,b))<<32)|std::max(a,b)]++;const P d=v[b].p-v[a].p;const float l=std::max(.004f,d.len());v[a].m[0]+=d.dot(v[a].n)/l;n[a]++;v[b].m[0]-=d.dot(v[b].n)/l;n[b]++;}
  for(size_t i=0;i<v.size();i++)v[i].m[0]=std::min(.6f,std::max(0.f,n[i]>0?v[i].m[0]/n[i]:0.f));
  for(auto& q:e){const UINT a=UINT(q.first>>32),b=UINT(q.first);if(q.second==1)v[a].m[1]=v[b].m[1]=1;const float d=v[b].p.z-v[a].p.z;low[a]=std::min(low[a],d);high[a]=std::max(high[a],d);low[b]=std::min(low[b],-d);high[b]=std::max(high[b],-d);}
  for(size_t i=0;i<v.size();i++)v[i].m[1]=(v[i].m[1]>0||v[i].p.z>.37f&&fabsf(v[i].p.x)<.16f)&&v[i].p.z>.30f&&low[i]<-.012f&&high[i]<.5f*-low[i]?1.f:0.f;}
 // the sky as each place sees it: arms are held out in the rest pose and hang down in life
 std::vector<P> at(v.size());std::vector<Tie> tie(v.size());for(size_t i=0;i<v.size();i++)tie[i]={{UINT(i),0,0},{1,0,0}};const bool posed=pose&&pose->on&&!s.rigid;auto sky=[&](const Pt& q){if(s.rigid)return s.up;const float x=fabsf(q.p.x),arm=prof.type==Surface::Clothing?ss(.19f,.31f,x):0;const P side={q.p.x<0?1.f:-1.f,0,0};P u=(P{0,0,1}*(1-.45f*arm)+side*(.62f*arm)).unit();
  if(posed){float m[12];mixed(q,pose->at(0),m);const P w=P{m[8],m[9],m[10]}.unit();if(w.dot(w)>.5f)u=(u*.4f+w*.6f).unit();}return u;};
 for(size_t i=0;i<v.size();i++){at[i]=v[i].p;if(posed){float m[12];mixed(v[i],pose->at(0),m);at[i]=turned(m,v[i].p,false)+P{m[3],m[7],m[11]};}}
 auto exposed=[&](const Pt& q){const P u=sky(q);const float e=open(s,prof,q,u);return grains?std::max(e,strewn(s,prof,q,u)):e;};
 // A single corner that looks up in the middle of a hood would gather a round heap of its own.
 if(prof.type==Surface::Clothing&&!s.rigid)for(int k=0;k<2;k++){std::vector<P> a(v.size());for(size_t i=0;i<v.size();i++)a[i]=v[i].n;for(size_t i=0;i<t.size();i+=3)for(int j=0;j<3;j++){const UINT x=t[i+j],y=t[i+(j+1)%3];a[x]=a[x]+v[y].n*.12f;a[y]=a[y]+v[x].n*.12f;}for(size_t i=0;i<v.size();i++)v[i].n=a[i].unit();}
 // What lies over what: the highest cloth over every 12 mm of ground as he stands. Under an arm, a hood or a lapel nothing falls.
 const float cell=.012f;float x0=9,y0=9,x1=-9,y1=-9;int gx=0,gy=0;std::vector<float> roof;
 if(!s.rigid&&!prof.scalp){for(auto& q:at){x0=std::min(x0,q.x);x1=std::max(x1,q.x);y0=std::min(y0,q.y);y1=std::max(y1,q.y);}gx=int((x1-x0)/cell)+2;gy=int((y1-y0)/cell)+2;
  if(gx>0&&gy>0&&gx<260&&gy<260){roof.assign(size_t(gx)*gy,-9.f);for(size_t i=0;i<t.size();i+=3){const P a=at[t[i]],b=at[t[i+1]]-a,c=at[t[i+2]]-a;const int n=std::min(64,1+int(std::max(b.len(),std::max(c.len(),(b-c).len()))/(cell*.7f)));
    for(int j=0;j<=n;j++)for(int k=0;k<=n-j;k++){const P q=a+b*(float(j)/n)+c*(float(k)/n);float& r=roof[size_t(std::min(gy-1,std::max(0,int((q.y-y0)/cell))))*gx+std::min(gx-1,std::max(0,int((q.x-x0)/cell)))];r=std::max(r,q.z);}}}}
 auto free_=[&](P q){if(roof.empty())return 1.f;static const float way[5][2]={{0,0},{.42f,.1f},{-.42f,-.1f},{-.1f,.42f},{.1f,-.42f}};float sum=0;
  for(int k=0;k<5;k++){bool hit=false;for(float h:{.03f,.07f,.13f,.22f}){const int X=int((q.x+way[k][0]*h-x0)/cell),Y=int((q.y+way[k][1]*h-y0)/cell);if(X<0||Y<0||X>=gx||Y>=gy)break;if(roof[size_t(Y)*gx+X]>q.z+(k?h+.006f:.028f)){hit=true;break;}if(!k)break;}sum+=hit?0:k?1.f:3.f;}
  return ss(.25f,1.f,sum/7);};
 for(auto& q:v)q.m[2]=exposed(q);
 // only where it can lie; fine where it gets thick
 {std::vector<char> near_(v.size(),0);size_t o=0;for(size_t i=0;i<t.size();i+=3){float e=0;const Pt &a=v[t[i]],&b=v[t[i+1]],&c=v[t[i+2]];const Pt m=between(between(a,b,.5f),c,.3333f);e=std::max(exposed(m),std::max(a.m[2],std::max(b.m[2],c.m[2])));if(e>.012f)for(int j=0;j<3;j++)t[o++]=t[i+j];}t.resize(o);if(t.empty())return;}
 const float fine=hairy?.012f:edge;subdivide(v,at,tie,t,26000,exposed,[&](const Pt& a,const Pt& b){const float e=std::max(a.m[2],b.m[2]);return e>.16f?fine:e>.03f?2*fine:4*fine;});
 std::vector<float> e(v.size());std::vector<int> use(v.size(),-1);for(size_t i=0;i<v.size();i++)e[i]=v[i].m[2]*(v[i].m[2]>.012f?free_(at[i]):1.f);
 {size_t o=0;for(size_t i=0;i<t.size();i+=3)if(std::max(e[t[i]],std::max(e[t[i+1]],e[t[i+2]]))>.012f){for(int j=0;j<3;j++){use[t[i+j]]=0;t[o++]=t[i+j];}}t.resize(o);if(t.empty())return;}
 // hollows fill: how far a smooth skin over the cloth would stand off it
 std::vector<P> soft(v.size());for(size_t i=0;i<v.size();i++)soft[i]=v[i].p;std::vector<P> sum(v.size());std::vector<float> num(v.size());
 for(int k=0;k<7;k++){std::fill(sum.begin(),sum.end(),P{0,0,0});std::fill(num.begin(),num.end(),0.f);for(size_t i=0;i<t.size();i+=3)for(int j=0;j<3;j++){const UINT a=t[i+j],b=t[i+(j+1)%3];sum[a]=sum[a]+soft[b];sum[b]=sum[b]+soft[a];num[a]++;num[b]++;}for(size_t i=0;i<v.size();i++)if(num[i]>0)soft[i]=soft[i]*.4f+sum[i]*(.6f/num[i]);}
 std::vector<float> fill(v.size(),0),lump(v.size(),0);std::vector<P> pos(v.size()),nn(v.size(),P{0,0,0});
 for(size_t i=0;i<v.size();i++)if(use[i]==0){const Pt& q=v[i];fill[i]=hairy?0:std::min(FILL,std::max(0.f,(soft[i]-q.p).dot(q.n)))*ss(.10f,.5f,e[i]);lump[i]=hairy?.1f:std::min(1.f,std::max(0.f,.5f+.40f*noise(q.p*38.f+P{3,8,2})+.16f*noise(q.p*95.f+P{6,1,4})));pos[i]=q.p+q.n*(deepOf(.7f*GAIN*e[i],lump[i])+fill[i]);}
 for(size_t i=0;i<t.size();i+=3){const UINT a=t[i],b=t[i+1],c=t[i+2];const P w=(pos[b]-pos[a]).cross(pos[c]-pos[a]);nn[a]=nn[a]+w;nn[b]=nn[b]+w;nn[c]=nn[c]+w;}
 // Which way the picture lies on each triangle: flat on the nearest of thirteen directions, so that no flake is stretched. A corner between two is written twice;
 // chance does not show a join.
 static const float way[13][3]={{1,0,0},{0,1,0},{0,0,1},{.7071f,.7071f,0},{.7071f,-.7071f,0},{.7071f,0,.7071f},{.7071f,0,-.7071f},{0,.7071f,.7071f},{0,.7071f,-.7071f},{.5774f,.5774f,.5774f},{.5774f,.5774f,-.5774f},{.5774f,-.5774f,.5774f},{-.5774f,.5774f,.5774f}};
 std::unordered_map<uint64_t,UINT> made;made.reserve(v.size()*2);
 for(size_t i=0;i<t.size();i+=3){const P g=(v[t[i+1]].p-v[t[i]].p).cross(v[t[i+2]].p-v[t[i]].p);int side=0;float best=-1,sign_=0;for(int k=0;k<13;k++){const float d=g.x*way[k][0]+g.y*way[k][1]+g.z*way[k][2];if(fabsf(d)>best){best=fabsf(d);side=k;sign_=d;}}
  const float flip=sign_<0?.37f:0;const P axis={way[side][0],way[side][1],way[side][2]},ax=(side==0?P{0,1,0}:P{1,0,0}-axis*axis.x).unit(),ay=axis.cross(ax);
  for(int j=0;j<3;j++){const UINT i0=t[i+j];const uint64_t h=uint64_t(i0)*32+side*2+(flip>0);auto g0=made.find(h);if(g0!=made.end()){ix.push_back(g0->second);continue;}
   const Pt& q=v[i0];Vert o={};float weight[4]={};int left=255;for(int k=3;k>0;k--){const int w=int(q.w[k]*255+.5f);o.w[k]=(unsigned char)w;left-=w;}o.w[0]=(unsigned char)std::max(0,left);memcpy(o.i,q.i,4);
   o.p=q.p;
   if(seats&&!s.rigid){      // up to twelve bones of three corners, the four strongest stay
    float w[12]={};P r[12]={};int id[12],m=0;for(int k=0;k<3;k++)if(tie[i0].g[k]>0){const Pt& c=v[tie[i0].c[k]];for(int b=0;b<4;b++)if(c.w[b]>0){int e=0;while(e<m&&id[e]!=c.i[b])e++;if(e==m){id[m]=c.i[b];m++;}const float g=tie[i0].g[k]*c.w[b];w[e]+=g;r[e]=r[e]+c.p*g;}}
    float sum=0;Seat seat={};int num=0;for(int b=0;b<4;b++){int best=-1;for(int e=0;e<m;e++)if(w[e]>0&&(best<0||w[e]>w[best]))best=e;o.w[b]=0;o.i[b]=0;if(best<0)continue;const P d=r[best]*(1/w[best])-q.p;for(int k=0;k<3;k++)seat.at[b][k]=short(std::min(32767.f,std::max(-32767.f,(&d.x)[k]/SEAT*32767.f)));o.i[b]=(unsigned char)id[best];sum+=w[best];weight[b]=w[best];w[best]=0;num++;}
    int rest_=255;for(int b=num-1;b>0;b--){const int g=int(weight[b]/std::max(.0001f,sum)*255+.5f);o.w[b]=(unsigned char)g;rest_-=g;}o.w[0]=(unsigned char)std::max(0,rest_);seats->push_back(seat);
   }else if(seats)seats->push_back(Seat{});
   else if(posed){      // one place for all bones: the one that comes nearest to the flat cloth in all poses given; what still dips under it is lifted out
    Pt z=q;for(int k=0;k<4;k++)z.w[k]=o.w[k]/255.f;float A[9]={},y[3]={};auto flat=[&](const float* bone){P f={0,0,0};for(int k=0;k<3;k++)if(tie[i0].g[k]>0){float m[12];const Pt& c=v[tie[i0].c[k]];mixed(c,bone,m);f=f+(turned(m,c.p,false)+P{m[3],m[7],m[11]})*tie[i0].g[k];}return f;};
    for(int f=0;f<pose->n;f++){float m[12];mixed(z,pose->at(f),m);const P d=flat(pose->at(f))-P{m[3],m[7],m[11]};for(int a=0;a<3;a++){for(int b=0;b<3;b++)A[a*3+b]+=m[a]*m[b]+m[4+a]*m[4+b]+m[8+a]*m[8+b];y[a]+=m[a]*d.x+m[4+a]*d.y+m[8+a]*d.z;}}
    const float hold=.02f*pose->n;for(int a=0;a<3;a++){A[a*4]+=hold;y[a]+=hold*(&q.p.x)[a];}
    const P r0={A[0],A[1],A[2]},r1={A[3],A[4],A[5]},r2={A[6],A[7],A[8]},c0=r1.cross(r2),c1=r2.cross(r0),c2=r0.cross(r1);const float det=r0.dot(c0);
    if(fabsf(det)>.1f){const P w=(c0*y[0]+c1*y[1]+c2*y[2])*(1/det);const float l=(w-q.p).len();o.p=l>.022f?q.p+(w-q.p)*(.022f/l):w;}
    if(pose->n>1){float dip=0;for(int f=0;f<pose->n;f++){float m[12];mixed(z,pose->at(f),m);const P d=flat(pose->at(f))-(turned(m,o.p,false)+P{m[3],m[7],m[11]});dip=std::max(dip,d.dot(turned(m,q.n,false).unit()));}o.p=o.p+q.n*std::min(.0035f,dip);}}
   if(ties)ties->push_back(tie[i0]);
   P n=nn[i0].unit();if(n.dot(q.n)<0)n=q.n;n=(n*.85f+q.n*.15f).unit();o.n[0]=short(n.x*32767);o.n[1]=short(n.y*32767);o.n[2]=short(n.z*32767);o.n[3]=16384;
   const float shade=.5f+.5f*std::min(1.f,std::max(-1.f,1.1f*(lump[i0]-.5f)-fill[i0]*30));
   o.c=(DWORD(e[i0]*255+.5f)<<24)|(DWORD(lump[i0]*255)<<16)|(DWORD(fill[i0]/FILL*255)<<8)|DWORD(shade*255);
   o.u=(q.p.dot(ax)+.031f*side)/TILE+flip;o.v=(q.p.dot(ay)+.047f*side)/TILE+flip*.7f;made[h]=UINT(out.size());ix.push_back(UINT(out.size()));out.push_back(o);}}
 if(out.size()>65000){out.clear();ix.clear();}
}
static void build(const Src& s,Key k,std::vector<Vert>& out,std::vector<UINT>& ix,const Lying* lie=nullptr){
 out.clear();ix.clear();if(!k.any()||s.v.empty()||inspect(s).type!=Surface::Clothing)return;
 static thread_local std::vector<Pt> v;static thread_local std::vector<UINT> t;float top;weld(s,v,t,top);
 auto sky=[&](const Pt& q){if(s.rigid)return lie->up;P u={0,0,0};for(int j=0;j<4;j++)if(q.w[j]>0&&q.i[j]<48){const float* m=lie->bone+12*q.i[j]+8;u=u+P{m[0],m[1],m[2]}*q.w[j];}return u.unit();};      // where the sky is, seen from the rest pose
 for(auto& q:v){q.n=q.n.unit();if(lie){q.m[0]=ss(-.02f,.62f,q.n.dot(sky(q)));q.m[1]=q.m[2]=0;}else masks(q,s.rigid,s.up,top,k.s?-1.f:1.f);}
 const float A=k.a/6.f,B=k.b/3.f,need=1.30f-.86f*A,needB=1.25f-.80f*B,line=-1.02f+.12f*k.c;      // line: how high the powder reaches on the legs
 auto base=[&](const Pt& q){float r=-9;if(k.a)r=q.m[0]-need;if(k.b)r=std::max(r,q.m[1]-needB);if(k.c&&q.m[2]>0)r=std::max(r,leg(q,line,float(k.c)));return r;};
 auto dust=[](float phi){const float r=ss(-.52f,.06f,phi);return r*r;};
 refine(v,t,[&](const UINT* q,int){const float hi=std::max(base(v[q[0]]),std::max(base(v[q[1]]),base(v[q[2]])));return hi<-.72f?0.f:k.c&&!k.b&&v[q[0]].m[2]>0?.0165f:.0135f;});
 // where it lies, how thick, how ragged
 static thread_local std::vector<float> cov,thick,soft,crest;static thread_local std::vector<int> use;cov.assign(v.size(),0);thick.assign(v.size(),0);soft.assign(v.size(),0);crest.assign(v.size(),.5f);use.assign(v.size(),-1);
 std::vector<P> pos(v.size());std::vector<P> nn(v.size(),P{0,0,0});
 for(size_t i=0;i<v.size();i++){const Pt& q=v[i];const P g=q.p;
  const float n1=noise(g*31.f),n2=noise(g*83.f+P{7,3,1}),n0=noise(g*9.f+P{2,9,4}),phi=base(q)+(k.c&&q.m[2]>0?.34f*n1+.46f*n2+.16f*n0:.38f*n1+.27f*n2+.20f*n0);
  cov[i]=std::min(1.f,std::max(0.f,EDGE+SPAN*phi));soft[i]=dust(phi);
  // It rises gently out of the cloth: a step at the rim looks cut out with scissors.
  const bool low=k.c&&q.m[2]>0&&g.z<line+.1f;const float T=low?.0070f:lie?.004f+.022f*A:.0036f+.0095f*std::max(A,.7f*B),e=std::min(1.f,std::max(0.f,phi*1.9f)),in=lie?sqrtf(e):.25f*sqrtf(e)+.75f*e*e*(3-2*e);const P rise=lie?sky(q)*.8f:P{0,0,s.rigid?0.f:.35f};
  const float h=T*in*(1+.42f*n2+.26f*n1);thick[i]=h;crest[i]=.5f+.5f*std::min(1.f,std::max(-1.f,.62f*n2+.38f*n1));
  pos[i]=g+(q.n+rise).unit()*(.0010f+h);}
 for(size_t i=0;i<t.size();i+=3){const UINT a=t[i],b=t[i+1],c=t[i+2];if(std::max(cov[a],std::max(cov[b],cov[c]))<=EDGE-.10f&&std::max(soft[a],std::max(soft[b],soft[c]))<.05f)continue;
  const P w=(pos[b]-pos[a]).cross(pos[c]-pos[a]);nn[a]=nn[a]+w;nn[b]=nn[b]+w;nn[c]=nn[c]+w;
  for(UINT q:{a,b,c}){if(use[q]<0)use[q]=0;ix.push_back(q);}}
 for(size_t i=0;i<v.size();i++)if(use[i]==0){const Pt& q=v[i];use[i]=int(out.size());Vert o={};o.p=pos[i];P n=nn[i].unit();if(n.dot(q.n)<0)n=n*-1.f;n=(n*.75f+q.n*.25f).unit();
   int left=255;for(int j=3;j>0;j--){const int w=int(q.w[j]*255+.5f);o.w[j]=(unsigned char)w;left-=w;}o.w[0]=(unsigned char)std::max(0,left);memcpy(o.i,q.i,4);
   o.n[0]=short(n.x*32767);o.n[1]=short(n.y*32767);o.n[2]=short(n.z*32767);o.n[3]=32767;o.c=(DWORD(cov[i]*255)<<24)|(DWORD(std::min(1.f,thick[i]*33.3f)*255)<<16)|(DWORD(std::min(1.f,soft[i])*255)<<8)|DWORD(crest[i]*255);
   o.u=(q.p.x+.6f*q.p.y)*2.3f;o.v=(q.p.z+.55f*q.p.y)*2.3f;out.push_back(o);}
 for(auto& i:ix)i=UINT(use[i]);
 // Loose crumbs along the rim of the snow that fell on him, each a small body of its own that sticks to the cloth.
 int left=90;const size_t whole=t.size();
 for(size_t i=0;i<whole&&left>0&&!lie;i+=3){const UINT a=t[i],b=t[i+1],c=t[i+2];const Pt& q=v[a];const float phi=(cov[a]-EDGE)/SPAN;if(phi<=-.30f||phi>=.10f)continue;
  const P w=(v[b].p-q.p).cross(v[c].p-q.p),g=(q.p+v[b].p+v[c].p)*(1/3.f);const float want=(k.c&&q.m[2]>0?500.f:900.f)*(1-fabsf(phi+.10f)*4);if(want<=0||.5f+.5f*dice(g,0)>want*.5f*w.len())continue;
  if(out.size()+42>65000)break;left--;const UINT first=UINT(out.size());
  crumb(q,(pos[a]+pos[b]+pos[c])*(1/3.f),g,.0017f,.0026f,ix,first,[&](P p,P n,DWORD c,const unsigned char* w4){Vert z={};z.p=p;memcpy(z.w,w4,4);memcpy(z.i,q.i,4);z.n[0]=short(n.x*32767);z.n[1]=short(n.y*32767);z.n[2]=short(n.z*32767);z.n[3]=32767;z.c=c;z.u=(p.x+.6f*p.y)*2.3f;z.v=(p.z+.55f*p.y)*2.3f;out.push_back(z);});}
 if(out.size()>65000){out.clear();ix.clear();}
}
// The mark of a snowball: one mesh for its whole life. Each corner knows its place on the cloth and, for eight stages of wear and for "gone", its height, its
// normal and its shade; the vertex shader goes from one stage to the next without a step (People.h). Made once, beside the game.
struct Base{P p;unsigned char w[4],i[4];short d[4];};static_assert(sizeof(Base)==28);      // d: the way out of the cloth
struct Stage{short n[4];DWORD c;};static_assert(sizeof(Stage)==12);                          // n[3]: height, 32767 = 4 cm
constexpr int STAGES=8;constexpr float TALL=.040f;
struct MarkMesh{std::vector<Base> v;std::vector<Stage> s;std::vector<UINT> t;};
static void buildMark(const Src& s,int hit,MarkMesh& out){
 out=MarkMesh{};if(s.rigid||hit<1||hit>12||s.v.empty()||inspect(s).type!=Surface::Clothing)return;static thread_local std::vector<Pt> v;static thread_local std::vector<UINT> t;float top;weld(s,v,t,top);for(auto& q:v)q.n=q.n.unit();
 // how near a place comes to the lump on its way down (negative: under it), and the dust that falls there
 struct Near{float n,d;};static thread_local std::vector<Near> seen;seen.assign(v.size(),{99,0});
 auto look=[&](UINT i){if(seen.size()<v.size())seen.resize(v.size(),{99,0});Near& o=seen[i];if(o.n<98)return o;o.n=9;for(int w=0;w<STAGES;w+=w<6?2:1){const Mark m=mark(v[i],hit,w);if(!m.on||m.side<-.2f)continue;o.n=std::min(o.n,sqrtf(m.u*m.u+m.v*m.v)-1.5f*m.R);o.d=std::max(o.d,fallen(m,w));}return o;};
 refine(v,t,[&](const UINT* q,int pass){float n=9,d=0;for(int j=0;j<3;j++){const Near o=look(q[j]);n=std::min(n,o.n);d=std::max(d,o.d);}return n<0?.0056f:d>=.05f||(pass<2&&n<.12f)?.0135f:0.f;});
 if(t.empty())return;const size_t N=v.size();std::vector<float> cov(N*STAGES),soft(N*STAGES),high(N*STAGES);std::vector<unsigned char> crest(N);std::vector<P> dir(N);
 for(size_t i=0;i<N;i++){const Pt& q=v[i];const P g=q.p;const float n1=noise(g*31.f),n2=noise(g*83.f+P{7,3,1}),n0=noise(g*9.f+P{2,9,4}),n3=noise(g*175.f+P{5,1,8}),rough=.38f*n1+.27f*n2+.20f*n0;
  dir[i]=(q.n+P{0,0,.12f}).unit();crest[i]=(unsigned char)(255*(.5f+.5f*std::min(1.f,std::max(-1.f,.62f*n2+.38f*n1+.5f*n3))));
  for(int w=0;w<STAGES;w++){const Mark m=mark(q,hit,w);const float b=burst(m,hit,w),phi=b+rough,e=std::min(1.f,std::max(0.f,phi*1.9f)),in=.25f*sqrtf(e)+.75f*e*e*(3-2*e),o=ss(-.10f,.80f,b);const size_t k=i+N*w;
   cov[k]=std::min(1.f,std::max(0.f,EDGE+SPAN*phi));const float d=ss(-.52f,.06f,phi);soft[k]=std::max(d*d,fallen(m,w));
   high[k]=.0010f+.0036f*in*(1+.42f*n2+.26f*n1)+(b>-.4f?.029f*(1-.09f*w)*o*(.72f+.28f*o)*(1-std::min(.35f,std::max(-.25f,m.v/m.R*.22f)))*(1+.46f*n1+.40f*n2+.22f*n3):0.f);}}
 std::vector<int> use(N,-1);std::vector<UINT> keep;for(size_t i=0;i<t.size();i+=3){bool on=false;for(int w=0;w<STAGES&&!on;w++)for(int j=0;j<3;j++){const size_t k=t[i+j]+N*w;on|=cov[k]>EDGE-.10f||soft[k]>=.05f;}if(on)for(int j=0;j<3;j++){keep.push_back(t[i+j]);use[t[i+j]]=0;}}
 if(keep.empty())return;std::vector<UINT> from;for(size_t i=0;i<N;i++)if(use[i]==0){use[i]=int(from.size());from.push_back(UINT(i));}
 // crumbs: thick round the lump, fewer down the cloth; each falls off in its own time
 struct Bit{UINT tri;float end;};std::vector<Bit> bits;for(size_t i=0;i<keep.size()&&bits.size()<130;i+=3){const Pt& q=v[keep[i]];const Mark m=mark(q,hit,0);if(!m.on||m.side<-.1f)continue;const P w=(v[keep[i+1]].p-q.p).cross(v[keep[i+2]].p-q.p),g=(q.p+v[keep[i+1]].p+v[keep[i+2]].p)*(1/3.f);
  const float r=sqrtf(m.u*m.u+m.v*m.v)/m.R-1.f,e=m.u/.055f,want=(r>-.25f?4600*exp2f(-2.2f*r*r):0.f)+(m.v<-m.R?800*exp2f(-e*e)*ss(-.34f,-.06f,m.v):0.f);if(.5f+.5f*dice(g,0)<want*.5f*w.len())bits.push_back({UINT(i),1.2f+3.4f*(1+dice(g,4))});}
 for(UINT i:keep)out.t.push_back(UINT(use[i]));
 auto weights=[](const Pt& q,unsigned char* w){int left=255;for(int j=3;j>0;j--){w[j]=(unsigned char)(q.w[j]*255+.5f);left-=w[j];}w[0]=(unsigned char)std::max(0,left);};auto s16=[](float x){return short(std::min(1.f,std::max(-1.f,x))*32767);};
 for(UINT i:from){const Pt& q=v[i];Base b={};b.p=q.p;weights(q,b.w);memcpy(b.i,q.i,4);b.d[0]=s16(dir[i].x);b.d[1]=s16(dir[i].y);b.d[2]=s16(dir[i].z);b.d[3]=32767;out.v.push_back(b);}
 std::vector<float> ends;std::vector<Stage> body;const size_t cloth=out.v.size();
 for(auto& o:bits){const Pt& q=v[keep[o.tri]];const P a=v[keep[o.tri]].p,b=v[keep[o.tri+1]].p,c=v[keep[o.tri+2]].p,g=(a+b+c)*(1/3.f);const float up=(high[keep[o.tri]]+high[keep[o.tri+1]]+high[keep[o.tri+2]])/3;
  crumb(q,g+q.n*std::min(up,.006f),g,.0024f,.0050f,out.t,UINT(out.v.size()),[&](P p,P n,DWORD c,const unsigned char* w4){Base z={};z.p=p;memcpy(z.w,w4,4);memcpy(z.i,q.i,4);z.d[0]=s16(n.x);z.d[1]=s16(n.y);z.d[2]=s16(n.z);z.d[3]=32767;out.v.push_back(z);Stage k={};k.n[0]=z.d[0];k.n[1]=z.d[1];k.n[2]=z.d[2];k.c=c;body.push_back(k);ends.push_back(o.end);});}
 const size_t M=out.v.size();if(M>65000){out=MarkMesh{};return;}out.s.resize(M*(STAGES+1));std::vector<P> pos(N),nn(N);
 for(int w=0;w<=STAGES;w++){Stage* o=&out.s[M*w];const int k=std::min(w,STAGES-1);for(UINT i:from){pos[i]=v[i].p+dir[i]*high[i+N*k];nn[i]={0,0,0};}
  for(size_t i=0;i<keep.size();i+=3){const UINT a=keep[i],b=keep[i+1],c=keep[i+2];const P x=(pos[b]-pos[a]).cross(pos[c]-pos[a]);nn[a]=nn[a]+x;nn[b]=nn[b]+x;nn[c]=nn[c]+x;}
  for(size_t j=0;j<cloth;j++){const UINT i=from[j];P n=nn[i].unit();if(n.dot(v[i].n)<0)n=n*-1.f;n=(n*.75f+v[i].n*.25f).unit();const size_t e=i+N*k;const bool gone=w==STAGES;Stage& z=o[j];z.n[0]=s16(n.x);z.n[1]=s16(n.y);z.n[2]=s16(n.z);z.n[3]=s16(gone?.0f:high[e]/TALL);
   z.c=gone?DWORD(crest[i]):(DWORD(cov[e]*255)<<24)|(DWORD(std::min(1.f,high[e]*33.3f)*255)<<16)|(DWORD(std::min(1.f,soft[e])*255)<<8)|crest[i];}
  for(size_t j=0;j<body.size();j++){o[cloth+j]=body[j];if(w>=ends[j]||w==STAGES)o[cloth+j].c&=0xff;}}
}
}
