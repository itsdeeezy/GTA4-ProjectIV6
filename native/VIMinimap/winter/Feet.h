// What stands in the street has snow run up against it: higher on the side the wind comes from, a hollow behind, and its foot in the shade.
// feet.bin (tools/winter/makeFeet.py) knows where each thing stands and how wide it is above its foot plate. No draw call: the ground itself rises.
namespace Feet {
struct Foot{float x,y,z;short a;unsigned short l,w;unsigned char tall,round;};static_assert(sizeof(Foot)==20);
static std::vector<Foot> all;static bool tried=false;
static int cell(float v){return down(v/16);}
static void load(){                                         // the builder's thread
 if(tried)return;tried=true;if(FILE* s=fopen("VIWinter\\VIWinter.ini","r")){char l[256];int v=1;while(fgets(l,256,s))if(sscanf(l," PostDrifts = %d",&v)==1)break;fclose(s);if(!v)return;}
 FILE* f=fopen("VIWinter\\feet.bin","rb");if(!f){Log("winter: no feet.bin, nothing drifts against posts");return;}
 UINT h[2]={};if(fread(h,4,2,f)==2&&h[0]==0x31454546&&h[1]<400000){all.resize(h[1]);if(fread(all.data(),20,h[1],f)!=h[1])all.clear();}fclose(f);Log("snow against %d things",int(all.size()));
}
static void in(float x0,float y0,float x1,float y1,std::vector<Foot>& out){
 load();out.clear();if(all.empty()||T_feet<.5f)return;const float R=2.8f;                 // widest half and its drift
 for(int X=cell(x0-R);X<=cell(x1+R);X++){const int Y0=cell(y0-R),Y1=cell(y1+R);
  auto i=std::lower_bound(all.begin(),all.end(),0,[&](const Foot& a,int){const int c=cell(a.x);return c<X||(c==X&&cell(a.y)<Y0);});
  for(;i!=all.end()&&cell(i->x)==X&&cell(i->y)<=Y1;++i){const float r=std::max(i->l,i->w)*.001f+.8f;if(i->x>x0-r&&i->x<x1+r&&i->y>y0-r&&i->y<y1+r)out.push_back(*i);}}
}
// Rise of the snow (m) at a place; shade = how much of the sky the thing takes from it. h = the snow lying there.
static float rise(const Foot& q,float x,float y,float h,float depth,P wind,float step,float& shade){
 const float t=q.a*(3.14159265f/32767),c=cosf(t),s=sinf(t),X=x-q.x,Y=y-q.y,u=X*c+Y*s,v=Y*c-X*s,l=q.l*.001f,w=q.w*.001f;float d;
 if(q.round)d=sqrtf(u*u+v*v)-.5f*(l+w);else{const float a=fabsf(u)-l,b=fabsf(v)-w;d=sqrtf(sq(std::max(a,0.f))+sq(std::max(b,0.f)))+std::min(std::max(a,b),0.f);}
 const float wide=std::min(.62f,.20f+.45f*std::min(l,w)+.10f*std::max(l,w)),R=std::max(wide,1.3f*step);if(d>R+.35f)return 0;
 if(step<.13f)d+=.09f*(noise(x*3.7f+q.x,y*3.7f)-.5f)+(step<.07f?.035f*(noise(x*10.7f,y*10.7f+q.y)-.5f):0);
 const float len=sqrtf(X*X+Y*Y),to=len>.01f?(X*wind.x+Y*wind.y)/len:0;                   // -1 = the side the wind blows against
 const float high=std::min(.125f,.030f+.60f*depth)*(.50f+.50f*sat(q.tall*.09f))*(.55f+.45f*sat(3.2f*(l+w)))*(1-.38f*to);
 shade=std::max(shade,expf(-fabsf(d)/.055f)*(q.tall>5?1.f:.6f));
 return high*sq(1-sat(d/R))-std::min(.035f,.38f*h)*sat(to*1.6f-.15f)*smooth(1-fabsf(d-.55f*R-.10f)/(.45f*R));
}
}
