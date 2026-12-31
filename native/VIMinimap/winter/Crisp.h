// Plants without dots, and nothing the game strews on the ground while snow lies on it. FusionFix only for the shader part.
//
// 1. The game's plant shader (common/shaders/win32_30*/gta_trees.fxc) turns the texture's alpha into one of 16 dot patterns and drops
//    pixels by that pattern. Every twig edge is a little transparent after filtering, so thin twigs fall apart into single pixels that
//    jump when the camera moves. While winter is on those pixel shaders get a plain cut instead: alpha under one half is not drawn.
//    The game's own code is read, two instructions are exchanged in memory and the result is used in its place; the shader is found by
//    comparing it byte for byte with the game's own file, so nothing else (hair, fences, glass) is ever touched. Official FusionFix: cutPlace().
// 2. The game's grass (gta_grass.fxc) lies under the snow: same way, but everything is cut.
// 3. Weeds, stones and litter from procedural.dat are created polygon by polygon around the player. While winter is on none are made
//    outdoors (tags INT_* are rooms and stay). What stood there before goes when its polygon goes, as always.
// Live switch: winter_tune.txt crisp=0/1. Winter off = the game as it was.
namespace Crisp {
typedef HRESULT(__stdcall* Set)(IDirect3DDevice9*,IDirect3DPixelShader9*);
static bool watch=false;static Set og=nullptr;static bool live=false,plant=false;static float cutAt=.5f;
struct Row{IDirect3DPixelShader9* from;IDirect3DPixelShader9* to;SceneFocus::Kind kind;};
static Row row[8192]={};static int known=0,changed=0,failed=0;
struct Code{std::vector<DWORD> was,now;};static std::vector<Code> code;

// the shader with the plain cut, or nothing when it is not one that dots by texture alpha
static std::vector<DWORD> cut(const std::vector<DWORD>& d,float at){
 std::vector<DWORD> o;size_t n=d.size(),first=0,src=0,tl=0;DWORD al=0xffffffff;
 for(size_t i=1;i<n;){
  const DWORD t=d[i],op=t&0xffff;
  if(op==0xffff)break;
  if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}
  const size_t len=(t>>24)&15;if(i+len>=n)return o;
  if(op==31&&!first)first=i;
  if(op==66&&al==0xffffffff){if(len<3||(d[i+3]&0x7ff)!=0)return o;al=d[i+1]&0x7ff;}
  else if(op==95&&len>=3&&(d[i+3]&0x7ff)==10){if(!src)return o;tl=i;}
  else if(op==65&&tl){                                                          // texkill: the compare with the pattern stands right before it
   const size_t c=tl+4;if(!first||c+5!=i||(d[c]&0xffff)!=88||(d[c+1]&0x7ff)!=(d[i+1]&0x7ff))return o;
   o.assign(d.begin(),d.begin()+first);const float k[4]={-at,0,0,0};DWORD f[4];memcpy(f,k,16);
   const DWORD def[6]={81|(5u<<24),0xA00F00C8,f[0],f[1],f[2],f[3]};o.insert(o.end(),def,def+6);                       // def c200, -at, 0, 0, 0
   o.insert(o.end(),d.begin()+first,d.begin()+c);const DWORD add[5]={2|(3u<<24),d[c+1],d[src+2],0xA00000C8,0};o.insert(o.end(),add,add+5);   // add rK, alpha, c200.x; nop
   o.insert(o.end(),d.begin()+i,d.end());return o;
  }
  else if(al!=0xffffffff&&len>=1&&op!=31&&op!=81){
   if(!src&&(op==1||op==5)&&(d[i+2]&0x7ff)==al&&((d[i+2]>>16)&255)==255&&((d[i+2]>>28)&7)==0)src=i;                    // mov / mul from alpha
   if((d[i+1]&0x7ff)==al&&((d[i+1]>>28)&7)==0&&(d[i+1]&0x80000)&&!tl)return std::vector<DWORD>();                      // alpha is overwritten before the cut
  }
  i+=1+len;
 }
 return std::vector<DWORD>();
}
// Official FusionFix 5.1 brings its own plant shaders: the pattern comes from the pixel's place (vPos), not from the dot texture, and "add rK, -pattern, alpha"
// stands right before texkill rK. Two of its shaders are ours to change; its shadow shaders cut plainly at one half already.
//  A (one target, plants in mirrors and water): alpha is raised by a constant, then dotted. The add compares with our cut instead, raised by the same constant.
//  B (four targets, the picture itself): alpha times c221.w against a fixed number, then dots only while a tree fades in or out. c221.w is the player's setting
//    "Tree Alpha" (PC .625, PC+ 1, Console 4): the cut lies at .5, .31 or .08 of the picture's alpha. Our twigs and Smooth.h are made for .5, so .5 it is; the fade stays.
static std::vector<DWORD> cutPlace(const std::vector<DWORD>& d,float at){
 const std::vector<DWORD> no;size_t first=0,kill=0,before=0,tex_=0,gain=0,pattern=0,test=0;std::unordered_map<DWORD,size_t> def;
 for(size_t i=1;i<d.size()&&!kill;){
  const DWORD t=d[i],op=t&0xffff;if(op==0xffff)return no;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const size_t len=(t>>24)&15;if(i+len>=d.size())return no;
  if(op==31){if(!first)first=i;}
  else if(op==81)def[d[i+1]&0x7ff]=i;
  else if(op==65)kill=i;
  else{
   if(op==66){if(tex_||len!=3||(d[i+3]&0x7ff)!=0)return no;tex_=i;}
   else if(tex_&&op==5&&len==3&&!gain&&!test&&(d[i+1]&0xf0000)==0x80000&&(d[i+1]&0x7ff)==(d[tex_+1]&0x7ff)&&(d[i+2]&0x7ff)==(d[tex_+1]&0x7ff)&&(d[i+2]>>16&255)==255)gain=i;       // mul rA.w, rA.w, constant
   else if(tex_&&op==2&&len==3&&!test&&!pattern&&(d[i+2]&0x7ff)==(d[tex_+1]&0x7ff)&&(d[i+2]>>16&255)==255)test=i;                                                            // add rT, rA.w, -constant
   else if(op==9)pattern=i;
   before=i;}
  i+=1+len;
 }
 if(!first||!kill||!tex_||!gain||!pattern||before+4!=kill||(d[before]&0xffff)!=2||(d[before]>>24&15)!=3||(d[before+1]&0x7ff)!=(d[kill+1]&0x7ff)||(d[before+2]&0x7ff)!=(d[pattern+1]&0x7ff)||(d[before+2]>>24&15)!=1)return no;
 auto constant=[](DWORD s){return (s>>28&7)==2&&!(s>>11&3);};if(!constant(d[gain+3]))return no;
 std::vector<DWORD> o(d);float k[4]={-at,1,0,0};
 if(!test){                                                                    // A
  auto q=def.find(d[gain+3]&0x7ff);if(q==def.end()||(d[before+3]&0x7ff)!=(d[tex_+1]&0x7ff)||(d[before+3]>>16&255)!=255)return no;float up;memcpy(&up,&d[q->second+2+(d[gain+3]>>16&3)],4);if(!(up>.2f&&up<8))return no;
  k[0]=-std::min(at*up,.996f);o[before+2]=0xA00000C8;                                                                    // add rK, c200.x, alpha
 }else{                                                                        // B
  if(!constant(d[test+3])||(d[gain+3]&0x7ff)!=221||(d[test+3]>>24&15)!=1)return no;o[gain+3]=0xA05500C8;o[test+3]=0xA00000C8;      // alpha as it is; add rT, alpha, c200.x
 }
 DWORD f[4];memcpy(f,k,16);const DWORD add[6]={81|(5u<<24),0xA00F00C8,f[0],f[1],f[2],f[3]};o.insert(o.begin()+first,add,add+6);return o;
}
// the same shader, but nothing of it is drawn
static std::vector<DWORD> none(const std::vector<DWORD>& d){
 std::vector<DWORD> o;for(size_t i=1;i<d.size();){
  const DWORD t=d[i],op=t&0xffff;if(op==0xffff)return o;
  if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}
  if(op!=31&&op!=81&&op!=48&&op!=47){
   o.assign(d.begin(),d.begin()+i);const float k=-1;DWORD f;memcpy(&f,&k,4);
   const DWORD add[11]={81|(5u<<24),0xA00F00C8,f,f,f,f,1|(2u<<24),0x800F001F,0xA00000C8,65|(1u<<24),0x800F001F};         // def c200, -1; mov r31, c200.x; texkill r31
   o.insert(o.end(),add,add+11);o.insert(o.end(),d.begin()+i,d.end());return o;}
  i+=1+((t>>24)&15);}
 return o;
}
static void read(const std::string& path,float at){
 FILE* f=fopen(path.c_str(),"rb");if(!f)return;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<BYTE> b(n>0?n:0);const bool ok=n>0&&fread(b.data(),1,n,f)==size_t(n);fclose(f);if(!ok)return;
 for(long i=0;i+16<n;i++){
  if(b[i]!=0||b[i+1]!=3||b[i+2]!=0xff||b[i+3]!=0xff)continue;
  std::vector<DWORD> d;bool end=false;long at4=i;
  auto take=[&](size_t k){while(k--&&at4+4<=n){DWORD v;memcpy(&v,&b[at4],4);d.push_back(v);at4+=4;}};
  take(1);while(at4+4<=n&&d.size()<4096){DWORD t;memcpy(&t,&b[at4],4);const DWORD op=t&0xffff;if(t==0x0000ffff){take(1);end=true;break;}if(op==0xfffe)take(1+((t>>16)&0x7fff));else if(op>95&&op!=0xfffd)break;else take(1+((t>>24)&15));}
  if(!end)continue;
  bool have=false;for(auto& c:code)if(c.was==d){have=true;break;}
  if(have)continue;
  Code c;c.now=at>1?none(d):cut(d,at);if(c.now.empty()&&at<=1)c.now=cutPlace(d,at);if(!c.now.empty()){c.was.swap(d);code.push_back(std::move(c));}
 }
}
static void files(){
 for(const char* root:{"common\\shaders\\","update\\common\\shaders\\"}){
  WIN32_FIND_DATAA w;HANDLE h=FindFirstFileA((std::string(root)+"win32_30*").c_str(),&w);if(h==INVALID_HANDLE_VALUE)continue;
  do{if(w.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){const std::string p=std::string(root)+w.cFileName+"\\";read(p+"gta_trees.fxc",cutAt);read(p+"gta_grass.fxc",4.f);}}while(FindNextFileA(h,&w));
  FindClose(h);
 }
}
static void learn(IDirect3DDevice9* d,IDirect3DPixelShader9* p,Row& r){
 r.from=p;r.to=nullptr;known++;UINT n=0;if(FAILED(p->GetFunction(nullptr,&n))||n<64||n>65536)return;
 r.kind=SceneFocus::identify(p,n);
 bool size=false;for(auto& c:code)if(c.was.size()*4==n){size=true;break;}
 if(!size)return;
 std::vector<DWORD> b(n/4);if(FAILED(p->GetFunction(b.data(),&n)))return;
 for(auto& c:code)if(c.was==b){if(SUCCEEDED(d->CreatePixelShader(c.now.data(),&r.to))&&r.to){p->AddRef();changed++;}else{r.to=nullptr;failed++;}return;}
}
static HRESULT __stdcall hk(IDirect3DDevice9* d,IDirect3DPixelShader9* p){
 if((live||watch)&&p){unsigned i=(unsigned(size_t(p))>>4)*2654435761u>>19;while(row[i].from&&row[i].from!=p)i=(i+1)&8191;
  if(!row[i].from&&known<6000)learn(d,p,row[i]);
  SceneFocus::pending=row[i].kind;
  plant=live&&row[i].from&&row[i].to;if(plant)p=row[i].to;}else {plant=false;SceneFocus::pending=SceneFocus::Other;}
 return og(d,p);
}

