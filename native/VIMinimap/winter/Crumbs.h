// Loose snow lying about: soft crumbs of 1 to 4 cm, half sunk in. Fourteen shapes are made once, each a few grains grown together.
// (Plates with edges came before them: bright and flat they looked like bits of paper.) The ground pieces near the camera copy them in, turned and scaled (Chunks.h), so they cost no
// draw call and no object of their own. Three finenesses: 12, 42 and 162 corners.
namespace Crumbs {
struct Shape{std::vector<P> v,n;std::vector<unsigned char> t;};
constexpr int KINDS=14;static Shape shape[3][KINDS];
static float rough(P d,UINT s){const float a=hash(s)*50,b=hash(s+1)*50;return .34f*noise(d.x*2.3f+a+d.z*1.1f,d.y*2.3f+b-d.z*1.7f)+.38f*noise(d.x*4.1f-d.z*3.3f+b,d.y*4.1f+d.z*2.7f+a)+.28f*noise(d.x*8.f+d.z*6.f+a,d.y*8.f-d.z*7.f+b)-.5f;}
static void make(){                                        // once, on the builder's thread
 if(!shape[0][0].v.empty())return;
 const float g=1.618034f;std::vector<P> v={{-1,g,0},{1,g,0},{-1,-g,0},{1,-g,0},{0,-1,g},{0,1,g},{0,-1,-g},{0,1,-g},{g,0,-1},{g,0,1},{-g,0,-1},{-g,0,1}};for(auto& p:v)p=p.unit();
 std::vector<int> t={0,11,5,0,5,1,0,1,7,0,7,10,0,10,11,1,5,9,5,11,4,11,10,2,10,7,6,7,1,8,3,9,4,3,4,2,3,2,6,3,6,8,3,8,9,4,9,5,2,4,11,6,2,10,8,6,7,9,8,1};
 for(int fine=0;fine<3;fine++){
  if(fine){std::map<std::pair<int,int>,int> mid;std::vector<int> n2;auto half9=[&](int a,int b){auto key=std::make_pair(std::min(a,b),std::max(a,b));auto i=mid.find(key);if(i!=mid.end())return i->second;v.push_back((v[a]+v[b]).unit());return mid[key]=int(v.size())-1;};
   for(size_t i=0;i<t.size();i+=3){const int a=t[i],b=t[i+1],c=t[i+2],x=half9(a,b),y=half9(b,c),z=half9(c,a);for(int q:{a,x,z,b,y,x,c,z,y,x,y,z})n2.push_back(q);}t.swap(n2);}
  // A crumb of snow is a few grains that hold together: four to seven little balls grown into one, the seams between them soft.
  for(int k=0;k<KINDS;k++){Shape& s=shape[fine][k];const UINT id=k*977u+13u;P ball[7];float big[7];const int m=4+int(hash(id+70)*3.99f);ball[0]={0,0,0};big[0]=.62f;
   for(int q=1;q<m;q++){const float az=6.283f*(q+.7f*hash(id+q*3))/(m-1),z=.8f*(hash(id+q*3+1)-.30f),out=.34f+.24f*hash(id+q*3+2),flat=sqrtf(std::max(0.f,1-z*z));ball[q]={cosf(az)*flat*out,sinf(az)*flat*out,z*out*.8f};big[q]=.30f+.22f*hash(id+q*5+40);}
   float most=0;s.v.resize(v.size());s.n.assign(v.size(),P{0,0,0});
   for(size_t i=0;i<v.size();i++){const P d=v[i];const float edge=16.f;float sum=0;for(int q=0;q<m;q++){const float a=d.dot(ball[q]),h=big[q]*big[q]-ball[q].dot(ball[q])+a*a;if(h>0)sum+=expf(edge*(a+sqrtf(h)));}
    const float r=logf(std::max(sum,1.f))/edge*(1+.13f*rough(d,id));s.v[i]=d*r;most=std::max(most,sqrtf(sq(s.v[i].x)+sq(s.v[i].y)));}
   for(auto& p:s.v)p=p*(1/most);float low=0;for(auto& p:s.v)low=std::min(low,p.z);
   for(size_t i=0;i<t.size();i+=3){const P a=s.v[t[i]],b=s.v[t[i+1]],c=s.v[t[i+2]],n=(b-a).cross(c-a);const float o=n.dot(a+b+c)<0?-1.f:1.f;for(int q=0;q<3;q++)s.n[t[i+q]]=s.n[t[i+q]]+n*o;
    if((a.z+b.z+c.z)/3<low*.72f)continue;                  // the underside nobody sees
    s.t.push_back((unsigned char)t[i]);s.t.push_back((unsigned char)(o>0?t[i+1]:t[i+2]));s.t.push_back((unsigned char)(o>0?t[i+2]:t[i+1]));}
   for(auto& n:s.n)n=n.unit();}}
}
}
