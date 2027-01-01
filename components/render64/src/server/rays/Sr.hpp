#pragma once
// IV6Render64, x64 D3D12. Triple-buffered IV6Render64. See sr/README.md for build requirements.
#include "Common.h"
#include <d3d12.h>
#include <nvsdk_ngx_helpers.h>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cwchar>
#include <cstdint>
#include <cstdarg>

namespace iv6rt {
namespace sr_detail {
inline constexpr UINT flightCount=3;
inline bool extent(UINT w, UINT h) noexcept {
    return w>=32 && h>=32 && w<=D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION &&
           h<=D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
}
inline bool surface(const D3D12_RESOURCE_DESC& d,UINT w,UINT h,DXGI_FORMAT fmt,bool output) noexcept {
    return d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.Width==w && d.Height==h &&
           d.Format==fmt && d.DepthOrArraySize==1 && d.MipLevels==1 && d.SampleDesc.Count==1 &&
           (output ? (d.Flags&D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)!=0 :
                     (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)==0);
}
inline bool validFrame(const FrameInfo& f) noexcept {
    return f.slot==(f.frame%flightCount) && std::isfinite(f.dtMs) && f.dtMs>0 &&
           std::abs(f.jitterX)<=1.f && std::abs(f.jitterY)<=1.f;
}
inline bool reset(const FrameInfo& f,bool first,uint64_t previous) noexcept {
    return first || f.reset || f.frame!=previous+1;
}
inline NVSDK_NGX_PerfQuality_Value mode(int q) noexcept {
    switch(q){
    case 1:return NVSDK_NGX_PerfQuality_Value_DLAA;
    case 2:return NVSDK_NGX_PerfQuality_Value_MaxQuality;
    case 3:return NVSDK_NGX_PerfQuality_Value_Balanced;
    case 4:return NVSDK_NGX_PerfQuality_Value_MaxPerf;
    default:return NVSDK_NGX_PerfQuality_Value_UltraPerformance;
    }
}
}

// One serial owner. Host supplies a single direct queue, one device, the resources
// and the three-slot fence. The command list is never closed or submitted here.
struct Sr final {
    Sr() noexcept = default;
    Sr(const Sr&)=delete;
    Sr& operator=(const Sr&)=delete;
    ~Sr() noexcept {close();}

    // Host FsrOptions IDs. Nominal pre-device dimensions only. init asks NGX too.
    static constexpr UINT flights=sr_detail::flightCount;
    unsigned model=0;      // 0 = the best one for the level, else 11 K, 12 L, 13 M
    static unsigned best(int q) noexcept {return q>=5?NVSDK_NGX_DLSS_Hint_Render_Preset_L:q==4?NVSDK_NGX_DLSS_Hint_Render_Preset_M:NVSDK_NGX_DLSS_Hint_Render_Preset_K;}
    enum Quality { NativeAA=1, QualityMode=2, Balanced=3, Performance=4, UltraPerformance=5 };
    static bool optimal(UINT outW,UINT outH,int quality,UINT& w,UINT& h) noexcept {
        w=h=0;
        if(!sr_detail::extent(outW,outH)||quality<1||quality>5)return false;
        constexpr UINT n[]={0,1,2,10,1,1},d[]={1,1,3,17,2,3};
        const UINT x=(outW*n[quality]+d[quality]/2)/d[quality];
        const UINT y=(outH*n[quality]+d[quality]/2)/d[quality];
        if(!sr_detail::extent(x,y))return false;
        w=x;h=y;return true;
    }
    bool init(ID3D12Device5* device,ID3D12GraphicsCommandList4* cmd,
              const wchar_t* folderOfDlls,UINT w,UINT h,UINT outW,UINT outH,FILE* log,const wchar_t* cache) noexcept {
        if(device_)return fail("already initialized, drain the queue and close first");
        log_=log;
        try {
            if(!device||!cmd||!folderOfDlls||!*folderOfDlls||!sr_detail::extent(w,h)||
               !sr_detail::extent(outW,outH)||w>outW||h>outH||cmd->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT)
                return fail("invalid device, command list, path or dimensions");
            UINT q=0;
            for(int i=1;i<=5;++i){
                UINT x=0,y=0;
                if(optimal(outW,outH,i,x,y)&&x==w&&y==h){q=static_cast<UINT>(i);break;}
            }
            if(!q)return fail("input does not match a supported nominal mode");
            if(!paths(folderOfDlls,cache))return false;
            device_=device;
            width_=w;height_=h;outWidth_=outW;outHeight_=outH;
            if(!start(cmd,static_cast<int>(q))){close();return false;}
            first_=true;
            return true;
        } catch(...){fail("exception during initialization");close();return false;}
    }

    void restartHistory() noexcept { first_=true;evaluated_=false;last_=0; }

