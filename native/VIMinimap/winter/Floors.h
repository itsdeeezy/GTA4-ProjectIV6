// RTX: the road under a roof. Tunnels share their road texture with open streets, and that texture is white in winter: under the ray tracer a tunnel had
// a floor of snow nobody could explain (Snow1481 s09). floors.bin (tools/winter/bakeFloors.py) knows every driven floor with something above it; there a
// thin sheet of dark damp asphalt lies on it, salt grey in the middle, darker where wheels bring water in. It begins at the edge of the roof and is whole
// six metres inside, under the snow that is blown in there and thins out over the same six metres. One mesh for 16 m, made once, never again while it is near.
// Part of Chunks.h, drawing thread only. VIWinter.ini CoveredRoads = 0: none. winter_tune.txt floors=0: none, for a comparison.
#pragma pack(push,1)
struct Floor9{unsigned short x,y;short z[33*33];unsigned char much[33*33],wheel[33*33];};
#pragma pack(pop)
struct FloorMesh{remixapi_MeshHandle h=nullptr;P o={};float x=0,y=0;bool tried=false;float amount=0,looked=0,sign=0;};      // x, y = its middle
static std::vector<FloorMesh> floorMesh;static FILE* floorFile=nullptr;static bool floorsRead=false;static remixapi_MaterialHandle floorStuff=nullptr;static int floorsPut=0;
static void floorsLoad(){
 floorsRead=true;if(!GetPrivateProfileIntA("Winter","CoveredRoads",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str()))return;
 FILE* q=fopen("VIWinter\\floors.bin","rb");if(!q){Log("winter: no floors.bin, covered roads keep the game's texture");return;}
 UINT h[2]={};std::vector<unsigned short> at;if(fread(h,4,2,q)==2&&h[0]==0x32465649&&h[1]<20000){at.resize(h[1]*2);if(fread(at.data(),4,h[1],q)!=h[1])at.clear();}
 for(size_t k=0;k+1<at.size();k+=2){FloorMesh m;m.x=-2311.75f+16.f*at[k];m.y=-1191.75f+16.f*at[k+1];floorMesh.push_back(m);}if(floorMesh.empty())fclose(q);else floorFile=q;Log("covered roads: %u pieces of 16 m",UINT(floorMesh.size()));      // the pieces themselves stay on the disk, 4 KB each, read when somebody comes near
}
static bool floorsStuff(){
 if(floorStuff)return true;static wchar_t file[3][MAX_PATH*2];static const wchar_t* part[3]={L"VIWinter\\floor_a.dds",L"VIWinter\\floor_n.dds",L"VIWinter\\floor_r.dds"};
 for(int i=0;i<3;i++){GetModuleFileNameW(nullptr,file[i],MAX_PATH);if(wchar_t* e=wcsrchr(file[i],L'\\'))e[1]=0;wcscat_s(file[i],part[i]);}
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=file[2];op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=.6f;
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=0x4956365753500030ull;mi.albedoTexture=file[0];mi.normalTexture=file[1];mi.tangentTexture=mi.emissiveTexture=L"";mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 if(g_rx->CreateMaterial(&mi,&floorStuff)!=REMIXAPI_ERROR_CODE_SUCCESS){floorStuff=nullptr;return false;}return true;
}
static std::vector<remixapi_HardcodedVertex> floorV;static std::vector<UINT> floorI;
// 0..1: how far the snow comes in here at this height. known = the survey of the place is in memory (peek asks for it).
static float comesIn(float x,float y,float z,float& f9,bool* known=nullptr){float z9=0;f9=0;const bool got=Land::peek(x,y,z9,f9);if(known&&!Land::here(x,y))*known=false;if(!got||fabsf(z9-z)>.45f)f9=0;return inner(f9);}
// The table changes when the eye rises above a deck or sinks below it, and with the weather: then the sheet is laid anew.
static float floorSign(const FloorMesh& m){float s=0,f9;for(int j=0;j<4;j++)for(int i=0;i<4;i++){float z9;if(Land::peek(m.x-6+4.f*i,m.y-6+4.f*j,z9,f9))s+=f9*(1+i+4*j)+.01f*z9;}return s;}
static bool floorMake(const Floor9& t,FloorMesh& m){
 auto &v=floorV;auto &ix=floorI;v.clear();ix.clear();static int at[33*33];const float X=-2319.75f+16.f*t.x,Y=-1199.75f+16.f*t.y;int low=32767;for(short z:t.z)if(z!=32767)low=std::min(low,int(z));if(low==32767)return true;bool known9=true;
 m.o={X,Y,low*.01f};const float ux=X-1024*floorf(X/1024),uy=Y-1024*floorf(Y/1024);auto z=[&](int i,int j,int k){i=std::max(0,std::min(32,i));j=std::max(0,std::min(32,j));const short q=t.z[i+33*j];return q==32767||abs(q-t.z[k])>35?t.z[k]:q;};
 for(int j=0;j<33;j++)for(int i=0;i<33;i++){const int k=i+33*j;at[k]=-1;if(t.z[k]==32767)continue;
  // The snow itself says how far it comes in, and how thick it lies there: the sheet follows its height, a veil at first and whole before the snow ends.
  float f9;const float in9=comesIn(X+i*.5f,Y+j*.5f,t.z[k]*.01f,f9,&known9);const float lies=1.12f*amount*f9*thinner(in9),veil=1-smooth((in9-.10f)*2.1f);
  at[k]=int(v.size());remixapi_HardcodedVertex q={};q.position[0]=i*.5f;q.position[1]=j*.5f;q.position[2]=(t.z[k]-low)*.01f+.010f+std::min(.045f,lies);
  P n={-(z(i+1,j,k)-z(i-1,j,k))*.01f,-(z(i,j+1,k)-z(i,j-1,k))*.01f,1};n=n.unit();memcpy(q.normal,&n,12);q.texcoord[0]=(ux+i*.5f)*.5f;q.texcoord[1]=(uy+j*.5f)*.5f;
  const float x=X+i*.5f,y=Y+j*.5f,in=t.much[k]/255.f,spot=.6f*Snow::noise(x*.31f+5,y*.31f-3)+.4f*Snow::noise(x*1.3f-7,y*1.3f+2),damp=sat(1.15f-.45f*in),wheel=t.wheel[k]/255.f,tone=(1-.42f*wheel*damp)*(.80f+.34f*spot)*(1-.12f*damp);      // wetter and darker near the mouth
  q.color=col(tone,tone,tone*1.01f,sat(std::min(1.f,in*3)*veil*(1-.22f*(1-veil)*spot)));v.push_back(q);}
 // A square that climbs more than 35 cm in half a metre joins the road to the deck above it: under every bridge brown slats hung down to the street (Snow1541 s08).
 for(int j=0;j<32;j++)for(int i=0;i<32;i++){const int k=i+33*j,a=at[k],b=at[k+1],c=at[k+33],d=at[k+34];if(a<0||b<0||c<0||d<0||!(t.much[k]|t.much[k+1]|t.much[k+33]|t.much[k+34]))continue;const short z4[4]={t.z[k],t.z[k+1],t.z[k+33],t.z[k+34]};if(*std::max_element(z4,z4+4)-*std::min_element(z4,z4+4)>35)continue;
  // Where the snow is whole the sheet is not there at all: seen through to nothing it still drew black cracks wherever a rut in the snow ran below it (Snow1740 fl_a, South Bohan).
  if(std::max({v[a].color>>24,v[b].color>>24,v[c].color>>24,v[d].color>>24})<8)continue;
  for(int q:{a,b,d,a,d,c})ix.push_back(UINT(q));}
 if(!known9)return false;if(ix.empty())return true;m.amount=amount;m.sign=floorSign(m);remixapi_MeshInfoSurfaceTriangles s={};s.vertices_values=v.data();s.vertices_count=v.size();s.indices_values=ix.data();s.indices_count=ix.size();s.material=floorStuff;static UINT serial=0;
 remixapi_MeshInfo me={};me.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;me.hash=0x4956365258000000ull+(++serial);me.surfaces_count=1;me.surfaces_values=&s;if(g_rx->CreateMesh(&me,&m.h)!=REMIXAPI_ERROR_CODE_SUCCESS){m.h=nullptr;return false;}return true;
}
// Once a frame: at most one new mesh, the nearest first; they stay until 130 m.
static void placeFloors(){
 floorsPut=0;if(!floorsRead)floorsLoad();if(floorMesh.empty()||amount<=0||T_floors<.5f||!g_rx||!floorsStuff())return;int best=-1;float near9=96;
 for(size_t k=0;k<floorMesh.size();k++){FloorMesh& m=floorMesh[k];const float dx=m.x-f.cam.x,dy=m.y-f.cam.y,d=sqrtf(dx*dx+dy*dy);
  if(d>130){if(m.h){Coat::grave.push_back({Coat::tick,m.h});m.h=nullptr;}m.tried=false;continue;}if(m.h&&d<70&&now-m.looked>1.5f){m.looked=now;if(fabsf(amount-m.amount)>.02f||fabsf(floorSign(m)-m.sign)>.25f){Coat::grave.push_back({Coat::tick,m.h});m.h=nullptr;m.tried=false;}}
  if(!m.h){if(!m.tried&&now-m.looked>.2f&&d<near9){near9=d;best=int(k);}continue;}
  if(d<110){const Item at{{m.o.x,m.o.y,m.o.z},1,0,1,0};g_solidMesh=false;g_softMesh=true;place(m.h,7,at,nullptr,REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING|REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP);g_softMesh=false;floorsPut++;}}
 static Floor9 piece;if(best>=0){if(fseek(floorFile,long(8+4*floorMesh.size()+sizeof(Floor9)*best),SEEK_SET)||fread(&piece,sizeof(Floor9),1,floorFile)!=1||floorMake(piece,floorMesh[best]))floorMesh[best].tried=true;else floorMesh[best].looked=now;}
}
