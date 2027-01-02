// Car paint, rims and chrome, traced. Part of Light.hlsl (compose). Project IV6, our own code.
// Real car paint is three things on top of each other, and so is this:
//  the colour coat (pigment), the metallic flakes in it (aluminium, 10 to 50 micrometres, lying almost flat: bright where the light comes straight, dark at a flat angle, and
//  sparkling close by), and 40 micrometres of clear lacquer: index 1.5, 4 parts in 100 mirrored from the front and all of it at the edge, with the slight waviness called orange peel (1 to 12 mm).
// The mirror picture is one clean ray per pixel: nothing in it is drawn by lot, so it does not grain and needs no blur.
static const float PI=3.14159265;
float ggx(float nh,float a){float a2=a*a,q=nh*nh*(a2-1)+1;return a2/(PI*q*q);}
float smith(float nl,float nv,float a){float k=a*.5;return .25/((nl*(1-k)+k)*(nv*(1-k)+k));}
// The lamps at a place in a mirror: the strongest two with their shadow, of the many others the share that usually gets through.
float3 lampsAt(float3 p,float3 n){float3 s=0,c1=0,c2=0;float w1=0,w2=0;int a1=-1,a2=-1;const uint most=min(count,384u);
 [loop]for(uint i=0;i<most;i++){float3 c=arrives(lights[i],p,n)*(lights[i].extra>.5?.5:1);float w=dot(c,Y);if(w<=1e-5)continue;if(w>w1){s+=c2;c2=c1;w2=w1;a2=a1;c1=c;w1=w;a1=i;}else if(w>w2){s+=c2;c2=c;w2=w;a2=i;}else s+=c;}
 s*=.3;[loop]for(int k=0;k<2;k++){int a=k?a2:a1;if(a<0)continue;float3 o=p+n*.03,to=lights[a].p-o;float q=length(to);if(!blocked(o,to/q,.02,max(.03,q-lights[a].size-.25)))s+=k?c2:c1;}return s;}
// What a mirror shows in a direction.
float3 glance(float3 o,float3 d){
 Met M;if(!strike(o,d,260,.0012,M))return above(d);const float t=M.way;const uint g=M.glow;
 float3 h=o+d*t;float4 c=mul(float4(h,1),viewProj);
 if(c.w>nearZ){float2 uv=c.xy/c.w*float2(.5,-.5)+.5;if(all(uv>.002)&&all(uv<.998)){int2 w=uv*size;float e=distance_[w];if(abs(e-c.w)<.06+.012*c.w){
   // Nine places round it, weighed as the eye does: a bent door squeezes a whole street into a hand's width, and one white pixel of it must not stand there alone.
   float3 s=0;float n_=0;const float r_=clamp(.0035*size.y*min(1,6/c.w),1.5,5);[unroll]for(int i=0;i<9;i++){float si,co;sincos(i*2.3999632,si,co);const int2 k=clamp(w+int2(round(float2(co,si)*r_*sqrt(i/8.))),0,int2(size)-1);if(abs(distance_[k]-e)>.05+.05*e)continue;const float3 x=lin(colour[k].rgb);const float v=1/(1+5*dot(x,Y));s+=x*v;n_+=v;}
   s/=max(n_,1e-3);return g?max(s,min(unpackGlow(g),3)):s;}}}
 if(g&&!(g>>23))return min(unpackGlow(g),3);      // a whole sign. Small lamps share one mesh with dark ones: lacquer() lights them itself
 const float3 n=M.n,paint=M.paint;
 float3 l=sky(n)*.85+lampsAt(h,n);float k=dot(n,sun);if(k>0&&dot(sunC,1)>1e-4&&!blocked(h+n*.03,sun,.02,300))l+=sunC*sunTint*(k*clouded(h));
 float3 r=paint*l*E;return r*min(1,.7/max(dot(r,Y),1e-3));
}
// The direction of a pixel of paint. The game packs it: 8 bits each and 3, 3 and 2 bits more in the fourth place.
float3 packed(int2 p){int4 v=int4(round(normalIn[p]*255));return normalize((float3(v.xyz)+(float3(v.w>>5,(v.w>>2)&7,v.w&3)+.5)/float3(8,8,4))/128-1);}
int sort(int2 p){const int v=int(round(glossIn[p].w*255));return abs(v-200)<=1?1:abs(v-176)<=1?2:abs(v-152)<=1?3:0;}
// How much of a pixel is this piece of the body: at an outline, a gap between two panels or a hard fold the game's own picture is smooth, and a program that runs for whole pixels would cut steps into it.
float whole(int2 p,int kind,float z,float3 n){
 float s=0,w=0;int2 m=int2(size)-1;[unroll]for(int j=-1;j<=1;j++)[unroll]for(int i=-1;i<=1;i++){if(!i&&!j)continue;const float k=i&&j?.5:1;int2 q=clamp(p+int2(i,j),0,m);w+=k;if(sort(q)!=kind||abs(distance_[q]-z)>.02+.006*z)continue;
  const float3 o=kind==1?packed(q):normalize(normalIn[q].xyz*2-1+1e-4);s+=k*smoothstep(.80,.96,dot(o,n));}
 return smoothstep(.35,.98,s/w);}
