// What the snow bed is made of. Four states, blended by what the simulation says about each spot (vertex colour 2):
// loose fresh snow, trodden or rolled snow, lanes worn to wet asphalt with ice and grit, and soaked slush.
namespace GroundShade {
// A partial install must still draw the original ground. Decide once before
// compiling, so a device reset and the Remix builder see the same UV layout.
static int roadAsked=-1;                                   // brew.cpp asks for both
static bool roadSurface(){
 if(roadAsked>=0)return roadAsked>0;
 static const bool enabled=[](){
  if(!Snow::Wet::option("RoadSurface"))return false;
  auto present=[](const std::string& path){FILE* f=open(path);if(!f)return false;fclose(f);return true;};
  if(IsRemix()){
   for(auto stem:{"brine1","brine2","brine3","imprint"})for(auto ext:{"_a.dds","_n.dds","_h.dds","_r.dds"})
    if(!present(std::string(stem)+ext))return false;
  }else for(auto f:{"paving_ff.dds","thaw_ff.dds","imprint_ff.dds"})if(!present(f))return false;
  Log("road surface: %s",IsRemix()?"Remix":"FusionFix");return true;
 }();
 return enabled;
}
static const char* const snowDay=R"(
 float3 snowDay(float up,float sun,float sky,float3 inside){return lerp(float3(.330,.352,.392),float3(.448,.464,.492),up)*lerp(float3(.44,.475,.525),1,sky)*(snowSunC.w*snowSkyC.rgb)+sun*float3(.590,.576,.548)*(snowSun.w*snowSunC.rgb)*inside*lerp(.62,1,sky);})";
