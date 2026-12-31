// Included after CarAt, CarFragType, BoneMtx_t and CarSkelCount.
namespace Frost { namespace Wheels {
static bool measureWheel(){
 static int activeQA=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;
 return activeQA!=0&&T_mute<.5f;
}
static bool read(int handle,P pos,P a,P b,Rig& rig){
 BYTE* car=CarAt(handle);if(!car||g_safety.safeMode||!g_safety.carBones)return false;
 BYTE* inst=nullptr;BYTE* type=CarFragType(car,&inst);if(!type)return false;
 __try{
  BYTE* dr=*(BYTE**)(type+0xB4);if(!dr)return false;
  BYTE* sk=*(BYTE**)(dr+0x0C);if(!sk)return false;
  int n=*(WORD*)(sk+0x14);BYTE* bones=*(BYTE**)sk;
  if(!bones||n<5||n>160)return false;
  struct Indices {BYTE* skeleton;int n;int bone[4];};
  static Indices cache[256]={};
  Indices& ref=cache[(UINT(sk)>>6)&255];
  if(sk!=ref.skeleton||n!=ref.n){
   Indices next={sk,n,{-1,-1,-1,-1}};
   for(int i=1;i<n;i++){
    const char* name=*(const char**)(bones+0xe0*i);
    if(!name||_strnicmp(name,"wheel_",6))continue;
    const char* names[]={"lf","rf","lr","rr"};
    for(int j=0;j<4;j++)if(!_stricmp(name+6,names[j]))next.bone[j]=i;
   }
   ref=next;
  }
  for(int j=0;j<4;j++)if(ref.bone[j]<=0||ref.bone[j]>=n)return false;
  float* base=((BoneMtx_t)VA(0x4C95B0))(car,0);
  if(!base)return false;
  // CE 1.2.0.59 only. Sample alongside the pose. The rendered wheel
  // bone loses steering while rolling. Reject invalid input in capture.
  rig.actual=*(float*)(car+0x1088);
  rig.desired=*(float*)(car+0x1080);
  rig.pedal=measureWheel()?*(float*)(car+0x1078):0.f;
  P center={base[12],base[13],base[14]};
  P right={base[0],base[1],base[2]},along={base[4],base[5],base[6]};
  P up=right.cross(along);
  if(!(fabsf(right.dot(right)-1)<.02f&&fabsf(along.dot(along)-1)<.02f&&fabsf(right.dot(along))<.01f)){refusedBody++;return false;}
  for(int j=0;j<4;j++){
   float* m=((BoneMtx_t)VA(0x4C95B0))(car,ref.bone[j]);if(!m)return false;
   P rel=P{m[12],m[13],m[14]}-center;
   P axle={m[0],m[1],m[2]},rad={m[8],m[9],m[10]};
   // A wheel bone may carry the size of the wheel (a Dukes' does while it is drawn: its wheels were never read, so they never spun for the snow).
   // Only the directions count. A wheel the mod shop took off is a hundredth of its size and stays refused.
   const float la=axle.len(),lr=rad.len();if(!(rel.dot(rel)<20)){refusedPlace++;return false;}
   if(!(la>.4f&&la<2.5f&&lr>.4f&&lr<2.5f&&fabsf(axle.dot(rad))<.02f*la*lr)){refusedSkew++;return false;}
   if(fabsf(la-1)>.03f||fabsf(lr-1)>.03f){scaled++;if(fabsf(lr-1)>fabsf(mostScale-1))mostScale=lr;}axle=axle*(1/la);rad=rad*(1/lr);
   rig.hub[j]={{rel.dot(right),rel.dot(along),rel.dot(up)},
       {axle.dot(right),axle.dot(along),axle.dot(up)},
       {rad.dot(right),rad.dot(along),rad.dot(up)}};
  }
  return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}}
