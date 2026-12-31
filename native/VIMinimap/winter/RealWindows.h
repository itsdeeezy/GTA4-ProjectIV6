#pragma once
// Real rooms behind the windows that Grand Theft Auto IV paints on its walls. The game's own draw stays as it is: its pixel shader gets this part put in right behind
// its first picture lookup (Twin below), so frame, bars, wall, light, snow and fog stay the game's. Per picture: a glass mask and a small map "which window is this place part of"
// (tools/rooms), per window: a room out of those its building may have, seen through the glass: the empty room as a box, what stands free in it over it at its own smooth distance (nothing can tear),
// a curtain in front. Colour and lights are apart (packfar.py): the hour, one lamp after another and the television are numbers.
#include <d3dcompiler.h>
#include <string>
#include <vector>
#include <map>
#include <cstdio>
namespace RealWindows {
// The game keeps c100-c103 and c129 for itself, FusionFix c150-c154 and c207-c230: ours are c104-c115, the numbers the compiler needs sit in c116-c128 first.
// Pictures: s8 distances, s9 glass, s11 rooms by day or by night, s13 window map; s12 the game's own reflection, for our draws only. No shader of the game (1662 read) or of FusionFix (1706) touches these four, so they stay set for the whole frame.
// The near rooms (RoomMesh.h) come in on s7 here; the twin gets the highest of s7..s1 its host does not read, set for the draw and put back.
// c104 eye xyz, night 0..1 | c105 day strength, smallest window in pixels, lamp strength, glass strength | c106 one over the size of the picture of near rooms (0: none), signed map height (height of the window map), kind of building + 4 x style of its frames | c107 fixed room + 1 (shops) or 0 = by dice, lit piece (1), the lit pane is ours and carries the wall's glass (1), 1 winter + .25 x cloud + 2 x the game's reflection (1 small, 2 usable) | c108 shops: where in the picture (0..1) the room's middle and its floor are, plane behind real glass (1), its own light is on (1)
static const char* pixel=R"(
 sampler2D street:register(s12);sampler2D wall:register(s0);sampler2D glass:register(s9);sampler2D rects:register(s13);sampler2D rooms:register(s11);sampler2D deep:register(s8);sampler2D mesh:register(s7);
 float4 E:register(c104);float4 S:register(c105);float4 K:register(c106);float4 Q:register(c107);float4 T:register(c108);
  // where the window is (Homes in RealWindowsLive.h). A, B: which rooms, +16 the other way round, above and below the height W.x. W: height, sort above, sort below (0 room and curtain, 1 room, 2 dirty glass, 3 blind), television
  // H, J: above, below: how many of the lit windows have their lamp on now, ceiling lamp up to, table lamp up to (rest television), ceiling lights by day. D, F: which curtain, -1 none. T without a shop: number of the block, 1 or -1
  float4 A:register(c109);float4 B:register(c110);float4 W:register(c111);float4 H:register(c112);float4 J:register(c113);float4 D:register(c114);float4 F:register(c115);
 float md(float x,float n){return x-n*floor((x+.5)/n);}                               // whole numbers only: RoomMesh.h throws the same dice on the processor
 float seedOf(float3 g){g=floor(g);g-=floor((g+.5)/float3(64,64,32))*float3(64,64,32);return md(g.x+64*g.y+4096*g.z,1021);}
 float dice(float s,float k){float a=md(s+k*131,1021);return md(a*a+7*a+3,1021)/1021;}
 float2 spot(float k){return float2(k-4*floor(k*.25),floor(k*.25))*.25;}              // a place in the picture of rooms, four by four