    // Inputs enter and leave in NON_PIXEL_SHADER_RESOURCE, output in UNORDERED_ACCESS.
    // Color is gamma-encoded SDR before HUD. Depth is reversed Z, *not* distance.
    // Motion is unjittered current -> previous in render pixels (+Y down).
    bool evaluate(ID3D12GraphicsCommandList4* cmd,const FrameInfo& f,
                  ID3D12Resource* colour,ID3D12Resource* depth,ID3D12Resource* motion,
                  ID3D12Resource* out) noexcept {
        try {
            if(!handle_||!cmd||!colour||!depth||!motion||!out||colour==out ||
               cmd->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT)
                return fail("missing feature, invalid direct list, null or aliased resources");
            if(!sr_detail::validFrame(f))return fail("invalid frame slot, time or jitter");
            if(!sr_detail::surface(colour->GetDesc(),width_,height_,DXGI_FORMAT_R8G8B8A8_UNORM,false))
                return fail("expected render-size RGBA8_UNORM SDR colour");
            if(!sr_detail::surface(depth->GetDesc(),width_,height_,DXGI_FORMAT_R32_FLOAT,false))
                return fail("expected render-size R32_FLOAT reversed device depth");
            if(!sr_detail::surface(motion->GetDesc(),width_,height_,DXGI_FORMAT_R16G16_FLOAT,false))
                return fail("expected render-size R16G16_FLOAT motion");
            if(!sr_detail::surface(out->GetDesc(),outWidth_,outHeight_,DXGI_FORMAT_R8G8B8A8_UNORM,true))
                return fail("expected display-size RGBA8_UNORM UAV");
            NVSDK_NGX_D3D12_DLSS_Eval_Params ep{};
            ep.Feature.pInColor=colour;
            ep.Feature.pInOutput=out;
            ep.pInDepth=depth;
            ep.pInMotionVectors=motion;
            ep.InJitterOffsetX=f.jitterX;
            ep.InJitterOffsetY=f.jitterY;
            ep.InRenderSubrectDimensions.Width=width_;
            ep.InRenderSubrectDimensions.Height=height_;
            ep.InReset=sr_detail::reset(f,first_,last_);
            ep.InMVScaleX=ep.InMVScaleY=1.f;
            ep.InFrameTimeDeltaInMsec=f.dtMs;
            ep.InPreExposure=ep.InExposureScale=1.f;
            first_=true; // An unsuccessful evaluation always invalidates history.
            if(!ok(NGX_D3D12_EVALUATE_DLSS_EXT(cmd,handle_,slot_[f.slot],&ep),"evaluate"))return false;
            if(!evaluated_)note("first evaluation recorded frame=%llu reset=%u jitter=%g,%g",
                                static_cast<unsigned long long>(f.frame),unsigned(ep.InReset),f.jitterX,f.jitterY);
            last_=f.frame;first_=false;evaluated_=true;
            return true;
        }catch(...){return fail("exception during evaluation");}
    }

