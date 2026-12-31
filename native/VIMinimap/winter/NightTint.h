// RTX at night: a street full of snow under sodium lamps came out as flat olive brown (Snow922 s75: 111 98 71), because a camera's white
// balance is fixed and an eye's is not. The colour of the lamps that shine on the ground in front of the camera is measured from the game's
// light list, and part of it is taken out of the snow's own colour. White lamps change next to nothing, by day nothing changes at all.
// One factor per instance, the same for street, cars, benches, ledges and roofs (Remix multiplies the albedo with it), so no piece is built again. winter_tune.txt warm=0: off.
// tintnew=0: as it was. 1: only white and warm lamps count, with the colour Remix really gets (Signals.h has taken half of the yellow out before). Counted twice, snow came out violet:
// x .59 .63 1.00 at Star Junction; a green traffic light alone made it pink, x .92 .66 1.00 (Snow1595 s45, s79). Green does not fall below the middle of
// red and blue then, blue not far above it. All of it only by the share of yellow sodium lamps: under orange and white ones (Snow1595 s77, s78) snow was right and stays as it was.
// 2: as 1, and under yellow sodium lamps green goes up by 12 %, red and blue down by 10 and 8: the light there holds less green than the lamps' own numbers say. By the share such lamps have
// in all the light on the ground: none of it under orange or white lamps, less of it beside coloured signs.
namespace NightTint {
static float blend(float a,float b,float t){return a+(b-a)*t;}
static float have[3]={1,1,1};static float shown[3]={1,1,1};static float last=0,said=-99,set=-99;static DWORD now=0xffffffff;
static float yellow=0;                                                    // share of yellow sodium lamps in that light
static void measure(float* e){float sum9=.15f,of9=0;yellow=0;                                             // the light on the ground 5, 13 and 25 m ahead
 __try{const BYTE* L=g_rlList?(const BYTE*)(uintptr_t)*g_rlList:nullptr;const DWORD n=g_rlCount?*g_rlCount:0;if(!L||n>4096)return;
  for(DWORD i=0;i<n;i++){const float* q=(const float*)(L+i*0x80);const int type=((const int*)q)[17];const float in=q[16],r=q[21];if(type<0||type>3||type==1||!(in>.02f)||!(r>1.2f)||r>90)continue;
   for(float far1:{5.f,13.f,25.f}){const float x=q[8]-f.cam.x-f.dir.x*far1,y=q[9]-f.cam.y-f.dir.y*far1,z=q[10]-f.cam.z+1.7f,d=x*x+y*y+z*z;if(z<.2f||d>r*r)continue;const float k=1-d/(r*r),w=in*k*k*z/sqrtf(d+.1f);float t[3]={q[12],q[13],q[14]};
    if(T_tintnew>.5f){const float hi=std::max(t[0],std::max(t[1],t[2])),lo=std::min(t[0],std::min(t[1],t[2]));if(!(hi>0))continue;const float all=w*std::min(8.f,hi);sum9+=all;
     if(!(lo>hi*.45f||(t[0]>=hi&&t[1]>hi*.55f)))continue;                // a sign, a traffic light
     if(t[0]>=hi&&t[1]>hi*.55f&&t[1]<hi*.93f&&t[2]<t[1]){const float y=sat((t[1]/hi-.72f)*10.f)*sat((.60f-t[2]/hi)*5.f),g=t[1]*.89f,l=t[0]*.3f+g*.59f+t[2]*.11f;of9+=all*y;t[1]=g+(t[1]-g)*(1-y);for(float& c:t)c+=(l-c)*.5f*y*sat(T_sodium);}}
    for(int c=0;c<3;c++)if(t[c]>0)e[c]+=w*std::min(8.f,t[c]);}}
  yellow=of9/sum9;
 }__except(EXCEPTION_EXECUTE_HANDLER){}
}
static void on(remixapi_InstanceInfoBlendEXT& bl){if(now!=0xffffffff){bl.isTextureFactorBlend=TRUE;bl.tFactor=now;}}          // for every piece of snow that is handed to Remix
static DWORD get(){                                        // once a frame
 if(T_warm<=0||f.night<.02f){for(int c=0;c<3;c++)have[c]=shown[c]=1;last=f.time;return now=0xffffffff;}
 const float dt=f.time-last;if(dt>=0&&dt<.25f)return now;last=f.time;
 float e[3]={.05f,.05f,.055f};measure(e);const float lo=std::min(e[0],std::min(e[1],e[2])),base[3]={.95f,.965f,1.f};float top=0,want[3];
 for(int c=0;c<3;c++){want[c]=powf(std::max(.2f,lo/e[c]),.30f*T_warm)*blend(1,base[c],std::min(1.f,T_warm));top=std::max(top,want[c]);}
 if(T_tintnew>.5f){const float y=sat(yellow)*std::min(1.f,T_warm);want[1]+=y*std::max(0.f,.5f*(want[0]+want[2])-want[1]);want[2]-=y*std::max(0.f,want[2]-1.10f*want[1]);
  if(T_tintnew>1.5f){want[0]*=1-.10f*y;want[1]*=1+.12f*y;want[2]*=1-.08f*y;}
  top=std::max(want[0],std::max(want[1],want[2]));}
 const float go=dt<0||dt>5?1.f:std::min(1.f,dt*.7f);float off=0;                 // it follows within two seconds
 for(int c=0;c<3;c++){have[c]+=(blend(1,want[c]/top,f.night)-have[c])*go;off=std::max(off,fabsf(have[c]-shown[c]));}
 // The pieces stand still in Remix (Keep.h) and are registered anew for a new factor: only for a difference one could see, and not every moment.
 if(off>.025f&&(f.time-set>1.5f||f.time<set)){set=f.time;now=0xff000000;for(int c=0;c<3;c++){shown[c]=have[c];now|=DWORD(std::max(0,std::min(255,int(have[c]*255+.5f))))<<(16-8*c);}said=-99;}      // every step into the log
 if(f.time-said>30||f.time<said){said=f.time;Log("night snow %.0f: lamps %.2f %.2f %.2f yellow %.2f, snow x %.2f %.2f %.2f on the way to %.2f %.2f %.2f",T_tintnew,e[0],e[1],e[2],yellow,have[0],have[1],have[2],want[0]/top,want[1]/top,want[2]/top);}
 return now;
}
}