  float2 fact(float k){return tex2Dlod(deep,float4(.75+(k*4+2)/1024,.5+2/512.,0,0)).rg;}
  float4 seen(float2 u,float lod){return tex2Dlod(rooms,float4(u*float2(1,2/3.),0,lod));}      // the sheet: 4096 wide, 6144 high, on top the colours, under them the same places half as big: the lights
  float4 lights(float2 u,float lod){float4 l=tex2Dlod(rooms,float4(u*float2(.5,1/3.)+float2(0,2/3.),0,max(lod-1,0)));return l*l*4;}
  // what the lamps make of one place in the sheet: L is day, ceiling lamp, table lamp, television; l its share of each
  float3 shine(float4 l,float4 L,float3 hue){return l.g*L.x+l.a*L.y*hue+l.r*L.z*float3(1.34,.88,.46)+l.b*L.w*float3(.5,.74,1.25);}
  float pick(float4 a,float i){return dot(a,step(abs(float4(0,1,2,3)-i),.5));}
 float4 main(float2 uv:TEXCOORD0,float3 R:TEXCOORD6,float2 at:VPOS):COLOR0{
  float2 f=frac(uv);
  float label=floor(tex2Dlod(glass,float4(f,0,0)).r*255+.5);
  float3 dx=ddx(R),dy=ddy(R);float2 ux=ddx(uv),uy=ddy(uv);
  float det=ux.x*uy.y-uy.x*ux.y;
  float4 o=0;float keep=Q.y>.5?-1:1;
  [branch] if(label>.5 && abs(det)>1e-12){
   float3 U=(dx*uy.y-dy*ux.y)/det,V=(dy*ux.x-dx*uy.x)/det;
   float mu=length(U),mv=length(V),step1=max(length(dx),length(dy));
   // Jambs, sills and tops of an opening carry the same picture, squeezed or drawn out to a line (faces.py). No glass, no room there: the
   // picture's frame beside the pane goes round the corner.
   float2 a0=tex2Dlod(rects,float4(.5/256,.5/abs(K.z),0,0)).xy;float as=a0.x>0?mu/max(mv*a0.x,1e-6):1;
   bool jamb=abs(det)<.02*length(ux)*length(uy),other=!jamb && (as>2.2 || as<1/2.2);
   U/=max(mu,1e-4);V/=max(mv,1e-4);
   float3 n=cross(U,V);n*=dot(n,R)>0?1:-1;n=normalize(n);
   float up=V.z<0?-1:1;
   float2 direction=normalize(reflect(R,n)).xz;
   float rows=max(2,abs(K.z)),style=floor(K.w/4),kind=K.w-style*4;
   float4 r=tex2Dlod(rects,float4((label+.5)/256,.5/rows,0,0));
   float2 mid=(r.xy+r.zw)*.5,off=frac(f-mid+.5)-.5;
   float2 size=(r.zw-r.xy)*float2(mu,mv),p=off*float2(mu,mv)+size*.5;
   float rw=size.x,x=p.x-rw*.5,z=up<0?size.y-p.y:p.y;
   // Lit quads are 2 mm out for depth precision. Reproject onto the
   // wall before evaluating the view through the recess.
   float dist=max(dot(R,n),.001),cosv=dist/max(length(R),.001);
   float2 slope=float2(dot(R,U),dot(R,V)*up)/dist;
   float3 C=E.xyz+(R-U*x-V*(p.y-size.y*.5)+n*(.002*Q.z));
   // Cross-picture and repeated-wall joins. The two float4s contain
   // this aperture's centre, signed room width, room centre and height.
   // Empty slots terminate probing. Never accept a hash alone.
   float2 glassRay=slope*float2(1,up)/float2(mu,mv);
   float2 paneEdge=float2(rw*.5-sign(slope.x)*x,slope.y<0?z:size.y-z);
   [branch] if(rows>2){
    float count=(rows-2)*128;
    float hash=dot(floor(C),float3(173,397,809));
    float slot=hash-count*floor((hash+.5)/count);
    [loop] for(int j=0;j<6;j++){
     float2 tc=float2(frac((slot+.5)/256),(2.5+floor(slot/256))/rows);
     float4 src=tex2Dlod(rects,float4(tc,0,0));
     if(src.w==0)break;
     float turn=floor(abs(src.w)/128);
     if(dot(src.xyz-C,src.xyz-C)<(turn>0?.0169:.001225)){
      float4 dst=tex2Dlod(rects,float4(tc+float2(0,(rows-2)*.5/rows),0,0));
      U*=sign(src.w);slope.x*=sign(src.w);
      // A window on a round wall: every flat piece looks along the whole window, not along itself.
      [flatten] if(turn>0){float2 t;sincos((turn-.5)*.0123685,t.y,t.x);t*=dot(t,U.xy)<0?-1:1;U=float3(t,0);dist=max(abs(dot(R.xy,float2(-t.y,t.x))),.001);slope=float2(dot(R,U),R.z)/dist;}
      C=dst.xyz;size=float2(abs(src.w)-turn*128,dst.w);rw=size.x;
      x=dot(E.xyz+R-C,U);z=E.z+R.z-C.z+size.y*.5;
      break;
     }
     slot=slot+1>=count?0:slot+1;
    }
   }
   float fade=saturate(min(rw,size.y)/max(step1*S.y,.0001)-1);
   // A whole front with the picture at another scale (some towers) is no side face: it stays as the game has it.
   [flatten] if(other && !(min(size.x,size.y)>.45 && (as<1 || a0.y>.5)))jamb=true;
   [branch] if(jamb){float3 e=tex2Dlod(wall,float4(uv-off+float2((r.x-r.z)*.5-.006,0),0,1)).rgb;o=float4(e*.8,1);keep=Q.y>.5?-1:1;}
   else [branch] if(!other && fade>0 && abs(V.z)>.8 && cosv>.08){
    keep=1;
    float3 own=tex2Dlod(wall,float4(uv-off,0,4.5)).rgb;
    float3 c=0;
    bool plain=Q.x<-.5,goods=plain || (kind>2.5 && Q.x<.5);      // plain: rooms are switched off, only frame and glass are ours
    [branch] if(goods){
     // What a shop shows stays the game's: a little behind the glass.
     float2 g=clamp(p+float2(slope.x,slope.y*up)*.35,.015,(r.zw-r.xy)*float2(mu,mv)-.015);
     c=tex2Dgrad(wall,plain?uv:uv-off+r.xy-mid+g/float2(mu,mv),ux,uy).rgb;
    }
    float seed=seedOf(C*1.13+.37);
    // The room of this window as real geometry (RoomMesh.h), drawn once a frame for the whole picture. Its fourth value says for which window: nothing of a neighbour's comes through at the edges.
    float got=0,burns=0;
    [branch] if(K.x>0){
     float4 M=tex2Dlod(mesh,float4((at+.5)*K.xy,0,0));
     float a=floor(M.a*255+.5)-1;burns=step(124.5,a);got=abs(a-burns*125-md(seed,125))<.5;      // over 125: there is light in that room
     c=got>.5?M.rgb*M.rgb:c;
    }
    float office=kind==1,lit=Q.y,night=E.w,day=(1-night)*(1-lit);
    float ten=dice(seedOf(C*float3(.10,.10,.29)+.37),9)+(office?0:.36);
    float3 hue=office?(ten<.42?float3(.90,.99,1.10):ten<.75?float3(1.03,.99,.90):float3(1.14,.95,.74)):ten<.6?float3(1.16,.96,.74):ten<.9?float3(1.25,.94,.60):float3(1.36,.90,.47);   // offices: tubes; homes: bulbs, about 3000 to 2400 K
    // Every window has its own moment for its lamp, and its own lamp.
    // Which room, which way round, which curtain: one of eight, stepping along the wall and up the house, so that no two neighbours are alike (homes, RealWindowsLive.h).
    float along=C.x+C.y*1.4,floorZ=C.z;      // not along U: 1500 m from the middle of the map its last digits are half a metre
    float b8=min(7,floor(frac(along*.12+floorZ*.13+(Q.x>.5?0:T.x))*8));
    // Nothing is stretched and no window stays shut because of its size. A pane wider than a room looks into several, wall beside wall, each another one with its own lamp and curtain;
    // one higher than a storey shows the edge of the floor between, a little too high the ceiling. A narrow one sees a slice.
    float2 cells=Q.x>.5?1:max(1,float2(ceil(rw/4.4-.05),floor(size.y/2.8+.35)));
    float2 at2=clamp(floor(float2(x/rw+.5,z/size.y)*cells),0,cells-1);
    float shiftX=((at2.x+.5)/cells.x-.5)*rw,storey=size.y/cells.y,z0=z-at2.y*storey;
    x-=shiftX;along+=shiftX;rw/=cells.x;
    seed=md(seed+at2.x*131+at2.y*97,1021);
    float turn_=at2.x+at2.y,slot4=md(floor(b8*.5)+turn_,4);b8=md(b8+at2.x*3+at2.y*5,8);
    float low=step(floorZ,W.x),sort=low?W.z:W.y;float4 h=low?J:H;
    float on=lit*(got>.5?burns:saturate((h.x-dice(seed,41))*300)),m=dice(seed,42);
    if(lit>.5 && on<=0)keep=-1;
    on*=S.z*(office?1.25:1.9);
    float4 L=float4(day*S.x+.006*night*(1-lit),(m<h.y)*on*.885+step(dice(seed,43),h.w)*day*.5,on*(m>=h.y && m<h.z)*2.2,on*(m>=h.z)*lerp(W.w,1.45-W.w,dice(seed,44)));
    float id=Q.x>.5?Q.x-1:pick(low?B:A,slot4),flip=Q.x>.5?1:T.y;if(id>15.5){id-=16;flip=-flip;}
    float2 WD=fact(id*2)*16,HS=fact(id*2+1)*float2(8,2);
    float tall=Q.x>.5?size.y:min(storey-(cells.y>1?.26:0),HS.x*1.2-.13);
    float slab=saturate(max(z0-tall,cells.x>1?abs(x)-rw*.5+.05:-1)/max(step1,.001)+.5);
    [branch] if(got<.5){
     float3 room;
     [branch] if(goods)room=c*c*(plain?1:shine(float4(.5,1,.3,1),L,hue));
     else{[branch] if(sort>1.5){
      // Stairs, halls, stores: obscure glass. A lamp behind it is a soft glow, by day the space behind is a grey deeper down. No furniture to see.
      float2 b=float2(x-(dice(seed,7)-.5)*rw*.5,z-size.y*(.72+.2*dice(seed,8)));
      room=lerp(float3(.17,.185,.18),own*own,.35)*(shine(float4(.75,0,0,0),L,hue)*(.45+.75*z/size.y)+shine(float4(0,1,1,1),L,hue)*(.35+1.9*exp2(-dot(b,b)*2.2)));
      room*=.93+.07*sin(x*310+sin(z*190)*2)*sin(z*290+sin(x*170)*2)*saturate(.006/step1);
     }else{
      float sill=clamp(HS.x-.2-tall,.03,HS.y);
      float big=max(1,(tall+sill+.1)/HS.x);big=max(big,(rw+.02)/WD.x);
      float2 P=float2(x*flip+(dice(seed,15)-.5)*max(WD.x*big-rw,0)*.7,min(z0,tall)+sill)/big,dv=float2(slope.x*flip,slope.y);
      if(Q.x>.5){
       float2 shop=float2(f.x-T.x,(up<0?1-f.y:f.y)-T.y)*float2(mu,mv);
       P=float2(shop.x/max(1,(rw+.02+2*abs(shop.x-x))/WD.x),shop.y);
      }
      // The empty room is a true box: floor, ceiling and walls keep their place from every side.
      float2 iv=1/(abs(dv)+.0001),t=float2(WD.x*.5-P.x*sign(dv.x),dv.y>0?HS.x-P.y:P.y)*iv;
      float y=max(0,min(WD.y,min(t.x,t.y))),k=3/(y+3),b=1/(WD.y+3),a=1/3.-b;
      float2 fit=float2(1,-1)/float2(WD.x,HS.x);P.y-=HS.x*.5;P*=fit;dv*=fit;
      float lod=clamp(log2(max(step1*(dist/big+y)/dist*k*1024/WD.x,1)),0,6),pad=exp2(ceil(lod))/1024;
      float2 u=clamp(.5+(P+dv*y)*k,pad,1-pad)*.25+spot(id*2);
      float3 e=seen(u,lod).rgb;float4 l=lights(u,lod);
      room=e*e*shine(l,L,hue);
      // What stands free: its distance is one smooth sheet, found in four steps.
      float2 cell=float2(id-4*floor(id*.25),floor(id*.25))*float2(.25,.5),v=0;y=1.4;
      [unroll] for(int i=0;i<4;i++){k=3/(y+3);v=clamp(.5+(P+dv*y)*k,.004,.996);y=1/(tex2Dlod(deep,float4(cell+v*float2(.25,.5),0,0)).r*a+b)-3;}
      u=clamp(v,pad,1-pad)*.25+spot(id*2+1);
      float4 g=seen(u,lod);
      [branch] if(g.a>.01){l=lights(u,lod);room=lerp(room,g.rgb*g.rgb*shine(l,L,hue),g.a);}
     }}
     room=lerp(room,own*own*(L.x*.35+.02),slab);
     c=room;
    }
    // The curtain hangs 10 cm behind the glass; which one and how far it is drawn stays.
    float cur=b8<4?pick(D,b8):pick(F,b8-4);
    [branch] if(got<.5 && sort<.5 && cur>=0 && !goods && Q.x<.5){
     float2 g=float2((x+slope.x*.1)/rw+.5,1-(z0+slope.y*.1)/tall);if(dice(seed,5)>.5)g.x=1-g.x;
     float lod=clamp(log2(max(step1*512/(rw*max(cosv,.3)),1)),0,6),pad=exp2(ceil(lod))/512;
     g=clamp(g,pad,1-pad)*.125+float2(cur-8*floor(cur*.125),6+floor(cur*.125))*.125;
     float4 e=seen(g,lod),l=lights(g,lod);
     float t=dice(seed,6);float3 dye=cur<2.5?(t<.3?float3(.55,.16,.13):t<.5?float3(.20,.27,.42):t<.7?float3(.33,.38,.22):float3(.95,.85,.68)):1;dye=lit>.5?sqrt(dye)*(cur>5.5 && cur<11.5?2.1:1.5):dye;                    // by night the lamp shines through the cloth: its colour glows
     c=lerp(c,e.rgb*e.rgb*dye*shine(l.agba*float4(.6,1,.35,1),L,hue),e.a*(1-slab));
    }
    float edge=1;                                                    // how much of this point of the screen is glass: the last point before a bar goes over softly, so bars do not crawl when the camera moves
    [branch] if(T.z<.5){
     float3 lamp=shine(float4(.5,0,.3,1),float4(0,L.yzw),hue);float ten=frac(T.x*7.3+.11);                                    // one glass for the whole front
     // Intersect the pane and outer opening independently. The first
     // surface along the ray supplies the return's grain and lighting.
     float4 sash=tex2Dlod(rects,float4((label+.5)/256,1.5/rows,0,0));
     float2 paneUV=frac(f-(sash.xy+sash.zw)*.5+.5)-.5;
     float2 halfPane=(sash.zw-sash.xy)*.5;
     float2 face=(halfPane-sign(glassRay)*paneUV)*float2(mu,mv);
     float2 velocity=max(abs(slope),.0001);
     float2 inner=max(0,face)/velocity;
     float2 outer=max(0,paneEdge)/velocity;
     float sashDepth=(style==1?.063:style>=3?.045:.057);
     if(style==1 && (sash.y+sash.w)*.5<mid.y)sashDepth-=.013;
     float wallDepth=style==1?.11:style==2?.22:style==4?.105:.155;
     float2 reach=max(sashDepth*velocity-face,wallDepth*velocity-paneEdge);
     float rim=saturate(max(reach.x,reach.y)/max(step1,.0002)+.5);
     float innerT=min(inner.x,inner.y),outerT=min(outer.x,outer.y);
     bool post=innerT<sashDepth && innerT<outerT-.003;
     float depth=post?innerT:outerT;
     bool side=post?inner.x<inner.y:outer.x<outer.y;
     // Up to the sash it is the frame outside, behind it the casing indoors: painted wood that takes the light of the sky and of the lamp in the room.
     float3 paint=post?clamp(own*own,.018,.23):office?float3(.45,.42,.38):dice(seed,31)<.62?float3(.58,.55,.49):float3(.31,.20,.12);
     [branch] if(rim>0 && Q.y<.5 && post){
      float2 edge=uv+glassRay*depth;
      // Continue the grain along the side. Sample only the first few
      // millimetres across it, never a room beyond the divider.
      float2 axis=side?float2(1,0):float2(0,1);
      float2 inward=sign(glassRay)*axis/float2(mu,mv);
      float2 st=edge+inward*(.009+.011*frac(depth*24));
      float3 grain=tex2Dlod(wall,float4(st,0,0)).rgb;
      paint=clamp(grain*grain,.014,.46);
     }
     float lightEdge=side?.83:(slope.y<0?1.23:.57);
     paint*=lightEdge*(.66+.22*saturate(depth*12)+.18*exp2(-450*abs(depth-.005)));
     float2 margin=max(0,(halfPane-abs(paneUV))*float2(mu,mv));
     float gap=min(margin.x,margin.y);edge=saturate(gap/max(step1*1.2,.0001)+.15);
     float contact=exp2(-42*gap);
     c*=1-.32*contact;
     c=lerp(c,paint*(post?day+.07*night+.34*lamp:day*.5+.012*night+.42*lamp),rim);
     [branch] if(S.w>0 && rim<1){
      // gWorld normal and surface-to-eye in gta_glass_reflect. Its
      // EnvironmentSampler stores world reflection X,Z with both axes reversed.
      float2 tilt=.004*sin((sash.xy+sash.zw)*67+seed*.12);
      if(style<2)tilt+=.0028*sin(p.yx*float2(5.3,3.7)+seed*.04);
      float2 ray=direction+tilt;
      float scene=floor(Q.w*.5),cloud=frac(Q.w)*4;
      float2 tc=.5-.5*ray;
      float3 tint=lerp(1,clamp(own/max(dot(own,float3(.3,.55,.15)),.04),.55,1.25),.37);
      if(office)tint*=ten<.34?float3(.77,.90,.84):ten<.67?float3(.80,.86,.92):float3(.93,.86,.75);
      float3 outside;
      [branch] if(scene>1.5){
       // Soft shoulder on linear HDR. No bright texel is returned raw.
       float3 env=max(0,tex2Dlod(street,float4(clamp(tc,.005,.995),0,0)).rgb);
       outside=env/(env+lerp(5.5,2.8,night))*lerp(.94,.63,night);
      }else{
       // At minimum quality only read broad lighting at two fixed
       // elevations. Never reconstruct a roof edge from individual pixels.
       along+=x+(slope.x+tilt.x)*16;
       float zz=floorZ+z-size.y*.5+(slope.y+tilt.y)*16;
       // One house runs into the next over a metre and a half: glass never
       // gives a far wall back with a razor edge.
       float lot=floor(along/11),next=smoothstep(.86,1,along/11-lot);
       float hd=lerp(frac(sin(lot*12.9898)*437.5),frac(sin((lot+1)*12.9898)*437.5),next);
       float roof=9+hd*15;
       float3 sky=lerp(float3(.49,.62,.79),float3(.64,.68,.72),cloud);
       if(scene>.5){
        float2 probe=clamp(tc.xx,.075,.925);
        float3 high=max(0,tex2Dlod(street,float4(probe.x,.18,0,0)).rgb);
        float3 low=max(0,tex2Dlod(street,float4(probe.y,.43,0,0)).rgb);
        roof+=6*clamp((high.g-low.g)/(high.g+low.g+.1),-1,1);
        sky=lerp(sky,high/(high+5),.33);
       }
       float2 cc=float2(along/2.75,zz/3.4);
       float blur=step1*(1+16/max(dist,.3))*.34+.17;
       float2 pan=1-smoothstep(float2(.19,.27)-blur,float2(.19,.27)+blur,abs(frac(cc)-.5));
       float win=pan.x*pan.y*saturate(.45/blur);
       float3 brick=lerp(float3(.12,.093,.08),float3(.21,.205,.195),hd);
       float3 streetLight=lerp(brick*(1-win*.55),.005,night);
       sky=lerp(sky*(1-.22*saturate(ray.y)),float3(.012,.015,.026),night);
       outside=lerp(streetLight,sky,smoothstep(-.5-blur,.5+blur,zz-roof));
      }
      float base=office?.13:.095;
      float F=base+(1-base)*pow(saturate(1-cosv),2.65);
      float corner=exp2(-10*(margin.x+margin.y));
      float streak=sin(p.x*86+sin(p.y*3)+seed);
      float grime=corner*.17+(.018+.026*streak*streak)*exp2(-12*gap);
      if(frac(Q.w*.5)>.45)grime+=corner*saturate(-paneUV.y*up*mv*6)*.43;
      // On an unlit facade the deferred pass applies the dark wall's
      // ambient to the reflected light a second time. Compensate only
      // the reflection, with a shoulder before it enters the G-buffer.
      float3 returned=outside*tint*F;
      float darkWall=night*night*(1-lit);
      returned=lerp(returned,returned/(returned+.12),darkWall);
      float3 glazed=c*tint*((1-.22*day)*(1-F))+returned*(1-.35*day);
      glazed=lerp(glazed,float3(.42,.44,.46)*(L.x+lamp*.45),saturate(grime));
      glazed+=exp2(-460*gap)*(.051*day+.026*lamp);
      c=lerp(c,glazed,saturate(S.w)*(1-rim));
     }

    }
    o=float4(sqrt(max(c*(Q.y>.5?edge:1),0)),Q.y>.5?fade:fade*edge);
   }
  }
  clip(keep);return o;
 })";
