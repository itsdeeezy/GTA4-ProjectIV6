// A fault in our drawing used to switch the whole winter off for the rest of the game. Now only the part that was drawing is held to account: everything of ours on the card is let go and made
// again, the next try comes after two seconds, and only the third fault of one part within a minute keeps that part away for good; the rest of the winter goes on. The log has a line for each step.
// The winter as a whole goes off only if the third fault within a minute came from no part we know.
static float T_unload=0,T_breakpart=0,T_breaks=1;      // test words, see below and compilerTest()
namespace Mend {
static void word(const char* w,float v){if(!strcmp(w,"unload"))T_unload=v;else if(!strcmp(w,"breakpart"))T_breakpart=v;else if(!strcmp(w,"breaks"))T_breaks=v;}
struct Last{DWORD at[2]={};int n=0;bool third(){const DWORD t=GetTickCount();const bool y=n>=2&&t-at[0]<60000;at[0]=at[1];at[1]=t;n++;return y;}};      // the third within a minute?
struct Part{const char* name;Last last;bool off;};
static Part list[40];static int count=0,at[8],deep=0,guilty=-1,all=0;static DWORD since=0;static bool waiting=false;static int broken=0;
static bool go(const char* name){
 int i=0;while(i<count&&strcmp(list[i].name,name))i++;if(i==40)return true;if(i==count){list[count]={name,{},false};count++;}
 if(list[i].off)return false;if(deep<8)at[deep]=i;deep++;
 if(T_breakpart>0&&int(T_breakpart)==i+1&&broken<int(T_breaks)){broken++;Log("test: %s is made to fault (%d of %.0f)",name,broken,T_breaks);*(volatile int*)4=1;}
 return true;
}
static void leave(){if(deep>0)deep--;}
static void start(){deep=0;}
static const char* name(){return deep>0&&deep<=8?list[at[deep-1]].name:"no single part";}
static void note(){guilty=deep>0&&deep<=8?at[deep-1]:-1;}        // in the filter: the stack is still what it was
static bool rest(){if(!waiting)return false;if(GetTickCount()-since<2000)return true;waiting=false;Log("winter: drawing again after the fault");return false;}
// True: the winter as a whole has to stay off.
static bool judge(void (*again)()){
 static Last loose;all++;since=GetTickCount();waiting=true;bool whole=false;
 if(guilty>=0){Part& p=list[guilty];p.off=p.last.third();Log(p.off?"winter: %s faulted for the third time within a minute (%d in all): only this part stays off now":"winter: %s faulted (%d in all), everything is made anew, next try in 2 s",p.name,p.last.n);}
 else{whole=loose.third();Log("winter: fault outside the single parts (%d in all)%s",loose.n,whole?", the third within a minute: the winter stays off":", everything is made anew, next try in 2 s");}
 deep=0;if(!whole)again();return whole;
}
}
#define WINTER_PART(name,...) do{if(Mend::go(name)){__VA_ARGS__;Mend::leave();}}while(0)
