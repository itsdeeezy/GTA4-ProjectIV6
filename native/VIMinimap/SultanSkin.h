// A shell belongs to the matched vehicle's original paint draw. Bind indices
// differ by LOD. Keep the car's skinning, wetness, paint and dirt constants.
static bool AddFormedSkin(const WellRecord& r, unsigned arch, std::vector<BYTE>& verts, std::vector<WORD>& idx){
    if(r.model!=1050 || (arch!=3 && arch!=4) || r.stride!=52)return true;
    const bool painted=(r.nv==2975 && r.pc==3043 && r.hash==0x5B882007u) ||
                       (r.nv==1359 && r.pc==1170 && r.hash==0xA3F2E679u) ||
                       (r.nv==197 && r.pc==132 && r.hash==0x35F33954u);
    if(!painted)return true;
    DWORD bytesAll=0;const BYTE* src=Packed::get(183,bytesAll);const size_t size=bytesAll;
    if(!src||size<4||memcmp(src,"SKN1",4))return false;
    const size_t base=verts.size()/52;
    for(size_t pos=4;pos<size;){
        if(size-pos<20)return false;
        DWORD key[5];
        memcpy(key,src+pos,20);pos+=20;
        size_t nv=key[3], faces=key[4];
        if(!nv||nv>65535||!faces||faces>65535)return false;
        size_t bytes=52*nv, block=bytes+6*faces;
        if(size-pos<block)return false;
        if(key[0]==r.hash && key[1]==r.nv && key[2]==arch){
            if(nv+base>65535 || idx.size()+faces*3>65535*3)return false;
            const WORD* ix=reinterpret_cast<const WORD*>(src+pos+bytes);
            idx.reserve(idx.size()+3*faces);
            for(size_t k=0;k<3*faces;k++){
                if(ix[k]>=nv)return false;
                idx.push_back(WORD(base+ix[k]));
            }
            verts.insert(verts.end(),src+pos,src+pos+bytes);
            return true;
        }
        pos+=block;
    }
    return false;
}
