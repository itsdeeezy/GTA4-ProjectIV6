// QA runs only (winter_test.flag): when our share of one frame takes longer than 2.5 ms, one line in the log says which part it was.
// Every 10 s two more lines: what each part costs in a mean frame, on the game's thread and (FusionFix) on the graphics card.
static const char* lapName[64];static double lapMs[64],lapAt=0;static int laps=0,lapQa=-1;
#ifdef LAP_LAB                                            // the lab counts what the thread really worked, not when Windows gave the core to somebody else, and keeps every frame
static double lapClock(){static double per=0;auto now=[]{ULONG64 c=0;QueryThreadCycleTime(GetCurrentThread(),&c);return double(c);};if(!per){const ULONG64 a=__rdtsc();const double t=nowMs();while(nowMs()-t<200);per=double(__rdtsc()-a)/(nowMs()-t);}return now()/per;}
static std::map<std::string,std::vector<float>> lapEach[2];
#else
static double lapClock(){return nowMs();}
#endif
struct LapSum{const char* name;double ms,most;int n;};static LapSum lapSum[2][64];static int lapSums[2]={},lapFrames=0,lapCards=0;static double lapAll=0;
static void lapAdd(int k,const char* name,double ms){
#ifdef LAP_LAB
 lapEach[k][name].push_back(float(ms));
#endif
 int i=0;while(i<lapSums[k]&&strcmp(lapSum[k][i].name,name))i++;if(i==64)return;if(i==lapSums[k])lapSum[k][lapSums[k]++]={name,0,0,0};auto& s=lapSum[k][i];s.ms+=ms;s.most=std::max(s.most,ms);s.n++;}
