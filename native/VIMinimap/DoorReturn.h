// The medium rear door can span an entire wheel arch with one chord.
// Restore that door material's own detailed skin only for arch2.
// The trailer uses the same draw stride, UV layers and remapped door palette.
static bool AddDoorReturn(const WellRecord& r, unsigned arch, std::vector<BYTE>& vertices, std::vector<WORD>& indices) {
    if (arch!=2 || !(r.style & 0x40000000u))return true;
    if (r.size<76 || r.stride<44 || r.stride>68 || vertices.size()%r.stride)return false;
    auto end=reinterpret_cast<const BYTE*>(r.words())+r.size;
    auto tail=reinterpret_cast<const DWORD*>(end-16);
    if(tail[0]!=0x31524f44u || !tail[1] || !tail[2] || tail[1]>65535 || tail[2]>65535)return false;
    const size_t nv=tail[1],nf=tail[2],base=vertices.size()/r.stride;
    const size_t bytes=nv*r.stride,ibSize=(6*nf+3)&~size_t(3);
    if(base+nv>65535 || indices.size()+3*nf>3*65535 ||
       tail[3]<60 || (tail[3]&3) || tail[3]+bytes+ibSize+16!=r.size)return false;
    auto vb=end-16-bytes-ibSize;
    auto ib=reinterpret_cast<const WORD*>(vb+bytes);
    for(size_t j=0;j<3*nf;j++)if(ib[j]>=nv)return false;
    vertices.insert(vertices.end(),vb,vb+bytes);
    indices.reserve(indices.size()+3*nf);
    for(size_t j=0;j<3*nf;j++)indices.push_back(WORD(base+ib[j]));
    return true;
}