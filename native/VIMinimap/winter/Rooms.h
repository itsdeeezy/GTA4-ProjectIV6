#pragma once
// A window as a view into a room (standard renderer). Every glass pane is one quad; the eye ray goes on behind the glass:
// room walls (path traced pictures, roomart.py, seen from one point and laid back on the box they were taken in), then tree or table lamp,
// then what stands on the window board, then the curtains, each at its own depth, and on top the glass with its reflection.
// Placement (rooms.py): Spot.pitch = 16 + code, code = du(8 bits, 4 cm, pane centre from the middle of its window) + 256*dz(6 bits, 4.4 cm, above the floor)
// + 16384*gw(5 bits, 7 cm, half width of the whole window) + 524288*thing(3 bits) + 4194304*(bars & 3); Spot.pal = board height (3) | room (3) | curtain (2);
// Spot.seed = the room's own dice (5 bits) | bars >> 2 (3 bits). Bars: which of the 32 window frames below (sashes.py read them off the walls) stands in front.
#include "Sashes.h"
namespace Rooms {
static const char* vertex=R"(
 row_major float4x4 VP:register(c0);float4 eye:register(c4);float4 mode:register(c7);float4 bars[64]:register(c80);
 struct In{float3 p:POSITION;float4 a:TEXCOORD1;float4 b:TEXCOORD2;float4 z:TEXCOORD3;float4 q:TEXCOORD4;};
 struct Out{float4 p:POSITION;float4 m:TEXCOORD0;float4 w:TEXCOORD1;float4 g:TEXCOORD2;float4 e:TEXCOORD3;float4 k:TEXCOORD4;float4 s:TEXCOORD5;float4 f:TEXCOORD6;};
 Out main(In i){
  Out o;float3 X=float3(i.a.x,i.b.x,i.z.x),Y=float3(i.a.y,i.b.y,i.z.y),Z=float3(i.a.z,i.b.z,i.z.z),c=float3(i.a.w,i.b.w,i.z.w);
  float2 h=float2(length(X),length(Z));X/=h.x;Y=normalize(Y);Z/=h.y;float2 m=sign(i.p.xz)*h;float3 w=c+X*m.x+Z*m.y-Y*.004,d=eye.xyz-c;
  float n=i.q.z,bar=floor(n/4194304);n-=bar*4194304;float thing=floor(n/524288);n-=thing*524288;float gw=floor(n/16384);n-=gw*16384;float dz=floor(n/256);n-=dz*256;
  float dic=floor(i.q.y*255+.5),hi=floor(dic/32);dic-=hi*32;bar+=hi*4;
  float s=i.q.x,cur=floor(s/64);s-=cur*64;float kind=floor(s/8);s-=kind*8;
  o.p=mul(float4(w,1),VP);o.m=float4(m,h);o.w=float4(w,length(w-eye.xyz));o.g=float4((n-128)*.04,dz*.044,gw*.07+.1,.05+.165*s);
  o.e=float4(dot(d,X),-dot(d,Y),dot(d,Z),dic);o.k=float4(kind,cur,thing,dot(w,X)+X.x*211+X.y*157);o.s=bars[(int)bar*2];o.f=bars[(int)bar*2+1];return o;
 })";