// --- strewn objects: uint32 make(this, polygon) returns how many it placed; the polygon's material tag is the byte at +0x4d
typedef unsigned(__fastcall* Make)(void*,void*,BYTE*);static Make makeOg=nullptr;static volatile LONG kept=0,made=0;static bool room[256]={};
static volatile bool bare=true;
static unsigned __fastcall make(void* self,void* e,BYTE* poly){
 if(bare&&poly&&!room[poly[0x4d]]){InterlockedIncrement(&kept);return 0;}
 InterlockedIncrement(&made);return makeOg(self,e,poly);
}
static void rooms(){                                        // the game numbers the tags in the order they first appear in its own table
 const char* p="common\\data\\materials\\procedural.dat";FILE* f=fopen(p,"r");if(!f)return;char s[512],name[64];bool in=false;std::vector<std::string> tag;
 while(fgets(s,512,f)){if(s[0]=='#')continue;if(strstr(s,"DATA_START")){in=true;continue;}if(strstr(s,"DATA_END")){in=false;continue;}
  if(!in||sscanf(s,"%63s",name)!=1)continue;size_t i=0;while(i<tag.size()&&tag[i]!=name)i++;if(i==tag.size())tag.push_back(name);}
 fclose(f);
 // checked against the table in memory: every object row carries its tag's number
 const BYTE* g=(const BYTE*)GetModuleHandleA(nullptr)+0x16c8fb0-0x400000;const int rows=*(const int*)(g+4);int ok=0,bad=0;
 for(size_t i=0;i<tag.size()&&i<255;i++){const int k=*(const int*)(g+0x5c10+i*8);if(k>=0&&k<rows){if(*(const int*)(g+8+k*0x44)==int(i))ok++;else bad++;}}
 if(bad||!ok){Log("winter ground objects: tag table not as expected (%d fit, %d not), left alone",ok,bad);memset(room,1,sizeof(room));return;}
 int n=0;for(size_t i=0;i<tag.size()&&i<255;i++)if(tag[i].compare(0,4,"INT_")==0){room[i]=true;n++;}
 Log("winter ground objects: %d tags, %d of them rooms, %d object rows",int(tag.size()),n,rows);
}
static bool asked(){                                         // before the script has spoken: what the player's settings say, so the first streets are bare too
 static int is=-1;if(is<0){is=0;if(FILE* f=fopen("VIWinter\\VIWinter.ini","r")){char l[256];while(fgets(l,256,f)){int v=0;if(sscanf(l," Enabled = %d",&v)==1){is=v==1;break;}}fclose(f);}}return is==1;}
