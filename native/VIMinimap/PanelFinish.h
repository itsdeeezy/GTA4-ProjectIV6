// Project IV6 shop. The stock car owns cleanliness and impact state. Keep
// the dust pinned to the object UVs while dirt, paint and damage change.
// Two independent resolutions keep the per-colour budget small. The
// longer 295 mm repeat keeps weather variation out of the twill itself.
struct FinishSample { BYTE dust,soil,scuff,carbon; float sx,sy; };
static FinishSample g_finishPlain[128*128],g_finishCloth[256*256];
static unsigned FinishHash(int x,int y,int m) {
    unsigned a=(x&(m-1))*0xD1B54A35u+(y&(m-1))*0x9E3779B9u+0xd2b74407u;
    a^=a>>16; a*=0x7feb352du; a^=a>>15; a*=0x846ca68bu;
    return (a^(a>>16))&255;
}
static float FinishNoise(int x,int y,int step,int side) {
    int a=x/step,b=y/step,m=side/step;
    float u=(x%step)/(float)step,v=(y%step)/(float)step;
    u=u*u*(3-2*u);v=v*v*(3-2*v);
    return ((1-u)*FinishHash(a,b,m)+u*FinishHash(a+1,b,m))*(1-v)+
           ((1-u)*FinishHash(a,b+1,m)+u*FinishHash(a+1,b+1,m))*v;
}
static BYTE FinishByte(float a){return BYTE(a<0?0:a>255?255:a);}
static void FillFinishSamples(FinishSample *buf, int side) {
    bool fabric=side==256;
    for(int y=0;y<side;y++)for(int x=0;x<side;x++){
        FinishSample &s=buf[y*side+x];
        float grain=FinishNoise(x,y,1,side),mid=FinishNoise(x,y,4,side);
        float dirt=.31f*FinishNoise(x,y,16,side)+.27f*FinishNoise(x,y,8,side)+.19f*mid+.23f*grain;
        float stone=(grain>222 && mid>107.f)?(grain-222)*3.8f:0.f;
        s.dust=FinishByte(14.f+.354f*dirt+stone+(dirt>185.f?38.f:0.f));
        s.soil=FinishByte(65.f+.12f*grain+.095f*mid);
        // Broken, short strokes and tiny chips. Avoid uninterrupted lines
        // that would give away the repeat across an entire panel.
        int u=(y+side-x/5)&(side-1),v=(y+x/3)&(side-1);
        bool scrape=(x>16 && x<63 && (u==39 || u==42 || u==46)) ||
            (x>82 && x<118 && v==101) || (x>149 && x<182 && (v==155 || v==157));
        s.scuff=FinishByte(scrape && mid>110 && grain>56?72.f+.69f*grain:
            (dirt>170 && grain>214?(grain-214)*3.85f:0.f));
        if(!fabric)continue;
        // Two over and two under. Highlight each tow near the crest,
        // darken the channels, vary the fibres along the length.
        bool across=(((x/4+y/4)/2)&1)==0;
        int lane=across?y:x, run=across?x:y;
        float angle=3.14159265f*((lane&3)+.5f)/4.f;
        float fibre=FinishHash(lane,run/16,256)/255.f;
        float cross=cosf(angle);
        s.sx=across?0.f:cross; s.sy=across?cross:0.f;
        s.carbon=FinishByte(7.f+15.5f*sinf(angle)+3.f*fibre+grain*.010f+(across?13.f:0.f));
    }
}
static bool UploadFinish(IDirect3DDevice9 *dev, PartTex &e,DWORD key,int finish) {
    static bool ready=false;
    struct Steel { float gain,base; };
    static Steel grind[256*256];
    static bool steelReady=false;
    bool disc=e.id>=9600 && e.id<9624;
    if(disc && !steelReady) {
        for(int j=0;j<65536;j++) {
            int y=j>>8,x=j&255;
            float u=(x-127.5f)/256.f,v=(y-127.5f)/256.f;
            float r=sqrtf(u*u+v*v);
            float ring=4.f*sinf(r*558.f)+2.f*sinf(r*303.f)+1.5f*sinf(r*180.f);
            float groove=fabsf(r-.311f)<.002f || fabsf(r-.471f)<.0019f ? -36.f:0.f;
            float sweep=6.f*cosf(atan2f(v,u)*2.f+.85f);
            auto curve=[](float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);};
            float contact=curve((r-.278f)/.083f)*curve((.495f-r)/.059f);
            float band=.013f*sinf(r*337.f)+.013f*sinf(r*159.f)+.017f*sinf(r*77.f);
            grind[j].gain=.625f+.375f*contact+band;
            grind[j].base=133.f+ring+groove+sweep+.059f*FinishHash(x,y,256);
        }
        steelReady=true;
    }
    if(!ready){
        FillFinishSamples(g_finishPlain,128);
        FillFinishSamples(g_finishCloth,256);
        ready=true;
    }
    bool carbon=e.id>=9000 && e.id<9100,normal=e.id>=9400 && e.id<9500;
    const int side=(carbon || normal || disc)?256:128;
    const FinishSample *samples=side==256?g_finishCloth:g_finishPlain;
    IDirect3DTexture9* t=e.weather;
    if(!t) {
        if(FAILED(dev->CreateTexture(side,side,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,nullptr))||!t)return false;
        e.weather=t;
    }
    static DWORD px[256*256];
    float gloss=(key&255)/255.f;
    int alpha=(key>>24)<=1?255:(int)(key>>24);
    float amount=(finish&15)/15.f;
    float damage=((finish>>4)&3)/3.f;
    float density=carbon?.58f:(alpha!=255?.42f:1.f);
    if(e.id>=9100 && e.id<9300)density=.62f;
    for(int i=0;i<side*side;i++) {
        const FinishSample &s=samples[i];
if(disc) {
            // Directional grinding, thermal bands and two fine grooves. No glow on
            // the carrier, fasteners, caliper, drill bores or the tyre.
            const float hot=float((key>>16)&255)/255.f;
            auto curve=[](float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);};
            float skin=hot*grind[i].gain;
            float heat=curve((skin-.415f)/.455f);
            float core=curve((skin-.689f)/.301f);
            float iron=grind[i].base;
            float red=iron*.985f+heat*(255.f-iron*.985f);
            float green=iron+(19.f+core*91.f-iron)*heat;
            float blue=iron*1.017f+(5.f+core*14.f-iron*1.017f)*heat;
            px[i]=0xff000000u|(DWORD(FinishByte(red))<<16)|(DWORD(FinishByte(green))<<8)|FinishByte(blue);
            continue;
        }

        if(normal){
            float strength=.109f-.083f*gloss;
            float x=s.sx*strength, y=s.sy*strength;
            px[i]=0xff000000u|(DWORD(FinishByte((1.f+x)*127.5f+.5f))<<16)|(DWORD(FinishByte((1.f+y)*127.5f+.5f))<<8)|FinishByte((1.f+sqrtf(1.f-x*x-y*y))*127.5f+.5f);
            continue;
        }
        float d=s.dust*(amount/255.f)*density;
        float chip=s.scuff*(damage/255.f);
        float base=s.soil,exposed=s.scuff>165?193.f:47.f;
        auto channel=[&](int shift,float tint,float grime)->DWORD {
            float c=carbon?(s.carbon*(.72f+.48f*gloss)+12.f-19.f*gloss)*tint:float((key>>shift)&255);
            c+=(base*grime-c)*d;
            return FinishByte(c+(exposed-c)*chip+.5f);
        };
        px[i]=(DWORD(alpha)<<24)|(channel(16,.97f,1.03f)<<16)|(channel(8,.99f,.966f)<<8)|channel(0,1.04f,.841f);
    }
    for(int i=0,n=side;n>0;++i,n/=2) {
        D3DLOCKED_RECT lr;
        if(FAILED(t->LockRect(i,&lr,nullptr,0)))return false;
        for(int y=0;y<n;y++)memcpy((BYTE*)lr.pBits+y*lr.Pitch,px+n*y,n*4);
        if(FAILED(t->UnlockRect(i)))return false;
        for(int y=0;y<n/2;y++)for(int x=0;x<n/2;x++){
            DWORD *a=px+2*(n*y+x);
            auto avg=[&](int shift)->DWORD {
                return ((((a[0]>>shift)&255)+((a[1]>>shift)&255)+((a[n]>>shift)&255)+((a[n+1]>>shift)&255)+2)>>2)<<shift;
            };
            px[y*(n/2)+x]=avg(24)|avg(16)|avg(8)|avg(0);
        }
    }
    e.col=t;MemoryBarrier();e.colKey=key;e.applied=finish;return true;
}
extern "C" __declspec(dllexport) int __cdecl MM_PartWear(int id,int dirt,int scuff) {
    int k=MptFind(id); if(k<0)return 0;
    int v=(dirt&15)|((scuff&3)<<4);
    if(g_mpt[k].finish!=v)g_mpt[k].finish=v;
    return 1;
}
