// The flame of the nitrous as a real volume in the city. Project IV6, our own code.
// A script only says where the pipes are on the car and that they burn. Where the car is comes from the game's own draw call of this very picture (place, bones and
// camera together), so the flame cannot slide off the pipe at any speed or from any side. Every pixel walks through the flame and stops where the scene's depth says
// that something stands there: a pole, a wall, another car or the bumper itself. Burning gas: a hot pale core with the rings of a jet that leaves the pipe faster than
// sound, around it a thin blue shell that gets torn towards the tip, a little orange where it is richest.
#pragma once
namespace Nitro {
using Frost::P;
static std::mutex gate;static float want[10]={};static volatile DWORD asked=0,first=0;      // the car as the script has it: place, forward, right
static LONG seenAt=-1,drawnAt=-1;static P o,x,y,z;static float clip[4][4];static P eye;static float lg[4]={};static bool logs=false;static IDirect3DTexture9* depth=nullptr;
static IDirect3DVertexShader9* vs=nullptr;static IDirect3DPixelShader9* ps=nullptr;static IDirect3DVertexDeclaration9* decl=nullptr;static IDirect3DTexture9* noise=nullptr;static bool tried=false,bad=false;static int noDepth=0;
static float grown=0;static DWORD last=0;
static bool on(){return GetTickCount()-asked<300;}
// The eye in the car's own metres: where the picture's x, y and distance are all nothing.
static bool eyeOf(const float (&m)[4][4],P& e){const P a={m[0][0],m[1][0],m[2][0]},b={m[0][1],m[1][1],m[2][1]},c={m[0][3],m[1][3],m[2][3]};const P bc=b.cross(c),ca=c.cross(a),ab=a.cross(b);const float det=a.dot(bc);if(fabsf(det)<1e-9f)return false;e=(bc*-m[3][0]+ca*-m[3][1]+ab*-m[3][3])*(1/det);return true;}
// At every draw while it burns: is this the car? True once a picture.
static bool see(IDirect3DDevice9* d){
 if(seenAt==g_presents||fabsf(g_vsc[3][3]-1)>.001f||fabsf(g_vsc[0][0]-1)+fabsf(g_vsc[1][1]-1)+fabsf(g_vsc[2][2]-1)>.0001f)return false;float w[9];{std::lock_guard<std::mutex> l(gate);memcpy(w,want,sizeof w);}
 const P at={g_vsc[3][0],g_vsc[3][1],g_vsc[3][2]},v=at-P{w[0],w[1],w[2]};if(v.dot(v)>9||!CgVsBones(d))return false;
 const float *a=g_vsc[64],*b=g_vsc[65],*c=g_vsc[66];const P X={a[0],b[0],c[0]},Y={a[1],b[1],c[1]},Z={a[2],b[2],c[2]},O=at+P{a[3],b[3],c[3]};
 if(fabsf(X.dot(X)-1)+fabsf(Y.dot(Y)-1)+fabsf(Z.dot(Z)-1)>.02f||Y.dot(P{w[3],w[4],w[5]})<.96f||X.dot(P{w[6],w[7],w[8]})<.96f)return false;
 const P far_=O-P{w[0],w[1],w[2]};if(far_.dot(far_)>6.25f||fabsf(far_.dot(X))>.35f)return false;      // only ahead or behind by a picture, never the neighbour
 if(!IsRemix()){IDirect3DSurface9 *more=nullptr,*s=nullptr;if(FAILED(d->GetRenderTarget(1,&more))||!more)return false;more->Release();if(FAILED(d->GetDepthStencilSurface(&s))||!s)return false;
  IDirect3DTexture9* t=nullptr;s->GetContainer(__uuidof(IDirect3DTexture9),(void**)&t);s->Release();if(!t){if(++noDepth==60)Log("nitro flame: the depth of the scene cannot be read here");return false;}noDepth=0;
  D3DVIEWPORT9 vp;d->GetViewport(&vp);if(vp.Width<640||vp.Width<=vp.Height){t->Release();return false;}if(depth)depth->Release();depth=t;
  IDirect3DPixelShader9* p=nullptr;logs=false;if(SUCCEEDED(d->GetPixelShader(&p))&&p){logs=Frost::SceneDepth::writes(p);p->Release();}if(!logs)logs=Frost::SceneDepth::logs;
  float q[4]={};if(logs&&(FAILED(d->GetPixelShaderConstantF(209,q,1))||!(q[3]>.001f&&q[3]<50)||!(q[2]>10)))return false;lg[2]=q[3];lg[3]=logs?float(log2(double(q[2]))):0;}
 o=O;x=X;y=Y;z=Z;const P r[4]={X,Y,Z,O-at};for(int k=0;k<4;k++)for(int j=0;j<4;j++)clip[k][j]=r[k].x*g_vsc[8][j]+r[k].y*g_vsc[9][j]+r[k].z*g_vsc[10][j]+(k==3?g_vsc[11][j]:0);
 if(!eyeOf(clip,eye))return false;
 // z = A w + B, for a scene that keeps the ordinary depth
 float ww=0,zw=0;for(int k=0;k<3;k++){ww+=clip[k][3]*clip[k][3];zw+=clip[k][2]*clip[k][3];}lg[0]=zw/ww;lg[1]=clip[3][2]-lg[0]*clip[3][3];
 seenAt=g_presents;return true;
}
static const char* text=R"(
sampler2D N:register(s0);sampler2D Z:register(s1);
float4 eye:register(c0),fwd:register(c1),form:register(c2),lg:register(c3),px:register(c4);      // form: length, radius of the pipe, time, strength
float4 main(float3 at:TEXCOORD0,float2 v:VPOS):COLOR0{
 const float3 d=normalize(at-eye.xyz);const float L=form.x,R=form.y,T=form.z;
 const float raw=tex2Dlod(Z,float4((v+.5)*px.xy,0,0)).r,w=px.z>.5?lg.z*exp2(raw*lg.w):lg.y/min(raw-lg.x,-1e-7);float stop=w/max(dot(d,fwd.xyz),1e-3);if(eye.w>.5)stop=1e6;if(eye.w>1.5)return float4(frac(w*.1),saturate(raw),eye.w>2.5?0:1,.5);
 // the piece of the ray inside a pipe of air round the flame
 const float a=max(dot(d.xy,d.xy),1e-5),b=dot(eye.xy,d.xy),h=b*b-a*(dot(eye.xy,eye.xy)-.0169);float3 sum=0;
 if(h>0){const float s=sqrt(h);float t0=(-b-s)/a,t1=(-b+s)/a;const float k=abs(d.z)>1e-4?d.z:1e-4,za=(-.03-eye.z)/k,zb=(L-eye.z)/k;t0=max(max(t0,min(za,zb)),.02);t1=min(min(t1,max(za,zb)),stop);
  if(t1>t0){const float e=(t1-t0)/20;
   for(int i=0;i<20;i++){const float3 q=eye.xyz+d*(t0+(i+.5)*e);const float z=saturate(q.z/L);
    const float3 n=tex2Dlod(N,float4(q.x*3.1+q.z*.35,q.z*1.5-T*3.3,0,0)).rgb,m=tex2Dlod(N,float4(q.y*3.1-q.z*.3+.37,q.z*1.7-T*3.9+.21,0,0)).rgb;
    const float turb=n.r+m.g-1,r=length(q.xy-(float2(n.b,m.b)-.5)*.11*z*z);
    const float wide=R*(.80+1.55*smoothstep(0,.40,z))*pow(saturate(1-z),.55)*(1+turb*(.20+1.1*z)),f=r/max(wide,.002);
    const float body=exp(-f*f*1.5),g=(f-.80)/.34,shell=exp(-g*g),torn=smoothstep(0,.40,1.12-1.22*z+turb*.75);
    const float c=r/(R*.62*saturate(1-1.5*z)+.0015),core=exp(-c*c)*smoothstep(.64,.03,z),ring=.30+.70*pow(.5+.5*cos(6.2831853*q.z/(R*2.3)),3);
    sum+=((float3(.05,.24,1)*body*.55+float3(.10,.46,1)*shell*.75)*torn*(1-.55*z)+float3(.70,.88,1)*core*ring*5.5+float3(1,.36,.08)*body*torn*smoothstep(.50,.95,z)*saturate(turb*1.6+.05)*1.1)*e;}}}
 sum*=17;
 // the air and the metal round the mouth of the pipe shine with it
 const float3 mouth=float3(0,0,.03)-eye.xyz;const float u=dot(mouth,d);const float3 off=mouth-d*u;const float q=dot(off,off);const float near_=saturate(1-sqrt(q)/.21);sum=lerp(sum,sum.zyx*float3(1.15,.80,.55),px.w);sum+=lerp(float3(.08,.28,1),float3(1,.38,.08),px.w)*(.0011/(q+.0022))*near_*near_*smoothstep(-.10,.02,stop-u);
 const float3 c=1-exp(-sum*form.w);return float4(c,max(c.r,max(c.g,c.b))*.35);})";