// ---- the twin: the game's (or FusionFix's) own shader text with our part behind its first "texld rN, vM, s0"
static HRESULT disassemble(const void* c,size_t n,ID3DBlob** b){static auto f=(decltype(&D3DDisassemble))GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"),"D3DDisassemble");return f?f(c,n,0,nullptr,b):E_FAIL;}
typedef HRESULT(WINAPI*Asm)(LPCVOID,SIZE_T,LPCSTR,const D3D_SHADER_MACRO*,ID3DInclude*,UINT,ID3DBlob**,ID3DBlob**);
inline std::vector<std::string> lines(const void* code,size_t n){std::vector<std::string> L;ID3DBlob* b=nullptr;if(FAILED(disassemble(code,n,&b)))return L;const char* s=(const char*)b->GetBufferPointer();std::string c;for(size_t i=0;i<b->GetBufferSize()&&s[i];i++){if(s[i]=='\n'||s[i]=='\r'){size_t a=c.find_first_not_of(" \t");if(a!=std::string::npos&&c.compare(a,2,"//"))L.push_back(c.substr(a));c.clear();}else c+=s[i];}b->Release();return L;}
inline bool word(char c){return isalnum((unsigned char)c)||c=='_';}
// every register "<k><number>" in a line; f(number) gives the new number
template<class F> std::string regs(const std::string& s,char k,F f){std::string o;for(size_t i=0;i<s.size();){if(s[i]==k&&(i==0||!word(s[i-1]))&&i+1<s.size()&&isdigit((unsigned char)s[i+1])){size_t j=i+1;int v=0;while(j<s.size()&&isdigit((unsigned char)s[j]))v=v*10+s[j++]-48;o+=k;o+=std::to_string(f(v));i=j;}else o+=s[i++];}return o;}
inline void used(const std::vector<std::string>& L,char k,bool* u,int n){for(auto& l:L)regs(l,k,[&](int v){if(v<n)u[v]=true;return v;});}
inline ID3DBlob* assemble(const std::vector<std::string>& L){static Asm f=(Asm)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"),"D3DAssemble");if(!f)return nullptr;std::string s;for(auto& l:L)s+=l+"\n";ID3DBlob *b=nullptr,*e=nullptr;if(FAILED(f(s.data(),s.size(),nullptr,nullptr,nullptr,0,&b,&e))){if(e){OutputDebugStringA((char*)e->GetBufferPointer());printf("asm: %s\n",(char*)e->GetBufferPointer());}return nullptr;}return b;}
inline ID3DBlob* twinPixel(const void* host,size_t n,const std::vector<std::string>& ours,int* spare){
 std::vector<std::string> H=lines(host,n),O;if(H.empty()||H[0]!="ps_3_0"||ours.empty())return nullptr;size_t at=0;int dst=-1,uvv=-1;for(size_t i=1;i<H.size()&&dst<0;i++)if(sscanf_s(H[i].c_str(),"texld r%d, v%d, s0",&dst,&uvv)==2&&H[i].find(", s0")!=std::string::npos)at=i;else dst=-1;if(dst<0)return nullptr;
 bool r[32]={},c[256]={},v[10]={},s[16]={};int keep=31;{bool all[32]={};used(H,'r',all,32);while(keep>=0&&all[keep])keep--;if(keep<0)return nullptr;r[keep]=true;}used(H,'c',c,256);used(H,'v',v,10);used(H,'s',s,16);for(int i:{8,9,11,12,13})if(s[i])return nullptr;int near_=7;while(near_&&s[near_])near_--;if(!near_)return nullptr;*spare=near_;bool spot=false;for(auto& l:H)if(!l.compare(0,8,"dcl vPos"))spot=true;for(int i=104;i<116;i++){if(c[i])return nullptr;c[i]=true;}
 bool oc[256]={};std::map<int,int> R,C,V;int pos=-1;for(auto& l:H)if(!l.compare(0,14,"dcl_texcoord6 "))sscanf_s(l.c_str(),"dcl_texcoord6 v%d",&pos);
 std::string decl;if(pos<0){for(int i=9;i>=0&&pos<0;i--)if(!v[i])pos=i;if(pos<0)return nullptr;decl="dcl_texcoord6 v"+std::to_string(pos)+".xyz";}
 std::vector<std::string> defs,dcl,body;int nr=31,nc=116;auto freeC=[&](){while(nc<224&&c[nc])nc++;if(nc==224)nc=300;while(nc>=300&&nc<404&&c[nc-300])nc++;int k=nc++;return k>=300?k-300:k;};   // numbers written into the shader are its own: any register the game's shader does not read will do
 for(size_t i=1;i<ours.size();i++){std::string l=ours[i];
  if(!l.compare(0,4,"def "))regs(l,'c',[&](int x){if(!C.count(x))C[x]=freeC();return x;});
  if(!l.compare(0,4,"defi")||!l.compare(0,4,"defb")){defs.push_back(l);continue;}
  int a=-1;if(sscanf_s(l.c_str(),"dcl_texcoord v%d",&a)==1&&l[12]==' '){V[a]=uvv;continue;}if(sscanf_s(l.c_str(),"dcl_texcoord6 v%d",&a)==1){V[a]=pos;continue;}if(!l.compare(0,8,"dcl vPos")){if(!spot)dcl.push_back(l);continue;}l=regs(l,'s',[&](int x){return x==7?near_:x;});if(!l.compare(0,6,"dcl_2d")){if(l.find("s0")==std::string::npos)dcl.push_back(l);continue;}
  l=regs(l,'r',[&](int x){if(!R.count(x)){while(nr>=0&&r[nr])nr--;R[x]=nr--;}return R[x];});l=regs(l,'c',[&](int x){return C.count(x)?C[x]:x;});l=regs(l,'v',[&](int x){return V.count(x)?V[x]:x;});
  (l.compare(0,4,"def ")?body:defs).push_back(l);}
 if(nr<-1||nc>404)return nullptr;std::string t="r"+std::to_string(keep);       // our result goes through a temporary nobody else has: its w still says further down how much of the point is ours
 const std::string k1="c"+std::to_string(freeC());if(nc>404)return nullptr;defs.push_back("def "+k1+", 1, 1, 0, 0");
 for(auto& l:body){size_t k=l.find("oC0");while(k!=std::string::npos){l.replace(k,3,t);k=l.find("oC0");}}
 O.push_back(H[0]);for(auto& l:defs)O.push_back(l);size_t i=1;for(;i<H.size()&&(!H[i].compare(0,3,"def")||!H[i].compare(0,3,"dcl"));i++)O.push_back(H[i]);for(auto& l:dcl)O.push_back(l);if(!decl.empty())O.push_back(decl);
 // No host temporaries are live before the first arithmetic instruction.
 // Keep just the result through the host prelude, then blend after s0.
 for(auto& l:body)O.push_back(l);
 for(;i<H.size();i++){if(!H[i].compare(0,11,"mul oC2.x, ")){O.push_back("mul "+t+".x, "+H[i].substr(11));O.push_back("mad "+t+".y, -"+t+".w, "+k1+".x, "+k1+".y");O.push_back("mul oC2.x, "+t+".x, "+t+".y");continue;}
  O.push_back(H[i]);if(i==at){std::string d="r"+std::to_string(dst);O.push_back("add "+t+".xyz, "+t+", -"+d);O.push_back("mad "+d+".xyz, "+t+".w, "+t+", "+d);O.push_back("add "+t+".x, -"+d+".w, "+k1+".y");O.push_back("mad "+d+".w, "+t+".w, "+t+".x, "+d+".w");}}
 return assemble(O);
}
// the vertex twin hands over the place seen from the eye (c250) instead of the place in the world: near walls far out in the map would shimmer otherwise
inline ID3DBlob* twinVertex(const void* host,size_t n){
 std::vector<std::string> H=lines(host,n),O;int o=-1,a=-1,b=-1;bool done=false;for(auto& l:H)if(!l.compare(0,14,"dcl_texcoord6 "))sscanf_s(l.c_str(),"dcl_texcoord6 o%d",&o);bool r[32]={},c[256]={};used(H,'r',r,32);used(H,'c',c,256);int t=31;while(t>=0&&r[t])t--;if(t<0||c[250])return nullptr;std::string T="r"+std::to_string(t);
 if(o<0){                                                                      // the lit night pieces have a plain shader without the place: it is worked out from the world matrix (c0-c3), which the game sets for every draw
  bool full=false,pos=false;int outs[12]={};for(auto& l:H){if(l.find(", c11")!=std::string::npos)full=true;if(l=="dcl_position v0")pos=true;if(l.find("dcl_blend")==0)return nullptr;int k;if(!l.compare(0,4,"dcl_")&&l.find(" o")!=std::string::npos&&sscanf_s(l.c_str()+l.find(" o")+2,"%d",&k)==1&&k<12)outs[k]=1;}
  if(!full||!pos)return nullptr;while(++o<12&&outs[o]);if(o>10)return nullptr;const std::string O6="o"+std::to_string(o);
  int own[4]={-1,-1,-1,-1};for(auto& l:H){int k;if(sscanf_s(l.c_str(),"def c%d,",&k)==1&&k<4){own[k]=240+k;if(c[240+k])return nullptr;}}
  size_t i=0;for(;i<H.size()&&(i==0||!H[i].compare(0,3,"def")||!H[i].compare(0,3,"dcl"));i++)O.push_back(regs(H[i],'c',[&](int x){return x<4&&own[x]>=0?own[x]:x;}));O.push_back("dcl_texcoord6 "+O6+".xyz");
  O.push_back("mul "+T+".xyz, c1, v0.y");O.push_back("mad "+T+".xyz, v0.x, c0, "+T);O.push_back("mad "+T+".xyz, v0.z, c2, "+T);O.push_back("add "+T+".xyz, "+T+", c3");O.push_back("add "+O6+".xyz, "+T+", -c250");
  for(;i<H.size();i++)O.push_back(regs(H[i],'c',[&](int x){return x<4&&own[x]>=0?own[x]:x;}));return assemble(O);}
 for(auto& l:H){if(!done&&sscanf_s(l.c_str(),("add o"+std::to_string(o)+".xyz, r%d, c%d").c_str(),&a,&b)==2){O.push_back("mov "+T+".xyz, c"+std::to_string(b));O.push_back("add "+T+".xyz, "+T+", -c250");O.push_back("add o"+std::to_string(o)+".xyz, r"+std::to_string(a)+", "+T);done=true;}else O.push_back(l);}
 return done?assemble(O):nullptr;
}
}
