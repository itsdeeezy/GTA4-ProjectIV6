#pragma once
// The lamps the game lights this picture with, for the ray tracing of the 64-bit renderer (RayTracing in VIWinter.ini).
// Only numbers go over: where a lamp is, its colour, how far it reaches. Included inside Frost after Lamps.h.
#include "RayLights.h"
namespace RaySend {
static std::atomic<bool> wanted{false};
static iv6rt::LightShare* share=nullptr;
static bool open() {
    static bool tried=false;
    if(share || tried)return share!=nullptr;
    tried=true;
    char name[64];
    sprintf_s(name,"Local\\IV6Lights_%lu",GetCurrentProcessId());
    // The handle stays open: the page must live as long as the game.
    HANDLE m=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(iv6rt::LightShare),name);
    if(m)share=(iv6rt::LightShare*)MapViewOfFile(m,FILE_MAP_WRITE,0,0,sizeof(iv6rt::LightShare));
    if(share)share->magic=iv6rt::LIGHT_MAGIC;
    Log("ray tracing: lamp page %s",share?"ready":"not available");
    return share!=nullptr;
}
// The game may change its list at any moment: it is copied in one go, and a fault costs one picture's lamps.
static DWORD copy(BYTE* to,DWORD most) {
    __try {
        const BYTE* list=(const BYTE*)(uintptr_t)*g_rlList;
        const DWORD n=*g_rlCount;
        if(!list || n>4096)return 0;
        memcpy(to,list,std::min(n,most)*0x80);
        return std::min(n,most);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void write(LONG seq,P eye) {
    if(!wanted || !open() || !Lamps::where())return;
    iv6rt::LightPage& page=share->page[UINT(seq)%iv6rt::PAGES];
    page.frame=-1;
    page.count=0;
    page.night=f.night;
    // The nearest ones count most: everything within reach is collected, then the farthest go.
    static std::vector<std::pair<float,iv6rt::Light>> all;
    all.clear();
    {
        static BYTE list[1024*0x80];
        const DWORD n=copy(list,1024);
        for(DWORD i=0;i<n;i++) {
            const float* q=(const float*)(list+i*0x80);
            const int* d=(const int*)q;
            const int type=d[17];
            const float power=q[16], reach=q[21];
            if(type<0 || type>3 || type==1 || !(power>.02f) || !(reach>.6f) || reach>120 || !(q[12]+q[13]+q[14]>.01f))continue;
            iv6rt::Light l{};
            memcpy(l.p,q+8,12);
            memcpy(l.d,q,12);
            l.range=reach;
            for(int k=0;k<3;k++)l.c[k]=q[12+k]*power;
            l.kind=type>=2?2.f:0.f;
            l.outer=q[23];
            l.inner=q[22];
            l.fill=(d[18]&0x10)?1.f:0.f;
            l.size=reach>10?.16f:.06f;
            const float x=l.p[0]-eye.x, y=l.p[1]-eye.y, z=l.p[2]-eye.z;
            const float away=sqrtf(x*x+y*y+z*z)-reach;
            if(away>180)continue;
            all.push_back({away,l});
        }
    }
    if(all.size()>iv6rt::LIGHTS-64) {
        std::nth_element(all.begin(),all.begin()+(iv6rt::LIGHTS-64),all.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        all.resize(iv6rt::LIGHTS-64);      // the rest is for what glows
    }
    for(const auto& q:all)page.at[page.count++]=q.second;
    MemoryBarrier();
    page.frame=seq;
    share->now=seq;
    static DWORD told=0;
    if(GetTickCount()-told>15000) {
        told=GetTickCount();
        Log("ray tracing: %ld lamps handed over, night %.2f",page.count,page.night);
    }
}
}
