// RTX: the track behind a wheel, seen at once. The ray tracer has no shader that could press the snow, and a piece of ground with the new rut in it
// comes only seconds later. Until then a thin strip lies on the snow that is drawn there: the pressed floor with its tread and two soft rims, small
// meshes in a row for each car, the last one made anew while the car drives. A part of it goes when the piece under it has the real rut. In a rut that was
// there before, only the floor is laid down, a trace darker. VIWinter.ini TrailsAtOnce = 0: no strips. Part of Chunks.h, drawing thread only.
// A trail is laid in parts of 28 marks: only the last one is made anew while the car drives, the others when the ground under them changes.
struct Under{uint64_t id;float live;};struct Strip{std::vector<Rolling::Step> sec;std::vector<Under> on;remixapi_MeshHandle h=nullptr;P o={};float built=-9,looked=-9;float made=-1;bool news=false,holes=false,leads=false;UINT tris=0;P reach={};};
static float stripLook(){return T_snug+2*gloom+10*T_rxlamp;}      // a strip already lying there is built again when one of these changes (Snow1665: snug switched, the ribbons stayed the old ones)
struct Trail{int part=0;Rolling::Step last[4];bool has[4]={};float at=0;};static std::unordered_map<int,Trail> trails;static std::unordered_map<__int64,Strip> strips;static int stripsMade=0,stripsPut=0,stripFrames=0;static UINT stripTris=0;static double stripMs=0,stripWorst=0;
static Chunk* shownAt(float x,float y,float z){for(int lv=0;lv<5;lv++){const float g=size(lv);auto it=all.find(id(lv,down(x/g),down(y/g)));if(it!=all.end()&&it->second->drawn==tick)return z>it->second->bottom-1.5f&&z<it->second->top+1.5f?it->second:nullptr;}return nullptr;}
static float finesse(const Chunk& c){return c.roofN?size(c.lv)/c.roofN:9.f;}
// Height of the snow as it is drawn now; false where it is bare or not known.
static bool onSnow(const Chunk& c,float x,float y,float& z,float* lit=nullptr){
 const int n=c.roofN,w=n+1;if(n<1||c.roof.size()!=size_t(w*w))return false;const float g=size(c.lv)/n,u=std::max(0.f,std::min(n-.001f,(x-c.o.x)/g)),v=std::max(0.f,std::min(n-.001f,(y-c.o.y)/g));const int i=int(u),j=int(v);const short* q=c.roof.data()+i+j*w;
 if(q[0]==-32768||q[1]==-32768||q[w]==-32768||q[w+1]==-32768)return false;z=c.liveO.z+rise(&c)+.00025f*mix(mix(float(q[0]),float(q[1]),u-i),mix(float(q[w]),float(q[w+1]),u-i),v-j);if(lit)*lit=c.roofLit.size()==c.roof.size()?c.roofLit[i+(u-i>.5f)+(j+(v-j>.5f))*w]/255.f:1.f;return true;
}
static void dropStrip(Strip& s){if(s.h)Coat::grave.push_back({Coat::tick,s.h});s.h=nullptr;s.tris=0;}
// Does this part still have to lie there? Not when the ground under it is newer and fine enough to show a rut.
static bool shownBy(const Chunk* c,const Rolling::Step& s){return c&&c->liveAt>=s.at&&finesse(*c)<=.13f;}
// Near the camera the strip stays even then, as a floor without rims: where strip and rut took turns a car length behind the wheels a line ran straight across both tracks (Deezy, 24 Dec, Star Junction).
static bool wanted(const Rolling::Step& s){
 const float old=now-s.at,far1=(P{s.p.x-f.cam.x,s.p.y-f.cam.y,0}).len();if(old<0||old>(T_own>.5f?180:45)||far1>102||(old>45&&far1>40))return false;
 return (T_own>.5f&&far1<40)||!shownBy(shownAt(s.p.x,s.p.y,s.p.z),s);
}
static int bareMarks=0,lostMarks=0,highMarks=0,hiddenMarks=0;           // never drawn: no snow there, no piece there, the snow lies elsewhere in height
// Where the wheel is by now. The marks come by way of the builder's thread and a strip is made anew every .05 s at most: at 40 m/s the track began on a square
// cut metres behind the car (Snow1481 s53). So the last part reaches to the wheel itself and a little on, and its open end always lies under the car.
// At 36 pictures a second the car is a metre further with each of them and Remix shows it one picture on (Snow1541 v40_4): the length of a picture counts,
// and a fast car near by gets its last part anew with every picture.
static float frame9=.016f;
static bool rushes(const Strip& s,float far9){if(!s.leads||far9>25||s.sec.empty())return false;auto c=Rolling::cars.find(s.sec.back().car);return c!=Rolling::cars.end()&&c->second.v>16;}
static bool upTo(const Rolling::Step& q,P& to){
 if(T_own<.5f||T_lead<.5f)return false;auto t=trails.find(q.car);if(t==trails.end()||!t->second.has[q.wheel])return false;const Rolling::Step& l=t->second.last[q.wheel];if(l.at!=q.at||(l.p-q.p).len()>.01f)return false;
 auto c=Rolling::cars.find(q.car);if(c==Rolling::cars.end()||!c->second.on||f.time-c->second.moved>.25f||c->second.v<4)return false;
 // as far on as the car goes until the next mesh: under the car for the wheels behind, hardly past the tyre for those in front
 to=c->second.last[q.wheel];const float every=.06f+.006f*std::max(0.f,(to-f.cam).len()-10)+1.2f*frame9;to=to+q.d*std::min((q.wheel<2)!=c->second.back?.30f:3.3f,every*c->second.v);P w=to-q.p;w.z=0;const float L=w.len();return L>.3f&&L<13&&w.dot(q.d)>.97f*L;
}
static FILE* stripFile=nullptr;static bool strip(Strip& s){                             // its mesh anew from what is left of it
 static std::vector<remixapi_HardcodedVertex> v;static std::vector<UINT> floor9,rim9;v.clear();floor9.clear();rim9.clear();s.on.clear();s.holes=s.leads=false;if(s.sec.empty()){dropStrip(s);return true;}
 s.o=s.sec.front().p;s.o={floorf(s.o.x),floorf(s.o.y),s.o.z};const float dusk=1-.10f*gloom;const float ux=s.o.x-1024*floorf(s.o.x/1024),uy=s.o.y-1024*floorf(s.o.y/1024);
 auto lies=[&](Chunk* c){for(auto& u:s.on)if(u.id==id(c->lv,c->x,c->y))return;s.on.push_back({id(c->lv,c->x,c->y),c->liveAt});};
 for(int wheel=0;wheel<4;wheel++){Rolling::Step* was=nullptr;int row=-1;float along=0;
  // end 1: here the finished rut goes on, 2: here the track really ends. A strip cut off square stood there as a bright bar with a black crack (Snow1322, night).
  // One row across the track; false where no snow is drawn. The rows stand as close as the ground's own points, else its lumps come through the floor.
  float had9[8]={},stood9=-1;      // the snow under the row before, and how far its rims stood
  auto lay=[&](const Rolling::Step& q,bool on,int end=0)->bool{
   const P side={q.d.y,-q.d.x,0};const float a=q.half,cut=smooth(q.did/.022f),soft9=T_rxedge>.5f?1.f:0.f,l9=soft9*(.07f*noise(q.p.x*1.7f+5,q.p.y*1.7f)+.04f*noise(q.p.x*6.1f,q.p.y*6.1f+4)-.055f),r9=soft9*(.07f*noise(q.p.x*1.7f-31,q.p.y*1.7f+17)+.04f*noise(q.p.x*6.1f+40,q.p.y*6.1f-8)-.055f),w9[8]={-a-.12f-l9,-a-.050f-l9,-a+.018f-l9,-a*.40f,a*.40f,a-.018f+r9,a+.050f+r9,a+.12f+r9};      // rxedge: the track had two ruled edges and one flat tone between them (Snow1620, DRIVE_TRUE): the snow at its sides gives way unevenly, and it is darkest in the middle
   P at[8];float lit[8];bool ok=q.load>=.08f;Chunk* c=ok?shownAt(q.p.x,q.p.y,q.p.z):nullptr;float zc=0,litc=1;ok=c&&onSnow(*c,q.p.x,q.p.y,zc,&litc)&&fabsf(zc-q.p.z)<1.2f;const int base9=int(v.size());if(c)lies(c);
   for(int e=0;e<8&&ok;e++){const float s9=cut>.05f?w9[e]:std::max(-a,std::min(a,w9[e]));at[e]=q.p+side*s9;Chunk* c9=c;if(at[e].x<c->o.x||at[e].y<c->o.y||at[e].x>c->o.x+size(c->lv)||at[e].y>c->o.y+size(c->lv)){c9=shownAt(at[e].x,at[e].y,q.p.z);if(c9)lies(c9);}if(!c9||!onSnow(*c9,at[e].x,at[e].y,at[e].z,lit+e)||fabsf(at[e].z-zc)>.25f){at[e].z=zc;lit[e]=litc;}}
   if(!ok){row=-1;s.holes=true;return false;}
   // snug: the rims stood up to 2.5 cm over the snow. On a bank its lumps came through them and left flat white scraps with sharp corners (Snow1668 dt_30), and by
   // night a head lamp, which only grazes the snow and leaves its lumps in each other's shade, shone full on what lay above it: bright ribbons before the waiting cars (s112 s114).
   // So rims only on even snow by day, coming and going within half a metre; else the sides of the strip end inside the snow in the snow's own colour and only its
   // floor shows, a little above the lumps. 0 = as before.
   float stand9=1;if(T_snug>.5f){float lo=0,hi=0,bow=0;for(int e=0;e<8;e++){const float t=(w9[e]-w9[0])/std::max(.01f,w9[7]-w9[0]);bow=std::max(bow,fabsf(at[e].z-mix(at[0].z,at[7].z,t)));if(on&&row>=0){const float d=at[e].z-had9[e]-(at[0].z-had9[0]);lo=std::min(lo,d);hi=std::max(hi,d);}}stand9=(1-smooth((std::max(bow,hi-lo)-.007f)/.010f))*(1-smooth((gloom-.15f)*3));if(on&&row>=0&&stood9>=0)stand9=std::max(stood9-.14f,std::min(stood9+.05f,stand9));stood9=stand9;stand9=smooth((stand9-.3f)/.7f);for(int e=0;e<8;e++)had9[e]=at[e].z;}
   const float x9=q.p.x,y9=q.p.y,ref=T_own<.5f?.955f*T_ground*(1-(.03f+.07f*T_rxrut)*q.load):.90f*T_ground*(1-std::min(.6f,.15f*T_rxrut*(1-.6f*gloom))*std::min(1.f,1.4f*q.load)*(.55f+.50f*noise(x9*1.1f+3,y9*1.1f-8)+.45f*noise(x9*5.3f-6,y9*5.3f+2))),again=T_own>.5f?1-.015f*q.load:1-.03f*q.load*(q.did>.006f?1.f:sat(1-(now-q.at)/12.f));      // the tone of the finished rut, spots and all (rolling() and clean() in Chunks.h)
   for(int e=0;e<8;e++){const bool rim=e==1||e==6,out=e==0||e==7;const float lump=rim&&cut>.05f?noise(at[e].x*7.f+3,at[e].y*7.f)*.8f+noise(at[e].x*2.1f,at[e].y*2.1f+9)*.5f:0;
    // Without rims (the finished rut lies under it) the floor ended 5.5 mm above the snow: from the front one looked under it, a black line along the track (Snow1668 s76). So its sides go into the snow. winter_tune.txt rxsink=0: as it was.
    const bool sunk=T_rxsink>.5f&&soft9>0&&cut<=.05f&&(e<3||e>4);
    const float was9=out?-.014f:end==2?-.004f:sunk?-.005f:end?.0008f:rim?.004f+.020f*cut*q.load*(.35f+lump):.0055f;
    at[e].z+=out||sunk||end?was9:mix(rim?-.010f:e==2||e==5?-.004f:.0035f,was9,stand9);
    // As bright as the ground it lies on, the floor as dark as the finished rut will be, and where that rut is there already only a trace darker (it was
    // darkened twice and lay there in patches, Snow1234): nothing may jump when one takes the place of the other.
    const bool foot=e==2||e==5;const float full=std::min(lit[e]*again,ref),tone=dusk*(rim||out||end==2?lit[e]:foot&&(soft9>0||stand9<1)?mix(lit[e],full,(.35f+.35f*noise(at[e].x*4.3f+11,at[e].y*4.3f))*stand9):full);
    remixapi_HardcodedVertex h={};const P l=at[e]-s.o;memcpy(h.position,&l,12);h.normal[2]=1;const bool tread=e>1&&e<6;h.texcoord[0]=tread?(w9[e]+a)*.25f:(ux+l.x)*.5f;h.texcoord[1]=tread?along*.125f:(uy+l.y)*.5f;h.color=col(tone,tone,tone*1.004f,1);v.push_back(h);
    if(e==2||e==5){h.texcoord[0]=(ux+l.x)*.5f;h.texcoord[1]=(uy+l.y)*.5f;h.position[2]-=.0004f;v.push_back(h);}}      // the foot of the rim belongs to both materials
   // order in v: 0 out, 1 rim, 2 foot (tread), 3 foot (rim), 4 5 floor, 6 foot (tread), 7 foot (rim), 8 rim, 9 out
   if(on&&row>=0){auto quad9=[&](std::vector<UINT>& t,int x,int y){for(int i:{row+x,row+y,base9+x,base9+x,row+y,base9+y})t.push_back(UINT(i));};
    quad9(floor9,2,4);quad9(floor9,4,5);quad9(floor9,5,6);if(cut>.05f){quad9(rim9,0,1);quad9(rim9,1,3);quad9(rim9,7,8);quad9(rim9,8,9);}}
   row=base9;return true;};
  auto tip=[&](Rolling::Step q,float by){const Chunk* own=shownAt(q.p.x,q.p.y,q.p.z);const P from=q.p;for(int k=4;k>0;k--){q.p=from+q.d*(by*k*.25f);const Chunk* c=shownAt(q.p.x,q.p.y,q.p.z);if(c==own||c&&(c->liveAt<q.at||finesse(*c)>.13f)){const float far9=fabsf(by)*k*.25f;const Rolling::Step last=q;q.p=from+q.d*(by*k*.16f);      // whole for two thirds of the way, then it runs out
     if(by>0){along+=.64f*far9;lay(q,true);along+=.36f*far9;lay(last,true,k==4?2:1);}else{lay(last,false,k==4?2:1);along+=.36f*far9;lay(q,true);along+=.64f*far9;}return;}}};      // an open end reaches as far as the wheel pressed
  for(size_t k=0;k<s.sec.size();k++){Rolling::Step& q=s.sec[k];if(q.wheel!=wheel)continue;if(T_own>.5f&&q.did>0&&shownBy(shownAt(q.p.x,q.p.y,q.p.z),q))q.did=0;const float far1=(q.p-f.cam).len(),L=was?(q.p-was->p).len():0;
   const bool on=was&&L<1.3f+.5f*q.len&&q.d.dot(was->d)>.4f&&fabsf(q.p.z-was->p.z)<.4f;bool drawn9;
   if(on){const Chunk* c=shownAt(q.p.x,q.p.y,q.p.z);const float ds=std::max(far1<14?.0625f:far1<28?.125f:.25f,std::min(.36f,c?finesse(*c):.36f));const int parts=std::max(1,int(ceilf(L/ds)));const float from=along;drawn9=false;
    for(int m=1;m<=parts;m++){const float t=float(m)/parts;Rolling::Step r=q;r.p=was->p+(q.p-was->p)*t;r.d=(was->d+(q.d-was->d)*t).unit();r.half=mix(was->half,q.half,t);r.did=mix(was->did,q.did,t);r.load=mix(was->load,q.load,t);r.at=mix(was->at,q.at,t);along=from+L*t;drawn9|=lay(r,true);}}
   else{if(was&&row>=0)tip(*was,.5f*was->len);row=-1;
     if(T_rxjoin>.5f)along=q.distance9-.5f*q.len;
     if(T_rxjoin>.5f&&q.joint9)along=q.distance9;else tip(q,-.5f*q.len);
     if(T_rxjoin>.5f)along=q.distance9;
     drawn9=lay(q,true);}
   if(drawn9&&q.rolled>0){Rolling::arrived(now-q.rolled);q.rolled=0;}else if(!drawn9&&q.rolled>0&&!shownAt(q.p.x,q.p.y,q.p.z)){if(q.rolled==q.at||now-q.rolled>1)hiddenMarks++;q.rolled=now;}      // no ground drawn there: it lies outside the picture. Its clock starts when it comes into view (Snow1322 counted such marks as 17 s late)
   was=&q;}
  if(was&&row>=0&&!(T_rxjoin>.5f&&was->joint9)){P to;if(upTo(*was,to)){s.leads=true;Rolling::Step r=*was;const P w=to-was->p;const float L=w.len(),from=along;const int parts=std::max(1,int(ceilf(L/.25f)));for(int m=1;m<=parts&&row>=0;m++){r.p=was->p+w*(float(m)/parts);along=from+L*m/parts;lay(r,true);}if(row>=0)tip(r,.5f*r.len);s.reach=to;}else{tip(*was,.5f*was->len);s.reach=was->p;}}
 }
 s.made=stripLook();
 // rxlamp: by night no loose piece shorter than 30 cm (rows follow each other ten corners apart).
 if(T_rxlamp>.5f&&gloom>.3f)for(auto t:{&floor9,&rim9}){const size_t each=t==&floor9?18:24;std::vector<UINT> keep;for(size_t a=0,b=0;a<t->size();a=b){for(b=a+each;b<t->size()&&(*t)[b]==(*t)[b-each]+10;)b+=each;b=std::min(b,t->size());
   const float* p=v[(*t)[a]].position;const float* q=v[(*t)[b-each+2]].position;if(hypotf(q[0]-p[0],q[1]-p[1])>=.30f)keep.insert(keep.end(),t->begin()+a,t->begin()+b);}t->swap(keep);}
 if(floor9.empty()){dropStrip(s);return true;}
 // The corners of the floor stand up to 8 cm apart and the lumps of a bank rise in between: they came through as white scraps. The middle of the floor lies 3 mm over them, up to 3 cm higher than its corners. Not by night: a step in it threw a collar of shade across the track.
 if(T_snug>.5f&&gloom<.3f&&(s.o-f.cam).len()<40){static std::vector<float> up9;up9.assign(v.size(),0);const Chunk* c9=nullptr;
  auto snow=[&](float x,float y,float z,float& to){x+=s.o.x;y+=s.o.y;if(!c9||x<c9->o.x||y<c9->o.y||x>c9->o.x+size(c9->lv)||y>c9->o.y+size(c9->lv))c9=shownAt(x,y,z+s.o.z);if(!c9||!onSnow(*c9,x,y,to))return false;to-=s.o.z;return fabsf(to-z)<.12f;};
  for(size_t k=6;k+11<floor9.size();k+=18){const UINT q[4]={floor9[k],floor9[k+1],floor9[k+2],floor9[k+5]};const float* p[4]={v[q[0]].position,v[q[1]].position,v[q[2]].position,v[q[3]].position};      // the middle of the three strips of the floor: row before left right, this row left right
   const int n=std::min(6,1+int(std::max(fabsf(p[0][0]-p[2][0]),fabsf(p[0][1]-p[2][1]))/.03f));float most=0;
   for(int i=0;i<=n;i++)for(int j=0;j<=4;j++){const float a=float(i)/n,b=float(j)*.25f;float w[3],z;for(int e=0;e<3;e++)w[e]=mix(mix(p[0][e],p[1][e],b),mix(p[2][e],p[3][e],b),a);if(snow(w[0],w[1],w[2],z))most=std::max(most,z+.003f-w[2]);}
   for(UINT e:q)up9[e]=std::max(up9[e],std::min(.03f,most));}
  for(size_t i=0;i<v.size();i++)v[i].position[2]+=up9[i];}
 // Light on it from its shape, as the ground has it: the sum of the triangles, a little stronger than it is.
 for(auto t:{&floor9,&rim9})for(size_t k=0;k+2<t->size();k+=3){UINT* i=t->data()+k;auto p=[&](int e){const float* q=v[i[e]].position;return P{q[0],q[1],q[2]};};P n=(p(1)-p(0)).cross(p(2)-p(0));if(n.z<0){std::swap(i[1],i[2]);n=n*-1.f;}for(int e=0;e<3;e++){float* q=v[i[e]].normal;q[0]+=n.x*900;q[1]+=n.y*900;q[2]+=n.z*900;}}
 for(auto& q:v){const float tilt9=T_rxcalm>.5f?mix(1.35f,.38f,gloom):1.35f;P n={q.normal[0]*tilt9,q.normal[1]*tilt9,q.normal[2]};n=n.unit();memcpy(q.normal,&n,12);}
 if(stripFile)for(auto t:{&floor9,&rim9})if(!t->empty()){const UINT h[4]={t==&floor9?2u:1u,UINT(v.size()),UINT(t->size()),9};fwrite(h,4,4,stripFile);fwrite(&s.o,4,3,stripFile);for(auto& q:v){fwrite(q.position,4,3,stripFile);fwrite(q.normal,4,3,stripFile);fwrite(q.texcoord,4,2,stripFile);fwrite(&q.color,4,1,stripFile);}fwrite(t->data(),4,t->size(),stripFile);}      // the lab only
 remixapi_MeshInfoSurfaceTriangles tri[2]={};UINT parts=0;static UINT serial=0;for(auto t:{&floor9,&rim9})if(!t->empty()){auto& g=tri[parts++];g.vertices_values=v.data();g.vertices_count=v.size();g.indices_values=t->data();g.indices_count=t->size();{const int m9=t==&floor9?11:10;g.material=T_rxlamp>.5f&&gloom>.9f&&T_nightflat>.5f?GroundShade::forNight(m9):GroundShade::mat[m9];}}
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365254000000ull+(++serial);me.surfaces_count=parts;me.surfaces_values=tri;remixapi_MeshHandle h=nullptr;if(g_rx->CreateMesh(&me,&h)!=REMIXAPI_ERROR_CODE_SUCCESS)return false;
 dropStrip(s);s.h=h;s.tris=UINT(floor9.size()+rim9.size())/3;stripsMade++;return true;
}
// Once a frame: take over what the wheels have pressed, at most three meshes, the car that has waited longest first.
static void stripsStep(){
 static std::vector<Rolling::Step> got;got.clear();{std::lock_guard<std::mutex> l(Rolling::gate);got.swap(Rolling::steps);}
 if(T_trails<=.01f||amount<=0){if(!strips.empty()){for(auto& e:strips)dropStrip(e.second);strips.clear();trails.clear();}return;}
 if(!g_rx||!GroundShade::materials(0))return;const double t0=nowMs();
 // A load sets the clock back to 0. A strip from before was then built in the future: neither made anew nor taken away until the clock had passed the old one, while the
 // ground under it changed: thin black slits along the tracks (Snow1759). VIWinter.ini RxStripsReset = 0 (tune word rxreset): as before.
 {static float clock9=0;if(now<clock9&&T_rxreset>.5f){Log("strips behind wheels: the clock went back from %.1f to %.1f, %u taken away",clock9,now,UINT(strips.size()));for(auto& e:strips)dropStrip(e.second);strips.clear();trails.clear();got.erase(std::remove_if(got.begin(),got.end(),[](const Rolling::Step& q){return q.at>now;}),got.end());}clock9=now;}
 for(auto& q:got){if(q.wheel<0||q.wheel>3)continue;Trail& t=trails[q.car];auto key=[&]{return (__int64(q.car)<<20)|(t.part&0xfffff);};auto it=strips.find(key());
  if(it!=strips.end()&&it->second.sec.size()>=28){it->second.news=true;if(T_rxjoin>.5f)for(auto& old:it->second.sec)if(t.has[old.wheel]&&old.at==t.last[old.wheel].at&&(old.p-t.last[old.wheel].p).len()<.001f&&now-old.at<1)old.joint9=true;
   t.part++;Strip& s=strips[key()];for(int k=0;k<4;k++)if(t.has[k]&&now-t.last[k].at<1){s.sec.push_back(t.last[k]);s.sec.back().rolled=0;s.sec.back().joint9=T_rxjoin>.5f;}}      // begins on the last mark of the part before
  // Carry the phase of the eight metre imprint through the shared row, including after pruning.
  if(T_rxjoin>.5f&&t.has[q.wheel]){const auto& last=t.last[q.wheel];q.distance9=fmodf(last.distance9+(q.p-last.p).len(),8.f);}
  Strip& s=strips[key()];s.sec.push_back(q);s.news=true;t.last[q.wheel]=q;t.has[q.wheel]=true;t.at=now;}
 if(trails.size()>300)for(auto it=trails.begin();it!=trails.end();)it=now-it->second.at>60?trails.erase(it):std::next(it);
 auto moved=[&](const Strip& s){for(auto& u:s.on){auto it=all.find(u.id);const bool there=it!=all.end();if(there&&it->second->drawn==tick){if(it->second->liveAt!=u.live)return true;continue;}
   const int lv=int(u.id>>48);auto wide24=[](UINT q){return int(q<<8)>>8;};const float g=size(lv),x=(wide24(UINT(u.id>>24)&0xffffff)+.5f)*g,y=(wide24(UINT(u.id)&0xffffff)+.5f)*g;      // out of view: nothing to do; only when another ring has taken its place
   for(int l=0;l<5;l++)for(int e=0;e<(l<lv?2:1);e++){const float o=l<lv?(e?.25f:-.25f)*g:0.f,h=size(l);auto q=all.find(id(l,down((x+o)/h),down((y+o)/h)));if(q!=all.end()&&q->second->drawn==tick)return true;}}return false;};
 {static float was9=0;const float dt=now-was9;was9=now;if(dt>.002f&&dt<.2f)frame9=mix(frame9,std::min(.06f,dt),.2f);}
 for(int turn=0;turn<5&&(turn<2||nowMs()-t0<.30);turn++){Strip* best=nullptr;float most=0;
  for(auto& e:strips){Strip& s=e.second;if(s.looked==now||s.sec.empty()&&!s.news)continue;const P to=s.sec.back().p-f.cam;const bool m=moved(s),n=(s.news||s.leads||s.h&&s.made!=stripLook())&&now-s.built>=(rushes(s,to.len())?.001f:.05f+.006f*std::max(0.f,to.len()-10));const float wait=std::min(4.f,now-s.built),w=m||n?((n?1.f:0.f)+(m?.6f:0.f)+4*wait)/(1+to.len()*.04f):now-s.looked>(s.holes?.18f:1.5f)?.02f*std::min(9.f,now-s.looked):0;if(w>most){most=w;best=&s;}}
  if(!best)break;Strip& s=*best;s.looked=now;const size_t had=s.sec.size();const bool moved9=moved(s);
  s.sec.erase(std::remove_if(s.sec.begin(),s.sec.end(),[](Rolling::Step& q){if(wanted(q))return false;if(q.rolled>0&&q.did>.002f&&q.load>=.08f){const Chunk* c=shownAt(q.p.x,q.p.y,q.p.z);float z;if(!c)lostMarks++;else if(!onSnow(*c,q.p.x,q.p.y,z))bareMarks++;else if(fabsf(z-q.p.z)>=1.2f)highMarks++;else Rolling::arrived(now-q.rolled);}return true;}),s.sec.end());      // shown by the ground itself, or never
  if(!s.news&&!s.leads&&s.made==stripLook()&&!moved9&&s.sec.size()==had&&s.h&&!(s.holes&&now-s.built>(!s.sec.empty()&&(s.sec.back().p-f.cam).len()<25?.17f:1.f)))continue;      // as it is: no new mesh for the ray tracer
  if(!strip(s))break;s.built=now;s.news=false;}
 for(auto it=strips.begin();it!=strips.end();){Strip& s=it->second;if(s.sec.empty()&&!s.news){dropStrip(s);it=strips.erase(it);}else ++it;}
 while(strips.size()>64){auto far1=strips.begin();float most=-1;for(auto it=strips.begin();it!=strips.end();++it){const P d=it->second.sec.empty()?P{999,0,0}:it->second.sec.back().p-f.cam;if(d.dot(d)>most){most=d.dot(d);far1=it;}}dropStrip(far1->second);strips.erase(far1);}
 const double ms=nowMs()-t0;stripMs+=ms;stripWorst=std::max(stripWorst,ms);stripFrames++;for(auto& e:strips){stripsPut+=e.second.h!=nullptr;stripTris+=e.second.tris;}
}
static void placeStrips(){for(auto& e:strips)if(e.second.h){const P& o=e.second.o;const Item at{{o.x,o.y,o.z},1,0,1,0};g_solidMesh=true;place(e.second.h,7,at,nullptr,REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP);g_solidMesh=false;}}
static void stripsReport(){if(stripFrames&&(stripsMade||stripsPut))Log("strips behind wheels: %.1f parts and %.0f triangles a frame, %.2f meshes made a frame, %.3f ms a frame, %.2f at most; never drawn: %d on bare ground, %d without a piece, %d at another height; %d looks at marks outside the picture",double(stripsPut)/stripFrames,double(stripTris)/stripFrames,double(stripsMade)/stripFrames,stripMs/stripFrames,stripWorst,bareMarks,lostMarks,highMarks,hiddenMarks);bareMarks=lostMarks=highMarks=hiddenMarks=0;stripsMade=stripsPut=stripFrames=0;stripTris=0;stripMs=stripWorst=0;}