// The card writes down the time at every mark; the answers are fetched some frames later and never waited for.
struct LapCard{IDirect3DQuery9 *whole=nullptr,*hz=nullptr,*at[40]={};const char* name[40];int n=0,state=0;};static LapCard lapCard[8],*lapNow=nullptr;static IDirect3DDevice9* lapDev=nullptr;static int lapTurn=0;
static void lapLose(){for(auto& c:lapCard){auto off=[](IDirect3DQuery9*& q){if(q)q->Release();q=nullptr;};off(c.whole);off(c.hz);for(auto& q:c.at)off(q);c.n=c.state=0;}lapNow=nullptr;lapDev=nullptr;}
static void lapMark(const char* name){LapCard& c=*lapNow;if(c.n>=40)return;if(!c.at[c.n]&&FAILED(lapDev->CreateQuery(D3DQUERYTYPE_TIMESTAMP,&c.at[c.n])))return;c.name[c.n]=name;c.at[c.n++]->Issue(D3DISSUE_END);}
static void lapOpen(){
 IDirect3DDevice9* d=Raw::to;if(!d)return;if(lapDev&&lapDev!=d)lapLose();lapDev=d;
 for(auto& c:lapCard)if(c.state==1){BOOL bad=TRUE;UINT64 hz=0,t[40];if(c.whole->GetData(&bad,sizeof bad,0)!=S_OK||c.hz->GetData(&hz,8,0)!=S_OK)continue;bool all=true;for(int i=0;i<c.n&&all;i++)all=c.at[i]->GetData(&t[i],8,0)==S_OK;if(!all)continue;c.state=0;
  if(bad||!hz||c.n<2||t[c.n-1]<t[0])continue;for(int i=1;i<c.n;i++)lapAdd(1,c.name[i],1000.*double(t[i]-t[i-1])/double(hz));lapAdd(1,"ALL",1000.*double(t[c.n-1]-t[0])/double(hz));lapCards++;}
 LapCard& c=lapCard[lapTurn++&7];if(c.state)return;
 if((!c.whole&&FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT,&c.whole)))||(!c.hz&&FAILED(d->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ,&c.hz))))return;
 c.n=0;c.whole->Issue(D3DISSUE_BEGIN);lapNow=&c;lapMark("");
}
static void lapShut(){if(!lapNow)return;lapNow->hz->Issue(D3DISSUE_END);lapNow->whole->Issue(D3DISSUE_END);lapNow->state=1;lapNow=nullptr;}
static const char* volatile step="nothing yet";      // the last part that was finished; a fault says it in the log
static void lap(const char* what){
 step=what?what:"start of the picture";
 if(!lapQa||T_mute>.5f)return;if(lapQa<0){lapQa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;if(!lapQa)return;}
 const double t=lapClock();if(!what)laps=0;else if(laps<64){lapName[laps]=what;lapMs[laps++]=t-lapAt;}
 if(what){if(lapNow)lapMark(what);else if(!strcmp(what,"first shaders"))lapOpen();if(!strcmp(what,"state"))lapShut();}
 lapAt=lapClock();
}
static int lapMarkNo=0;                                    // the tune word mark at the time: a new mark closes the count, so a short step has its own figures
static void lapReport(){                                   // biggest first
 for(int k=0;k<2;k++){const int n=lapSums[k],F=std::max(1,k?lapCards:lapFrames);std::sort(lapSum[k],lapSum[k]+n,[](const LapSum& a,const LapSum& b){return a.ms>b.ms;});if(!n)continue;char line[900];int w=k?sprintf(line,"our cost on the card, ms a frame:"):sprintf(line,"our cost on the game's thread, ms a frame: ALL %.3f,",lapAll/F);
  for(int i=0;i<n&&w<820;i++)if(lapSum[k][i].ms/F>=.002)w+=sprintf(line+w," %s %.3f (%.1f),",lapSum[k][i].name,lapSum[k][i].ms/F,lapSum[k][i].most);Log("%s %d frames, mark %d",line,F,lapMarkNo);}
 lapSums[0]=lapSums[1]=lapFrames=lapCards=0;lapAll=0;
}
static void lapEnd(double all){
 if(T_mute>.5f){lapShut();laps=0;return;}      // tune word "mute": the test clocks are off, as in a player's game
 if(lapQa<1||!laps){laps=0;return;}lapShut();static DWORD told=0;lapFrames++;lapAll+=all;double sum=0;for(int i=0;i<laps;i++){sum+=lapMs[i];lapAdd(0,lapName[i],lapMs[i]);}lapAdd(0,"before and after",all-sum);
 if(!told)told=GetTickCount();else if(lapMarkNo!=int(T_mark)){told=GetTickCount();lapReport();lapMarkNo=int(T_mark);}else if(GetTickCount()-told>10000){told=GetTickCount();lapReport();}
 static int said=0,saidIn=-1;if(saidIn!=int(T_mark)){saidIn=int(T_mark);said=0;}if(all<2.5||said>=400){laps=0;return;}said++;char line[600];int n=sprintf(line,"slow frame %d: %.2f ms",int(frame),all);
 for(int i=0;i<laps;i++)if(lapMs[i]>=.25&&n<520)n+=sprintf(line+n,", %s %.2f",lapName[i],lapMs[i]);if(all-sum>.25)sprintf(line+n,", before and after %.2f",all-sum);laps=0;Log("%s",line);
}
// QA runs only: the words "shadow=N" (0..4) in winter_test.flag. The settings on this PC hold shadow quality 0 and are read AFTER the start option -shadowquality, so that option does
// nothing. The four places that draw with the quality (tile size, cascade distances, texture memory of the lamp shadows, "2 or more") get a number of ours to read; the setting itself
// is never written, so the menu shows and the game saves what was there. Called from DllMain, before the game makes its shadow pictures. Without the words nothing is touched.
static int testShadow=-1;
static void shadowWord(){
 char b[256]={};HANDLE f=CreateFileA("winter_test.flag",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);if(f==INVALID_HANDLE_VALUE)return;DWORD n=0;ReadFile(f,b,255,&n,nullptr);CloseHandle(f);
 const char* w=strstr(b,"shadow=");if(!w||w[7]<'0'||w[7]>'4')return;const int want=w[7]-'0';
 static const struct{DWORD at;BYTE op[2];}site[4]={{0x92D2D0,{0x8B,0x0D}},{0x92BD7D,{0x8B,0x0D}},{0x9322EF,{0xCC,0xA1}},{0x925290,{0x83,0x3D}}};      // the address read follows at +2
 for(auto& s:site){const BYTE* p=(BYTE*)VA(s.at);if(p[0]!=s.op[0]||p[1]!=s.op[1]||*(const DWORD*)(p+2)!=(DWORD)VA(0x1160EAC)){Log("PROBLEM test word shadow=%d: the code at %X is not the game's own, nothing changed",want,s.at);return;}}
 testShadow=want;
 for(auto& s:site){BYTE* p=(BYTE*)VA(s.at)+2;DWORD was=0;if(!VirtualProtect(p,4,PAGE_EXECUTE_READWRITE,&was)){Log("PROBLEM test word shadow=%d: %X could not be changed",want,s.at);return;}
  *(DWORD*)p=DWORD(uintptr_t(&testShadow));VirtualProtect(p,4,was,&was);FlushInstructionCache(GetCurrentProcess(),p,4);}
 Log("test word shadow=%d: the game draws its shadows with this quality, the saved setting stays",want);
}
// How large the game's sun shadows really are: menu quality 0 off, 1..4 = tiles of 256, 512, 1024, 2048, four side by side. With FusionFix HighResolutionShadows = 1
// the texture is twice as wide and high as the game believes. Quality 0 = no sun shadows at all, so pictures of such a run say nothing about them.
static void sunShadows(){
 static int tile=-1;static IDirect3DTexture9* had=nullptr;if(lapQa<1||!g_exeOk)return;if(testShadow>=0&&T_shq>=0)testShadow=std::min(4,int(T_shq));      // winter_tune shq= changes it while the game runs
 __try{
  const int t=*(volatile int*)VA(0x11A1BD8);BYTE* rt=*(BYTE**)VA(0x11A1B90);IDirect3DTexture9* tx=rt?*(IDirect3DTexture9**)(rt+0x34):nullptr;if(t==tile&&tx==had)return;tile=t;had=tx;
  D3DSURFACE_DESC q={};if(tx)tx->GetLevelDesc(0,&q);Log("sun shadows: menu quality %d, test word %d, tile %d, texture %u x %u, format %d",*(volatile int*)VA(0x1160EAC),testShadow,t,q.Width,q.Height,int(q.Format));
 }__except(EXCEPTION_EXECUTE_HANDLER){tile=-2;lapQa=0;}
}
