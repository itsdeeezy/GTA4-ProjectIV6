// A wall with windows as one sees it from inside the room, through another window round the corner: skirting, casing, sill and sashes, and behind the glass the houses across the street. Included by RoomMesh.h.
// Everything is made here once, as a few hundred points; a call puts it round the opening it is given (R: x0 x1 z0 z1 in metres along the wall). A point is a share of the opening (0..1) and an amount in millimetres that never stretches;
// its fourth number is how light the surface is by its direction, below 0: a lamp behind it by night.
#pragma once
namespace Inner{
enum{PLAIN,WALL,BASE,SASH,WIDE,OFFICE,SKY,STREET,PARTS};
struct Maker{std::vector<short> v;std::vector<WORD> i;Geo* g;
 void point(float ax,float ox,float y,float az,float oz,float tone){auto c=[](float x){return short(floorf(std::min(1.f,std::max(-1.f,x))*32767+.5f));};const short q[6]={c(ax/16),c(y/16),c(az/16),c(tone),short(ox*1000),short(oz*1000)};v.insert(v.end(),q,q+6);}
 void quad(){const WORD n=WORD(v.size()/6-4);for(int k:{0,1,2,2,1,3})i.push_back(WORD(n+k));}
 // a bar: from (ax0,ox0) to (ax1,ox1) along the wall, y0 (towards the street) to y1 (into the room), az0.. up. The side towards the wall is left out
 void bar(float ax0,float ox0,float ax1,float ox1,float y0,float y1,float az0,float oz0,float az1,float oz1,float tone=1){
  const float X[2][2]={{ax0,ox0},{ax1,ox1}},Y[2]={y0,y1},Z[2][2]={{az0,oz0},{az1,oz1}};
  for(int k=0;k<4;k++)point(X[k&1][0],X[k&1][1],y1,Z[k>>1][0],Z[k>>1][1],.90f*tone);quad();
  for(int s=0;s<2;s++){for(int k=0;k<4;k++)point(X[s][0],X[s][1],Y[k&1],Z[k>>1][0],Z[k>>1][1],(s?.74f:.66f)*tone);quad();for(int k=0;k<4;k++)point(X[k&1][0],X[k&1][1],Y[k>>1],Z[s][0],Z[s][1],(s?1.f:.5f)*tone);quad();}}
 void face(float x0,float x1,float y,float z0,float z1,float t0,float t1){for(int k=0;k<4;k++)point(k&1?x1:x0,0,y,k>>1?z1:z0,0,k>>1?t1:t0);quad();}      // upright, in measures of four metres
 void part(int from){PartF p={DWORD(from),DWORD(i.size()-from),0,0,""};g->part.push_back(p);}};
static void shapes(Maker& m){m.g->part.clear();const float Y=.02f,OUT_=-.07f;int at=0;auto done=[&](){m.part(at);at=int(m.i.size());};
 auto wall=[&](){for(int k=0;k<4;k++)m.point(float(k&1),0,Y,float(k>>1),0,1);m.quad();done();};wall();wall();
 m.bar(0,0,1,0,Y,Y+.016f,0,0,0,.13f);m.bar(0,0,1,0,Y,Y+.010f,0,.13f,0,.15f);done();
 for(int wide=0;wide<2;wide++){
  for(int s=0;s<2;s++){const float a=float(s),q=s?1.f:-1.f;m.bar(a,s?-.018f:-.004f,a,s?.004f:.018f,OUT_,Y+.004f,0,0,1,0);                     // jambs, casing with its outer moulding
   m.bar(a,q*.085f,a,-q*.006f,Y,Y+.014f,0,0,1,.085f);m.bar(a,q*.088f,a,q*.062f,Y,Y+.024f,0,0,1,.088f);}
  m.bar(0,0,1,0,OUT_,Y+.004f,1,-.018f,1,.004f);m.bar(0,-.085f,1,.085f,Y,Y+.014f,1,-.006f,1,.085f);m.bar(0,-.088f,1,.088f,Y,Y+.024f,1,.062f,1,.088f);
  m.bar(0,-.115f,1,.115f,Y,Y+.050f,0,-.028f,0,0);m.bar(0,0,1,0,OUT_,Y+.002f,0,-.02f,0,.004f);m.bar(0,-.088f,1,.088f,Y,Y+.014f,0,-.105f,0,-.028f);       // sill and apron
  // the sashes: the lower one nearer to the room
  const float top=wide?1.f:.5f,a=wide?-.045f:-.014f;for(int s=0;s<2;s++){const float e=float(s),x0=s?-.060f:.018f,x1=s?-.018f:.060f;m.bar(e,x0,e,x1,-.045f,-.012f,0,0,top,wide?-.018f:.016f);if(!wide)m.bar(e,x0,e,x1,-.068f,-.044f,.5f,-.016f,1,-.018f);}
  m.bar(0,.018f,1,-.018f,-.045f,-.012f,0,0,0,.070f);m.bar(0,.018f,1,-.018f,-.045f,-.012f,top,a-.002f,top,wide?-.018f:.018f);if(!wide){m.bar(0,.018f,1,-.018f,-.068f,-.044f,.5f,-.018f,.5f,.014f);m.bar(0,.018f,1,-.018f,-.068f,-.044f,1,-.060f,1,-.018f);m.bar(.5f,-.022f,.5f,.022f,-.030f,-.006f,.5f,.018f,.5f,.030f,.6f);}      // meeting rails with the catch
  else m.bar(.5f,-.022f,.5f,.022f,-.045f,-.012f,0,.07f,1,-.045f);
  done();}
 // offices: an aluminium frame, plaster runs into the opening
 for(int s=0;s<2;s++){const float e=float(s);m.bar(e,s?0:-.003f,e,s?.003f:0,OUT_,Y,0,0,1,0,1.5f);m.bar(e,s?-.045f:0,e,s?0:.045f,-.06f,-.015f,0,0,1,0);}m.bar(0,0,1,0,OUT_,Y,1,0,1,.003f,1.5f);m.bar(0,.0f,1,.0f,-.06f,-.015f,1,-.045f,1,0);m.bar(0,0,1,0,-.06f,-.015f,0,0,0,.050f);m.bar(0,-.02f,1,.02f,OUT_,Y+.03f,0,-.025f,0,0,1.3f);done();
 // the sky and the ground: a box of 128 by 14 metres, open to the house
 {const float X=15.5f,D=-15.8f,Z=15.5f;auto row=[&](float z0,float z1,float t0,float t1){m.face(-X,X,D,z0,z1,t0,t1);for(float s:{-X,X}){for(int k=0;k<4;k++)m.point(s,0,k&1?-.1f:D,k>>1?z1:z0,0,k>>1?t1:t0);m.quad();}};row(-1,.6f,.62f,.70f);row(.6f,5,.70f,.90f);row(5,Z,.90f,1);
  for(int k=0;k<4;k++)m.point(k&1?X:-X,0,k>>1?-.1f:D,Z,0,1);m.quad();for(int k=0;k<4;k++)m.point(k&1?X:-X,0,k>>1?-.1f:D,0,0,k>>1?.42f:.55f);m.quad();done();}
 // the houses over there: storeys of 3.4 m, a cornice, windows with a light frame, some of them with somebody in
 {unsigned r=77031;auto dice=[&](){r=r*1103515245u+12345u;return float(r>>16&32767)/32768.f;};float x=-14;int no=0;while(x<13.6f){const float w=(6.4f+5.5f*dice())/4,y=-13.6f-.8f*dice(),t=.20f+.26f*dice();const int storeys=3+int(9*dice()*dice()+3*dice());const float h=(storeys*3.4f+1.2f)/4;
   m.face(x,x+w,y,0,h,t*.8f,t);for(float s:{x,x+w}){for(int k=0;k<4;k++)m.point(s,0,k&1?y:y-2,k>>1?h:0,0,t*.55f);m.quad();}
   m.face(x-.05f,x+w+.05f,y+.35f,h-.12f,h+.05f,t*1.25f,t*1.35f);for(int k=0;k<4;k++)m.point(k&1?x+w+.05f:x-.05f,0,k>>1?y+.35f:y-2,h+.05f,0,.95f);m.quad();                   // snow lies on the cornice
   m.face(x,x+w,y+.04f,.92f,.97f,t*1.3f,t*1.4f);const int n=std::max(2,int(w*4/2.3f));const float p=w/n;for(int f=0;f<storeys;f++)for(int c=0;c<n;c++){const float a=x+(c+.27f)*p,b=x+(c+.73f)*p,z=(f*3.4f+1.35f)/4,z1=z+.46f;const float d=dice();
     m.face(a-.028f,b+.028f,y+.03f,z-.028f,z1+.03f,t*1.45f,t*1.3f);if(d<.30f)m.face(a,b,y+.06f,z,z1,-.10f-.5f*d,-.16f-.5f*d);else m.face(a,b,y+.06f,z,z1,.07f,.13f);m.face(a-.03f,b+.03f,y+.12f,z-.05f,z-.02f,.75f,.85f);}      // and on the sills
   x+=w+((++no%3)?0:.6f+.8f*dice());}done();}
}
static bool make(IDirect3DDevice9* raw,Geo& g){Maker m;m.g=&g;shapes(m);
 g.nv=UINT(m.v.size()/6);g.H=2.8f;if(g.nv>65535)return false;void* o=nullptr;g.bytes=DWORD(m.v.size()*2+m.i.size()*2);
 if(FAILED(raw->CreateVertexBuffer(UINT(m.v.size()*2),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&g.vb,nullptr))||FAILED(raw->CreateIndexBuffer(UINT(m.i.size()*2),D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&g.ib,nullptr))||FAILED(g.vb->Lock(0,0,&o,0))){g.drop();return false;}
 memcpy(o,m.v.data(),m.v.size()*2);g.vb->Unlock();if(FAILED(g.ib->Lock(0,0,&o,0))){g.drop();return false;}memcpy(o,m.i.data(),m.i.size()*2);g.ib->Unlock();return true;}
}