static IDirect3DVertexShader9* vsh=nullptr;static IDirect3DPixelShader9 *psh=nullptr,*pshCars=nullptr;
static IDirect3DTexture9 *snow=nullptr,*lane=nullptr,*laneN=nullptr,*pack=nullptr,*clods=nullptr,*rolled=nullptr;
static int tries=0;
static bool textures(IDirect3DDevice9* d){                // six of 2048, 34 MB on the graphics card only
 if(snow)return true;if(tries>40)return false;tries++;
 IDirect3DTexture9** to[6]={&snow,&lane,&laneN,&pack,&clods,&rolled};static const char* name[6]={"ground_ff.dds","road_ff.dds","slush_ff.dds","packed_ff.dds","clods_ff.dds","rolled_ff.dds"};
 static const char* road[6]={nullptr,"paving_ff.dds","thaw_ff.dds",nullptr,nullptr,"imprint_ff.dds"};
 bool ok=true;for(int i=5;i>=0;i--){*to[i]=readDDS(d,roadSurface()&&road[i]?road[i]:name[i],true);ok&=*to[i]!=nullptr;}
 if(!ok)for(auto p:to){if(*p)(*p)->Release();*p=nullptr;}else tries=0;
 Log("ground textures on the card: %d",ok);return ok;
}
static void lose(){for(auto p:{&snow,&lane,&laneN,&pack,&clods,&rolled}){if(*p)(*p)->Release();*p=nullptr;}tries=0;}
// The same shader made for its distance, its hour and with or without cars (LEAN in the text): zone*4 + day*2 + cars. Only what shaders.bin holds ready is taken, nothing is compiled in the game.
static IDirect3DPixelShader9* lean[16]={};static int warmed=0;
static const D3D_SHADER_MACRO* leanNames(int i){
 static const D3D_SHADER_MACRO v000[]={{"LEAN","1"},{"ZONE","0"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v001[]={{"LEAN","1"},{"ZONE","0"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v010[]={{"LEAN","1"},{"ZONE","0"},{"DAY","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v011[]={{"LEAN","1"},{"ZONE","0"},{"DAY","1"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v100[]={{"LEAN","1"},{"ZONE","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v101[]={{"LEAN","1"},{"ZONE","1"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v110[]={{"LEAN","1"},{"ZONE","1"},{"DAY","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v111[]={{"LEAN","1"},{"ZONE","1"},{"DAY","1"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v200[]={{"LEAN","1"},{"ZONE","2"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v201[]={{"LEAN","1"},{"ZONE","2"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v210[]={{"LEAN","1"},{"ZONE","2"},{"DAY","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v211[]={{"LEAN","1"},{"ZONE","2"},{"DAY","1"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v300[]={{"LEAN","1"},{"ZONE","3"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v301[]={{"LEAN","1"},{"ZONE","3"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v310[]={{"LEAN","1"},{"ZONE","3"},{"DAY","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO v311[]={{"LEAN","1"},{"ZONE","3"},{"DAY","1"},{"CARS","1"},{nullptr,nullptr}};
 static const D3D_SHADER_MACRO* const all[16]={v000,v001,v010,v011,v100,v101,v110,v111,v200,v201,v210,v211,v300,v301,v310,v311};return all[i];}
static void leanMake(IDirect3DDevice9* d,pD3DCompile cc,const char* s){
 if(!roadSurface())return;int n=0;for(int i=0;i<16;i++){if(lean[i]){n++;continue;}const auto m=leanNames(i);if(!Brew::ready(s,strlen(s),"ps_3_0",m))continue;
  ID3DBlob *code=nullptr,*err=nullptr;if(SUCCEEDED(cc(s,strlen(s),"ground",m,nullptr,"main","ps_3_0",0,0,&code,&err))&&code&&SUCCEEDED(Brew::snow(d,code->GetBufferPointer(),code->GetBufferSize(),&lean[i])))n++;if(code)code->Release();if(err)err->Release();}
 warmed=0;Log("ground shader: %d of 16 made for distance and hour",n);}
// after a fault (Mend.h): made again at the next picture
static IDirect3DVertexShader9* vs2=nullptr;static IDirect3DPixelShader9 *ps2=nullptr,*cars2=nullptr;static bool old9=false,tried9=false;
static void forget(){if(vsh)vsh->Release();if(psh)psh->Release();if(pshCars)pshCars->Release();vsh=nullptr;psh=pshCars=nullptr;if(vs2)vs2->Release();if(ps2)ps2->Release();if(cars2)cars2->Release();vs2=nullptr;ps2=cars2=nullptr;old9=tried9=false;for(auto& p:lean){if(p)p->Release();p=nullptr;}}
// Test runs only: VIWinter\oldground.bin holds the three shaders of an earlier build, so that look and cost of old and new can be measured at one spot in one run. No package has the file.
static void turn(IDirect3DDevice9* d){
 if((T_oldground>.5f)==old9)return;
 if(!vs2||!ps2||!cars2){if(tried9)return;tried9=true;FILE* f=fopen("VIWinter\\oldground.bin","rb");if(!f)return;bool ok=true;
  for(int i=0;i<3&&ok;i++){UINT n=0;static std::vector<DWORD> code;ok=fread(&n,4,1,f)==1&&n>8&&n<200000&&!(n&3);if(!ok)break;code.resize(n/4);ok=fread(code.data(),1,n,f)==n&&SUCCEEDED(i?d->CreatePixelShader(code.data(),i==2?&cars2:&ps2):d->CreateVertexShader(code.data(),&vs2));}
  fclose(f);Log("test: earlier shaders of the ground ready %d",int(ok));if(!ok)return;}
 std::swap(vsh,vs2);std::swap(psh,ps2);std::swap(pshCars,cars2);old9=!old9;Log("test: ground drawn with the %s shaders",old9?"earlier":"new");
}
static bool program(IDirect3DDevice9* d){
 static int tried=0,made=-1;if(vsh&&psh&&pshCars&&(roadAsked<0||made==roadAsked))return textures(d);if(tried==life&&roadAsked<0)return false;tried=life;made=roadAsked;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 const char* v=R"(
 row_major float4x4 VP:register(c0);float4 O:register(c7);float4 track:register(c6);sampler2D marks:register(s0);sampler2D decks:register(s1);float4 cam:register(c8);float4 at:register(c9);float4 lens:register(c10);
 struct Out{float4 p:POSITION;float4 c:COLOR0;float4 m:TEXCOORD3;float2 uv:TEXCOORD0;float4 world:TEXCOORD1;float3 n:TEXCOORD2;float3 along:TEXCOORD4;float2 had:TEXCOORD5;};
 Out main(float4 p:POSITION,float2 n:NORMAL,float4 c:COLOR0,float4 m:COLOR1,float4 h:TEXCOORD0,float2 lane:TEXCOORD1){
  Out o;float3 w=O.xyz+p.xyz;float body=step(h.y,-.5),deep=0;
  // Far pieces: how deep the snow lies here goes on to the pixel, and what is pressed into it lowers the ground.
  // A near piece (at.z 2) has the marks it was built with as shape, h.w = how far they lower it here. Only what is missing comes from the map: the track behind the wheel.
  o.had=0;
  if(at.z*track.y>.5&&body<.5){
   float4 k=tex2Dlod(decks,float4((floor(w.xy)+.5)*track.z,0,0));float apart=frac((w.z-h.z)/64-k.r*(255./256.)+.5)-.5;
   float here=step(.5,k.g)*step(abs(apart)*64,1.3)*(1-smoothstep(82,93,length(w.xy-cam.xy))),by=step(1.5,at.z);
   deep=max(h.z,0)*here;
   if(deep+here*by>0){k=tex2Dlod(marks,float4((w.xy*16+.5)*track.w,0,max(at.w,0)));float low=deep-lerp(deep,deep*track.x,k.r)-k.g*.16*(1-k.r)*lerp(1,saturate(deep*40),by);
    if(by>.5){low-=h.w;low*=smoothstep(.004,.012,abs(low));o.had=float2(h.w-k.g*.16*(1-k.r)*(1-saturate(deep*40)),1);deep+=.0025;}
    // The table of heights is rounded to a centimetre: snow pressed thinner than that let the real road through, in black slots along the ruts (Snow1482 s45).
    low=min(low,max(0,max(h.z,0)-h.w*by-.012));w.z-=low;}
  }
  w.z+=h.x*smoothstep(.70,1,length(w.xy-cam.xy)/O.w);
  // Snow on things (at.w -2) ends on their surface: it is tested a little nearer to the eye than it lies, 4 mm and 2 mm more for each metre of distance. Along the
  // line of sight, so nothing moves on the screen; light and shadow take the true place. The game's own places are no more exact than that.
  // The game rounds the place of each building anew, by up to .35 % of the distance: 26 cm at 75 m, more than a roof's snow is thick at its rim. So from 30 m
  // on all snow is tested nearer, 4 mm for each further metre and never more than half a metre.
  // (From 3 m on 1.8 mm for each metre: closer by, too, a building piece stood higher than the thin snow in a rut.)
  float3 eye=cam.xyz-w;float off=length(eye);eye*=max(at.w<-1.5?min(.2,.002+.004/max(off,.02)):0,min(.5,.006+.004*off)/max(off,1));
  o.p=mul(float4(w+eye,1),VP);o.p.z=lens.x*o.p.w+lens.y;o.c=c;o.m=m;o.uv=(at.xy+p.xy+h.zw*body)*.5;o.world=float4(w,deep);o.n=float3(n,sqrt(saturate(1-dot(n,n))));o.along=float3(lane,h.y);return o;})";
 // Daylight on snow, the one place for it: ground, pond ice and the trees of the lab all ask here. up 0..1 = how much it faces the sky, sun 0...94, sky 0..1 = open to it.
 static const std::string whole=std::string(Lamps::read)+Sun::read+snowDay+R"(
 sampler2D snow:register(s0);sampler2D city:register(s1);sampler2D lane:register(s2);sampler2D laneN:register(s3);sampler2D pack:register(s4);sampler2D clods:register(s5);sampler2D rolled:register(s6);sampler2D marks:register(s8);float4 track:register(c5);
 float bed(float4 k,float deep){return lerp(deep,deep*track.x,k.r)+k.g*.16*(1-k.r);}
 float4 eye:register(c0);float4 style:register(c1);float4 far:register(c2);float4 glow:register(c4);float4 carA[4]:register(c10);float4 carB[4]:register(c14);
 float vn(float2 p){float2 i=floor(p),f=p-i;f*=f*(3-2*f);float4 X=i.x+float4(0,1,0,1),Y=i.y+float4(0,0,1,1);X-=97*floor(X/97);Y-=89*floor(Y/89);float4 a=frac(X*.1031+.013),b=frac(Y*.1137+.071),d=a*(b+33.33)+b*(a+33.33)+a*(a+33.33);a+=d;b+=d;float4 k=frac((a+b)*a);return lerp(lerp(k.x,k.y,f.x),lerp(k.z,k.w,f.x),f.y);}
 float3 stone(float3 c){c=min(c,.44);return lerp(c,dot(c,.3333),.75);}      // wet stone: grey, whatever sign or lamp it mirrors, and white paint only as a hint
 float4 rings[4]:register(c6);float4 stain[9]:register(c20);                      // [0].x = how many, then place x y, radius, how much of it still shows
 #define L snowSun.xyz
 static const float tall=.022*.5;                       // the highest clod in units of its 2 m tile
 // LEAN: the same picture for less (T_gshade). ZONE = how far this piece begins from the eye: 0 near, 1 from 22 m, 2 from 60 m, 3 from 93 m. Every term left out there is nought
 // at that distance by its own fade, so nothing changes at the border. DAY: no lamps, night is exactly 0.
 // What lies here now, for the rays of the 64-bit renderer (COLOR1 to 3: own colour, direction, shine; kept only where it asks for them). Without it they took the snow for the asphalt below it.
 struct So{float4 a:COLOR0,b:COLOR1,c:COLOR2,d:COLOR3;};
 static float3 gbN=float3(0,0,1);static float gbA=.95,gbK=1,gbW=0;
 So snowSo(float4 o){So q;float k=o.a*gbK;q.a=o;q.b=float4(float3(.935,.945,.957)*clamp(gbA,.25,1)*(1-.55*gbW),k);q.c=float4(gbN*.5+.5,k);q.d=float4(.02+.6*gbW,.10+.6*gbW,.502,k);return q;}
 float4 snowShade(float4 c,float4 m,float2 uv,float4 place,float3 n,float3 along,float2 had,float2 pixel){
  float3 world=place.xyz,v=world-eye.xyz;float d=length(v);
  float4 shone=sunlit(world,normalize(n));      // asked first: further down no register is free
#ifdef DAY
  const float night=0;
#else
  float night=eye.w;
#endif
  v/=d;n=normalize(n);
  // Tracks beyond the near pieces: slope, dark crumbled walls, light packed floor and lumpy rim from the map of marks.
  float2 t=(world.xy*16+.5)*track.w,tx=ddx(t),ty=ddy(t);
  float2 wx=ddx(world.xy),wy=ddy(world.xy),hd=float2(ddx(had.x),ddy(had.x));float wd=wx.x*wy.y-wx.y*wy.x;wd=abs(wd)<1e-9?1e-9:wd;float2 has=float2(hd.x*wy.y-hd.y*wx.y,hd.y*wx.x-hd.x*wy.x)/wd;      // the slope of the marks a near piece already has
#ifdef LEAN
  float2 dx=ddx(uv),dy=ddy(uv),sx=ddx(along.xy),sy=ddy(along.xy);
#endif
#if !defined(OLDROAD)&&!defined(LEAN)
  t+=(tex2D(clods,uv*.83+.19).ag-.5)*track.w*2.6*saturate(1.6-d*.02);      // no wheel leaves a ruler's edge
#endif
#if ZONE<3
  [branch]if(place.w>.002){
#ifdef LEAN
   t+=(tex2Dgrad(clods,uv*.83+.19,dx*.83,dy*.83).ag-.5)*track.w*2.6*saturate(1.6-d*.02);
#endif
   float deep=max(place.w-.0025*had.y,0),e=track.w;float4 k=tex2Dgrad(marks,t,tx,ty),R,G;      // R G: press and rim of the four neighbours +x -x +y -y
   k.a=k.r*saturate(k.b*6);
   float2 q9=tex2Dgrad(marks,t+float2(e,0),tx,ty).rg;R.x=q9.x;G.x=q9.y;q9=tex2Dgrad(marks,t-float2(e,0),tx,ty).rg;R.y=q9.x;G.y=q9.y;q9=tex2Dgrad(marks,t+float2(0,e),tx,ty).rg;R.z=q9.x;G.z=q9.y;q9=tex2Dgrad(marks,t-float2(0,e),tx,ty).rg;R.w=q9.x;G.w=q9.y;
   R=lerp(deep,deep*track.x,R)+G*.16*(1-R);
   float firm=1-.9*saturate(m.r*1.3),here=bed(k,deep),mid=dot(R,.25);
   // Between its corners the mesh knows its marks only as a straight line: that much difference is no new mark. Without it every triangle on the rim of a print was lit as a flat plate.
   float all=had.y>.5?saturate((abs(deep-here-had.x)-.04*length(has)-.25*abs(had.x))*120-.9):1;      // near: only where the mesh is behind the wheel
   n=normalize(float3(n.xy/max(n.z,.2)-(float2(R.x-R.y,R.z-R.w)*8+min(had.y,1)*has)*firm*all,1));
   float wall=4*k.r*(1-k.r)*firm,hollow=saturate((mid-here)*18)*firm,rim=saturate(k.g*4)*(1-k.r)*firm;
   c.r*=lerp(1,(1-.07*k.a)*(1-.20*hollow*(1-.65*k.r))*(1-.13*wall+.05*rim),all);m.b=max(m.b,k.a*firm);c.g=max(c.g,.07*k.a*firm);c.b=max(c.b,rim*.46*all);
#ifdef OLDROAD
   along.z*=lerp(1,1-k.a,all);      // (as before: the text for the old road has no register left)
#else
   along.z=lerp(along.z,max(along.z*(1-k.a),.38*k.a*step(1e-4,abs(along.y))),all);
#endif
   m.a*=1-.30*wall*all*saturate(.5-dot(n.xy,L.xy)*1.6);
   // The wheel that has just gone by, in an old rut too: what had fallen into it is pressed flat, a shade greyer, and whitens under new snow within a minute. In slush a dark wet band that closes.
#ifndef OLDROAD
   k.b*=saturate(k.r*2.5);k.a=saturate(m.r*1.7-.12);      // b = how newly, a = slush. Written short: the shader has all 32 registers in use
   c.rb*=1+float2(.055,-.75)*k.b*(1-k.a);c.b=max(c.b,.68*wall*(1-k.a));along.z=max(along.z,.42*k.b*(1-k.a)*step(-.5,along.z));
   // The tread it has pressed into that floor: blocks in rows, low ridges between them, along its own way.
#if ZONE<1
   k.b=k.b*k.b*(1-k.a)*saturate(1.7-.13*d)*smoothstep(.45,.8,k.r)*smoothstep(.10,.62,vn(world.xy*3.1+11)*.6+vn(world.xy*11.3)*.4+.45*k.b*k.b);
   {R.x=tex2Dlod(marks,float4((floor(world.xy*16+.5)+.5)*track.w,0,0)).a;k.b*=step(.002,R.x);sincos((R.x*255-1)*.0123685,R.y,R.x);
    R.zw=float2(world.x*R.y-world.y*R.x,dot(world.xy,R.xy))*float2(22,16.3);R.w+=.5*floor(R.z);R.z=abs(frac(R.z)-.5);R.w=frac(R.w)-.5+.10*(vn(world.xy*23)-.5);G.x=smoothstep(.22,.42,abs(R.w));G.y=max(G.x,smoothstep(.30,.46,R.z));
    G.z=k.b;
#ifdef LEAN
    // Fade the 1/22 m tread from four pixels to two. Leave packing and wetness alone.
    G.z*=1-glow.w*saturate(88*max(length(wx),length(wy))-1);
#endif
    c.r*=1+.08*(G.y-.45)*G.z;n=normalize(n-float3(R.xy*(R.w>0?1:-1)*G.x*(1-G.x)*.8*G.z,0));}
m.b=max(m.b,k.b*firm);m.rg=float2(saturate(m.r+.34*k.b*k.b*k.a*(1-m.r*.5)),max(m.g,k.b*k.a*.8));
#endif
#endif
  }
#endif
#if ZONE>1
  const float near=0,close=0;
#elif ZONE==1
  float near=.2*saturate(1.2-d*.02);const float close=0;
#else
  float near=saturate(1.15-d*.055)*.8+.2*saturate(1.2-d*.02),close=saturate(1.2-d*.16);
#endif
#ifndef LEAN
  float2 dx=ddx(uv),dy=ddy(uv);
#endif
  // --- fresh powder. The second look at the same material is turned by 37 degrees and four times finer: no direction of its own, no repeat.
  float2 fine=float2(uv.x*.7986-uv.y*.6018,uv.x*.6018+uv.y*.7986)*3.7+.31;
  float4 g0=tex2D(snow,uv),g1=tex2D(snow,fine);
  float2 a=g0.ag*2-1,b=g1.ag*2-1;b=float2(b.x*.7986+b.y*.6018,b.y*.7986-b.x*.6018);
  float4 k0=tex2D(pack,uv+.37);float crushed=saturate(c.b*3.2-.25);float packed=saturate(max(m.b*1.5,crushed)+(k0.r-.5)*m.b*1.2);
  // The edge of a rut is torn: crumbs of the body reach into it, spots of it into the body.
  float cut9=smoothstep(.26,.50,along.z+0)*step(-.5,along.z);
  float loose=1-packed;
  float2 r=lerp(a*lerp(.15,.30,close)*near+b*.24*close,(k0.ag*2-1)*lerp(.26,.42,crushed)*near,packed);
  float sky=1;                                           // light of the sky that gets into the grain here
  // --- rolled snow: grain and tread lines along the lane
  float roll=saturate(along.z*9-.15),threads=0;
#ifdef OLDROAD
  float2 lu=uv*1.5625;float4 s=tex2D(lane,lu),sn=tex2D(laneN,lu);float2 sr=sn.ag*2-1;
#else
  // Wet aggregate and crust have no preferred direction. Two different
  // periodic lattices meet without a seam at the 1024 m chunk UV wrap.
  float2 bedUV=uv*.5;
  float2 repairUV=float2(uv.x*147-uv.y*109,uv.y*147+uv.x*109)/512;
#ifdef LEAN
  // Untouched snow: nothing of the road shows (worn 0, ice and dry 1 whatever the textures say), so none of it is read.
  float used=step(1e-6,roll)+step(.06,m.r);float4 s=.24;
  [branch]if(used>.5)s=lerp(tex2Dgrad(lane,bedUV,dx*.5,dy*.5),tex2Dgrad(lane,repairUV,float2(dx.x*147-dx.y*109,dx.y*147+dx.x*109)/512,float2(dy.x*147-dy.y*109,dy.y*147+dy.x*109)/512),.38);
#else
  float4 base=tex2D(lane,bedUV),repair=tex2D(lane,repairUV);
  float4 s=lerp(base,repair,.38);
#endif
#ifdef LEAN
  // Ease the crust coordinates off their two metre repeat, continuous at the 512 UV wrap.
  float2 bend9=abs(frac(uv.yx*float2(83,57)/512)-.5);
  float4 sn=tex2D(laneN,uv+glow.w*.24*bend9);
#else
  float4 sn=tex2D(laneN,uv);
#endif
  float2 sr=sn.ag*2-1;
#if ZONE>1
  const float detail=0;
#else
  float detail=saturate(1.46-d*.033);
#endif
#endif
#ifdef LEAN
  cut9=0;[branch]
#endif
  if(roll>.01){
#ifdef OLDROAD
   float4 q=tex2D(rolled,along.xy*float2(.5,.125));
#elif defined(LEAN)
   float4 q=tex2Dgrad(rolled,along.xy*float2(.25,.125),sx*float2(.25,.125),sy*float2(.25,.125));
#else
   float4 q=tex2D(rolled,along.xy*float2(.25,.125));
#endif
#ifdef LEAN
   float2 px=wx,py=wy;
#else
   float2 sx=ddx(along.xy),sy=ddy(along.xy),px=ddx(world.xy),py=ddy(world.xy);
#endif
   float det=px.x*py.y-px.y*py.x;det=abs(det)<1e-9?1e-9:det;
   float2 gs=float2(sx.x*py.y-sy.x*px.y,sy.x*px.x-sx.x*py.x)/det,ga=float2(sx.y*py.y-sy.y*px.y,sy.y*px.x-sx.y*py.x)/det;
   float2 t=q.ag*2-1;float2 w=gs*t.x+ga*t.y;w*=min(1,1.2/max(length(w),1e-3));
   threads=(q.r-.5)*.8;                                  // how thick the smeared snow is here: under it the slush shows, under that the street
#ifdef OLDROAD
   float2 la=along.xy*float2(1.25,.125);float4 s1=tex2D(lane,la),n1=tex2D(laneN,la);t=n1.ag*2-1;float2 w1=gs*t.x+ga*t.y;w1*=min(1,1.4/max(length(w1),1e-3));
   s=lerp(s,s1,roll);sn=lerp(sn,n1,roll);sr=lerp(sr,w1,roll);
   r=lerp(r,r*.55+w*near*.62,roll);sky=lerp(1,q.b*.75+.30,roll*lerp(.5,.9,near));packed=max(packed,roll*.8);loose=1-packed;
#else
   // A junction can swap the lane basis in a single triangle. Discard the
   // stretched imprint there, keeping the isotropic aggregate and crust.
   float skew=abs(dot(gs,ga))+.5*abs(dot(gs,gs)-dot(ga,ga));
#if ZONE>1
   const float contact=0;
#else
   float contact=roll*saturate(along.z*3.0-.42)*saturate(1.38-2.9*skew)*saturate(1.43-.035*d);   // treads only where a tyre really pressed
#endif
#if defined(LEAN) && ZONE<2
   contact*=1-glow.w*saturate(64*max(length(sx),length(sy))-1);
#endif
   threads*=contact;
   // What wheels crushed and threw aside has no direction: lumps and holes of every size.
   float rough=roll*(1-contact);
#ifdef LEAN
   float4 q8=tex2Dgrad(clods,uv*.83+.19,dx*.83,dy*.83),q9=tex2Dgrad(clods,uv.yx*.31+.57,dx.yx*.31,dy.yx*.31);
#else
   float4 q8=tex2D(clods,uv*.83+.19),q9=tex2D(clods,uv.yx*.31+.57);
#endif
#if ZONE<2
   contact*=.30;r=lerp(r,r*.53+w*.91,contact);      // the lanes keep only a trace of tread: bars of it broke off wherever a lane was a little less worn
#endif
   r+=((q8.ag*2-1)*.22+(q9.ag*2-1)*.18)*rough*detail;threads+=((q8.r-.5)*.22+(q9.r-.5)*.28)*rough;
   sky=lerp(1,q.b,contact)*lerp(1,q8.b*q9.b,.34*rough*detail);packed=max(packed,roll*.8);loose=1-packed;
#endif
#ifdef LEAN
   cut9=smoothstep(.16,.86,along.z-threads*.42*roll+.10*(vn(world.xy*1.7+5)-.5))*step(-.5,along.z);
#endif
  }
#ifndef LEAN
  cut9=smoothstep(.16,.86,along.z-threads*.42*roll+.10*(vn(world.xy*1.7+5)-.5))*step(-.5,along.z);
#endif
#if ZONE<2
  [branch]if(c.b>.12&&d>4){float4 g2=tex2Dgrad(clods,uv*.41+.23,dx*.41,dy*.41);float hold=saturate(c.b*2.2)*(1-saturate(m.r*2))*saturate(d*.16-.6)*saturate(1.7-d*.03);r+=(g2.ag*2-1)*.42*hold;sky*=lerp(1,g2.b,.35*hold);}
#endif
  // --- steep walls take the material from the side, so that nothing is drawn out down a cut.
  float steep=smoothstep(.80,.56,n.z);float3 lean=float3(0,0,0);float side=0;
  if(steep>.01){
   float2 w2=n.xy*n.xy;w2/=w2.x+w2.y+1e-4;
   const float2 up2=float2(1.30,1.06);float4 p0=tex2Dgrad(clods,world.yz*up2,ddx(world.yz)*up2,ddy(world.yz)*up2),p1=tex2Dgrad(clods,world.xz*up2,ddx(world.xz)*up2,ddy(world.xz)*up2);   // crumbs that stand upright
   lean=(float3(0,p0.ag*2-1)*w2.x+float3(p1.a*2-1,0,p1.g*2-1)*w2.y)*lerp(.45,.78,saturate(c.b*2))*near;side=(.35+.65*pow(dot(float2(p0.b,p1.b),w2),.7))*.92;
   r*=1-steep;sky=lerp(sky,lerp(1,side,.8*near),steep);
  }
  // --- slush: icy grains and lumps in a film of water on the road. The more wheels, the higher the water stands against the ice (m.r).
  // t = how far this spot rises above the water: under it the road, at it grey translucent ice, over it white. One scale without an edge.
#ifdef OLDROAD
  float worn=lerp(saturate(m.r*5-.30),saturate((m.r*1.7-threads*1.25-.50)*3.2),roll*saturate(2.4-m.r*3)),W=lerp(-.38,.94,smoothstep(.12,1,m.r))+(tex2Dbias(laneN,float4(lu*.21+.4,0,1)).r-.5)*.34*saturate(4-4*m.r);
  W-=threads*roll*saturate(3-3*m.r)*.9;
  float t0=lerp(.5,sn.r,.22)-W,ice=1-exp(-max(0,t0+.26)*2.6),dry=smoothstep(-.02,.16,t0),white=pow(saturate((t0+.04)/.80),1.5);
  float3 slush=lerp(s.rgb*.5,lerp(float3(.560,.585,.615),float3(.760,.780,.805),white)*(1+(sn.b-.8)*.25*near+(g1.r-.5)*.14*close)*lerp(1,float3(.94,.90,.86),c.g*.7),ice);
  r=lerp(r,sr*lerp(.25,.45,close)*near*dry,worn);sky=lerp(sky,lerp(1,sn.b,dry*near),worn);
#else
#ifdef LEAN
  float worn=0,ice=1,dry=1;float3 slush=0;
  [branch]if(used>.5){
#endif
  // Land::street leaves a .11 line even on undisturbed lane centres.
  float traffic=saturate(along.z*3.1-.403);
  float shoulder=4*traffic*(1-traffic);
  float road=roll*detail;
  // Cut the interpolated banks with the actual fracture field. Keep some
  // high islands in the water and expose the low pockets within the bank.
  float relief=sn.r-.5+.26*(s.a-.24)+.35*(k0.r-.5);
  float wash=saturate(m.r*3.3)*saturate(4.3-4*m.r);
  float shore=m.r-.205-threads*.43-(.33*relief+.06)*wash;
#ifndef LEAN
  float
#endif
  worn=lerp(saturate(m.r*5-.30),smoothstep(-.097,.096,shore),roll);
  float W=lerp(-.38,.94,smoothstep(.105,.915,m.r))-threads*.55;
  float t0=.5+relief*lerp(.22,.80,road)-W;
#ifdef LEAN
  ice=smoothstep(-.21,.12,t0);dry=smoothstep(-.02,.32,t0);
#else
  float ice=smoothstep(-.21,.12,t0),dry=smoothstep(-.02,.32,t0);
#endif
  float salt=s.a*road*saturate(1.4-1.65*m.r);
  float3 paving=lerp(max(.055,lerp(s.rgb,dot(s.rgb,.3333),.72)*.74-.030),float3(.56,.57,.58),.42*roll)+salt*.16;   // dried salt and frost lie over the bare road
  float3 crust=lerp(float3(.655,.662,.668),float3(.860,.870,.880),dry);
  float blot=.62*vn(world.xy*.47+7)+.38*vn(world.xy*1.9-3);                                         // metres wide: drier and whiter here, soaked and dark there
#ifndef LEAN
  float3
#endif
  slush=lerp(paving,crust*(.83+.23*sn.b+.19*relief)*lerp(1,lerp(.90,1.07,smoothstep(.22,.78,blot)),roll),ice);
  // Sunken, translucent band at the foot of a broken edge. Its width
  // follows the local snow loss, rather than a screen-space outline.
  float rim=road*4*worn*(1-worn);
  float broken=road*saturate(shoulder*.58+rim+cut9*.29);
  r=lerp(r,sr*(.07+.87*dry)*max(near,road),worn);
  r+=sr*.59*broken*(1-worn);
  sky*=lerp(1,sn.b,saturate(worn*dry+broken)*detail);
  sky*=1-.21*rim*(1-sn.r);
  c.g=saturate(c.g+road*(shoulder*.18+rim*.19+traffic*.07)*saturate(.9-relief*2+s.a));
  dry=saturate(dry+salt*.79);
#ifdef LEAN
  }
#endif
#endif
  // --- loose clods. They stand out of the surface: the more broken the snow, the lower the level they grow from.
  float heap=saturate(c.b*1.40-.66),lump=0,block=0;float2 cr=0;float cs=1;
  [branch]if(heap>.004){
   float T=1-pow(heap,.35);float2 cu=uv;float level=T;float lod=max(0,log2(max(length(dx),length(dy))*2048)-.6);
#if ZONE<1
   [branch]if(d<22){
    float2 run=v.xy/min(v.z,-.22)*tall*saturate((n.z-.62)*3.4);                  // towards the eye, for a full height
    float step=(1-T)/9,h=1,H=0,was=1,wasH=0;
    [loop]for(int i=0;i<10;i++){
     H=tex2Dlod(clods,float4(uv+run*(h-T),0,lod)).r;
     if(H>=h)break;
     was=h;wasH=H;h-=step;
    }
    if(H>=h){float k=(was-wasH)/max((was-wasH)+(H-h),1e-4);h=lerp(was,h,saturate(k));}
    level=max(h,T);cu=uv+run*(level-T);
    // Shadow of one lump on the next: three looks towards the light.
    float2 to=L.xy/max(L.z,.34)*tall;float high=max(level,T);
    [unroll]for(int j=1;j<4;j++){float dz=j*.11;block=max(block,(tex2Dlod(clods,float4(cu+to*dz,0,lod)).r-high-dz-.03)*(4.5-j));}
    block=.62*saturate(block*1.1)*saturate(1.6-d*.07);
   }
#endif
   float4 q=tex2Dgrad(clods,cu,dx,dy);
   lump=saturate((q.r-T)*14+.35)*saturate(heap*14);
   lump=lerp(lump,heap*.75,saturate(d*.035-.5))*(1-steep);
   cr=(q.ag*2-1)*lerp(.62,.80,close);cs=.42+.58*pow(q.b,.65);
   sky*=lerp(1,q.b,saturate(1-(T-q.r)*5)*(1-lump)*saturate(heap*6)*.4);     // dark foot of each piece
  }
#if ZONE>1
  const float soft=0;
#else
  float soft=saturate(1.25-d*.022);
#endif
  r=lerp(r,cr*soft,lump);sky=lerp(sky,cs,lump);worn*=1-lump*.92;
  float body=step(along.z,-.5);lump=max(lump,body);
#ifdef LEAN
  [branch]if(body>.5)r=(tex2Dgrad(clods,uv*1.3,dx*1.3,dy*1.3).ag*2-1)*.42*near;
  sky=lerp(sky,max(sky,.70),body);
#else
  r=lerp(r,(tex2Dgrad(clods,uv*1.3,dx*1.3,dy*1.3).ag*2-1)*.42*near,body);sky=lerp(sky,max(sky,.70),body);
#endif
             // a clod is lit through from all sides
  float3 nn=normalize(n+float3(r,0)+lean*steep*(1-worn)*(1-lump)+float3(0,0,.12*body));
  // Light goes one to three centimetres into snow and comes back a little bluer: no hard terminator.
  float up=.5+.5*nn.z,raw=dot(nn,L),wrap=saturate((raw+.30)/1.30),sun=(wrap*.94)*lerp(.62,1,m.a)*(1-block);
  float3 inside=lerp(float3(.93,.985,1.05),1,saturate(raw*2.2));
  float3 day=snowDay(up,sun*snowOn(normalize(v)),sky,inside);
  // A wall of snow gets half the sky and the light of the snow in front of it. Mixed in, not a lower limit: as a limit it put one flat colour over the lumps, with a hard outline (plates in the kerb bank, Snow1306 s02).
  day=lerp(day,day*.45+float3(.42,.435,.46)*side*(.1+1.3*up),steep*.8);
  // Night: the glow of the city in the falling snow, soft and nearly grey, and on top of it every lamp the game has lit.
  float3 dark=snowNight(up,sun)*lerp(.45,1,sky);   // shade is dark and blue, so the lamp pools glow
  day=snowTop(day*shone.rgb*(1+sunShade.w));dark*=shone.rgb;      // the shadow of a house, a tree or a car goes on over the snow
  float4 lamp=snowLamp(world,nn,glow.x*lerp(.5,1,sky),night);
  float3 light=lerp(day,dark+lamp.rgb*lamp.w,night);
  if(style.y>.5){
   float2 at=(pixel+.5)*style.zw;
   float3 q=min(min(tex2D(city,at+float2(.03,.05)).rgb,tex2D(city,at+float2(-.03,.05)).rgb),tex2D(city,at+float2(.0,-.05)).rgb);      // the darkest of three: painted stripes do not count
   float l=dot(q,float3(.3,.55,.15));
   light*=1+.95*clamp(l-.16,-.10,.55)*night*(1-lamp.w);
   // Beyond the lamp map: the grey road below, as the game lit it, tells the colour.
   light*=lerp(1,clamp(q/max(l,.012),.40,1.55),night*.30*saturate(l*14)*(1-lamp.w));
  }
#ifdef CARS
  float under=0;
  [unroll]for(int i2=0;i2<4;i2++){
   float3 q=world-carA[i2].xyz;float2 e=float2(abs(dot(q.xy,carB[i2].xy))-carA[i2].w,abs(q.x*carB[i2].y-q.y*carB[i2].x)-carB[i2].z);
   under=max(under,smoothstep(.30,-.60,length(max(e,0))+min(max(e.x,e.y),0))*saturate(1.6+q.z*.9)*saturate(1-q.z));}      // darkest in the middle, a third of it at the edge of the body, gone a foot beside it
  light*=1-.62*under;
#endif
  float grain=((g0.r-.5)*near*.030+(g1.r-.5)*close*.055)*loose*(1-lump);
  // Road dirt: grey-brown specks, thickest on the lumps' lower sides, never a tint over everything.
  // What wheels have pressed is smooth and a little glossy, and its dirt lies in fine lines along the lane, not in grains.
  float speck=lerp(.5,g1.r*.6+g0.r*.4,near);speck=lerp(speck,.5+(speck-.5)*.40+threads*.9,packed);float dirty=saturate(c.g*lerp(1,.25+1.5*speck,near)*lerp(1,1.25-.6*sky,lump));
  float3 o=c.r*lerp(1.06,1.17,lump)*(1+.10*roll*(1-cut9))*lerp(1,lerp(float3(.500,.475,.450),float3(.690,.680,.668),roll),dirty)*(1+clamp(grain,-.22,.16)+(k0.r-.5)*.035*near*packed*(1-lump));
  // Soaked snow lets the light in: darker, a little blue.
  o*=lerp(1,lerp(float3(.60,.625,.66),float3(.895,.908,.925)+.14*threads,roll),cut9*(1-worn)*(1-lump));   // a rolled track is still snow: a shade greyer than its banks, never a dark band
  float soak=saturate(m.g*1.15)*(1-worn)*lerp(1,lerp(.35,lerp(1.1,.55,roll),cut9),crushed*saturate(along.z*20+1));o*=lerp(1,float3(.83,.855,.89),soak*lerp(1,.40,lump)*(1-.6*steep));
  o*=lerp(1,float3(.90,.91,.91),lump*saturate(m.r*1.4));             // lumps in slush are soaked and clearer
  o=lerp(o,slush,worn);
#if ZONE<2
  [branch]if(stain[0].x>.5){
   float a5=vn(world.xy*6.1)-.5+.14*(vn(world.xy*17)-.5),red=0,core=0;                     // soaked in: soft edges, a few single drops
   [loop]for(int i5=1;i5<9;i5++){float4 s5=stain[i5];float2 w5=world.xy-s5.xy;float q5=length(w5)/max(s5.z,.01);if(q5<1.15){
     red=max(red,s5.w*max(smoothstep(0,.43,.56+.5*a5-q5),.26*smoothstep(0,.62,.90+.4*a5-q5)));core=max(core,s5.w*smoothstep(0,.33,.30+.35*a5-q5));
     float4 e5=dot(s5.xy,float2(3.7,5.3))+float4(0,7.7,15.4,23.1);float4 t5=6.283*frac(sin(e5)*91.7),f5=s5.z*(.58+.38*frac(sin(e5+3)*57.3)),b5=.016+.030*pow(frac(sin(e5+7)*33.1),2);
     float4 l5=sqrt(pow(abs(w5.x-f5*cos(t5)),2)+pow(abs(w5.y-f5*sin(t5)),2));float4 r5=smoothstep(0,1,(b5*1.5-l5)/b5);red=max(red,.85*s5.w*max(max(r5.x,r5.y),max(r5.z,r5.w)));}}
   o*=lerp(lerp(1,float3(.56,.036,.032),red),float3(.15,.009,.010),core);}
#endif
  gbN=nn;gbA=dot(o,float3(.3,.55,.15));
  o*=light;
  // Where only water covers it the street itself is seen, markings and all: wet, so darker.
  float pool=worn*(1-ice)*saturate(m.r*2-.6),murk=pool*saturate(c.g*2.1-.42)*(1-dry),frost=saturate(m.b*1.2-.1)*worn*(1-dry);
  if(style.y>.5){
   float3 exposed=stone(tex2Dlod(city,float4((pixel+.5)*style.zw,0,0)).rgb)*lerp(.60,.68,frost);
#ifndef OLDROAD
   // Keep the city's stripes, manholes and shadows. The aggregate must
   // survive even where the old water mix completely hid the material.
   pool*=1-.55*roll;
#endif
   o=lerp(o,exposed,pool);gbK=1-pool;
  }
  // Slush lakes are no clear puddles: grit and salt make them grey-brown a hand's breadth down. A thin skin of ice on them is grey and veined,
  // on the bare road it is black: only a few white threads and bubbles show it.
  // Neutral grey like soaked snow; the old brown read as a puddle of mud in a white street (Snow1570 s61).
  o=lerp(o,float3(.535,.553,.575)*(.78+.44*k0.r)*light,murk*.86);
  float veins=smoothstep(.60,.78,k0.r)*.5+smoothstep(.55,.62,g0.r)*smoothstep(.70,.60,g0.r)*.5;
  o=lerp(o,float3(.52,.545,.57)*light,frost*saturate(lerp(.10*veins*near,.24+.46*veins,saturate(murk*1.6))));
  // Water mirrors what stands behind it: the picture of the street turned over at the horizon. Flat water sharply, soaked snow and wet ice as a shine.
  float water=worn*(1-dry)*(1-lump),film=max(max(worn*dry*.55,soak*.80),packed*.04*near)*(1-lump*.5);
#ifndef OLDROAD
  water*=1-.29*roll;
#endif
  float3 h2=normalize(L-v),wn=normalize(lerp(float3(0,0,1),nn,saturate(.10+dry+soak)));
  // The water moves: the wind runs over it, and every wheel sends a ring across.
#if ZONE<2
  [branch]if(water*(1-frost)>.12){
   float2 rip=(tex2Dlod(laneN,float4(world.xy*.83+far.w*float2(.031,.019),0,2)).ag+tex2Dlod(laneN,float4(world.xy*1.31-far.w*float2(.023,-.029)+.5,0,2)).ag-1)*.10*saturate(1.3-d*.03);
   [unroll]for(int i6=0;i6<4;i6++){float2 to6=world.xy-rings[i6].xy;float l6=length(to6),q6=l6-rings[i6].z;rip+=to6/max(l6,.05)*cos(q6*21)*exp(-q6*q6*13)*rings[i6].w*.42;}
   wn=normalize(wn+float3(rip*water*(1-frost)*(.35+.65*saturate(murk*1.5+rings[0].w+rings[1].w+rings[2].w+rings[3].w)),0));}
#endif
  gbW=saturate(water);
  float ndv=saturate(dot(wn,-v)),F=.03+.97*pow(1-ndv,5);
  float3 mirror=lerp(float3(.66,.70,.74),float3(.10,.12,.16),night);
  if(style.y>.5){
   float2 at=(pixel+.5)*style.zw;float turned=2*far.x-at.y,bend=(sn.r-.5)*.006*(1-frost)*(1-murk);float2 q=float2(at.x+wn.x*.05+bend,clamp(turned+wn.y*.05+bend,.012,max(far.x-.004,.02)));
   // A wet street draws every light out into a long upright streak: many looks above each other, bright ones count more after dark.
   float3 clear=0,wide=0;
   [branch]if(water+film>.03){
    clear=tex2Dlod(city,float4(q,0,0)).rgb;float all4=0,jit=frac(sn.r*3.7+g0.r*5.3+g1.r*7.1)-.5;
#ifndef OLDROAD
    jit=sn.r-.5;
#endif
    [unroll]for(int i4=0;i4<8;i4++){float3 e4=tex2Dlod(city,float4(q.x+(i4%2-.5)*.006+jit*.003,clamp(q.y+(i4-3+jit)*.040,.012,max(far.x-.004,.02)),0,0)).rgb;float w4=(i4<3?.7:1-.09*(i4-3))*(1+7*night*dot(e4,e4));wide+=e4*w4;all4+=w4;}
    wide/=all4;}
   float seen=saturate(turned*9);                       // looking down at one's feet there is only the sky above
   mirror=lerp(mirror,lerp(wide,clear,saturate(water*1.4)),seen);mirror=lerp(dot(mirror,.3333),mirror,.30+.45*night);      // lights and signs as a pale shine, never a flat patch of colour
  }
  o=lerp(o,mirror,saturate(water*F+film*F*.62));
  o+=(water*pow(saturate(dot(wn,h2)),160)*.30+film*pow(saturate(dot(nn,h2)),38)*.17)*(1-night)*m.a*shone.w;
  // Single crystals that happen to face the light: only on the side of the sun and only in its direct light, or round a lamp. Never under a grey sky.
  // The cells grow with the distance, so a point is never smaller than a pixel.
  float lit=style.x*(1-night)*m.a*shone.w*smoothstep(.45,.90,dot(normalize(v.xy+1e-4),normalize(L.xy+1e-4)))+night*lamp.w*saturate(dot(lamp.rgb,.45)-.06)*.9*(1-glow.y);
#if ZONE<1
  [branch]if(lit>.01){
   // Each lies as a round point of its own in a cell at least five pixels wide, so it neither crawls nor flickers when the picture moves.
   float foot=log2(max(max(length(dx),length(dy)),1e-6)*4096*5),part5=frac(foot),det5=dx.x*dy.y-dx.y*dy.x;det5=abs(det5)<1e-12?1e-12:det5;float3 spark=0;
   [unroll]for(int i7=0;i7<2;i7++){
    float cells=4096/exp2(max(floor(foot)+i7,0));float2 at7=uv*cells,cell=floor(at7);float2 q=frac(cell*float2(.1031,.1030)+i7*.37);q+=dot(q,q.yx+33.33);float pick=frac((q.x+q.y)*q.x),pick2=frac(pick*171.7),turn=abs(frac(pick*57.3+dot(v,float3(3.1,4.7,2.3))*.75)*2-1);
    float2 off=(at7-cell-float2(.3+.4*pick2,.3+.4*frac(pick*911.3)))/cells,px7=float2(off.x*dy.y-off.y*dy.x,off.y*dx.x-off.x*dx.y)/det5;
    spark+=lerp(float3(1.0,.97,.90),float3(.86,.95,1.0),pick2)*step(.42,pick)*smoothstep(.90,.985,turn)*exp(-dot(px7,px7)*1.7)*(i7?part5:1-part5);}
   o+=(spark*lerp(snowSunC.rgb,1,night)*1.15*saturate(1.35-d*.09)+pow(saturate(dot(normalize(nn+float3(b*1.4,0)),h2)),60)*.06*(1-night)*loose)*lit*saturate(1.2-d*.055)*(1-worn);
  }
#endif
  // Far snow goes into the air of the scene itself: what the game drew along the horizon of this frame.
  float haze=1-exp2(-max(0,d-6)*(.0085+.006*night));
  float3 air=lerp(float3(.60,.64,.68),float3(.125,.145,.180),night);
  if(style.y>.5){
   float3 s0=0;float w0=0;
   for(int i3=0;i3<6;i3++){float3 q=tex2Dlod(city,float4(.08+.168*i3,saturate(far.x-.02-.025*(i3%2)),0,0)).rgb;float k=.05+dot(q,.3333);k*=k;s0+=q*k;w0+=k;}
   air=lerp(air,s0/w0,.85);
  }
  o=lerp(o,air,haze);
  // Thin snow: full white grains with gaps, never a veil. The grain decides which spot is covered first.
  float e=c.a*2.3+((g0.r-.5)*1.5+(g1.r-.5)*1.9*close)*(1-c.a)-1.0;
  // A few centimetres hide a street but not its joints, rails and gratings: they stay as dark lines and points.
#if ZONE<2
  [branch]if(far.z>.01&&style.y>.5){
   float2 at=(pixel+.5)*style.zw,o1=style.zw*clamp(40/d,2,9);const float3 y3=float3(.3,.55,.15);
   float here=dot(tex2Dlod(city,float4(at,0,0)).rgb,y3),round4=min(min(dot(tex2Dlod(city,float4(at+o1,0,0)).rgb,y3),dot(tex2Dlod(city,float4(at-o1,0,0)).rgb,y3)),min(dot(tex2Dlod(city,float4(at+o1*float2(1,-1),0,0)).rgb,y3),dot(tex2Dlod(city,float4(at-o1*float2(1,-1),0,0)).rgb,y3)));      // darker than all round it: a joint, not the gap between two stripes
   e-=far.z*2.2*saturate((round4-here)/(round4+.04)*5-.35)*saturate(1.3-d*.03);
  }
#endif
  float dust=saturate(e/clamp(fwidth(e),.06,.7)+.5)*saturate(c.a*9);
  // glow.z below 0: a coarse piece gives way to finer ones and fades out over them (visit in Chunks.h).
  return float4(o,dust*(1-smoothstep(far.y-75,far.y-8,d))*(1+glow.z));
 }
 So main(float4 c:COLOR0,float4 m:TEXCOORD3,float2 uv:TEXCOORD0,float4 place:TEXCOORD1,float3 n:TEXCOORD2,float3 along:TEXCOORD4,float2 had:TEXCOORD5,float2 pixel:VPOS){return snowSo(snowShade(c,m,uv,place,n,along,had,pixel));
 })";const char* p=whole.c_str();
 bool ok=true;
 for(int i=0;i<3;i++){
  ID3DBlob *code=nullptr,*err=nullptr;const char* s=i?p:v;const D3D_SHADER_MACRO cars[]={{"CARS","1"},{nullptr,nullptr}};
  const D3D_SHADER_MACRO old[]={{"OLDROAD","1"},{nullptr,nullptr}};
  const D3D_SHADER_MACRO oldCars[]={{"CARS","1"},{"OLDROAD","1"},{nullptr,nullptr}};
  const auto defs=i&&!roadSurface()?(i==2?oldCars:old):(i==2?cars:nullptr);
#ifdef SNOW_LAB
  // The lab tries a line of the shader without a new build: SNOW_SWAP = file with pairs of lines, old and new.
  std::string swap9=s;if(const char* e=getenv("SNOW_SWAP"))if(FILE* q=fopen(e,"r")){static char a[4096],b[4096];while(fgets(a,4096,q)&&fgets(b,4096,q)){a[strcspn(a,"\r\n")]=0;b[strcspn(b,"\r\n")]=0;const size_t at=swap9.find(a);if(at!=std::string::npos){swap9.replace(at,strlen(a),b);printf("swapped: %.60s\n",a);}}fclose(q);}s=swap9.c_str();
#endif
  if(FAILED(cc(s,strlen(s),"ground",defs,nullptr,"main",i?"ps_3_0":"vs_3_0",0,0,&code,&err))){Log("ground shader: %s",err?(const char*)err->GetBufferPointer():"?");ok=false;if(err)err->Release();break;}
  if(err)err->Release();
#ifdef SNOW_LAB
  if(const char* e=getenv("SNOW_DUMP"))if(FILE* q=fopen(e,i?"ab":"wb")){const UINT n=UINT(code->GetBufferSize());fwrite(&n,4,1,q);fwrite(code->GetBufferPointer(),1,n,q);fclose(q);}      // for oldground.bin
#endif
  ok&=SUCCEEDED(i?Brew::snow(d,code->GetBufferPointer(),code->GetBufferSize(),i==2?&pshCars:&psh):d->CreateVertexShader((const DWORD*)code->GetBufferPointer(),&vsh));code->Release();
 }
 if(ok)leanMake(d,cc,p);
 Log("ground shader ready %d",ok);FreeLibrary(lib);return ok&&textures(d);
}
// RTX Remix: the same materials as path traced surfaces. 0 = powder, 1 = worn lanes, 2 = trodden, 3 = rolled lanes, 4 = loose clods, 5 6 = the same slush with more water, 7 = soaked snow; the same eight again without relief.
// All have real height (parallax occlusion, in and out of the surface).
static remixapi_MaterialHandle mat[27]={},lake=nullptr,glint=nullptr;
// The same for the pieces built for the night (Chunks.h, gloom 1), made when one is asked for. nightflat: 0 as by day, 1 half the height, 2 no height and the fine grain of ground_n for the rough snow (fresh_n leans 21 degrees in the middle, 45 % of it is black under such a lamp), 3 no normal map either: a headlight stands a metre over the road
// and shines along it, at 2.5 degrees every grain of the relief was all light or all dark (Snow1596 s80, a car thirty metres away; ten seconds before it was soft). nightglow: what the sky over a lit city gives a road without lamps.
// rxgrain: untouched, trodden and rolled snow with the grain in the colour as well (grainmaps.py). The denoiser of the ray tracer smooths what light and normals draw: snow in the sun had a fifth of the grain of FusionFix (Snow1620); the colour it leaves alone.
static bool grained(int k,bool rich){static const bool have=[]{wchar_t q[MAX_PATH*2];for(auto n:{L"VIWinter\\fresh_g.dds",L"VIWinter\\packed_g.dds",L"VIWinter\\imprint_g.dds"})if(GetFileAttributesW(SnowStuff::file(q,n))==INVALID_FILE_ATTRIBUTES)return false;return true;}();return have&&T_rxgrain>.5f&&(rich||k==2||k==7||(k==3&&roadSurface()));}
// rxspeck: no black specks. fresh_n leans steeper than 45 degrees on 11 % of its face, up to 86: in the sun such a point is black (Snow1620 s84). fresh_gn is the same with no slope beyond 31.
static bool gentle(){static const bool have=[]{wchar_t q[MAX_PATH*2];return GetFileAttributesW(SnowStuff::file(q,L"VIWinter\\fresh_gn.dds"))!=INVALID_FILE_ATTRIBUTES;}();return have&&T_rxspeck>.5f;}
// rxlamp: rolled snow and the floor of the strips have a roughness of .75, the snow around them .95. Towards a head lamp, which shines along the road, that little is a glare: a rut
// between the camera and a waiting car was a white ribbon with loose white scraps (Snow1665 s38). The grooves of the tread shone as white lines too (s117). By night rolled snow has the surface of the other and keeps its own colour. 0 = as before; by day nothing changes.
static remixapi_MaterialHandle one(int m,bool night){
 static const wchar_t* name[8]={L"ground",L"slush1",L"packed",L"rolled",L"clods",L"slush2",L"slush3",L"packed"};static const wchar_t* part[4]={L"_a.dds",L"_n.dds",L"_r.dds",L"_h.dds"};
 static const float in[8]={.006f,.012f,.004f,0,.007f,.012f,.012f,.004f};static const wchar_t* road[8]={nullptr,L"brine1",nullptr,L"imprint",nullptr,L"brine2",L"brine3",nullptr};      // as in materials()
 const bool grain=grained(m==16||m==17||m==26?0:m>17?m-18:m&7,m==16||m==17||m==26);const int flat=night?int(T_nightflat+.5f):0;const float glow=night?T_nightglow:0;const bool half9=m>17,rich=m==16||m==17||m==26;const int k=rich?0:half9?m-18:m&7;const bool dull=night&&T_rxlamp>.5f&&k==3,revised=!rich&&road[k]&&roadSurface();
 static wchar_t file[4][MAX_PATH*2];const bool have=[]{wchar_t q[MAX_PATH*2];return GetFileAttributesW(SnowStuff::file(q,L"VIWinter\\fresh_a.dds"))!=INVALID_FILE_ATTRIBUTES;}();
 for(int i=0;i<4;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],L"VIWinter\\");wcscat_s(file[i],dull&&(i==2||i==1&&flat>1)?L"ground":rich?i==2||!have||(i==1&&flat>1)?L"ground":L"fresh":revised?road[k]:k==7&&i==2?L"soaked":name[k]);wcscat_s(file[i],i==0&&grain?L"_g.dds":i==1&&rich&&have&&flat<2&&gentle()?L"_gn.dds":part[i]);}
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;
 op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=!rich&&(k==1||k>4)?.3f:.78f;
 if(flat<2&&(m<8||m==16||half9))SnowStuff::apply(op,file[3],(rich?.006f:revised?(k==3?.006f:.0065f):in[k])*(half9||flat==1?.5f:1.f));
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365c00000000ull+(uint64_t(flat)<<24)+(uint64_t(int(glow*1000+.5f)&0xffff)<<8)+m+(night&&T_rxcalm>.85f&&flat==2&&(k==0||k==2||k==3)?0x100000000ull:0)+(dull?0x20:0)+(grain?0x40:0)+(rich&&flat<2&&gentle()?0x80:0);
 mi.albedoTexture=file[0];mi.normalTexture=flat>2||(night&&T_rxcalm>.85f&&flat==2&&(k==0||k==2||k==3))?L"":file[1];mi.tangentTexture=L"";mi.emissiveTexture=glow>0?file[0]:L"";mi.emissiveIntensity=glow;mi.emissiveColorConstant={.80f,.88f,1.f};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 remixapi_MaterialHandle h=nullptr;return g_rx->CreateMaterial(&mi,&h)==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
static remixapi_MaterialHandle forNight(int m){             // another value of a switch makes new ones; the old ones stay for the pieces that still wear them
 static remixapi_MaterialHandle own[27]={};static float flat=-1,glow=-1,grain=-1,speck=-1,lamp=-1,calm=-1;if(calm!=T_rxcalm||lamp!=T_rxlamp||speck!=T_rxspeck||flat!=T_nightflat||glow!=T_nightglow||grain!=T_rxgrain){calm=T_rxcalm;lamp=T_rxlamp;speck=T_rxspeck;grain=T_rxgrain;flat=T_nightflat;glow=T_nightglow;memset(own,0,sizeof(own));Log("snow by night: relief %.0f, sky %.3f",flat,glow);}
 if(!own[m])own[m]=one(m,true);return own[m]?own[m]:mat[m];
}
static bool materials(int most=99){                      // at most so many new ones in this call; true once all are there
 static const wchar_t* name[8]={L"ground",L"slush1",L"packed",L"rolled",L"clods",L"slush2",L"slush3",L"packed"};static const wchar_t* part[4]={L"_a.dds",L"_n.dds",L"_r.dds",L"_h.dds"};
 static const float in[8]={.006f,.012f,.004f,0,.007f,.012f,.012f,.004f};      // share of the tile width
 static const wchar_t* road[8]={nullptr,L"brine1",nullptr,L"imprint",nullptr,L"brine2",L"brine3",nullptr};
 {static float grain=-1,speck=-1;if(grain!=T_rxgrain){grain=T_rxgrain;for(int m=0;m<27;m++)if(m>15||(m&7)==2||(m&7)==3||(m&7)==7)mat[m]=nullptr;}if(speck!=T_rxspeck){speck=T_rxspeck;for(int m:{16,17,26})mat[m]=nullptr;}}      // another value of a switch: new ones, the old ones stay for the pieces that still wear them
 for(int m=0;m<27;m++)if(!mat[m]){const bool half9=m>17,rich=m==16||m==17||m==26;const int k=rich?0:half9?m-18:m&7;if(most--<=0)return false;      // 16 17: untouched snow with its grain in the colour too (freshmaps.py; powder_* belongs to the cars), with and without height; 18 to 26: all of them with half the height, for the pieces between, else the relief stops on a straight line six metres away that every headlight shows (Snow1481 s16)
  const bool revised=!rich&&road[k]&&roadSurface(),grain=grained(k,rich);
  static wchar_t file[9][4][MAX_PATH*2];const int own=rich?8:k;static const bool have=[]{wchar_t q[MAX_PATH*2];return GetFileAttributesW(SnowStuff::file(q,L"VIWinter\\fresh_a.dds"))!=INVALID_FILE_ATTRIBUTES;}();
  for(int i=0;i<4;i++){GetModuleFileNameW(nullptr,file[own][i],MAX_PATH);if(wchar_t* e=wcsrchr(file[own][i],L'\\'))e[1]=0;wcscat_s(file[own][i],L"VIWinter\\");wcscat_s(file[own][i],rich?i==2||!have?L"ground":L"fresh":revised?road[k]:k==7&&i==2?L"soaked":name[k]);wcscat_s(file[own][i],i==0&&grain?L"_g.dds":i==1&&rich&&have&&gentle()?L"_gn.dds":part[i]);}
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;
  op.roughnessTexture=file[own][2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=!rich&&(k==1||k>4)?.3f:.78f;
  if(m<8||m==16||half9)SnowStuff::apply(op,file[own][3],(rich?.006f:revised?(k==3?.006f:.0065f):in[k])*(half9?.5f:1.f));
  op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365753500000ull+m;
  if(revised)mi.hash+=0x10000;if(grain)mi.hash+=0x40000;if(rich&&gentle())mi.hash+=0x80000;if(rich)mi.hash+=0x20000;
  mi.albedoTexture=file[own][0];mi.normalTexture=file[own][1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
  if(g_rx->CreateMaterial(&mi,&mat[m])!=REMIXAPI_ERROR_CODE_SUCCESS)return false;
 }
 if(!lake){if(most--<=0)return false;static wchar_t file[3][MAX_PATH*2];static const wchar_t* part3[3]={L"VIWinter\\lake_a.dds",L"VIWinter\\lake_n.dds",L"VIWinter\\lake_r.dds"};
  for(int i=0;i<3;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],part3[i]);}
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.06f;
  op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365753500010ull;mi.albedoTexture=file[0];mi.normalTexture=file[1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
  if(g_rx->CreateMaterial(&mi,&lake)!=REMIXAPI_ERROR_CODE_SUCCESS){lake=nullptr;return false;}}
 if(!glint){if(most--<=0)return false;                    // half ice, half snow: in the shade it looks like the snow it lies on
  remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={.90f,.92f,.95f};op.opacityConstant=1;op.roughnessConstant=.30f;op.metallicConstant=.45f;
  op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
  remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365753500011ull;mi.albedoTexture=mi.normalTexture=mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
  if(g_rx->CreateMaterial(&mi,&glint)!=REMIXAPI_ERROR_CODE_SUCCESS){glint=nullptr;return false;}}
 return true;
}
}
