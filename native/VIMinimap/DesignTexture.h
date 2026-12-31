#pragma once
// Bounded CPU handoff. Only the render thread owns the GPU objects.
struct IV6Canvas {
    DWORD *pixels;
    LONG serial, uploaded;
    volatile LONG mounted;
    int size;
    IDirect3DTexture9 *texture;
};
static IV6Canvas g_design[60];
static SRWLOCK g_designLock=SRWLOCK_INIT;
extern "C" __declspec(dllexport) int __cdecl MM_PartPaint(int id,float r,float g,float b);
extern "C" __declspec(dllexport) int __cdecl MM_Design(int id,const DWORD *pixels,int size)
{
    if(id<8300 || id>=8360 || !pixels || (size!=1024 && size!=2048))return 0;
    DWORD* buf=(DWORD*)HeapAlloc(GetProcessHeap(),0,4*size*size);
    if(!buf)return 0;
    memcpy(buf,pixels,4*size*size);
    int slot=id-8300;
    if(MptFind(id)<0)MM_PartPaint(id,0,0,0);
    if(MptFind(id)<0){HeapFree(GetProcessHeap(),0,buf);return 0;}
    AcquireSRWLockExclusive(&g_designLock);
    IV6Canvas& c=g_design[slot];
    DWORD* old=c.pixels;c.pixels=buf;c.size=size;
    c.serial=c.serial==0x7FFFFFFF?1:c.serial+1;
    ReleaseSRWLockExclusive(&g_designLock);
    if(old)HeapFree(GetProcessHeap(),0,old);
    return 1;
}
// The same car can share a saved design. The script retires the
// raster only after the last visible instance has lost the design.
extern "C" __declspec(dllexport) int __cdecl MM_DesignMounted(int id,int mounted){
    if(id<8300 || id>=8360)return 0;
    IV6Canvas& c=g_design[id-8300];
    DWORD *old=nullptr;
    AcquireSRWLockExclusive(&g_designLock);
    if(!mounted){
        old=c.pixels;c.pixels=nullptr;
    }
    InterlockedExchange(&c.mounted,mounted?1:-1);
    ReleaseSRWLockExclusive(&g_designLock);
    if(old)HeapFree(GetProcessHeap(),0,old);
    return 1;
}
static DWORD WeatherInk(DWORD p,int x,int y,int finish){
    if(!(p>>24))return p;
    const FinishSample &sample=g_finishPlain[((y&127)<<7)|(x&127)];
    unsigned k=(sample.dust*(finish&15))/18;
    int damage=(finish>>4)&3;
    unsigned a=(p>>24)*(765-damage*sample.scuff)/765;
    auto c=[&](int shift,int bias)->DWORD {
        unsigned v=(p>>shift)&255;
        return (v*(256-k)+(sample.soil+bias)*k+128)>>8;
    };
    return (a<<24)|(c(16,2)<<16)|(c(8,-3)<<8)|c(0,-12);
}
// Keep straight alpha for the game shader. Do the box filter in
// premultiplied space so clear neighbours cannot wash out coloured edges.
static DWORD IV6InkBox(DWORD a,DWORD b,DWORD c,DWORD d){
    const unsigned A=a>>24,B=b>>24,C=c>>24,D=d>>24,s=A+B+C+D;
    if(!s)return 0;
    auto channel=[&](unsigned shift)->DWORD{
        return ((((a>>shift)&255)*A+((b>>shift)&255)*B+((c>>shift)&255)*C+((d>>shift)&255)*D+s/2)/s)<<shift;
    };
    return (((s+2)/4)<<24)|channel(0)|channel(8)|channel(16);
}
static void IV6ShrinkInk(DWORD* out,const DWORD* src,int width,int pitch){
    for(int y=0;y<width;y+=2){
        const DWORD *a=src+y*pitch,*b=a+pitch;
        for(int x=0;x<width;x+=2)*out++=IV6InkBox(a[x],a[x+1],b[x],b[x+1]);
    }
}
// A one-texel colour gutter prevents white/black fringes when filtering straight-alpha ink.
// Read only opaque neighbours inside each car panel. Keep alpha exactly zero.
static void IV6InkGutter(DWORD* row,const DWORD* above,const DWORD* below,int n,int y){
    const int bank=n*13/16;
    if(y==0 || y==n/4 || y==n/2 || y==bank)above=nullptr;
    if(y+1==n/4 || y+1==n/2 || y+1==bank || y+1==n)below=nullptr;
    for(int x=0;x<n;x++){
        if(row[x]>>24)continue;
        DWORD p=0;
        if(x && !(y>=bank && x==n/2))p=row[x-1];
        if(!(p>>24) && x+1<n && !(y>=bank && x+1==n/2))p=row[x+1];
        if(!(p>>24) && above)p=above[x];
        if(!(p>>24) && below)p=below[x];
        if(p>>24)row[x]=p&0xffffff;
    }
}
static void IV6DesignFrame(IDirect3DDevice9* dev,PartTex& e)
{
    auto& c=g_design[e.id-8300];
    if(c.mounted<=0){
        e.col=nullptr;e.colKey=0;e.applied=0;
        if(InterlockedCompareExchange(&c.mounted,0,-1)==-1){
            auto prior=c.texture;c.texture=nullptr;c.uploaded=0;
            if(prior)prior->Release();
        }
        return;
    }
    const int finish=e.finish;
    if(!e.d3d || !TryAcquireSRWLockShared(&g_designLock))return;
    if(c.pixels && c.uploaded==c.serial && c.texture && e.applied==finish){
        e.col=c.texture;e.colKey=e.key;ReleaseSRWLockShared(&g_designLock);return;
    }
    DWORD *pixels=c.pixels; int size=c.size;LONG serial=c.serial;
    if(!pixels){ReleaseSRWLockShared(&g_designLock);return;}
    IDirect3DTexture9* image=c.texture;
    D3DSURFACE_DESC desc={};
    if(image && (FAILED(image->GetLevelDesc(0,&desc)) || desc.Width!=(UINT)size))image=nullptr;
    // 64x64 is the last useful level. Its rows still land on every UV panel boundary.
    const int levels=size==2048?6:1;
    DWORD* mipScratch=levels==1?nullptr:(DWORD*)HeapAlloc(GetProcessHeap(),0,size*size);
    if(levels>1 && !mipScratch){ReleaseSRWLockShared(&g_designLock);return;}
    if(!image && FAILED(dev->CreateTexture(size,size,levels,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&image,nullptr))){
        if(mipScratch)HeapFree(GetProcessHeap(),0,mipScratch);
        ReleaseSRWLockShared(&g_designLock);return;
    }
    bool ok=true;
    for(int i=0;i<levels;i++){
        D3DLOCKED_RECT lr={};
        if(FAILED(image->LockRect(i,&lr,nullptr,0))){ok=false;break;}
        const int n=size>>i, pitch=lr.Pitch/4;
        DWORD* dst=(DWORD*)lr.pBits;
        for(int y=0;y<n;y++){
            const DWORD* src=(i?mipScratch:pixels)+y*n;
            if(i || !finish)memcpy(dst+y*pitch,src,n*4);
            else for(int x=0;x<n;x++)dst[y*pitch+x]=WeatherInk(src[x],x,y,finish);
        }
        if(i+1<levels)IV6ShrinkInk(mipScratch,dst,n,pitch);
        if(levels>1)for(int y=0;y<n;y++){
            DWORD* row=dst+y*pitch;
            IV6InkGutter(row,y?row-pitch:nullptr,y+1<n?row+pitch:nullptr,n,y);
        }
        if(FAILED(image->UnlockRect(i))){ok=false;break;}
    }
    if(mipScratch)HeapFree(GetProcessHeap(),0,mipScratch);
    if(ok){
        IDirect3DTexture9* prior=c.texture;
        c.texture=image;c.uploaded=serial;e.applied=finish;
        e.col=image;MemoryBarrier();e.colKey=e.key;
        if(prior && prior!=image)prior->Release();
        if(serial==1)Log("design %d, %dx%d, %d levels active",e.id,size,size,levels);
    }else if(image!=c.texture)image->Release();
    ReleaseSRWLockShared(&g_designLock);
}