// The game keeps directions in steps of a thousandth. On an almost flat bonnet one step is several pixels wide, and the edge of a roof in the mirror would fray along it:
// so the direction is the mean of a small disc of the same panel, about three centimetres, and runs on between the steps.
float3 turned(int2 p,int kind,float z){
 const int2 m=int2(size)-1;const float3 c=kind==1?packed(p):normalize(normalIn[p].xyz*2-1+1e-4);float3 s=c;const float r=clamp(.030*size.y/(2*length(rayY)*max(z,.3)),1.5,14);
 [unroll]for(int i=1;i<=24;i++){float a,b;sincos(i*2.3999632,a,b);const float u=sqrt(i/24.);const int2 q=clamp(p+int2(round(float2(b,a)*r*u)),0,m);if(sort(q)!=kind||abs(distance_[q]-z)>.02+.006*z)continue;
  const float3 n=kind==1?packed(q):normalize(normalIn[q].xyz*2-1+1e-4);s+=n*smoothstep(.9965,.9990,dot(n,c))*(1-.6*u*u);}
 return normalize(s);}
float3 hash3(int3 p){uint a=mixup(uint(p.x)*1597334677u^uint(p.y)*3812015801u^uint(p.z)*2798796415u);uint b=mixup(a+77u),c=mixup(b+191u);return float3(a>>8,b>>8,c>>8)*(1/16777216.);}
// Flakes: cells of the paint, each with a mirror of its own, tilted a little. q: where on the car. Gives how bright they flash for a light halfway at h (in the room of the car).
float flash(float3 q,float3 n,float3 h,float s){
 float3 r=hash3(int3(floor(q/s)));float a=6.2831853*r.x,t=.30*sqrt(-log(max(r.y,1e-3)));float3 u=normalize(cross(n,abs(n.z)>.9?float3(1,0,0):float3(0,0,1))),v=cross(n,u);
 float3 f=normalize(n+(u*cos(a)+v*sin(a))*t);return smoothstep(.9925,.9995,dot(f,h))*(.5+r.z);}
