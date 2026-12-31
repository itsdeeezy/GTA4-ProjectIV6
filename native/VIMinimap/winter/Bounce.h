#pragma once
// Daylight that snow on the ground throws up at the walls (FusionFix; Remix traces it itself). The game lights its city in one full-screen draw: what is
// seen of the sky, plus a second light "from below" that grows as a surface turns from the sky (half of it on a wall). That second light is the asphalt of
// its own summer: beside white snow the brick stood there nearly black. So that draw is made once more, added on top, with a small shader of ours: the
// surface's own colour x what the snow gets from sky and sun x how much of the ground the place sees. The ground itself sees nothing of it, so our snow and
// the sky stay as they are. Nothing of the game's tables or files is changed; by night nothing is added.
// VIWinter.ini SnowBounce = 1 / 0, winter_tune wall= : strength, 0 = off (no draw, no reading). wround= 1 / 0: soft edges under roofs and none of it in rooms / as before. wice= : share of it for people on the rink, 1 = as before.
namespace Bounce {
struct Kind{bool lights=false,logs=false;int mark=0;};static std::unordered_map<IDirect3DPixelShader9*,Kind> kinds;static IDirect3DPixelShader9* psh=nullptr;static bool bad=false,on=false;static float share=0;constexpr float cloudy=.45f,gain=3.2f;static double ms=0;static int times=0,draws=0;static LONG at=-9;static float onSkin[3]={};static LONG onSkinAt=-9;      // what this pass lays on a face that looks straight down; the hair light (NpcLitShow.h) needs the number, it cannot read it from the picture

static const char* const PS_WALL=R"(
sampler2D colour:register(s0);sampler2D facing:register(s1);sampler2D matter:register(s2);sampler2D far:register(s4);sampler2D five:register(s5);sampler2D six:register(s6);sampler2D lid:register(s9);
float4 proj:register(c66);float4 lg:register(c209);            // the game's own, still in place from its draw: depth to distance, FusionFix 5.1's logarithm
float4 snow:register(c0);float4 k:register(c1);float4 cam:register(c2);float4 sun:register(c3);float4 map:register(c4);float4 ice:register(c5);float4 man:register(c6);float4 folk:register(c7);float4 slot:register(c8);float4 rides:register(c9);      // light on the ground, 1 = logarithm | street, width of the street, least, how much of it the open side gets | camera | towards the sun (flat), one-sidedness | roofs
float roofed(float3 p){float2 a=(p.xy-map.xy)*map.z;float2 m=tex2Dlod(lid,float4(a,0,0)).rg;a=abs(a-.5);return max(a.x,a.y)<.496&&p.z<m.r?m.g:0;}
// The same map, soft: between the middles of four cells, and over .8 m of height
float shelter(float2 q,float z){
 float2 g=(q-map.xy)*map.z;if(max(abs(g.x-.5),abs(g.y-.5))>.49)return 0;g=g/map.z-.5;float2 b=floor(g),f=g-b;float4 s;
 [unroll]for(int i=0;i<4;i++){float2 c=float2(i%2,i/2),m=tex2Dlod(lid,float4((b+c+.5)*map.z,0,0)).rg;s[i]=m.g*saturate((m.r-z)*1.25+.3);}
 return lerp(lerp(s.x,s.y,f.x),lerp(s.z,s.w,f.x),f.y);}
float away_(float2 u,float ray){float z=tex2Dlod(far,float4(u,0,0)).r;return snow.w>.5?pow(abs(lg.z),z)*lg.w:1/max((z*proj.z-proj.w)*ray,1e-5);}
float4 main(float2 u:TEXCOORD0,float4 v:TEXCOORD1):COLOR0{
 float3 n=tex2Dlod(facing,float4(u,0,0)).rgb*2-1;n=n/max(length(n),.01);float z=tex2Dlod(far,float4(u,0,0)).r;
 float below=saturate(.5-.5*n.z);clip(min(below-.02,.999999-z));      // what lies flat gets none, the sky neither
 float w=snow.w>.5?pow(abs(lg.z),z)*lg.w:1/((z*proj.z-proj.w)*v.w);float3 P=cam.xyz-v.xyz*w;
 float h=max(P.z-k.x,0),seen=max(1-h/sqrt(h*h+k.y*k.y),k.z);seen=lerp(seen,.62,saturate((w-90)*.007));      // the higher the less of the street; the height of far streets is not known
 float away=1+sun.w*dot(n.xy,sun.xy);                          // the ground on the sun's side is the brighter one: two walls of a corner differ
 // What a roof keeps from this place. The look used to go out along the surface's own direction: each fold of a coat, each facet of a sleeve met another cell of 1 m,
 // with a hard yes or no: teeth on the man's back, polygons on her coat, slabs on the curtain (Snow1434 s03 to s05, taken for broken shadows). Now the places are
 // fixed, north or south and east or west, and the surface's direction only weighs them (its squares add up to 1): no edge can come out of a fold.
 float under=0;
 [branch]if(map.w>.5&&slot.w>.5){float3 q=n*n;float2 side=n.xy<0?-1:1;
  under=q.z*.9*shelter(P.xy,P.z)+q.x*(.55*shelter(P.xy+float2(side.x*2.6,0),P.z)+.35*shelter(P.xy+float2(side.x*7.8,0),P.z))+q.y*(.55*shelter(P.xy+float2(0,side.y*2.6),P.z)+.35*shelter(P.xy+float2(0,side.y*7.8),P.z));}
 else if(map.w>.5){float3 o=float3(n.xy,0)*2.6;under=.55*roofed(P+o+float3(0,0,.3))+.35*roofed(P+o*3+float3(0,0,.3));}
 float4 m=tex2Dlod(matter,float4(u,0,0));float3 c=tex2Dlod(colour,float4(u,0,0)).rgb;float3 raw=c;float own=dot(c,float3(.3,.59,.11));
 // the game's brick and tarred stone are painted darker than any real wall, for its summer sun; white walls are nearly as white as snow. Black stays black.
 float who=(P.x>ice.x&&P.x<ice.z&&P.y>ice.y&&P.y<ice.w&&P.z>man.x&&P.z<man.y&&man.w>0)?1:0,mark=slot.x>5.5?tex2Dlod(six,float4(u,0,0)).r:tex2Dlod(five,float4(u,0,0)).r;
 if(slot.x>4.5&&any(abs(mark-folk)<.00196))who=1;
 // A car's paint is as dark as real paint: no factor for walls, no lighter black, or road salt shone white and a burnt wreck pale green; and the looks to either side
 // below (posts, twigs) cut dark teeth into the lower edge of its bumpers (Snow1480 s59, s95, s97).
 float ride=slot.x>4.5?any(abs(mark-rides.xyz)<.00196):0;
 c*=lerp(1,lerp(min(pow(.42/max(own,.02),.55),2.3),min(pow(max(own,.02),-.55),3.5),who),smoothstep(.025,.09,own)*(1-ride))*lerp(1,man.z,who)*lerp(1,rides.w,ride);
 // Dark yellow-brown cloth and leather came out mustard (her jacket is 78,51,16 in its picture: saturation .8). Skin never is that strong, not dark skin either
 // (43 heads of the game measured: .62 at most), red hair is redder: only those browns lose their colour in this light. All of it off everybody made faces grey-green (Snow1355).
 float hi=max(raw.r,max(raw.g,raw.b)),lo=min(raw.r,min(raw.g,raw.b)),brown=smoothstep(.62,.76,1-lo/max(hi,.01))*smoothstep(.30,.48,(raw.g-raw.b)/max(raw.r-raw.b,.01))*step(raw.g,raw.r)*smoothstep(.45,.30,own);
 c=lerp(c,dot(c,float3(.3,.59,.11)),slot.y*who*lerp(.13,1,brown))*lerp(1,float3(1.10,.97,1.04),slot.y*who);      // the light of the game's cloudy sky is green: white cotton stood green beside white snow, skin olive
 // On the rink they do not stand on snow in the sun but on dark ice in the shade of the towers: pale trousers and jackets shone nearly white there (Snow1550 s243, s252).
 // man.w = what is left of this light for them, over the first metre from the edge.
 float2 rim=min(P.xy-ice.xy,ice.zw-P.xy);if(P.z>man.x&&P.z<man.y&&man.w>0)c*=lerp(1,man.w,who*saturate(min(rim.x,rim.y)));
 c*=m.z*below*seen*away*(1-under)*(1-who*saturate(dot(n.xy,sun.xy)*sun.z));      // who stands facing the low sun has light enough: both together burnt a white shirt out at 16:00 (Snow1359)
 // What stands thin and free gets less: the lamp post stood nearly white before its wall (Snow1355 stone_13_b, 155 beside 115). Its paint cannot tell it from the
 // wall, its width can: five looks to either side, up to 0.8 m, until what is seen there lies more than half a metre further back. Posts, trunks, twigs, rails.
 [branch]if(k.w>.01&&who+ride<.5&&w<70){float2 open=1,wide=0,here[7];float far_[5]={.1,.2,.35,.55,.8},step_[5]={.1,.1,.15,.2,.25};
  // One look that falls through a narrow gap is no edge when the next two meet the thing again: the gap at a car's wheel arch threw four dark copies of itself
  // over the bumper, .1 .2 .35 and .55 m beside it (Snow1482 s75: 27, 54, 94, 145 pixels, each as wide as the gap).
  [unroll]for(int i=0;i<5;i++){float e=far_[i]*slot.z/w;here[i]=1-smoothstep(slot.w>.5?.40:.45,slot.w>.5?1.5:.70,float2(away_(u+float2(e,0),v.w),away_(u-float2(e,0),v.w))-w);}here[5]=1;here[6]=0;
  [unroll]for(int j=0;j<5;j++){open*=max(here[j],here[j+1]*here[j+2]);wide+=open*step_[j];}
  // How far back the background lies counts softly: behind the foot of a parasol pole is its own table, and the light jumped where the table begins (Snow1497). Close by
  // the five steps stand as copies of the edge, zigzags on the fringe of the cloth; far off, where a post is seen against its wall, it works as before.
  c*=1-k.w*(slot.w>.5?smoothstep(6,20,w):1)*smoothstep(.70,.40,wide.x+wide.y);}
 return float4(c*snow.rgb,0);})";