static void tick(IDirect3DDevice9* d,bool on,bool wanted){                 // every frame, render thread
 static bool first=true;bare=wanted;live=on;
 if(first){first=false;
  static const BYTE sig[]={0x51,0x89,0x0c,0x24,0xe8};
  __try{const BYTE* a=Site::at(0xC0A800);if(!IsBadReadPtr(a,22)&&(a[0]==0xE9||a[21]==0x8b)?Site::hook(0xC0A800,sig,5,(void*)&make,(void**)&makeOg,"winter ground objects","Summer litter and weeds stay in the snow"):Site::back(0xC0A800,"winter ground objects","Summer litter and weeds stay in the snow"))Log("winter ground objects: ready");}
  __except(EXCEPTION_EXECUTE_HANDLER){Log("winter ground objects: fault");}
 }
 static int wait=0;if(makeOg&&wait>=0&&++wait>120){wait=-1;__try{rooms();}__except(EXCEPTION_EXECUTE_HANDLER){memset(room,1,sizeof(room));}}
 watch=(T_sceneFocus>.5f||T_sceneMotion>.5f)&&T_off<.5f&&stamp&&GetTickCount()-stamp<2500&&!IsRemix();
 if(!IsRemix()&&(on||watch)&&!og){
  files();void** vt=*(void***)d;if((code.empty()&&!watch)||MH_CreateHook(vt[107],(void*)&hk,(void**)&og)!=MH_OK||MH_EnableHook(vt[107])!=MH_OK){og=(Set)vt[107];Log("winter plants: %u shader versions, no hook",unsigned(code.size()));}
  else Log("winter plants: %u shader versions with dots read",unsigned(code.size()));
 }
 static UINT n=0;if(++n%1800==0)Log("winter plants: %d of %d pixel shaders cut clean, %d failed; ground objects kept back on %ld polygons, made on %ld",changed,known,failed,kept,made);
}
}
