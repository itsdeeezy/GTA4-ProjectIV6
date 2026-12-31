// Every vehicle near a point in one call, straight from the game's vehicle pool (GTAIV.exe 1.2.0.59; other exes: 0 rows and the
// script falls back to asking per car). One script call costs about 15 us, a full street of cars used to need 200 of them a frame.
// CPool: +0 storage, +4 flags (one byte each, bit 7 = free), +8 count, +0xC object size. CEntity: +0x20 matrix (right, front, up, position).
static int CarRows(float x,float y,float z,float r,CarRow* out,int room){
 int n=0;
 __try{
  BYTE* pool=*(BYTE**)VA(0x12E22A4);if(!pool)return 0;
  BYTE* flags=*(BYTE**)(pool+4);const int count=*(int*)(pool+8);if(!flags||count<=0||count>4096)return 0;
  for(int i=0;i<count&&n<room;i++){
   if(flags[i]&0x80)continue;
   const int handle=(i<<8)|flags[i];BYTE* car=(BYTE*)((PoolAt_t)VA(0x499D20))(pool,handle);if(!car)continue;
   const float* m=*(float**)(car+0x20);if(!m)continue;
   const float a=m[12]-x,b=m[13]-y,c=m[14]-z;if(!(a*a+b*b+c*c<r*r))continue;
   if(!(fabsf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]-1)<.05f&&fabsf(m[4]*m[4]+m[5]*m[5]+m[6]*m[6]-1)<.05f))continue;
   CarRow& o=out[n++];o.handle=handle;o.index=*(short*)(car+0x2E);
   memcpy(o.x,m,12);memcpy(o.y,m+4,12);memcpy(o.z,m+8,12);memcpy(o.p,m+12,12);
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
 return n;
}
// The same for the objects of the street (benches, bins, hydrants): pool of 1300, 0x320 bytes each; model table 0x1295CD8, name hash at +0x3C.
static int ThingRows(float x,float y,float z,float r,const UINT* known,int kinds,ThingRow* out,int room){
 if(!g_exeOk||kinds<1)return 0;int n=0;
 __try{
  BYTE* pool=*(BYTE**)VA(0x1632C60);if(!pool)return 0;
  BYTE* all=*(BYTE**)pool;BYTE* flags=*(BYTE**)(pool+4);const int count=*(int*)(pool+8),size=*(int*)(pool+0xC);if(!all||!flags||count<=0||count>8192||size!=0x320)return 0;
  BYTE** models=(BYTE**)VA(0x1295CD8);
  for(int i=0;i<count&&n<room;i++){
   if(flags[i]&0x80)continue;BYTE* e=all+i*size;const float* m=*(float**)(e+0x20);const float* p=m?m+12:(float*)(e+0x10);
   const float a=p[0]-x,b=p[1]-y,c=p[2]-z;if(!(a*a+b*b+c*c<r*r))continue;
   const int kind=*(short*)(e+0x2E);if(kind<0||kind>31000)continue;BYTE* info=models[kind];if(!info)continue;const UINT hash=*(UINT*)(info+0x3C);
   if(!std::binary_search(known,known+kinds,hash))continue;
   ThingRow& o=out[n];o.hash=hash;memcpy(o.p,p,12);
   if(m){if(!(fabsf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]-1)<.05f&&fabsf(m[8]*m[8]+m[9]*m[9]+m[10]*m[10]-1)<.05f))continue;memcpy(o.x,m,12);memcpy(o.y,m+4,12);memcpy(o.z,m+8,12);}
   else{const float h=p[3],k=cosf(h),s=sinf(h);const float X[3]={k,s,0},Y[3]={-s,k,0},Z[3]={0,0,1};memcpy(o.x,X,12);memcpy(o.y,Y,12);memcpy(o.z,Z,12);}
   n++;
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
 return n;
}
// Where these people are, in one call (skaters, VIWinter\Plaza.cs): 8 numbers each: 1 = there, x y z, forward x y z, 0. Read only; the pool's own GetAt knows a handle that has gone.
extern "C" __declspec(dllexport) int __cdecl IV6PedRows(const int* ids,int n,float* out){
 if(!g_exeOk||!ids||!out||n<0||n>64)return 0;int got=0;
 for(int i=0;i<n;i++)out[8*i]=0;
 __try{
  void* pool=*(void**)VA(0x18B6F1C);if(!pool)return 0;
  for(int i=0;i<n;i++){float* o=out+8*i;BYTE* e=(BYTE*)((PoolAt_t)VA(0x499D20))(pool,ids[i]);if(!e)continue;const float* m=*(float**)(e+0x20);if(!m)continue;
   o[1]=m[12];o[2]=m[13];o[3]=m[14];o[4]=m[4];o[5]=m[5];o[6]=m[6];o[7]=0;o[0]=1;got++;}
 }__except(EXCEPTION_EXECUTE_HANDLER){for(int i=0;i<n;i++)out[8*i]=0;return 0;}
 return got;
}
extern "C" __declspec(dllexport) int __cdecl IV6Cars(float x,float y,float z,float r,CarRow* out,int room){
 return g_exeOk&&out&&room>0?CarRows(x,y,z,r,out,room):0;
}
