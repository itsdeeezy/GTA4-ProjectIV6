// Is the building under a snow cap or a garland there? Right after a jump or a fast drive the game has not streamed every building in, and
// what lies or hangs on it would float. owners.bin (tools/winter/city/owners.py) names the building under every snow section and every
// decoration, and its far model. A building counts as there when the game holds the data of either one. Only memory is read, no natives,
// each building twice a second at most and only while something near the camera asks for it.
namespace Standing {
struct Name{char near_[24],far_[24];};struct Row{int a=-2,b=-2;DWORD at=0;};
static std::vector<Name> names;static std::vector<Row> rows;static std::vector<unsigned char> there;      // there: also read by the decor worker
static std::vector<unsigned short> sections,spots;static bool tried=false,blind=false;static unsigned asked=0,found=0,missing=0;static DWORD now=0;
static void load(){
 tried=true;FILE* fp=open("owners.bin");if(!fp)return;UINT h[4]={};
 bool ok=fread(h,4,4,fp)==4&&h[0]==0x4e574f56&&h[1]&&h[1]<65536&&h[2]<90000&&h[3]<1000000;
 if(ok){names.resize(h[1]);sections.resize(h[2]*2);spots.resize(h[3]);
  ok=fread(names.data(),sizeof(Name),h[1],fp)==h[1]&&fread(sections.data(),2,sections.size(),fp)==sections.size()&&fread(spots.data(),2,h[3],fp)==h[3];}
 fclose(fp);for(auto& n:names)n.near_[23]=n.far_[23]=0;for(auto v:sections)ok&=v<names.size();for(auto v:spots)ok&=v<names.size();
 if(!ok){names.clear();sections.clear();spots.clear();}
 rows.resize(names.size());there.assign(names.size(),1);Log("buildings under snow and lights: %u, ready %d",UINT(names.size()),ok);
}
static int find(const char* s){int id=-1;if(!*s)return -1;__try{typedef void*(__cdecl* Get)(const char*,int*);if(!((Get)VA(0x9DC6F0))(s,&id))id=-1;}__except(EXCEPTION_EXECUTE_HANDLER){id=-1;}return id;}
// Slots of a model: +4 is its physics (only things that can move have one, a building's collision lies in the map's own files), +8 the breakable
// model, +12 the holder of the plain model. The game's own drawing code asks +8, then what +12 points to (0x8DD1D5); +4 called four of five houses missing.
static bool held(int id){if(id<0||id>65535)return false;__try{BYTE* m=((BYTE**)VA(0x1295CD8))[id];if(!m)return false;if(*(void**)(m+8))return true;void** p=*(void***)(m+12);return p&&*p;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static bool ok(UINT i){
 if(!i||i>=rows.size()||blind)return true;Row& r=rows[i];
 if(now-r.at>500||!r.at){
  const bool first=r.a==-2;if(first||now-r.at>60000){r.a=find(names[i].near_);r.b=find(names[i].far_);}      // model numbers change with the episode
  r.at=now|1;asked++;const bool known=r.a>=0||r.b>=0,is=!known||held(r.a)||held(r.b);if(known&&is)found++;if(!is)missing++;there[i]=is;
  if(asked==3000&&!found){blind=true;Log("buildings under snow and lights: nothing readable, check off");}
 }
 return there[i]!=0;
}
static bool section(UINT id){return id*2+1>=sections.size()||ok(sections[id*2])||(sections[id*2+1]&&ok(sections[id*2+1]));}
static void step(){if(!tried)load();now=GetTickCount();}
static void report(){static unsigned a=0,m=0;if(asked!=a)Log("buildings asked %u, not there %u",asked-a,missing-m);a=asked;m=missing;}
}
