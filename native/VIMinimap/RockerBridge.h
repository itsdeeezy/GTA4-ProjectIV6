// Optional RKR1 resource paired with the model's BLD2 draw signatures.
// Both D3D9 and the RTX provider call this through WellMesh::fill.
struct RockerBridge {
    const WellRecord* substitute=nullptr;
    const BYTE* vb=nullptr;
    const WORD* ib=nullptr;
    unsigned nv=0,faces=0;
    bool select(const WellRecord& src,int style){
        const unsigned skirt=(unsigned(style)&31u)/5u;
        const bool banshee=src.model==2u && skirt>=1u && skirt<=2u && (src.style&(1u<<skirt));
        if(!banshee && (src.model!=1050 || (style!=375 && style!=381)))return true;
        if(!banshee && !((src.nv==2975 && src.pc==2220 && src.stride==68 && src.hash==0x8a2280e0u) ||
             (src.nv==2975 && src.pc==2994 && src.stride==68 && src.hash==0xf97e6b7du) ||
             (src.nv==1359 && src.pc==1170 && src.stride==52 && src.hash==0xa3f2e679u) ||
             (src.nv==2936 && src.pc==2031 && src.stride==68 && src.hash==0x7ae0839eu) ||
             (src.nv==247 && src.pc==145 && src.stride==68 && src.hash==0x41866b70u) ||
             (src.nv==197 && src.pc==132 && src.stride==52 && src.hash==0x35f33954u)))return true;
        DWORD bytesAll=0;const BYTE* start=Packed::get(banshee?185:184,bytesAll);size_t size=bytesAll;
        if(!start||size<4||memcmp(start,banshee?"BSR1":"RKR1",4))return false;
        for(size_t offset=4;offset<size;){
            if(size-offset<16+sizeof(WellRecord))return false;
            auto k=reinterpret_cast<const DWORD*>(start+offset);offset+=16;
            auto r=reinterpret_cast<const WellRecord*>(start+offset);offset+=sizeof(WellRecord);
            if((banshee?(k[0]<1||k[0]>2):(k[0]!=3&&k[0]!=4))||k[1]>65535||k[2]>65535||r->model!=src.model||
                (r->stride!=52&&r->stride!=68)||r->size<60||(r->size&3)||r->size>size-offset)return false;
            offset+=r->size;
            size_t bytes=k[1]*r->stride,block=(bytes+6*k[2]+3u)&~size_t(3);
            if(block>size-offset)return false;
            if(k[0]==(banshee?skirt:unsigned(style==375?3:4))&&r->hash==src.hash&&r->nv==src.nv&&r->pc==src.pc&&
               r->stride==src.stride&&r->style==src.style&&r->ncuts==src.ncuts){
                if(WheelHash(src.words(),src.size)!=k[3])return false;
                substitute=r;
                nv=k[1];faces=k[2];
                vb=start+offset;ib=reinterpret_cast<const WORD*>(vb+bytes);
                return true;
            }
            offset+=block;
        }
        return false;
    }
    bool append(std::vector<BYTE>& v,std::vector<WORD>& i,size_t nativeEnd)const{
        if(!substitute)return true;
        const size_t stride=substitute->stride;
        const size_t base=v.size()/stride;
        if(v.size()%stride||base+nv>65535||i.size()+faces*3>65535*3)return false;
        for(size_t j=0;j<3*faces;j++)if(ib[j]>=nv)return false;
        v.insert(v.end(),vb,vb+nv*stride);
        i.reserve(i.size()+3*faces);
        size_t fixedCount=0;
        if(substitute->nv==1359 && substitute->pc==1170 && stride==52) {
            // The first run belongs to the fixed chassis, followed by the two rear doors.
            while(fixedCount<3*faces && vb[stride*ib[fixedCount]+18]==2)++fixedCount;
            if(fixedCount%3 || nativeEnd>i.size())return false;
            for(size_t j=fixedCount;j<3*faces;j++){
                const BYTE bone=vb[stride*ib[j]+18];
                if(bone!=5 && bone!=6)return false;
            }
            i.insert(i.begin()+nativeEnd,fixedCount,WORD(0));
            for(size_t j=0;j<fixedCount;j++)i[nativeEnd+j]=WORD(base+ib[j]);
        }
        for(size_t j=fixedCount;j<3*faces;j++)i.push_back(WORD(base+ib[j]));
        return true;
    }
};