static bool program(IDirect3DDevice9* d){
 if(psh)return true;if(bad)return false;bad=true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;ID3DBlob *b=nullptr,*e=nullptr;
 if(FAILED(cc(PS_WALL,strlen(PS_WALL),"wall",nullptr,nullptr,"main","ps_3_0",0,0,&b,&e))){Log("winter wall light: %s",e?(const char*)e->GetBufferPointer():"?");return false;}
 const HRESULT hr=d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&psh);b->Release();if(FAILED(hr))return false;bad=false;return true;
}
// People in the afternoon: the exposure lifts them a second time, a white shirt stood at 193 beside snow of 165 (Snow1355, 16:00), so they get a little less then. At dusk they need more, not
 // less: the 198 measured there at 17:10 was a car's headlight, and without one she was black before pale snow (Snow1357: face 32, shirt 57, snow 144).
static float wanted(){
 if(T_wall<0){char s[16]="";GetPrivateProfileStringA("Winter","SnowBounce","1",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());T_wall=std::max(0.f,std::min(3.f,float(atof(s))));Log("snow light on walls: %.2f",T_wall);}
 return T_wall;
}
static const Kind& kind(IDirect3DPixelShader9* p){            // from its own code: light from the sun (c17 c18), from the sky and from below (c37 c38), and the four pictures of the scene
 auto it=kinds.find(p);if(it!=kinds.end())return it->second;if(kinds.size()>4000)kinds.clear();Kind q;UINT n=0;
 if(SUCCEEDED(p->GetFunction(nullptr,&n))&&n>8&&n<(1u<<20)){std::vector<DWORD> w(n/4+1);if(SUCCEEDED(p->GetFunction(w.data(),&n))){
  int c=0,s=0;const size_t end=n/4;auto type=[](DWORD t){return int((t>>28)&7)|int((t>>8)&0x18);};
  for(size_t i=1;i<end&&(w[i]&0xffff)!=0xffff;){const DWORD t=w[i];const UINT op=t&0xffff;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const UINT len=(t>>24)&15;if(i+len>=end)break;
   if(op==66&&len==3&&type(w[i+2])==1&&!(w[i+2]&0x7ff)&&type(w[i+3])==10&&((w[i+3]&0x7ff)==5||(w[i+3]&0x7ff)==6))q.mark=w[i+3]&0x7ff;      // the kinds of things, read at the pixel itself
   if(op==31&&len>=2){if(type(w[i+2])==10&&(w[i+2]&0x7ff)<5)s|=1<<(w[i+2]&0x7ff);}
   else if(op!=81)for(UINT j=2;j<=len;j++)if((w[i+j]&0x80000000u)&&type(w[i+j])==2)switch(w[i+j]&0x7ff){case 17:c|=1;break;case 18:c|=2;break;case 37:c|=4;break;case 38:c|=8;break;case 66:c|=16;break;case 209:c|=32;break;}
   i+=1+len;}
  q.lights=(c&15)==15&&(c&48)&&(s&23)==23;q.logs=(c&32)!=0;}}
 return kinds[p]=q;
}
// render thread, right after a full-screen draw of the game, everything it had bound still in place. true: draw the same thing once more, then call done()
static DWORD keep[8];static float kept[10][4];static IDirect3DPixelShader9* was=nullptr;static IDirect3DBaseTexture9* lid0=nullptr;static double from=0;
// The factor 3.2 and the lighter paint are there for walls. Coats, jeans and faces got them as well and shone whiter than the snow (Snow1168 s15, Snow1152 s26).
// People get the light of the snow, white cloth 1.3 times, skin twice, dark leather 3.5 times: with the bare light the player was a black shape before the snow (Snow1181 s02).
// The game writes a number for the kind of thing into the fourth picture of its scene (c52 of every shader of the
// world: 0 the city, 1 people, 129 the player, 3 trees) and its light reads it from slot 5 or 6; the number of people is taken from their own draws. ICE: the rink, where all that the game
// draws is people, for a light that has no such picture. winter_tune folk= : strength, -1 = like walls.
static const float ICE[2][4]={{-140.8f,461.2f,-102.f,485.6f},{8.4f,11.2f,0,0}};static float folk[4]={-9,-9,-9,-9};static int folks=0;
static float ride[3]={2.f/255,130.f/255,-9};static int rides=2;      // both learnt in Snow1502 (with the first car, and with the mark 128 people have too): known from the start, a third may still be learnt
static void wheeled(IDirect3DDevice9* d){                    // in a car's draw into the scene, from Skin.h: which number has it? The player's own may have another
 static LONG last=-99;if(rides>=3||g_presents-last<16&&g_presents>=last)return;last=g_presents;float v[4]={};if(FAILED(d->GetPixelShaderConstantF(52,v,1))||!(v[0]>.5f/255&&v[0]<=1))return;
 for(int i=0;i<rides;i++)if(fabsf(ride[i]-v[0])<.5f/255)return;for(int i=0;i<folks;i++)if(fabsf(folk[i]-v[0])<.5f/255)return;ride[rides++]=v[0];Log("snow light on walls: cars are kind %.2f in the game's scene",v[0]*255);
}
static bool ask(){return g_wallWant&&(g_pedDraw&4)&&!(g_presents&31)&&folks<4&&T_folk>=0;}
static void who(IDirect3DDevice9* d){                        // right after a person's draw into the scene
 float v[4]={};if(FAILED(d->GetPixelShaderConstantF(52,v,1))||!(v[0]>.5f/255&&v[0]<=1))return;
 for(int i=0;i<folks;i++)if(fabsf(folk[i]-v[0])<.5f/255)return;folk[folks++]=v[0];Log("snow light on walls: people are kind %.2f in the game's scene",v[0]*255);
}
static const D3DRENDERSTATETYPE rs[]={D3DRS_ALPHABLENDENABLE,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_COLORWRITEENABLE};static const DWORD want[]={1,D3DBLEND_ONE,D3DBLEND_ONE,D3DBLENDOP_ADD,0,0,7};
static const D3DSAMPLERSTATETYPE ss[]={D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE};static const DWORD sw[]={D3DTADDRESS_CLAMP,D3DTADDRESS_CLAMP,D3DTEXF_POINT,D3DTEXF_POINT,D3DTEXF_NONE,0};static DWORD s0[6];
// QA runs, not with the tune word mute=1: what this one draw costs on the graphics card. The answers are fetched some pictures later and never waited for.
struct Clock{IDirect3DQuery9 *whole=nullptr,*hz=nullptr,*a=nullptr,*b=nullptr;int state=0;};static Clock clocks[6];static int turn=0;static Clock* now_=nullptr;static double card=0;static int cards=0;
static void clockOn(IDirect3DDevice9* d){
 static const bool qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;now_=nullptr;if(!qa||T_mute>.5f)return;for(auto& c:clocks)if(c.state==1){BOOL no=TRUE;UINT64 hz=0,x=0,y=0;if(c.whole->GetData(&no,sizeof no,0)!=S_OK||c.hz->GetData(&hz,8,0)!=S_OK||c.a->GetData(&x,8,0)!=S_OK||c.b->GetData(&y,8,0)!=S_OK)continue;c.state=0;if(!no&&hz&&y>x){card+=1000.*double(y-x)/double(hz);cards++;}}
 Clock& c=clocks[turn++%6];if(c.state)return;auto r=Raw::of(d);auto make=[&](D3DQUERYTYPE t,IDirect3DQuery9*& q){return q||SUCCEEDED(r->CreateQuery(t,&q));};
 if(!make(D3DQUERYTYPE_TIMESTAMPDISJOINT,c.whole)||!make(D3DQUERYTYPE_TIMESTAMPFREQ,c.hz)||!make(D3DQUERYTYPE_TIMESTAMP,c.a)||!make(D3DQUERYTYPE_TIMESTAMP,c.b))return;c.whole->Issue(D3DISSUE_BEGIN);c.a->Issue(D3DISSUE_END);now_=&c;
}
static void clockOff(){if(!now_)return;now_->b->Issue(D3DISSUE_END);now_->hz->Issue(D3DISSUE_END);now_->whole->Issue(D3DISSUE_END);now_->state=1;now_=nullptr;static DWORD told=0;if(cards>50&&GetTickCount()-told>4000){told=GetTickCount();Log("snow light on the card: %.3f ms a frame, mean of %d",card/cards,cards);card=0;cards=0;}}
static bool again(IDirect3DDevice9* d){
 if(on||bad||dead||!stamp||T_off>.5f||sampled!=g_presents)return false;
 IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return false;const Kind q=kind(p);p->Release();if(!q.lights)return false;
 // The eye of this very picture. The script's camera stands still while a scene of the game plays (Snow1434: 34.5 m for two minutes, through the hamburger shop, the yard and
 // her flat): with it every place came out metres off, and the roofs of another spot cut hard shapes into people and curtains.
 const P eye=T_wround>.5f?Sync::camera():f.cam;static P last_={};const bool cut=(eye-last_).dot(eye-last_)>64;last_=eye;
 float sunNow[2][4]={};const bool room=T_wround>.5f&&(Daylight::inside(700)||(g_rwHour>6.5f&&g_rwHour<19.5f&&SUCCEEDED(d->GetPixelShaderConstantF(17,sunNow[0],2))&&sunNow[1][3]<.01f));      // between these hours no weather of timecyc.dat has a sun of nought outdoors (but TEMP at 9:00), rooms have; before and after several have (RAIN, DRIZZLE, LIGHTNING, CLOUDY at 5:00). Without a cut of the camera it fades over
 float zg,ff;static float street=14;static bool ground=false;if(Snow::Land::peek(eye.x,eye.y,zg,ff)){street=ground&&!cut?street+(zg-street)*.05f:zg;ground=true;}
 // by day, over snow, with the camera in the open street: not in the subway
 // The white day (Daylight.h): brick 57 -> 80 and stone 80 -> 115 of 255 (Snow1351), and while the sun is low the snow still throws up what the sky gives it.
 const float goal=wanted()*(1+.75f*Daylight::white)*std::max(sat(1-f.night*1.25f),.45f*Daylight::dusk())*(!ground||eye.z<street-3.5f||room?0.f:1.f);      // in a room neither: its lamps and windows are all the light it has
 if(cut)share=goal;      // a cut of the camera: no fading over from the street into a room
 if(at!=g_presents){at=g_presents;static double last=0;const double now=nowMs(),dt=std::min(.1,(now-last)*.001);last=now;share+=(goal-share)*float(std::min(1.,dt*3));}
 if(share<.01f)return false;float L[2][4],A[2][4];if(FAILED(d->GetPixelShaderConstantF(17,L[0],2))||FAILED(d->GetPixelShaderConstantF(37,A[0],2))||!program(d))return false;from=nowMs();
 // What lies on the ground gets the light of the sky and, where no house stands before it, the sun's; snow gives nearly all of it back, a little bluer.
 static const float folkTint[3]={1.10f,.97f,1.04f};const float up=sat((-L[0][2]-.25f)*1.3333f)*cloudy,flat=std::max(.05f,sqrtf(L[0][0]*L[0][0]+L[0][1]*L[0][1])),sunny=std::max(0.f,L[1][3])*up;const float tint[3]={.93f,.95f,.97f};float c[10][4]={};memcpy(c[5],ICE,32);memcpy(c[7],folk,16);c[8][0]=T_folk>=0&&folks+rides>0?float(q.mark):0.f;for(int i=0;i<3;i++)c[9][i]=ride[i];c[9][3]=1.1f/gain;c[8][1]=.95f*Daylight::white;c[8][3]=T_wround;c[8][2]=.5f*sqrtf(vp[0]*vp[0]+vp[4]*vp[4]+vp[8]*vp[8]);c[6][2]=std::max(0.f,T_folk)*(1+.04f*Daylight::white)*(1-.25f*Daylight::after()*Daylight::white*(1-Daylight::dusk()))*(1+T_wdusk*Daylight::dusk())/gain;c[6][3]=T_folk>=0&&Court::ours()?std::max(.01f,T_wice):0.f;
 float g[3];for(int i=0;i<3;i++)g[i]=std::max(0.f,A[0][i])+std::max(0.f,L[1][i])*sunny;const float grey=g[0]*.3f+g[1]*.59f+g[2]*.11f;      // the game's cloudy sky light is green: white snow under grey cloud is not
 for(int i=0;i<3;i++)c[0][i]=share*gain*tint[i]*(g[i]+(grey-g[i])*.65f);c[0][3]=q.logs?1.f:0.f;for(int i=0;i<3;i++)onSkin[i]=c[6][3]>0?c[0][i]*c[6][2]*.9f*(1+(folkTint[i]-1)*c[8][1]):0;onSkinAt=g_presents;      // .9: measured on her face, neck and coat (Snow1217, lightfit.py)

 c[1][0]=street;c[1][1]=26;c[1][2]=.30f;c[1][3]=T_wthin*Daylight::white;c[2][0]=eye.x;c[2][1]=eye.y;c[2][2]=eye.z;c[3][0]=-L[0][0]/flat;c[3][1]=-L[0][1]/flat;c[3][2]=T_wsun*flat*Daylight::white*std::max(Daylight::after(),1-Daylight::dusk());c[3][3]=.16f;
 IDirect3DTexture9* roof=Storm::lidTex&&Storm::roofs.ready?Storm::lidTex:nullptr;c[4][0]=roof?float(Storm::roofs.g->x):0;c[4][1]=roof?float(Storm::roofs.g->y):0;c[4][2]=1.f/Storm::Shelter::N;c[4][3]=roof?1.f:0.f;
 d->GetPixelShader(&was);d->GetPixelShaderConstantF(0,kept[0],10);for(int i=0;i<7;i++){d->GetRenderState(rs[i],&keep[i]);if(keep[i]!=want[i])d->SetRenderState(rs[i],want[i]);}
 lid0=nullptr;d->GetTexture(9,&lid0);for(int i=0;i<6;i++){d->GetSamplerState(9,ss[i],&s0[i]);if(s0[i]!=sw[i])d->SetSamplerState(9,ss[i],sw[i]);}d->SetTexture(9,roof);d->SetPixelShader(psh);d->SetPixelShaderConstantF(0,c[0],10);on=true;draws++;
 static DWORD told=0;static int first=0;if(first<3||GetTickCount()-told>20000){first++;told=GetTickCount();D3DSURFACE_DESC g={};IDirect3DSurface9* o=nullptr;if(SUCCEEDED(d->GetRenderTarget(0,&o))&&o){o->GetDesc(&g);o->Release();}DWORD st=0,ref=0;d->GetRenderState(D3DRS_STENCILENABLE,&st);d->GetRenderState(D3DRS_STENCILREF,&ref);
  Log("snow light on walls %.2f: sky %.2f %.2f %.2f, from below %.2f %.2f %.2f, sun %.2f %.2f %.2f x%.2f high %.2f, ours %.2f %.2f %.2f, street %.1f camera %.1f, target %ux%u format %d, stencil %u/%u, %s depth, %.2f draws and %.3f ms a frame, kinds in slot %d, %d for people",share,A[0][0],A[0][1],A[0][2],A[1][0],A[1][1],A[1][2],L[1][0],L[1][1],L[1][2],L[1][3],-L[0][2],c[0][0],c[0][1],c[0][2],street,eye.z,g.Width,g.Height,int(g.Format),st,ref,q.logs?"logarithmic":"ordinary",times?double(draws)/times:0,times?ms/times:0,q.mark,folks);ms=0;times=draws=0;}
 clockOn(d);return true;
}
static void done(IDirect3DDevice9* d){
 if(!on)return;on=false;clockOff();d->SetPixelShader(was);d->SetPixelShaderConstantF(0,kept[0],10);for(int i=0;i<7;i++)if(keep[i]!=want[i])d->SetRenderState(rs[i],keep[i]);d->SetTexture(9,lid0);for(int i=0;i<6;i++)if(s0[i]!=sw[i])d->SetSamplerState(9,ss[i],s0[i]);
 if(was)was->Release();if(lid0)lid0->Release();was=nullptr;lid0=nullptr;ms+=nowMs()-from;static LONG seen=-1;if(seen!=g_presents){seen=g_presents;times++;}
}
static void lose(){for(auto& c:clocks){for(auto q:{&c.whole,&c.hz,&c.a,&c.b}){if(*q)(*q)->Release();*q=nullptr;}c.state=0;}now_=nullptr;kinds.clear();if(psh)psh->Release();psh=nullptr;bad=false;on=false;}
}
