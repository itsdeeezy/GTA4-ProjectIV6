// A lower rectangle with a half panel above it. Require the two full
// horizontal spans, an exact shared corner and matching uphill directions.
static void awnings(Mesh& b,P origin,const std::vector<short>& raw,bool fine){
 if(strips.size()>2048)return;
 struct Lower{P p,u,v;int id;};
 std::vector<Lower> low;
 auto exposed=[&](P p){p=p+origin;return !Snow::Land::bare(p.x,p.y,p.z)&&!Snow::Land::gone(p.x,p.y,p.z);};
 for(int i=0;i<int(stripOf.size());i++){
  int id=stripOf[i];if(id<0||kinds[i])continue;
  Strip& s=strips[id];if(s.faces!=2||s.to-s.from+s.last-s.wall!=8)continue;
  P a[4],d[4];int n=0;
  for(int side=0;side<2;side++)for(int j=side?s.wall:s.from;j<(side?s.last:s.to);j+=2){
   a[n]=rims[j];d[n++]=rims[j+1]-rims[j];
  }
  for(int j=0;j<4;j++){
   P p=a[j],u=d[j];if(fabsf(u.z)>.005f||u.len()<.65f||u.len()>4)continue;
   for(int h=0;h<4;h++){
    P v=a[h]-p;
    if(v.z<.12f||v.z>.85f||v.len()>1.25f||fabsf(u.dot(v))>.015f||u.cross(v).z<.55f*u.len()*v.len())continue;
    bool rear=false;for(int t=0;t<4;t++)if((a[t]-p-u-v).len()<.006f&&(d[t]+u).len()<.006f)rear=true;
    if(rear&&exposed(p+(u+v)*.5f)&&(low.empty()||low.back().id!=id))low.push_back({p,u,v,id});
   }
  }
 }
 if(low.empty()||low.size()>96)return;
 for(int i=0;i<int(stripOf.size());i++){
  int id=stripOf[i];if(id<0||kinds[i]||strips[id].faces!=1)continue;
  P a[3];for(int j=0;j<3;j++){auto q=&raw[i*9+j*3];a[j]={q[0]*.002f,q[1]*.002f,q[2]*.002f};}
  for(int j=0;j<3;j++){
   P top=a[j],left=a[(j+1)%3],base=a[(j+2)%3],w=left-base;
   if(fabsf(left.z-top.z)>.005f||w.z<.12f||w.z>.9f||w.len()>1.25f)continue;
   for(auto l:low){
    if(strips[l.id].done||strips[id].done||(l.p+l.v-base).len()>.003f||(top-left-l.u).len()>.005f||
       w.dot(l.v)<.94f*w.len()*l.v.len()||!exposed((left+top+base)*(1.f/3)))continue;
    strips[l.id].done=strips[id].done=true;
    P o=origin+l.p;
    float seed=Snow::noise(o.x*1.73f+o.z,o.y*1.37f);
#ifdef CAPLAB_OUTSIDE
    if(getenv("SURVEY"))printf("SHEET %.3f %.3f %.3f %.4f\n",o.x,o.y,o.z,seed);
#endif
    int m=fine?8:4,n=fine?4:2;
    Vtx prev[5]={},edge[9][5];
    for(int x=0;x<=m;x++){
     float t=float(x)/m;
     auto slip=[&](float center){return sat(1-fabsf(t-center)*5);};
     float slide=.23f*slip(.13f+.28f*seed)+.17f*slip(.85f-.21f*seed);
     Vtx last={};
     for(int y=0;y<=n;y++){
      float f=float(y)/n;
      P p=l.p+l.u*t+l.v*std::min(1.f,2*f)+w*std::max(0.f,2*f-1);
      float rim=std::min(1.f,8*std::min(t,1-t));
      p.z+=-.001f+std::min(.085f,.058f*deep)*rim*sqrtf(4*f*(1-f))*(.43f+.65f*f-slide*(1-f));
      Vtx v={p,0xffffffffu,Snow::uv(origin.x+p.x),Snow::uv(origin.y+p.y)};
      if(x&&y)b.insert(b.end(),{last,prev[y-1],v,last,v,prev[y]});
      edge[x][y]=v;last=prev[y];prev[y]=v;
     }
    }
    // Two buried fans meet on the fold. Keep every rim breakpoint.
    for(int half=0;half<2;half++){
     int a=half*n/2,c=a+n/2;
     P p=(edge[0][a].p+edge[m][c].p)*.5f;p.z-=.003f;
     Vtx center={p,0xfbffffffu,Snow::uv(origin.x+p.x),Snow::uv(origin.y+p.y)};
     auto close=[&](Vtx a,Vtx b9){a.c=b9.c=center.c;b.insert(b.end(),{center,b9,a});};
     if(a)close(edge[0][a],edge[m][a]);
     else for(int x=0;x<m;x++)close(edge[x][a],edge[x+1][a]);
     if(c<n)close(edge[m][c],edge[0][c]);
     else for(int x=0;x<m;x++)close(edge[x+1][c],edge[x][c]);
     for(int y=a;y<c;y++){close(edge[m][y],edge[m][y+1]);close(edge[0][y+1],edge[0][y]);}
    }
   }
  }
 }
}
