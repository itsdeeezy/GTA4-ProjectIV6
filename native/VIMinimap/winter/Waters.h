// Where the game has standing water: its own table (common\data\water.dat, a newer one in update\ first), read only. Sea and river lie at
// height 0; everything higher is a pond, a pool or a fountain. Off: VIWinter.ini FrozenWater=0 (then the snow under the water stays as it was).
namespace Waters {
struct Sheet{float x0,y0,x1,y1,z;};
static std::vector<Sheet> sheets;                         // inland only, filled once before the builder starts
static bool wanted(){
 static int is=-1;if(is<0){is=1;if(FILE* f=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,f)){int v=0;if(sscanf(l," FrozenWater = %d",&v)==1){is=v!=0;break;}}fclose(f);}}return is==1;}
static void init(){
 if(!sheets.empty()||!wanted())return;FILE* f=fopen("update\\common\\data\\water.dat","r");if(!f)f=fopen("common\\data\\water.dat","r");if(!f){Log("winter water: no water.dat");return;}
 char l[1200];int all=0;
 while(fgets(l,sizeof l,f)){float v[28];int n=0;const char* s=l;while(n<28){char* e;v[n]=strtof(s,&e);if(e==s)break;s=e;n++;}if(n<28)continue;all++;
  Sheet q={1e9f,1e9f,-1e9f,-1e9f,v[2]};for(int k=0;k<4;k++){q.x0=std::min(q.x0,v[k*7]);q.x1=std::max(q.x1,v[k*7]);q.y0=std::min(q.y0,v[k*7+1]);q.y1=std::max(q.y1,v[k*7+1]);}
  if(q.z>.5f&&q.x1-q.x0>.5f&&q.y1-q.y0>.5f)sheets.push_back(q);}
 fclose(f);Log("winter water: %d sheets in the game's table, %u of them inland",all,UINT(sheets.size()));
}
static bool atCourt(float x0,float y0,float x1,float y1){return x0>-137&&x1<-111&&y0>460&&y1<479;}
static bool ours(const Sheet& q){return !(Land::court&&atCourt(q.x0,q.y0,q.x1,q.y1));}          // our court has no fountain
// Height of the water over a rectangle, -1e9 where there is none. Cheap: asked once for each piece of ground.
static float over(float x0,float y0,float x1,float y1){float z=-1e9f;for(auto& q:sheets)if(x0<q.x1&&x1>q.x0&&y0<q.y1&&y1>q.y0&&ours(q))z=std::max(z,q.z);return z;}
}
