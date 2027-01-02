// The game's own lamps on snow (FusionFix; Remix does this by itself). Once a frame the light list of the scene is drawn from above into a
// small map, 144 m wide around the view: which colour of light arrives where on the ground. The snow shaders read it instead of guessing
// from the finished picture, where a person or a dark coat used to leave a stain. One draw call, a tenth of a megabyte.
// The Christmas lights the game does not know are added with put().
namespace Lamps {
constexpr int SIDE=256;constexpr float WIDE=144;
struct V{float x,y,px,py,h,r,cr,cg,cb,kind,dx,dy,dz,out,in;};
static IDirect3DTexture9* map=nullptr;static IDirect3DVertexShader9* vs=nullptr;static IDirect3DPixelShader9* ps=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;
static bool bad=false,on=false;static float at[4]={0,0,0,0};static int used=0,said=0;static std::vector<V> v;
static float evening();static float seenReach=0,seenCar=0,seenNear=1e9f;
struct More{P p,c;float r;};static double spent=0;static UINT spentN=0;static std::vector<More> more;
static void put(P p,P colour,float reach){if(more.size()<64)more.push_back({p,colour,reach});}
static const char* const read=R"(
 sampler2D lampMap:register(s7);float4 lampAt:register(c3);
 // xyz = light from lamps on ground facing up, w = how much of it is known here (0 beyond the map)
 static float lampForm=1;
 float4 lampsOn(float3 world,float3 nn){
  float2 q=(world.xy-lampAt.xy)*(1/144.);float2 e=min(q,1-q);float known=saturate(min(e.x,e.y)*9)*lampAt.w;
  float3 c=tex2Dlod(lampMap,float4(q,0,0)).rgb;static const float3 Y=float3(.3,.55,.15);static const float s=1/96.;
  float2 g=float2(dot(tex2Dlod(lampMap,float4(q.x+s,q.y,0,0)).rgb-tex2Dlod(lampMap,float4(q.x-s,q.y,0,0)).rgb,Y),dot(tex2Dlod(lampMap,float4(q.x,q.y+s,0,0)).rgb-tex2Dlod(lampMap,float4(q.x,q.y-s,0,0)).rgb,Y));
  g/=dot(c,Y)*.45+.02;g/=sqrt(1+.55*dot(g,g));float3 to=normalize(float3(g,1.1));   // never flatter than 40 degrees: at the rim of a pool the grain of the snow stood out like gravel
                                        // the light comes from where it is brighter
  float lean=min(saturate(dot(nn,to))/max(to.z,.35),1.15);lampForm=.22+.78*lean*lean;return float4(c*lampForm,known);}
 // Many lamps on one place (a terrace with a wreath on every post) must not burn the snow out: the sum levels off below white, the relief is
 // laid over it afterwards and stays whole, and as for an eye that has got used to lamp light a fifth of its colour goes.
 // A street lamp gives snow three to six times of what it can show: with a steep curve its whole pool lay on the flat top, one yellow sheet of 237 without grain and with a hard rim
 // (Snow1326 n_front). Where a hundred signs shine together (Star Junction) snow stood at 205, as by day: the top is a third lower now, one lamp in a dark street nearly the same. It rises slowly over the whole pool, to three quarters at most, and what is bright loses half its colour: warm, not yellow.
 float3 lampKnee(float3 c){float l=dot(c,float3(.3,.55,.15)),q=max(l/max(lampForm,.05),0);return lerp(c,l,lerp(.62,.78,saturate(q*.5)))*(.68/(1+1.2*q));}      // two thirds of the colour goes: with a fifth the street under sodium lamps (1 .61 .14) was brown earth (Snow1570 s48)
 // One night for all snow, whatever it lies on (street, car, bench, ledge, roof, branch): what the clouds give back of the city, and the lamps. sun = how far it faces the key light, gain = strength at this height.
 // lampAt.z = how much of the evening sky is still light. The lamps burn from half past five, the sky goes dark an hour later: until then snow has .8 of its
 // brightness (the haze has .86, Flakes.h). Before, it dropped to the colour of midnight at once and lay as dark as the walls under a light grey sky.
 float3 snowNight(float up,float sun){return (lerp(float3(.110,.121,.138),float3(.186,.199,.219),up)+sun*float3(.120,.119,.116))*lerp(float3(1.34,1.41,1.50),1.91,lampAt.z);}
 float4 snowLamp(float3 world,float3 nn,float gain,float night){float4 l=lampsOn(world,nn);return float4(lampKnee(l.rgb*gain),l.w*night);}
)";
static bool program(IDirect3DDevice9* d){
 if(vs&&ps&&decl)return true;if(bad)return false;bad=true;
 HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 // Half a texel to the upper left: Direct3D 9 has the middle of a picture point at whole numbers. Without it every pool lay .28 m to the east and to the south of its lamp.
 const char* sv="struct O{float4 p:POSITION;float4 a:TEXCOORD0;float4 c:TEXCOORD1;float4 d:TEXCOORD2;float i:TEXCOORD3;};O main(float2 p:POSITION,float4 a:TEXCOORD0,float4 c:TEXCOORD1,float4 d:TEXCOORD2,float i:TEXCOORD3){O o;o.p=float4(p+float2(-.00390625,.00390625),.5,1);o.a=a;o.c=c;o.d=d;o.i=i;return o;}";
 const char* sp=R"(float4 main(float4 a:TEXCOORD0,float4 c:TEXCOORD1,float4 d:TEXCOORD2,float i:TEXCOORD3):COLOR0{
  [branch]if(c.w>1.5){                                                            // our car lamps (Headlamp.h), laid out flat: x = metres before the lamps, y = to the right
   float2 g=-a.xy;float x=dot(g,d.xy),y=g.x*d.y-g.y*d.x,l=0;
   if(c.w<2.5){
    // Along the way what a low beam gives snow, as the eye has it: full from 4 m, half at 22, gone at 50. The right one reaches farther along the kerb.
    float u=y-.028*x,w=.62+.20*x,p=(u-.60)/w,q=(u+.60)/w,z=u/(1.5+.52*x);
    l=smoothstep(.2,3.8,x)*(1-smoothstep(.55*a.w,a.w,x))/(1+pow(max(x,0)*.0588,1.7));l*=.5*(exp2(-p*p)+exp2(-q*q))+.24*exp2(-z*z);
    float b=smoothstep(d.z-.2,d.z+.9,x)*(1-smoothstep(.75,1.3,abs(y/max(x,.1)-d.w)/max(i,.001)));l*=1-.94*b;      // a car stands in the light: behind it it is dark
   }else{float p=y/(1.05+.42*x),q=max(x,0)/1.45;l=smoothstep(-.35,.15,x)*exp2(-p*p-q*q);}        // tail, x from the lamp itself: strongest at the bumper, half after a metre and a half, gone after 3
   return float4(c.rgb*l,0);}
  float q=dot(a.xyz,a.xyz),l=sqrt(q),k=saturate(1-q/(a.w*a.w));k*=k;              // a.xyz = from the ground to the lamp
  float up=saturate(a.z/l);up=.25*up+.75*up*up*(3-2*up);
  if(c.w>.5){float s=dot(-a.xyz/l,d.xyz);k*=smoothstep(d.w,max(i,d.w+.02),s);
   if(abs(d.z)<.6)k*=smoothstep(1.1,2.6,dot(-a.xy,normalize(d.xy)));}             // headlights: seen from above their own bonnet lies in the light too
  return float4(c.rgb*(k*up),0);})";
 ID3DBlob *a=nullptr,*b=nullptr,*err=nullptr;
 if(SUCCEEDED(cc(sv,strlen(sv),"lamps",nullptr,nullptr,"main","vs_3_0",0,0,&a,&err))&&SUCCEEDED(cc(sp,strlen(sp),"lamps",nullptr,nullptr,"main","ps_3_0",0,0,&b,&err))){d->CreateVertexShader((const DWORD*)a->GetBufferPointer(),&vs);d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps);}
 else Log("lamp map: %s",err?(const char*)err->GetBufferPointer():"?");
 if(a)a->Release();if(b)b->Release();if(err)err->Release();FreeLibrary(lib);
 const D3DVERTEXELEMENT9 e[]={{0,0,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_POSITION,0},{0,8,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,0},{0,24,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},{0,40,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,2},{0,56,D3DDECLTYPE_FLOAT1,0,D3DDECLUSAGE_TEXCOORD,3},D3DDECL_END()};
 d->CreateVertexDeclaration(e,&decl);bad=!(vs&&ps&&decl);Log("lamp map ready %d",!bad);return !bad;
}
static void lose(){if(map){map->Release();map=nullptr;}on=bad=false;}
static bool where(){                 // the same two instructions RxInit looks for; it only runs under Remix
 if(g_rlList&&g_rlCount)return true;static bool tried=false;if(tried)return false;tried=true;
 __try{const BYTE* a=(const BYTE*)VA(0xABECED);const BYTE* b=(const BYTE*)VA(0xABED16);if(a[0]==0x89&&a[1]==0x35&&b[0]==0x89&&b[1]==0x15){g_rlList=*(DWORD**)(a+2);g_rlCount=*(DWORD**)(b+2);}}__except(EXCEPTION_EXECUTE_HANDLER){}
 Log("lamp map: light list %p",(void*)g_rlList);return g_rlList!=nullptr;
}
static float groundAt(float x,float y,float near_){float g,h;return Snow::Land::peek(x,y,g,h)&&fabsf(g-near_)<14?g:-1e9f;}
// The map knows no depth: the lamps of the subway stations lay on the snow of the street above them, each a burnt white spot (Snow1037 s51, lamp at z .1 under a street at 14).
static bool buried(P p){float g,h;return Snow::Land::peek(p.x,p.y,g,h)&&p.z<g-.6f&&f.cam.z>g-1;}
static float pale=0;      // while the sky is still light, signs and lamps do little to white snow, and less with their colour: at five the pink neon lay on it as at midnight
static void add(P p,P c,float r,int kind,P dir,float out,float in){
 if(buried(p))return;
 if(pale>0){const float l=c.x*.3f+c.y*.55f+c.z*.15f;c=(c+(P{l,l,l}-c)*(.65f*pale))*(1-.28f*pale);}
 const float ground=groundAt(p.x,p.y,p.z),base=ground>-1e8f?ground:std::min(p.z-.3f,f.cam.z-1.5f),h=std::max(.25f,p.z-base);
 if(h>r)return;const float wide=sqrtf(r*r-h*h),k=2/WIDE;
 const float x0=p.x-wide,x1=p.x+wide,y0=p.y-wide,y1=p.y+wide;if(x1<at[0]||y1<at[1]||x0>at[0]+WIDE||y0>at[1]+WIDE)return;
 const float X[6]={x0,x1,x1,x0,x1,x0},Y[6]={y0,y0,y1,y0,y1,y1};
 for(int i=0;i<6;i++)v.push_back({(X[i]-at[0])*k-1,1-(Y[i]-at[1])*k,p.x-X[i],p.y-Y[i],h,r,c.x,c.y,c.z,kind?1.f:0.f,dir.x,dir.y,dir.z,out,in});
 used++;
}
// Low beam and tail light: only as far as the street goes, and not through the car in front. s = x along the way, y to the right.
static void beam(P p,P c,P dir,bool front){
 dir.z=0;if(dir.dot(dir)<.3f||buried(p))return;dir=dir.unit();const P right={dir.y,-dir.x,0};float reach=front?52.f:5.5f,car=999,mid=0,half=.01f;
 const P away=p+dir*(front?26.f:2.f)-P{at[0]+WIDE*.5f,at[1]+WIDE*.5f,p.z};if(fabsf(away.x)>WIDE*.5f+30||fabsf(away.y)>WIDE*.5f+30)return;
 if(front){
  const float ground=groundAt(p.x,p.y,p.z),base=ground>-1e8f?ground:p.z-.7f;int none=0;
  for(float s=4;s<52;s+=2.4f){const P q=p+dir*s;const float g=groundAt(q.x,q.y,p.z);if(g<-1e8f||fabsf(g-base)>1.5f+.05f*s){if(++none==2){reach=std::max(6.f,s-1.2f);break;}}else none=0;}
  for(int i=0;i+2<n;i++)if(f.list[i].k==8){
   const P q=f.list[i].a-p;const float s=q.dot(dir),y=q.dot(right);if(s<2.6f||s>reach||fabsf(y)>.12f*s+1.6f||fabsf(q.z)>3)continue;
   const P ahead={f.list[i].alpha,f.list[i].meta,f.list[i].last};const bool full=f.list[i+2].k==22;
   const float len=full?std::max(1.5f,f.list[i+2].meta):2.3f,wide=full?std::max(.7f,f.list[i+2].alpha):.9f,cs=fabsf(ahead.dot(dir)),sn=sqrtf(std::max(0.f,1-cs*cs));
   const float from=s-len*cs-wide*sn,h2=wide*cs+len*sn;if(from<.8f||from>car)continue;car=from;mid=y/s;half=h2/std::max(1.f,from+.4f);}
 }
 if(front){const P t=p-f.cam;const float dd=t.dot(t);if(dd<seenNear){seenNear=dd;seenReach=reach;seenCar=car;}}
 const float k=2/WIDE,x[2]={front?.1f:-1.f,reach},w[2]={front?3.f:2.2f,front?3+.85f*reach:4.f};P q[4];for(int i=0;i<4;i++)q[i]=p+dir*x[i/2]+right*(i&1?w[i/2]:-w[i/2]);
 for(int i:{0,1,3,0,3,2})v.push_back({(q[i].x-at[0])*k-1,1-(q[i].y-at[1])*k,p.x-q[i].x,p.y-q[i].y,.7f,reach,c.x,c.y,c.z,front?2.f:3.f,dir.x,dir.y,car,mid,half});
 used++;
}
// Ground irradiance misses a cone hitting the side of a prop above the road.
struct Beam{float p[4],axis[4],rgb[4];};
static Beam closest[2];static float score[2];
static const bool testing=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;
static void gather(bool conesOnly){
 __try{const BYTE* L=(const BYTE*)(uintptr_t)*g_rlList;const DWORD n=*g_rlCount;if(!L||n>4096)return;const bool tell=!conesOnly&&said<3&&n>20;if(tell)said++;
  static DWORD heard=0;const bool hear=testing&&!conesOnly&&GetTickCount()-heard>4000;if(hear)heard=GetTickCount();
  for(DWORD i=0;i<n;i++){
   const float* q=(const float*)(L+i*0x80);const int* d=(const int*)q;const int type=d[17];if(type<0||type>3||type==1)continue;
   const float in=q[16],r=q[21];if(!(in>.02f)||!(r>1.2f)||r>90||!(q[12]+q[13]+q[14]>.01f))continue;
   if(type>=2&&fabsf(q[2])<.6f){
    P delta=P{q[8],q[9],q[10]}-f.cam;
    const float range=delta.dot(delta);
    if(range<score[1]){
     int j=range<score[0]?0:1;if(!j){closest[1]=closest[0];score[1]=score[0];}
     score[j]=range;closest[j]={{q[8],q[9],q[10],1/(r*r)},{q[0],q[1],q[2],q[23]},{q[12]*in,q[13]*in,q[14]*in,1/std::max(.02f,q[22]-q[23])}};
    }
   }
   if(conesOnly)continue;
   if(tell)Log("lamp %u: %.1f %.1f %.1f colour %.2f %.2f %.2f strength %.2f range %.1f type %d cone %.2f %.2f dir %.2f %.2f %.2f in %d flags %08X",i,q[8],q[9],q[10],q[12],q[13],q[14],in,r,type,q[22],q[23],q[0],q[1],q[2],d[26],d[18]);
   if(r==Headlamp::HEAD){beam({q[8],q[9],q[10]},P{1,.92f,.79f}*(1.5f*Headlamp::T_snow*(1-.8f*evening())*std::min(1.15f,in/(12.5f*std::max(.01f,Headlamp::T_ff)))),{q[0],q[1],q[2]},true);continue;}
   if(r==Headlamp::TAIL||r==Headlamp::BRAKE){      // braking has to be seen on a street full of other light too (Snow1222 s06)
    P back={q[0],q[1],0};back=back.unit()*Headlamp::BEHIND;beam(P{q[8],q[9],q[10]}-back,P{1,.05f,.03f}*(.24f*(r==Headlamp::BRAKE?1.5f:1.f)*Headlamp::T_stop*(1-.7f*evening())*in/Headlamp::GLOW),{q[0],q[1],q[2]},false);continue;}
   if(hear&&(P{q[8],q[9],q[10]}-f.cam).len()<16)Log("light near the camera: %.1f %.1f %.1f colour %.2f %.2f %.2f strength %.2f range %.1f type %d dir %.2f %.2f %.2f flags %08X",q[8],q[9],q[10],q[12],q[13],q[14],in,r,type,q[0],q[1],q[2],d[18]);
   if(type==2&&r==5.f&&q[12]==1&&q[13]==1&&q[14]==1&&fabsf(q[2])<.5f){       // a car's reversing lamp (0xA40280: pure white, 5 m, level): a round pool as bright as a street lamp's, and burnt white at dusk
    static int back=0;if(back<6){back++;Log("reversing lamp at %.1f %.1f %.1f strength %.2f",q[8],q[9],q[10],in);}
    beam({q[8],q[9],q[10]},P{.93f,.95f,1}*(.32f*(1-.7f*evening())*std::min(1.5f,in)),{q[0],q[1],q[2]},false);continue;}
   const float hi=std::max(q[12],std::max(q[13],q[14])),lo=std::min(q[12],std::min(q[13],q[14]));
   // Coloured glass throws far less light than a street lamp. A traffic light (flags 260, 14 m, straight down) hangs barely over the roofs of the cars and has
   // the strength of a street lamp in the game's list: under a red one the whole street was deep red, and the snow on the roof of the car.
   // Under one that hangs 4 m over the lane snow still took on twice its red, 13 m wide (Snow1550 s181; green 1.6 s later). Now a third of that, within 9 m. Word signal=0: as before.
   const bool signal=d[18]==0x260&&r==14.f&&q[2]<-.9f,soft=signal&&Headlamp::T_signal>.5f;const float k=in*(lo<hi*.3f?soft?.020f:signal?.042f:.13f:1.f);
   add({q[8],q[9],q[10]},{q[12]*k,q[13]*k,q[14]*k},soft?9.f:r,type==2||type==3,{q[0],q[1],q[2]},q[23],q[22]);      // the cone is kept as cosines: outer, inner
  }}__except(EXCEPTION_EXECUTE_HANDLER){bad=true;Log("lamp map: fault, off");}
}
static void step(IDirect3DDevice9* d){
 on=false;v.clear();used=0;std::vector<More> now;now.swap(more);score[0]=score[1]=38*38;closest[0]=closest[1]={};
 if(bad||!where())return;if(f.night<.03f){if(f.decor>0)gather(true);return;}if(!program(d))return;
 if(!map&&FAILED(Raw::of(d)->CreateTexture(SIDE,SIDE,1,D3DUSAGE_RENDERTARGET,D3DFMT_A16B16G16R16F,D3DPOOL_DEFAULT,&map,nullptr))){bad=true;return;}
 P ahead=f.dir;ahead.z=0;ahead=f.cam+ahead.unit()*42.f;const float t=WIDE/SIDE;
 at[0]=floorf((ahead.x-WIDE*.5f)/t)*t;at[1]=floorf((ahead.y-WIDE*.5f)/t)*t;at[3]=1;
 pale=Daylight::dusk();const double t0=nowMs();gather(false);spent+=nowMs()-t0;spentN++;for(auto& q:now)add(q.p,q.c,q.r,0,{0,0,-1},0,0);
 if(SnowMarks::on()){float sum=0;for(size_t i=0;i<v.size();i+=6)sum+=(v[i].cr+v[i].cg+v[i].cb)*v[i].r;static float was=0;static int had9=0;if(used!=had9||fabsf(sum-was)>.01f*was){SnowMarks::put("L%d>%d %.1f>%.1f",had9,used,was,sum);was=sum;had9=used;}}
 IDirect3DSurface9 *was=nullptr,*z=nullptr,*to=nullptr;D3DVIEWPORT9 vp0;d->GetViewport(&vp0);if(FAILED(d->GetRenderTarget(0,&was)))return;d->GetDepthStencilSurface(&z);
 static const D3DRENDERSTATETYPE rs[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_CULLMODE,D3DRS_ALPHATESTENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_COLORWRITEENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_FILLMODE};
 static const DWORD set[]={0,0,1,D3DBLEND_ONE,D3DBLEND_ONE,D3DBLENDOP_ADD,D3DCULL_NONE,0,0,15,0,0,0,D3DFILL_SOLID};DWORD had[14];
 for(int i=0;i<14;i++){d->GetRenderState(rs[i],&had[i]);d->SetRenderState(rs[i],set[i]);}
 IDirect3DVertexShader9* vs0=nullptr;IDirect3DPixelShader9* ps0=nullptr;IDirect3DVertexDeclaration9* de0=nullptr;IDirect3DVertexBuffer9* vb0=nullptr;UINT off0=0,st0=0;
 d->GetVertexShader(&vs0);d->GetPixelShader(&ps0);d->GetVertexDeclaration(&de0);d->GetStreamSource(0,&vb0,&off0,&st0);
 // A failed target bind leaves the previous one live. Never clear it.
 on=SUCCEEDED(map->GetSurfaceLevel(0,&to))&&to&&SUCCEEDED(d->SetTexture(7,nullptr))&&
    SUCCEEDED(d->SetDepthStencilSurface(nullptr))&&SUCCEEDED(d->SetRenderTarget(0,to))&&
    SUCCEEDED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0));
 if(on&&!v.empty())on=SUCCEEDED(d->SetVertexShader(vs))&&SUCCEEDED(d->SetPixelShader(ps))&&
    SUCCEEDED(d->SetVertexDeclaration(decl))&&SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(v.size()/3),v.data(),sizeof(V)));
 d->SetRenderTarget(0,was);d->SetDepthStencilSurface(z);d->SetViewport(&vp0);for(int i=0;i<14;i++)d->SetRenderState(rs[i],had[i]);
 d->SetVertexDeclaration(de0);d->SetVertexShader(vs0);d->SetPixelShader(ps0);d->SetStreamSource(0,vb0,off0,st0);
 for(IUnknown* q:{(IUnknown*)was,(IUnknown*)z,(IUnknown*)to,(IUnknown*)vs0,(IUnknown*)ps0,(IUnknown*)de0,(IUnknown*)vb0})if(q)q->Release();
 if(!on)return;static DWORD told=0;if(GetTickCount()-told>15000){told=GetTickCount();Log("lamp map: %d lamps on the snow, night %.2f, gathered in %.4f ms; nearest low beam ends at %.0f m, car in its way at %.0f m",used,f.night,spent/std::max(1u,spentN),seenReach,seenCar);spent=0;spentN=0;}seenNear=1e9f;
}
static void bind(IDirect3DDevice9* d);
// for snow and decorations above the street: also c5 = strength and the height of the street
static void snow(IDirect3DDevice9* d){
 bind(d);static float street=0;float g=0,h=0;if(Snow::Land::peek(f.cam.x,f.cam.y,g,h)&&g<f.cam.z+1)street=g;float c[4]={T_lamp,street,0,0};d->SetPixelShaderConstantF(5,c,1);
}
// Sampler 7 and pixel constant 3 of a shader that contains `read`. T_lamp scales the game's strengths to what snow shows.
static float evening(){                                      // 1 while the sky of the winter weather is light, 0 when it is dark (measured: 17:00 130, 17:40 122, 18:30 52 of 255)
 const float h=g_rwHour;if(h<0||T_dusk<=0)return 0;return T_dusk*(h>12?1-Snow::smooth((h-17.75f)/.75f):Snow::smooth((h-6.1f)/.8f));
}
static void bind(IDirect3DDevice9* d){
 float c[4]={at[0],at[1],evening(),on?1.f:0.f};d->SetPixelShaderConstantF(3,c,1);d->SetTexture(7,on?map:nullptr);
 for(auto s:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(7,s,D3DTADDRESS_CLAMP);d->SetSamplerState(7,D3DSAMP_MINFILTER,2);d->SetSamplerState(7,D3DSAMP_MAGFILTER,2);d->SetSamplerState(7,D3DSAMP_MIPFILTER,0);d->SetSamplerState(7,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(7,D3DSAMP_MIPMAPLODBIAS,0);
}
}
