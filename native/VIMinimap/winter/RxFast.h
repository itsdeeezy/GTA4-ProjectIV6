// Ray tracing: a few of Remix' own settings, changed only for as long as it is winter and put back afterwards. The player's files are never written.
// RtxFogGrid: the grid that carries fog and light shafts costs the same whether anyone sees it or not. gta4-rtx's own settings ask for a grid four times finer than Remix' standard; in falling
//  snow nobody can tell it from one half as fine (1.3 ms, 22 Dec 2026; nothing to be measured on 24 Dec, Snow1132). 0 = leave it.
// RtxRays: share of the pixels that get rays of their own (sparse rendering), 0 = leave it. .6 instead of .85: 1.3 and 1.5 ms of card time (Snow1134, to and fro), 1.1 (Snow1132).
//  A figure in user.conf is the player's own choice in Remix' menu: RtxRays and RtxLeafMaps, which count without being asked for, leave it alone.
// RtxCache: 1 = the radiance cache in its medium quality, .9 ms (Snow1132 and Snow1134).
// RtxCard: 8 or 12 = for a graphics card with that many GB: a coarser radiance cache. The same number makes the rooms behind windows (RoomsRtx.h) and the fine cars and people (Detail.h) end earlier. 0 = leave it.
// RtxLeafMaps: 1 = opacity maps as in Remix. 0 = none: they held 0.4 to 1.5 GB and no time was to be gained from them
//  (Snow1134). They are switched off, never given a smaller store: that emptied it and it did not fill again in the same game (Snow1133). Remix takes on 5000 requests a game and none after that.
namespace RxFast {
struct Knob{const char* key;float usual;bool flag,looked,mine,set;float own,now;};      // usual: what Remix takes when no file names it; mine: named in user.conf, which wins over everything but the same layer
static Knob knobs[]={{"rtx.volumetrics.froxelGridResolutionScale",0},{"rtx.sparseRendering.samplingRate",0},{"rtx.opacityMicromap.enable",1,true},{"rtx.neuralRadianceCache.qualityPreset",2}};
static bool find(const char* file,const char* key,float& v){
 bool hit=false;if(FILE* fp=fopen(file,"r")){char line[2048];const size_t n=strlen(key);while(fgets(line,sizeof line,fp))if(!strncmp(line,key,n)&&(line[n]==' '||line[n]=='='||line[n]=='\t'))if(char* e=strchr(line,'=')){for(e++;*e==' '||*e=='\t';)e++;v=*e=='T'||*e=='t'?1.f:(float)atof(e);hit=true;}fclose(fp);}return hit;
}
static void ask(Knob& k,bool on,float want){      // on: want counts, else the player's own again
 if(!on&&!k.set)return;
 const float v=on?want:k.own;if(k.set==on&&k.now==v)return;char b[40];if(k.flag)sprintf(b,"%s%s",k.mine?"user ":"",v>.5f?"True":"False");else sprintf(b,"%s%g",k.mine?"user ":"",v);k.set=on;k.now=v;Log("ray tracing setting %s = %s -> %d",k.key,b,int(g_rx->SetConfigVariable(k.key,b)));
}
static void look(Knob& k){if(!k.looked){k.looked=true;k.own=k.usual;find("rtx.conf",k.key,k.own);k.mine=find("user.conf",k.key,k.own);}}
// gta4-rtx 1.7.3 and 1.8.0 skip hex lists in addon .conf files. Send the two
// tree categories once on Remix's derived layer. Like the tree archive, they
// last until restart. [Winter] RtxTreeHashes=0 leaves the installed lists alone.
static int treeHashCount(const char* p){
 int n=0;
 for(;;){
  p+=strspn(p," \t");
  // Remix uses stoull. Never forward a partial or malformed hash.
  if(strncmp(p,"0x",2)||strspn(p+2,"0123456789abcdefABCDEF")!=16)return 0;
  ++n;p+=18;p+=strspn(p," \t");
  if(!*p)return n;
  if(*p++!=',')return 0;
 }
}
static void treeHashes(){
 if(!GetPrivateProfileIntA("Winter","RtxTreeHashes",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str()))return;
 FILE* fp=fopen((g_dir+"..\\rtx_comp\\addon_settings\\iv6_winter_trees.conf").c_str(),"r");
 if(!fp)return; // Dry.h sets this file aside with winter off
 char line[4096];
 while(fgets(line,sizeof line,fp)){
  if(!strchr(line,'\n')&&!feof(fp))break;
  line[strcspn(line,"\r\n")]=0;
  char* v=strstr(line," = ");if(!v)continue;*v=0;v+=3;
  if(strcmp(line,"rtx.cardNormalsTextures")&&strcmp(line,"rtx.disableBackfacecullingTextures"))continue;
  const int count=treeHashCount(v);
  if(count)Log("winter trees: queued %d hashes for %s -> %d",count,line,int(g_rx->SetConfigVariable(line,v)));
  else Log("winter trees: skipped invalid hash list for %s",line);
 }
 fclose(fp);
}
static void update(bool active){
 if(!g_rx||!g_rx->SetConfigVariable)return;static float fog=-1;static float had[5]={-1,-1,-1,-1,-1};const float is[5]={float(active),T_rxcard,T_rxrays,T_rxcache,T_rxmaps};if(!memcmp(had,is,sizeof is))return;memcpy(had,is,sizeof is);
 static bool treesRead=false;if(active&&!treesRead){treesRead=true;treeHashes();}
 if(fog<0){char s[16]="";GetPrivateProfileStringA("Winter","RtxFogGrid","8",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());fog=std::max(0.f,(float)atof(s));}
 for(Knob& k:knobs)look(k);const bool small_=active&&T_rxcard>0&&T_rxcard<14;const float fine=T_rxcard<10;
 // only ever cheaper than what the player has, and only where a figure of theirs is known
 auto less=[&](Knob& k,bool on,float want){ask(k,on&&k.own>want,want);};
 ask(knobs[0],active&&knobs[0].mine&&knobs[0].own>0&&fog>knobs[0].own,fog);      // as ever: only against a figure in user.conf
 less(knobs[1],active&&T_rxrays>=.0625f&&!knobs[1].mine,T_rxrays);less(knobs[2],active&&T_rxmaps<.5f&&!knobs[2].mine,0);const bool coarse=active&&T_rxcache>.5f;less(knobs[3],small_||coarse,fine&&small_||coarse?0.f:1.f);
}
}
