#pragma once
#include "SnowCloth.h"
// Where a snowball hit a wall, a door or a window: a flat burst of snow with a thick middle and thrown-out arms, three shared shapes. Those on
// a car keep to the car (its exact pose from LivePose), a wiper takes them off, an open door or a missing pane hides them. They slide down a
// little and go in half a minute to a minute and a half. On people the splat is part of the snow on their clothes (SnowCloth.h).
namespace Splat {
struct One{P p,n;float size=0,born=0,life=0;int car=0,shape=0;};
static One list[40];static UINT next=0;static std::mutex lock;static Coat::Car shapes[3];static bool cast=false,castRx=false;static int hits=0,wiped=0,drawn=0;
static void put(P p,P n,float size,int car,float life){std::lock_guard<std::mutex> l(lock);One& o=list[next++%40];o={p,n.unit(),size,-1,life,car,int(next%3)};hits++;}
static UINT whole=0;
// FusionFix draws them with the snow on people (People.h raster), in its material: noted here, drawn there. Ray tracing gets them as car snow.
struct Note{int shape;P at,x,y,n;};static std::vector<Note> notes;static Cloth::Mesh_ cast3[3];static constexpr float WIDTH=.27f,THICK=.031f;
static void convert(int s){
 Cloth::Mesh_& m=cast3[s];m.v.clear();m.t.assign(Coat::faces.begin(),Coat::faces.begin()+whole);const float sx=s*17.3f+4,sy=s*9.1f+31;
 for(auto& o:Coat::verts){const float c=(o.c>>24)/255.f,phi=c>=.5f?(c-.5f)*1.333f:(sqrtf(2*c)-1)/.95f,x=o.p.x,y=o.p.y,n2=Snow::noise(x*19+sy,y*19+sx)-.5f,n3=Snow::noise(x*41+sx,y*41-sy)-.5f;Cloth::Vert v={};v.p={x*WIDTH,y*WIDTH,o.p.z*THICK};v.n[0]=short(o.n.x*32767);v.n[1]=short(o.n.y*32767);v.n[2]=short(o.n.z*32767);v.n[3]=32767;
  auto b=[](float q){return DWORD(sat(q)*255);};v.c=(b(Cloth::EDGE+Cloth::SPAN*phi)<<24)|(b(o.p.z*THICK*33.3f)<<16)|(b(c>=.5f?1.f:.95f*powf(2*c,.8f))<<8)|b(.5f+.9f*n2+.6f*n3);m.v.push_back(v);}
 const size_t all=Coat::faces.size();                         // the dust, without the cells the solid part has drawn already
 for(size_t i=whole;i+2<all;i+=3){const UINT a=Coat::faces[i],b=Coat::faces[i+1],c=Coat::faces[i+2];const DWORD most=std::max(Coat::verts[a].c>>24,std::max(Coat::verts[b].c>>24,Coat::verts[c].c>>24));if(most<128){m.t.push_back(a);m.t.push_back(b);m.t.push_back(c);}}
}
// Where the solid part meets the dust both are drawn, or a thin line stays open.
static void mold(int s){                                      // a square of cells: a thick broken lump, thinning out into dust, and loose crumbs round it, more of them below
 constexpr int N=84;const float sx=s*17.3f+4,sy=s*9.1f+31;Coat::verts.clear();Coat::faces.clear();static float cover[(N+1)*(N+1)];std::vector<UINT> dust;
 for(int j=0;j<=N;j++)for(int i=0;i<=N;i++){
  const float x=float(i)/N-.5f,y=float(j)/N-.5f,ys=y<0?y*.82f:y,d=sqrtf(x*x+ys*ys),w=atan2f(ys,x),ray=Snow::noise(cosf(w)*2.1f+sx,sinf(w)*2.1f+sy)-.5f,n1=Snow::noise(x*8+sx,y*8+sy)-.5f,n2=Snow::noise(x*19+sy,y*19+sx)-.5f,n3=Snow::noise(x*41+sx,y*41-sy)-.5f,n4=Snow::noise(x*83-sy,y*83+sx)-.5f;
  const float R=.215f*(1+.80f*ray),rim=(.47f-std::max(fabsf(x),fabsf(y)))*9,phi=std::min(rim,1-d/R+.42f*n1+.36f*n2+.30f*n3+.20f*n4);
  const float c=phi>0?.5f+.5f*sat(phi*1.5f):.5f*sat(1+phi*.95f)*sat(1+phi*.95f),e=sat(phi*1.15f),mound=(.35f*sqrtf(e)+.65f*e*e*(3-2*e))*(.92f+.20f*n2+.13f*n3+.08f*n4+.46f*n1);cover[i+j*(N+1)]=c;
  Coat::Out o;o.p={x,y,std::max(0.f,mound)};o.n={0,0,0};o.c=col(.885f,0,0,c);o.u=y*.31f;o.v=x*.31f;Coat::verts.push_back(o);}
 for(int j=0;j<N;j++)for(int i=0;i<N;i++){const UINT a=j*(N+1)+i,b=a+1,c=a+N+1,e=c+1;const float most=std::max(std::max(cover[a],cover[b]),std::max(cover[c],cover[e]));const float least=std::min(std::min(cover[a],cover[b]),std::min(cover[c],cover[e]));if(most<.03f)continue;if(most>=.5f)for(UINT k:{a,b,e,a,e,c})Coat::faces.push_back(k);if(least<.5f)for(UINT k:{a,b,e,a,e,c})dust.push_back(k);}
 // the normals of the shape as it will stand: some 27 cm wide and 3 cm thick
 auto normals=[&](const std::vector<UINT>& q){for(size_t t=0;t<q.size();t+=3){auto &a=Coat::verts[q[t]],&b=Coat::verts[q[t+1]],&c=Coat::verts[q[t+2]];P w=(b.p-a.p).cross(c.p-a.p);w.x*=THICK/WIDTH;w.y*=THICK/WIDTH;a.n=a.n+w;b.n=b.n+w;c.n=c.n+w;}};normals(Coat::faces);normals(dust);
 for(auto& o:Coat::verts)o.n=(o.n+P{0,0,1e-6f}).unit();
 const Cloth::Ball_& ball=Cloth::ball();
 for(int k=0;k<96;k++){const float h1=hash(k*31+s*977+5),h2=hash(k*57+s*331+9),h3=hash(k*13+s*71+2),A=h1*6.2832f,far_=.17f+.27f*h2*h2,down=k%3==0?.16f*h3:0;const P c={cosf(A)*far_*.9f,sinf(A)*far_*.85f-down,0};if(fabsf(c.x)>.46f||fabsf(c.y)>.49f)continue;
  const float r=.0014f+.0062f*h3*h3*h3*h3;const bool fine=r>.0036f;const UINT first=UINT(Coat::verts.size());
  for(int q=0;q<(fine?42:12);q++){const P d=ball.p[q];const float bump=1+1.15f*(Snow::noise(d.x*1.5f+k*3.1f,d.y*1.5f+d.z*1.9f+s*7)-.5f)+.55f*(Snow::noise(d.x*3.4f-k*1.7f,d.y*3.4f-d.z*3.1f+s*5)-.5f);const P o={d.x*r*bump*(1+.6f*(h2-.5f)),d.y*r*bump*(1+.6f*(h1-.5f)),d.z*r*bump*.7f+r*.30f};
   Coat::Out v;v.p={c.x+o.x/WIDTH,c.y+o.y/WIDTH,std::max(0.f,o.z/THICK)};v.n=(d*.8f+P{0,0,.35f}).unit();v.c=col(.885f,0,0,1);v.u=v.p.y*.31f;v.v=v.p.x*.31f;Coat::verts.push_back(v);}
  if(fine)for(int q=0;q<ball.m;q++)Coat::faces.push_back(first+ball.t[q]);else for(int q:Cloth::ico)Coat::faces.push_back(first+UINT(q));}
 whole=UINT(Coat::faces.size());Coat::faces.insert(Coat::faces.end(),dust.begin(),dust.end());
}
static void ready(IDirect3DDevice9* d,bool rx){if(cast&&castRx==rx)return;cast=true;castRx=rx;for(int s=0;s<3;s++){mold(s);if(!rx){convert(s);continue;}Coat::faces.resize(whole);Coat::drop(shapes[s]);Coat::upload(d,shapes[s],rx);}}
static void lose(){bool any=false;for(auto& c:shapes)any|=Coat::lose(c);if(any)cast=false;}
static void show(IDirect3DDevice9* d,bool rx,One& o,P at,P n,P up){
 const float age=f.time-o.born,go=sat((age/o.life-.72f)/.28f),size=o.size*(1-.75f*go*go);if(size<.03f)return;ready(d,rx);
 P y=up-n*up.dot(n);if(y.dot(y)<.01f)y=P{0,1,0}-n*n.y;y=y.unit();const P x=y.cross(n);at=at+n*.0045f-y*(.05f*go+.0006f*age);                 // it creeps down
 if(!rx){if(notes.size()<60)notes.push_back({o.shape,at,x*(size/WIDTH),y*(size*(1+.25f*go)/WIDTH),n*(std::min(.034f,.12f*size)/THICK)});drawn++;return;}
 Coat::queue.push_back({&shapes[o.shape],at,x*size,y*(size*(1+.25f*go)),n*std::min(.034f,.12f*size),o.car==0});drawn++;
}
// one car, from the loop over the cars: handle, model, which panes and doors are open, its pose
static void onCar(IDirect3DDevice9* d,int id,UINT model,int open,P p,P a,P b,P z,bool rx){
 static std::vector<int> any;std::lock_guard<std::mutex> l(lock);
 for(auto& o:list){if(o.car!=id||o.life<=0)continue;if(o.born<0)o.born=f.time;if(f.time-o.born>o.life||f.time<o.born){o.life=0;continue;}
  if(fabsf(o.n.x)>.7f&&(open>>(o.p.y>0?(o.p.x>0?3:2):(o.p.x>0?5:4))&1))continue;
  if(o.n.y>.2f&&o.p.y>0){auto s=Wipers::states.find(id);auto k=Wipers::kinds.find(model);if(s!=Wipers::states.end()&&k!=Wipers::kinds.end()&&s->second.on&&Wipers::field(&k->second,o.p,Wipers::place(s->second.t)*Wipers::reach(s->second))<-.02f){o.life=0;wiped++;continue;}}
  show(d,rx,o,p+a*o.p.x+b*o.p.y+z*o.p.z,(a*o.n.x+b*o.n.y+z*o.n.z).unit(),z);}
}
static void still(IDirect3DDevice9* d,bool rx){
 std::lock_guard<std::mutex> l(lock);for(auto& o:list){if(o.car||o.life<=0)continue;if(o.born<0)o.born=f.time;if(f.time-o.born>o.life||f.time<o.born){o.life=0;continue;}const P v=o.p-f.cam;if(v.dot(v)<55*55.f)show(d,rx,o,o.p,o.n,{0,0,1});}
}
static void report(){if(hits)Log("snowball splats: %d hits, %d wiped off, %d drawn",hits,wiped,drawn);hits=wiped=drawn=0;}
}