    // Call after the last queue fence and before destroying the device and FILE*.
    void close() noexcept {
        if(handle_){ok(NVSDK_NGX_D3D12_ReleaseFeature(handle_),"release feature");handle_=nullptr;}
        for(auto& map:slot_)if(map){ok(NVSDK_NGX_D3D12_DestroyParameters(map),"release parameters");map=nullptr;}
        if(caps_){ok(NVSDK_NGX_D3D12_DestroyParameters(caps_),"release capabilities");caps_=nullptr;}
        if(started_)ok(NVSDK_NGX_D3D12_Shutdown1(device_),"shutdown");
        started_=false;device_=nullptr;first_=true;evaluated_=false;last_=0;log_=nullptr;
        info_={};path_=nullptr;
    }
private:
    FILE* log_{};
    ID3D12Device5* device_{};
    NVSDK_NGX_Parameter *caps_{},*slot_[sr_detail::flightCount]{};
    NVSDK_NGX_Handle* handle_{};
    NVSDK_NGX_FeatureCommonInfo info_{};
    wchar_t runtime_[1024]{},data_[1080]{};
    const wchar_t* path_{};
    UINT width_{},height_{},outWidth_{},outHeight_{};
    bool started_{},first_{true},evaluated_{};
    uint64_t last_{};
    void note(const char* fmt,...) const noexcept {
        if(!log_)return;
        char buf[768]{};
        va_list args;va_start(args,fmt);
        std::vsnprintf(buf,sizeof(buf),fmt,args);
        va_end(args);
        std::fprintf(log_,"[IV6 SR] %s\n",buf);
        std::fflush(log_);
    }
    bool fail(const char* message) noexcept {first_=true;note("failed: %s",message);return false;}
    bool ok(NVSDK_NGX_Result status,const char* stage) const noexcept {
        if(NVSDK_NGX_SUCCEED(status))return true;
        note("%s failed NGX 0x%08x",stage,static_cast<unsigned>(status));return false;
    }
    bool paths(const wchar_t* dir,const wchar_t* cache) noexcept {
        const auto n=std::wcslen(dir);
        if(n<3 || n>=1024 || !(dir[1]==L':'&&(dir[2]==L'\\'||dir[2]==L'/')))
            return fail("expected an absolute local folder of DLLs");
        std::wmemcpy(runtime_,dir,n+1);
        const wchar_t* sep=(dir[n-1]==L'\\'||dir[n-1]==L'/')?L"":L"\\";
        wchar_t dll[1080]{};
        std::swprintf(dll,1080,L"%ls%lsnvngx_dlss.dll",runtime_,sep);
        DWORD attr=GetFileAttributesW(dll);
        if(attr==INVALID_FILE_ATTRIBUTES || attr&FILE_ATTRIBUTE_DIRECTORY)return fail("missing x64 nvngx_dlss.dll");
        if(!cache||std::wcslen(cache)>=1080)return fail("no folder for the cache");std::wmemcpy(data_,cache,std::wcslen(cache)+1);
        if(!CreateDirectoryW(data_,nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)
            return fail("cannot create the private runtime cache");
        attr=GetFileAttributesW(data_);
        if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))
            return fail("invalid private runtime cache directory");
        return true;
    }
    bool start(ID3D12GraphicsCommandList4* cmd,int q){
        using Clock=std::chrono::steady_clock;
        auto at=Clock::now();
        auto stage=[&](const char* step){
            const auto now=Clock::now();
            note("%s %.3f ms thread %lu",step,std::chrono::duration<double,std::milli>(now-at).count(),GetCurrentThreadId());
            at=Clock::now();
        };
        path_=runtime_;
        info_.PathListInfo.Path=&path_;
        info_.PathListInfo.Length=1;
        if(!ok(NVSDK_NGX_D3D12_Init_with_ProjectID("80d5b0e5-3d4e-45cc-86c3-a9cad36db9f3",
               NVSDK_NGX_ENGINE_TYPE_CUSTOM,"1.6",data_,device_,&info_),"initialize"))return false;
        started_=true;stage("NGX initialize");
        if(!ok(NVSDK_NGX_D3D12_GetCapabilityParameters(&caps_),"capabilities")||!caps_)return false;
        stage("NGX capabilities");
        int available=0;
        if(!ok(caps_->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available),"query availability")||!available){
            int reason=0;
            caps_->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult,&reason);
            note("DLSS unavailable, driver capability result 0x%08x",static_cast<unsigned>(reason));return false;
        }
        UINT w=0,h=0,maxW=0,maxH=0,minW=0,minH=0;
        float sharp=0;
        const auto setting=sr_detail::mode(q);
        if(!ok(NGX_DLSS_GET_OPTIMAL_SETTINGS(caps_,outWidth_,outHeight_,setting,&w,&h,
                                              &maxW,&maxH,&minW,&minH,&sharp),"optimal settings"))return false;
        note("mode=%d input=%ux%u output=%ux%u recommended=%ux%u range=%ux%u..%ux%u",
             q,width_,height_,outWidth_,outHeight_,w,h,minW,minH,maxW,maxH);
        const bool exact=width_==w&&height_==h;
        const bool within=minW&&minH&&width_>=minW&&height_>=minH&&width_<=maxW&&height_<=maxH;
        if(!w||!h||(!exact&&(!within||q==NativeAA)))return fail("input outside supported NGX range");
        for(auto& map:slot_){
            if(!ok(NVSDK_NGX_D3D12_AllocateParameters(&map),"allocate frame parameters")||!map)return false;
        }
        // Say which model, so that a driver or a profile never picks an older one.
        {const unsigned m=model?model:best(q);for(const char* name:{NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance})caps_->Set(name,m);note("model %c",char('A'+m-1));}
        NVSDK_NGX_DLSS_Create_Params cp{};
        cp.Feature.InWidth=width_;cp.Feature.InHeight=height_;
        cp.Feature.InTargetWidth=outWidth_;cp.Feature.InTargetHeight=outHeight_;
        cp.Feature.InPerfQualityValue=setting;
        cp.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_DepthInverted |
                                NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
                                NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        stage("NGX options and parameters");
        if(!ok(NGX_D3D12_CREATE_DLSS_EXT(cmd,1,1,&handle_,caps_,&cp),"feature creation")||!handle_)return false;
        stage("NGX create feature");
        note("feature recorded, SDR reversed depth, unjittered pixel motion");
        return true;
    }
};
} // namespace iv6rt