static bool make(IDirect3DDevice9* d){
 if(tried)return ps&&vs&&decl&&noise;tried=true;bad=true;HMODULE lib=LoadLibraryA("d3dcompiler_47.dll");auto cc=lib?Brew::with(lib):nullptr;if(!cc)return false;
 static const char* corner="struct O{float4 p:POSITION;float3 a:TEXCOORD0;};O main(float4 p:POSITION,float3 a:TEXCOORD0){O o;o.p=p;o.a=a;return o;}";
 ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(cc(corner,strlen(corner),"nitro",nullptr,nullptr,"main","vs_3_0",0,0,&b,&e)))return false;d->CreateVertexShader((const DWORD*)b->GetBufferPointer(),&vs);b->Release();b=nullptr;
 if(FAILED(cc(text,strlen(text),"nitro",nullptr,nullptr,"main","ps_3_0",0,0,&b,&e))){Log("nitro flame: %s",e?(const char*)e->GetBufferPointer():"no program");if(e)e->Release();return false;}d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),&ps);b->Release();
 const D3DVERTEXELEMENT9 v[]={{0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITION,0},{0,16,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};d->CreateVertexDeclaration(v,&decl);
 const int S=128;if(FAILED(d->CreateTexture(S,S,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&noise,nullptr))||!noise)return false;D3DLOCKED_RECT q;if(FAILED(noise->LockRect(0,&q,nullptr,0)))return false;
 for(int j=0;j<S;j++)for(int i=0;i<S;i++){DWORD c=0xff000000;for(int k=0;k<3;k++){float s=0,w=.5f;for(int n=8;n<=32;n*=2,w*=.5f){const float X=float(i)*n/S,Y=float(j)*n/S;const int a=int(X),b_=int(Y);float f=X-a,g=Y-b_;f=f*f*(3-2*f);g=g*g*(3-2*g);      // a picture without an edge: the cells go round
    const float h0=FlHash(a%n,b_%n,n*3+k),h1=FlHash((a+1)%n,b_%n,n*3+k),h2=FlHash(a%n,(b_+1)%n,n*3+k),h3=FlHash((a+1)%n,(b_+1)%n,n*3+k);s+=w*((h0*(1-f)+h1*f)*(1-g)+(h2*(1-f)+h3*f)*g);}
   s=std::min(1.f,std::max(0.f,(s/.875f-.5f)*1.5f+.5f));c|=DWORD(s*255)<<(16-8*k);}((DWORD*)((BYTE*)q.pBits+j*q.Pitch))[i]=c;}
 noise->UnlockRect(0);bad=!(ps&&vs&&decl);if(!bad)Log("nitro flame: ready, drawn in the scene with its depth");return !bad;
}
// Before the HUD. True: drawn.
static bool draw(IDirect3DDevice9* d){
 const DWORD now=GetTickCount();if(IsRemix()||bad)return false;if(!on()){grown=0;first=0;if(depth){depth->Release();depth=nullptr;}return false;}
 if(seenAt!=g_presents||drawnAt==g_presents||!depth)return false;
 // only on the screen's own picture: the radar and the phone are drawn on small ones of their own first
 {D3DVIEWPORT9 q;IDirect3DSurface9* t=nullptr;D3DSURFACE_DESC c={},z={};if(FAILED(d->GetViewport(&q))||FAILED(d->GetRenderTarget(0,&t))||!t)return false;t->GetDesc(&c);t->Release();depth->GetLevelDesc(0,&z);if(c.Width<640||c.Width<c.Height||q.Width+2<c.Width||q.Height+2<c.Height||abs(int(c.Width*z.Height)-int(c.Height*z.Width))>int(c.Width*z.Height/50))return false;}
 if(!make(d))return false;drawnAt=g_presents;
 int n;float s[24],pw,ln,warm;{std::lock_guard<std::mutex> l(gate);warm=want[9];}{std::lock_guard<std::mutex> l(g_flM);n=g_flN;memcpy(s,g_flS,sizeof s);pw=g_flPow;ln=g_flLen;}if(n<1||pw<.01f)return true;
 const float dt=std::min(.1f,(now-last)*.001f);last=now;grown+=(pw-grown)*(1-expf(-dt*(pw>grown?14.f:9.f)));if(grown<.02f)grown=.02f;
 IDirect3DStateBlock9* keep=Frost::stateBlock(d);if(!keep)return false;IDirect3DSurface9 *ds=nullptr,*rt[3]={};d->GetDepthStencilSurface(&ds);for(int i=0;i<3;i++)if(SUCCEEDED(d->GetRenderTarget(i+1,&rt[i]))&&rt[i])d->SetRenderTarget(i+1,nullptr);d->SetDepthStencilSurface(nullptr);
 D3DVIEWPORT9 vp;d->GetViewport(&vp);
 d->SetVertexShader(vs);d->SetPixelShader(ps);d->SetVertexDeclaration(decl);d->SetTexture(0,noise);d->SetTexture(1,depth);
 for(int k=0;k<2;k++){d->SetSamplerState(k,D3DSAMP_MINFILTER,k?1:2);d->SetSamplerState(k,D3DSAMP_MAGFILTER,k?1:2);d->SetSamplerState(k,D3DSAMP_MIPFILTER,0);d->SetSamplerState(k,D3DSAMP_SRGBTEXTURE,0);d->SetSamplerState(k,D3DSAMP_ADDRESSU,k?3:1);d->SetSamplerState(k,D3DSAMP_ADDRESSV,k?3:1);}
 for(auto q:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE,D3DRS_FOGENABLE,D3DRS_SEPARATEALPHABLENDENABLE})d->SetRenderState(q,0);
 d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_COLORWRITEENABLE,7);d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 const float T=float((now%600000)*.001);const P fw={clip[0][3],clip[1][3],clip[2][3]};
 for(int k=0;k<n&&k<4;k++){const float* q=s+k*6;const P p={q[0],q[1],q[2]};P D={q[3],q[4],q[5]};if(D.len()<.1f)continue;D=D.unit();P U=fabsf(D.z)<.9f?P{0,0,1}:P{1,0,0};const P A=U.cross(D).unit(),B=D.cross(A);
  const float breath=1+.10f*sinf(T*37+k*2.1f)+.06f*sinf(T*83+k*4.7f),L=(.16f+.62f*ln*grown)*breath,R=.041f*(.75f+.25f*grown);
  auto in=[&](P v){return P{v.dot(A),v.dot(B),v.dot(D)};};const P E=in(eye-p),F=in(fw);
  // a sheet that faces the eye and holds all of the flame, from the side as from behind
  const P mid=p+D*(L*.5f),V=(mid-eye).unit();P S=D.cross(V);if(S.len()<.03f)S=fabsf(V.z)<.9f?V.cross(P{0,0,1}):P{1,0,0};S=S.unit();const P W=V.cross(S).unit();const float side=W.dot(D)<0?-1.f:1.f,room=.24f;const P e0=p-W*(side*room),e1=p+D*L+W*(side*room);
  struct C{float p[4],a[3];} c[4];bool ok=true;for(int i=0;i<4;i++){const P v=(i&2?e1:e0)+S*((i&1)?room:-room);for(int j=0;j<4;j++)c[i].p[j]=v.x*clip[0][j]+v.y*clip[1][j]+v.z*clip[2][j]+clip[3][j];if(c[i].p[3]<.03f)ok=false;c[i].p[2]=.5f*c[i].p[3];const P l=in(v-p);c[i].a[0]=l.x;c[i].a[1]=l.y;c[i].a[2]=l.z;
   c[i].p[0]-=c[i].p[3]/vp.Width;c[i].p[1]+=c[i].p[3]/vp.Height;}
  {static int said=0;if(said<6){said++;Log("nitro flame: pipe %.2f %.2f %.2f way %.2f %.2f %.2f, length %.2f, eye %.2f %.2f %.2f, on the picture %.2f %.2f to %.2f %.2f at %.2f m, depth A %.5f B %.5f near %.3f span %.2f log %d, %lux%lu ok %d",p.x,p.y,p.z,D.x,D.y,D.z,L,eye.x,eye.y,eye.z,c[0].p[0]/c[0].p[3],c[0].p[1]/c[0].p[3],c[3].p[0]/c[3].p[3],c[3].p[1]/c[3].p[3],c[0].p[3],lg[0],lg[1],lg[2],lg[3],int(logs),vp.Width,vp.Height,int(ok));}}
  if(!ok)continue;static float look=0;static DWORD asked_=0;if(now-asked_>500){asked_=now;FILE* f=nullptr;look=0;if(!fopen_s(&f,(g_dir+"nitro_test.txt").c_str(),"r")&&f){if(fscanf_s(f,"%f",&look)!=1)look=0;fclose(f);}}
  const float K[5][4]={{E.x,E.y,E.z,look},{F.x,F.y,F.z,0},{L,R,T+k*.37f,1.05f*(.55f+.45f*grown)*breath},{lg[0],lg[1],lg[2],lg[3]},{1.f/vp.Width,1.f/vp.Height,logs?1.f:0.f,warm}};
  d->SetPixelShaderConstantF(0,K[0],5);d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,c,sizeof(C));}
 d->SetTexture(1,nullptr);d->SetDepthStencilSurface(ds);if(ds)ds->Release();for(int i=0;i<3;i++)if(rt[i]){d->SetRenderTarget(i+1,rt[i]);rt[i]->Release();}keep->Apply();return true;
}
static void lose(){if(depth)depth->Release();depth=nullptr;for(IUnknown** q:{(IUnknown**)&vs,(IUnknown**)&ps,(IUnknown**)&decl,(IUnknown**)&noise})if(*q){(*q)->Release();*q=nullptr;}tried=bad=false;seenAt=drawnAt=-1;}
// 3 = the scene has it. 0 = not here.
static int answer(){if(!on()||bad||noDepth>=60)return 0;const DWORD t=GetTickCount();return first&&t-first>400&&g_presents-drawnAt>30?0:3;}
}
// The car that burns, every frame before MM_Flame: its place, forward and right in the world.
extern "C" __declspec(dllexport) void __cdecl MM_FlameCar(float px,float py,float pz,float fx,float fy,float fz,float rx,float ry,float rz,float warm){      // warm: 0 the blue of nitrous, 1 the orange of petrol that burns in the pipe
 const float v[10]={px,py,pz,fx,fy,fz,rx,ry,rz,warm};for(float q:v)if(!std::isfinite(q))return;{std::lock_guard<std::mutex> l(Nitro::gate);memcpy(Nitro::want,v,sizeof v);}if(!Nitro::on())Nitro::first=GetTickCount();Nitro::asked=GetTickCount();}
