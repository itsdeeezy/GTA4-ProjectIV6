// No autumn leaves in the snow. The game sets loose leaves, butterflies and beach sand going where a place on the map asks for it and the wind is strong
// enough (common\data\effects\entityFx.dat), and a car that hits a tree shakes a cloud of leaves out of it. Our trees are bare. While snow lies the wind
// they wait for never comes; without snow the values of the file are back. No file and no code of the game is touched. Leaves that lie on the ground are
// pictures on the game's own meshes: the ground snow covers those.
// GTAIV.exe 1.2.0.59: one object at 0x171DEE8. Ambient rows: count +4, from +8, 0x5C bytes: name, +4 effect, +14 wind from. Collision rows: count +1598,
// from +159C, 0x14 bytes: name, +4 effect, +C impulse from. Rows are known by the effect's name, so another file just finds fewer.
namespace AutumnLeaves {
static const float never=1e9f;static float wind[60]={},hit[11]={};static bool heldW[60]={},heldH[11]={};
static int limit(float* v,float& was,bool& held,bool off){
 if(!off&&!held)return 0;
 if(off&&*v<never*.5f){was=*v;held=true;InterlockedExchange((volatile LONG*)v,*(const LONG*)&never);return 1;}
 if(!off){held=false;if(*v>never*.5f){InterlockedExchange((volatile LONG*)v,*(const LONG*)&was);return 1;}}
 return 0;
}
static int turn(BYTE* t,bool off){                         // how many limits were changed; -1: not this table
 static const DWORD loose[]={WheelSmoke::name("leaves_windy_autumnal"),WheelSmoke::name("ambient_leaves_windy"),WheelSmoke::name("ambient_butterflies"),WheelSmoke::name("ambient_sand_windy")},
  shaken[]={WheelSmoke::name("col_leaves_autumnal"),WheelSmoke::name("col_leaves_pale")};
 const int n=*(const int*)(t+4),m=*(const int*)(t+0x1598);if(n<1||n>60||m<0||m>11)return -1;
 int c=0;
 for(int i=0;i<n;i++){BYTE* r=t+8+i*0x5C;const DWORD e=*(const DWORD*)(r+4);for(DWORD k:loose)if(e==k)c+=limit((float*)(r+0x14),wind[i],heldW[i],off);}
 for(int i=0;i<m;i++){BYTE* r=t+0x159C+i*0x14;const DWORD e=*(const DWORD*)(r+4);for(DWORD k:shaken)if(e==k)c+=limit((float*)(r+0xC),hit[i],heldH[i],off);}
 return c;
}
static void tick(bool off){                                // render thread, twice a second; the game fills the table anew at each load
 static ULONGLONG next=0;const ULONGLONG now=GetTickCount64();if(now<next)return;next=now+500;
 int n=0;__try{n=turn((BYTE*)VA(0x171DEE8),off);}__except(EXCEPTION_EXECUTE_HANDLER){n=-1;}
 static int said=0;if(n<0){if(!said){said=1;Log("autumn leaves: another table, left alone");}return;}
 said=0;if(n)Log("autumn leaves, butterflies and sand of the game: %d limits %s",n,off?"off, snow lies":"as in the file");
}
}
