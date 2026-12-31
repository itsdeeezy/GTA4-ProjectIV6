// RTX: what a corner room of the plan has besides its furniture: the walls with windows as one sees them from inside, what hangs in those windows, and the street behind them. Included by RoomsRtx.h, inside
// RealWindows::RoomsRx. The shapes are those of InnerWall.h, the choice of what hangs where is WindowRooms.h: the same as in the standard renderer.
// All in metres of the room: x from its middle, to the right as seen from the street, y into it, z up. The colour comes from inner_col.dds (tools/rooms/innerpaint.py), 16 shades of 8 paints; how much of each lamp
// falls on a point is in its colour, as on the curtains.
#pragma once
static const float PAINT[8][3]={{1,1,1},{1,.96f,.86f},{1,.92f,.74f},{1,.74f,.50f},{.84f,1,.86f},{.80f,.90f,1},{1,.62f,.55f},{.92f,.97f,1}};      // the same table as in innerpaint.py
static void paintOf(const float* c,float* uv){float best=9;for(int h=0;h<8;h++)for(int l=0;l<16;l++){float e=0;for(int k=0;k<3;k++){const float d=PAINT[h][k]*(l+1)/16-c[k];e+=d*d;}if(e<best){best=e;uv[0]=(l+.5f)/16;uv[1]=(h+.5f)/8;}}}
static DWORD shareOf(float day,float main,float small_,float tv){auto c=[](float x){return DWORD(std::min(1.f,std::max(0.f,x))*255+.5f);};return c(tv)<<24|c(day)<<16|c(main)<<8|c(small_);}
// how high the ceiling stands over the pieces of a planned room, and the steps in which their meshes are made
static int liftOf(float lift){return 2*int(ceilf(lift/(2*LIFT)-.02f));}
static float ceilingOf(const Rooms::Inside& in){float top=0;for(int i=0;i<in.n;i++)top=std::max(top,Rooms::rooms[in.piece[i].room].H+liftOf(in.piece[i].lift)*LIFT);return top;}
struct Shapes{std::vector<short> v;std::vector<WORD> i;Mesh::Geo g;};
static const Shapes& shapes(){static Shapes s;if(s.i.empty()){Mesh::Inner::Maker m;m.g=&s.g;Mesh::Inner::shapes(m);s.v.swap(m.v);s.i.swap(m.i);}return s;}
// a part of InnerWall.h, point by point: f(share of the opening x, millimetres beside it, y, share z, millimetres, tone)
template<class F> static void shape(int part,Vs& v,Is& i,F f){
 const Shapes& s=shapes();const auto& p=s.g.part[part];std::unordered_map<WORD,uint32_t> to;
 for(DWORD q=p.first;q<p.first+p.count;q++){const WORD a=s.i[q];auto e=to.emplace(a,uint32_t(v.size()));if(e.second){const short* w=&s.v[size_t(a)*6];const float n=16/32767.f;v.push_back(f(w[0]*n,w[4]*.001f,w[1]*n,w[2]*n,w[5]*.001f,w[3]/32767.f));}i.push_back(e.first->second);}
}
struct Room_{const Rooms::PlanRoom& r;float out[2],u[2],W;explicit Room_(const Rooms::PlanRoom& q):r(q){const double g=q.ang/32767.*3.14159265358979;out[0]=float(cos(g));out[1]=float(sin(g));u[0]=-out[1];u[1]=out[0];W=q.w*.01f;}
 void look(const Rooms::Hour& t,Rooms::Inside& in)const{const float a=W*.5f,b=std::min(1.f,r.d*.005f);const double eye[3]={r.x+u[0]*a-out[0]*b,r.y+u[1]*a-out[1]*b,r.z+1.6};Rooms::inside(r,t,eye,in);}      // the eye stands in the middle: every wall with windows is there
 V at(const Rooms::Panel& p,float x,float y,float z)const{const float ax=float(p.at[0]-r.x)+p.right[0]*x+p.in[0]*y,ay=float(p.at[1]-r.y)+p.right[1]*x+p.in[1]*y;V v={};v.position[0]=ax*u[0]+ay*u[1]-W*.5f;v.position[1]=-ax*out[0]-ay*out[1];v.position[2]=z;v.normal[0]=p.in[0]*u[0]+p.in[1]*u[1];v.normal[1]=-p.in[0]*out[0]-p.in[1]*out[1];return v;}};
