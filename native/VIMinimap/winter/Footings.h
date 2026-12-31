// Ground worker only. Keep small footprints, never the whole placement table.
// Both paths deform the same bed before normals and coarse-ring offsets are made.
namespace Footings {
struct Foot{P p; float radius; UINT owner;};
struct Tile{int id=-1;bool ready=false;std::vector<Foot> feet;};
static std::atomic<bool> enabled{false};
static const std::vector<Foot>* get(int x,int y){
 static std::unordered_map<UINT,Tile> tiles;
 auto key=[](int x,int y){return (UINT(x)<<16)|USHORT(y);};
 if(tiles.empty())for(int i=0;i<int(Decor::cells.size());i++){
  const auto& c=Decor::cells[i];tiles[key(c.x,c.y)].id=i;
 }
 auto it=tiles.find(key(x,y));if(it==tiles.end())return nullptr;
 Tile& t=it->second;if(t.ready)return &t.feet;
 static Decor::Shelf src;
 const auto& row=src.cell(t.id);
 for(UINT i=0;i<row.size();i++){
  const auto& s=row[i];if(s.s<.02f||s.flags&16)continue;
  const char* n=Decor::kinds[s.k()].name;
  const bool hoof=!strncmp(n,"dee",3);
  const float radius=hoof?.057f:!strncmp(n,"pot",3)?.19f:!strncmp(n,"can",3)||!strcmp(n,"pcan")?.064f:
   !strncmp(n,"snm",3)?.29f:!strcmp(n,"psan")?.22f:!strcmp(n,"rdee")?.24f:!strcmp(n,"slei")?.40f:0;
  if(!radius)continue;
  const UINT id=Decor::cells[t.id].first+i;
  const P p={s.x,s.y,s.z};const float r=std::min(.48f,radius*s.s);
  if(hoof){
   P u,v,w;Decor::basis(s,u,v,w);
   for(auto a:{P{-.365f,.085f,0},P{-.27f,-.085f,0},P{.305f,.08f,0},P{.225f,-.08f,0}})
    t.feet.push_back({p+u*a.x+v*a.y,r,id});
  }else t.feet.push_back({p,r,id});
 }
 t.ready=true;return &t.feet;
}
static bool press(float x,float y,float step,int w,const std::vector<float>& z,std::vector<float>& h,std::vector<float>& shade){
 if(!enabled.load(std::memory_order_relaxed)||step>.32f)return false;
 const float edge=(w-1)*step;bool any=false;
 for(int j=int(floorf((y-1)/48));j<=int(floorf((y+edge+1)/48));j++)
 for(int i=int(floorf((x-1)/48));i<=int(floorf((x+edge+1)/48));i++){
  auto list=get(i,j);if(!list)continue;
  for(const auto& e:*list){
   float u=e.p.x-x,v=e.p.y-y,r=e.radius,reach=r+.21f;
   if(u<-reach||v<-reach||u>edge+reach||v>edge+reach||Decor::airy(e.owner))continue;
   if(!any){shade.assign(w*w,0);any=true;}
   for(int b=std::max(0,int((v-reach)/step));b<w&&b*step<=v+reach;b++)
   for(int a=std::max(0,int((u-reach)/step));a<w&&a*step<=u+reach;a++){
    int k=b*w+a;if(h[k]<.006f||fabsf(z[k]-e.p.z)>.28f)continue;
    float dx=a*step-u,dy=b*step-v,d=sqrtf(dx*dx+dy*dy)-r;
    float rim=sat(1-fabsf(d-.054f)*14),cut=sat(.70f-d*14);
    float ao=sat(1-d/.21f);
    shade[k]=std::max(shade[k],ao*ao*.42f);
    h[k]+=std::min(.036f,h[k]*.38f)*(rim*rim*.65f-cut);
   }
  }
 }
 return any;
}
}
