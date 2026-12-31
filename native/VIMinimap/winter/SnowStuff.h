// What makes snow look like snow under path tracing: the surface has real relief (a height map the rays are marched through), not a painted one.
// No subsurface extension: the 32-bit bridge does not pass its diffusion radius and textures on, Remix then reads whatever was in memory.
// VIWinter.ini SnowDepth = 0 gives the plain surface back.
namespace SnowStuff {
static bool wanted(){static int on=-1;if(on<0){on=GetPrivateProfileIntA("Winter","SnowDepth",1,(g_dir+"..\\VIWinter\\VIWinter.ini").c_str());Log("snow depth under RTX %d",on);}return on>0;}
static const wchar_t* file(wchar_t* to,const wchar_t* leaf){GetModuleFileNameW(nullptr,to,MAX_PATH);if(wchar_t* s=wcsrchr(to,L'\\'))s[1]=0;wcscat_s(to,MAX_PATH*2,leaf);return to;}
// deep: relief as a share of the tile.
static void apply(remixapi_MaterialInfoOpaqueEXT& op,const wchar_t* height,float deep){
 if(!wanted())return;op.heightTexture=height;op.displaceIn=deep;op.displaceOut=0;
}
}
