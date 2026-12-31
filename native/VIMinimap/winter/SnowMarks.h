// QA runs only (word snowlog=1 in winter_tune.txt): what changed on the snow in which frame, to be laid beside a film (tools/winter/blink.py).
// One line a frame with changes: number of the frame, then + piece came, - piece went, m new mesh (r = why), c cars over it, z moved up or
// down, L lamps on the ground, U light or snow values, T squares of the track map. Written twice a second.
namespace SnowMarks {
static std::string page,book;static int number=0;
static bool on(){return T_marks>.5f;}
static void put(const char* form,...){char b[160];va_list a;va_start(a,form);vsnprintf(b,sizeof b,form,a);va_end(a);b[159]=0;if(page.size()<6000){page+=' ';page+=b;}}
struct Piece{int frame=-9,lift=0,cars=0;float built=0;};static std::unordered_map<UINT,Piece> last;
static void piece(UINT serial,int lv,int x,int y,float built,int why,int lift,int cars){
 Piece& q=last[serial];const bool here=q.frame==number-1;
 if(!here)put("+%d:%d,%d",lv,x,y);else{if(q.built!=built)put("m%d:%d,%d r%d",lv,x,y,why);if(q.lift!=lift)put("z%d:%d,%d %+d",lv,x,y,lift-q.lift);if(q.cars!=cars)put("c%d:%d,%d %d>%d",lv,x,y,q.cars,cars);}
 q.frame=number;q.lift=lift;q.cars=cars;q.built=built;
}
static void value(int slot,const char* name,float v,float step){static float was[16]={};if(fabsf(v-was[slot])<step)return;put("%s %.3f>%.3f",name,was[slot],v);was[slot]=v;}
static void close(){                                       // end of the frame
 int went=0;for(auto it=last.begin();it!=last.end();){if(it->second.frame==number-1)went++;it=it->second.frame<number-300?last.erase(it):std::next(it);}if(went)put("-%d",went);
 if(!page.empty()){SYSTEMTIME t;GetLocalTime(&t);char b[48];snprintf(b,sizeof b,"\n#%d %02d:%02d:%02d.%03d",number,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);book+=b;book+=page;page.clear();}
 number++;static DWORD said=0;if(!book.empty()&&(GetTickCount()-said>500||book.size()>60000)){said=GetTickCount();Log("snow marks%s",book.c_str());book.clear();}
}
}
