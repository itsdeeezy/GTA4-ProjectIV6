#pragma once
// Hands the finished scene, before the HUD, to the 64-bit renderer for AMD FSR.
// Included inside Frost after SceneDepth and SyncAV. The server snapshots
// stage 14 at the tagged c210 write. Restore both bindings before the HUD.
#include "RaySend.h"
namespace AmdScene {
// Both can be changed while the game runs: the file's time is looked at twice a second.
static bool enabled() {
    static const auto file=g_dir+"..\\VIWinter\\VIWinter.ini";
    static FILETIME seen{};
    static std::atomic<DWORD> at{0};
    static std::atomic<bool> request{false};
    const DWORD now=GetTickCount();
    DWORD last=at;
    if((!last || now-last>=500) && at.compare_exchange_strong(last,now?now:1)) {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if(GetFileAttributesExA(file.c_str(),GetFileExInfoStandard,&a) && CompareFileTime(&a.ftLastWriteTime,&seen)) {
            seen=a.ftLastWriteTime;
            const bool rays=GetPrivateProfileIntA("Winter","RayTracing",0,file.c_str())>0;
            RaySend::wanted=rays;
            request=rays || GetPrivateProfileIntA("Winter","Sky",0,file.c_str())>0 || GetPrivateProfileIntA("Winter","FSRMode",0,file.c_str())>0 ||
                    GetPrivateProfileIntA("Winter","FSRFrameGeneration",0,file.c_str())>0;
        }
    }
    return request;
}

// Without snow, in a room or with winter switched off, no winter pass runs.
// The camera and the depth are then read for FSR alone. bareAt is the picture
// they belong to.
static LONG bareAt=-1;
static bool bare() { return enabled() && !IsRemix(); }

static bool send(IDirect3DDevice9* d) {
    if(!d || IsRemix() || !enabled() || g_pauseUp || ((dead || T_off>.5f) && bareAt!=g_presents))return false;
    const LONG seq=g_presents;
    // fresh can survive Present. Only the successful FF log-to-W pass
    // stamps made. A held camera or an earlier frame's depth cannot be used.
    if(seq<0 || sampled!=seq || !SceneDepth::logs || !SceneDepth::fresh ||
       SceneDepth::made!=seq || !SceneDepth::copy) {
        static bool noted=false;
        if(!noted) {
            noted=true;
            Log("IV6 AMD scene: no current pre-HUD FF depth, frame %ld view %ld depth %ld fresh %d",
                seq,sampled,SceneDepth::made,int(SceneDepth::fresh));
        }
        return false;
    }
    D3DSURFACE_DESC desc{};
    if(FAILED(SceneDepth::copy->GetLevelDesc(0,&desc)) || desc.Format!=D3DFMT_R32F ||
       !desc.Width || !desc.Height || desc.Width!=g_bbW || desc.Height!=g_bbH)return false;

    // c209 describes the range used to decode log2(w/near)/log2(far/near).
    // Use that range, avoiding far-plane cancellation in the rounded VP.
    const float zn=SceneDepth::logNear, zf=zn*std::exp2(SceneDepth::logSpan);
    if(!(zn>0 && zf>zn) || !std::isfinite(zf))return false;
    float data[28]={16278.25f,412.25f,402.25f,24.25f,zn,zf,0.f,float(seq)};
    {
        std::unique_lock<std::mutex> lock(eyeLock,std::defer_lock);
        if(T_eyesync>.5f && !lock.try_lock())return false;
        if(sampled!=seq)return false;
        const P x={vp[0],vp[4],vp[8]}, y={vp[1],vp[5],vp[9]}, w={vp[3],vp[7],vp[11]};
        const float ww=w.dot(w), yw=y.dot(w);
        if(!(fabsf(ww-1.f)<.015f && fabsf(x.dot(y.cross(w)))>.00001f))return false;
        const float scale2=y.dot(y)-yw*yw/ww;
        if(!(scale2>.0001f))return false;
        data[6]=2.f*atanf(1.f/sqrtf(scale2));
        const P eye=Sync::camera();
        data[8]=eye.x;data[9]=eye.y;data[10]=eye.z;data[11]=1.f;
        memcpy(data+12,vp,sizeof vp);
    }
    for(float v:data)if(!std::isfinite(v))return false;
    if(!(data[6]>0.f && data[6]<3.141593f) || g_presents!=seq)return false;

    RaySend::write(seq,{data[8],data[9],data[10]});

    IDirect3DBaseTexture9* old=nullptr;
    float saved[28]={};
    if(FAILED(d->GetPixelShaderConstantF(210,saved,7)) || FAILED(d->GetTexture(14,&old)))return false;
    const HRESULT bind=d->SetTexture(14,SceneDepth::copy);
    const bool sent=SUCCEEDED(bind) && SUCCEEDED(d->SetPixelShaderConstantF(210,data,7));
    // No intervening draws or early returns. Attempt both restores even if
    // the packet write fails, and release the reference returned by GetTexture.
    const bool constants=FAILED(bind) || SUCCEEDED(d->SetPixelShaderConstantF(210,saved,7));
    const bool texture=SUCCEEDED(d->SetTexture(14,old));
    if(old)old->Release();
    if(!constants || !texture) {
        static bool failed=false;
        if(!failed){failed=true;Log("IV6 AMD scene: failed to restore c210 or s14");}
        return false;
    }
    static bool logged=false;
    if(sent && !logged) {
        logged=true;
        Log("IV6 AMD scene: client sent W %ux%u frame %ld near %.5f far %.2f fovY %.5f",
            desc.Width,desc.Height,seq,zn,zf,data[6]);
    }
    return sent;
}

// Only the one distance copy the winter pass would have made.
static void alone(IDirect3DDevice9* d) {
    {
        GameState game(d);
        if(!game.block)return;
        SceneDepth::take(d);
        game.restore();
    }
    send(d);
}
}
