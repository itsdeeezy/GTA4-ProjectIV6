// The builder has already surveyed the interior. Use those samples before
// smoothing and fetch only missing halo points. Cache the resulting support
// at world positions across rings. Each 2 m block depends on at most four
// survey tiles, including its 1.75 m neighbourhood.
namespace Borders {
struct Node {float z,ground,road;};
struct Block {int x=0,y=0;UINT stamp=0;Node node[16*16];};
// Builder thread only. The tag incorporates the fine and upper/lower
// state of every tile in reach. Collisions only discard cached work.
static Block blocks[256];
static void survey(Samples& S,float x0,float y0,int w,int M,float step){
 const int n=w-2*M-1,span=int(n*step*8),stride=int(.25f/step);
 const int X=int(x0*8),Y=int(y0*8);
 // Two interpolation nodes plus seven quarter-metre connectivity hops.
 const int halo=2+7*2,rw=span+2*halo+1;
 const int pad=4,g=span+2*pad+1;
 struct Point{float z,f,k;};
 static std::vector<Point> raw;
 static std::vector<BYTE> known;
 static std::vector<Node> field;
 static std::vector<float> weights;
 static std::vector<int> first,last;
 bool started=false,changed=false,weighted=false;
 auto sample=[&](int i,int j)->Point{
  const int u=i*stride,v=j*stride,a=M+(u>>1),b=M+(v>>1);
  if(!((u|v)&1)&&unsigned(a)<unsigned(w)&&unsigned(b)<unsigned(w)){
   const int k=a+b*w;return {S.z[k],S.f[k],S.kerb[k]};
  }
  const int k=i+halo+(j+halo)*rw;
  if(!known[k]){
   Point q={-1e4f,0,-99};
   Land::read(x0+i*.125f,y0+j*.125f,q.z,q.f,Land::load,&q.k);
   raw[k]=q;known[k]=1;
  }
  return raw[k];
 };
 // Eight connected 25 cm cells make 0.5 m2. Seven hops suffice even
 // for a one-cell-wide chain. The queue is bounded independently of
 // the size of the road. Only ambiguous neighbourhoods need this test.
 auto island=[&](int i,int j,float z){
  int dx[8]={},dy[8]={},count=1;
  for(int a=0;a<count;a++)for(int d=0;d<4;d++){
   const int u=dx[a]+(d==0?2:d==1?-2:0),v=dy[a]+(d==2?2:d==3?-2:0);
   int b=0;while(b<count&&(dx[b]!=u||dy[b]!=v))b++;
   if(b<count)continue;
   const auto r=sample(i+u,j+v);
   if(r.f<=.02f||fabsf(r.z-z)>=.30f)continue;
   dx[count]=u;dy[count]=v;if(++count==8)return false;
  }
  return true;
 };
 // A strip that runs on for a metre through the point is no tooth: the snow on a bridge between the kerb and the
 // railing. Taken away as one it left black stone along the whole deck (Snow1715, 228 -402).
 auto runs=[&](int i,int j,float z){
  for(int d=0;d<4;d++){
   const int u=d==1?0:2,v=d==0?0:d==3?-2:2;int m=0;
   for(int a=-2;a<=2;a++){const auto r=sample(i+a*u,j+a*v);if(r.f>.02f&&fabsf(r.z-z)<.30f)m++;}
   if(m==5)return true;
  }
  return false;
 };
 const int extra=step<=.125f?2:0;
 const int pitch=int(.125f/step);
 // Inner stencils index the original survey directly. Only a narrow
 // perimeter or a coarser ring needs the general sampling path.
 const int radius=4*pitch;
 auto inner=[&](int i,int j){return pitch&&M+i*pitch>=radius&&M+j*pitch>=radius&&
                                    M+i*pitch<w-radius&&M+j*pitch<w-radius;};
 auto tile=[](int x,int y){return Land::load(Land::cell((x+18558)>>6,(y+9598)>>6));};
 // Align blocks with the half-metre ground grid, whose origin is at
 // (-2319.75, -1199.75). Each block has a single owner.
 for(int by=(Y-extra-2)>>4;by<=(Y+span+extra-2)>>4;by++)for(int bx=(X-extra-2)>>4;bx<=(X+span+extra-2)>>4;bx++){
  const int x=bx*16+2,y=by*16+2;
  const auto* t=tile(x,y);
  if(!t||t->edge>1e8f)continue;
  const int col=((x+18558)>>2)&15,row=((y+9598)>>2)&15;
  if(!t->below){
   bool fine=false;
   for(int j=row;j<row+4;j++)fine|=(t->fit.low.has[j]&(15u<<col))!=0;
   if(!fine)continue;
  }
  else{
   bool covered=false;
   for(int j=row;j<=row+4;j++){
    const int k=17*j+col;
    const int bits=(unsigned(t->underRoof[k>>3])|unsigned(t->underRoof[std::min(36,(k>>3)+1)])<<8)>>(k&7);
    if(bits&31){covered=true;break;}
   }
   if(!covered)continue;
  }
  if(!started){
   raw.resize(rw*rw);known.assign(rw*rw,0);field.assign(g*g,Node{-1e4f,1,1});
   first.assign(g,g);last.assign(g,-g);started=true;
  }
  UINT stamp=1;
  for(int v:{-14,29})for(int u:{-14,29}){
   const auto* q=tile(x+u,y+v);
   stamp=stamp*8+(q?1+int(q->below)*2+int(q->full):0);
  }
  Block& block=blocks[(UINT(bx)*37+UINT(by)*67)&255];
  if(block.x!=bx||block.y!=by||block.stamp!=stamp){
   block.x=bx;block.y=by;block.stamp=stamp;
   for(auto& q:block.node)q.ground=-1;
  }
  const int i0=std::max(-extra,x-X),i1=std::min(span+extra,x-X+15);
  const int j0=std::max(-extra,y-Y),j1=std::min(span+extra,y-Y+15);
  for(int j=j0;j<=j1;j++)for(int i=i0;i<=i1;i++){
   if(!extra&&((i|j)&1))continue;
   if(((i|j)&1)&&t->below&&unsigned(M+i*pitch)<unsigned(w)&&unsigned(M+j*pitch)<unsigned(w)
      &&S.kerb[M+i*pitch+(M+j*pitch)*w]>0)continue;
   Node& q=block.node[(X+i-x)+(Y+j-y)*16];
   if(q.ground<0){
    const auto p=sample(i,j);q={p.z,1,1};
    if(p.f>.02f&&p.k!=0){
     const int a=(X+i+18558)>>2,c=(Y+j+9598)>>2;
     const bool raised=p.k>0&&!t->below&&t->fit.knows(a&15,c&15);
     const bool coarse=((i|j)&1)==0;
     if(p.k<0||raised||coarse){
      bool under=false,high=false,low=false;
      const int base=(a&15)+17*(c&15);
      if(t->below){
       if(p.z<t->edge-2)for(int d:{0,1,17,18}){
        const int h=base+d;
        if(((t->underRoof[h>>3]>>(h&7))&1)&&fabsf(t->z+.01f*(t->q[h]>>4)-p.z)<.35f){under=true;break;}
       }
      }else for(int d:{0,1,17,18}){
       const int h=base+d;
       if(!(t->q[h]&15))continue;
       const float dz=t->z+.01f*(t->q[h]>>4)-p.z;
       high|=dz>2.4f&&dz<12.f;low|=dz<-2.4f;
      }
      const bool pavement=p.k<0&&p.z<t->edge-2&&(under||(!t->below&&p.k>-90&&high));
      const bool deck=raised&&low;
      const bool road=p.k>0&&p.z<t->edge-2&&(under||raised);
      const float wx=(X+i)*.125f,wy=(Y+j)*.125f;
      if(pavement){
       float sum=0;
       // Preserve the pavement sum in exactly the old order. Compute each
       // sample's rest weight once, rather than once per neighbouring node.
       if(pitch&&!weighted){
        weights.resize(w*w);
        for(int k=0;k<w*w;k++)weights[k]=smooth((S.f[k]-.14f)*3.5f);
        weighted=true;
       }
       if(inner(i,j)){
        const int k=M+i*pitch+(M+j*pitch)*w;
        for(int v=-4;v<=4;v++){
         int o=k+(v*w-4)*pitch;
         for(int u=0;u<9;u++,o+=pitch)if(fabsf(S.z[o]-p.z)<.30f)sum+=weights[o];
        }
       }else for(int v=-4;v<=4;v++)for(int u=-4;u<=4;u++){
        const auto r=sample(i+u,j+v);
        if(fabsf(r.z-p.z)<.30f)sum+=smooth((r.f-.14f)*3.5f);
       }
       q.ground=sum<=38?0:sum>=73?1:smooth((sum-38-5*noise(wx*1.7f,wy*1.7f))/30);
      }
      if((road&&coarse)||deck){
       // Count occupied quarter-metre squares on this level. Eight
       // make half a square metre. At the lip of a raised road,
       // reject thin teeth too. A full 5x5 has no free edge.
       float support=0;int same=0;bool bare=false;
       if(inner(i,j)){
        const int k=M+i*pitch+(M+j*pitch)*w;
        for(int v=-4;v<=4;v+=2){
         int o=k+(v*w-4)*pitch;
         for(int u=0;u<5;u++,o+=pitch*2){
          const float dz=S.z[o]-p.z;
          if(fabsf(dz)<.30f&&S.f[o]>.02f){
           ++same;support+=.85f+.15f*sat(S.f[o]*2.8f);
          }else if(dz>2||fabsf(dz)<.30f)bare=true;
         }
        }
       }else for(int v=-4;v<=4;v+=2)for(int u=-4;u<=4;u+=2){
        const auto r=sample(i+u,j+v);
        if(fabsf(r.z-p.z)<.30f&&r.f>.02f){
         ++same;support+=.85f+.15f*sat(r.f*2.8f);
        }else if(r.z>p.z+2||fabsf(r.z-p.z)<.30f)bare=true;
       }
       // With fewer than four missing cells even the centre
       // cannot be cut off. Narrower lips also lose their teeth.
       if((deck&&same<=11&&!runs(i,j,p.z))||((deck||under||high||bare)&&same>=12&&same<=21&&island(i,j,p.z)))q.road=0;
       else if(road&&same<25&&(under||high||bare)){
        // At a straight edge each 25 cm step gains five cells.
        // Eleven cells give a 55 cm taper, with up to 13 cm drift.
        q.road=support<=13?0:smooth((support-13-2.6f*noise(wx*1.35f,wy*1.35f))/11);
       }
      }
     }
    }
   }
   field[i+pad+(j+pad)*g]=q;
   if(q.ground<1||q.road<1){
    first[j+pad]=std::min(first[j+pad],i);
    last[j+pad]=std::max(last[j+pad],i);
    changed=true;
   }
  }
 }
 if(!changed)return;
 // Interpolate only within a level. Read a skipped pavement neighbour's
 // height from the original samples if the footprint straddles the block.
 const Land::Tile* owner=nullptr;
 int lastTile=-1;
 const int margin=std::min(M,int(.125f/step));
 for(int j=M-margin;j<=M+n+margin;j++){
  // Allow four nodes for interpolation and the narrow ledge check.
  const int row=pad+int(floorf((j-M)*step*8));
  int lo=g,hi=-g;
  for(int t=std::max(0,row-4);t<=std::min(g-1,row+4);t++){
   lo=std::min(lo,first[t]);hi=std::max(hi,last[t]);
  }
  if(hi<lo)continue;
  const int end=std::min(M+n+margin,M+((hi+4)*stride>>1));
  for(int i=std::max(M-margin,M+((lo-4)*stride>>1));i<=end;i++){
   const int k=i+j*w;if(S.f[k]<=.02f)continue;
   const float a=pad+(i-M)*step*8,b=pad+(j-M)*step*8;
   const bool road=S.kerb[k]>0;
   if(!road&&!Land::softBorders)continue;
   const int gap=road?2:1;
   const int A=int(a)/gap*gap,B=int(b)/gap*gap,h=A+B*g;
   const float u=(a-A)/gap,v=(b-B)/gap;
   const bool direct=u==0&&v==0;
   if(direct&&(!road?field[h].ground==1:field[h].road==1&&field[h].ground==1))continue;
   // Most samples in a covered tile are still inside a solid sheet.
   if(!direct&&road&&field[h].ground==1&&field[h+2].ground==1&&field[h+2*g].ground==1&&field[h+2*g+2].ground==1&&
      field[h].road==1&&field[h+2].road==1&&field[h+2*g].road==1&&field[h+2*g+2].road==1&&
      field[int(a+.5f)+int(b+.5f)*g].road==1&&(!S.exact[k]||fabsf(field[h].z-S.z[k])<.30f))continue;
   if(!direct&&!road&&field[h].ground==1&&field[h+1].ground==1&&field[h+g].ground==1&&field[h+1+g].ground==1)continue;
   float sum=0,m=0;
   const auto& centre=field[int(a+.5f)+int(b+.5f)*g];
   if(direct){
    if(fabsf(centre.z-S.z[k])>=.30f)continue;
    m=1;sum=road?std::min(centre.ground,centre.road):centre.ground;
   }else if(road&&centre.road==0&&fabsf(centre.z-S.z[k])<.30f)m=1;
   else
   for(int d=0;d<4;d++){
    const auto& q=field[h+gap*((d&1)+(d>>1)*g)];
    const float z=q.z==-1e4f&&!road?sample(A-pad+(d&1),B-pad+(d>>1)).z:q.z;
    if(fabsf(z-S.z[k])>=.30f)continue;
    const float t=(d&1?u:1-u)*(d&2?v:1-v);
    sum+=t*(road?std::min(q.ground,q.road):q.ground);m+=t;
   }
   // A narrow ledge under a higher surface can fall entirely between
   // quarter-metre nodes. Check the same level one node farther in.
   if(road&&m==0&&S.exact[k]){
    for(int dy=-2;dy<=2&&!m;dy+=2)for(int dx=-2;dx<=2;dx+=2){
     const auto& q=field[h+dx+dy*g];
     if(std::min(q.road,q.ground)<.4f&&fabsf(q.z-S.z[k])<.30f){m=1;break;}
    }
   }
   if(m>0&&sum<m){
    const BYTE keep=BYTE(255*sat(sum/m)+.5f);
    if(keep==255)continue;
    const float x=x0+(i-M)*step,y=y0+(j-M)*step;
    if(x>=-144&&x<=-104&&y>=458&&y<=489)continue;
    if(road){
     // Kerb distance comes from the coarse survey. A canopy can inherit
     // the same positive value as the street beneath it. On the upper
     // level require an actual lane nearby at that height (ramp edge).
     const int id=Land::cell((X+int(a)-pad+18558)>>6,(Y+int(b)-pad+9598)>>6);
     if(id!=lastTile){owner=Land::load(id);lastTile=id;}
     if(!owner||owner->edge>1e8f||(!owner->below&&!S.exact[k]))continue;
     if(S.z[k]>=owner->edge-2){
      if(owner->below||S.lanes.empty())continue;
      if(S.raised.empty())S.raised.assign(w*w,0);
      S.raised[k]=1;
     }
     if(Roofs::at(x,y,S.z[k])>=0)continue;
    }
    auto& mask=road?S.runout:S.border;
    if(mask.empty())mask.assign(w*w,255);
    mask[k]=road&&keep<12?0:keep;
    if(S.baseZ.empty())S.baseZ.resize(w*w);
    S.baseZ[k]=S.z[k];
   }
  }
 }
}
}
