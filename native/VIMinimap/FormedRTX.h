// Optional source-level bridge to the IV6 RTX vehicle renderer. Both callers
// build from the original buffers and the same immutable WellRecord recipes.
// No renderer dependency, global patch or mutation of a vehicle resource.
namespace FormedBody {
    constexpr unsigned revision=0x534B0017u;
    static unsigned long long key(unsigned model,unsigned style) {
        return (static_cast<unsigned long long>(revision)<<32)|(model<<16)|style;
    }
    static bool candidate(unsigned nv,unsigned pc,unsigned stride){
        return wellCount && nv && nv<=65535 && pc && pc<=65535 &&
               stride>=44 && stride<=68 && !(stride&3) && wellCandidates[nv];
    }
}
extern "C" __declspec(dllexport) unsigned __int64 __cdecl MM_WellRTXKey(
        unsigned nv,unsigned pc,unsigned stride,float x,float y,float z) {
    if(!FormedBody::candidate(nv,pc,stride))return 0;
    static volatile LONG queries=0;
    if(nv==2975 && InterlockedIncrement(&queries)<=12)
        Log("RTX skin query nv %u pc %u stride %u pos %.2f %.2f %.2f",nv,pc,stride,x,y,z);
    const auto found=wellRecords.find(nv+(pc<<16));
    if(found==wellRecords.end())return 0;
    std::lock_guard<std::mutex> guard(wellMutex);
    if(GetTickCount()-wellAt>2300u)return 0;
    unsigned __int64 answer=0;
    float best=1.30f*1.30f;
    for(int j=0;j<wellCount;j++){
        const auto& a=wellFits[j];
        if(a.model<=0 || a.model>65535 || a.style<=0 || a.style>511)continue;
        for(const auto q:found->second) {
            if(q->stride!=stride || int(q->model)!=a.model || !MatchesPress(q,a.style))continue;
            const float dx=x-a.x,dy=y-a.y,dz=z-a.z;
            const float vx=a.px-a.x,vy=a.py-a.y,vz=a.pz-a.z;
            const float t=std::clamp((dx*vx+dy*vy+dz*vz)/(.0001f+vx*vx+vy*vy+vz*vz),-.6f,1.75f);
            const float d=(dx-t*vx)*(dx-t*vx)+(dy-t*vy)*(dy-t*vy)+(dz-t*vz)*(dz-t*vz);
            if(d<best){best=d;answer=FormedBody::key(q->model,a.style);}
        }
    }
    static volatile LONG keys=0;
    if(nv==2975 && wellCount && InterlockedIncrement(&keys)<=16)
        Log("RTX skin vehicle %d profile %d pos %.2f %.2f %.2f match %d",wellFits[0].model,wellFits[0].style,
            wellFits[0].x,wellFits[0].y,wellFits[0].z,(int)(answer!=0));
    return answer;
}
extern "C" __declspec(dllexport) int __cdecl MM_WellRTXMesh(
        unsigned __int64 key,unsigned nv,unsigned pc,unsigned stride,
        const void* vertices,const unsigned short* indices,
        const void** outVertices,unsigned* outNv,const unsigned short** outIndices,unsigned* outPc){
    if(!outVertices||!outNv||!outIndices||!outPc)return -1;
    *outVertices=nullptr;*outNv=0;*outIndices=nullptr;*outPc=0;
    if(!vertices||!indices)return -1;
    if(!FormedBody::candidate(nv,pc,stride)||unsigned(key>>32)!=FormedBody::revision)return 0;
    unsigned model=unsigned(key>>16)&65535u,style=unsigned(key)&65535u;
    if(!model||!style||style>511)return 0;
    auto found=wellRecords.find(nv+(pc<<16));
    if(found==wellRecords.end())return 0;
    const auto hash=WheelHash(indices,pc*6);
    static volatile LONG calls=0;
    if(InterlockedIncrement(&calls)<=24)
        Log("RTX skin request %u/%u %u %u %08X",model,style,nv,pc,hash);
    for(const auto q:found->second){
        if(q->hash!=hash||q->stride!=stride||q->model!=model||!MatchesPress(q,style))continue;
        try{
            static thread_local WellMesh tmp;
            const BYTE* start=static_cast<const BYTE*>(vertices);
            tmp.vertices.assign(start,start+nv*stride);
            tmp.indices.clear();
            if(!tmp.fill(*q,indices,style))return -1;
            *outVertices=tmp.vertices.data();*outNv=unsigned(tmp.vertices.size()/stride);
            *outIndices=tmp.indices.data();*outPc=unsigned(tmp.indices.size()/3);
            static volatile LONG lines=0;
            if(InterlockedIncrement(&lines)<=64)
                Log("RTX formed skin %u/%u %08X tris %u -> %u",model,style,hash,pc,*outPc);
            return 1;
        }catch(...){return -1;}
    }
    return 0;
}
