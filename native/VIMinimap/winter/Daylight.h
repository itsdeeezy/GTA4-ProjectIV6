// FusionFix: a snow day is bright. The game's FOGGY column of the time cycle (the weather winter runs in) is a murky blue-grey:
// far buildings are pressed to black (far gamma 0.6), fog and sky come out darker than the snow below them. This adjusts that one
// column in memory while winter is on, never timecyc.dat. VIWinter.ini Daylight = 0..1 (0 = the game's own light).
// WhiteDay = 0..1 (0 = the day as it was up to 24 December): the game sets its exposure by the mean of its own picture, in which OUR snow is not (that is laid on
// after the grading). So more light alone changed nothing, and the more sky a view had, the darker everything else became: sky 132 to 214 in one weather, walls,
// coats and cars black before white snow. By day over snow that mean now stays within a narrow range, the exposure is that of a snow day and the curve no
// longer presses what is dark; at dusk fog, sky and grading are blue-grey instead of ultramarine. Indoors and at night nothing changes.
namespace Daylight {
struct Col{DWORD v[132];float& f(int i){return *(float*)&v[i];}};      // one hour of one weather, 0x210 bytes
enum{A0=4,A1=5,SKY=9,FOG=11,EXPOSURE=34,BLOOM=37,GRADE=38,DESAT=40,GAMMA=42,GAMMAFAR=45,TEMPER=53,SKYRGB=56,HORIZON=60,EAST=64,SKYBRIGHT=129};
static Col* table=nullptr;static Col was[11],now[11];static bool on=false,bad=false;static float amount=-1,applied=-1,neutral=.4f;
static float to(float a,float b,float t){return a+(b-a)*t;}
static DWORD tint(DWORD c,int r,int g,int b,float t){
 auto m=[&](int s,int v){return DWORD(to(float((c>>s)&255),float(v),t)+.5f)<<s;};return(c&0xff000000)|m(16,r)|m(8,g)|m(0,b);
}
static void restore(){if(on)for(int h=0;h<11;h++)table[h*9+6]=was[h];on=false;}
static float bounce=1;static bool configured=false;
static std::mutex roomLock;
static bool syncRoom(){static const bool sync=IniF("Winter","RoomSync",1)>.5f;return sync;}
static bool cam=false,leap=false;static DWORD camAt=0;      // the drawing camera's own answer (CamRoom.h), where it stands apart from the player or in a room
static std::atomic<float> white{0};static std::atomic<DWORD> indoors{0};static int lumAt=-1;      // white: how far the snow day is in force just now, 0..1; indoors: last word of the script from under a roof; lumAt: column of the least mean brightness, the most follows it
// The game has no hour of its own between 12 and 18: at 16:00 its light is already two thirds of the evening's (Snow1353: sky 148 to 163, brick 74). So the exposure opens once more in the afternoon and is back before the sun goes.
static float after(){const float h=g_rwHour;auto s=[](float a,float b,float x){x=sat((x-a)/(b-a));return x*x*(3-2*x);};return h<0?0.f:s(13.3f,15.4f,h)*(1-s(16.0f,17.7f,h));}
static float whiteWish(){if(T_white<0){char s[16]="";GetPrivateProfileStringA("Winter","WhiteDay","1",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());T_white=sat(float(atof(s)));}return sat(T_white);}
static bool inside(DWORD ms,bool* jumped=nullptr){
 std::unique_lock<std::mutex> l(roomLock,std::defer_lock);
 if(syncRoom())l.lock();
 const DWORD t=GetTickCount(),i=indoors.load();
 const bool valid=camAt&&t-camAt<300;
 if(jumped)*jumped=valid&&leap;
 return valid?cam:i&&t-i<ms;
}
// 1 while the sun is low (evening 16:00 to 18:15, morning 6:15 to 8:00), 0 by day and at night: shade and lamps on our own snow follow it (Sun.h, Lamps.h)
static float dusk(){const float h=g_rwHour;if(h<0||T_off>.5f)return 0;auto s=[](float a,float b,float x){x=sat((x-a)/(b-a));return x*x*(3-2*x);};return white*(h>12?s(15.5f,16.5f,h)*(1-s(18.1f,18.9f,h)):s(5.7f,6.4f,h)*(1-s(7.6f,8.6f,h)));}
static void change(float light,float tint,float snow){
 configured=true;amount=sat(light);neutral=sat(tint);bounce=sat(snow);applied=-1;
 if(on&&amount<=0&&!bad){
  __try{if(!memcmp(&table[5*9+6],&now[5],sizeof(Col)))restore();else on=false;}
  __except(EXCEPTION_EXECUTE_HANDLER){on=false;bad=true;}
 }
}
static void update(){
 static DWORD at=0;static bool was1=false;bool jumped=false;const bool room=inside(400,&jumped),cut=room!=was1&&jumped;      // a cut of a scene: no fading over from the street; walking through a door still fades
 if(bad||(!cut&&GetTickCount()-at<250))return;at=GetTickCount();was1=room;
 if(IsRemix()){bad=true;return;}
 if(!table){
  uintptr_t p=FindPattern("05 ? ? ? ? 50 8D 4C 24 60");table=p?*(Col**)(p+1):nullptr;
  // Another exe or a layout that differs: hands off.
  auto sane=[&](int h,int w){Col& c=table[h*9+w];return c.f(17)>50&&c.f(17)<20000&&c.f(EXPOSURE)>0&&c.f(EXPOSURE)<4&&c.f(GAMMAFAR)>.05f&&c.f(GAMMAFAR)<8&&c.f(A0)>=0&&c.f(A0)<200;};
  if(!table||IsBadReadPtr(table,sizeof(Col)*99)||!sane(0,0)||!sane(5,3)||!sane(5,6)||!sane(10,6)){bad=true;Log("winter daylight: time cycle not as expected, left alone");return;}
  if(!configured){char s[16]="";GetPrivateProfileStringA("Winter","Daylight","1",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());amount=sat(float(atof(s)));GetPrivateProfileStringA("Winter","DayTint","0.4",s,sizeof s,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());neutral=sat(float(atof(s)));}
  Col& c=table[5*9+6];
  // least and most mean brightness the game's exposure follows: 1.46 and 256 in every column of the file, side by side
  for(int i=40;i<60&&lumAt<0;i++)if(c.f(i)>.3f&&c.f(i)<8&&c.f(i+1)>60&&c.f(i+1)<2000&&c.f(i-1)>c.f(i+1)*.2f&&c.f(i+2)>0&&c.f(i+2)<1.01f)lumAt=i;
  if(GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES)for(int h:{0,5,6,7}){std::string o;char q[32];for(int i=0;i<62;i++){Col& x=table[h*9+6];const float y=x.f(i);if(!x.v[i]||(fabsf(y)<1e6f&&fabsf(y)>1e-5f))sprintf_s(q," %d:%.3g",i,y);else sprintf_s(q," %d:%08X",i,x.v[i]);o+=q;}Log("winter daylight column %d:%s",h,o.c_str());}
  Log("winter daylight: mean brightness of the picture %d: %.2f to %.0f, white day %.2f",lumAt,lumAt>0?c.f(lumAt):0.f,lumAt>0?c.f(lumAt+1):0.f,whiteWish());
  Log("winter daylight %.2f: noon fog %08X exposure %.3f far gamma %.2f ambient %.2f %.2f sky %.2f temperature %.1f, evening grade %08X",amount,c.v[FOG],c.f(EXPOSURE),c.f(GAMMAFAR),c.f(A0),c.f(A1),c.f(SKY),c.f(TEMPER),table[9*9+6].v[GRADE]);
 }
 const float s=T_off>.5f?0.f:amount*T_day;
 if(on&&memcmp(&table[5*9+6],&now[5],sizeof(Col)))on=false;      // the game read its file again
 const float grey=T_tint>=0?sat(T_tint):neutral,goal=s>0&&!room?whiteWish():0.f;if(cut)white=goal;else white=white.load()+std::max(-.34f,std::min(.34f,goal-white));
 const float both=s+10*grey;static float set[7]={};const float noon=floorf(after()*24+.5f)/24,ask[7]={floorf(white*50+.5f),T_wday,T_wgam,T_wlow,T_whigh,noon,T_wfar};if(memcmp(set,ask,sizeof ask)){memcpy(set,ask,sizeof ask);applied=-1;}            // how far the cyan light of the day is taken back: VIWinter.ini DayTint, winter_tune.txt tint=
 if(on&&both==applied)return;
 if(on)restore();applied=both;if(s<=0)return;
 for(int h=0;h<11;h++)was[h]=table[h*9+6];
 static const float day[11]={0,.05f,.35f,.75f,1,1,.40f,.08f,0,0,0};
 static const float bright[11]={0,0,.30f,.80f,1,1,.75f,0,0,0,0},low[11]={0,0,.80f,.25f,0,0,1,0,0,0,0};      // the white day; the sun low over snow
 for(int h=0;h<11;h++){
  Col c=was[h];const float d=day[h]*s,n=(1-day[h])*s,b=bright[h]*s*white,l=low[h]*s*white;
  c.f(BLOOM)*=1-s*(.90f-.15f*day[h]);      // this weather lets everything bloom (its threshold is 0, a clear one has .3 to .6): windows ran over whole towers at night, and by day the distance was milk
  c.f(EXPOSURE)*=1+.34f*d;c.f(A0)*=1+.40f*d*bounce;c.f(A1)*=1+.40f*d*bounce;c.f(SKY)*=1+.20f*d;
  c.f(GAMMAFAR)=to(c.f(GAMMAFAR),1.f,d);c.f(DESAT)=to(c.f(DESAT),.90f,d);      // the file calls it desaturation, 1 is full colour
  c.f(TEMPER)=to(c.f(TEMPER),-3.f,d);
  c.v[FOG]=tint(c.v[FOG],210,211,210,d);              // the same warm grey as the snow haze and the sky (Flakes.h): one air, one colour
  // Low cloud over a lit city throws its lamps back: a soft warm grey, not teal.
  c.v[FOG]=tint(c.v[FOG],203,187,182,.60f*n);
  // The light of the sky in this weather is cyan (166,230,255): faces, pavement and cloth in the shade went teal beside white snow. Under a snow cloud, with
  // snow all round, it is nearly white, a little cool. The same strength as before. Only as far as DayTint says: the look of the city is to stay.
  c.v[0]=tint(c.v[0],208,215,225,.88f*d*grey);c.v[GRADE]=tint(c.v[GRADE],117,117,118,.80f*d*grey);
  // The evening columns grade everything green (107,120,103). Snow at night is neutral to slightly blue between the lamps.
  c.v[GRADE]=tint(c.v[GRADE],112,111,119,n);c.v[0]=tint(c.v[0],178,204,240,.7f*n);
  for(int k=0;k<3;k++){static const float hi[3]={.83f,.835f,.83f};for(int a:{int(SKYRGB),int(HORIZON),int(EAST)})c.f(a+k)=to(c.f(a+k),hi[k],.75f*d);}
  c.f(SKYBRIGHT)*=1+.5f*d;
  if(b>0){
   c.f(EXPOSURE)*=(h<5?1:1+(T_wday-1)*b)*(1+(h==5||h==6?.45f*noon*white*s:0.f));      // 9:00 is the brightest column the game has: the sky stood at 245 there (Snow1353)
   c.f(GAMMA)=to(c.f(GAMMA),T_wgam,b);
   c.f(GAMMAFAR)=to(c.f(GAMMAFAR),T_wfar,b);      // what is far kept no dark at all: fronts at 200 m stood at 142 where RTX has 89, the avenue looked milky (Snow1359)
   if(lumAt>0){if(day[h]>.9f)c.f(lumAt)=T_wlow;c.f(lumAt+1)=(h<5?1.12f:1.f)*(b>=.999f?T_whigh:T_whigh/std::max(.05f,b));}
  }
  if(l>0){      // what the file has here is a clear summer evening: sky at the horizon 0 110 255, light of the sky cyan
   c.v[FOG]=tint(c.v[FOG],168,180,197,.85f*l);c.v[0]=tint(c.v[0],192,208,228,.70f*l);c.v[GRADE]=tint(c.v[GRADE],113,118,122,.80f*l);
   static const float hi[3]={.70f,.76f,.85f};for(int k=0;k<3;k++)for(int a:{int(SKYRGB),int(HORIZON),int(EAST)})c.f(a+k)=to(c.f(a+k),hi[k],.70f*l);
  }
  now[h]=c;table[h*9+6]=c;
 }
 on=true;
}
static void safe(){__try{update();}__except(EXCEPTION_EXECUTE_HANDLER){bad=true;Log("winter daylight: fault, off");}}
}
