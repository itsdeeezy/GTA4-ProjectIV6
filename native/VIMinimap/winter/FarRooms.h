// The planned rooms from far away: windows too small for the furnished rooms of RoomMesh.h, or beyond their reach. Every one of them is one card with the numbers of its room (size, place of the window in it, lamps, curtain), so
// a floor of offices is one floor from any distance, and a window that is lit from afar is lit when somebody comes near. The cards stand in buffers per 128 m of the map; a few hundred windows a frame are looked over again, so lamps go on and off.
// They go into the same picture as the near rooms (RoomMesh.h), wherever no near room is. By night the lit ones also need a pane of light in front of the wall: panes() below, drawn by whoever draws the game's lit pieces.
// Part of RoomMesh.h (included there), inside RealWindows::Mesh.
#pragma once
namespace Far{
#pragma pack(push,1)
struct Card{float p[3];short half[2],code,id,right[2],x,z,room[4];BYTE light[4],hue[4];short all[4];BYTE dye[4];};struct Pane{float p[3],u[2];DWORD c;};static_assert(sizeof(Card)==56&&sizeof(Pane)==24,"");
#pragma pack(pop)
// half: of the pane, cm. code: how the wall knows it. id: picture of the room in the far sheet, minus: the other way round. right: of the room, seen from the street. x z: middle of the pane in the room, cm (at an end wall x is how deep in). room: width, depth, height, width of one piece, cm.
// light: root of a quarter. hue: half, fourth the curtain (255 none). all: middle of the pane in the whole window, size of the whole, cm. dye: fourth: 0 front, 1 left end wall, 2 right end wall
static float reach=340.f,NEARPANE=90.f;static const int SIDE=128,ALOT=700;static bool on=true;      // metres; panes of light nearer than NEARPANE are drawn with the picture's own mask (ownPanes); windows looked over in a frame
static IDirect3DTexture9 *seen=nullptr,*deep=nullptr;                              // the far sheet: whoever draws sets it, every frame
struct Lit_{float x,y,z;bool office;Pane q[4];};
struct Cell{int x,y;IDirect3DVertexBuffer9 *cards=nullptr,*panes=nullptr;UINT n=0,m=0,m1=0,size=0,msize=0;DWORD at=0;float lo[3]={1e9f,1e9f,1e9f},hi[3]={-1e9f,-1e9f,-1e9f};std::vector<Lit_> lit;      // m1: so many of the m panes belong to offices, they come first
 void drop(){if(cards)cards->Release();if(panes)panes->Release();cards=panes=nullptr;n=m=m1=size=msize=0;at=0;}};
static std::map<int,Cell> cells;static int doing=-1,part_=0;static DWORD where_=0;static std::vector<Card> card;static std::vector<Lit_> lamp_;static float lo_[3],hi_[3];static long cardsN=0,panesN=0,cellsN=0,looked=0;
static IDirect3DVertexShader9* vs_=nullptr;static IDirect3DPixelShader9* ps_=nullptr;static IDirect3DVertexDeclaration9* de_=nullptr;static IDirect3DTexture9 *mask1=nullptr,*map1=nullptr;static IDirect3DVertexBuffer9* loose=nullptr;static bool bad=false;enum{LOOSE=1500,BATCH=2048};
static const char* const text[2]={
 "float4 X:register(c0);float4 Y:register(c1);float4 Z:register(c2);float4 E:register(c3);float4 D:register(c4);"                      // E: corner of the cell minus eye, one point of the screen at 1 m
 "struct o_{float4 p:POSITION;float3 P:TEXCOORD0;float3 V:TEXCOORD1;float4 R:TEXCOORD2;float4 L:TEXCOORD3;float4 H:TEXCOORD4;float4 T:TEXCOORD5;float4 C:TEXCOORD6;};"
 "o_ main(float4 p4:POSITION,float4 O:TEXCOORD1,float4 S:TEXCOORD2,float4 A:TEXCOORD3,float4 B:TEXCOORD4,float4 L:TEXCOORD5,float4 H:TEXCOORD6,float4 G:TEXCOORD7,float4 T:TEXCOORD8){o_ o;"
 "float2 q=p4.xz*32-1,r=A.xy/32767,f=float2(r.y,-r.x);float side=floor(T.w*255+.5);S.xy*=.01;A.zw*=.01;B*=.01;G*=.01;"                    // r right, f towards the street
 "float2 n=side<.5?f:side<1.5?-r:r,u=float2(-n.y,n.x);float3 c=O.xyz+E.xyz;float w0=max(.1,dot(float4(c,1),Z));float2 h=S.xy+.55*w0*E.w;q*=h;"
 "float3 w=c+float3(u*q.x,q.y);if(dot(c.xy,n)>-.08)w=c;"
 "float4 v=float4(w,1);float d=dot(v,Z);o.p=float4(dot(v,X),dot(v,Y),d*D.x+D.y,d);"
 "o.P=side<.5?float3(A.z+q.x,0,A.w+q.y):side<1.5?float3(0,max(A.z-q.x,0),A.w+q.y):float3(B.x,max(A.z+q.x,0),A.w+q.y);o.V=float3(dot(w.xy,r),-dot(w.xy,f),w.z);"
 "o.R=B;o.L=L*L*4;o.H=float4(H.rgb*2,floor(H.a*255+.5));o.T=float4(T.rgb,S.z/255);o.C=float4((G.x+q.x)/G.z+.5,.5-(G.y+q.y)/G.w,S.w,w0*E.w);return o;}",
 "sampler2D rooms:register(s11);sampler2D deep:register(s8);"
 "float2 spot(float k){return float2(k-4*floor(k*.25),floor(k*.25))*.25;}float2 fact(float k){return tex2Dlod(deep,float4(.75+(k*4+2)/1024,.5+2/512.,0,0)).rg;}"
 "float4 seen(float2 u,float l){return tex2Dlod(rooms,float4(u*float2(1,2/3.),0,l));}float4 lights(float2 u,float l){float4 c=tex2Dlod(rooms,float4(u*float2(.5,1/3.)+float2(0,2/3.),0,max(l-1,0)));return c*c*4;}"
 "float3 shine(float4 l,float4 L,float3 hue){return l.g*L.x+l.a*L.y*hue+l.r*L.z*float3(1.34,.88,.46)+l.b*L.w*float3(.5,.74,1.25);}"
 "float4 main(float3 P:TEXCOORD0,float3 V:TEXCOORD1,float4 R:TEXCOORD2,float4 L:TEXCOORD3,float4 H:TEXCOORD4,float4 T:TEXCOORD5,float4 C:TEXCOORD6):COLOR0{"
 "H.a=floor(H.a+.5);float id=floor(abs(C.z)-.5),flip=C.z<0?-1:1;float2 WD=fact(id*2)*16,HS=fact(id*2+1)*float2(8,2);P.x=clamp(P.x,.01,R.x-.01);P.z=clamp(P.z,.01,R.z-.01);"
 // the first wall, floor or ceiling of the real room; there, the same place in the piece the picture shows
 "float3 iv=1/(abs(V)+.0001),t3=(V>0?R.xyz-P:P)*iv,h=P+V*min(min(t3.x,t3.y),t3.z);float a=1/3.-1/(WD.y+3),b=1/(WD.y+3),lod,pad;"
 "float3 at=float3((frac(clamp(h.x,.02,R.x-.02)/R.w)-.5)*WD.x*flip,h.y*WD.y/R.y,h.z*HS.x/R.z);float k=3/(at.y+3);lod=clamp(log2(max(C.w*k*1024/WD.x,1)),0,6);pad=exp2(ceil(lod))/1024;"
 "float2 u=clamp(.5+float2(at.x/WD.x,.5-at.z/HS.x)*k,pad,1-pad)*.25+spot(id*2);float3 e=seen(u,lod).rgb,room=e*e*shine(lights(u,lod),L,H.rgb);"
 // what stands in it
 "float2 cell=float2(id-4*floor(id*.25),floor(id*.25))*float2(.25,.5),v=.5;float y=1.4;float far=min(t3.x,t3.z)*V.y+P.y;"
 "[unroll]for(int i=0;i<3;i++){h=P+V*max(y-P.y,0)*iv.y;k=3/(y+3);v=clamp(.5+float2((frac(clamp(h.x,.02,R.x-.02)/R.w)-.5)*flip,.5-h.z/R.z)*k,.004,.996);y=1/(tex2Dlod(deep,float4(cell+v*float2(.25,.5),0,0)).r*a+b)-3;}"
 "u=clamp(v,pad,1-pad)*.25+spot(id*2+1);float4 g=seen(u,lod);room=lerp(room,g.rgb*g.rgb*shine(lights(u,lod),L,H.rgb),g.a*(y<far+.3)*(V.y>0));"
 "[branch]if(H.a<15.5){pad=1/64.;float2 q=clamp(C.xy,pad,1-pad)*.125+float2(H.a-8*floor(H.a*.125),6+floor(H.a*.125))*.125;float4 c=seen(q,2),l=lights(q,2);room=lerp(room,c.rgb*c.rgb*T.rgb*T.rgb*4*shine(l.agba*float4(.6,1,.35,1),L,H.rgb),c.a);}"
 "return float4(sqrt(room),T.a);}"};
static std::vector<DWORD> code_[2];
static bool compile(decltype(&D3DCompile) cc){
 for(int i=0;i<2;i++){ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(text[i],strlen(text[i]),"farrooms",nullptr,nullptr,"main",i?"ps_3_0":"vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&b,&e))){if(e){OutputDebugStringA((char*)e->GetBufferPointer());printf("far rooms: %s\n",(char*)e->GetBufferPointer());}return false;}code_[i].assign((DWORD*)b->GetBufferPointer(),(DWORD*)((char*)b->GetBufferPointer()+b->GetBufferSize()));b->Release();if(e)e->Release();}return true;}
static void drop(){for(auto& c:cells)c.second.drop();cells.clear();doing=-1;for(IUnknown* u:{(IUnknown*)mask1,(IUnknown*)map1,(IUnknown*)loose})if(u)u->Release();mask1=map1=nullptr;loose=nullptr;}      // before a reset
static bool ready(IDirect3DDevice9* d){if(bad||code_[1].empty())return false;if(vs_)return true;
 static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_SHORT4N,0,D3DDECLUSAGE_POSITION,0},{1,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_TEXCOORD,1},{1,12,D3DDECLTYPE_SHORT4,0,D3DDECLUSAGE_TEXCOORD,2},{1,20,D3DDECLTYPE_SHORT4,0,D3DDECLUSAGE_TEXCOORD,3},{1,28,D3DDECLTYPE_SHORT4,0,D3DDECLUSAGE_TEXCOORD,4},{1,36,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_TEXCOORD,5},{1,40,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_TEXCOORD,6},{1,44,D3DDECLTYPE_SHORT4,0,D3DDECLUSAGE_TEXCOORD,7},{1,52,D3DDECLTYPE_UBYTE4N,0,D3DDECLUSAGE_TEXCOORD,8},D3DDECL_END()};
 if(FAILED(d->CreateVertexShader(code_[0].data(),&vs_))||FAILED(d->CreatePixelShader(code_[1].data(),&ps_))||FAILED(d->CreateVertexDeclaration(el,&de_))){bad=true;return false;}return true;}
static BYTE byte_(float v){return BYTE(std::max(0.f,std::min(255.f,v*255+.5f)));}
static short short_(double v){return short(std::max(-32767.,std::min(32767.,floor(v+.5))));}
// one window onto the list
static void add(const Place& p,const Rooms::Hour& hour,float ox,float oy){
 if((p.kind&7)>2||p.fl&4)return;const Rooms::PlanRoom* r=Rooms::roomOf(p);if(!r)return;const auto& w=Rooms::planWindow[&p-Rooms::place];static const Rooms::PlanRoom* last=nullptr;static DWORD lastAt=0;static Rooms::Inside in;static int id=0;static float pitch=0,bright=1;
 if(last!=r||lastAt!=hour.ms){last=r;lastAt=hour.ms;Rooms::living(*r,hour,in);const Rooms::Kit& k=Rooms::kitOf(*r);const float W=r->w*.01f,H=r->h*.01f;const bool tall=!k.tall.empty()&&H>4.2f;const auto& bay=tall?k.tall:k.bay;const auto& of=!bay.empty()?bay:k.one.empty()?k.tall:k.one;const int q=!bay.empty()?of[0]:of[r->style%of.size()],m=q<0?-1-q:q;
  bright=bay.empty()?1.f:1.8f;id=std::max(0,Rooms::rooms[m].far_)+1;if(bay.empty()&&!Rooms::rooms[m].text&&((q<0)!=((r->flags&Rooms::TURNED)!=0)))id=-id;pitch=bay.empty()?W:W/std::max(1,std::min(10,int(W/5+.5f)));}
 const Rooms::Frame f=Rooms::frameOf(p);const double g=r->ang/32767.*3.14159265358979;const float u[2]={-float(sin(g)),float(cos(g))},s=w.front?1.f:p.fl&8?-1.f:1.f;Card c={};c.p[0]=p.x-ox;c.p[1]=p.y-oy;c.p[2]=p.z;c.half[0]=short_(f.W*50);c.half[1]=short_(f.H*50);c.code=short(f.code+(in.lit?125:0));c.id=short(id);c.right[0]=short_(u[0]*32767);c.right[1]=short_(u[1]*32767);c.x=w.x;c.z=short_((p.z-r->z)*100.);c.room[0]=short_(r->w);c.room[1]=short_(std::max<int>(r->d,250));c.room[2]=short_(r->h);c.room[3]=short_(pitch*100);
 for(int i=0;i<4;i++)c.light[i]=byte_(sqrtf(std::max(0.f,in.light[i]*(i>1?in.glow[i-2]:i?1:bright))*.25f));      // the pieces are painted lighter than the rooms of the far sheet
 for(int i=0;i<3;i++)c.hue[i]=byte_(in.hue[i]*.5f);const int hung=in.curtain>=0?in.curtain:Rooms::blindAt(in.blind,r->seed,w.no&63);c.hue[3]=hung<0?255:BYTE(hung);const float glow=in.lit?(hung>5&&hung<12?2.1f:1.5f):1;for(int i=0;i<3;i++)c.dye[i]=byte_(sqrtf((in.lit?glow*sqrtf(in.dye[i]):in.dye[i])*.25f));c.dye[3]=BYTE(w.front);
 c.all[0]=short_(((f.c[0]-f.id[0])*f.u[0]+(f.c[1]-f.id[1])*f.u[1])*100*s);c.all[1]=short_((f.c[2]-f.id[2])*100);c.all[2]=short_(std::max(.3f,f.allW)*100);c.all[3]=short_(std::max(.3f,f.allH)*100);card.push_back(c);for(int i=0;i<3;i++){lo_[i]=std::min(lo_[i],i==2?p.z:c.p[i]);hi_[i]=std::max(hi_[i],i==2?p.z:c.p[i]);}
 if(in.lit&&hour.lit&&!(p.fl&19)){Lit_ l;l.x=c.p[0];l.y=c.p[1];l.z=p.z;l.office=(p.kind&7)==1;static const int S[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};for(int n=0;n<4;n++){const int k=p.fl&8?3-n:n;Pane& q=l.q[n];/* never its back to the street */for(int x=0;x<2;x++)q.p[x]=c.p[x]+f.u[x]*S[k][0]*f.W*.5f+f.out[x]*.002f;q.p[2]=p.z+S[k][1]*f.H*.5f;q.u[0]=.5f+.5f*S[k][0];q.u[1]=.5f-.5f*S[k][1];q.c=0xffffffff;}lamp_.push_back(l);}}
template<class T> static bool put(IDirect3DDevice9* raw,IDirect3DVertexBuffer9*& vb,UINT& size,const T* p,UINT n){if(!n)return true;if(!vb||size<n){if(vb)vb->Release();vb=nullptr;size=n+n/8+64;if(FAILED(raw->CreateVertexBuffer(size*sizeof(T),D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,0,D3DPOOL_DEFAULT,&vb,nullptr))){vb=nullptr;size=0;return false;}}void* o=nullptr;if(FAILED(vb->Lock(0,n*sizeof(T),&o,D3DLOCK_DISCARD)))return false;memcpy(o,p,n*sizeof(T));vb->Unlock();return true;}
static double away(const Cell& c,const double* eye){const double x=c.x*double(SIDE)+SIDE*.5,y=c.y*double(SIDE)+SIDE*.5,a=std::max(0.,fabs(eye[0]-x)-SIDE*.5),b=std::max(0.,fabs(eye[1]-y)-SIDE*.5);return sqrt(a*a+b*b);}
// a few windows further, a cell at a time: first those that are not there yet, the nearest first, then the one that was looked at longest ago
static void look(IDirect3DDevice9* raw,const double* eye,const Rooms::Hour& hour){
 const int px=int(floor(eye[0]/SIDE)),py=int(floor(eye[1]/SIDE)),n=int(reach/SIDE)+1;static int hadX=99999,hadY=99999;
 if(px!=hadX||py!=hadY||cells.empty()){hadX=px;hadY=py;for(auto i=cells.begin();i!=cells.end();)if(away(i->second,eye)>reach+SIDE*1.5){if(doing==i->first)doing=-1;i->second.drop();i=cells.erase(i);}else ++i;}
 if(doing<0){double best=1e18;const DWORD now=GetTickCount();for(int y=py-n;y<=py+n;y++)for(int x=px-n;x<=px+n;x++){Cell t;t.x=x;t.y=y;const double a=away(t,eye);if(a>reach)continue;const int key=(x+500)*1000+y+500;auto c=cells.find(key);const double age=c==cells.end()?a-1e9:c->second.at+3000<now?a*.01-double(now-c->second.at):1e18;if(age<best){best=age;doing=key;}}
  if(doing<0)return;Cell& c=cells[doing];c.x=doing/1000-500;c.y=doing%1000-500;part_=0;where_=0;card.clear();lamp_.clear();for(int i=0;i<3;i++){lo_[i]=1e9f;hi_[i]=-1e9f;}}
 auto it=cells.find(doing);if(it==cells.end()){doing=-1;return;}Cell& c=it->second;const float ox=float(c.x*SIDE),oy=float(c.y*SIDE);int left=ALOT;
 for(;part_<4&&left>0;){const int gx=int(floor((ox+(part_&1)*64+32-Rooms::X0)/64)),gy=int(floor((oy+(part_>>1)*64+32-Rooms::Y0)/64));if(gx<0||gy<0||gx>=int(Rooms::nx)||gy>=int(Rooms::ny)){part_++;where_=0;continue;}const DWORD a=Rooms::start_[gy*Rooms::nx+gx],b=Rooms::start_[gy*Rooms::nx+gx+1];while(a+where_<b&&left>0){add(Rooms::place[a+where_],hour,ox,oy);where_++;left--;looked++;}if(a+where_>=b){part_++;where_=0;}}
 if(part_<4)return;
 std::stable_partition(lamp_.begin(),lamp_.end(),[](const Lit_& l){return l.office;});c.lit=lamp_;static std::vector<Pane> q;q.clear();c.m1=0;for(auto& l:lamp_){c.m1+=l.office;q.insert(q.end(),l.q,l.q+4);}c.n=c.m=0;UINT s4=c.msize*4;if(put(raw,c.cards,c.size,card.data(),UINT(card.size())))c.n=UINT(card.size());if(put(raw,c.panes,s4,q.data(),UINT(q.size())))c.m=UINT(lamp_.size());c.msize=s4/4;
 for(int i=0;i<3;i++){c.lo[i]=lo_[i];c.hi[i]=hi_[i];}c.at=GetTickCount();doing=-1;}
// is any of it in the picture
static bool insight(const Cell& c,const View& v){const double m[3]={c.x*double(SIDE)+(c.lo[0]+c.hi[0])*.5-v.eye[0],c.y*double(SIDE)+(c.lo[1]+c.hi[1])*.5-v.eye[1],(c.lo[2]+c.hi[2])*.5-v.eye[2]},R=.5*sqrt(pow(c.hi[0]-c.lo[0],2)+pow(c.hi[1]-c.lo[1],2)+pow(c.hi[2]-c.lo[2],2))+3;
 const double w=m[0]*v.m[0][3]+m[1]*v.m[1][3]+m[2]*v.m[2][3]+v.m[3][3];if(w<-R)return false;for(int j=0;j<2;j++){const double x=m[0]*v.m[0][j]+m[1]*v.m[1][j]+m[2]*v.m[2][j]+v.m[3][j],l=sqrt(pow(v.m[0][j],2)+pow(v.m[1][j],2)+pow(v.m[2][j],2))+1;if(fabs(x)-w>R*l)return false;}return true;}
// the cards, into the picture of the near rooms, which is set already with its depth; c0-c2 the camera. Number of cards.
static long cards(IDirect3DDevice9* d,const View& v,IDirect3DVertexBuffer9* corner,IDirect3DIndexBuffer9* ix){
 if(!on||!seen||!deep||!ready(d))return 0;long n=0;const float a=1.f,b=reach+300,D[4]={b/(b-a),-a*b/(b-a),0,0};
 for(auto& i:cells){const Cell& c=i.second;if(!c.n||!c.cards||away(c,v.eye)>reach||!insight(c,v))continue;
  if(!n){d->SetVertexShader(vs_);d->SetPixelShader(ps_);d->SetVertexDeclaration(de_);RM_TEX(d,11,seen);RM_TEX(d,8,deep);RM_VC(d,4,D,1);d->SetStreamSource(0,corner,0,12);d->SetIndices(ix);d->SetStreamSourceFreq(1,D3DSTREAMSOURCE_INSTANCEDATA|1u);}
  const float E[4]={float(c.x*double(SIDE)-v.eye[0]),float(c.y*double(SIDE)-v.eye[1]),float(-v.eye[2]),float(1/v.focal)};RM_VC(d,3,E,1);d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|c.n);d->SetStreamSource(1,c.cards,0,sizeof(Card));RM_DIP(d,4,0,2);n+=c.n;cellsN++;}
 cardsN+=n;return n;}
// The panes of light of the lit rooms from NEARPANE on, where the game has no lit piece. The shaders of the game's lit pieces are set, with our part in them; numbers(office, x, y) sets c106-c115 for a house at that place. World matrix c0, camera c8.
template<class F> static void panes(IDirect3DDevice9* d,const View& v,double nearer,F numbers){
 if(!on||cells.empty())return;IDirect3DDevice9* raw=RM_RAW(d);
 if(!mask1){D3DLOCKED_RECT q;if(FAILED(raw->CreateTexture(1,1,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&mask1,nullptr))||FAILED(mask1->LockRect(0,&q,nullptr,0))){on=false;return;}*(DWORD*)q.pBits=0xff010101;mask1->UnlockRect(0);      // one glass over all of it, number 1
  if(FAILED(raw->CreateTexture(256,2,1,D3DUSAGE_DYNAMIC,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,&map1,nullptr))||FAILED(map1->LockRect(0,&q,nullptr,0))){on=false;return;}for(int y=0;y<2;y++){float* f=(float*)((char*)q.pBits+y*q.Pitch);memset(f,0,256*16);f[6]=f[7]=1;}map1->UnlockRect(0);}
 if(!loose&&FAILED(raw->CreateVertexBuffer(LOOSE*96,D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,0,D3DPOOL_DEFAULT,&loose,nullptr))){on=false;return;}
 float old[2][16];d->GetVertexShaderConstantF(0,old[0],4);d->GetVertexShaderConstantF(8,old[1],4);RM_TEX(d,9,mask1);RM_TEX(d,13,map1);
 auto camera=[&](double ox,double oy){const double T[3]={ox,oy,0};const float w[16]={1,0,0,0,0,1,0,0,0,0,1,0,float(ox),float(oy),0,1};float c[16];for(int i=0;i<4;i++)for(int j=0;j<4;j++){double s=v.m[i][j];if(i==3)for(int x=0;x<3;x++)s+=(T[x]-v.eye[x])*v.m[x][j];c[i*4+j]=float(s*(1-nearer));}c[14]+=float(v.m[3][2]*nearer);RM_VC(d,0,w,4);RM_VC(d,8,c,4);};
 auto draw=[&](UINT at,UINT n){for(UINT z=0;z<n;z+=BATCH){const UINT k=std::min<UINT>(BATCH,n-z);RM_DIPB(d,INT((at+z)*4),k*4,0,k*2);panesN+=k;}};
 for(auto& i:cells){const Cell& c=i.second;if(!c.m||!c.panes||away(c,v.eye)>reach||!insight(c,v))continue;const double ox=c.x*double(SIDE),oy=c.y*double(SIDE);camera(ox,oy);
  if(away(c,v.eye)>NEARPANE){d->SetStreamSource(0,c.panes,0,sizeof(Pane));for(int k=0;k<2;k++)if(const UINT n=k?c.m-c.m1:c.m1){numbers(k==0,ox+SIDE*.5,oy+SIDE*.5);draw(k?c.m1:0,n);}continue;}
  // the cell the eye is in or beside: only those far enough
  Pane* q=nullptr;if(FAILED(loose->Lock(0,0,(void**)&q,D3DLOCK_DISCARD)))continue;UINT n=0,n1=0;for(auto& l:c.lit){const double a=ox+l.x-v.eye[0],b=oy+l.y-v.eye[1],e=l.z-v.eye[2];if(n>=LOOSE||a*a+b*b+e*e<=double(NEARPANE)*NEARPANE)continue;memcpy(q+n*4,l.q,sizeof l.q);n++;n1+=l.office;}loose->Unlock();
  d->SetStreamSource(0,loose,0,sizeof(Pane));for(int k=0;k<2;k++)if(const UINT m=k?n-n1:n1){numbers(k==0,ox+SIDE*.5,oy+SIDE*.5);draw(k?n1:0,m);}}
 RM_VC(d,0,old[0],4);RM_VC(d,8,old[1],4);}
}
