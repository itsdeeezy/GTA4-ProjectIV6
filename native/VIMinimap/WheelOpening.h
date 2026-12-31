// Each recipe is an index fingerprint and a list of triangle cuts. Interpolate the game's
// live vertices at the border to retain the original paint, UVs, dirt and skinning.
struct WellRecord {
    DWORD model,style,nv,pc,stride,hash,ncuts,size;
    const WORD* words()const{return reinterpret_cast<const WORD*>(this+1);}
};
static std::map<unsigned,std::vector<const WellRecord*>> wellRecords;
static BYTE wellCandidates[65536];
struct WellInstance {int model,style,handle;float x,y,z,px,py,pz;};
static WellInstance wellFits[12];
static volatile LONG wellCount=0;
static std::mutex wellMutex;
static DWORD wellAt=0;
static bool LoadWells() {
    DWORD n=0;auto p=Packed::get(181,n);
    if(!p||n<36||memcmp(p,"BLD2",4))return false;
    const BYTE* end=p+n;p+=4;
    unsigned count=0;
    while(p<end){
        if(size_t(end-p)<sizeof(WellRecord))return false;
        const auto* q=(const WellRecord*)p;
        if(!q->nv||q->nv>65535||q->pc>65535||!q->style||q->size<60||
           (q->size&3)||q->size>size_t(end-p)-sizeof(WellRecord))return false;
        wellCandidates[q->nv]=1;g_kindNv[q->nv&65535]|=2;
        wellRecords[q->nv+(q->pc<<16)].push_back(q);
        p+=sizeof(WellRecord)+q->size;count++;
    }
    Log("wheel opening: %u profiles for body and trim",count);
    return count>0;
}
extern "C" __declspec(dllexport) int __cdecl MM_Wells(const WellInstance* a,int n) {
    if(n<0||n>12 || (n && !a))return 0;
    if(n){
        static const bool loaded=LoadWells();
        if(!loaded)return 0;
    }
    std::lock_guard<std::mutex> guard(wellMutex);
    if(n)memcpy(wellFits,a,n*sizeof(WellInstance));
    wellAt=GetTickCount();InterlockedExchange(&wellCount,n);
    return 1;
}
static DWORD WheelHash(const void* data,UINT count) {
    DWORD h=2166136261u;
    for(UINT i=0;i<count;i++)h=(h^((const BYTE*)data)[i])*16777619u;
    return h;
}
// The directory follows the record within the resource. Each block is DWORD aligned.
// 0 trim removals, 1..5 sill edits, 6 integral flares, 7..10 apertures.
static bool MatchesPress(const WellRecord* r, int style) {
    int s=(style&31)/5, a=(style&31)%5;
    if(r->style & ((style&480)<<6))return true;
    return (s>0 && s<=5 && (r->style & (1u|(1u<<s)))) ||
           (a==1 && (r->style&64)) || (a && (r->style&(1u<<(6+a))));
}
#include "SultanSkin.h"
#include "RockerBridge.h"
#include "DoorReturn.h"
struct WellMesh {
    std::vector<BYTE> vertices;
    std::vector<WORD> indices;
    bool fill(const WellRecord& source,const WORD* indexes,int option) {
        RockerBridge rocker;
        if(!rocker.select(source,option))return false;
        const auto& r=rocker.substitute?*rocker.substitute:source;
        auto data=reinterpret_cast<const BYTE*>(r.words());
        const DWORD* offsets=reinterpret_cast<const DWORD*>(data);
        const DWORD s=(option&31)/5,a=(option&31)%5;
        if(r.size<60||s>5||r.stride<44||r.stride>68||r.stride%4)return false;
        auto apply=[&](unsigned n)->bool {
            if(n!=15 && (!n||!offsets[n]))return true;
            unsigned o=n==15?r.ncuts:offsets[n];
            if(o>r.size-4)return false;
            unsigned k=*reinterpret_cast<const DWORD*>(data+o);
            if(k>(r.size-o-4)/14)return false;
            const short* val=reinterpret_cast<const short*>(data+o+4);
            for(unsigned j=0;j<k;j++,val+=7) {
                unsigned v=WORD(val[0]);
                if(v>=r.nv)return false;
                float* p=reinterpret_cast<float*>(vertices.data()+v*r.stride);
                for(int i=0;i<3;i++){
                    p[i]+=val[i+1]*.00001f;
                    p[5+i]+=val[i+4]*(1.f/16000.f);
                }
            }
            return true;
        };
        if((a==2 && (r.style&0x20000000u) && !apply(15))||!apply(s)||(a==1&&!apply(6))||((option&256)&&!apply(14)))return false;
        std::vector<unsigned char> skip;
        for(int group=0;group<4;group++) {
            unsigned col=group?group+10:0;
            if(group ? !(option & (16<<group)) : !s)continue;
            unsigned o=offsets[col];
            if(!o)continue;
            if(o>r.size-4)return false;
            unsigned n=*reinterpret_cast<const DWORD*>(data+o);
            if(n>(r.size-o-4)/2)return false;
            auto t=reinterpret_cast<const WORD*>(data+o+4);
            if(skip.empty())skip.assign(r.pc,0);
            for(unsigned j=0;j<n;j++){if(t[j]>=r.pc)return false;skip[t[j]]=1;}
        }
        unsigned pos=a?offsets[6+a]:0;
        DWORD cuts=0,len=0;
        if(pos){
            if(pos>r.size-8)return false;
            cuts=*reinterpret_cast<const DWORD*>(data+pos);
            len=*reinterpret_cast<const DWORD*>(data+pos+4);pos+=8;
            if(cuts>r.pc || len>r.size-pos || (len&3) || len<cuts*4)return false;
        }
        auto it=reinterpret_cast<const WORD*>(data+pos),end=it+len/2;
        size_t n=r.nv;
        size_t count=n+(len-cuts*4)/4;
        if(count>65535)return false;
        vertices.resize(count*r.stride);
        indices.clear();
        indices.reserve((r.pc-cuts)*3+count-n);
        for(unsigned i=0;i<r.pc;i++){
            auto tri=indexes+i*3;
            if(tri[0]>=r.nv||tri[1]>=r.nv||tri[2]>=r.nv)return false;
            if(it==end||it[0]!=i){
                if(skip.empty()||!skip[i])indices.insert(indices.end(),tri,tri+3);
                continue;
            }
            if(end-it<2)return false;
            int m=3*it[1];it+=2;
            if(end-it<2*m || n+m>count)return false;
            const BYTE* x=vertices.data()+tri[0]*r.stride;
            const BYTE* y=vertices.data()+tri[1]*r.stride;
            const BYTE* z=vertices.data()+tri[2]*r.stride;
            for(int k=0;k<m;k++,it+=2){
                const float u=it[0]*(1.f/65535.f),v=it[1]*(1.f/65535.f),w=1.f-u-v;
                BYTE* dst=vertices.data()+n*r.stride;
                for(UINT off=0;off<r.stride;off+=4){
                    if(off==12||off==16){memcpy(dst+off,x+off,4);continue;}
                    if(off==32){
                        for(int j=0;j<4;j++)dst[off+j]=BYTE(x[off+j]*w+y[off+j]*u+z[off+j]*v+.5f);
                        continue;
                    }
                    *(float*)(dst+off)=*(const float*)(x+off)*w+*(const float*)(y+off)*u+*(const float*)(z+off)*v;
                }
                if(skip.empty()||!skip[i])indices.push_back(WORD(n));
                n++;
            }
        }
        const size_t nativeEnd=indices.size();
        return it==end && n==count && AddDoorReturn(r,a,vertices,indices) && AddFormedSkin(r,a,vertices,indices) && rocker.append(vertices,indices,nativeEnd);
    }
};
// Render-thread cache. No writes to the game's shared buffers, originals rebound on every exit.
struct WellBuffer {
    const WellRecord *recipe=nullptr;
    IDirect3DVertexBuffer9 *source=nullptr,*vb=nullptr;
    IDirect3DIndexBuffer9 *orig=nullptr,*ib=nullptr;
    DWORD used=0;int owner=-1,option=-1;UINT nv=0,pc=0;
    void clear(){
        if(vb)vb->Release();
        if(ib)ib->Release();
        vb=nullptr;ib=nullptr;recipe=nullptr;source=nullptr;orig=nullptr;
    }
    bool make(IDirect3DDevice9* d,const WellRecord* q, IDirect3DVertexBuffer9* v, IDirect3DIndexBuffer9* i,int h,int profile){
        D3DVERTEXBUFFER_DESC vd={};D3DINDEXBUFFER_DESC id={};
        if(FAILED(v->GetDesc(&vd))||FAILED(i->GetDesc(&id))||id.Format!=D3DFMT_INDEX16 ||
           vd.Size<q->nv*q->stride || id.Size<q->pc*6)return false;
        WellMesh mesh;
        void* ptr=nullptr;
        std::vector<WORD> indices(q->pc*3);
        if(FAILED(i->Lock(0,q->pc*6,&ptr,D3DLOCK_READONLY)))return false;
        memcpy(indices.data(),ptr,q->pc*6);i->Unlock();
        if(WheelHash(indices.data(),q->pc*6)!=q->hash)return false;
        mesh.vertices.resize(q->nv*q->stride);
        if(FAILED(v->Lock(0,q->nv*q->stride,&ptr,D3DLOCK_READONLY)))return false;
        memcpy(mesh.vertices.data(),ptr,q->nv*q->stride);v->Unlock();
        if(!mesh.fill(*q,indices.data(),profile))return false;
        const UINT bytes=(UINT)mesh.vertices.size(),ibytes=(UINT)mesh.indices.size()*2;
        if(!bytes)return false;
        if(!ibytes) {
            source=v;orig=i;owner=h;option=profile;recipe=q;pc=nv=0;
            return true;
        }
        clear();
        if(FAILED(d->CreateVertexBuffer(bytes,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb,nullptr)) ||
           FAILED(d->CreateIndexBuffer(ibytes,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr)) ||
           FAILED(vb->Lock(0,bytes,&ptr,0))){clear();return false;}
        memcpy(ptr,mesh.vertices.data(),bytes);vb->Unlock();
        if(FAILED(ib->Lock(0,ibytes,&ptr,0))){clear();return false;}
        memcpy(ptr,mesh.indices.data(),ibytes);ib->Unlock();
        source=v;orig=i;owner=h;option=profile;recipe=q;nv=bytes/q->stride;pc=ibytes/6;
        Log("Blender body %u/%d vehicle %d %08X %u -> %u tris (mask %X)",q->model,profile,h,q->hash,q->pc,pc,q->style);
        return true;
    }
};
static WellBuffer wellBuffers[72];
static void WheelRelease(){ for(auto& b:wellBuffers)b.clear(); }
static bool WheelDraw(IDirect3DDevice9* d, INT base,UINT mi,UINT nv,UINT si,UINT pc,HRESULT& result){
    if(!wellCount || nv>65535 || !wellCandidates[nv] || pc>65535 || base || mi || si)return false;
    const auto found=wellRecords.find(nv+(pc<<16));
    if(found==wellRecords.end())return false;
    float pos[4];
    if(SetVSCF_og)memcpy(pos,g_vsc[3],sizeof pos);
    else if(FAILED(d->GetVertexShaderConstantF(3,pos,1)))return false;
    const DWORD tick=GetTickCount();
    const WellRecord* record=nullptr;
    int handle=-1,profile=-1;
    {
        std::lock_guard<std::mutex> guard(wellMutex);
        if(tick-wellAt>2300 && wellAt-tick>32)return false;
        float best=1.30f*1.30f;
        for(int j=0;j<wellCount;j++){
            const auto& a=wellFits[j];
            for(const auto q:found->second){
                if(int(q->model)!=a.model || !MatchesPress(q,a.style))continue;
                const float x=pos[0]-a.x,y=pos[1]-a.y,z=pos[2]-a.z;
                const float vx=a.px-a.x,vy=a.py-a.y,vz=a.pz-a.z;
                const float t=std::clamp((x*vx+y*vy+z*vz)/(.0001f+vx*vx+vy*vy+vz*vz),-.6f,1.75f);
                float r=(x-t*vx)*(x-t*vx)+(y-t*vy)*(y-t*vy)+(z-t*vz)*(z-t*vz);
                if(r<best){best=r;record=q;handle=a.handle;profile=a.style;}
            }
        }
    }
    if(!record)return false;
    IDirect3DVertexBuffer9* vb=nullptr;UINT off=0,stride=0;
    if(FAILED(d->GetStreamSource(0,&vb,&off,&stride))||!vb)return false;
    IDirect3DIndexBuffer9* ib=nullptr;
    if(off!=0||stride!=record->stride||FAILED(d->GetIndices(&ib))||!ib){vb->Release();return false;}
    WellBuffer* out=nullptr;
    WellBuffer* evict=wellBuffers;
    for(auto& b:wellBuffers){
        if(b.recipe==record && b.owner==handle && b.option==profile && b.source==vb && b.orig==ib){out=&b;break;}
        if(!b.recipe || (evict->recipe && tick-b.used>tick-evict->used))evict=&b;
    }
    if(!out) {
        try { if(evict->make(d,record,vb,ib,handle,profile))out=evict; } catch(...) {evict->clear();}
    }
    bool did=false;
    if(out){
        out->used=tick;
        if(!out->pc){did=true;result=D3D_OK;}
        else if(SUCCEEDED(d->SetStreamSource(0,out->vb,0,stride))){
            if(SUCCEEDED(d->SetIndices(out->ib))){
                result=DIP_og(d,D3DPT_TRIANGLELIST,0,0,out->nv,0,out->pc);
                did=SUCCEEDED(result);
                d->SetIndices(ib);
            }
            d->SetStreamSource(0,vb,off,stride);
        }
    }
    vb->Release();ib->Release();return did;
}

#include "FormedRTX.h"
