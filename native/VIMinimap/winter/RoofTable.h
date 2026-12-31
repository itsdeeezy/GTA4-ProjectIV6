#pragma once
// How deep the snow lies on roofs: VIWinter\\roofsnow.bin (tools/winter/caps/roofs.py), one byte for each square metre, 255 = no roof, else steps of 6 mm x 2,
// lowest bit = part of a large flat roof. The ground, the roofs and
// what lies on them ask here, so all of them have the same shape. The file is mapped once by open(); at() is a plain lookup without a lock, from any thread.
namespace Roofs {
static const BYTE* data=nullptr;static int marked=0;static const short* low=nullptr;static std::vector<unsigned short> place;static const int W=512,OFF=256;      // sections of 16 m, from -4096 to 4096 m
static void open(){
 static std::once_flag once;std::call_once(once,[]{
  HANDLE h=CreateFileA("VIWinter\\roofsnow.bin",GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE){Log("snow on roofs: no roofsnow.bin, even layers as before");return;}
  const DWORD size=GetFileSize(h,nullptr);HANDLE m=CreateFileMappingA(h,nullptr,PAGE_READONLY,0,0,nullptr);CloseHandle(h);if(!m)return;const BYTE* v=(const BYTE*)MapViewOfFile(m,FILE_MAP_READ,0,0,0);CloseHandle(m);if(!v)return;
  UINT n=0;if(size>8)memcpy(&n,v+4,4);if(size<=8||(memcmp(v,"RSN2",4)&&memcmp(v,"RSN3",4))||n>65000||size!=8+n*295){Log("snow on roofs: roofsnow.bin not as expected, even layers as before");UnmapViewOfFile(v);return;}
  marked=v[3]=='3';place.assign(W*W,0xffff);const UINT* k=(const UINT*)(v+8);for(UINT i=0;i<n;i++){const int x=int(k[i]&0xffff)-2048+OFF,y=int(k[i]>>16)-2048+OFF;if(x>=0&&x<W&&y>=0&&y<W)place[y*W+x]=(unsigned short)i;}
  low=(const short*)(v+8+4*n);data=v+8+6*n;Log("snow on roofs: shape for %u sections, %u KB held, %u KB mapped",n,W*W*2/1024,size/1024);});
}
static const BYTE* tile(int i,int j,float z=1e6f){i+=OFF;j+=OFF;if(!data||i<0||j<0||i>=W||j>=W)return nullptr;const unsigned p=place[j*W+i];return p==0xffff||z<low[p]*.1f?nullptr:data+p*289;}
// builder thread: the sections round the eye once through, so that nobody waits for the disk later
static int warm(float x,float y){int sum=0;static float lx=1e9f,ly=1e9f;if(!data||fabsf(x-lx)+fabsf(y-ly)<24)return 0;lx=x;ly=y;const int u=int(floorf(x/16)),v=int(floorf(y/16));for(int j=-20;j<=20;j++)for(int i=-20;i<=20;i++)if(const BYTE* t=tile(u+i,v+j))sum+=t[0]+t[288];return sum;}
static float at(float x,float y,float z=1e6f){             // metres of snow; below 0 = nothing known, no roof, or z lies too near the street of the section
 if(!data||z<-1e5f)return -1;const float u=floorf(x/16),v=floorf(y/16);const BYTE* t=tile(int(u),int(v),z);if(!t)return -1;
 const float a=std::min(15.999f,x-u*16),b=std::min(15.999f,y-v*16);const int i=int(a),j=int(b);const float fx=a-i,fy=b-j;t+=j*17+i;
 if(t[0]==255||t[1]==255||t[17]==255||t[18]==255)return -1;
 auto mix=[&](int m){return ((t[0]&m)*(1-fx)+(t[1]&m)*fx)*(1-fy)+((t[17]&m)*(1-fx)+(t[18]&m)*fx)*fy;};const float laid=.003f*mix(marked?254:255),calm=marked?mix(1):0;
 // What a metre is too coarse for: ridges across the wind, gentle on its side and broken off behind, in fields with quiet snow between; and the ragged rim of
 // a place the wind has swept bare. The wind is that of the table (roofs.py).
 const float along=x*.964f+y*.267f,across=y*.964f-x*.267f,wide=noise(across*.31f+along*.05f,along*.10f),fine=noise(across*1.3f+4,along*.55f);
 const float field=smooth(sat((noise(x*.093f+11,y*.081f-5)-.24f)*3.2f)),ph=along/2.6f+2.6f*wide+.7f*fine+3.f*noise(across*.045f+2,along*.04f-7),w=ph-floorf(ph),tooth=w<.80f?smooth(w/.80f):1-smooth((w-.80f)*5);
 const float high=noise(across*.52f-3,along*.27f+9),ridge=field*sat(laid*14)*(.19f*smooth(high*1.9f-.35f)*(tooth-.45f)+.03f*(high-.5f));
 // a trough never reaches the roof itself: 3 cm stay everywhere (swept places looked like holes in the snow, Snow1570 s84). On a large flat roof the table's own long waves are all there is
 return std::max(std::min(laid,.03f),laid+(1-calm)*std::max(ridge,-.55f*laid)-.09f*(1-sat(laid*9))*(fine-.45f)*(fine<.45f?sat(laid*30-.4f):1.f));
}
}
