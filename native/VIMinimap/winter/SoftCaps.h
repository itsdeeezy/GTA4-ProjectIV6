// Work in the baked support plane before the instance transform. Work only
// when laying a cell or filling a pushed prop's depth cache.
namespace SoftCaps {
struct Node{P base;float h;};
struct Patch{
 int root=0,faces=0,first=-1,border=0;
 float x=99,y=99,z=99,X=-99,Y=-99,Z=-99,area=0,h=0;
 bool round=false;
};
struct Shape{
 std::vector<Node> v;
 std::vector<int> next;
 std::vector<Patch> parts;
 // A notched shelf cannot take a rectangle. Close its actual contour
 // from below, including concavities, only for a single simple loop.
 void seat(Patch& p,Tri tri,int& spare){
  if(p.faces<3||p.faces>384||spare<1)return;
  std::vector<UINT> edges;
  edges.reserve(p.faces*3);
  for(int t=p.first;t>=0;t=next[t]){
   for(int j=0;j<3;j++){
    UINT a=tri[t*3+j],b=tri[t*3+(j+1)%3];
    edges.push_back(std::min(a,b)<<16|std::max(a,b));
   }
  }
  std::sort(edges.begin(),edges.end());
  std::vector<std::pair<int,int>> rim;
  for(size_t i=0;i<edges.size();i++){
   if(i+1<edges.size()&&edges[i]==edges[i+1]){i++;continue;}
   rim.emplace_back(edges[i]>>16,edges[i]&65535);
  }
  if(rim.size()<3||rim.size()>64||int(rim.size())-2>spare)return;
  std::vector<int> loop;
  int a=rim.front().first,first=a;
  while(!rim.empty()){
   loop.push_back(a);
   auto it=std::find_if(rim.begin(),rim.end(),[&](auto e){return e.first==a||e.second==a;});
   if(it==rim.end()||v[a].h>.009f)return;
   a=it->first==a?it->second:it->first;
   rim.erase(it);
   if(a==first&&!rim.empty())return;
  }
  if(a!=first)return;
  auto cross=[&](int a,int b,int c){return (v[b].base-v[a].base).cross(v[c].base-v[a].base).z;};
  float area=0;
  for(int i=2;i<int(loop.size());i++)area+=cross(first,loop[i-1],loop[i]);
  if(fabsf(fabsf(area)-2*p.area)>.0001f)return;
  if(area<0)std::reverse(loop.begin(),loop.end());
  const auto original=loop;size_t was=ix.size();
  while(loop.size()>2){
   int n=int(loop.size()),i=0;
   for(;i<n;i++){
    int a=loop[(i+n-1)%n],b=loop[i],c=loop[(i+1)%n];
    if(cross(a,b,c)<1e-7f)continue;
    bool blocked=false;
    for(int q:loop)if(q!=a&&q!=b&&q!=c&&cross(a,b,q)>=0&&cross(b,c,q)>=0&&cross(c,a,q)>=0){blocked=true;break;}
    if(!blocked){face(c,b,a);break;}
   }
   if(i==n){ix.resize(was);return;}
   loop.erase(loop.begin()+i);
  }
  for(int q:original)v[q].h=p.z-v[q].base.z-.001f;
  spare-=int((ix.size()-was)/3);
 }
 std::vector<unsigned short> ix;
 void face(int a,int b,int c){ix.push_back((unsigned short)a);ix.push_back((unsigned short)b);ix.push_back((unsigned short)c);}
 void pillow(const Patch& p,int n,bool box){
  const float x=(p.x+p.X)*.5f,y=(p.y+p.Y)*.5f,z=p.Z;
  const float a=(p.X-p.x)*.5f,b=(p.Y-p.y)*.5f,h=std::min(.69f*std::min(a,b),p.h);
  int top=int(v.size());
  v.push_back({{x,y,z},h});v.push_back({{x,y,z},-.003f});
  // Roll the shoulder inward. The two rings have the same winding,
  // meeting a buried underside and a raised crown respectively.
  for(int j=0;j<n;j++){
   float t=6.2831853f*(j+.5f)/n,u=cosf(t),w=sinf(t);
   if(box&&n>=8){
    // Round the four corners without cutting the rectangular top to a disk.
    float k=1/std::max(fabsf(u),fabsf(w));u*=k;w*=k;
    float inset=n==8?.73f:.91f;
    if(fabsf(u)<1-.001f)u*=inset/tanf(6.2831853f*(n/8-.5f)/n);
    else w*=inset/tanf(6.2831853f*(n/8-.5f)/n);
   }
   v.push_back({{x+a*u,y+b*w,z},-.002f});
   v.push_back({{x+.85f*a*u,y+.85f*b*w,z},.66f*h});
   int i=top+2+j*2,k=top+2+(j+1)%n*2;
   face(i,k,i+1);face(i+1,k,k+1);face(top,i+1,k+1);face(top+1,k,i);
  }
 }
 bool build(const Kind& k,const Point* points,Tri tri,int lod,float L){
  int j=lod?1:0,n=k.nv[j],m=lod==2?k.simple:L<CLOSES?k.thin[j]:k.nt[j];
  if(!m||n>8192)return false;
  parts.assign(n,Patch{});next.resize(m);
  v.clear();ix.clear();
  // Late-only blankets have no displacement to undo. In a recessed
  // tray the short baked offsets reach the inner wall of the container.
  int late=0;bool shifted=false;float highest=-99;
  for(int i=0;i<n;i++){
   late+=points[i].late!=0;shifted|=points[i].ox||points[i].oy;
   highest=std::max(highest,.001f*points[i].z);
  }
  if(!shifted&&late>n*.9f)return false;
  const bool tray=k.hi-highest>.06f;
  for(int i=0;i<n;i++){
   P d,p=raise(points[i],L,d);
   // Lateral offsets may cross the fixed rim, reversing the winding.
   if(tray&&d.z<=.007f&&d.x*d.x+d.y*d.y<=.000625f){p.x+=d.x;p.y+=d.y;}
   v.push_back({p,d.z});parts[i].root=i;
  }
  auto root=[&](int i){while(parts[i].root!=i){int r=parts[i].root;parts[i].root=parts[r].root;i=r;}return i;};
  for(int i=0;i<3*m;i+=3){
   int a=root(tri[i]);parts[root(tri[i+1])].root=a;parts[root(tri[i+2])].root=a;
  }
  for(int i=0;i<3*m;i+=3){
   Patch& p=parts[root(tri[i])];p.faces++;next[i/3]=p.first;p.first=i/3;
   P a=v[tri[i]].base,b=v[tri[i+1]].base,c=v[tri[i+2]].base;
   p.area+=.5f*(b-a).cross(c-a).z;
   for(int e=i;e<i+3;e++){
    // Interior vertices see each neighbour twice.
    parts[tri[e]].border^=tri[i+(e-i+1)%3]^tri[i+(e-i+2)%3];
    Node q=v[tri[e]];P r=q.base;
    p.x=std::min(p.x,r.x);p.y=std::min(p.y,r.y);p.z=std::min(p.z,r.z);
    p.X=std::max(p.X,r.x);p.Y=std::max(p.Y,r.y);p.Z=std::max(p.Z,r.z);p.h=std::max(p.h,q.h);
   }
  }
  for(int i=0;i<n;i++)if(!tray&&parts[i].border)v[i].h=std::min(v[i].h,.003f);
  int spare=24;
  for(auto& p:parts)if(p.faces){
   float a=p.X-p.x,b=p.Y-p.y,narrow=std::min(a,b),large=std::max(a,b);
   if(narrow<.026f||large>.68f||large>3*narrow||p.Z-p.z>.009f||p.h<.001f)continue;
   float fill=p.area/(a*b);
   if(fill>1.04f||fill<(large<=.42f?.72f:.92f))continue;
   int steps=p.faces>=64?16:p.faces<8&&large<=.42f?6:8;
   if(p.faces+spare<steps*4||v.size()+steps*2+2>65535)continue;
   spare+=p.faces-steps*4;
   p.round=true;pillow(p,steps,fill>.9f);
  }
  for(auto& p:parts)if(p.faces&&!p.round&&p.Z-p.z<.009f&&p.h>.001f&&
    std::max(p.X-p.x,p.Y-p.y)<=.68f)seat(p,tri,spare);
  for(int i=0;i<3*m;i+=3)if(!parts[root(tri[i])].round){
   int a=tri[i],b=tri[i+1],c=tri[i+2];
   // Millimetre quantisation can invert a very thin face even at rest.
   if((v[b].base-v[a].base).cross(v[c].base-v[a].base).z<0)std::swap(b,c);
   face(a,b,c);
  }
  // Do not keep the points from the replaced patch in a pushed mesh.
  if(v.size()>size_t(n)){
   int to=0;
   for(int i=0;i<n;i++)if(!parts[root(i)].round)parts[i].first=to++;
   for(int i=0;i<n;i++)if(!parts[root(i)].round)v[parts[i].first]=v[i];
   for(auto& q:ix)q=(unsigned short)(q<n?parts[q].first:q-n+to);
   for(size_t i=n;i<v.size();i++)v[i-n+to]=v[i];
   v.resize(v.size()-n+to);
  }
  return true;
 }
};
}