float3 lacquer(float3 c,int2 p,int kind){
 float z=distance_[p];float3 at=place(p),v=normalize(eye-at),flat_=face(p,at,z),n=turned(p,kind,z);if(dot(n,flat_)<.2)n=flat_;
 float away=length(at-eye),foot=away*length(rayY)*2/size.y;
 // Where on the car this is: a short ray asks the car itself, so what lies in the paint drives along with it.
 float3 on=0;float3x3 in_=float3x3(1,0,0,0,1,0,0,0,1);bool known=false;
 {RayDesc r={at+v*.12,0,-v,.3};RayQuery<RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> k;k.TraceRayInline(world,0,255,r);k.Proceed();
  if(k.CommittedStatus()==COMMITTED_TRIANGLE_HIT){on=k.CommittedObjectRayOrigin()+k.CommittedObjectRayDirection()*k.CommittedRayT();in_=(float3x3)k.CommittedWorldToObject3x4();known=true;}}
 float3 own=lin(paintIn[p].rgb);float shone=glossIn[p].y,clean=saturate(.25+shone*3);
 // Orange peel, only from so near that a wave of it is several pixels wide: from further off it would be noise in the mirror.
 if(known&&kind==1){float w=saturate(.0011/foot-.35);if(w>.02){float3 q=on/.007;float e=.5,a=knoll(q.xy+q.z*1.7),b=knoll(q.yz+q.x*1.3);float3 g=float3(knoll(q.xy+float2(e,0)+q.z*1.7)-a,knoll(q.xy+float2(0,e)+q.z*1.7)-a,knoll(q.yz+float2(0,e)+q.x*1.3)-b);n=normalize(n+mul(g,in_)*.0022*w);}}
 float nv=max(dot(n,v),.03);float3 d=reflect(-v,n);float down=dot(d,flat_);if(down<.02)d=normalize(d+flat_*(.02-down));
 float3 o=at+flat_*(.012+.0006*away),mirror=0;
 // Where the body bends, one pixel sees a wide piece of the city: four looks into it, spread over the pixel. On a flat door one is enough.
 {int2 m=int2(size)-1,x0=max(p-int2(1,0),0),x1=min(p+int2(1,0),m),y0=max(p-int2(0,1),0),y1=min(p+int2(0,1),m);float3 bx=0,by=0;
  #define WAY(q) (kind==1?packed(q):normalize(normalIn[q].xyz*2-1+1e-4))
  if(sort(x0)==kind&&sort(x1)==kind)bx=(WAY(x1)-WAY(x0))*.5;if(sort(y0)==kind&&sort(y1)==kind)by=(WAY(y1)-WAY(y0))*.5;bx=clamp(bx,-.2,.2);by=clamp(by,-.2,.2);
  float bend=dot(bx,bx)+dot(by,by);const uint N=bend>4e-6||kind==2?4:1;static const float2 at4[4]={float2(-.125,-.375),float2(.375,-.125),float2(-.375,.125),float2(.125,.375)};
  [loop]for(uint i=0;i<N;i++){float2 k=N>1?at4[i]:0;float3 nn=normalize(n+bx*k.x+by*k.y+(kind==2?cross(n,at4[i].xyx)*.16:0)),e=reflect(-v,nn);float w=dot(e,flat_);if(w<.02)e=normalize(e+flat_*(.02-w));float3 g=min(glance(o,e),2.5);mirror+=g/(1+dot(g,Y));}mirror/=N;mirror/=max(1-dot(mirror,Y),.25);      // averaged as the eye sees it: one lamp caught by one of the four looks makes no white dot
  mirror*=1+1.6*smoothstep(.10,.55,dot(mirror,Y));}      // the picture ends at white, a bright sky does not: what is bright in the mirror is brighter than the screen can show
 // How much of the open sky this place sees, from the light the game gives it.
 float open_=dot(own*sky(n),Y)*E,free_=open_>1e-4?smoothstep(.12,.9,dot(c,Y)/open_):1;
 float solid=kind==1?max(smoothstep(.55,.8,min(own.r,min(own.g,own.b))),smoothstep(.35,.6,own.r-own.b)*smoothstep(.45,.6,own.g/max(own.r,.02))):0;      // white and taxi yellow are plain colours, no metal in them
 float metal=kind==1?lerp(.55,.08,solid):kind==2?.85:1;
 float3 tone=kind==1?max(own,.004):kind==2?lerp(own,.62,.55):float3(.55,.556,.554);
 float rough=kind==1?.34:kind==2?.22:.05;
 // The flakes: a wide, tinted mirror of the sky and of every lamp.
 float3 wide=0,coat=0;float spark=0,cell=max(.0011,foot*1.6),level_=log2(cell/.0011);float s0=.0011*exp2(floor(level_)),near=saturate(.0045/foot);
 float3 no=normalize(mul(in_,n));
 if(kind<3){float3 up=lerp(n,d,.75);wide=sky(normalize(up))*(.35+.65*free_)*E*.9;}
 const float tight=kind==1?.045:kind==2?.09:.05;
 {float nl=dot(n,sun);if(nl>.01&&dot(sunC,1)>1e-4&&!blocked(o,sun,.02,400)){float3 h=normalize(sun+v),S=sunC*sunTint*E*nl*clouded(o);float nh=dot(n,h),vh=dot(v,h);
   wide+=S*ggx(nh,rough)*smith(nl,nv,rough)*2.2;coat+=S*min(ggx(nh,tight)*smith(nl,nv,tight),60)*(.04+.96*pow(1-vh,5));
   if(near>.03&&known&&kind==1){float3 ho=normalize(mul(in_,h));spark+=lerp(flash(on,no,ho,s0),flash(on,no,ho,s0*2),frac(level_))*nl*dot(S,Y)/max(nl,.05);}}}
 [loop]for(uint i=0;i<min(count,256u);i++){Light l=lights[i];float3 to=l.p-at;float q=dot(to,to);if(q>l.range*l.range)continue;float3 L=to/sqrt(max(q,1e-4));float nl=dot(n,L);if(nl<.01)continue;
  float3 S=arrives(l,at,L)*E*nl;if(dot(S,Y)<2e-4)continue;float3 h=normalize(L+v);float nh=dot(n,h);wide+=S*ggx(nh,rough)*smith(nl,nv,rough)*1.6;
  if(l.extra<.5){float a=saturate(tight+l.size/sqrt(max(q,.1))*.5),k=min(ggx(nh,a)*smith(nl,nv,a),40)*(.04+.96*pow(1-dot(v,h),5));if(dot(S,Y)*k>.004&&!blocked(o,L,.02,max(.03,sqrt(q)-l.size-.25)))coat+=S*k;}
  if(near>.2&&known&&kind==1){float3 ho=normalize(mul(in_,h));spark+=flash(on,no,ho,s0)*dot(S,Y);}}
 float F=.06+.94*pow(1-nv,5);F=lerp(F*.35,F,clean);
 float3 col;
 if(kind==3){float3 f=tone+(1-tone)*pow(1-nv,5);col=(mirror*f+coat*12*tone)*lerp(.5,1,clean)+c*.12;}
 else{
  float flop=lerp(1,.62+.5*nv,metal);      // flat flakes: the colour is fullest from the front
  float3 body=c*(1-metal*.52)*flop+tone*wide*metal*lerp(.5,1,clean);
  body+=(tone*.5+.5*dot(tone,Y)+.05)*min(spark,1.5)*near*metal*1.3*clean;
  if(kind==2)body+=mirror*tone*.35;
  col=body*(1-F)+mirror*F+coat*clean;}
 return lerp(c,col,whole(p,kind,z,kind==1?packed(p):normalize(normalIn[p].xyz*2-1+1e-4)));
}
