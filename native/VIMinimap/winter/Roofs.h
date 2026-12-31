// Snow on roofs with a shape of its own (ORDER 22): drifts behind parapets, stair houses and tanks, scoured strips on the side the wind comes from, low waves
// across the flat parts, no roof like its neighbour. How deep it lies was worked out beforehand from the tops of all houses (tools/winter/caps/roofs.py):
// VIWinter\roofsnow.bin, one byte for each square metre, read a section at a time. Here it becomes a skin on the grid of the world's metres, so sections and
// triangles meet at the same points, with a rounded, uneven lip at the free edges. Without the file everything is as it was (crust()).
namespace Roofs {
using namespace Frost::Snow::Roofs;     // the table itself: RoofTable.h
static int skins=0;
struct Pt{P p;int e;};                                     // e: which edge of the face starts here (0..2), 3 = a line of the grid
static int clip(const Pt* a,int n,Pt* o,int axis,float line,bool above){
 int m=0;for(int i=0;i<n;i++){const Pt &s=a[i],&t=a[(i+1)%n];const float ds=((axis?s.p.y:s.p.x)-line)*(above?1:-1),dt=((axis?t.p.y:t.p.x)-line)*(above?1:-1);
  if(ds>=0)o[m++]=s;if((ds>0&&dt<0)||(ds<0&&dt>0)){P q=s.p+(t.p-s.p)*(ds/(ds-dt));(axis?q.y:q.x)=line;o[m++]={q,ds>0?3:s.e};}}
 return m;
}
static DWORD tint(unsigned off){DWORD c=0xffffffffu;return c^(off<<24);}     // bit 0 bare, bit 1 outermost rim, bit 2 may face down
// The table on a grid of g metres, straight in between: whoever cuts a roof up, and however, gets one surface out of it.
static float even(float x,float y,float g){
 const float u=x/g,v=y/g,i=floorf(u+.001f),j=floorf(v+.001f),a=std::max(0.f,u-i),b=std::max(0.f,v-j);if(a<.002f&&b<.002f)return at(x,y);
 const float q[4]={at(i*g,j*g),a<.002f?0:at(i*g+g,j*g),b<.002f?0:at(i*g,j*g+g),a<.002f||b<.002f?0:at(i*g+g,j*g+g)};if(q[0]<0||q[1]<0||q[2]<0||q[3]<0)return at(x,y);
 return (q[0]*(1-a)+q[1]*a)*(1-b)+(q[2]*(1-a)+q[3]*a)*b;
}
static void seam(Mesh& b,P a,P c,P e,P origin,bool rx);static bool beside(P p);
// Over streets the table is empty even where a roof hangs out over them: such a corner has the ground's even layer, and so have the pieces beside it.
static bool roofs(float x,float y,float z){return tile(int(floorf(x/16)),int(floorf(y/16)),z)!=nullptr;}
static bool skin(Mesh& b,P a,P c,P e,P origin,unsigned mask,bool fine,bool rx){
 if(!data)return false;const P w=(c-a).cross(e-a);const float up=w.z/std::max(1e-6f,w.len());if(up<.56f)return false;
 const float mx=origin.x+(a.x+c.x+e.x)/3,my=origin.y+(a.y+c.y+e.y)/3;const float mz=origin.z+(a.z+c.z+e.z)/3;if(!tile(int(floorf(origin.x/16)),int(floorf(origin.y/16)))||(at(mx,my)<0&&!(fine&&up>.94f&&beside({mx,my,mz}))))return false;
 if(Snow::Land::gone(mx,my,mz))return true;
 {float g,h;if(Snow::Land::peek(mx,my,g,h)&&fabsf(g-mz)<.5f){if(!fine||up<.94f||fabsf(g-mz)>.12f||!roofs(mx,my,mz))return false;seam(b,a,c,e,origin,rx);return true;}}                 // a road runs beside it (free pieces of a bridge deck): the same even layer as there, no step
 const P v[3]={a,c,e};const float g=fine?.5f:2.f;float x0=1e9f,x1=-1e9f,y0=1e9f,y1=-1e9f;for(auto& q:v){x0=std::min(x0,q.x);x1=std::max(x1,q.x);y0=std::min(y0,q.y);y1=std::max(y1,q.y);}
 // the section's corner lies on whole metres of the world, so its own numbers will do for the grid
 auto deep_=[&](P p){float d=even(origin.x+p.x,origin.y+p.y,g);if(d<0)d=.09f;return d*deep;};
 auto top=[&](P p,float d){const bool bare=d<.013f;return Vtx{{p.x,p.y,p.z+(bare&&rx?-.012f:std::max(.004f,d))},tint(bare&&!rx?1:0),0,0};};
 const int i0=int(floorf(x0/g)),i1=int(ceilf(x1/g)),j0=int(floorf(y0/g)),j1=int(ceilf(y1/g));if((i1-i0)*(j1-j0)>(fine?4800:1200))return false;skins++;
 const Pt whole[3]={{v[0],0},{v[1],1},{v[2],2}};
 for(int i=i0;i<i1;i++){
  Pt s1[12],col_[12];int n=clip(whole,3,s1,0,i*g,true);n=clip(s1,n,col_,0,(i+1)*g,false);if(n<3)continue;
  for(int j=j0;j<j1;j++){
   Pt s2[14],q[14];int k=clip(col_,n,s2,1,j*g,true);k=clip(s2,k,q,1,(j+1)*g,false);if(k<3)continue;
   Vtx t[14];float d[14];for(int h=0;h<k;h++){d[h]=deep_(q[h].p);t[h]=top(q[h].p,d[h]);}
   bool any=false;for(int h=0;h<k;h++)any|=d[h]>=.013f;if(!any)continue;                      // swept bare: the roof itself shows
   for(int h=1;h+1<k;h++)b.insert(b.end(),{t[0],t[h],t[h+1]});
   for(int h=0;h<k;h++){                                   // the lip where the roof ends in the open air
    const int o=q[h].e,h2=(h+1)%k;if(o>2||mask&(1u<<o)||mask&(16u<<o))continue;
    const P edge=q[h2].p-q[h].p;const float l=sqrtf(edge.x*edge.x+edge.y*edge.y);if(l<.02f)continue;const P whole_=v[(o+1)%3]-v[o],out=P{whole_.y,-whole_.x,0}.unit();
    // several short pieces, so it runs unevenly: creeping out here, broken off there
    const int parts=fine?std::max(1,int(l/.34f+.5f)):1;Vtx was[6];
    for(int s=0;s<=parts;s++){
     const float r=float(s)/parts;const P p=q[h].p+edge*r;const float x=origin.x+p.x,y=origin.y+p.y,run=(x*out.y-y*out.x),dd=d[h]+(d[h2]-d[h])*r;
     const float n1=Snow::noise(run*1.35f+out.x*9,p.z*.31f+run*.11f),n2=Snow::noise(run*3.7f+5,out.y*7+run*.23f);const float end_=std::min(sqrtf((p.x-v[o].x)*(p.x-v[o].x)+(p.y-v[o].y)*(p.y-v[o].y)),sqrtf((p.x-v[(o+1)%3].x)*(p.x-v[(o+1)%3].x)+(p.y-v[(o+1)%3].y)*(p.y-v[(o+1)%3].y)));
     const float lean=(.3f+.7f*Snow::smooth(end_*2.5f))*std::min(.11f,dd*(.10f+.75f*n1*n1+.16f*n2)),fall=dd*(.86f+.14f*n2);
     static const float px[5]={0,.42f,.78f,.98f,1.f},pz[5]={1.f,.93f,.70f,.38f,.10f};Vtx now_[6];
     for(int m=0;m<5;m++){const float z=m?fall*pz[m]:dd;now_[m]={{p.x+out.x*lean*px[m],p.y+out.y*lean*px[m],p.z+std::max(.004f,z)},tint(m?0:(dd<.013f&&!rx?1:0)),0,0};}
     now_[5]={{p.x+out.x*.006f,p.y+out.y*.006f,p.z+.001f},tint(2|4),0,0};if(dd<.013f)for(int m=1;m<6;m++)now_[m]=now_[0];
     if(s)for(int m=0;m<5;m++){Vtx A=was[m],B=was[m+1],C=now_[m],E=now_[m+1];if(m==4)for(Vtx* z:{&A,&B,&C,&E})z->c&=~(4u<<24);b.insert(b.end(),{A,B,C,C,B,E});}
     for(int m=0;m<6;m++)was[m]=now_[m];
    }
   }
  }
 }
 return true;
}
// The ground's own sheet lies on many roofs too (faces with bit 7: only one of the two is drawn). It goes from half metre to half metre of the survey and ends up
// to that much before the first face that is ours: a dark band with a row of teeth along the parapets (tower -221 601, Snow1550 s99). So of a face that is the
// ground's, the quarter metres next to its sheet on which it lays nothing are filled from here, at the same height.
static int filled=0;static thread_local bool late=false;      // late: a piece of the survey was still on the disk, the section is laid again
static int square(int i,int j,float z,float near_=.35f){                  // of the survey, half a metre: 2 the ground's snow lies on all of it, 1 not on all, 0 not in memory. Holds the gate
 using namespace Snow::Land;if(i<0||j<0)return 0;const int id=cell(i>>4,j>>4);const Tile* t=find(id);if(!t){if(id<0||!where[id])return 1;late=true;return 0;}const int k=(i&15)+17*(j&15);
 if(const Fine* f=t->fit.at(i&15,j&15)){for(int e=0;e<25;e++)if(f->h[e]<=-128||fabsf(t->z+.01f*(f->base+f->h[e])-z)>near_)return 1;return 2;}
 for(int e:{0,1,17,18}){const unsigned c=t->q[k+e];if(!(c&15)||fabsf(t->z+.01f*(c>>4)-z)>near_)return 1;}return 2;
}
// Where the survey's squares ended, tools/winter/fitLedges.py cut the roof into slivers. Alone they are narrow and were taken for a ledge: a hand of snow that runs
// out to nothing, triangle by triangle, between two sheets of thirty centimetres. Beside the ground's sheet and level with it they are a part of the roof.
static bool beside(P p){
 if(!data||!Snow::Land::file||!roofs(p.x,p.y,p.z))return false;const int i=int(floorf((p.x+2319.75f)*2)),j=int(floorf((p.y+1199.75f)*2));std::lock_guard<std::mutex> lock(Snow::Land::gate);
 for(int b=-2;b<=2;b++)for(int a=-2;a<=2;a++)if(square(i+a,j+b,p.z,.12f)==2)return true;return false;
}
static void seam(Mesh& b,P a,P c,P e,P origin,bool rx){
 if(!data||!Snow::Land::file)return;const P w=(c-a).cross(e-a);if(w.z<.94f*w.len()||!roofs(origin.x+(a.x+c.x+e.x)/3,origin.y+(a.y+c.y+e.y)/3,origin.z+(a.z+c.z+e.z)/3))return;
 const P v[3]={a,c,e};float x0=1e9f,x1=-1e9f,y0=1e9f,y1=-1e9f;for(auto& q:v){x0=std::min(x0,q.x);x1=std::max(x1,q.x);y0=std::min(y0,q.y);y1=std::max(y1,q.y);}
 const int i0=int(floorf(x0*2-.5f)),i1=int(ceilf(x1*2-.5f)),j0=int(floorf(y0*2-.5f)),j1=int(ceilf(y1*2-.5f)),W=i1-i0+6,H=j1-j0+6;if(i1<=i0||j1<=j0||W*H>5600)return;
 const int I=int(floorf((origin.x+2319.75f)*2+.25f))+1,J=int(floorf((origin.y+1199.75f)*2+.25f))+1;      // the survey's lines lie a quarter of a metre beside ours
 auto tall=[&](float x,float y){return v[0].z-((x-v[0].x)*w.x+(y-v[0].y)*w.y)/w.z;};const Pt whole[3]={{v[0],3},{v[1],3},{v[2],3}};
 // S: the half metres with three more all round. Q: the quarters, 1 = the sheet lies there, 2 = it does not although it is near
 static thread_local std::vector<BYTE> S,Q;S.assign(W*H,0);Q.assign(4*W*H,0);auto lies=[&](int i,int j)->BYTE&{return S[i-i0+3+(j-j0+3)*W];};bool some=false,none=false;
 {std::lock_guard<std::mutex> lock(Snow::Land::gate);
  for(int j=j0-3;j<j1+3;j++)for(int i=i0-3;i<i1+3;i++){const BYTE q=lies(i,j)=BYTE(square(I+i,J+j,origin.z+tall(i*.5f+.5f,j*.5f+.5f)));some|=q==2;none|=q==1;}
  if(!some||!none)return;
  for(int j=j0-1;j<j1+1;j++)for(int i=i0-1;i<i1+1;i++){bool near9=false,edge=false;for(int q=-2;q<=2;q++)for(int p=-2;p<=2;p++){const BYTE k=lies(i+p,j+q);near9|=k==2;edge|=k==1&&abs(p)<2&&abs(q)<2;}if(!near9||!edge||!lies(i,j))continue;
   for(int k=0;k<4;k++){const float x=i*.5f+.375f+.25f*(k&1),y=j*.5f+.375f+.25f*(k>>1);float g=0,h=0;Q[2*(i-i0+3)+(k&1)+(2*(j-j0+3)+(k>>1))*2*W]=Snow::Land::read(origin.x+x,origin.y+y,g,h,Snow::Land::find)&&h>.30f&&fabsf(g-origin.z-tall(x,y))<.35f?1:2;}}}
 auto open=[&](int p,int q){return Q[p+q*2*W]==2;};
 for(int J2=3;J2<H-3;J2++)for(int I2=3;I2<W-3;I2++){const int p0=2*I2,q0=2*J2;const BYTE k4[4]={Q[p0+q0*2*W],Q[p0+1+q0*2*W],Q[p0+(q0+1)*2*W],Q[p0+1+(q0+1)*2*W]};if(!(k4[0]|k4[1]|k4[2]|k4[3]))continue;
  const float X=(i0-3+I2)*.5f+.25f,Y=(j0-3+J2)*.5f+.25f;
  auto piece=[&](float x,float y,float g,const float* sink){
   Pt q[18],r[18];int m=clip(whole,3,q,0,x,true);m=clip(q,m,r,0,x+g,false);m=clip(r,m,q,1,y,true);m=clip(q,m,r,1,y+g,false);if(m<3)return;Vtx t[18];bool any=false;
   for(int h=0;h<m;h++){const P p=r[h].p;float d=even(origin.x+p.x,origin.y+p.y,.5f);d=(d<0?.09f:d)*deep;if(sink){const float fx=(p.x-x)/g,fy=(p.y-y)/g;d-=(sink[0]*(1-fx)+sink[1]*fx)*(1-fy)+(sink[2]*(1-fx)+sink[3]*fx)*fy;}
    const bool bare=d<.013f;any|=!bare;t[h]=Vtx{{p.x,p.y,p.z+(bare&&rx?-.012f:std::max(.004f,d))},tint(bare&&!rx?1:0),0,0};}
   if(!any)return;filled++;for(int h=1;h+1<m;h++)b.insert(b.end(),{t[0],t[h],t[h+1]});};

  for(int e=0;e<4;e++){const int i=p0+(e&1),j=q0+(e>>1);const float x=X+.25f*(e&1),y=Y+.25f*(e>>1);if(k4[e]==2){piece(x,y,.25f,nullptr);continue;}
   // a quarter under the end of the sheet goes with it, sinking away from the open side: no slit between the two, and no second layer
   const bool l=open(i-1,j),r=open(i+1,j),d=open(i,j-1),u=open(i,j+1);const float sink[4]={l||d||open(i-1,j-1)?0.f:.05f,r||d||open(i+1,j-1)?0.f:.05f,l||u||open(i-1,j+1)?0.f:.05f,r||u||open(i+1,j+1)?0.f:.05f};
   if(k4[e]==1&&sink[0]+sink[1]+sink[2]+sink[3]<.19f)piece(x,y,.25f,sink);}}
}
}
