// The wind side of the trees. The game stands its trees in the city at any bearing, so snow blown onto one side of a trunk would face everywhere. Our trees
// carry the band twice, at two bearings, first and last in the triangle list: | band 0 | tree | band 1 |. A draw of the whole list becomes one draw of
// "band 0 + tree" or "tree + band 1", whichever lies nearer to the wind side: no draw more than before, and the other band costs nothing.
// Off (VIWinter.ini TreeWind = 0, tune turn=0): always band 0. Made by tools/winter/trees (turn.py, shedbake.py -> treeturn.bin).
namespace Turn {
struct Kind{UINT a,b;};
static std::unordered_map<UINT64,Kind> kinds;static UINT want[64]={};static float k[2][2]={};static UINT chosen[2]={};static bool wind=true;
static void load(){
 static bool read_=false;if(read_)return;read_=true;FILE* fp=open("treeturn.bin");if(!fp)return;UINT n=0,q[4];float a[2]={};
 if(fread(&n,4,1,fp)==1&&fread(a,4,2,fp)==2&&n<500)while(n--&&fread(q,4,4,fp)==4)if(q[2]+q[3]<q[1]){kinds[UINT64(q[0])<<32|q[1]]={q[2],q[3]};want[(q[1]>>5)&63]|=1u<<(q[1]&31);}
 fclose(fp);for(int i=0;i<2;i++){k[i][0]=cosf(a[i]);k[i][1]=sinf(a[i]);}
 if(FILE* f=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,f)){int v=0;if(sscanf(l," TreeWind = %d",&v)==1){wind=v!=0;break;}}fclose(f);}
 g_turnOn=!kinds.empty();Log("trees: wind side for %u kinds, %s",UINT(kinds.size()),wind?"on":"off");
}
// x y: the tree's own x axis in the world. How far band i lies towards the wind side: cos(yaw + bearing - wind)
static bool first=false;      // RTX: gta4-rtx keeps one shape for all trees of a kind, read from the start of the list: always band 0
static int side(float x,float y){return !first&&(Options::configured()||wind)&&T_turn>.5f&&x*k[1][0]-y*k[1][1]>x*k[0][0]-y*k[0][1];}
// a shaken tree draws its parts one by one: the band that goes with them
static bool band(UINT nv,UINT pc,float x,float y,UINT& from,UINT& count){auto q=kinds.find(UINT64(nv)<<32|pc);if(q==kinds.end())return false;const int i=side(x,y);from=i?pc-q->second.b:0;count=i?q->second.b:q->second.a;return count>0;}
// Test only (tune mark > 0): where the game really stands its trees, once for each, to be held against the placement tables
static void where(IDirect3DDevice9* d,UINT nv){static std::unordered_map<UINT64,char> seen;if(T_mark<.5f||seen.size()>=160)return;float m[16];if(SetVSCF_og)memcpy(m,g_vsc[0],64);else if(FAILED(d->GetVertexShaderConstantF(0,m,4)))return;
 if(seen.emplace(UINT64(UINT(int(floorf(m[12]*4))))<<32|UINT(int(floorf(m[13]*4))),1).second)Log("tree at %.2f %.2f %.2f x axis %.3f %.3f verts %u",m[12],m[13],m[14],m[0],m[1],nv);}
static bool cut(IDirect3DDevice9* d,UINT nv,UINT& si,UINT& pc){
 if(!(want[(pc>>5)&63]>>(pc&31)&1))return false;auto q=kinds.find(UINT64(nv)<<32|pc);if(q==kinds.end())return false;
 where(d,nv);float at[4];if(SetVSCF_og)memcpy(at,g_vsc[0],16);else if(FAILED(d->GetVertexShaderConstantF(0,at,1)))at[0]=1,at[1]=0;
 const int i=side(at[0],at[1]);chosen[i]++;if(i)si+=3*q->second.a;pc-=i?q->second.a:q->second.b;return true;
}
static void report(){if(chosen[0]+chosen[1])Log("trees: wind side, %u draws with the first band, %u with the second",chosen[0],chosen[1]);chosen[0]=chosen[1]=0;}
}
