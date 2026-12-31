
static const FilmImage *FilmInfo(int id) {
    for(const auto &slot:filmImages)if(slot.id==id)return &slot;
    return nullptr;
}
static IDirect3DTexture9* FilmUpload(IDirect3DDevice9* dev,const FilmImage &info){
    DWORD bytes=0;auto raw=Packed::get(info.res,bytes);if(!raw)return nullptr;
    struct Done{DWORD id;~Done(){Packed::drop(id);}} done{(DWORD)info.res};      // copied once, then closed again
    IDirect3DTexture9 *tex=nullptr;
    if(FAILED(dev->CreateTexture(info.dim,info.dim,info.levels,0,D3DFMT_DXT1,D3DPOOL_MANAGED,&tex,nullptr)) || !tex)return nullptr;
    DWORD cursor=0;
    for(int lv=0;lv<info.levels;lv++) {
        int w=info.dim>>lv,row=2*w;
        D3DLOCKED_RECT lock={};
        if(w<4 || cursor+row*(w/4)>bytes || FAILED(tex->LockRect(lv,&lock,nullptr,0))){tex->Release();return nullptr;}
        bool valid=lock.pBits && lock.Pitch>=row;
        if(valid){
            BYTE* dst=static_cast<BYTE*>(lock.pBits);
            for(int y=0;y<w/4;y++){
                memcpy(dst+y*lock.Pitch,raw+cursor,row);cursor+=row;
            }
            // In eight flat BC1 blocks only the unused second endpoint changes.
            // This makes Remix's six finish keys unique with zero visual delta.
            if(lv==0)for(int i=0;i<8;i++){
                const int off=info.patch[i];
                if(off<0 || off+2>w*row/4 || off%8!=2){valid=false;break;}
                memcpy(dst+(off/row)*lock.Pitch+off%row,&info.value[i],2);
            }
        }
        if(FAILED(tex->UnlockRect(lv)) || !valid){tex->Release();return nullptr;}
    }
    if(bytes!=cursor){tex->Release();return nullptr;}
    return tex;
}
static void FilmFrame(IDirect3DDevice9* dev,PartTex &e) {
    if(!e.key){
        auto *prior=e.col;
        e.colKey=0;e.col=nullptr;
        if(prior)prior->Release();
        return;
    }
    if(!e.d3d || e.col)return;
    auto *spec=FilmInfo(e.id);
    if(!spec)return;
    auto *image=FilmUpload(dev,*spec);
    if(image){e.col=image;MemoryBarrier();e.colKey=1;Log("film paint: neutral texture ready id=%d",e.id);}
}
extern "C" __declspec(dllexport) int __cdecl MM_FilmPaint(int id,int on){
    if(id<43000 || id>=44000 || !FilmInfo(id))return -1;
    InterlockedExchange(&g_mptWant,1);
    int k=MptFind(id);
    if(k<0){
        if(!on)return 1;
        if(g_mptN>=MPT_MAX)return -1;
        k=g_mptN;
        PartTex &e=g_mpt[k];e.id=id;e.key=0;e.colKey=0;e.col=nullptr;e.d3d=nullptr;
        MemoryBarrier();InterlockedIncrement(&g_mptN);
    }
    PartTex &e=g_mpt[k];
    DWORD desired=on?1:0;
    if(e.key!=desired){e.key=desired;Log("film paint: id=%d requested=%d",id,on);}
    return !on || (e.colKey==1 && e.col && MptTagFind(id)!=nullptr)?1:0;
}
