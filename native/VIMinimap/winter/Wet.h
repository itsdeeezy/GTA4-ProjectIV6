// The wet part of the street. wet.bin (tools/winter/bakeWet.py) knows the real hollows of the roads, where meltwater gathers, and the
// places where the city is warm from below: the manholes and grates the game lets steam out of. Read by the builder and, for the splashes, by the drawing thread.
// VIWinter.ini: SlushLakes, BlackIce, WarmSpots, SnowGlitter = 0 switches each of them off.
namespace Wet {
struct Spot{float x,y,z,r;};
static std::vector<UINT> ids;static std::vector<unsigned char> depth;static std::vector<Spot> spots;static bool tried=false;
static bool option(const char* name){return GetPrivateProfileIntA("Winter",name,1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str())!=0;}
static bool roads(){static const bool on=option("RoadSurface");return on;}
static bool lakes(){static const bool on=option("SlushLakes");return roads()&&on;}
static bool ice(){static const bool on=option("BlackIce");return roads()&&on;}
static bool warm(){static const bool on=option("WarmSpots");return on;}
static bool glitter(){static const bool on=option("SnowGlitter");return on;}
static void init(){
 if(tried)return;tried=true;FILE* q=fopen("VIWinter\\wet.bin","rb");if(!q){Log("winter: no wet.bin, streets without lakes and warm spots");return;}
 UINT h[3]={};bool ok=fread(h,4,3,q)==3&&h[0]==0x31575649&&h[1]<60000&&h[2]<60000;
 if(ok){ids.resize(h[1]);spots.resize(h[2]);depth.resize(h[1]*145);ok=fread(ids.data(),4,h[1],q)==h[1]&&fread(spots.data(),16,h[2],q)==h[2]&&fread(depth.data(),145,h[1],q)==h[1];}
 fclose(q);if(!ok){ids.clear();spots.clear();depth.clear();}Log("winter wet: %u tiles of hollows, %u warm spots, %s",UINT(ids.size()),UINT(spots.size()),ok?"ok":"file damaged");
}
// How deep the hollow is here when it is full to the brim, in centimetres.
struct Near{int last=-1;const unsigned char* tile=nullptr;};
static float hollow(float x,float y,Near& near_){
 int& last=near_.last;const unsigned char*& tile=near_.tile;const float u=(x+2319.75f)*2,v=(y+1199.75f)*2;const int i=down(u),j=down(v);if(i<0||j<0||i>=10560||j>=6800)return 0;
 const int id=(i>>4)+(j>>4)*660;if(id!=last){last=id;auto it=std::lower_bound(ids.begin(),ids.end(),UINT(id));tile=it!=ids.end()&&*it==UINT(id)?&depth[145*(it-ids.begin())]:nullptr;}
 if(!tile)return 0;const int k=(i&15)+17*(j&15);auto at=[&](int n){return float((tile[n>>1]>>(4*(n&1)))&15);};const float a=u-i,b=v-j;
 return mix(mix(at(k),at(k+1),a),mix(at(k+17),at(k+18),a),b);
}
static void spotsIn(float x0,float y0,float x1,float y1,std::vector<Spot>& out){out.clear();if(warm())for(auto& s:spots)if(s.x>x0-2.5f*s.r&&s.x<x1+2.5f*s.r&&s.y>y0-2.5f*s.r&&s.y<y1+2.5f*s.r)out.push_back(s);}
// How far the water stands below the brim, in centimetres: a cold snap leaves only the bottom of the deep ones, a thaw fills them all.
static float missing(float damp,float melted){return 7.f*(1-smooth(damp*1.7f)*(.55f+.45f*melted));}
}
