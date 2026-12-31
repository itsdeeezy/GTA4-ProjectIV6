// Winter off means the game's own city. FusionFix hands every archive below update\ to the game and knows nothing of our switch, so with
// Enabled = 0 the flat snow on the streets, the bare trees and the rink stayed. Started with winter off we leave our own archives out where
// the game takes them in: nothing on disk is renamed, a mod manager sees no change. All three games and every way into an episode pass here.
// The archives are read in once, so a change of the switch shows at the next start; the snow of ours goes and comes at once as before.
// The web adverts lie where another mod may have its own of the same name (update\pc\textures): VIWinter\adverts.txt knows ours by size and sum,
// and only those are put aside.
namespace Dry {
static bool on=false;static int left=0;
static void(__cdecl* add)(const char*,char,int)=nullptr;
static bool ours(const char* p){
 static const char* const F[]={"iv6winter/","0_iv6trees/","0_iv6rink/","0_iv6life/"};
 if(!p)return false;char s[260];int n=0;for(;p[n]&&n<259;n++)s[n]=p[n]=='\\'?'/':char(tolower((unsigned char)p[n]));s[n]=0;
 for(const char* f:F){const char* at=strstr(s,f);if(at&&(at==s||at[-1]=='/'))return true;}return false;}
static void __cdecl taken(const char* path,char a,int b){if(ours(path)){left++;Log("winter off: %s left out",path);return;}add(path,a,b);}
// The layer for Remix (no leaves on its trees) and two setting files of gta4-rtx (weaker headlights, tree cards) are ours alone and are read
// by name, so they do get another name. The same .off as Set-Winter.ps1 uses, and back at the next start with winter on.
static void aside(const char* name,bool on,bool over=false){      // over: an .off of ours from an older version may be there and is replaced
 const std::string a=g_dir+"..\\"+name,b=a+".off";const bool here=GetFileAttributesA(a.c_str())!=INVALID_FILE_ATTRIBUTES,off=GetFileAttributesA(b.c_str())!=INVALID_FILE_ATTRIBUTES;
 if(here&&off&&!(on&&over)){Log("PROBLEM winter %s: %s and its .off are both there, nothing touched",on?"off":"on",name);return;}
 if(on?!here:!off)return;
 // Where we may not write everything stays as it is: asked before, or 0_iv6store.asi would answer the rename with a copy of its own. A rename needs the right to
 // add a file to the folder and to delete the file itself. Not FILE_DELETE_CHILD: the usual "Modify" of a Steam folder has none, and nothing was put aside (Snow1582).
 const auto may=[](const std::string& p,DWORD right,DWORD how){const HANDLE h=CreateFileA(p.c_str(),right,7,nullptr,OPEN_EXISTING,how,nullptr);return h!=INVALID_HANDLE_VALUE&&CloseHandle(h);};
 if(!may(a.substr(0,a.find_last_of('\\')),FILE_ADD_FILE,FILE_FLAG_BACKUP_SEMANTICS)||!may(on?a:b,DELETE,0)||(on&&off&&!may(b,DELETE,0))){
  Log("PROBLEM winter %s: the folder of %s is not ours to write (%lu), nothing touched",on?"off":"on",name,GetLastError());return;}
 const BOOL ok=on?MoveFileExA(a.c_str(),b.c_str(),over?MOVEFILE_REPLACE_EXISTING:0):MoveFileExA(b.c_str(),a.c_str(),0);      // one stroke: a crash leaves the old name or the new one, never both
 if(ok)Log("winter %s: %s %s",on?"off":"on",name,on?"put aside (.off)":"is back");else Log("PROBLEM winter %s: %s could not be renamed (%lu)",on?"off":"on",name,GetLastError());}
static bool same(const std::string& p,unsigned long size,unsigned long long sum){
 FILE* f=nullptr;if(fopen_s(&f,p.c_str(),"rb")||!f)return false;std::vector<BYTE> b(size+1);const size_t n=fread(b.data(),1,size+1,f);fclose(f);if(n!=size)return false;
 unsigned long long h=0xcbf29ce484222325ull;for(size_t i=0;i<n;i++)h=(h^b[i])*0x100000001b3ull;return h==sum;}
// Our Christmas adverts of the web and the television: with winter off, or Christmas or "Holiday ads" off, the game's own show from this start on.
static void adverts(const std::string& ini){
 char s[16]="";GetPrivateProfileStringA("Winter","Christmas","1",s,sizeof s,ini.c_str());
 const bool off=on||atof(s)<=0||!GetPrivateProfileIntA("Winter","VehicleAds",1,ini.c_str());
 FILE* f=nullptr;if(fopen_s(&f,(g_dir+"..\\VIWinter\\adverts.txt").c_str(),"r")||!f){if(off)Log("PROBLEM winter off: no VIWinter\\adverts.txt, our web adverts stay");return;}
 char line[160],name[80];unsigned long size;unsigned long long sum;int other=0;
 while(fgets(line,sizeof line,f)){if(sscanf_s(line,"%79s %lu %llx",name,(unsigned)sizeof name,&size,&sum)!=3||size>4u<<20||strpbrk(name,"\\/:"))continue;
  const std::string rel=std::string("update\\pc\\textures\\")+name,a=g_dir+"..\\"+rel;const bool here=GetFileAttributesA(a.c_str())!=INVALID_FILE_ATTRIBUTES;
  if(off){if(!here)continue;if(same(a,size,sum))aside(rel.c_str(),true,true);else other++;}
  else if(!here&&same(a+".off",size,sum))aside(rel.c_str(),false);}
 fclose(f);if(other)Log("winter off: %d web adverts are not ours, left alone",other);}
static void look(){
 const std::string ini=g_dir+"..\\VIWinter\\VIWinter.ini";if(GetFileAttributesA(ini.c_str())==INVALID_FILE_ATTRIBUTES)return;      // no winter package: nothing of ours to leave out
 on=GetPrivateProfileIntA("Winter","Enabled",1,ini.c_str())==0;
 // Installing over a disabled package leaves the new active file beside the previous .off.
 // Only these private names belong to us unconditionally. Keep the rights check and
 // atomic rename in aside(). The shared web directory still requires the manifest.
 const bool update=GetPrivateProfileIntA("Winter","WinterUpdate",1,ini.c_str())!=0;
 for(const char* f:{"rtx-remix\\mods\\0_IV6Winter\\mod.usda","rtx_comp\\addon_settings\\iv6_winter_trees.conf","rtx_comp\\addon_settings\\iv6_winter_lights.toml"})aside(f,on,update);
 adverts(ini);}
static void archives(){
 if(!on)return;BYTE want[15]={0x83,0xEC,0x08,0xA1,0,0,0,0,0x53,0x56,0xC6,0x44,0x24,0x0C,0x01};const DWORD held=DWORD(uintptr_t(VA(0x17AD180)));memcpy(want+4,&held,4);
 if(Site::hook(0xA95AA0,want,sizeof want,(void*)&taken,(void**)&add,"archives of the city","Winter is off, but its flat snow stays: see Settings in Winter Guide.md"))Log("winter off: started without our archives, the city is the game's own");
 else on=false;}      // the archives come in: the court and the shovels belong to them
}
