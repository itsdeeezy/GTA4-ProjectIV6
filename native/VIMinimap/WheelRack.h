// Mounted wheels use a small fixed set of streamed models. Each mesh is identified by
// its index order, size and layout. The chosen face only replaces that exact surface.
namespace RimLibrary {
struct Stamp {DWORD nv,pc,stride,hash,bank,material;float scale,shift;};
struct Part {DWORD nv,pc;const float* data;const WORD* ix;};
struct Design {Part part[3];};
static const Stamp* stamps=nullptr;
static DWORD stampCount=0,designCount=0;
static Design designs[96]={};
static volatile LONG active[36]={},generations[36]={},ready=0;
static BYTE candidate[65536]={};
static bool Load() {
    DWORD n=0;auto p=Packed::get(182,n);
    if(!p||n<12||memcmp(p,"RIM1",4))return false;
    auto end=p+n;
    stampCount=((DWORD*)p)[1];designCount=((DWORD*)p)[2];p+=12;
    if(!designCount||designCount>96||stampCount!=132||stampCount*sizeof(Stamp)>size_t(end-p))return false;
    stamps=(const Stamp*)p;p+=stampCount*sizeof(Stamp);
    for(UINT k=0;k<stampCount;k++){
        const auto& q=stamps[k];
        if(q.nv>65535||q.pc>65535||q.bank>=36||q.material>3||q.stride!=(q.material?60:(q.bank>=12?68:52))||!(q.scale>.75f&&q.scale<1.3f))return false;
        candidate[q.nv]=1;g_kindNv[q.nv&65535]|=1;
    }
    for(UINT j=0;j<designCount;j++)for(auto& a:designs[j].part) {
        if(end-p<8)return false;
        a.nv=((DWORD*)p)[0];a.pc=((DWORD*)p)[1];p+=8;
        if(!a.nv||a.nv>65535||a.pc>65535||a.nv*32+((a.pc*6+3)&~3u)>size_t(end-p))return false;
        a.data=(const float*)p;p+=a.nv*32;
        a.ix=(const WORD*)p;p+=((a.pc*6+3)&~3u);
        for(UINT i=0;i<a.pc*3;i++)if(a.ix[i]>=a.nv)return false;
    }
    if(p!=end)return false;
    Log("Wheels: %u castings, %u material slots",designCount,stampCount);
    InterlockedExchange(&ready,1);
    return true;
}
struct Buffer {
    const Stamp* stamp=nullptr;
    UINT nv=0,pc=0;
    LONG style=0,gen=0;
    IDirect3DVertexBuffer9 *source=nullptr,*vb=nullptr;
    IDirect3DIndexBuffer9 *orig=nullptr,*ib=nullptr;
    void clear() {
        if(vb)vb->Release();if(ib)ib->Release();
        stamp=nullptr;source=nullptr;orig=nullptr;vb=nullptr;ib=nullptr;
    }
    bool upload(IDirect3DDevice9* d,const Stamp& q,LONG choice,LONG generation,IDirect3DVertexBuffer9* v,IDirect3DIndexBuffer9* i) {
        clear();
        const auto& design=designs[choice%100-1];
        const int size=choice/100;
        static const float depths[]={.109f,.119f,.129f,.135f,.145f,.168f};
        const float scale=(22+size*2)/26.f,shift=.129f-depths[size];
        const Part *a=&design.part[q.material==3?0:q.material],*b=q.material==3?&design.part[2]:nullptr;
        nv=a->nv+(b?b->nv:0);pc=a->pc+(b?b->pc:0);
        if(nv>65535||!pc)return false;
        void* ptr=nullptr;
        if(FAILED(d->CreateVertexBuffer(nv*q.stride,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb,nullptr)) ||
           FAILED(d->CreateIndexBuffer(pc*6,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr))||
           FAILED(vb->Lock(0,0,&ptr,0))){clear();return false;}
        for(UINT k=0;k<nv;k++){
            auto f=k<a->nv?a->data+8*k:b->data+8*(k-a->nv);
            auto t=(float*)((BYTE*)ptr+q.stride*k);
            t[0]=f[0]+shift;t[1]=f[1]*scale;t[2]=f[2]*scale;
            ((DWORD*)t)[3]=0x00ff0000;((DWORD*)t)[4]=0;
            float x=f[3],y=f[4]/scale,z=f[5]/scale;
            float il=1.f/sqrtf(std::max(x*x+y*y+z*z,1.e-12f));
            t[5]=x*il;t[6]=y*il;t[7]=z*il;
            ((DWORD*)t)[8]=0x00e6e6e6;
            t[9]=f[6];t[10]=f[7];
            if(q.stride==52){t[11]=t[9];t[12]=t[10];}
            else {
                float l=sqrtf(x*x+y*y);
                if(q.stride==68){
                    t[11]=t[9];t[12]=t[10];
                    t[13]=0;t[14]=1;t[15]=0;t[16]=-1;
                } else {
                    t[11]=l>.001f?y/l:0.f;t[12]=l>.001f?-x/l:(z<0.f?-1.f:1.f);t[13]=0;t[14]=1;
                }
            }
        }
        vb->Unlock();
        if(FAILED(ib->Lock(0,0,&ptr,0))){clear();return false;}
        memcpy(ptr,a->ix,a->pc*6);
        if(b)for(UINT k=0;k<b->pc*3;k++)((WORD*)ptr)[3*a->pc+k]=WORD(a->nv+b->ix[k]);
        ib->Unlock();
        stamp=&q;source=v;orig=i;style=choice;gen=generation;
        Log("Rim %ld bank %u material %u, %u tris",style%100,q.bank,q.material,pc);
        return true;
    }
};
static Buffer buffers[36][3];
static void Release(){for(auto& row:buffers)for(auto& b:row)b.clear();}
static bool Draw(IDirect3DDevice9* d,INT base,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& result) {
    if(!ready||nv>65535||!candidate[nv]||base||mi||si||pc>65535)return false;
    // Without a fitted rim there is nothing to swap, but every stock wheel in the street was locked and hashed on every draw.
    static bool held=false;static LONG asked=-1,chosen=0;
    if(const LONG now=g_presents;now!=asked){asked=now;chosen=0;for(LONG k:active)chosen|=k;}
    if(!chosen){if(held){for(auto& row:buffers)for(auto& b:row)b.clear();held=false;}return false;}
    held=true;
    IDirect3DVertexBuffer9* vb=nullptr;UINT off=0,stride=0;
    if(FAILED(d->GetStreamSource(0,&vb,&off,&stride))||!vb)return false;
    IDirect3DIndexBuffer9* ib=nullptr;
    if(off||FAILED(d->GetIndices(&ib))||!ib){vb->Release();return false;}
    Buffer* out=nullptr;
    for(auto& row:buffers)for(auto& b:row){
        auto s=b.stamp;
        if(!s||b.source!=vb||b.orig!=ib||s->stride!=stride||s->nv!=nv||s->pc!=pc)continue;
        if(b.style==active[s->bank]&&b.gen==generations[s->bank])out=&b;
        else if(!active[s->bank])b.clear();
    }
    if(!out){
        D3DINDEXBUFFER_DESC desc={};void* p=nullptr;
        if(SUCCEEDED(ib->GetDesc(&desc))&&desc.Format==D3DFMT_INDEX16&&desc.Size>=pc*6&&SUCCEEDED(ib->Lock(0,pc*6,&p,D3DLOCK_READONLY))){
            auto hash=WheelHash(p,pc*6);ib->Unlock();
            for(UINT k=0;k<stampCount;k++){
                const auto& q=stamps[k];
                if(q.stride!=stride||q.nv!=nv||q.pc!=pc||q.hash!=hash)continue;
                LONG generation=generations[q.bank],choice=active[q.bank];
                if(choice>0 && choice/100<6 && choice%100>0 && choice%100<=LONG(designCount)){
                    auto& b=buffers[q.bank][q.material==3?2:q.material];
                    if(b.upload(d,q,choice,generation,vb,ib))out=&b;
                }
                break;
            }
        }
    }
    bool did=false;
    if(out&&SUCCEEDED(d->SetStreamSource(0,out->vb,0,stride))){
        if(SUCCEEDED(d->SetIndices(out->ib))){
            result=DIP_og(d,D3DPT_TRIANGLELIST,0,0,out->nv,0,out->pc);
            did=SUCCEEDED(result);
            if(did && out->stamp->bank>=12 && out->stamp->material==0)
                HotTrack::capture(d,out->stamp->bank-12,out->vb,out->ib,out->nv,out->pc);
            d->SetIndices(ib);
        }
        d->SetStreamSource(0,vb,off,stride);
    }
    vb->Release();ib->Release();return did;
}
}
extern "C" __declspec(dllexport) int __cdecl MM_RimFace(int bank,int id,int cm,int type) {
    using namespace RimLibrary;
    static const bool ok=RimLibrary::Load();
    if(!ok||bank<0||bank>=12||id<0||(id>40 && !(id==47 && cm==24 && designCount==47))||cm<22||cm>32||cm%2||type<0||type>2)return 0;
    for(int group=0;group<3;group++) {
        int k=bank+12*group;
        int chosen=group==0?id:group+40+type*2;
        int code=id==0?0:chosen+100*((cm-22)/2);
        if(InterlockedExchange(&active[k],code)!=code)InterlockedIncrement(&generations[k]);
    }
    return 1;
}