// skirting, wall between the windows, casing, sill, sashes
static void innerWalls(const Rooms::PlanRoom& plan,Vs& v,Is& i){
 static Rooms::Inside in;const Room_ r(plan);r.look({12,0,false,0,1},in);if(!in.n)return;const float* own=Rooms::rooms[in.piece[0].room].wall;const bool home=plan.kind<=Homes::HOTEL;const float top=ceilingOf(in),H=plan.h*.01f;
 const float paint=home?.79f:.65f,trim[3]={paint,paint,paint};float wall[2],wood[2];paintOf(own,wall);paintOf(trim,wood);
 // A room of the catalogue may be wider than the planned one. Its own side wall then stands further out than the front wall reaches, and from a window in the side one looked past the end of the front wall into nothing: the front wall goes on behind the closed side.
 Rooms::Panel more[2];int nm=0;for(int n=0;n<in.np;n++){const Rooms::Panel& a=in.panel[n];if(a.window)continue;const V p=r.at(a,a.x0,0,0),q=r.at(a,a.x1,0,0);if(fabsf(p.position[1])>.01f||fabsf(q.position[1])>.01f)continue;
  for(int e=0;e<2;e++){const float x=(e?q:p).position[0];const bool right=x>0;if(fabsf(fabsf(x)-r.W*.5f)>.01f||(plan.flags&(right?Rooms::RIGHT_OPEN:Rooms::LEFT_OPEN))||nm==2)continue;Rooms::Panel b=a;b.z0=0;b.z1=H;if(e){b.x0=a.x1-.02f;b.x1=a.x1+15;}else{b.x1=a.x0+.02f;b.x0=a.x0-15;}more[nm++]=b;}}
 for(int n=0;n<in.np+nm;n++){const bool behind=n>=in.np;const Rooms::Panel& a=behind?more[n-in.np]:in.panel[n];const float z1=a.z1>H-.004f?top+.01f:a.z1;
  auto put=[&](int part,const float* uv,float day,bool soft){shape(part,v,i,[&](float ax,float ox,float y,float az,float oz,float tone){const float z=a.z0+(z1-a.z0)*az+oz;V q=r.at(a,a.x0+(a.x1-a.x0)*ax+ox,y,z);const float s=fabsf(tone)*(soft?.80f+.26f*std::min(1.f,std::max(0.f,z/2.8f)):1);
    q.texcoord[0]=uv[0];q.texcoord[1]=uv[1];q.color=shareOf((own[3]*.7f+day)*s,own[4]*s,own[5]*s,own[6]*s);return q;});};
  if(!a.window){put(Mesh::Inner::WALL,wall,0,true);if(a.z0<.01f&&!behind)put(Mesh::Inner::BASE,wood,0,false);continue;}
  put(!home?Mesh::Inner::OFFICE:a.x1-a.x0>1.5f*(a.z1-a.z0)?Mesh::Inner::WIDE:Mesh::Inner::SASH,wood,.10f,false);}
}
// the curtain, blind or shade of each of these windows, from behind: the far kind, its folds are in the picture
static void innerCloths(const Rooms::PlanRoom& plan,Vs& v,Is& i){
 static Rooms::Inside in;const Room_ r(plan);r.look({12,0,false,0,1},in);unsigned long long hung=0;
 for(int n=0;n<in.np;n++){const Rooms::Panel& a=in.panel[n];if(!a.window)continue;const int no=Rooms::planWindow[a.place].no&63,c=in.curtain>=0?in.curtain:Rooms::blindAt(in.blind,plan.seed,no);if(c<0||c>15||(hung>>no&1))continue;hung|=1ull<<no;
  const Rooms::Frame f=Rooms::frameOf(Rooms::place[a.place]);const float du=float((f.id[0]-f.c[0])*a.right[0]+(f.id[1]-f.c[1])*a.right[1]),dz=float(f.id[2]-f.c[2]),mx=(a.x0+a.x1)*.5f+du,mz=(a.z0+a.z1)*.5f+dz;float dye=0;if(c<3)dye=in.dye[0]>.9f?8.f:in.dye[0]>.5f?2.f:in.dye[0]<.25f?4.f:6.f;
  const Rooms::Dice d={(plan.seed+no*37)%1021};const float turn=d(5)>.5f?-1.f:1.f;const Cloth& o=far_[c];const uint32_t b=uint32_t(v.size());
  for(const VertF& s:o.v[0]){V q=r.at(a,mx+turn*s.p[0]/1.5f*f.allW,s.p[1],mz+(s.p[2]/1.7f-.5f)*f.allH);q.texcoord[0]=s.u[0]+dye;q.texcoord[1]=s.u[1];q.color=shareOf(1,.8f,.35f,.3f);v.push_back(q);}
  for(WORD k:o.i[0])i.push_back(b+k);}
}
// Sky, ground and the houses across the street, drawn together towards the wall so that they look right from 5 m inside: only 1.2 m deep, or they would stand in the rooms next door. half: half the wall, wider is of no use
static void street(float half,Vs& v,Is& i){
 for(int part:{int(Mesh::Inner::SKY),int(Mesh::Inner::STREET)}){const bool sky=part==Mesh::Inner::SKY;const float c[3]={sky?.94f:1,sky?.98f:.96f,sky?1.f:.90f},w[3]={1,.96f,.86f};float uv[2],lamp[2];paintOf(c,uv);paintOf(w,lamp);
  shape(part,v,i,[&](float ax,float ox,float y,float az,float oz,float tone){const float d=std::max(0.f,-y),s=(5.6f+.6f*d/15.8f)/(5+d);V q={};q.position[0]=std::min(half,std::max(-half,(4*ax+ox)*s));q.position[1]=-.6f-.6f*d/15.8f;q.position[2]=1.6f+(4*az+oz-2.6f)*s;q.normal[1]=1;
   const float* t=tone<0?lamp:uv;q.texcoord[0]=t[0];q.texcoord[1]=t[1];q.color=shareOf(fabsf(tone),tone<0?1.f:0.f,0,0);return q;});}
}