static const char* pixel=R"(
 sampler2D rooms:register(s0);sampler2D city:register(s1);sampler2D things:register(s4);sampler2D glow:register(s5);
 float4 eye:register(c0);float4 style:register(c1);float4 lay:register(c2);
 float dice(float s,float k){return frac(sin(s*91.7+k*37.31)*4375.85);}
 // tile of the things' sheet (2048 x 1024): left, top, width, height in parts of the sheet
 float4 thingAt(float4 tile,float2 u,float2 gx,float2 gy,out float4 l){float2 q=tile.xy+saturate(u)*tile.zw;l=tex2Dgrad(glow,q,gx*tile.zw,gy*tile.zw);float4 c=tex2Dgrad(things,q,gx*tile.zw,gy*tile.zw);float2 in_=step(abs(u-.5),.5);c.a*=in_.x*in_.y;return c;}
 float4 main(float4 m:TEXCOORD0,float4 w:TEXCOORD1,float4 g:TEXCOORD2,float4 e:TEXCOORD3,float4 k:TEXCOORD4,float4 sa:TEXCOORD5,float4 fr:TEXCOORD6):COLOR0{
  float along=k.w;k=floor(k+.5);float night=eye.w,seed=(floor(e.w+.5)*7+1)/255,near=saturate(1.6-w.w*.02);
  float3 V=float3(m.x-e.x,max(e.y,.02),m.y-e.z),P=float3(m.x+g.x,0,m.y+g.y);float tall=max(1,(g.y+m.w)/2.42);P/=tall;g.z/=tall;float cosv=V.y/length(V);float3 v=V/V.y;
  float3 gx=ddx(P+v/tall),gy=ddy(P+v/tall);      // how far one screen pixel goes on a plane a little behind the glass
  // ---- the room
  float flip=dice(seed,1)>.5?1:-1;float3 r=float3(v.x*flip,1,v.z),q=float3(P.x*flip,0,P.z);r.x=abs(r.x)<1e-4?1e-4:r.x;r.z=abs(r.z)<1e-4?1e-4:r.z;
  float t=min(3.58,min((2.09*sign(r.x)-q.x)/r.x,((r.z>0?2.69:.01)-q.z)/r.z));float3 h=q+r*max(t,0);
  float2 u=float2(.5+.5*h.x/((h.y+3)*.70),.5-.5*(h.z-1.35)/((h.y+3)*.4703));u=clamp(u,.004,.996);
  float3 wall=tex2D(rooms,(u+float2(fmod(k.x,2),floor(k.x*.5)))*float2(.5,.25)).rgb;wall*=wall;
  float awake=dice(seed,2),on=awake<.80?(.45+.75*dice(seed,3)):.035;      // one room in five has its lamps off
  if(k.x==5)on=max(on,.5);
  float3 lamp=lerp(float3(1,.86,.66),float3(1,.95,.88),dice(seed,4))*on*night*style.x*1.55;
  float3 grey=dot(wall,float3(.3,.55,.15));float3 sun=float3(.30,.34,.40)*(1-night);
  float3 o=wall*lamp+lerp(wall,grey,.35)/(wall+.22)*sun*.30*exp2(-h.y*1.1);
  // ---- tree, or a lamp on a table
  float4 l;
  if(k.z>.5&&k.z<4.5){
   float n=k.z-1,small=n==2,d0=.72+.42*dice(seed,5),x0=(dice(seed,6)-.5)*max(0,g.z*1.1-.25);float2 size=n==0?float2(1.638,2.458):n==1?float2(1.413,2.12):n==2?float2(.594,.891):float2(1.475,2.212);float z0=(small?.74:0)-size.y*.0104;
   float4 tile=float4((n*2+(dice(seed,7)>.5))*.125,0,.125,.375);float2 k0=1/size,sx=float2(gx.x,-gx.z)*k0,sy=float2(gy.x,-gy.z)*k0;float d=d0;
   if(small){float3 c=P+v*(d0-.24);float2 b=float2((c.x-x0)/1.12+.5,1-c.z/1.12+.0);float4 a=thingAt(float4(.5,.625,.125,.25),b,float2(gx.x,-gx.z)/1.12,float2(gy.x,-gy.z)/1.12,l);o=lerp(o,a.rgb*a.rgb*(lamp*.55+sun*.35),a.a);}
   for(int i=0;i<2;i++){float3 c=P+v*d;float2 b=float2((c.x-x0)*k0.x+.5,1-(c.z-z0)*k0.y);d=d0-(tex2Dlod(glow,float4(tile.xy+saturate(b)*tile.zw,0,3.4)).a-.5)*1.1;}
   float3 c=P+v*d;float2 b=float2((c.x-x0)*k0.x+.5,1-(c.z-z0)*k0.y);float4 a=thingAt(tile,b,sx,sy,l);
   float2 cell=floor(b*float2(15,23));float ph=frac(sin(dot(cell,float2(12.98,78.23)))*437.5);float way=dice(seed,8);
   float blink=way<.55?1:way<.8?.30+.70*smoothstep(-.35,.35,sin(lay.y*1.15+floor(ph*3)*2.094)):.45+.55*sin(lay.y*(.5+.5*ph)+ph*40)*.5+.275;
   o=lerp(o,a.rgb*a.rgb*(lamp*.50+sun*.42+.004)+l.rgb*l.rgb*blink*lerp(.55,1.5,night)*style.x,a.a);
   o+=float3(.050,.026,.012)*night*style.x*exp2(-3*dot(float2(c.x-x0,c.z-1),float2(c.x-x0,c.z-1)))*(1-a.a)*(1-on*.6);      // its glow on the wall behind
  }
  // ---- what stands on the window board: seven candles, one candle, cat, poinsettia, table lamp
  if(k.z>4.5){
   float which=dice(seed,9),n=k.z<5.5?(which<.6?0:1):k.z<6.5?(which<.35?2:3):4;float2 size=n==0?.62:n==1?.42:n==2?.50:n==3?.44:.56;float d1=n==4?.42:.15,x0=n==0?0:(dice(seed,10)-.5)*max(0,g.z*1.5-.3);
   float3 c=P+v*d1;float2 b=float2((c.x-x0)/size.x+.5,1-(c.z-g.w)/size.y-(n==4?.20:.0));float4 a=thingAt(float4(.5+.125*fmod(n,4),n<3.5?.375:.625,.125,.25),b,float2(gx.x,-gx.z)/size,float2(gy.x,-gy.z)/size,l);
   if(n==4)a=thingAt(float4(.625,.625,.125,.25),b,float2(gx.x,-gx.z)/size,float2(gy.x,-gy.z)/size,l);
   if(n==4)l.rgb*=float3(.86,.70,.50);
   o=lerp(o,a.rgb*a.rgb*(lamp*.35+sun*.55+.004)+l.rgb*l.rgb*lerp(.30,1.3,night)*style.x,a.a);
  }
  // ---- curtains, 10 cm behind the glass, hung from the ceiling rail
  {
   float3 c=P+v*(.10+.05*dice(seed,11));float shut=dice(seed,12),wide=k.y==0||(shut<.10&&k.z<.5)?g.z*1.04+.06:clamp(g.z*(.30+.38*dice(seed,13)),.20,.80);
   float side=c.x<0?-1:1,x=(g.z+.03-abs(c.x))/wide;float2 b=float2(.215+x*.60,1-(c.z*.945+.06)/2.56);
   float4 a=thingAt(float4(.125*k.y,.375,.125,.5),b,float2(-side*gx.x/wide*.60,-gx.z/2.7),float2(-side*gy.x/wide*.60,-gy.z/2.7),l);a.a*=step(x,1.24);
    float dye=dice(seed,14);if(k.y==1&&dye>.4){float3 w_=dye>.7?float3(.62,.70,.92):float3(.98,.78,.50);a.rgb=a.r*w_;l.rgb=l.r*w_;}      // the red pair also comes in blue grey and ochre
   o=lerp(o,a.rgb*a.rgb*(sun*.80+night*float3(.022,.024,.032)+lamp*.06)+l.rgb*l.rgb*lamp*.55,a.a);
  }
  // ---- the glass: the houses over the street and the sky above their roofs in it (old glass, a little wavy), a little dirt
  float2 rim=m.zw-abs(m.xy);float edge=min(rim.x,rim.y);float3 mirror;
  {
   float F=lerp(.050,.088,1-night)+.90*pow(saturate(1-cosv),4.2);float2 wave=.0028*sin(m.yx*float2(5.3,3.7)+seed*40)+.0014*sin(m.xy*float2(13,11)+seed*90);
   float x=along+(v.x+wave.x)*15,z=w.z+(v.z+wave.y)*15,house=floor(x/11),hd=dice(house*.013,3),roof=eye.z-1.6+9+floor(hd*5)*3.4;float2 c=float2(x/2.75,(z-eye.z)/3.4),fw=float2(fwidth(v.x)*15/2.75,fwidth(v.z)*15/3.4)+.055,q=frac(c)-.5;
   float2 pan=1-smoothstep(float2(.19,.27)-fw,float2(.19,.27)+fw,abs(q));float win=pan.x*pan.y*saturate(.45/max(fw.x,fw.y)),sill=pan.x*(1-smoothstep(.02,.02+fw.y,abs(q.y+.31))),lit=step(.70,dice(floor(c.x)*.017+floor(c.y)*.031,5)),sky=smoothstep(-.35-fw.y,.35+fw.y,z-roof);
   float3 brick=lerp(float3(.15,.115,.10),float3(.23,.225,.215),dice(house*.021,7));
   float3 day=lerp(lerp(brick,float3(.075,.085,.10),win)+sill*.16,lerp(float3(.80,.85,.92),float3(.52,.62,.76),saturate(v.z*.8)),sky),dark=lerp(float3(.006,.006,.008)+win*lit*float3(.40,.25,.11)+sill*.006,float3(.016,.019,.032),sky);
   mirror=lerp(day,dark,night);float dirt=.5+.5*sin(m.x*9+seed*30+2*sin(m.y*5+seed*11));o=lerp(o,mirror,saturate(F))+lerp(.010,.0012,night)*dirt;
  }
  // ---- the window's own frame and bars in front of the glass: bars side by side, rows, one rail (part of the height from below), half width; frame colour (squared), frame width
  {
   float2 px=max(fwidth(m.xy),.0005),p=m.xy/m.zw*.5+.5;float bw=sa.w,rail=(p.y-sa.z)*2*m.w,tv=(frac(p.x*sa.x+.5)-.5)*2*m.z/sa.x,th=(frac(p.y*sa.y+.5)-.5)*2*m.w/sa.y;
   float3 cov=saturate((float3(bw,bw,bw*1.5)-abs(float3(tv,th,rail)))/px.xyy+.5);float bars=max(max(cov.x*(sa.x>1.5),cov.y*(sa.y>1.5)),cov.z),frame=saturate((fr.w-edge)/max(px.x,px.y)+.5);
   float under=1-.45*exp2(-60*max(-rail-bw*1.5,0))*(rail<0)-.35*exp2(-50*max(edge-fr.w,0));o*=under;                                        // the bars' shadow on the glass
   float up=cov.z>.5?rail/(bw*1.5):cov.y>.5&&sa.y>1.5?th/bw:0,side=cov.x>.5&&sa.x>1.5?tv/bw:0;if(frame>.5){up=rim.y<rim.x?-sign(m.y)*.7:0;side=rim.x<=rim.y?-sign(m.x)*.7:0;}
   float form=1+.30*up-.10*side;float grain=.93+.07*sin(m.x*37+3*sin(m.y*29+seed*50))*sin(m.y*41);float3 wood=fr.rgb*form*grain*(float3(.46,.49,.54)*(1-night)+float3(.016,.018,.026)*night+lamp*.030);
   o=lerp(o,wood,max(bars,frame));
  }
  o=sqrt(max(o,0));
  float haze=1-exp2(-max(0,w.w-10)*(.0095+.007*night));o=lerp(o,lerp(float3(.66,.69,.73),float3(.13,.15,.18),night),haze*lerp(.9,.55,night));
  return float4(o,smoothstep(.0,.006+.0012*w.w,edge)*saturate((240-w.w)*.012));
 })";
}
